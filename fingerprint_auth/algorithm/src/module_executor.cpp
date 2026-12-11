/*
 * Copyright (c) 2026 Hunan OpenValley Digital Industry Development Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "module_executor.h"

#include <cstdint>
#include <string>
#include <vector>

#include "fingerprint_log.h"

namespace OHOS::HDI::FingerprintAuth {

namespace {

constexpr int32_t MODULE_MOCK_REMAIN_ATTEMPTS = 5;
constexpr uint32_t MODULE_RESULT_MAGIC = 0x52504D46U; /* FPMR */
constexpr uint32_t MODULE_RESULT_VERSION = 1;
constexpr uint32_t MODULE_SIGNATURE_SIZE = 32;
constexpr char MODULE_MOCK_PUBLIC_KEY[] = "mock_module_public_key_v1";

constexpr uint32_t BITS_PER_BYTE = 8;
constexpr uint32_t BYTE_MASK = 0xFF;

void AppendUint32(uint32_t value, std::vector<uint8_t> &out)
{
    for (uint32_t i = 0; i < sizeof(value); ++i) {
        out.push_back(static_cast<uint8_t>((value >> (i * BITS_PER_BYTE)) & BYTE_MASK));
    }
}

void AppendInt32(int32_t value, std::vector<uint8_t> &out)
{
    AppendUint32(static_cast<uint32_t>(value), out);
}

void AppendUint64(uint64_t value, std::vector<uint8_t> &out)
{
    for (uint32_t i = 0; i < sizeof(value); ++i) {
        out.push_back(static_cast<uint8_t>((value >> (i * BITS_PER_BYTE)) & BYTE_MASK));
    }
}

std::vector<uint8_t> BuildMockModuleSignature(const std::vector<uint8_t> &message)
{
    std::vector<uint8_t> signature(MODULE_SIGNATURE_SIZE);
    for (uint32_t i = 0; i < signature.size(); ++i) {
        signature[i] = static_cast<uint8_t>(0xA5U + i * 13U);
    }

    const auto *key = reinterpret_cast<const uint8_t *>(MODULE_MOCK_PUBLIC_KEY);
    constexpr size_t keySize = sizeof(MODULE_MOCK_PUBLIC_KEY) - 1;
    for (size_t i = 0; i < message.size(); ++i) {
        size_t idx = i % signature.size();
        uint8_t mixed = static_cast<uint8_t>(message[i] ^ key[i % keySize] ^ static_cast<uint8_t>(i * 31U));
        signature[idx] = static_cast<uint8_t>(((signature[idx] << 1U) | (signature[idx] >> 7U)) ^ mixed);
    }
    return signature;
}

std::vector<uint8_t> BuildModuleResultEnvelope(const ProcessRequest &req, const ModuleResponse &moduleRsp)
{
    std::vector<uint8_t> message;
    AppendUint32(MODULE_RESULT_MAGIC, message);
    AppendUint32(MODULE_RESULT_VERSION, message);
    AppendUint64(req.scheduleId, message);
    AppendUint32(static_cast<uint32_t>(req.mode), message);
    AppendUint32(static_cast<uint32_t>(moduleRsp.result), message);
    AppendUint64(moduleRsp.templateId, message);
    int32_t remainAttempts = moduleRsp.remainAttempts > 0 ? moduleRsp.remainAttempts : MODULE_MOCK_REMAIN_ATTEMPTS;
    AppendInt32(remainAttempts, message);
    AppendUint32(static_cast<uint32_t>(moduleRsp.extraInfo.size()), message);
    message.insert(message.end(), moduleRsp.extraInfo.begin(), moduleRsp.extraInfo.end());

    std::vector<uint8_t> envelope = message;
    std::vector<uint8_t> signature = BuildMockModuleSignature(message);
    AppendUint32(static_cast<uint32_t>(signature.size()), envelope);
    envelope.insert(envelope.end(), signature.begin(), signature.end());
    return envelope;
}

bool NeedFwkTaSignatureEnvelope(ResultCode result)
{
    return result == RESULT_SUCCESS;
}

} // namespace

ModuleExecutor::ModuleExecutor(FrameworkCaCallback *callback)
    : moduleProxy_(IModuleProxy::Create()), callback_(callback) {}

ResultCode ModuleExecutor::Init()
{
    if (moduleProxy_ == nullptr) {
        LOG_ERROR("moduleProxy_ is null, module plugin not loaded");
        return RESULT_NEED_INIT;
    }
    return moduleProxy_->Init();
}

void ModuleExecutor::Release()
{
    /* IModuleProxy destructor handles cleanup. */
}

ResultCode ModuleExecutor::TestConnect()
{
    /*
     * F4: the module handles device connectivity internally. Init() establishes
     * the connection; a lightweight capabilities query confirms the module is
     * responsive.
     */
    if (moduleProxy_ == nullptr) {
        LOG_ERROR("moduleProxy_ is null");
        return RESULT_NEED_INIT;
    }
    SensorCapabilities caps = {};
    return moduleProxy_->GetCapabilities(caps);
}

ResultCode ModuleExecutor::DetectFinger(bool &detected)
{
    /*
     * F4: finger detection is performed inside the module during capture.
     * Return true so the state machine advances to S_PROCESS, where the
     * module command is issued and the module reports the real outcome.
     */
    detected = true;
    return RESULT_SUCCESS;
}

ResultCode ModuleExecutor::DetectDirty(bool &dirty)
{
    /* F4: dirty detection is module-internal if supported. */
    dirty = false;
    return RESULT_OPERATION_NOT_SUPPORT;
}

