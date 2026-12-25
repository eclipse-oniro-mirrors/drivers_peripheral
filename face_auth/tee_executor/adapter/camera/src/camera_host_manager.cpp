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

#include "camera_host_manager.h"

#include <chrono>
#include <thread>

#include "iproxy_broker.h"
#include "metadata_utils.h"
#include "camera_metadata_operator.h"

#include "face_log.h"
#include "common_define.h"

namespace OHOS::HDI::FaceAuth {
using MetadataUtils = OHOS::Camera::MetadataUtils;
using OHOS::Camera::FindCameraMetadataItem;
using CamRetCode = OHOS::HDI::Camera::V1_0::CamRetCode;

namespace {

constexpr const char *CAMERA_SERVICE_NAME = "camera_service";
constexpr uint32_t STREAM_BASIC_CONFIG_FIELD_COUNT = 3;
constexpr uint32_t STREAM_BASIC_CONFIG_FORMAT_INDEX = 0;
constexpr uint32_t STREAM_BASIC_CONFIG_WIDTH_INDEX = 1;
constexpr uint32_t STREAM_BASIC_CONFIG_HEIGHT_INDEX = 2;
constexpr int32_t DEFAULT_STREAM_WIDTH = 640;
constexpr int32_t DEFAULT_STREAM_HEIGHT = 480;

}

std::shared_ptr<CameraHostManager> CameraHostManager::Create()
{
    return std::make_shared<CameraHostManager>();
}

ResultCode CameraHostManager::Init(const std::shared_ptr<IFaceCameraCallback> &faceCameraCallback)
{
    LOG_DEBUG("Init camera host info");
    auto ret = GetCameraHostProxy();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to set camera host proxy");
        return ret;
    }
    ret = RegisterDeathRecipient();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to register death recipient");
        return ret;
    }
    faceCameraCallback_ = faceCameraCallback;
    LOG_DEBUG("Init camera host info success");
    return RESULT_SUCCESS;
}

ResultCode CameraHostManager::Destroy()
{
    faceCameraCallback_ = nullptr;
    cameraAbility_.clear();
    metadata_.reset();
    cameraId_.clear();
    ResultCode ret = UnRegisterDeathRecipient();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to unregister death recipient, ret = %" LOG_PUBLIC "d", ret);
        return ret;
    }
    cameraHostProxy_.clear();
    return RESULT_SUCCESS;
}

ResultCode CameraHostManager::GetCameraHostProxy()
{
    constexpr uint32_t GET_CAMERA_HOST_MAX_RETRY = 60;
    constexpr uint32_t RETRY_INTERVAL_MS = 500;

    uint32_t retry = 0;
    for (; retry < GET_CAMERA_HOST_MAX_RETRY; ++retry) {
        cameraHostProxy_ = ICameraHost::Get(CAMERA_SERVICE_NAME, false);
        if (cameraHostProxy_ != nullptr) {
            if (retry > 0) {
                LOG_INFO("camera_service ready, got host proxy after %{public}u retries (waited %{public}u ms)",
                    retry, retry * RETRY_INTERVAL_MS);
            }
            break;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(RETRY_INTERVAL_MS));
    }

    if (cameraHostProxy_ == nullptr) {
        LOG_ERROR("Failed to get camera host proxy after %{public}u retries (waited %{public}u ms)",
            GET_CAMERA_HOST_MAX_RETRY, GET_CAMERA_HOST_MAX_RETRY * RETRY_INTERVAL_MS);
        return RESULT_GENERAL_ERROR;
    }

    sptr<ICameraHostCallback> callback = sptr<CameraHostCallback>::MakeSptr(weak_from_this());
    if (cameraHostProxy_->SetCallback(callback) != CamRetCode::NO_ERROR) {
        LOG_ERROR("Failed to set callback V1_0");
        return RESULT_GENERAL_ERROR;
    }

    return RESULT_SUCCESS;
}

