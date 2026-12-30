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

#include "create_devicemanager_factory.h"
#include "camera.h"

namespace OHOS::Camera {

std::string deviceName = "HdfDeviceManager";

IDeviceManager::IDeviceManager()
{
    CAMERA_LOGD("IDeviceManager (HDF) created");
}

IDeviceManager::~IDeviceManager()
{
    CAMERA_LOGD("IDeviceManager (HDF) destroyed");
}

std::shared_ptr<IDeviceManager> IDeviceManager::GetInstance()
{
    static std::shared_ptr<IDeviceManager> deviceManager = nullptr;
    if (deviceManager == nullptr) {
        deviceManager = GetDeviceManagerFactory.GetDeviceManagerByName(deviceName);
        CAMERA_LOGD("IDeviceManager::GetInstance created HDF device manager");
    }
    return deviceManager;
}

} // namespace OHOS::Camera
