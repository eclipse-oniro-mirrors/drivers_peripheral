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

#include "face_camera.h"

#include "display/graphic/common/v1_0/cm_color_space.h"
#include "display/composer/v1_1/display_composer_type.h"
#include "camera_device_ability_items.h"
#include "metadata_utils.h"

#include "face_log.h"
#include "camera_host_manager.h"

namespace OHOS::HDI::FaceAuth {
using CamRetCode = Camera::V1_0::CamRetCode;
using CaptureInfo = Camera::V1_0::CaptureInfo;
using StreamIntent = Camera::V1_0::StreamIntent;
using EncodeType = Camera::V1_0::EncodeType;
using OperationMode = Camera::V1_0::OperationMode;
using MetadataUtils = OHOS::Camera::MetadataUtils;

namespace {
constexpr int32_t STREAM_ID_BEGIN = 1;
constexpr int32_t CAPTURE_ID_BEGIN = 1;

StreamIntent ToHalStreamIntent(IFaceCamera::CameraStreamIntent streamIntent)
{
    switch (streamIntent) {
        case IFaceCamera::CameraStreamIntent::PREVIEW:
            return StreamIntent::PREVIEW;
        case IFaceCamera::CameraStreamIntent::STILL_CAPTURE:
            return StreamIntent::STILL_CAPTURE;
        default:
            return StreamIntent::PREVIEW;
    }
}
}

std::shared_ptr<IFaceCamera> IFaceCamera::GetInstance()
{
    static std::shared_ptr<IFaceCamera> instance = std::make_shared<FaceCamera>();
    return instance;
}

ResultCode FaceCamera::Init(const std::shared_ptr<IFaceCameraCallback> &faceCameraCallback)
{
    LOG_DEBUG("Enter Init");
    if (IfTrueLogError(initialized_.load(std::memory_order_acquire), "already initialized")) {
        return RESULT_ALREADY_INIT;
    }
    if (faceCameraCallback == nullptr) {
        LOG_ERROR("faceCameraCallback is nullptr");
        return RESULT_BAD_PARAM;
    }
    std::lock_guard lock(mutex_);
    auto ret = hostManager_->Init(faceCameraCallback);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("camera host init failed");
        return ret;
    }
    faceCameraCallback_ = faceCameraCallback;
    LOG_DEBUG("Init camera device manager success");
    initialized_.store(true, std::memory_order_release);
    return RESULT_SUCCESS;
}

ResultCode FaceCamera::Destroy()
{
    LOG_DEBUG("Enter Destroy");
    if (IfTrueLogError(!initialized_.load(std::memory_order_acquire), "not initialized")) {
        return RESULT_NEED_INIT;
    }
    std::lock_guard lock(mutex_);
    auto ret = hostManager_->Destroy();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "camera host destroy failed")) {
        return ret;
    }
    faceCameraCallback_ = nullptr;
    cameraSetting_.clear();
    initialized_.store(false, std::memory_order_release);
    return RESULT_SUCCESS;
}

ResultCode FaceCamera::OpenCamera()
{
    LOG_DEBUG("Enter OpenCamera");
    if (IfTrueLogError(!initialized_.load(std::memory_order_acquire), "not initialized")) {
        return RESULT_NEED_INIT;
    }
    std::lock_guard lock(mutex_);
    if (isOpened_) {
        LOG_INFO("Camera device is already opened");
        return RESULT_SUCCESS;
    }

    sptr<ICameraDeviceCallback> cameraDeviceCallback =
        sptr<CameraDeviceCallback>::MakeSptr(faceCameraCallback_);
    auto ret = hostManager_->OpenCamera(cameraDeviceCallback, cameraDevice_);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Open camera failed");
        return ret;
    }
    ret = SetupCameraConfig();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Setup camera config failed, ret: %" LOG_PUBLIC "d", ret);
        if (auto err = cameraDevice_->Close(); err != Camera::V1_0::CamRetCode::NO_ERROR) {
            LOG_ERROR("close camera failed, ret: %" LOG_PUBLIC "d", err);
        }
        cameraDevice_ = nullptr;
        return ret;
    }
    isOpened_ = true;
    LOG_DEBUG("Open camera device success");
    return RESULT_SUCCESS;
}

ResultCode FaceCamera::CloseCamera()
{
    LOG_DEBUG("Close camera device manager");
    if (IfTrueLogError(!initialized_.load(std::memory_order_acquire), "not initialized")) {
        return RESULT_NEED_INIT;
    }
    std::lock_guard lock(mutex_);
    if (!isOpened_) {
        LOG_INFO("Camera device is already closed");
        return RESULT_SUCCESS;
    }

    streamOperator_ = nullptr;
    auto ret = cameraDevice_->Close();
    if (ret != Camera::V1_0::CamRetCode::NO_ERROR) {
        LOG_ERROR("Close camera failed, ret: %" LOG_PUBLIC "d", ret);
        return RESULT_GENERAL_ERROR;
    }
    cameraSetting_.clear();
    cameraDevice_ = nullptr;

    isOpened_ = false;
    LOG_DEBUG("Close camera device success");
    return RESULT_SUCCESS;
}