ResultCode CameraHostManager::ChooseCamera()
{
    std::vector<std::string> cameraIds;
    auto ret = cameraHostProxy_->GetCameraIds(cameraIds);
    if (ret != CamRetCode::NO_ERROR) {
        LOG_ERROR("Failed to get camera ids, ret: %" LOG_PUBLIC "d", ret);
        return RESULT_GENERAL_ERROR;
    }

    // TEMP performance test: lcam002 is a 5-10fps wide-angle front camera; lcam001
    // supports 15-30fps and multiple physical cameras. Prefer lcam001 first.
    for (const auto &id : cameraIds) {
        if (id != "lcam001") {
            continue;
        }
        std::vector<uint8_t> ability;
        if (cameraHostProxy_->GetCameraAbility(id, ability) != CamRetCode::NO_ERROR) {
            continue;
        }
        std::shared_ptr<CameraMetadata> md;
        MetadataUtils::ConvertVecToMetadata(ability, md);
        if (md == nullptr) {
            continue;
        }
        cameraId_ = id;
        metadata_ = md;
        cameraAbility_ = std::move(ability);
        cameraPosition_ = CameraPosition::FRONT;
        LOG_INFO("force choose main camera lcam001 for test");
        return RESULT_SUCCESS;
    }

    std::string firstValidCameraId;
    std::shared_ptr<CameraMetadata> firstValidMetadata;
    std::vector<uint8_t> firstValidCameraAbility;
    for (uint32_t i = 0; i < cameraIds.size(); ++i) {
        std::vector<uint8_t> cameraAbility;
        auto ret = cameraHostProxy_->GetCameraAbility(cameraIds[i], cameraAbility);
        if (ret != CamRetCode::NO_ERROR) {
            LOG_ERROR("Failed to get camera ability, ret: %" LOG_PUBLIC "d", ret);
            continue;
        }
        std::shared_ptr<CameraMetadata> metadata;
        MetadataUtils::ConvertVecToMetadata(cameraAbility, metadata);
        if (metadata == nullptr) {
            LOG_WARN("Failed to convert camera ability to metadata");
            continue;
        }
        if (IsFrontCamera(metadata)) {
            LOG_INFO("Find front camera, cameraId: %" LOG_PUBLIC "s", cameraIds[i].c_str());
            cameraId_ = std::move(cameraIds[i]);
            metadata_ = metadata;
            cameraAbility_ = std::move(cameraAbility);
            cameraPosition_ = CameraPosition::FRONT;
            return RESULT_SUCCESS;
        }
        if (firstValidCameraId.empty() || firstValidMetadata == nullptr ||
            firstValidCameraAbility.empty()) {
            firstValidCameraId = std::move(cameraIds[i]);
            firstValidMetadata = metadata;
            firstValidCameraAbility = std::move(cameraAbility);
        }
    }
    if (firstValidCameraId.empty() || firstValidMetadata == nullptr ||
        firstValidCameraAbility.empty()) {
        LOG_ERROR("Failed to find valid camera");
        return RESULT_NOT_FOUND;
    }
    cameraId_ = std::move(firstValidCameraId);
    metadata_ = firstValidMetadata;
    cameraAbility_ = std::move(firstValidCameraAbility);
    cameraPosition_ = CameraPosition::OTHER;

    return RESULT_SUCCESS;
}

ResultCode CameraHostManager::RegisterDeathRecipient()
{
    std::weak_ptr<CameraHostManager> weakThis = weak_from_this();
    cameraHostDeathRecipient_ = sptr<CameraHostDeathRecipient>::MakeSptr([weakThis] {
        auto self = weakThis.lock();
        if (self != nullptr) {
            self->OnCameraHostDied();
        }
    });
    const auto &remote = OHOS::HDI::hdi_objcast<ICameraHost>(cameraHostProxy_);
    if (remote == nullptr) {
        LOG_ERROR("Failed to get remote object");
        return RESULT_GENERAL_ERROR;
    }
    if (!remote->AddDeathRecipient(cameraHostDeathRecipient_)) {
        LOG_ERROR("Failed to add death recipient");
        return RESULT_GENERAL_ERROR;
    }
    return RESULT_SUCCESS;
}

