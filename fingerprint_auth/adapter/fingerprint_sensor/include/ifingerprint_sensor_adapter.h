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

#ifndef IFINGERPRINT_SENSOR_ADAPTER_H
#define IFINGERPRINT_SENSOR_ADAPTER_H

#include <memory>
#include <string>
#include <vector>

#include "common_define.h"
#include "isensor_capture.h"
#include "sensor_capabilities.h"

namespace OHOS::HDI::FingerprintAuth {

/*
 * Fingerprint sensor adapter interface extending ISensorCapture with sensor-specific metadata.
 */
class IFingerprintSensorAdapter : public ISensorCapture {
public:
    struct ImageFormat {
        uint32_t width = 0;
        uint32_t height = 0;
        PixelFormat format = PixelFormat::GRAY8;
    };

    using FingerImage = SensorImage;

    static std::unique_ptr<IFingerprintSensorAdapter> Create();

    ~IFingerprintSensorAdapter() override = default;

    virtual std::vector<ImageFormat> GetModuleInfo() const = 0;

    /* Vendor/model metadata for GetProperty reporting, logging and SA upload. */
    virtual std::string GetVendorName() const = 0;
    virtual std::string GetModelName() const = 0;
    virtual std::string GetHardwareVersion() const { return {}; }
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // IFINGERPRINT_SENSOR_ADAPTER_H
