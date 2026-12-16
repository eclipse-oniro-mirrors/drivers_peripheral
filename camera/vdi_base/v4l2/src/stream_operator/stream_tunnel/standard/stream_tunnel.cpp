/*
 * Copyright (c) 2021 Huawei Device Co., Ltd.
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
#include "stream_tunnel.h"
#include "buffer_adapter.h"
#include "image_buffer.h"
#include "video_key_info.h"
#include "camera_dump.h"
#include "camera_hal_hisysevent.h"

namespace {
constexpr uint32_t REQUEST_TIMEOUT = 0;
constexpr uint32_t STRIDE_ALIGNMENT = 16;
constexpr int32_t JPEG_ENCODE_TYPE = 3;
constexpr int32_t INVALID_CAPTURE_INDEX = -1;
} // namespace

namespace OHOS::Camera {
StreamTunnel::~StreamTunnel()
{
    CAMERA_LOGV("enter");
    DetachBufferQueue();
}

RetCode StreamTunnel::AttachBufferQueue(OHOS::sptr<OHOS::IBufferProducer>& producer)
{
    CHECK_IF_PTR_NULL_RETURN_VALUE(producer, RC_ERROR);
    OHOS::sptr<OHOS::Surface> bufferQueue = OHOS::Surface::CreateSurfaceAsProducer(producer);
    CHECK_IF_PTR_NULL_RETURN_VALUE(bufferQueue, RC_ERROR);
    std::lock_guard<std::mutex> l(lock_);
    bufferQueue_ = bufferQueue;
    return RC_OK;
}

RetCode StreamTunnel::DetachBufferQueue()
{
    std::lock_guard<std::mutex> l(lock_);
    bufferQueue_ = nullptr;
    return RC_OK;
}

void StreamTunnel::CleanBuffers()
{
    if (stop_ == false) {
        return;
    }
    wakeup_ = true;
    waitCV_.notify_one();

    std::lock_guard<std::mutex> l(lock_);
    buffers.clear();
    if (bufferQueue_ != nullptr) {
        bufferQueue_->CleanCache();
    }
    index = -1;
    lastReturnedBuffer_ = nullptr;
    outstandingIndices_.clear();
    captureBufferLimit_ = 0;
}

const int32_t BLOB_MAX_SIZE = 24 * 1024 * 1024;

bool StreamTunnel::ReserveCaptureIndex(int32_t& captureIndex)
{
    std::unique_lock<std::mutex> l(lock_);
    if (captureBufferLimit_ == 0) {
        return true;
    }
    captureSlotCV_.wait(l, [this] {
        return stop_ || outstandingIndices_.size() < static_cast<size_t>(captureBufferLimit_);
    });
    if (stop_) {
        return false;
    }
    for (int32_t i = 0; i < captureBufferLimit_; ++i) {
        if (outstandingIndices_.insert(i).second) {
            captureIndex = i;
            return true;
        }
    }
    return false;
}

void StreamTunnel::ReleaseCaptureIndex(int32_t captureIndex)
{
    if (captureIndex == INVALID_CAPTURE_INDEX) {
        return;
    }
    {
        std::lock_guard<std::mutex> l(lock_);
        outstandingIndices_.erase(captureIndex);
    }
    captureSlotCV_.notify_one();
}

std::shared_ptr<IBuffer> StreamTunnel::GetBuffer()
{
    OHOS::sptr<OHOS::Surface> bufferQueue = nullptr;
    {
        std::lock_guard<std::mutex> l(lock_);
        bufferQueue = bufferQueue_;
    }
    CHECK_IF_PTR_NULL_RETURN_VALUE(bufferQueue, nullptr);
    int32_t captureIndex = INVALID_CAPTURE_INDEX;
    if (!ReserveCaptureIndex(captureIndex)) {
        return nullptr;
    }

    auto sb = RequestSurfaceBuffer(bufferQueue);
    if (sb == nullptr) {
        ReleaseCaptureIndex(captureIndex);
        return nullptr;
    }

    auto cb = GetCameraBufferAndUpdateInfo(sb, captureIndex);
    if (cb == nullptr) {
        stats_.CancelBufferResult(bufferQueue->CancelBuffer(sb));
        ReleaseCaptureIndex(captureIndex);
        return nullptr;
    }
    restBuffers.fetch_add(1, std::memory_order_release);
    return cb;
}

OHOS::sptr<OHOS::SurfaceBuffer> StreamTunnel::RequestSurfaceBuffer(const OHOS::sptr<OHOS::Surface>& bufferQueue)
{
    OHOS::sptr<OHOS::SurfaceBuffer> sb = nullptr;
    int32_t fence = 0;
    constexpr int32_t sleepTime = 2000;
    int32_t timtCount = 0;
    OHOS::SurfaceError sfError = OHOS::SURFACE_ERROR_OK;
    auto tmpConfig = requestConfig_;
    do {
        sfError = bufferQueue->RequestBuffer(sb, fence, tmpConfig);
        if (sfError == OHOS::SURFACE_ERROR_NO_BUFFER) {
            std::unique_lock<std::mutex> l(waitLock_);
            waitCV_.wait(l, [this] { return wakeup_ || stop_; });
            usleep(sleepTime);
            timtCount++;
        }
        if (fence != -1) {
            close(fence);
        }
        stats_.RequestBufferResult(sfError);
    } while (!stop_ && sfError == OHOS::SURFACE_ERROR_NO_BUFFER);
    wakeup_ = false;
    CAMERA_LOGI("bufferQueue_->RequestBuffer Done, sfError = %{public}d, cast time = %{public}d us",
        sfError, timtCount * sleepTime);

    if (stop_) {
        if (sb != nullptr) {
            int ret = bufferQueue->CancelBuffer(sb);
            stats_.CancelBufferResult(ret);
        }
        return nullptr;
    }

    if (sfError != OHOS::SURFACE_ERROR_OK) {
        CAMERA_LOGE("get producer buffer failed, error:%{public}s", SurfaceErrorStr(sfError).c_str());
        CameraHalHisysevent::WriteFaultHisysEvent(CameraHalHisysevent::GetEventName(REQUEST_GRAPHIC_BUFFER_ERROR),
            CameraHalHisysevent::CreateMsg("request graphic buffer failed rc:%s", SurfaceErrorStr(sfError).c_str()));
        return nullptr;
    }
    return sb;
}

static void PrepareBufferBeforeFlush(const std::shared_ptr<IBuffer>& buffer, const OHOS::sptr<OHOS::SurfaceBuffer> &sb)
{
    if (buffer == nullptr || sb == nullptr) {
        CAMERA_LOGE("PrepareBufferBeforeFlush fail, buffer or sb is nullptr");
        return;
    }
    EsFrameInfo esInfo = buffer->GetEsFrameInfo();
    if (esInfo.size != -1) {
        const sptr<OHOS::BufferExtraData>& extraData = sb->GetExtraData();
        if (extraData != nullptr) {
            extraData->ExtraSet(OHOS::Camera::dataSize, esInfo.size);
            extraData->ExtraSet(OHOS::Camera::isKeyFrame, esInfo.isKey);
            extraData->ExtraSet(OHOS::Camera::timeStamp, esInfo.timestamp);
            extraData->ExtraSet(OHOS::Camera::streamId, buffer->GetStreamId());
            extraData->ExtraSet(OHOS::Camera::captureId, buffer->GetCaptureId());
            extraData->ExtraSet(OHOS::Camera::imageId, static_cast<int64_t>(buffer->GetCaptureId()));
            extraData->ExtraSet(OHOS::Camera::dataWidth, static_cast<int32_t>(buffer->GetWidth()));
            extraData->ExtraSet(OHOS::Camera::dataHeight, static_cast<int32_t>(buffer->GetHeight()));
            // 拍照上报Format为1
            if (buffer->GetEncodeType() == JPEG_ENCODE_TYPE) {
                extraData->ExtraSet(OHOS::Camera::deferredImageFormat, 1);
            }
        }
    }
    if (!buffer->GetIsValidDataInSurfaceBuffer()) {
        if (buffer->GetSize() == 0) {
            CAMERA_LOGE("buffer size no data to copy");
            buffer->SetIsValidDataInSurfaceBuffer(false);
            return;
        }
        if (sb->GetVirAddr() == nullptr || buffer->GetVirAddress() == nullptr) {
            CAMERA_LOGE("null pointer detected, sb virAddr or buffer virAddr is null");
            return;
        }
        uint32_t availableSize = (esInfo.size > 0 ? static_cast<uint32_t>(esInfo.size) : buffer->GetSize());
        availableSize = std::min({availableSize, buffer->GetSize(), sb->GetSize()});
        CAMERA_LOGI(
            "copy data from cb to sb, size = %{public}d, availableSize = %{public}u", sb->GetSize(), availableSize);
        auto ret = memcpy_s(sb->GetVirAddr(), sb->GetSize(), buffer->GetVirAddress(), availableSize);
        if (ret != 0) {
            CAMERA_LOGE("PrepareBufferBeforeFlush memcpy_s fail, error = %{public}d", ret);
        }
    }
    buffer->SetIsValidDataInSurfaceBuffer(false);
}

RetCode StreamTunnel::PutBuffer(const std::shared_ptr<IBuffer>& buffer)
{
    CHECK_IF_PTR_NULL_RETURN_VALUE(buffer, RC_ERROR);
    OHOS::sptr<OHOS::Surface> bufferQueue = nullptr;
    OHOS::sptr<OHOS::SurfaceBuffer> sb = nullptr;
    int32_t captureIndex = INVALID_CAPTURE_INDEX;
    {
        std::lock_guard<std::mutex> l(lock_);
        bufferQueue = bufferQueue_;
        if (bufferQueue == nullptr) {
            CAMERA_LOGE("bufferQueue_ is null.");
            return RC_ERROR;
        }
        auto it = buffers.find(buffer);
        if (it == buffers.end()) {
            CAMERA_LOGE("buffer [%{public}d] doesn't belong to this tunnel.", buffer->GetIndex());
            return RC_ERROR;
        }
        sb = it->second;
        if (captureBufferLimit_ > 0) {
            captureIndex = buffer->GetIndex();
        } else {
            lastReturnedBuffer_ = buffer;
            outstandingIndices_.erase(buffer->GetIndex());
        }
    }

    ReturnSurfaceBuffer(buffer, bufferQueue, sb);

    restBuffers.fetch_sub(1, std::memory_order_release);
    ReleaseCaptureIndex(captureIndex);
    finishCV_.notify_all();
    {
        std::unique_lock<std::mutex> l(waitLock_);
        wakeup_ = true;
        waitCV_.notify_one();
    }
    return RC_OK;
}

void StreamTunnel::ReturnSurfaceBuffer(const std::shared_ptr<IBuffer>& buffer,
    const OHOS::sptr<OHOS::Surface>& bufferQueue, OHOS::sptr<OHOS::SurfaceBuffer>& sb)
{
    if (buffer->GetBufferStatus() == CAMERA_BUFFER_STATUS_OK) {
        CAMERAHALPERFSYSEVENT_EQUAL(0, frameCount_, TIME_FOR_FIRST_FRAME);
        CameraDumper& dumper = CameraDumper::GetInstance();
        dumper.DumpBuffer("BeforeFlushSurface", ENABLE_STREAM_TUNNEL, buffer,
            buffer->GetCurWidth(), buffer->GetCurHeight());
        PrepareBufferBeforeFlush(buffer, sb);
        int64_t timestamp = 0;
        sb->GetExtraData()->ExtraGet(OHOS::Camera::timeStamp, timestamp);
        flushConfig_.timestamp = timestamp;
        int32_t fence = -1;
        int ret = bufferQueue->FlushBuffer(sb, fence, flushConfig_);
        CAMERA_LOGI("FlushBuffer stream = [%{public}d], timestamp = [%{public}d], ret = [%{public}d]",
            buffer->GetStreamId(), timestamp, ret);
        stats_.FlushBufferResult(ret);
        frameCount_++;
    } else {
        int ret = bufferQueue->CancelBuffer(sb);
        CAMERA_LOGI("CancelBuffer done, streamId = %{public}d, index = %{public}d, ret = %{public}d",
            buffer->GetStreamId(), buffer->GetIndex(), ret);
        stats_.CancelBufferResult(ret);
    }
}

RetCode StreamTunnel::SetBufferCount(const int32_t n)
{
    if (n <= 0) {
        CAMERA_LOGE("SetBufferCount invalid count: %{public}d", n);
        return RC_ERROR;
    }
    OHOS::sptr<OHOS::Surface> bufferQueue = nullptr;
    {
        std::lock_guard<std::mutex> l(lock_);
        bufferQueue = bufferQueue_;
        if (bufferQueue == nullptr) {
            CAMERA_LOGE("bufferQueue_ is null.");
            return RC_ERROR;
        }
    }
    if (bufferQueue->SetQueueSize(n) != OHOS::SURFACE_ERROR_OK) {
        CAMERA_LOGE("SetBufferCount failed to set Surface queue size %{public}d", n);
        return RC_ERROR;
    }
    std::lock_guard<std::mutex> l(lock_);
    bufferCount_ = n;
    captureBufferLimit_ = 0;
    return RC_OK;
}

RetCode StreamTunnel::SetCaptureBufferLimit(int32_t count)
{
    std::lock_guard<std::mutex> l(lock_);
    if (!isPreviewStream_ || bufferQueue_ == nullptr || count <= 0 || count >= bufferCount_ ||
        !outstandingIndices_.empty()) {
        return RC_ERROR;
    }
    captureBufferLimit_ = count;
    return RC_OK;
}

RetCode StreamTunnel::Config(const TunnelConfig& config)
{
    if (!isPreviewStream_) {
        requestConfig_.width = Align(config.width, STRIDE_ALIGNMENT);
        requestConfig_.height = Align(config.height, STRIDE_ALIGNMENT);
    } else {
        requestConfig_.width = config.width;
        requestConfig_.height = config.height;
    }
    requestConfig_.format = BufferAdapter::CameraFormatToPixelFormat(config.format);
    requestConfig_.usage = BufferAdapter::CameraUsageToGrallocUsage(config.usage);
    requestConfig_.strideAlignment = STRIDE_ALIGNMENT;
    requestConfig_.timeout = REQUEST_TIMEOUT;

    flushConfig_.damage.w = config.width;
    flushConfig_.damage.h = config.height;

    return RC_OK;
}

uint64_t StreamTunnel::GetFrameCount() const
{
    return frameCount_;
}

void StreamTunnel::NotifyStop()
{
    {
        std::lock_guard<std::mutex> l(lock_);
        stop_ = true;
    }
    captureSlotCV_.notify_all();
    {
        std::unique_lock<std::mutex> l(waitLock_);
        wakeup_ = true;
        waitCV_.notify_one();
    }
}

void StreamTunnel::NotifyStart()
{
    stop_ = false;
}

void StreamTunnel::WaitForAllBufferReturned()
{
    std::unique_lock<std::mutex> l(finishLock_);
#ifdef RETURN_TIMEOUT
    // default:300ms,valid range (500, 5000], data can be defined via config.json
    auto timeout = std::chrono::system_clock::now() + std::chrono::microseconds(1000 * RETURN_TIMEOUT);
#else
    auto timeout = std::chrono::system_clock::now() + std::chrono::microseconds(1000 * 300); // 200ms
#endif
    if (!finishCV_.wait_until(l, timeout, [this] {
        CAMERA_LOGD("restBuffers=%{public}u", restBuffers.load(std::memory_order_acquire));
        return restBuffers.load(std::memory_order_acquire) == 0;
    })) {
        CAMERA_LOGW(
            "WaitForAllBufferReturned timeout, restBuffers=%{public}u", restBuffers.load(std::memory_order_acquire));
    } else {
        CAMERA_LOGW(
            "WaitForAllBufferReturned done, restBuffers=%{public}u", restBuffers.load(std::memory_order_acquire));
    }
}

void StreamTunnel::DumpStats(int interval)
{
    stats_.DumpStats(interval);
}

void StreamTunnel::SetStreamId(int32_t streamId)
{
    streamId_ = streamId;
    stats_.SetStreamId(streamId);
}

void StreamTunnel::SetPreviewStream(bool isPreviewStream)
{
    isPreviewStream_ = isPreviewStream;
}

std::shared_ptr<IBuffer> StreamTunnel::FindMatchedBufferLocked(const OHOS::sptr<OHOS::SurfaceBuffer>& sb)
{
    std::shared_ptr<IBuffer> cb = nullptr;
    for (auto it = buffers.begin(); it != buffers.end(); it++) {
        if (it->second != nullptr && sb != nullptr && it->second->GetSeqNum() == sb->GetSeqNum()) {
            cb = it->first;
            CAMERA_LOGD("GetCameraBufferAndUpdateInfo, found sb in buffers");
        }
    }
    return cb;
}

void StreamTunnel::RegisterNewBufferLocked(const std::shared_ptr<IBuffer>& cb,
    const OHOS::sptr<OHOS::SurfaceBuffer>& sb, int32_t captureIndex)
{
    if (captureIndex != INVALID_CAPTURE_INDEX) {
        cb->SetIndex(captureIndex);
        buffers[cb] = sb;
        return;
    }

    int32_t newIdx;
    if (lastReturnedBuffer_ != nullptr) {
        newIdx = lastReturnedBuffer_->GetIndex();
        lastReturnedBuffer_ = nullptr;
    } else {
        newIdx = (index + 1) % bufferCount_;
        index = newIdx;
        for (int32_t i = 0; i < bufferCount_; i++) {
            int32_t candidate = (index + i) % bufferCount_;
            if (outstandingIndices_.find(candidate) == outstandingIndices_.end()) {
                newIdx = candidate;
                index = newIdx;
                break;
            }
        }
    }
    cb->SetIndex(newIdx);
    buffers[cb] = sb;
    outstandingIndices_.insert(newIdx);
}

std::shared_ptr<IBuffer> StreamTunnel::GetCameraBufferAndUpdateInfo(OHOS::sptr<OHOS::SurfaceBuffer> sb,
    int32_t captureIndex)
{
    std::shared_ptr<IBuffer> cb = nullptr;
    {
        std::lock_guard<std::mutex> l(lock_);
        cb = FindMatchedBufferLocked(sb);
    }
    if (cb == nullptr) {
        cb = std::make_shared<ImageBuffer>(CAMERA_BUFFER_SOURCE_TYPE_EXTERNAL);
        RetCode rc = BufferAdapter::SurfaceBufferToCameraBuffer(sb, cb);
        if (rc != RC_OK || cb == nullptr) {
            CameraHalHisysevent::WriteFaultHisysEvent(CameraHalHisysevent::GetEventName(TURN_BUFFER_ERROR),
                CameraHalHisysevent::CreateMsg("graphic buffer transfor camera buffer failed rc:%d", rc));
            CAMERA_LOGE("create tunnel buffer failed.");
            return nullptr;
        }

        {
            std::lock_guard<std::mutex> l(lock_);
            RegisterNewBufferLocked(cb, sb, captureIndex);
        }
        CAMERA_LOGD("GetCameraBufferAndUpdateInfo, create ImageBuffer. index = %{public}d", cb->GetIndex());
    } else {
        cb->SetBufferStatus(CAMERA_BUFFER_STATUS_OK);
        {
            std::lock_guard<std::mutex> l(lock_);
            if (captureIndex != INVALID_CAPTURE_INDEX) {
                cb->SetIndex(captureIndex);
            } else {
                outstandingIndices_.insert(cb->GetIndex());
            }
        }
    }
    return cb;
}
} // namespace OHOS::Camera
