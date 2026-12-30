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

#include "hdf_device_manager.h"
#include "camera_common.h"
#include "camera_hardware.h"
#include "hdf_sensor_manager.h"

namespace OHOS::Camera {

IMPLEMENT_DEVICEMANAGER(HdfDeviceManager);

HdfDeviceManager::HdfDeviceManager()
    : cameraDev_(nullptr),
      metaDataCb_(nullptr),
      memoryType_(0)
{
    CAMERA_LOGD("HdfDeviceManager constructor");
}

HdfDeviceManager::~HdfDeviceManager()
{
    CAMERA_LOGD("HdfDeviceManager destructor");
    DestroyManager();
}

RetCode HdfDeviceManager::Init()
{
    CAMERA_LOGD("HdfDeviceManager::Init enter");
    std::vector<std::string> cameraIds;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        cameraDev_ = std::make_shared<CameraDev>();
        if (cameraDev_ == nullptr) {
            CAMERA_LOGE("Failed to create CameraDev");
            return RC_ERROR;
        }

        managerList_.clear();
        hardwareList_.clear();
        cameraIdList_.clear();
        for (const auto& hw : GetHdfCameraHardware()) {
            AddHardware(static_cast<CameraId>(hw.cameraId), hw.hardwareName);
            cameraIds.push_back(hw.hardwareName);
            cameraIdList_.push_back(static_cast<CameraId>(hw.cameraId));
        }
    }

    // Initialize driver adapter layer
    RetCode ret = CameraDev::Init(cameraIds);
    if (ret != RC_OK) {
        CAMERA_LOGE("CameraDev::Init failed");
        return RC_ERROR;
    }

    ret = CreateManager();
    if (ret != RC_OK) {
        CAMERA_LOGE("HdfDeviceManager::CreateManager failed in Init");
        return RC_ERROR;
    }

    CAMERA_LOGD("HdfDeviceManager::Init success");
    return RC_OK;
}

RetCode HdfDeviceManager::CreateManager()
{
    CAMERA_LOGD("HdfDeviceManager::CreateManager enter");
    std::lock_guard<std::mutex> lock(mtx_);

    if (cameraIdList_.empty()) {
        CAMERA_LOGW("No camera configured for HdfSensorManager");
        return RC_OK;
    }

    // One sensor manager owns all cameras, matching the ManagerId lookup semantics
    auto sensorManager = std::make_shared<HdfSensorManager>(cameraDev_, cameraIdList_);
    if (sensorManager == nullptr) {
        CAMERA_LOGE("Failed to create HdfSensorManager");
        return RC_ERROR;
    }
    RetCode ret = sensorManager->Init();
    if (ret != RC_OK) {
        CAMERA_LOGE("HdfSensorManager::Init failed");
        return RC_ERROR;
    }
    managerList_.push_back(sensorManager);

    CAMERA_LOGD("HdfDeviceManager::CreateManager success, camera count:%zu", cameraIdList_.size());
    return RC_OK;
}

RetCode HdfDeviceManager::DestroyManager()
{
    CAMERA_LOGD("HdfDeviceManager::DestroyManager enter");
    std::lock_guard<std::mutex> lock(mtx_);

    managerList_.clear();
    cameraIdList_.clear();
    hardwareList_.clear();
    cameraDev_ = nullptr;

    CAMERA_LOGD("HdfDeviceManager::DestroyManager success");
    return RC_OK;
}

std::shared_ptr<IManager> HdfDeviceManager::GetManager(ManagerId managerId)
{
    std::lock_guard<std::mutex> lock(mtx_);

    for (const auto& manager : managerList_) {
        if (manager != nullptr && manager->GetManagerId() == managerId) {
            return manager;
        }
    }

    CAMERA_LOGW("Manager not found for managerId: %d", managerId);
    return nullptr;
}

