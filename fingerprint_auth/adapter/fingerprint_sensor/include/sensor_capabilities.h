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

#ifndef SENSOR_CAPABILITIES_H
#define SENSOR_CAPABILITIES_H

#include <cstdint>

namespace OHOS::HDI::FingerprintAuth {

enum class SensorType : uint8_t {
    UNKNOWN    = 0,
    CAPACITIVE = 1,
    OPTICAL    = 2,
    ULTRASONIC = 3,
};

enum class PixelFormat : uint8_t {
    UNKNOWN = 0,
    GRAY8   = 1,
    RAW8    = 2,
    RAW16   = 3,
    Y8      = 4,
};

enum SensorCapability : uint32_t {
    CAP_NONE             = 0,
    CAP_FINGER_DETECT    = 1U << 0,
    CAP_CAPTURE_IMAGE    = 1U << 1,
    CAP_ILLUMINATION     = 1U << 2,
    CAP_DIRTY_DETECT     = 1U << 3,
    CAP_IMAGE_QUALITY    = 1U << 4,
    CAP_NAVIGATION       = 1U << 5,
    CAP_HEART_RATE       = 1U << 6,
    CAP_DEAD_PIXEL_CALIB = 1U << 7,
    CAP_LOW_POWER_DETECT = 1U << 8,
};

struct SensorCapabilities {
    SensorType type = SensorType::UNKNOWN;
    uint32_t capabilityBits = CAP_NONE;
    uint16_t navCenterX = 0;
    uint16_t navCenterY = 0;
    uint16_t navRadius = 0;
    uint8_t defaultBrightness = 0;
    uint32_t defaultColor = 0;
};

inline bool HasCapability(const SensorCapabilities &caps, SensorCapability cap)
{
    return (caps.capabilityBits & static_cast<uint32_t>(cap)) != 0;
}

} // namespace OHOS::HDI::FingerprintAuth

#endif // SENSOR_CAPABILITIES_H