bool FaceCamera::IsOpened() const
{
    std::lock_guard lock(mutex_);
    return isOpened_;
}

ResultCode FaceCamera::CreateStreams(const std::vector<CameraStream> &cameraStreams,
    std::vector<int32_t> &streamIds)
{
    LOG_DEBUG("Enter CreateStreams");
    if (IfTrueLogError(!initialized_.load(std::memory_order_acquire), "not initialized")) {
        return RESULT_NEED_INIT;
    }
    std::lock_guard lock(mutex_);
    if (IfTrueLogError(!isOpened_, "Camera device is not opened")) {
        return RESULT_GENERAL_ERROR;
    }
    if (IfTrueLogError(cameraStreams.empty(), "Camera streams is empty")) {
        return RESULT_BAD_PARAM;
    }

    std::vector<Camera::V1_0::StreamInfo> streamInfos;
    std::vector<int32_t> tmpStreamIds;
    auto ret = SetStreamInfos(cameraStreams, streamInfos, tmpStreamIds);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Set stream infos failed")) {
        return ret;
    }

    ret = CommitStreams(streamInfos, tmpStreamIds);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Create stream failed")) {
        return ret;
    }
    streamIds = std::move(tmpStreamIds);
    LOG_DEBUG("Exit CreateStreams");
    return RESULT_SUCCESS;
}

ResultCode FaceCamera::ReleaseStreams(const std::vector<int32_t> &streamIds)
{
    LOG_DEBUG("Enter ReleaseStreams");
    if (IfTrueLogError(!initialized_.load(std::memory_order_acquire), "not initialized")) {
        return RESULT_NEED_INIT;
    }
    std::lock_guard lock(mutex_);
    if (IfTrueLogError(!isOpened_, "Camera device is not opened")) {
        return RESULT_GENERAL_ERROR;
    }
    if (IfTrueLogError(streamIds.empty(), "Camera streams is empty")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(streamOperator_ == nullptr, "streamOperator is null")) {
        return RESULT_NEED_INIT;
    }

    if (auto err = streamOperator_->ReleaseStreams(streamIds); err != CamRetCode::NO_ERROR) {
        LOG_ERROR("Release preview stream failed, ret: %" LOG_PUBLIC "d", err);
        return RESULT_GENERAL_ERROR;
    }

    LOG_DEBUG("Exit ReleaseStreams");
    return RESULT_SUCCESS;
}

ResultCode FaceCamera::StartCapture(const std::vector<int32_t> &streamIds, int32_t &captureId)
{
    LOG_DEBUG("Enter StartCapture");
    if (IfTrueLogError(!initialized_.load(std::memory_order_acquire), "not initialized")) {
        return RESULT_NEED_INIT;
    }
    std::lock_guard lock(mutex_);
    if (IfTrueLogError(!isOpened_, "Camera device is not opened")) {
        return RESULT_GENERAL_ERROR;
    }
    if (IfTrueLogError(streamIds.empty(), "streams is empty")) {
        return RESULT_BAD_PARAM;
    }

    CaptureInfo captureInfo;
    captureInfo.streamIds_ = streamIds;
    captureInfo.enableShutterCallback_ = false;
    captureInfo.captureSetting_ = cameraSetting_;
    int32_t tmpCaptureId = GenerateCaptureId();
    if (auto err = streamOperator_->Capture(tmpCaptureId, captureInfo, true); err != CamRetCode::NO_ERROR) {
        LOG_ERROR("Start capture failed, ret: %" LOG_PUBLIC "d", err);
        return RESULT_GENERAL_ERROR;
    }
    captureId = tmpCaptureId;
    LOG_DEBUG("Exit StartCapture");
    return RESULT_SUCCESS;
}

ResultCode FaceCamera::StopCapture(int32_t captureId)
{
    LOG_DEBUG("Enter StopCapture");
    if (IfTrueLogError(!initialized_.load(std::memory_order_acquire), "not initialized")) {
        return RESULT_NEED_INIT;
    }
    std::lock_guard lock(mutex_);
    if (IfTrueLogError(!isOpened_, "Camera device is not opened")) {
        return RESULT_GENERAL_ERROR;
    }
    if (IfTrueLogError(captureId == INVALID_CAPTURER_ID, "Invalid captureId")) {
        return RESULT_BAD_PARAM;
    }

    if (auto err = streamOperator_->CancelCapture(captureId); err != CamRetCode::NO_ERROR) {
        LOG_ERROR("Cancel capture failed, ret: %" LOG_PUBLIC "d", err);
        return RESULT_GENERAL_ERROR;
    }
    LOG_DEBUG("Exit StopCapture");
    return RESULT_SUCCESS;
}

