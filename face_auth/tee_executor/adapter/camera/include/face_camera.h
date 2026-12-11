/*
 * Copyright (c) 2026 Hunan OpenValley Digital Industry Development Co., Ltd.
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

#ifndef FACE_CAMERA_H
#define FACE_CAMERA_H

#include <atomic>
#include <mutex>

#include "v1_0/icamera_device_callback.h"
#include "v1_0/icamera_device.h"
#include "buffer_producer_sequenceable.h"
#include "iconsumer_surface.h"
#include "camera_device_ability_items.h"

#include "camera_host_manager.h"
#include "common_define.h"
#include "iface_camera.h"

namespace OHOS::HDI::FaceAuth {
using BufferProducerSequenceable = OHOS::HDI::Camera::V1_0::BufferProducerSequenceable;
using ICameraDeviceCallback = OHOS::HDI::Camera::V1_0::ICameraDeviceCallback;
using IStreamOperatorCallback = OHOS::HDI::Camera::V1_0::IStreamOperatorCallback;
using CaptureEndedInfo = OHOS::HDI::Camera::V1_0::CaptureEndedInfo;
using ErrorType = OHOS::HDI::Camera::V1_0::ErrorType;
using CaptureErrorInfo = OHOS::HDI::Camera::V1_0::CaptureErrorInfo;
using IStreamOperator = OHOS::HDI::Camera::V1_0::IStreamOperator;
using ICameraDevice = OHOS::HDI::Camera::V1_0::ICameraDevice;
using StreamSupportType = OHOS::HDI::Camera::V1_0::StreamSupportType;

class FaceCamera final : public IFaceCamera {
public:
    ResultCode Init(const std::shared_ptr<IFaceCameraCallback> &faceCameraCallback) override;
    ResultCode Destroy() override;

    bool IsReady() const override { return isOpened_ && streamOperator_ != nullptr; }
    bool IsOpened() const override;
    ResultCode OpenCamera() override;
    ResultCode CloseCamera() override;

    ResultCode CreateStreams(const std::vector<CameraStream> &cameraStreams,
        std::vector<int32_t> &streamIds) override;
    ResultCode ReleaseStreams(const std::vector<int32_t> &streamIds) override;

    ResultCode StartCapture(const std::vector<int32_t> &streamIds, int32_t &captureId) override;
    ResultCode StopCapture(int32_t captureId) override;

    ResultCode UpdateCameraSettings(const std::vector<uint8_t> &settings) override;

private:
    class CameraDeviceCallback : public ICameraDeviceCallback {
    public:
        CameraDeviceCallback(const std::shared_ptr<IFaceCameraCallback> &faceCameraCallback);

        int32_t OnError(ErrorType type, int32_t errorCode) override;
        int32_t OnResult(uint64_t timestamp, const std::vector<uint8_t> &result) override;

    private:
        std::shared_ptr<IFaceCameraCallback> faceCameraCallback_;
    };

    class StreamOperatorCallback : public IStreamOperatorCallback {
    public:
        StreamOperatorCallback(const std::shared_ptr<IFaceCameraCallback> &faceCameraCallback);

        int32_t OnCaptureStarted(int32_t captureId, const std::vector<int32_t> &streamIds) override;
        int32_t OnCaptureEnded(int32_t captureId, const std::vector<CaptureEndedInfo> &infos) override;
        int32_t OnCaptureError(int32_t captureId, const std::vector<CaptureErrorInfo> &infos) override;
        int32_t OnFrameShutter(int32_t captureId, const std::vector<int32_t> &streamIds,
            uint64_t timestamp) override;

    private:
        std::shared_ptr<IFaceCameraCallback> faceCameraCallback_;
    };

    struct StreamOperatorInfo {
        std::vector<int32_t> streamIds;
        int32_t captureId;
        bool isCreated;
    };

    ResultCode SetupCameraConfig();
    int32_t GenerateCaptureId();
    int32_t GenerateStreamId();
    ResultCode SetStreamInfos(const std::vector<CameraStream> &cameraStreams,
        std::vector<Camera::V1_0::StreamInfo> &streamInfos, std::vector<int32_t> &streamIds);
    ResultCode CommitStreams(const std::vector<Camera::V1_0::StreamInfo> &streamInfos,
        const std::vector<int32_t> &streamIds);

    std::shared_ptr<CameraHostManager> hostManager_ = CameraHostManager::Create();
    sptr<ICameraDevice> cameraDevice_;
    sptr<IStreamOperator> streamOperator_;
    std::vector<uint8_t> cameraSetting_;
    StreamOperatorInfo previewStreamOperatorInfo_;
    StreamOperatorInfo captureStreamOperatorInfo_;
    bool isOpened_ = false;
    std::shared_ptr<IFaceCameraCallback> faceCameraCallback_;
    mutable std::mutex mutex_;
    std::vector<ImagePixelFormat> supportedFormats_;
    std::atomic_bool initialized_ = false;
};
} // namespace OHOS::HDI::FaceAuth
#endif // FACE_CAMERA_H
