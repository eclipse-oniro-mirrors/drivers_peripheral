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

#include "tee_capture_module_algo_executor.h"

#include "fingerprint_log.h"
#include "serialization.h"

namespace OHOS::HDI::FingerprintAuth {

TeeCaptureModuleAlgoExecutor::TeeCaptureModuleAlgoExecutor(FrameworkCaCallback *callback)
    : callback_(callback) {}

ResultCode TeeCaptureModuleAlgoExecutor::Init()
{
    return RESULT_SUCCESS;
}

void TeeCaptureModuleAlgoExecutor::Release()
{
}

ResultCode TeeCaptureModuleAlgoExecutor::TestConnect()
{
    return RESULT_SUCCESS;
}

ResultCode TeeCaptureModuleAlgoExecutor::DetectFinger(bool &detected)
{
    detected = true;
    return RESULT_SUCCESS;
}

ResultCode TeeCaptureModuleAlgoExecutor::DetectDirty(bool &dirty)
{
    dirty = false;
    return RESULT_OPERATION_NOT_SUPPORT;
}

ResultCode TeeCaptureModuleAlgoExecutor::Process(const ProcessRequest &req, ProcessResult &rsp)
{
    if (callback_ == nullptr) {
        return RESULT_NEED_INIT;
    }
    std::vector<uint8_t> in;
    SerializeUint64(req.scheduleId, in);
    SerializeUint32(static_cast<uint32_t>(req.mode), in);
    return callback_->sendCommand(ALGO_TA_CMD_PROCESS, in, rsp.out);
}

ResultCode TeeCaptureModuleAlgoExecutor::SetIllumination(bool on)
{
    if (callback_ == nullptr) {
        return RESULT_NEED_INIT;
    }
    uint32_t cmd = on ? FRAMEWORK_CA_CMD_TURN_ON_SENSOR_ILLUMINATION :
        FRAMEWORK_CA_CMD_TURN_OFF_SENSOR_ILLUMINATION;
    std::vector<uint8_t> out;
    return callback_->sendCommand(cmd, {}, out);
}

std::vector<IFingerprintSensorAdapter::ImageFormat> TeeCaptureModuleAlgoExecutor::GetModuleInfo()
{
    return { { 256, 360, PixelFormat::GRAY8 } };
}

SensorCapabilities TeeCaptureModuleAlgoExecutor::GetCapabilities()
{
    SensorCapabilities caps;
    caps.type = SensorType::CAPACITIVE;
    caps.capabilityBits = SensorCapability::CAP_FINGER_DETECT | SensorCapability::CAP_CAPTURE_IMAGE;
    return caps;
}

std::string TeeCaptureModuleAlgoExecutor::GetVendorName()
{
    return "tee_module";
}

std::string TeeCaptureModuleAlgoExecutor::GetModelName()
{
    return "tee_capture_module_algo";
}

} // namespace OHOS::HDI::FingerprintAuth