ResultCode CameraHostManager::UnRegisterDeathRecipient()
{
    if (cameraHostProxy_ == nullptr) {
        LOG_ERROR("cameraHostProxy_ is nullptr");
        return RESULT_GENERAL_ERROR;
    }
    const auto &remote = OHOS::HDI::hdi_objcast<ICameraHost>(cameraHostProxy_);
    if (remote == nullptr) {
        LOG_ERROR("Failed to get remote object");
        return RESULT_GENERAL_ERROR;
    }
    ResultCode ret = RESULT_SUCCESS;
    if (!remote->RemoveDeathRecipient(cameraHostDeathRecipient_)) {
        LOG_ERROR("Failed to remove death recipient");
        ret = RESULT_GENERAL_ERROR;
    }
    cameraHostDeathRecipient_.clear();
    return ret;
}

bool CameraHostManager::IsFrontCamera(const std::shared_ptr<CameraMetadata> &metadata)
{
    auto data = metadata->get();
    camera_metadata_item_t entry;
    auto ret = FindCameraMetadataItem(data, OHOS_ABILITY_CAMERA_POSITION, &entry);
    if (ret != CAM_META_SUCCESS || entry.data_type != META_TYPE_BYTE) {
        LOG_ERROR("Failed to find camera position");
        return false;
    }
    if (entry.count == 0) {
        LOG_ERROR("camera position count is 0");
        return false;
    }
    camera_position_enum_t position = static_cast<camera_position_enum_t>(*entry.data.u8);
    if (position != OHOS_CAMERA_POSITION_FRONT) {
        LOG_INFO("No front camera, position: %" LOG_PUBLIC "d", position);
        return false;
    }

    return true;
}

ResultCode CameraHostManager::SetJpegMetadata()
{
    LOG_DEBUG("Enter SetJpegMetadata");
    std::shared_ptr<CameraMetadata> metadata;
    MetadataUtils::ConvertVecToMetadata(cameraAbility_, metadata);
    if (metadata == nullptr) {
        LOG_WARN("Failed to convert camera ability to metadata");
        return RESULT_GENERAL_ERROR;
    }
    camera_metadata_item_t item;
    int32_t jpegRotation = OHOS_CAMERA_JPEG_ROTATION_0;
    bool ok = false;
    auto result = FindCameraMetadataItem(metadata->get(), OHOS_JPEG_ORIENTATION, &item);
    if (result == CAM_META_ITEM_NOT_FOUND) {
        ok = metadata->addEntry(OHOS_JPEG_ORIENTATION, &jpegRotation, sizeof(jpegRotation));
    } else if (result == CAM_META_SUCCESS) {
        LOG_DEBUG("Find jpeg orientation entry, rotation: %" LOG_PUBLIC "d", item.data.i32[0]);
        ok = metadata->updateEntry(OHOS_JPEG_ORIENTATION, &jpegRotation, sizeof(jpegRotation));
    }
    if (!ok) {
        LOG_ERROR("Failed to add jpeg orientation entry");
        return RESULT_GENERAL_ERROR;
    }

    std::vector<uint8_t> setting;
    ok = MetadataUtils::ConvertMetadataToVec(metadata, setting);
    if (!ok) {
        LOG_ERROR("Failed to convert metadata to vec");
        return RESULT_GENERAL_ERROR;
    }
    cameraAbility_ = std::move(setting);
    LOG_DEBUG("Exit SetJpegMetadata");
    return RESULT_SUCCESS;
}

std::vector<uint8_t> CameraHostManager::GetCameraAbility() const
{
    return cameraAbility_;
}

CameraHostManager::CameraPosition CameraHostManager::GetCameraPosition() const noexcept
{
    return cameraPosition_;
}

std::string CameraHostManager::GetCameraId() const
{
    LOG_DEBUG("cameraId_: %" LOG_PUBLIC "s", cameraId_.c_str());
    return cameraId_;
}