bool ModuleExecutor::IsNewSchedule(uint64_t scheduleId)
{
    return scheduleId != currentScheduleId_ || currentMode_ == IDLE;
}

ResultCode ModuleExecutor::SendModuleCommand(uint32_t commandId, ModuleResponse &moduleRsp)
{
    if (moduleProxy_ == nullptr) {
        LOG_ERROR("moduleProxy_ is null");
        return RESULT_NEED_INIT;
    }
    ModuleRequest req;
    req.commandId = commandId;
    return moduleProxy_->SendCommand(req, moduleRsp);
}

void ModuleExecutor::MapModuleResponse(const ProcessRequest &req, const ModuleResponse &moduleRsp, ProcessResult &rsp)
{
    rsp.result = moduleRsp.result;
    rsp.out = NeedFwkTaSignatureEnvelope(moduleRsp.result) ? BuildModuleResultEnvelope(req, moduleRsp) :
        moduleRsp.extraInfo;
}

ResultCode ModuleExecutor::DoEnroll(const ProcessRequest &req, ProcessResult &rsp)
{
    if (IsNewSchedule(req.scheduleId)) {
        currentScheduleId_ = req.scheduleId;
        currentMode_ = ENROLLING;
        sessionBegun_ = false;
    }

    if (!sessionBegun_) {
        ModuleResponse beginRsp;
        ResultCode ret = SendModuleCommand(MODULE_CMD_ENROLL_BEGIN, beginRsp);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("ENROLL_BEGIN failed, ret=%" LOG_PUBLIC "d", ret);
            return ret;
        }
        sessionBegun_ = true;
    }

    ModuleResponse captureRsp;
    ResultCode ret = SendModuleCommand(MODULE_CMD_ENROLL_CAPTURE, captureRsp);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("ENROLL_CAPTURE failed, ret=%" LOG_PUBLIC "d", ret);
        return ret;
    }
    MapModuleResponse(req, captureRsp, rsp);

    /* When the module reports completion, send ENROLL_FINISH. */
    if (captureRsp.result == RESULT_SUCCESS) {
        ModuleResponse finishRsp;
        (void)SendModuleCommand(MODULE_CMD_ENROLL_FINISH, finishRsp);
        sessionBegun_ = false;
        currentMode_ = IDLE;
    }
    return rsp.result;
}

ResultCode ModuleExecutor::DoAuth(const ProcessRequest &req, ProcessResult &rsp)
{
    if (IsNewSchedule(req.scheduleId)) {
        currentScheduleId_ = req.scheduleId;
        currentMode_ = AUTHENTICATING;
        sessionBegun_ = false;
    }

    if (!sessionBegun_) {
        ModuleResponse beginRsp;
        ResultCode ret = SendModuleCommand(MODULE_CMD_AUTH_BEGIN, beginRsp);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("AUTH_BEGIN failed, ret=%" LOG_PUBLIC "d", ret);
            return ret;
        }
        sessionBegun_ = true;
    }

    ModuleResponse captureRsp;
    ResultCode ret = SendModuleCommand(MODULE_CMD_AUTH_CAPTURE, captureRsp);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("AUTH_CAPTURE failed, ret=%" LOG_PUBLIC "d", ret);
        return ret;
    }
    MapModuleResponse(req, captureRsp, rsp);

    /* When auth concludes (success, locked, or single-auth-result), finish. */
    if (captureRsp.result == RESULT_SUCCESS || captureRsp.result == RESULT_LOCKED ||
        captureRsp.result == RESULT_COMPARE_FAIL) {
        ModuleResponse finishRsp;
        (void)SendModuleCommand(MODULE_CMD_AUTH_FINISH, finishRsp);
        sessionBegun_ = false;
        currentMode_ = IDLE;
    }
    return rsp.result;
}

ResultCode ModuleExecutor::Process(const ProcessRequest &req, ProcessResult &rsp)
{
    switch (req.mode) {
        case ENROLLING:
            return DoEnroll(req, rsp);
        case AUTHENTICATING:
        case IDENTIFYING:
            return DoAuth(req, rsp);
        default:
            LOG_ERROR("ModuleExecutor: unsupported schedule status=%" LOG_PUBLIC "d",
                static_cast<int32_t>(req.mode));
            return RESULT_BAD_PARAM;
    }
}

ResultCode ModuleExecutor::SetIllumination(bool on)
{
    /*
     * F4: illumination is controlled by the module itself. Forward to the
     * framework callback only if the SA needs to coordinate screen/state.
     */
    if (callback_ == nullptr) {
        return RESULT_NEED_INIT;
    }
    uint32_t cmd = on ? FRAMEWORK_CA_CMD_TURN_ON_SENSOR_ILLUMINATION :
        FRAMEWORK_CA_CMD_TURN_OFF_SENSOR_ILLUMINATION;
    std::vector<uint8_t> out;
    return callback_->sendCommand(cmd, {}, out);
}

std::vector<IFingerprintSensorAdapter::ImageFormat> ModuleExecutor::GetModuleInfo()
{
    /* F4: image format is module-internal; report a default descriptor. */
    return { { 256, 360, PixelFormat::GRAY8 } };
}

SensorCapabilities ModuleExecutor::GetCapabilities()
{
    if (moduleProxy_ == nullptr) {
        LOG_ERROR("moduleProxy_ is null");
        return {};
    }
    SensorCapabilities caps = {};
    (void)moduleProxy_->GetCapabilities(caps);
    return caps;
}

std::string ModuleExecutor::GetVendorName()
{
    return "module";
}

std::string ModuleExecutor::GetModelName()
{
    return "security_module";
}

} // namespace OHOS::HDI::FingerprintAuth
