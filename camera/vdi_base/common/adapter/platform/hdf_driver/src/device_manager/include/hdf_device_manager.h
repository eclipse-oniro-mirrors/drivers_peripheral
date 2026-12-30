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

#ifndef HOS_CAMERA_HDF_DEVICE_MANAGER_H
#define HOS_CAMERA_HDF_DEVICE_MANAGER_H

#include <iostream>
#include <vector>
#include <set>
#include <algorithm>
#include <mutex>
#include <memory>
#include "create_devicemanager_factory.h"
#include "icontroller.h"
#include "idevice_manager.h"
#include "imanager.h"
#include "camera_dev.h"
#include "device_manager_adapter.h"

namespace OHOS::Camera {

class HdfDeviceManager : public IDeviceManager {
    DECLARE_DEVICEMANAGER(HdfDeviceManager)
public:
    HdfDeviceManager();
    virtual ~HdfDeviceManager();

    // IDeviceManager interface implementation
    std::shared_ptr<IManager> GetManager(ManagerId managerId) override;
    std::shared_ptr<ISensor> GetSensor(CameraId cameraId) override;
    RetCode CreateManager() override;
    RetCode DestroyManager() override;
    RetCode Init() override;
    std::shared_ptr<IController> GetController(CameraId cameraId, ManagerId managerId,
                                              ControllerId controllerId) override;
    RetCode PowerUp(CameraId cameraId) override;
    RetCode PowerDown(CameraId cameraId) override;
    std::vector<CameraId> GetCameraId() override;
    CameraId HardwareToCameraId(std::string hardwareName) override;

    // IDeviceManager pure virtual implementations
    RetCode SetFlashlight(FlashMode flashMode, bool enable, CameraId cameraId = CAMERA_MAX) override;
    void Configure(std::shared_ptr<CameraMetadata> meta) override;

    // Additional HDF-specific methods
    std::shared_ptr<IManager> GetManager(CameraId cameraId, ManagerId managerId);
    void SetMetaDataCallBack(const MetaDataCb cb, CameraId cameraId = CAMERA_MAX);
    void SetAbilityMetaDataTag(std::vector<int32_t> abilityMetaDataTag);
    void SetMemoryType(uint8_t &memType);

private:
    RetCode CreateController(CameraId cameraId, std::shared_ptr<IManager> manager, ManagerId managerId);
    RetCode DestroyController();
    bool CheckManagerList(ManagerId managerId);
    bool CheckCameraIdList(CameraId cameraId);
    std::string CameraIdToHardware(CameraId cameraId, ManagerId managerId);
    CameraId ReturnEnableCameraId(std::string hardwareName);
    void AddHardware(CameraId id, const std::string hardwareName);

    std::shared_ptr<CameraDev> cameraDev_;
    std::vector<HardwareConfiguration> hardwareList_;
    std::vector<std::shared_ptr<IManager>> managerList_;
    std::vector<CameraId> cameraIdList_;
    std::mutex mtx_;
    MetaDataCb metaDataCb_;
    std::vector<int32_t> abilityMetaDataTag_;
    uint8_t memoryType_;
};

} // namespace OHOS::Camera

#endif // HOS_CAMERA_HDF_DEVICE_MANAGER_H