std::vector<IFaceCamera::ImagePixelFormat> CameraHostManager::GetSupportedImagePixelFormats()
{
    if (metadata_ == nullptr) {
        LOG_ERROR("metadata_ is nullptr");
        return {};
    }
    common_metadata_header_t *data = metadata_->get();
    camera_metadata_item_t entry;
    auto ret = FindCameraMetadataItem(data, OHOS_ABILITY_STREAM_AVAILABLE_BASIC_CONFIGURATIONS,
        &entry);
    if (ret != CAM_META_SUCCESS || entry.data_type != META_TYPE_INT32) {
        /*
         * Some vendor camera HALs do not advertise OHOS_ABILITY_STREAM_AVAILABLE_BASIC_CONFIGURATIONS.
         * Without a format list every stream creation fails, so both the preview surface and face
         * enroll break. Fall back to RGBA_8888 (the format used by preview and still capture here)
         * with a default size instead of failing the whole camera setup.
         */
        LOG_ERROR("Failed to find stream basic configurations, fall back to RGBA_8888 %dx%d",
            DEFAULT_STREAM_WIDTH, DEFAULT_STREAM_HEIGHT);
        IFaceCamera::ImagePixelFormat fallback;
        fallback.pixelFormat = GRAPHIC_PIXEL_FMT_RGBA_8888;
        fallback.width = DEFAULT_STREAM_WIDTH;
        fallback.height = DEFAULT_STREAM_HEIGHT;
        return {fallback};
    }
    uint32_t count = entry.count;
    LOG_DEBUG("stream basic configurations count: %" LOG_PUBLIC "u", count);
    if (count % STREAM_BASIC_CONFIG_FIELD_COUNT != 0 || count == 0) {
        LOG_ERROR("Invalid stream basic configurations count");
        return {};
    }
    std::vector<IFaceCamera::ImagePixelFormat> imagePixelFormats(
        count / STREAM_BASIC_CONFIG_FIELD_COUNT);
    for (uint32_t i = 0; i < count; i += STREAM_BASIC_CONFIG_FIELD_COUNT) {
        auto cameraFormat = static_cast<camera_format_t>(
            entry.data.i32[i + STREAM_BASIC_CONFIG_FORMAT_INDEX]);
        LOG_ERROR("vendor stream config: format=%" LOG_PUBLIC "d %" LOG_PUBLIC "dx%" LOG_PUBLIC "d",
            static_cast<int32_t>(cameraFormat),
            entry.data.i32[i + STREAM_BASIC_CONFIG_WIDTH_INDEX],
            entry.data.i32[i + STREAM_BASIC_CONFIG_HEIGHT_INDEX]);
        auto iter = cameraToPixelFormat_.find(cameraFormat);
        if (iter == cameraToPixelFormat_.cend()) {
            LOG_WARN("Unknown camera format: %" LOG_PUBLIC "d", cameraFormat);
            continue;
        }
        imagePixelFormats[i / STREAM_BASIC_CONFIG_FIELD_COUNT].pixelFormat = iter->second;
        imagePixelFormats[i / STREAM_BASIC_CONFIG_FIELD_COUNT].width =
            entry.data.i32[i + STREAM_BASIC_CONFIG_WIDTH_INDEX];
        imagePixelFormats[i / STREAM_BASIC_CONFIG_FIELD_COUNT].height =
            entry.data.i32[i + STREAM_BASIC_CONFIG_HEIGHT_INDEX];
    }

    bool hasRgba = false;
    for (const auto &format : imagePixelFormats) {
        if (format.pixelFormat == GRAPHIC_PIXEL_FMT_RGBA_8888) {
            hasRgba = true;
            break;
        }
    }
    if (!hasRgba) {
        /*
         * The vendor camera ability may advertise only YUV/JPEG stream formats while the face CA
         * streams (app preview surface and algo capture) are RGBA_8888. Keep the advertised entries
         * and append an RGBA_8888 one, otherwise stream creation fails with RESULT_NOT_FOUND and
         * face enroll/preview never start.
         */
        IFaceCamera::ImagePixelFormat rgba;
        rgba.pixelFormat = GRAPHIC_PIXEL_FMT_RGBA_8888;
        rgba.width = DEFAULT_STREAM_WIDTH;
        rgba.height = DEFAULT_STREAM_HEIGHT;
        imagePixelFormats.push_back(rgba);
        LOG_ERROR("camera ability has no RGBA_8888, append fallback %dx%d",
            DEFAULT_STREAM_WIDTH, DEFAULT_STREAM_HEIGHT);
    }

    return imagePixelFormats;
}