ResultCode FaceCamera::UpdateCameraSettings(const std::vector<uint8_t> &settings)
{
    LOG_DEBUG("Enter UpdateCameraSettings");
    if (IfTrueLogError(!initialized_.load(std::memory_order_acquire), "not initialized")) {
        return RESULT_NEED_INIT;
    }
    std::lock_guard lock(mutex_);
    if (IfTrueLogError(!isOpened_, "Camera device is not opened")) {
        return RESULT_GENERAL_ERROR;
    }
    if (IfTrueLogError(settings.empty(), "settings is empty")) {
        return RESULT_BAD_PARAM;
    }

    if (auto err = cameraDevice_->UpdateSettings(settings); err != CamRetCode::NO_ERROR) {
        LOG_ERROR("Update camera setting failed, ret: %" LOG_PUBLIC "d", err);
        return RESULT_GENERAL_ERROR;
    }
    LOG_DEBUG("Exit UpdateCameraSettings");
    return RESULT_SUCCESS;
}

int32_t FaceCamera::GenerateStreamId()
{
    static int32_t streamId = STREAM_ID_BEGIN;
    if (streamId == INT32_MAX) {
        streamId = STREAM_ID_BEGIN;
    }
    return streamId++;
}

ResultCode FaceCamera::SetStreamInfos(const std::vector<CameraStream> &cameraStreams,
    std::vector<Camera::V1_0::StreamInfo> &streamInfos,
    std::vector<int32_t> &streamIds)
{
    std::vector<int32_t> tmpStreamIds(cameraStreams.size());
    std::vector<Camera::V1_0::StreamInfo> tmpStreamInfos(cameraStreams.size());
    for (size_t i = 0; i < cameraStreams.size(); ++i) {
        auto iter = std::find_if(supportedFormats_.cbegin(), supportedFormats_.cend(),
            [pixelFormat = cameraStreams[i].pixelFormat](const IFaceCamera::ImagePixelFormat &format) {
                return format.pixelFormat == pixelFormat ? true : false;
            });
        if (IfTrueLogError(iter == supportedFormats_.cend(), "Can not find RGBA_8888 format")) {
            return RESULT_NOT_FOUND;
        }
        CameraHostManager::CameraPosition position = hostManager_->GetCameraPosition();
        GraphicTransformType transformType = (position == CameraHostManager::CameraPosition::FRONT) ?
            GRAPHIC_FLIP_H : GRAPHIC_ROTATE_NONE;
        if (cameraStreams[i].producer == nullptr) {
            LOG_ERROR("producer is nullptr");
            return RESULT_BAD_PARAM;
        }
        auto gsErr = cameraStreams[i].producer->SetTransform(transformType);
        if (IfTrueLogError(gsErr != GSError::GSERROR_OK, "Set transform failed")) {
            return RESULT_GENERAL_ERROR;
        }
        tmpStreamInfos[i].bufferQueue_ =
            sptr<BufferProducerSequenceable>::MakeSptr(cameraStreams[i].producer);
        tmpStreamInfos[i].intent_ = ToHalStreamIntent(cameraStreams[i].streamIntent);
        tmpStreamIds[i] = GenerateStreamId();
        tmpStreamInfos[i].streamId_ = tmpStreamIds[i];
        tmpStreamInfos[i].width_ = iter->width;
        tmpStreamInfos[i].height_ = iter->height;
        tmpStreamInfos[i].encodeType_ = (cameraStreams[i].encodeType == IMAGE_ENCODE_TYPE_NULL) ?
            EncodeType::ENCODE_TYPE_NULL : EncodeType::ENCODE_TYPE_JPEG;
        tmpStreamInfos[i].format_ = iter->pixelFormat;
        tmpStreamInfos[i].dataspace_ = Display::Graphic::Common::V1_0::CM_SRGB_FULL;
        tmpStreamInfos[i].tunneledMode_ = true;
        tmpStreamInfos[i].minFrameDuration_ = 0;
    }
    streamInfos = std::move(tmpStreamInfos);
    streamIds = std::move(tmpStreamIds);
    return RESULT_SUCCESS;
}

