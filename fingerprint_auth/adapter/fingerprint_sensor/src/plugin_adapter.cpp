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

#include "plugin_adapter.h"

#include <string>
#include <utility>

#include <dlfcn.h>

#include "fingerprint_log.h"
#include "sensor_plugin.h"

namespace OHOS::HDI::FingerprintAuth {

PluginAdapter::PluginAdapter(void *soHandle, const FpSensorPlugin *plugin, FpSensorHandle *handle)
    : soHandle_(soHandle), plugin_(plugin), handle_(handle)
{
}

PluginAdapter::~PluginAdapter()
{
    if (plugin_ != nullptr && handle_ != nullptr) {
        plugin_->release(handle_);
        plugin_->destroy(handle_);
    }
    if (soHandle_ != nullptr) {
        dlclose(soHandle_);
    }
}

ResultCode PluginAdapter::MapResult(int pluginResult)
{
    switch (pluginResult) {
        case FP_SENSOR_RESULT_SUCCESS:
            return RESULT_SUCCESS;
        case FP_SENSOR_RESULT_NEED_INIT:
            return RESULT_NEED_INIT;
        case FP_SENSOR_RESULT_NOT_DETECTED:
            return RESULT_NOT_DETECTED;
        case FP_SENSOR_RESULT_NOT_SUPPORT:
            return RESULT_OPERATION_NOT_SUPPORT;
        case FP_SENSOR_RESULT_BUSY:
            return RESULT_BUSY;
        case FP_SENSOR_RESULT_TIMEOUT:
            return RESULT_TIMEOUT;
        case FP_SENSOR_RESULT_BAD_PARAM:
            return RESULT_BAD_PARAM;
        default:
            return RESULT_GENERAL_ERROR;
    }
}

SensorType PluginAdapter::MapSensorType(uint32_t pluginType)
{
    switch (pluginType) {
        case FP_SENSOR_TYPE_CAPACITIVE:
            return SensorType::CAPACITIVE;
        case FP_SENSOR_TYPE_OPTICAL:
            return SensorType::OPTICAL;
        case FP_SENSOR_TYPE_ULTRASONIC:
            return SensorType::ULTRASONIC;
        default:
            return SensorType::UNKNOWN;
    }
}

PixelFormat PluginAdapter::MapPixelFormat(uint32_t pluginFormat)
{
    switch (pluginFormat) {
        case FP_PIXEL_FORMAT_GRAY8:
            return PixelFormat::GRAY8;
        case FP_PIXEL_FORMAT_RAW8:
            return PixelFormat::RAW8;
        case FP_PIXEL_FORMAT_RAW16:
            return PixelFormat::RAW16;
        case FP_PIXEL_FORMAT_Y8:
            return PixelFormat::Y8;
        default:
            return PixelFormat::UNKNOWN;
    }
}

ResultCode PluginAdapter::Init()
{
    /* init() was already called by PluginManager during load.
     * Re-init is harmless (idempotent per contract), but we log it. */
    return MapResult(plugin_->init(handle_));
}

void PluginAdapter::Release()
{
    plugin_->release(handle_);
}

ResultCode PluginAdapter::TestConnect()
{
    return MapResult(plugin_->testConnect(handle_));
}

ResultCode PluginAdapter::DetectFinger(int32_t &result)
{
    int present = 0;
    int ret = plugin_->detectFinger(handle_, &present);
    result = static_cast<int32_t>(present);
    return MapResult(ret);
}

ResultCode PluginAdapter::CaptureImage(SensorImage &image)
{
    FpSensorImage pluginImage = {};
    int ret = plugin_->captureImage(handle_, &pluginImage);
    if (ret != FP_SENSOR_RESULT_SUCCESS) {
        return MapResult(ret);
    }

    image.width = pluginImage.width;
    image.height = pluginImage.height;
    image.format = MapPixelFormat(pluginImage.format);
    image.bitsPerPixel = pluginImage.bitsPerPixel;
    image.quality = pluginImage.quality;
    image.timestampUs = pluginImage.timestampUs;
    if (pluginImage.data != nullptr && pluginImage.dataLen > 0) {
        image.data.assign(pluginImage.data, pluginImage.data + pluginImage.dataLen);
    }

    plugin_->freeImage(handle_, &pluginImage);
    return RESULT_SUCCESS;
}

SensorCapabilities PluginAdapter::GetCapabilities() const
{
    const FpSensorInfo *info = plugin_->getInfo(handle_);
    SensorCapabilities caps;
    if (info == nullptr) {
        return caps;
    }
    caps.type = MapSensorType(info->type);
    caps.capabilityBits = info->capabilities;
    caps.navCenterX = info->navCenterX;
    caps.navCenterY = info->navCenterY;
    caps.navRadius = info->navRadius;
    caps.defaultBrightness = info->defaultBrightness;
    caps.defaultColor = info->defaultColor;
    return caps;
}

ResultCode PluginAdapter::SetIllumination(bool on)
{
    if (plugin_->setIllumination == nullptr) {
        return RESULT_OPERATION_NOT_SUPPORT;
    }
    return MapResult(plugin_->setIllumination(handle_, on ? 1 : 0));
}

ResultCode PluginAdapter::DetectDirty(bool &dirty)
{
    if (plugin_->detectDirty == nullptr) {
        return RESULT_OPERATION_NOT_SUPPORT;
    }
    int isDirty = 0;
    int ret = plugin_->detectDirty(handle_, &isDirty);
    dirty = (isDirty != 0);
    return MapResult(ret);
}

ResultCode PluginAdapter::EnterLowPower()
{
    if (plugin_->enterLowPower == nullptr) {
        return RESULT_OPERATION_NOT_SUPPORT;
    }
    return MapResult(plugin_->enterLowPower(handle_));
}

ResultCode PluginAdapter::ExitLowPower()
{
    if (plugin_->exitLowPower == nullptr) {
        return RESULT_OPERATION_NOT_SUPPORT;
    }
    return MapResult(plugin_->exitLowPower(handle_));
}

ResultCode PluginAdapter::Calibrate()
{
    if (plugin_->calibrate == nullptr) {
        return RESULT_OPERATION_NOT_SUPPORT;
    }
    return MapResult(plugin_->calibrate(handle_));
}

std::vector<IFingerprintSensorAdapter::ImageFormat> PluginAdapter::GetModuleInfo() const
{
    const FpSensorInfo *info = plugin_->getInfo(handle_);
    std::vector<ImageFormat> result;
    if (info == nullptr) {
        return result;
    }
    ImageFormat fmt;
    fmt.width = info->imageWidth;
    fmt.height = info->imageHeight;
    fmt.format = MapPixelFormat(info->pixelFormat);
    result.push_back(fmt);
    return result;
}

std::string PluginAdapter::GetVendorName() const
{
    const FpSensorInfo *info = plugin_->getInfo(handle_);
    if (info == nullptr || info->vendor == nullptr) {
        return {};
    }
    return std::string(info->vendor);
}

std::string PluginAdapter::GetModelName() const
{
    const FpSensorInfo *info = plugin_->getInfo(handle_);
    if (info == nullptr || info->model == nullptr) {
        return {};
    }
    return std::string(info->model);
}

std::string PluginAdapter::GetHardwareVersion() const
{
    const FpSensorInfo *info = plugin_->getInfo(handle_);
    if (info == nullptr || info->hardwareVersion == nullptr) {
        return {};
    }
    return std::string(info->hardwareVersion);
}

} // namespace OHOS::HDI::FingerprintAuth
