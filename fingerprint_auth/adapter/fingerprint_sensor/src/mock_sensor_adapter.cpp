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

#include "mock_sensor_adapter.h"

#include <utility>

#include "fingerprint_log.h"

namespace OHOS::HDI::FingerprintAuth {

namespace {
constexpr uint8_t MOCK_PIXEL_VALUE = 0x80;
constexpr uint8_t BITS_PER_PIXEL_GRAY8 = 8;
constexpr uint8_t MOCK_IMAGE_QUALITY = 50;
} // namespace

MockSensorAdapter::MockSensorAdapter(SensorType type, std::string modelName, uint32_t imageWidth, uint32_t imageHeight)
    : type_(type), modelName_(std::move(modelName)), imageWidth_(imageWidth), imageHeight_(imageHeight)
{
}

ResultCode MockSensorAdapter::Init()
{
    LOG_INFO("MockSensorAdapter Init");
    initialized_ = true;
    return RESULT_SUCCESS;
}

void MockSensorAdapter::Release()
{
    LOG_INFO("MockSensorAdapter Release");
    initialized_ = false;
}

ResultCode MockSensorAdapter::TestConnect()
{
    return RESULT_SUCCESS;
}

ResultCode MockSensorAdapter::DetectFinger(int32_t &result)
{
    /* Always report finger present so the schedule state machine can proceed in test builds. */
    result = 1;
    return RESULT_SUCCESS;
}

ResultCode MockSensorAdapter::CaptureImage(SensorImage &image)
{
    if (!initialized_) {
        LOG_ERROR("MockSensorAdapter not initialized");
        return RESULT_NEED_INIT;
    }
    image.width = imageWidth_;
    image.height = imageHeight_;
    image.format = PixelFormat::GRAY8;
    image.bitsPerPixel = BITS_PER_PIXEL_GRAY8;
    image.quality = MOCK_IMAGE_QUALITY;
    image.timestampUs = 0;
    image.data.assign(static_cast<size_t>(imageWidth_) * imageHeight_, MOCK_PIXEL_VALUE);
    return RESULT_SUCCESS;
}

std::vector<IFingerprintSensorAdapter::ImageFormat> MockSensorAdapter::GetModuleInfo() const
{
    ImageFormat fmt;
    fmt.width = imageWidth_;
    fmt.height = imageHeight_;
    fmt.format = PixelFormat::GRAY8;
    return {fmt};
}

SensorCapabilities MockSensorAdapter::GetCapabilities() const
{
    SensorCapabilities caps;
    caps.type = type_;
    caps.capabilityBits = CAP_FINGER_DETECT | CAP_CAPTURE_IMAGE;
    return caps;
}

std::string MockSensorAdapter::GetVendorName() const
{
    return "mock";
}

std::string MockSensorAdapter::GetModelName() const
{
    return modelName_;
}

} // namespace OHOS::HDI::FingerprintAuth
