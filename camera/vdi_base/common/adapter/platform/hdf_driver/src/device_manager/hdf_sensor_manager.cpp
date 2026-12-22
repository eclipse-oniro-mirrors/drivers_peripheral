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

#include "hdf_sensor_manager.h"
#include "camera_common.h"
#include "camera_hardware.h"
#include "image_buffer.h"
#include <sys/time.h>

namespace {
constexpr int HDF_STREAM_DEV_TYPE = 6;
}

namespace OHOS::Camera {

// HdfSensorManager implementation
HdfSensorManager::HdfSensorManager(std::shared_ptr<CameraDev> cameraDev)
    : cameraDev_(cameraDev),
      sensor_(nullptr),
      controller_(nullptr),
      cameraId_(CAMERA_MAX)
{
    CAMERA_LOGD("HdfSensorManager constructor");
}

HdfSensorManager::~HdfSensorManager()
{
    CAMERA_LOGD("HdfSensorManager destructor");
    sensor_ = nullptr;
    controller_ = nullptr;
}

RetCode HdfSensorManager::Init()
{
    CAMERA_LOGD("HdfSensorManager::Init enter");
    std::lock_guard<std::mutex> lock(mtx_);

    RetCode ret = CreateSensor();
    if (ret != RC_OK) {
        CAMERA_LOGE("CreateSensor failed");
        return RC_ERROR;
    }

    ret = CreateController();
    if (ret != RC_OK) {
        CAMERA_LOGE("CreateController failed");
        return RC_ERROR;
    }

    CAMERA_LOGD("HdfSensorManager::Init success");
    return RC_OK;
}

void HdfSensorManager::Configure(std::shared_ptr<CameraMetadata> meta)
{
    if (controller_ != nullptr) {
        controller_->Configure(meta);
    }
}

std::shared_ptr<ISensor> HdfSensorManager::GetSensor() const
{
    return sensor_;
}

std::shared_ptr<IController> HdfSensorManager::GetController(ControllerId controllerId)
{
    if (controllerId == DM_C_SENSOR) {
        return controller_;
    }
    return nullptr;
}

RetCode HdfSensorManager::CreateSensor()
{
    sensor_ = std::make_shared<HdfSensor>(cameraDev_, cameraId_);
    if (sensor_ == nullptr) {
        CAMERA_LOGE("Failed to create HdfSensor");
        return RC_ERROR;
    }
    return sensor_->Init();
}

RetCode HdfSensorManager::CreateController()
{
    controller_ = std::make_shared<HdfSensorController>(cameraDev_, cameraId_);
    if (controller_ == nullptr) {
        CAMERA_LOGE("Failed to create HdfSensorController");
        return RC_ERROR;
    }
    return controller_->Init();
}

// HdfSensor implementation
HdfSensor::HdfSensor(std::shared_ptr<CameraDev> cameraDev, CameraId cameraId)
    : cameraDev_(cameraDev),
      cameraId_(cameraId)
{
    CAMERA_LOGD("HdfSensor constructor for cameraId:%d", cameraId);
}

RetCode HdfSensor::Init()
{
    CAMERA_LOGD("HdfSensor::Init for cameraId:%d", cameraId_);
    return RC_OK;
}

RetCode HdfSensor::PowerUp()
{
    CAMERA_LOGD("HdfSensor::PowerUp for cameraId:%d", cameraId_);
    
    if (cameraDev_ == nullptr) {
        CAMERA_LOGE("cameraDev_ is nullptr");
        return RC_ERROR;
    }

    // Get hardware name from cameraId
    std::string hardwareName;
    for (const auto& hw : GetHdfCameraHardware()) {
        if (hw.cameraId == cameraId_) {
            hardwareName = hw.hardwareName;
            break;
        }
    }

    if (hardwareName.empty()) {
        CAMERA_LOGE("Hardware name not found for cameraId:%d", cameraId_);
        return RC_ERROR;
    }

    return cameraDev_->PowerUp(hardwareName, 0);
}

RetCode HdfSensor::PowerDown()
{
    CAMERA_LOGD("HdfSensor::PowerDown for cameraId:%d", cameraId_);

    if (cameraDev_ == nullptr) {
        CAMERA_LOGE("cameraDev_ is nullptr");
        return RC_ERROR;
    }

    // Get hardware name from cameraId
    std::string hardwareName;
    for (const auto& hw : GetHdfCameraHardware()) {
        if (hw.cameraId == cameraId_) {
            hardwareName = hw.hardwareName;
            break;
        }
    }

    if (hardwareName.empty()) {
        CAMERA_LOGE("Hardware name not found for cameraId:%d", cameraId_);
        return RC_ERROR;
    }

    return cameraDev_->PowerDown(hardwareName, 0);
}

// HdfSensorController implementation
HdfSensorController::HdfSensorController(std::shared_ptr<CameraDev> cameraDev, CameraId cameraId)
    : cameraDev_(cameraDev),
      cameraId_(cameraId)
{
    CAMERA_LOGD("HdfSensorController constructor for cameraId:%d", cameraId);
}

RetCode HdfSensorController::Init()
{
    CAMERA_LOGD("HdfSensorController::Init for cameraId:%d", cameraId_);
    return RC_OK;
}

RetCode HdfSensorController::PowerUp()
{
    CAMERA_LOGD("HdfSensorController::PowerUp for cameraId:%d", cameraId_);
    
    if (cameraDev_ == nullptr) {
        CAMERA_LOGE("cameraDev_ is nullptr");
        return RC_ERROR;
    }

    // Get hardware name from cameraId
    std::string hardwareName;
    for (const auto& hw : GetHdfCameraHardware()) {
        if (hw.cameraId == cameraId_) {
            hardwareName = hw.hardwareName;
            break;
        }
    }

    if (hardwareName.empty()) {
        CAMERA_LOGE("Hardware name not found for cameraId:%d", cameraId_);
        return RC_ERROR;
    }

    return cameraDev_->PowerUp(hardwareName, 0);
}

RetCode HdfSensorController::PowerDown()
{
    CAMERA_LOGD("HdfSensorController::PowerDown for cameraId:%d", cameraId_);

    if (cameraDev_ == nullptr) {
        CAMERA_LOGE("cameraDev_ is nullptr");
        return RC_ERROR;
    }

    // Get hardware name from cameraId
    std::string hardwareName;
    for (const auto& hw : GetHdfCameraHardware()) {
        if (hw.cameraId == cameraId_) {
            hardwareName = hw.hardwareName;
            break;
        }
    }

    if (hardwareName.empty()) {
        CAMERA_LOGE("Hardware name not found for cameraId:%d", cameraId_);
        return RC_ERROR;
    }

    return cameraDev_->PowerDown(hardwareName, 0);
}

RetCode HdfSensorController::Configure(std::shared_ptr<CameraMetadata> meta)
{
    CAMERA_LOGD("HdfSensorController::Configure for cameraId:%d", cameraId_);
    
    if (cameraDev_ == nullptr) {
        CAMERA_LOGE("cameraDev_ is nullptr");
        return RC_ERROR;
    }

    if (meta == nullptr) {
        CAMERA_LOGW("metadata is nullptr, nothing to configure");
        return RC_OK;
    }

    // Get hardware name from cameraId
    std::string hardwareName;
    for (const auto& hw : GetHdfCameraHardware()) {
        if (hw.cameraId == cameraId_) {
            hardwareName = hw.hardwareName;
            break;
        }
    }

    if (hardwareName.empty()) {
        CAMERA_LOGE("Hardware name not found for cameraId:%d", cameraId_);
        return RC_ERROR;
    }

    CAMERA_LOGD("Configure completed for camera:%s", hardwareName.c_str());
    return RC_OK;
}

std::string HdfSensorController::ResolveHardwareName() const
{
    for (const auto& hw : GetHdfCameraHardware()) {
        if (hw.cameraId == cameraId_) {
            return hw.hardwareName;
        }
    }
    return "";
}

RetCode HdfSensorController::Start(int buffCont, DeviceFormat& format)
{
    std::lock_guard<std::mutex> lock(streamLock_);
    if (cameraDev_ == nullptr) {
        return RC_ERROR;
    }
    std::string hardwareName = ResolveHardwareName();
    if (hardwareName.empty()) {
        CAMERA_LOGE("Start: no hardware for cameraId:%d", cameraId_);
        return RC_ERROR;
    }
    if (streamOn_) {
        CAMERA_LOGI("HdfSensorController::Start already running for %s, skip reconfiguration",
            hardwareName.c_str());
        return RC_OK;
    }

    RetCode rc = cameraDev_->Start(hardwareName);
    if (rc != RC_OK) {
        CAMERA_LOGE("CameraDev::Start failed for %s", hardwareName.c_str());
        return RC_ERROR;
    }

    CameraCtrl ctrl {};
    ctrl.fmtdesc.width = format.fmtdesc.width;
    ctrl.fmtdesc.height = format.fmtdesc.height;
    ctrl.fmtdesc.pixelFormat = format.fmtdesc.pixelformat;
    rc = cameraDev_->ConfigSys(hardwareName, HDF_STREAM_DEV_TYPE, CMD_CAMERA_SET_FORMAT, ctrl);
    if (rc != RC_OK) {
        CAMERA_LOGW("ConfigSys SET_FORMAT rc=%d, continuing", rc);
    }

    CameraCtrl actual {};
    actual.control.id = 0;
    RetCode getRc = cameraDev_->ConfigSys(hardwareName, HDF_STREAM_DEV_TYPE, CMD_CAMERA_GET_FORMAT, actual);
    if (getRc == RC_OK && actual.fmtdesc.width > 0 && actual.fmtdesc.height > 0) {
        format.fmtdesc.width = actual.fmtdesc.width;
        format.fmtdesc.height = actual.fmtdesc.height;
        CAMERA_LOGI("HdfSensorController::Start actual stream format %ux%u",
            format.fmtdesc.width, format.fmtdesc.height);
    } else {
        CAMERA_LOGW("ConfigSys GET_FORMAT rc=%d, keep requested %ux%u",
            getRc, format.fmtdesc.width, format.fmtdesc.height);
    }

    buffCont_ = buffCont;
    pendingEnqueue_ = buffCont;
    streamOn_ = true;
    rc = cameraDev_->ReqBuffers(hardwareName, HDF_STREAM_DEV_TYPE, static_cast<unsigned int>(buffCont));
    if (rc != RC_OK) {
        CAMERA_LOGE("ReqBuffers failed count=%d", buffCont);
        streamOn_ = false;
        return RC_ERROR;
    }
    CAMERA_LOGI("HdfSensorController::Start %s buffers=%d", hardwareName.c_str(), buffCont);
    return RC_OK;
}

RetCode HdfSensorController::Stop()
{
    std::lock_guard<std::mutex> lock(streamLock_);
    if (cameraDev_ == nullptr || !streamOn_) {
        return RC_OK;
    }
    std::string hardwareName = ResolveHardwareName();
    if (hardwareName.empty()) {
        return RC_ERROR;
    }
    (void)cameraDev_->StopStream(hardwareName, HDF_STREAM_DEV_TYPE);
    (void)cameraDev_->ReleaseBuffers(hardwareName, HDF_STREAM_DEV_TYPE);
    (void)cameraDev_->Stop(hardwareName);
    streamOn_ = false;
    buffCont_ = 0;
    pendingEnqueue_ = 0;
    CAMERA_LOGI("HdfSensorController::Stop %s", hardwareName.c_str());
    return RC_OK;
}

RetCode HdfSensorController::Flush(int32_t streamId)
{
    (void)streamId;
    if (cameraDev_ == nullptr) {
        return RC_ERROR;
    }
    std::string hardwareName = ResolveHardwareName();
    if (hardwareName.empty()) {
        return RC_ERROR;
    }
    return cameraDev_->Flush(hardwareName);
}

RetCode HdfSensorController::CreateBuffers()
{
#ifdef BATCH_CREATE_BUFFERS
    std::string hardwareName = ResolveHardwareName();
    if (hardwareName.empty() || cameraDev_ == nullptr) {
        return RC_ERROR;
    }
    RetCode rc = cameraDev_->StartStream(hardwareName, HDF_STREAM_DEV_TYPE);
    return rc;
#else
    return RC_OK;
#endif
}

RetCode HdfSensorController::SendFrameBuffer(std::shared_ptr<FrameSpec> buffer)
{
    if (cameraDev_ == nullptr || buffer == nullptr) {
        return RC_ERROR;
    }
    std::string hardwareName = ResolveHardwareName();
    if (hardwareName.empty()) {
        return RC_ERROR;
    }

    std::lock_guard<std::mutex> lock(streamLock_);
    RetCode ret = RC_OK;
#ifndef BATCH_CREATE_BUFFERS
    if (pendingEnqueue_ > 0) {
        ret = cameraDev_->CreatBuffer(hardwareName, HDF_STREAM_DEV_TYPE, buffer);
        if (ret != RC_OK) {
            CAMERA_LOGE("CreatBuffer failed pending=%d", pendingEnqueue_);
            return ret;
        }
        pendingEnqueue_--;
        if (pendingEnqueue_ == 0) {
            ret = cameraDev_->StartStream(hardwareName, HDF_STREAM_DEV_TYPE);
            if (ret != RC_OK) {
                CAMERA_LOGE("StartStream failed");
                return ret;
            }
        }
        return ret;
    }
    ret = cameraDev_->QueueBuffer(hardwareName, HDF_STREAM_DEV_TYPE, buffer);
    return ret;
#else
    if (!streamOn_) {
        return RC_ERROR;
    }
    return RC_OK;
#endif
}

void HdfSensorController::SetNodeCallBack(const NodeBufferCb cb)
{
    nodeBufferCb_ = cb;
    if (cameraDev_ == nullptr) {
        return;
    }
    (void)cameraDev_->SetCallback([this](std::shared_ptr<FrameSpec> frameSpec) {
        BufferCallback(frameSpec);
    });
}

void HdfSensorController::BufferCallback(std::shared_ptr<FrameSpec> buffer)
{
    if (nodeBufferCb_ == nullptr || buffer == nullptr) {
        CAMERA_LOGE("Hdf BufferCallback: cb or buffer null");
        return;
    }
    constexpr int64_t unitCount = 1000;
    struct timeval tv {};
    gettimeofday(&tv, nullptr);
    int64_t timestamp = tv.tv_sec * unitCount * unitCount * unitCount + tv.tv_usec * unitCount;
    if (buffer->buffer_ != nullptr) {
        buffer->buffer_->SetEsTimestamp(timestamp);
    }
    nodeBufferCb_(buffer);
}

} // namespace OHOS::Camera
