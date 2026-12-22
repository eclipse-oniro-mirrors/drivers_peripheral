/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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

#include "camera_hardware.h"

namespace OHOS::Camera {
namespace {
/*
 * Hardware configuration table for the HDF Route B camera driver.
 * The hardwareName "camera0" matches the deviceName registered by the
 * kernel-side MIPI V4L2 bridge camera driver and the HDF camera config.
 */
const std::vector<HardwareConfiguration> HDF_CAMERA_HARDWARE = {
    {CAMERA_FIRST, DM_M_SENSOR, DM_C_SENSOR, (std::string) "camera0"},
};
} // namespace

const std::vector<HardwareConfiguration>& GetHdfCameraHardware()
{
    return HDF_CAMERA_HARDWARE;
}
} // namespace OHOS::Camera
