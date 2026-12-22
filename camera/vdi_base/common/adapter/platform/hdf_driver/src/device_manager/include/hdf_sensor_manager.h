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

#ifndef HOS_CAMERA_HDF_SENSOR_MANAGER_H
#define HOS_CAMERA_HDF_SENSOR_MANAGER_H

#include <memory>
#include <mutex>
#include "imanager.h"
#include "isensor.h"
#include "icontroller.h"
#include "camera_dev.h"
#include "device_manager_adapter.h"
#include "v4l2_common.h"

namespace OHOS::Camera {

class HdfSensor;
class HdfSensorController;

class HdfSensorManager : public IManager {
public:
    explicit HdfSensorManager(std::shared_ptr<CameraDev> cameraDev);
    virtual ~HdfSensorManager();

    RetCode Init();
    std::shared_ptr<ISensor> GetSensor() const;
    std::shared_ptr<IController> GetController(ControllerId controllerId) override;
    ManagerId GetManagerId() { return DM_M_SENSOR; }

    // IManager pure virtual implementation
    void Configure(std::shared_ptr<CameraMetadata> meta) override;

    void SetCameraId(CameraId cameraId) { cameraId_ = cameraId; }
    CameraId GetCameraId() const { return cameraId_; }

private:
    RetCode CreateSensor();
    RetCode CreateController();

    std::shared_ptr<CameraDev> cameraDev_;
    std::shared_ptr<HdfSensor> sensor_;
    std::shared_ptr<HdfSensorController> controller_;
    CameraId cameraId_;
    std::mutex mtx_;
};

class HdfSensor : public ISensor {
public:
    explicit HdfSensor(std::shared_ptr<CameraDev> cameraDev, CameraId cameraId);
    virtual ~HdfSensor() = default;

    // ISensor pure virtual: void Init(CameraMetadata&) - no-op for virtual camera
    void Init(CameraMetadata& camera_meta_data) override { (void)camera_meta_data; }

    // HDF-specific init/power methods (not overrides of ISensor)
    RetCode Init();
    RetCode PowerUp();
    RetCode PowerDown();

private:
    std::shared_ptr<CameraDev> cameraDev_;
    CameraId cameraId_;
};

class HdfSensorController : public IController {
public:
    explicit HdfSensorController(std::shared_ptr<CameraDev> cameraDev, CameraId cameraId);
    virtual ~HdfSensorController() = default;

    RetCode Init() override;
    RetCode Configure(std::shared_ptr<CameraMetadata> meta) override;

    // IController pure virtual implementations
    void SetAbilityMetaDataTag(std::vector<int32_t> abilityMetaDataTag) override
    {
        (void)abilityMetaDataTag;
    }
    RetCode GetAbilityMetaData(std::shared_ptr<CameraMetadata> meta) override
    {
        (void)meta;
        return RC_OK;
    }

    // HDF-specific power methods (not overrides of IController)
    RetCode PowerUp();
    RetCode PowerDown();

    RetCode Start(int buffCont, DeviceFormat& format);
    RetCode Stop();
    RetCode Flush(int32_t streamId);
    RetCode CreateBuffers();
    RetCode SendFrameBuffer(std::shared_ptr<FrameSpec> buffer);
    void SetNodeCallBack(const NodeBufferCb cb);

private:
    std::string ResolveHardwareName() const;
    void BufferCallback(std::shared_ptr<FrameSpec> buffer);

    std::shared_ptr<CameraDev> cameraDev_;
    CameraId cameraId_;
    std::mutex streamLock_;
    bool streamOn_ = false;
    int buffCont_ = 0;
    int pendingEnqueue_ = 0;
    NodeBufferCb nodeBufferCb_ = nullptr;
};

} // namespace OHOS::Camera

#endif // HOS_CAMERA_HDF_SENSOR_MANAGER_H
