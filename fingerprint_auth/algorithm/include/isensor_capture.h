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

#ifndef ISENSOR_CAPTURE_H
#define ISENSOR_CAPTURE_H

#include <cstdint>

#include "common_define.h"
#include "sensor_capabilities.h"
#include "sensor_image.h"

namespace OHOS::HDI::FingerprintAuth {

/* Sensor capture interface. */
class ISensorCapture {
public:
    virtual ~ISensorCapture() = default;

    virtual ResultCode Init() = 0;
    virtual void Release() = 0;
    virtual ResultCode TestConnect() = 0;
    virtual ResultCode DetectFinger(int32_t &result) = 0;
    virtual ResultCode CaptureImage(SensorImage &image) = 0;

    /* Capability metadata; every adapter must report its type and supported features. */
    virtual SensorCapabilities GetCapabilities() const = 0;

    /* Optional capabilities: base defaults return NOT_SUPPORT so legacy adapters compile unchanged. */
    virtual ResultCode SetIllumination(bool on)
    {
        (void)on;
        return RESULT_OPERATION_NOT_SUPPORT;
    }

    virtual ResultCode DetectDirty(bool &dirty)
    {
        (void)dirty;
        return RESULT_OPERATION_NOT_SUPPORT;
    }
    virtual ResultCode EnterLowPower()
    {
        return RESULT_OPERATION_NOT_SUPPORT;
    }
    virtual ResultCode ExitLowPower()
    {
        return RESULT_OPERATION_NOT_SUPPORT;
    }
    virtual ResultCode Calibrate()
    {
        return RESULT_OPERATION_NOT_SUPPORT;
    }
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // ISENSOR_CAPTURE_H