ResultCode FaceCamera::CommitStreams(const std::vector<Camera::V1_0::StreamInfo> &streamInfos,
    const std::vector<int32_t> &streamIds)
{
    if (streamOperator_ == nullptr) {
        LOG_ERROR("streamOperator is null, camera device is not ready");
        return RESULT_NEED_INIT;
    }
    auto err = streamOperator_->CreateStreams(streamInfos);
    if (IfTrueLogError(err != CamRetCode::NO_ERROR, "Create stream failed, ret: %" LOG_PUBLIC "d", err)) {
        return RESULT_GENERAL_ERROR;
    }
    err = streamOperator_->CommitStreams(OperationMode::NORMAL, cameraSetting_);
    if (err != CamRetCode::NO_ERROR) {
        LOG_ERROR("Commit stream failed, ret: %" LOG_PUBLIC "d", err);
        err = streamOperator_->ReleaseStreams(streamIds);
        if (err != CamRetCode::NO_ERROR) {
            LOG_ERROR("Release stream failed, ret: %" LOG_PUBLIC "d", err);
        }
        return RESULT_GENERAL_ERROR;
    }
    return RESULT_SUCCESS;
}

ResultCode FaceCamera::SetupCameraConfig()
{
    cameraSetting_ = hostManager_->GetCameraAbility();
    if (cameraSetting_.empty()) {
        LOG_ERROR("Get camera ability failed");
        return RESULT_GENERAL_ERROR;
    }
    auto ret = RESULT_GENERAL_ERROR;
    do {
        ret = RESULT_GENERAL_ERROR;
        sptr<IStreamOperatorCallback> streamOperatorCallback =
            sptr<StreamOperatorCallback>::MakeSptr(faceCameraCallback_);

        auto err = cameraDevice_->GetStreamOperator(streamOperatorCallback, streamOperator_);
        if (err != Camera::V1_0::CamRetCode::NO_ERROR) {
            LOG_ERROR("Get stream operator failed, ret: %" LOG_PUBLIC "d", err);
            break;
        }
        supportedFormats_ = hostManager_->GetSupportedImagePixelFormats();
        if (supportedFormats_.empty()) {
            LOG_ERROR("Get supported image pixel formats failed");
            break;
        }
        ret = RESULT_SUCCESS;
    } while (false);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Setup camera config failed, ret: %" LOG_PUBLIC "d", ret);
        streamOperator_ = nullptr;
        cameraSetting_.clear();
    }

    return ret;
}

int32_t FaceCamera::GenerateCaptureId()
{
    static int32_t captureId = CAPTURE_ID_BEGIN;
    if (captureId == INT32_MAX) {
        captureId = CAPTURE_ID_BEGIN;
    }
    return captureId++;
}

FaceCamera::CameraDeviceCallback::CameraDeviceCallback(
    const std::shared_ptr<IFaceCameraCallback> &faceCameraCallback)
    : faceCameraCallback_(faceCameraCallback)
{
}

int32_t FaceCamera::CameraDeviceCallback::OnError(Camera::V1_0::ErrorType type, int32_t errorCode)
{
    LOG_ERROR("camera device error, type: %" LOG_PUBLIC "d, error code: %" LOG_PUBLIC "d",
        type, errorCode);
    faceCameraCallback_->OnError(RESULT_GENERAL_ERROR);

    return CamRetCode::NO_ERROR;
}

int32_t FaceCamera::CameraDeviceCallback::OnResult(uint64_t timestamp,
    const std::vector<uint8_t> &result)
{
    faceCameraCallback_->OnResult(timestamp, result);
    return CamRetCode::NO_ERROR;
}

FaceCamera::StreamOperatorCallback::StreamOperatorCallback(
    const std::shared_ptr<IFaceCameraCallback> &faceCameraCallback)
    : faceCameraCallback_(faceCameraCallback)
{
}

int32_t FaceCamera::StreamOperatorCallback::OnCaptureStarted(
    int32_t captureId, const std::vector<int32_t> &streamIds)
{
    (void)captureId;
    (void)streamIds;
    return CamRetCode::NO_ERROR;
}

int32_t FaceCamera::StreamOperatorCallback::OnCaptureEnded(
    int32_t captureId, const std::vector<CaptureEndedInfo> &infos)
{
    (void)captureId;
    (void)infos;
    return CamRetCode::NO_ERROR;
}

int32_t FaceCamera::StreamOperatorCallback::OnCaptureError(
    int32_t captureId, const std::vector<CaptureErrorInfo> &infos)
{
    for (auto &info : infos) {
        LOG_ERROR("capture error, captureId: %" LOG_PUBLIC "d, streamId: %" LOG_PUBLIC "d, "
            "error: %" LOG_PUBLIC "d", captureId, info.streamId_, info.error_);
    }
    faceCameraCallback_->OnError(RESULT_GENERAL_ERROR);
    return CamRetCode::NO_ERROR;
}

int32_t FaceCamera::StreamOperatorCallback::OnFrameShutter(
    int32_t captureId, const std::vector<int32_t> &streamIds, uint64_t timestamp)
{
    (void)captureId;
    (void)streamIds;
    (void)timestamp;
    return CamRetCode::NO_ERROR;
}

} // namespace OHOS::HDI::FaceAuth