ResultCode CameraHostManager::OpenCamera(const sptr<ICameraDeviceCallback> &deviceCallback,
    sptr<ICameraDevice> &pDevice)
{
    LOG_DEBUG("Enter OpenCamera");
    if (cameraHostProxy_ == nullptr) {
        LOG_ERROR("Camera host proxy is nullptr");
        return RESULT_NEED_INIT;
    }

    auto ret = ChooseCamera();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to choose camera id");
        return ret;
    }
    ret = SetJpegMetadata();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to set jpeg metadata");
        return ret;
    }
    auto err = cameraHostProxy_->OpenCamera(cameraId_, deviceCallback, pDevice);
    if (err != CamRetCode::NO_ERROR) {
        LOG_ERROR("Failed to open camera, ret: %" LOG_PUBLIC "d", err);
        return RESULT_GENERAL_ERROR;
    }

    LOG_DEBUG("OpenCamera success");
    return RESULT_SUCCESS;
}

void CameraHostManager::OnCameraHostDied()
{
    LOG_ERROR("Camera host died");
    if (faceCameraCallback_ != nullptr) {
        faceCameraCallback_->OnError(RESULT_GENERAL_ERROR);
    }
}

void CameraHostManager::CameraHostDeathRecipient::OnRemoteDied(const wptr<IRemoteObject> &remote)
{
    (void)remote;
    LOG_ERROR("Remote died, do cleanup.");
    callback_();
}

int32_t CameraHostManager::CameraHostCallback::OnCameraStatus(
    const std::string &cameraId, CameraStatus status)
{
    auto cameraHostManager = cameraHostManager_.lock();
    if (cameraHostManager == nullptr) {
        LOG_ERROR("Camera host manager is nullptr");
        return RESULT_GENERAL_ERROR;
    }
    if (cameraId != cameraHostManager->cameraId_) {
        return RESULT_SUCCESS;
    }

    if (status == CameraStatus::UN_AVAILABLE) {
        LOG_ERROR("Camera unavailable, cameraId: %" LOG_PUBLIC "s", cameraId.c_str());
        if (cameraHostManager->faceCameraCallback_ != nullptr) {
            cameraHostManager->faceCameraCallback_->OnError(RESULT_GENERAL_ERROR);
        }
    }

    return RESULT_SUCCESS;
}

int32_t CameraHostManager::CameraHostCallback::OnFlashlightStatus(
    const std::string &cameraId, FlashlightStatus status)
{
    (void)cameraId;
    (void)status;
    LOG_DEBUG("No used");
    return RESULT_SUCCESS;
}

int32_t CameraHostManager::CameraHostCallback::OnCameraEvent(
    const std::string &cameraId, CameraEvent event)
{
    auto cameraHostManager = cameraHostManager_.lock();
    if (cameraHostManager == nullptr) {
        LOG_ERROR("Camera host manager is nullptr");
        return RESULT_GENERAL_ERROR;
    }

    if (cameraId != cameraHostManager->cameraId_) {
        LOG_WARN("Camera id not match, cameraId: %" LOG_PUBLIC "s", cameraId.c_str());
        return RESULT_SUCCESS;
    }

    if (event == CameraEvent::CAMERA_EVENT_DEVICE_RMV) {
        if (cameraHostManager->faceCameraCallback_ != nullptr) {
            cameraHostManager->faceCameraCallback_->OnError(RESULT_GENERAL_ERROR);
        }
    }

    return RESULT_SUCCESS;
}

} // namespace OHOS::HDI::FaceAuth
