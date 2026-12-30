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
#include <time.h>

namespace OHOS::Camera {

// HdfSensorManager implementation
HdfSensorManager::HdfSensorManager(std::shared_ptr<CameraDev> cameraDev, const std::vector<CameraId>& cameraIds)
    : IManager(DM_M_SENSOR),
      cameraDev_(cameraDev),
      cameraIds_(cameraIds)
{
    CAMERA_LOGD("HdfSensorManager constructor, camera count:%zu", cameraIds_.size());
}

HdfSensorManager::~HdfSensorManager()
{
    CAMERA_LOGD("HdfSensorManager destructor");
    controllers_.clear();
    sensors_.clear();
}

RetCode HdfSensorManager::Init()
{
    CAMERA_LOGD("HdfSensorManager::Init enter");
    std::lock_guard<std::mutex> lock(mtx_);
    sensors_.clear();
    controllers_.clear();

    for (const auto cameraId : cameraIds_) {
        RetCode ret = CreateSensor(cameraId);
        if (ret != RC_OK) {
            CAMERA_LOGE("CreateSensor failed cameraId:%d", cameraId);
            return RC_ERROR;
        }

        ret = CreateSensorController(cameraId);
        if (ret != RC_OK) {
            CAMERA_LOGE("CreateSensorController failed cameraId:%d", cameraId);
            return RC_ERROR;
        }
    }

    CAMERA_LOGD("HdfSensorManager::Init success, camera count:%zu", cameraIds_.size());
    return RC_OK;
}

void HdfSensorManager::Configure(std::shared_ptr<CameraMetadata> meta)
{
    std::lock_guard<std::mutex> lock(mtx_);
    for (auto& entry : controllers_) {
        if (entry.second != nullptr) {
            entry.second->Configure(meta);
        }
    }
}

std::shared_ptr<ISensor> HdfSensorManager::GetSensor(CameraId cameraId) const
{
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = sensors_.find(cameraId);
    if (it == sensors_.end()) {
        return nullptr;
    }
    return it->second;
}

std::shared_ptr<IController> HdfSensorManager::GetCameraController(CameraId cameraId,
    ControllerId controllerId) const
{
    if (controllerId != DM_C_SENSOR) {
        CAMERA_LOGW("Unsupported controllerId:%d for cameraId:%d", controllerId, cameraId);
        return nullptr;
    }
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = controllers_.find(cameraId);
    if (it == controllers_.end()) {
        return nullptr;
    }
    return it->second;
}

bool HdfSensorManager::HasCamera(CameraId cameraId) const
{
    std::lock_guard<std::mutex> lock(mtx_);
    return sensors_.find(cameraId) != sensors_.end();
}

std::shared_ptr<IController> HdfSensorManager::GetController(ControllerId controllerId)
{
    std::lock_guard<std::mutex> lock(mtx_);
    if (controllerId != DM_C_SENSOR || controllers_.empty()) {
        return nullptr;
    }
    if (controllers_.size() > 1) {
        CAMERA_LOGW("Controller lookup for %d is ambiguous, specify cameraId", controllerId);
        return nullptr;
    }
    return controllers_.begin()->second;
}

RetCode HdfSensorManager::CreateSensor(CameraId cameraId)
{
    auto sensor = std::make_shared<HdfSensor>(cameraDev_, cameraId);
    if (sensor == nullptr) {
        CAMERA_LOGE("Failed to create HdfSensor for cameraId:%d", cameraId);
        return RC_ERROR;
    }
    RetCode ret = sensor->Init();
    if (ret != RC_OK) {
        CAMERA_LOGE("HdfSensor::Init failed for cameraId:%d", cameraId);
        return RC_ERROR;
    }
    sensors_[cameraId] = sensor;
    return RC_OK;
}

RetCode HdfSensorManager::CreateSensorController(CameraId cameraId)
{
    auto controller = std::make_shared<HdfSensorController>(cameraDev_, cameraId);
    if (controller == nullptr) {
        CAMERA_LOGE("Failed to create HdfSensorController for cameraId:%d", cameraId);
        return RC_ERROR;
    }
    RetCode ret = controller->Init();
    if (ret != RC_OK) {
        CAMERA_LOGE("HdfSensorController::Init failed for cameraId:%d", cameraId);
        return RC_ERROR;
    }
    controllers_[cameraId] = controller;
    return RC_OK;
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

// HdfSensorController implementation
HdfSensorController::HdfSensorController(std::shared_ptr<CameraDev> cameraDev, CameraId cameraId)
    : cameraDev_(cameraDev),
      cameraId_(cameraId)
{
    CAMERA_LOGD("HdfSensorController constructor for cameraId:%d", cameraId);
}

HdfSensorController::~HdfSensorController()
{
    CAMERA_LOGD("HdfSensorController destructor for cameraId:%d", cameraId_);
    (void)Stop();
    SetNodeCallBack(nullptr);
}

RetCode HdfSensorController::Init()
{
    CAMERA_LOGD("HdfSensorController::Init for cameraId:%d", cameraId_);
    return RC_OK;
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
    rc = cameraDev_->ConfigSys(hardwareName, STREAM_TYPE, CMD_CAMERA_SET_FORMAT, ctrl);
    if (rc != RC_OK) {
        CAMERA_LOGW("ConfigSys SET_FORMAT rc=%d, continuing", rc);
    }

    CameraCtrl actual {};
    actual.control.id = 0;
    RetCode getRc = cameraDev_->ConfigSys(hardwareName, STREAM_TYPE, CMD_CAMERA_GET_FORMAT, actual);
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
    rc = cameraDev_->ReqBuffers(hardwareName, STREAM_TYPE, static_cast<unsigned int>(buffCont));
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
    (void)cameraDev_->StopStream(hardwareName, STREAM_TYPE);
    (void)cameraDev_->ReleaseBuffers(hardwareName, STREAM_TYPE);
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
    RetCode rc = cameraDev_->StartStream(hardwareName, STREAM_TYPE);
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
        ret = cameraDev_->CreatBuffer(hardwareName, STREAM_TYPE, buffer);
        if (ret != RC_OK) {
            CAMERA_LOGE("CreatBuffer failed pending=%d", pendingEnqueue_);
            return ret;
        }
        pendingEnqueue_--;
        if (pendingEnqueue_ == 0) {
            ret = cameraDev_->StartStream(hardwareName, STREAM_TYPE);
            if (ret != RC_OK) {
                CAMERA_LOGE("StartStream failed");
                return ret;
            }
        }
        return ret;
    }
    ret = cameraDev_->QueueBuffer(hardwareName, STREAM_TYPE, buffer);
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
    {
        std::lock_guard<std::mutex> lock(callbackMutex_);
        nodeBufferCb_ = cb;
    }
    if (cameraDev_ == nullptr) {
        return;
    }
    if (cb == nullptr) {
        (void)cameraDev_->SetCallback(nullptr);
        return;
    }
    (void)cameraDev_->SetCallback([this](std::shared_ptr<FrameSpec> frameSpec) {
        BufferCallback(frameSpec);
    });
}

void HdfSensorController::BufferCallback(std::shared_ptr<FrameSpec> buffer)
{
    std::lock_guard<std::mutex> lock(callbackMutex_);
    if (nodeBufferCb_ == nullptr || buffer == nullptr) {
        CAMERA_LOGE("Hdf BufferCallback: cb or buffer null");
        return;
    }
    constexpr int64_t unitCount = 1000;
    constexpr int64_t nsPerSecond = unitCount * unitCount * unitCount;
    struct timespec ts {};
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        CAMERA_LOGE("Hdf BufferCallback: clock_gettime failed");
        return;
    }
    int64_t timestamp = static_cast<int64_t>(ts.tv_sec) * nsPerSecond + static_cast<int64_t>(ts.tv_nsec);
    if (buffer->buffer_ != nullptr) {
        buffer->buffer_->SetEsTimestamp(timestamp);
    }
    nodeBufferCb_(buffer);
}

} // namespace OHOS::Camera
