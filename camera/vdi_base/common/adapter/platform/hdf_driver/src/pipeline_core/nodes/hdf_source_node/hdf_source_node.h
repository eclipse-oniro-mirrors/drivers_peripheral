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

#ifndef HOS_CAMERA_HDF_SOURCE_NODE_H
#define HOS_CAMERA_HDF_SOURCE_NODE_H

#include <cstdint>
#include <map>
#include <memory>
#include <list>
#include <mutex>
#include "device_manager_adapter.h"
#include "idevice_manager.h"
#include "source_node.h"
#include "utils.h"

namespace OHOS::Camera {

class HdfSensorController;

class HdfSourceNode : public SourceNode {
public:
    HdfSourceNode(const std::string& name, const std::string& type, const std::string& cameraId);
    ~HdfSourceNode() override;
    RetCode Init(const int32_t streamId) override;
    RetCode Start(const int32_t streamId) override;
    RetCode Flush(const int32_t streamId) override;
    RetCode Stop(const int32_t streamId) override;
    RetCode GetDeviceController();
    RetCode SetCallback() override;
    void SetBufferCallback() override;
    RetCode CreateBuffers() override;
    void DeliverBuffer(std::shared_ptr<IBuffer>& buffer) override;
    RetCode ProvideBuffers(std::shared_ptr<FrameSpec> frameSpec) override;

private:
    struct MetadataCallbackState {
        std::mutex mutex;
        bool active = true;
    };

    static int32_t GetStreamId(const CaptureMeta& meta);
    void DeactivateMetadataCallback();

    std::mutex requestLock_;
    std::map<int32_t, std::list<int32_t>> captureRequests_ = {};
    std::shared_ptr<HdfSensorController> sensorController_ = nullptr;
    std::shared_ptr<IDeviceManager> deviceManager_ = nullptr;
    std::shared_ptr<CameraMetadata> meta_ = nullptr;
    std::shared_ptr<MetadataCallbackState> metadataCallbackState_ = nullptr;
    std::mutex metadataCallbackMutex_;
    int32_t sourceWidth_ = 0;
    int32_t sourceHeight_ = 0;
};

} // namespace OHOS::Camera

#endif // HOS_CAMERA_HDF_SOURCE_NODE_H
