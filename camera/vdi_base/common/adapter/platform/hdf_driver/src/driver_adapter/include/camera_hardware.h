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

#ifndef HOS_CAMERA_HDF_HARDWARE_H
#define HOS_CAMERA_HDF_HARDWARE_H

#include "device_manager_adapter.h"

namespace OHOS::Camera {
/*
 * Hardware configuration for the HDF camera driver.
 *
 * Deliberately exposed through a uniquely named accessor instead of a global
 * variable named `hardware`: the board V4L2 device manager library exports
 * OHOS::Camera::hardware with a different table, and the dynamic linker would
 * otherwise interpose that definition into the HDF adapter.
 */
const std::vector<HardwareConfiguration>& GetHdfCameraHardware();
} // namespace OHOS::Camera
#endif // HOS_CAMERA_HDF_HARDWARE_H
