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

#include "module_proxy_plugin.h"

#include <cstdint>
#include <string>
#include <vector>

#include <dlfcn.h>

#include "fingerprint_log.h"
#include "module_plugin.h"
#include "serialization.h"

namespace OHOS::HDI::FingerprintAuth {

ModuleProxyPlugin::ModuleProxyPlugin(void *soHandle, const FpModulePlugin *plugin, FpModuleHandle *handle)
    : soHandle_(soHandle), plugin_(plugin), handle_(handle)
{
}

ModuleProxyPlugin::~ModuleProxyPlugin()
{
    if (plugin_ != nullptr && handle_ != nullptr) {
        plugin_->release(handle_);
        plugin_->destroy(handle_);
    }
    if (soHandle_ != nullptr) {
        dlclose(soHandle_);
    }
}

ResultCode ModuleProxyPlugin::MapResult(int pluginResult)
{
    switch (pluginResult) {
        case FP_MODULE_RESULT_SUCCESS:
            return RESULT_SUCCESS;
        case FP_MODULE_RESULT_NEED_INIT:
            return RESULT_NEED_INIT;
        case FP_MODULE_RESULT_NOT_FOUND:
            return RESULT_NOT_FOUND;
        case FP_MODULE_RESULT_NOT_DETECTED:
            return RESULT_NOT_DETECTED;
        case FP_MODULE_RESULT_NOT_SUPPORT:
            return RESULT_OPERATION_NOT_SUPPORT;
        case FP_MODULE_RESULT_BUSY:
            return RESULT_BUSY;
        case FP_MODULE_RESULT_CANCELED:
            return RESULT_CANCELED;
        case FP_MODULE_RESULT_COMPARE_FAIL:
            return RESULT_COMPARE_FAIL;
        case FP_MODULE_RESULT_LOCKED:
            return RESULT_LOCKED;
        case FP_MODULE_RESULT_NOT_ENROLLED:
            return RESULT_NOT_ENROLLED;
        case FP_MODULE_RESULT_TIMEOUT:
            return RESULT_TIMEOUT;
        case FP_MODULE_RESULT_BAD_PARAM:
            return RESULT_BAD_PARAM;
        case FP_MODULE_RESULT_BAD_VERIFY:
            return RESULT_BAD_VERIFY;
        case FP_MODULE_RESULT_ENROLL_PROGRESS:
            return RESULT_ENROLL_PROGRESS;
        case FP_MODULE_RESULT_ALREADY_ENROLLED:
            return RESULT_ALREADY_ENROLLED;
        case FP_MODULE_RESULT_SINGLE_AUTH_RESULT:
            return RESULT_FP_SINGLE_AUTH_RESULT;
        default:
            return RESULT_GENERAL_ERROR;
    }
}

SensorType ModuleProxyPlugin::MapSensorType(uint32_t pluginType)
{
    switch (pluginType) {
        case FP_MODULE_SENSOR_TYPE_CAPACITIVE:
            return SensorType::CAPACITIVE;
        case FP_MODULE_SENSOR_TYPE_OPTICAL:
            return SensorType::OPTICAL;
        case FP_MODULE_SENSOR_TYPE_ULTRASONIC:
            return SensorType::ULTRASONIC;
        default:
            return SensorType::UNKNOWN;
    }
}

void ModuleProxyPlugin::MapModuleResult(const FpModuleResult &result, ModuleResponse &rsp) const
{
    rsp.result = MapResult(result.result);
    rsp.templateId = result.templateId;
    rsp.score = result.score;
    rsp.remainAttempts = result.remainAttempts;
    if (result.extraInfo != nullptr && result.extraInfoLen > 0) {
        rsp.extraInfo.assign(result.extraInfo, result.extraInfo + result.extraInfoLen);
    } else if (result.operation == FP_MODULE_OP_ENROLL && result.enrollProgress > 0) {
        std::string json = "{\"percentage\":" + std::to_string(result.enrollProgress) + "}";
        rsp.extraInfo.assign(json.begin(), json.end());
    }
}

ResultCode ModuleProxyPlugin::Init()
{
    return MapResult(plugin_->init(handle_));
}

ResultCode ModuleProxyPlugin::HandleEnrollBegin(const ModuleRequest &req)
{
    uint64_t templateId = 0;
    if (req.in.size() >= sizeof(uint64_t)) {
        templateId = DeserializeUint64(req.in.data());
    }
    return MapResult(plugin_->beginEnroll(handle_, templateId));
}

ResultCode ModuleProxyPlugin::HandleCapture(ModuleResponse &rsp)
{
    FpModuleResult result = {};
    int ret = plugin_->getResult(handle_, &result);
    if (ret != FP_MODULE_RESULT_SUCCESS) {
        return MapResult(ret);
    }
    MapModuleResult(result, rsp);
    return rsp.result;
}

ResultCode ModuleProxyPlugin::HandleAuthBegin(const ModuleRequest &req)
{
    size_t byteCount = req.in.size();
    if (byteCount % sizeof(uint64_t) != 0 || byteCount > UINT32_MAX * sizeof(uint64_t)) {
        return RESULT_BAD_PARAM;
    }
    uint32_t count = static_cast<uint32_t>(byteCount / sizeof(uint64_t));
    std::vector<uint64_t> templateIds;
    if (count > 0) {
        templateIds.reserve(count);
        for (uint32_t i = 0; i < count; ++i) {
            templateIds.push_back(DeserializeUint64(req.in.data() + i * sizeof(uint64_t)));
        }
    }
    const uint64_t *idsPtr = templateIds.empty() ? nullptr : templateIds.data();
    return MapResult(plugin_->beginAuth(handle_, count, idsPtr));
}

ResultCode ModuleProxyPlugin::HandleGetCapabilities(ModuleResponse &rsp)
{
    if (plugin_->getInfo == nullptr) {
        return RESULT_OPERATION_NOT_SUPPORT;
    }
    const FpModuleInfo *info = plugin_->getInfo(handle_);
    if (info == nullptr) {
        return RESULT_GENERAL_ERROR;
    }
    std::string json = "{\"sensorType\":" + std::to_string(info->sensorType) +
        ",\"capabilities\":" + std::to_string(info->capabilities) +
        ",\"maxTemplateCount\":" + std::to_string(info->maxTemplateCount) + "}";
    rsp.extraInfo.assign(json.begin(), json.end());
    rsp.result = RESULT_SUCCESS;
    return RESULT_SUCCESS;
}

ResultCode ModuleProxyPlugin::SendCommand(const ModuleRequest &req, ModuleResponse &rsp)
{
    switch (req.commandId) {
        case MODULE_CMD_ENROLL_BEGIN:
            return HandleEnrollBegin(req);
        case MODULE_CMD_ENROLL_CAPTURE:
        case MODULE_CMD_AUTH_CAPTURE:
            return HandleCapture(rsp);
        case MODULE_CMD_ENROLL_FINISH:
        case MODULE_CMD_AUTH_FINISH:
            rsp.result = RESULT_SUCCESS;
            return RESULT_SUCCESS;
        case MODULE_CMD_AUTH_BEGIN:
            return HandleAuthBegin(req);
        case MODULE_CMD_DELETE_TEMPLATE:
        case MODULE_CMD_GET_TEMPLATE_LIST:
            return RESULT_OPERATION_NOT_SUPPORT;
        case MODULE_CMD_GET_CAPABILITIES:
            return HandleGetCapabilities(rsp);
        default:
            LOG_ERROR("ModuleProxyPlugin: unknown commandId=%" LOG_PUBLIC "u", req.commandId);
            return RESULT_BAD_PARAM;
    }
}

ResultCode ModuleProxyPlugin::GetCapabilities(SensorCapabilities &caps)
{
    if (plugin_->getInfo == nullptr) {
        return RESULT_OPERATION_NOT_SUPPORT;
    }
    const FpModuleInfo *info = plugin_->getInfo(handle_);
    if (info == nullptr) {
        return RESULT_GENERAL_ERROR;
    }
    caps.type = MapSensorType(info->sensorType);
    caps.capabilityBits = info->capabilities;
    return RESULT_SUCCESS;
}

} // namespace OHOS::HDI::FingerprintAuth