std::shared_ptr<IManager> HdfDeviceManager::GetManager(CameraId cameraId, ManagerId managerId)
{
    std::lock_guard<std::mutex> lock(mtx_);

    for (auto& manager : managerList_) {
        if (manager == nullptr || manager->GetManagerId() != managerId) {
            continue;
        }
        auto sensorManager = std::static_pointer_cast<HdfSensorManager>(manager);
        if (sensorManager != nullptr && sensorManager->HasCamera(cameraId)) {
            return manager;
        }
    }
    CAMERA_LOGW("Manager not found for cameraId: %d managerId: %d", cameraId, managerId);
    return nullptr;
}

std::shared_ptr<ISensor> HdfDeviceManager::GetSensor(CameraId cameraId)
{
    std::lock_guard<std::mutex> lock(mtx_);

    for (auto& manager : managerList_) {
        auto sensorManager = std::static_pointer_cast<HdfSensorManager>(manager);
        if (sensorManager == nullptr || !sensorManager->HasCamera(cameraId)) {
            continue;
        }
        auto sensor = sensorManager->GetSensor(cameraId);
        if (sensor != nullptr) {
            return sensor;
        }
    }

    CAMERA_LOGW("Sensor not found for cameraId: %d", cameraId);
    return nullptr;
}

std::shared_ptr<IController> HdfDeviceManager::GetController(
    CameraId cameraId, ManagerId managerId, ControllerId controllerId)
{
    std::lock_guard<std::mutex> lock(mtx_);

    if (managerId != DM_M_SENSOR) {
        CAMERA_LOGW("Controller not found for camera:%d manager:%d controller:%d",
                    cameraId, managerId, controllerId);
        return nullptr;
    }
    for (auto& manager : managerList_) {
        auto sensorManager = std::static_pointer_cast<HdfSensorManager>(manager);
        if (sensorManager == nullptr || !sensorManager->HasCamera(cameraId)) {
            continue;
        }
        auto controller = sensorManager->GetCameraController(cameraId, controllerId);
        if (controller != nullptr) {
            return controller;
        }
    }

    CAMERA_LOGW("Controller not found for camera:%d manager:%d controller:%d",
                cameraId, managerId, controllerId);
    return nullptr;
}

RetCode HdfDeviceManager::PowerUp(CameraId cameraId)
{
    CAMERA_LOGD("HdfDeviceManager::PowerUp cameraId:%d", cameraId);
    
    if (cameraDev_ == nullptr) {
        CAMERA_LOGE("cameraDev_ is nullptr");
        return RC_ERROR;
    }

    std::string hardwareName = CameraIdToHardware(cameraId, DM_M_SENSOR);
    if (hardwareName.empty()) {
        CAMERA_LOGE("Failed to get hardware name for cameraId:%d", cameraId);
        return RC_ERROR;
    }

    RetCode ret = cameraDev_->PowerUp(hardwareName, 0);
    if (ret != RC_OK) {
        CAMERA_LOGE("CameraDev::PowerUp failed for %s", hardwareName.c_str());
        return RC_ERROR;
    }

    return RC_OK;
}

RetCode HdfDeviceManager::PowerDown(CameraId cameraId)
{
    CAMERA_LOGD("HdfDeviceManager::PowerDown cameraId:%d", cameraId);

    if (cameraDev_ == nullptr) {
        CAMERA_LOGE("cameraDev_ is nullptr");
        return RC_ERROR;
    }

    std::string hardwareName = CameraIdToHardware(cameraId, DM_M_SENSOR);
    if (hardwareName.empty()) {
        CAMERA_LOGE("Failed to get hardware name for cameraId:%d", cameraId);
        return RC_ERROR;
    }

    RetCode ret = cameraDev_->PowerDown(hardwareName, 0);
    if (ret != RC_OK) {
        CAMERA_LOGE("CameraDev::PowerDown failed for %s", hardwareName.c_str());
        return RC_ERROR;
    }

    return RC_OK;
}

std::vector<CameraId> HdfDeviceManager::GetCameraId()
{
    std::lock_guard<std::mutex> lock(mtx_);
    return cameraIdList_;
}

