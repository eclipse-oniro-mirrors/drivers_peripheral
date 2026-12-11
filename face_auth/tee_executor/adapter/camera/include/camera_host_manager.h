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

#ifndef CAMERA_HOST_MANAGER_H
#define CAMERA_HOST_MANAGER_H

#include <memory>

#include "v1_0/icamera_host.h"
#include "v1_0/icamera_device_callback.h"
#include "camera_metadata_info.h"
#include "camera_device_ability_items.h"

#include "iface_camera.h"
#include "common_define.h"

namespace OHOS::HDI::FaceAuth {
using CameraMetadata = OHOS::Camera::CameraMetadata;
using ICameraHostCallback = OHOS::HDI::Camera::V1_0::ICameraHostCallback;
using CameraStatus = OHOS::HDI::Camera::V1_0::CameraStatus;
using ICameraDeviceCallback = OHOS::HDI::Camera::V1_0::ICameraDeviceCallback;
using FlashlightStatus = OHOS::HDI::Camera::V1_0::FlashlightStatus;
using ICameraDevice = OHOS::HDI::Camera::V1_0::ICameraDevice;
using CameraEvent = OHOS::HDI::Camera::V1_0::CameraEvent;
using ICameraHost = OHOS::HDI::Camera::V1_0::ICameraHost;

class CameraHostManager : protected std::enable_shared_from_this<CameraHostManager> {
public:
    enum class CameraPosition {
        FRONT,
        OTHER
    };

    static std::shared_ptr<CameraHostManager> Create();

    ResultCode Init(const std::shared_ptr<IFaceCameraCallback> &faceCameraCallback);
    ResultCode Destroy();

    ResultCode OpenCamera(const sptr<ICameraDeviceCallback> &deviceCallback, sptr<ICameraDevice> &pDevice);

    std::string GetCameraId() const;
    std::vector<IFaceCamera::ImagePixelFormat> GetSupportedImagePixelFormats();
    std::vector<uint8_t> GetCameraAbility() const;
    CameraPosition GetCameraPosition() const noexcept;

private:
    class CameraHostDeathRecipient : public IRemoteObject::DeathRecipient {
    public:
        using DeathRecipientCallback = std::function<void()>;

        explicit CameraHostDeathRecipient(DeathRecipientCallback callback)
            : callback_(callback) {}
        ~CameraHostDeathRecipient() = default;
        void OnRemoteDied(const wptr<IRemoteObject> &remote) override;

    private:
        DeathRecipientCallback callback_;
    };

    class CameraHostCallback : public ICameraHostCallback {
    public:
        CameraHostCallback(const std::weak_ptr<CameraHostManager> &cameraHostManager)
            : cameraHostManager_(cameraHostManager) {}

        int32_t OnCameraStatus(const std::string &cameraId, CameraStatus status) override;
        int32_t OnFlashlightStatus(const std::string &cameraId, FlashlightStatus status) override;
        int32_t OnCameraEvent(const std::string &cameraId, CameraEvent event) override;

    private:
        std::weak_ptr<CameraHostManager> cameraHostManager_;
    };

    ResultCode GetCameraHostProxy();
    bool IsFrontCamera(const std::shared_ptr<CameraMetadata> &metadata);
    ResultCode ChooseCamera();
    ResultCode SetJpegMetadata();

    ResultCode RegisterDeathRecipient();
    ResultCode UnRegisterDeathRecipient();
    void OnCameraHostDied();

    sptr<ICameraHost> cameraHostProxy_;
    std::string cameraId_;
    std::shared_ptr<CameraMetadata> metadata_;
    std::vector<uint8_t> cameraAbility_;
    std::shared_ptr<IFaceCameraCallback> faceCameraCallback_;
    sptr<CameraHostDeathRecipient> cameraHostDeathRecipient_;
    CameraPosition cameraPosition_;

    inline static const std::unordered_map<int32_t, int32_t> cameraToPixelFormat_ {
        {OHOS_CAMERA_FORMAT_RGBA_8888, GRAPHIC_PIXEL_FMT_RGBA_8888},
        {OHOS_CAMERA_FORMAT_YCBCR_420_888, GRAPHIC_PIXEL_FMT_YCBCR_420_SP},
        {OHOS_CAMERA_FORMAT_YCRCB_420_SP, GRAPHIC_PIXEL_FMT_YCRCB_420_SP},
        {OHOS_CAMERA_FORMAT_JPEG, GRAPHIC_PIXEL_FMT_YCRCB_420_SP},
        {OHOS_CAMERA_FORMAT_YCBCR_P010, GRAPHIC_PIXEL_FMT_YCBCR_P010},
        {OHOS_CAMERA_FORMAT_YCRCB_P010, GRAPHIC_PIXEL_FMT_YCRCB_P010}
    };
};
} // namespace OHOS::HDI::FaceAuth
#endif // CAMERA_HOST_MANAGER_H
