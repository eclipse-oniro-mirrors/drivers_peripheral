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

#include "hdf_source_node.h"
#include "hdf_sensor_manager.h"
#include "metadata_controller.h"

namespace OHOS::Camera {

struct MetadataTag {
    std::string cameraIdStr = "lcam001";
    CameraId cameraIdNum = CAMERA_FIRST;
};

const MetadataTag HDF_MAP_CAMERA_ID[] = {
    { "lcam001", CAMERA_FIRST },
    { "lcam002", CAMERA_SECOND },
    { "lcam003", CAMERA_THIRD },
};

HdfSourceNode::HdfSourceNode(const std::string& name, const std::string& type, const std::string& cameraId)
    : NodeBase(name, type, cameraId), SourceNode(name, type, cameraId)
{
    CAMERA_LOGI("%s enter, type(%s)", name_.c_str(), type_.c_str());
    constexpr int itemCapacitySize = 30;
    constexpr int dataCapacitySize = 1000;
    deviceManager_ = IDeviceManager::GetInstance();
    if (deviceManager_ == nullptr) {
        CAMERA_LOGE("get device manager failed.");
        return;
    }
    if (GetDeviceController() == RC_ERROR) {
        CAMERA_LOGE("GetDeviceController failed.");
        return;
    }
    meta_ = std::make_shared<CameraMetadata>(itemCapacitySize, dataCapacitySize);
}

HdfSourceNode::~HdfSourceNode()
{
    CAMERA_LOGV("%s, hdf source node dtor.", __FUNCTION__);
    DeactivateMetadataCallback();
    if (sensorController_ != nullptr) {
        sensorController_->SetNodeCallBack(nullptr);
    }
}

RetCode HdfSourceNode::GetDeviceController()
{
    if (deviceManager_ == nullptr) {
        CAMERA_LOGE("deviceManager_ is null");
        return RC_ERROR;
    }
    CameraId cameraId = CAMERA_MAX;
    bool found = false;
    for (const auto &metaTag : HDF_MAP_CAMERA_ID) {
        if (metaTag.cameraIdStr == cameraId_) {
            cameraId = metaTag.cameraIdNum;
            found = true;
            break;
        }
    }
    if (!found) {
        CAMERA_LOGE("unsupported cameraId: %{public}s", cameraId_.c_str());
        sensorController_ = nullptr;
        return RC_ERROR;
    }
    sensorController_ = std::static_pointer_cast<HdfSensorController>(
        deviceManager_->GetController(cameraId, DM_M_SENSOR, DM_C_SENSOR));
    if (sensorController_ == nullptr) {
        CAMERA_LOGE("get HdfSensorController failed");
        return RC_ERROR;
    }
    return RC_OK;
}

RetCode HdfSourceNode::Init(const int32_t streamId)
{
    (void)streamId;
    return RC_OK;
}

RetCode HdfSourceNode::Start(const int32_t streamId)
{
    RetCode rc = RC_OK;
    deviceManager_ = IDeviceManager::GetInstance();
    if (deviceManager_ == nullptr) {
        CAMERA_LOGE("get device manager failed.");
        return RC_ERROR;
    }
    rc = GetDeviceController();
    if (rc == RC_ERROR) {
        CAMERA_LOGE("GetDeviceController failed.");
        return RC_ERROR;
    }
    std::vector<std::shared_ptr<IPort>> outPorts = GetOutPorts();
    for (const auto& it : outPorts) {
        DeviceFormat format {};
        format.fmtdesc.pixelformat = CAMERA_FORMAT_YCBCR_420_SP;
        format.fmtdesc.width = static_cast<uint32_t>(it->format_.w_);
        format.fmtdesc.height = static_cast<uint32_t>(it->format_.h_);
        int bufCnt = static_cast<int>(it->format_.bufferCount_);
        rc = sensorController_->Start(bufCnt, format);
        if (rc == RC_ERROR) {
            CAMERA_LOGE("HdfSensorController start failed.");
            return RC_ERROR;
        }
        if (format.fmtdesc.width > 0 && format.fmtdesc.height > 0) {
            sourceWidth_ = static_cast<int32_t>(format.fmtdesc.width);
            sourceHeight_ = static_cast<int32_t>(format.fmtdesc.height);
        } else {
            sourceWidth_ = it->format_.w_;
            sourceHeight_ = it->format_.h_;
        }
        CAMERA_LOGI("HdfSourceNode stream %{public}d source %{public}dx%{public}d NV12",
            streamId, sourceWidth_, sourceHeight_);
    }
    isAdjust_ = true;
    return SourceNode::Start(streamId);
}

RetCode HdfSourceNode::Flush(const int32_t streamId)
{
    RetCode rc = RC_OK;
    if (sensorController_ != nullptr) {
        rc = sensorController_->Flush(streamId);
        CHECK_IF_NOT_EQUAL_RETURN_VALUE(rc, RC_OK, RC_ERROR);
    }
    return SourceNode::Flush(streamId);
}

RetCode HdfSourceNode::Stop(const int32_t streamId)
{
    if (sensorController_ != nullptr) {
        RetCode rc = sensorController_->Stop();
        CHECK_IF_NOT_EQUAL_RETURN_VALUE(rc, RC_OK, RC_ERROR);
    }
    return SourceNode::Stop(streamId);
}

void HdfSourceNode::DeactivateMetadataCallback()
{
    std::shared_ptr<MetadataCallbackState> state = nullptr;
    {
        std::lock_guard<std::mutex> lock(metadataCallbackMutex_);
        state = metadataCallbackState_;
        metadataCallbackState_ = nullptr;
    }
    if (state != nullptr) {
        std::lock_guard<std::mutex> stateLock(state->mutex);
        state->active = false;
    }
}

RetCode HdfSourceNode::SetCallback()
{
    DeactivateMetadataCallback();

    auto state = std::make_shared<MetadataCallbackState>();
    {
        std::lock_guard<std::mutex> lock(metadataCallbackMutex_);
        metadataCallbackState_ = state;
    }
    std::weak_ptr<NodeBase> weakSelf = weak_from_this();
    std::weak_ptr<HdfSensorController> weakController = sensorController_;
    MetadataController& metaDataController = MetadataController::GetInstance();
    metaDataController.AddNodeCallback([weakSelf, weakController, state](
        const std::shared_ptr<CameraMetadata>& metadata) {
        auto self = weakSelf.lock();
        if (self == nullptr) {
            return;
        }
        std::lock_guard<std::mutex> lock(state->mutex);
        if (!state->active) {
            return;
        }
        if (metadata == nullptr) {
            CAMERA_LOGE("meta is nullptr");
            return;
        }
        auto controller = weakController.lock();
        if (controller == nullptr) {
            CAMERA_LOGE("HdfSourceNode sensorController_ is null");
            return;
        }
        constexpr int32_t deviceStreamId = 0;
        if (HdfSourceNode::GetStreamId(metadata) == deviceStreamId) {
            controller->Configure(metadata);
        }
    });
    return RC_OK;
}

int32_t HdfSourceNode::GetStreamId(const CaptureMeta& meta)
{
    common_metadata_header_t* data = meta->get();
    if (data == nullptr) {
        CAMERA_LOGE("data is nullptr");
        return RC_ERROR;
    }
    camera_metadata_item_t entry;
    int32_t streamId = -1;
    int rc = FindCameraMetadataItem(data, OHOS_CAMERA_STREAM_ID, &entry);
    if (rc == 0) {
        streamId = *entry.data.i32;
    }
    return streamId;
}

void HdfSourceNode::SetBufferCallback()
{
    if (sensorController_ == nullptr) {
        CAMERA_LOGE("sensorController_ is null");
        return;
    }
    sensorController_->SetNodeCallBack([this](std::shared_ptr<FrameSpec> frameSpec) {
        OnPackBuffer(frameSpec);
    });
}

RetCode HdfSourceNode::CreateBuffers()
{
    CAMERA_LOGI("HdfSourceNode CreateBuffers enter.");
#ifdef BATCH_CREATE_BUFFERS
    if (sensorController_ != nullptr && sensorController_->CreateBuffers() == RC_OK) {
        return RC_OK;
    }
    return RC_ERROR;
#else
    return RC_OK;
#endif
}

RetCode HdfSourceNode::ProvideBuffers(std::shared_ptr<FrameSpec> frameSpec)
{
    if (sensorController_ == nullptr || frameSpec == nullptr) {
        return RC_ERROR;
    }
    if (sensorController_->SendFrameBuffer(frameSpec) == RC_OK) {
        CAMERA_LOGD("Hdf SendFrameBuffer ok pool=%llu", (unsigned long long)frameSpec->bufferPoolId_);
        return RC_OK;
    }
    return RC_ERROR;
}

void HdfSourceNode::DeliverBuffer(std::shared_ptr<IBuffer>& buffer)
{
    if (buffer == nullptr) {
        CAMERA_LOGE("HdfSourceNode DeliverBuffer buffer is null");
        return;
    }
    int32_t width = (sourceWidth_ > 0) ? sourceWidth_ : wide_;
    int32_t height = (sourceHeight_ > 0) ? sourceHeight_ : high_;
    buffer->SetCurFormat(CAMERA_FORMAT_YCBCR_420_SP);
    buffer->SetCurWidth(width);
    buffer->SetCurHeight(height);
    SourceNode::DeliverBuffer(buffer);
}

REGISTERNODE(HdfSourceNode, { "hdf_source" })

} // namespace OHOS::Camera