CameraId HdfDeviceManager::HardwareToCameraId(std::string hardwareName)
{
    std::lock_guard<std::mutex> lock(mtx_);

    for (const auto& hw : hardwareList_) {
        if (hw.hardwareName == hardwareName) {
            return hw.cameraId;
        }
    }

    CAMERA_LOGW("Hardware %s not found in list", hardwareName.c_str());
    return CAMERA_MAX;
}

RetCode HdfDeviceManager::SetFlashlight(FlashMode flashMode, bool enable, CameraId cameraId)
{
    (void)flashMode;
    (void)enable;
    (void)cameraId;
    CAMERA_LOGD("HdfDeviceManager::SetFlashlight - not supported for virtual camera");
    return RC_OK;
}

void HdfDeviceManager::Configure(std::shared_ptr<CameraMetadata> meta)
{
    std::lock_guard<std::mutex> lock(mtx_);
    for (auto& manager : managerList_) {
        if (manager) {
            manager->Configure(meta);
        }
    }
}

void HdfDeviceManager::SetMetaDataCallBack(const MetaDataCb cb, CameraId cameraId)
{
    std::lock_guard<std::mutex> lock(mtx_);
    metaDataCb_ = cb;
    CAMERA_LOGD("MetaDataCallBack set for cameraId:%d", cameraId);
}

void HdfDeviceManager::SetAbilityMetaDataTag(std::vector<int32_t> abilityMetaDataTag)
{
    std::lock_guard<std::mutex> lock(mtx_);
    abilityMetaDataTag_ = abilityMetaDataTag;
    CAMERA_LOGD("AbilityMetaDataTag set, size:%zu", abilityMetaDataTag.size());
}

void HdfDeviceManager::SetMemoryType(uint8_t &memType)
{
    std::lock_guard<std::mutex> lock(mtx_);
    memoryType_ = memType;
    if (cameraDev_) {
        cameraDev_->SetMemoryType(memType);
    }
    CAMERA_LOGD("MemoryType set to:%d", memType);
}

RetCode HdfDeviceManager::CreateController(CameraId cameraId, std::shared_ptr<IManager> manager, ManagerId managerId)
{
    (void)cameraId;
    (void)manager;
    (void)managerId;
    // Controller creation is handled by individual managers
    return RC_OK;
}

RetCode HdfDeviceManager::DestroyController()
{
    // Controller destruction is handled by individual managers
    return RC_OK;
}

bool HdfDeviceManager::CheckManagerList(ManagerId managerId)
{
    for (const auto& manager : managerList_) {
        if (manager && manager->GetManagerId() == managerId) {
            return true;
        }
    }
    return false;
}

bool HdfDeviceManager::CheckCameraIdList(CameraId cameraId)
{
    return std::find(cameraIdList_.begin(), cameraIdList_.end(), cameraId) != cameraIdList_.end();
}

std::string HdfDeviceManager::CameraIdToHardware(CameraId cameraId, ManagerId managerId)
{
    for (const auto& hw : hardwareList_) {
        if (hw.cameraId == cameraId && hw.managerId == managerId) {
            return hw.hardwareName;
        }
    }
    return "";
}

CameraId HdfDeviceManager::ReturnEnableCameraId(std::string hardwareName)
{
    return HardwareToCameraId(hardwareName);
}

void HdfDeviceManager::AddHardware(CameraId id, const std::string hardwareName)
{
    HardwareConfiguration hw;
    hw.cameraId = id;
    hw.managerId = DM_M_SENSOR;
    hw.controllerId = DM_C_SENSOR;
    hw.hardwareName = hardwareName;
    hardwareList_.push_back(hw);
    CAMERA_LOGD("Added hardware: %s for cameraId:%d", hardwareName.c_str(), id);
}

std::shared_ptr<IDeviceManager> CreateHdfRouteBDeviceManager()
{
    return HdfDeviceManager::createInstance();
}

} // namespace OHOS::Camera
