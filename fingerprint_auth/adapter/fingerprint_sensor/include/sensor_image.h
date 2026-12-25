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

#ifndef SENSOR_IMAGE_H
#define SENSOR_IMAGE_H

#include <cstdint>
#include <vector>

#include "sensor_capabilities.h"

namespace OHOS::HDI::FingerprintAuth {

struct SensorImage {
    uint32_t width = 0;
    uint32_t height = 0;
    PixelFormat format = PixelFormat::GRAY8;
    uint8_t bitsPerPixel = 8;
    uint8_t quality = 0;
    uint64_t timestampUs = 0;
    std::vector<uint8_t> data;
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // SENSOR_IMAGE_H
