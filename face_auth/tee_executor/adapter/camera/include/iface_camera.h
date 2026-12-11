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

#ifndef IFACE_CAMERA_H
#define IFACE_CAMERA_H

#include <memory>

#include "buffer_producer_sequenceable.h"
#include "common_define.h"

namespace OHOS::HDI::FaceAuth {
using BufferProducerSequenceable = OHOS::HDI::Camera::V1_0::BufferProducerSequenceable;

class IFaceCameraCallback {
public:
    virtual ~IFaceCameraCallback() = default;

    virtual void OnResult(uint64_t timestamp, const std::vector<uint8_t> &data) = 0;
    virtual void OnError(ResultCode errCode) = 0;
};

class IFaceCamera {
public:
    enum class CameraStreamIntent {
        PREVIEW,
        STILL_CAPTURE
    };

    enum Orientation {
        ORIENTATION_0 = 0,
        ORIENTATION_90 = 90,
        ORIENTATION_180 = 180,
        ORIENTATION_270 = 270,
    };

    struct ImagePixelFormat {
        int32_t pixelFormat;
        int32_t width;
        int32_t height;
    };

    struct CameraStream {
        int32_t pixelFormat;
        CameraStreamIntent streamIntent;
        ImageEncodeType encodeType;
        sptr<IBufferProducer> producer;
    };

    virtual ~IFaceCamera() = default;

    static std::shared_ptr<IFaceCamera> GetInstance();

    virtual ResultCode Init(const std::shared_ptr<IFaceCameraCallback> &faceCameraCallback) = 0;
    virtual ResultCode Destroy() = 0;

    virtual bool IsOpened() const = 0;
    virtual bool IsReady() const = 0;
    virtual ResultCode OpenCamera() = 0;
    virtual ResultCode CloseCamera() = 0;

    virtual ResultCode CreateStreams(const std::vector<CameraStream> &cameraStreams,
        std::vector<int32_t> &streamIds) = 0;
    virtual ResultCode ReleaseStreams(const std::vector<int32_t> &streamIds) = 0;

    virtual ResultCode StartCapture(const std::vector<int32_t> &streamIds, int32_t &captureId) = 0;
    virtual ResultCode StopCapture(int32_t captureId) = 0;

    virtual ResultCode UpdateCameraSettings(const std::vector<uint8_t> &settings) = 0;

    constexpr inline static int32_t INVALID_CAPTURER_ID = -1;
};
} // namespace OHOS::HDI::FaceAuth
#endif // IFACE_CAMERA_H
