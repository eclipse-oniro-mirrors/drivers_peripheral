/*
 * Copyright (C) 2026 HiHope Open Source Organization .
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "audio_linux_adapter.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstring>
#include <iterator>
#include <hdf_base.h>
#include <hdf_log.h>
#include <libusb.h>
#include <memory>
#include <mutex>
#include <new>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "audio_ddk_err_code.h"
#include "usbd_wrapper.h"

#define HDF_LOG_TAG audio_linux_adapter

#include "audio_linux_adapter_internal.h"

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
using namespace AudioAdapterInternal;

namespace {
// 限制一次内部读取占用 HDF 分发锁的时长，周期结束后由客户端继续等待读取。
constexpr uint32_t CAPTURE_READ_WAIT_TIME_MS = 100;
}

// 组织采集传输、数据交付和录音读取。
// 采集数据链路。

int32_t LinuxAudioOsAdapter::SubmitCaptureTransfer(AudioDeviceContext* ctx, int index, uint8_t* buffer, int length)
{
    if (ctx->captureTransfer[index] == nullptr || ctx->handle == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    libusb_fill_iso_transfer(ctx->captureTransfer[index], ctx->handle, ctx->deviceInfo.captureEndpoint, buffer, length,
                             1, CaptureCallback, ctx, DEFAULT_TIMEOUT_MS);
    libusb_set_iso_packet_lengths(ctx->captureTransfer[index], length);
    ctx->captureInflight.fetch_add(1);
    int ret = libusb_submit_transfer(ctx->captureTransfer[index]);
    if (ret < 0) {
        TrackTerminate(ctx, false);
        HDF_LOGE("%{public}s: submit failed: %{public}s", __func__, libusb_error_name(ret));
        return AUDIO_DDK_IO_ERROR;
    }
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::SubmitCaptureBatch(AudioDeviceContext* ctx)
{
    uint32_t capacity = ctx->captureMaxPacketSize > 0 ? ctx->captureMaxPacketSize : ctx->deviceInfo.maxPacketSize;
    if (capacity == 0 || ctx->captureTransferBuf.size() < static_cast<size_t>(capacity) * ISO_TRANSFER_COUNT) {
        return AUDIO_DDK_MEMORY_ERROR;
    }
    for (int i = 0; i < ISO_TRANSFER_COUNT; i++) {
        uint8_t* buffer = ctx->captureTransferBuf.data() + static_cast<size_t>(i) * capacity;
        int32_t ret = SubmitCaptureTransfer(ctx, i, buffer, capacity);
        if (ret != AUDIO_DDK_SUCCESS) {
            return ret;
        }
    }
    return AUDIO_DDK_SUCCESS;
}

void LinuxAudioOsAdapter::CaptureThread(AudioDeviceContext* ctx)
{
    StreamThreadDoneGuard guard(ctx, false);
    int32_t result = SubmitCaptureBatch(ctx);
    {
        std::lock_guard<std::mutex> lock(ctx->streamStartMutex);
        ctx->captureStartResult = result;
        ctx->captureStartComplete = true;
    }
    ctx->streamStartCv.notify_all();
}

namespace AudioAdapterInternal {
void WakeCaptureDelivery(AudioDeviceContext* ctx)
{
    ctx->captureDeliveryCv.notify_all();
}
}

namespace AudioAdapterInternal {
void WriteCaptureFrames(AudioDeviceContext* ctx, const uint8_t* data, uint32_t dataLen)
{
    std::lock_guard<std::mutex> lock(ctx->captureDeliveryMutex);
    if (ctx->captureFrameSize == 0 || ctx->captureReadClosing) {
        return;
    }
    uint32_t frames = dataLen / ctx->captureFrameSize;
    uint32_t writable = static_cast<uint32_t>(ctx->captureBuffer->AvailableToWrite()) / ctx->captureFrameSize;
    uint32_t count = std::min(frames, writable);
    if (count > 0) {
        ctx->captureBuffer->Write(data, count * ctx->captureFrameSize);
    }
    ctx->captureOverflowPending = ctx->captureOverflowPending || count < frames;
    ctx->captureDeliveryCv.notify_all();
}
}

int32_t LinuxAudioOsAdapter::PausePreviousCapture(AudioDeviceContext* ctx)
{
    if (ctx->captureThread.joinable() || ctx->captureInflight.load() != 0) {
        return PauseStream(ctx, false);
    }
    return AUDIO_DDK_SUCCESS;
}

void LinuxAudioOsAdapter::ResetCaptureStartState(AudioDeviceContext* ctx)
{
    std::lock_guard<std::mutex> lock(ctx->captureDeliveryMutex);
    ctx->captureError = 0;
    ctx->captureReadStopped = false;
}

int32_t LinuxAudioOsAdapter::AllocateCaptureTransfers(AudioDeviceContext* ctx)
{
    uint32_t capacity = ctx->captureMaxPacketSize;
    for (int i = 0; i < ISO_TRANSFER_COUNT; i++) {
        if (ctx->captureTransfer[i] == nullptr) {
            ctx->captureTransfer[i] = libusb_alloc_transfer(1);
            if (ctx->captureTransfer[i] == nullptr) {
                FreeStreamTransfers(ctx, false);
                return AUDIO_DDK_MEMORY_ERROR;
            }
        }
    }
    size_t bufferSize = static_cast<size_t>(capacity) * ISO_TRANSFER_COUNT;
    if (ctx->captureTransferBuf.size() < bufferSize) {
        try {
            ctx->captureTransferBuf.resize(bufferSize, 0);
        } catch (const std::bad_alloc&) {
            FreeStreamTransfers(ctx, false);
            return AUDIO_DDK_MEMORY_ERROR;
        }
    }
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::LaunchCaptureThread(AudioDeviceContext* ctx)
{
    ctx->isCapturing = true;
    ctx->captureDone = false;
    ctx->captureThreadDone = false;
    ctx->captureStartComplete = false;
    ctx->captureStartResult = AUDIO_DDK_SUCCESS;
    try {
        ctx->captureThread = std::thread(&LinuxAudioOsAdapter::CaptureThread, this, ctx);
    } catch (const std::system_error&) {
        ctx->isCapturing = false;
        ctx->captureDone = true;
        ctx->captureThreadDone = true;
        FreeStreamTransfers(ctx, false);
        return AUDIO_DDK_IO_ERROR;
    }
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::PublishCaptureStart(AudioDeviceContext* ctx)
{
    std::lock_guard<std::mutex> lock(ctx->captureDeliveryMutex);
    int32_t ret = ctx->captureStartResult;
    if (ret == AUDIO_DDK_SUCCESS) {
        ret = ctx->captureError.load();
    }
    if (ret == AUDIO_DDK_SUCCESS && !ctx->isCapturing.load()) {
        ret = AUDIO_DDK_IO_ERROR;
    }
    ctx->captureReadAvailable = ret == AUDIO_DDK_SUCCESS;
    return ret;
}

int32_t LinuxAudioOsAdapter::FinishCaptureStart(AudioDeviceContext* ctx, int32_t startResult)
{
    if (startResult == AUDIO_DDK_SUCCESS) {
        return startResult;
    }
    int32_t ret = StopCaptureStream(ctx);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    FreeStreamTransfers(ctx, false);
    return startResult;
}

int32_t LinuxAudioOsAdapter::StartCaptureStream(AudioDeviceContext* ctx)
{
    if (ctx == nullptr || ctx->handle == nullptr) {
        return AUDIO_DDK_DEVICE_NOT_FOUND;
    }
    if (!ctx->captureConfigured || ctx->captureFrameSize == 0 || ctx->captureMaxPacketSize == 0) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    if (ctx->isCapturing.load()) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    int32_t ret = PausePreviousCapture(ctx);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    ResetCaptureStartState(ctx);
    ret = AllocateCaptureTransfers(ctx);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    ret = LaunchCaptureThread(ctx);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    {
        std::unique_lock<std::mutex> lock(ctx->streamStartMutex);
        ctx->streamStartCv.wait(lock, [ctx]() { return ctx->captureStartComplete; });
    }
    int32_t startResult = PublishCaptureStart(ctx);
    return FinishCaptureStart(ctx, startResult);
}

namespace AudioAdapterInternal {
// 在交付锁内等待启动、排空及数据条件。

}

namespace AudioAdapterInternal {
// 在交付锁内取出一个完整帧批次并确定后续交付动作。

}

namespace AudioAdapterInternal {
// 停止时将尚未交付的批次放回待取队列。

}

namespace AudioAdapterInternal {
// 处理一次采集交付，根据起停和终止错误状态决定是否继续。

}

std::vector<uint8_t> LinuxAudioOsAdapter::ReadCaptureFrames(AudioDeviceContext* ctx, uint32_t maxBytes, bool& overflow)
{
    std::vector<uint8_t> result;
    overflow = false;
    if (ctx == nullptr || ctx->captureFrameSize == 0) {
        return result;
    }
    std::lock_guard<std::mutex> lock(ctx->captureDeliveryMutex);
    size_t amount = std::min<size_t>(ctx->captureBuffer->AvailableToRead(), maxBytes);
    amount = AlignFrameBytes(static_cast<uint32_t>(amount), ctx->captureFrameSize);
    result.resize(amount);
    if (amount > 0) {
        result.resize(ctx->captureBuffer->Read(result.data(), amount));
    }
    overflow = ctx->captureOverflowPending;
    ctx->captureOverflowPending = false;
    return result;
}

int32_t LinuxAudioOsAdapter::Read(AudioDeviceContext* ctx, uint8_t* buffer, uint32_t bufferLen, uint32_t* actualLen,
                                  bool& overflow)
{
    *actualLen = 0;
    overflow = false;
    if (ctx == nullptr) {
        return AUDIO_DDK_DEVICE_NOT_FOUND;
    }
    if (!ctx->captureReadAvailable || ctx->captureFrameSize == 0) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    uint32_t maxBytes = std::min(bufferLen, MAX_READ_BYTES);
    maxBytes = AlignFrameBytes(maxBytes, ctx->captureFrameSize);
    bool hasData = false;
    {
        std::lock_guard<std::mutex> lock(ctx->captureDeliveryMutex);
        hasData = (ctx->captureBuffer != nullptr && ctx->captureBuffer->AvailableToRead() >= ctx->captureFrameSize);
    }
    if (!hasData && ctx->captureError.load() != 0 && !ctx->isCapturing.load()) {
        return ctx->captureError.load();
    }
    std::vector<uint8_t> batch;
    try {
        batch = ReadCaptureFrames(ctx, maxBytes, overflow);
    } catch (const std::bad_alloc&) {
        return AUDIO_DDK_MEMORY_ERROR;
    }
    if (!batch.empty()) {
        std::copy_n(batch.data(), batch.size(), buffer);
        *actualLen = static_cast<uint32_t>(batch.size());
        return AUDIO_DDK_SUCCESS;
    }
    if (ctx->captureError.load() != 0 && !ctx->isCapturing.load()) {
        return ctx->captureError.load();
    }
    return AUDIO_DDK_SUCCESS;
}

void LinuxAudioOsAdapter::ResubmitCapture(AudioDeviceContext* ctx, struct libusb_transfer* transfer)
{
    std::lock_guard<std::mutex> submitLock(ctx->streamSubmitMutex);
    if (!ctx->isCapturing.load()) {
        TrackTerminate(ctx, false);
        return;
    }
    for (int i = 0; i < transfer->num_iso_packets; i++) {
        if (transfer->iso_packet_desc[i].status != LIBUSB_TRANSFER_COMPLETED) {
            continue;
        }
        uint32_t len = transfer->iso_packet_desc[i].actual_length;
        if (len == 0) {
            continue;
        }
        WriteCaptureFrames(ctx, libusb_get_iso_packet_buffer_simple(transfer, i), len);
    }
    int ret = libusb_submit_transfer(transfer);
    if (ret == 0) {
        return;
    }
    MarkStreamError(ctx, false, AUDIO_DDK_IO_ERROR);
    TrackTerminate(ctx, false);
    return;
}

void LIBUSB_CALL LinuxAudioOsAdapter::CaptureCallback(struct libusb_transfer* transfer)
{
    if (transfer == nullptr) {
        return;
    }
    AudioDeviceContext* ctx = static_cast<AudioDeviceContext*>(transfer->user_data);
    if (ctx == nullptr) {
        return;
    }
    CallbackActiveGuard guard(ctx, ctx->captureCbActive);
    if (ctx->captureDone || !ctx->isCapturing) {
        TrackTerminate(ctx, false);
        return;
    }
    if (transfer->status == LIBUSB_TRANSFER_COMPLETED) {
        ResubmitCapture(ctx, transfer);
        return;
    }
    if (transfer->status == LIBUSB_TRANSFER_CANCELLED) {
        TrackTerminate(ctx, false);
        return;
    }
    int32_t error = AUDIO_DDK_IO_ERROR;
    if (transfer->status == LIBUSB_TRANSFER_NO_DEVICE) {
        error = AUDIO_DDK_DEVICE_NOT_FOUND;
    } else if (transfer->status == LIBUSB_TRANSFER_TIMED_OUT) {
        error = AUDIO_DDK_TIMEOUT;
    }
    MarkStreamError(ctx, false, error);
    for (int i = 0; i < ISO_TRANSFER_COUNT; i++) {
        if (ctx->captureTransfer[i] != nullptr && ctx->captureTransfer[i] != transfer) {
            (void)libusb_cancel_transfer(ctx->captureTransfer[i]);
        }
    }
    TrackTerminate(ctx, false);
}

int32_t LinuxAudioOsAdapter::StopCaptureStream(AudioDeviceContext* ctx)
{
    if (ctx == nullptr) {
        return AUDIO_DDK_DEVICE_NOT_FOUND;
    }
    {
        std::lock_guard<std::mutex> lock(ctx->captureDeliveryMutex);
        ctx->captureReadStopped = true;
    }
    ctx->captureDeliveryCv.notify_all();
    return PauseStream(ctx, false);
}
// 等待者只保留本连接上下文；条件变量等待期间释放队列锁。
int32_t LinuxAudioOsAdapter::ReadCaptureWait(const AudioDdkDevice& dev, int32_t pid, uint8_t* buffer,
    uint32_t length, uint32_t& actual, bool& overflow, bool drain, uint64_t generation,
    uint32_t& state, uint64_t& nextGeneration)
{
    actual = 0;
    overflow = false;
    state = CAPTURE_READ_STOPPED;
    nextGeneration = generation;
    AudioDeviceContext* ctx = nullptr;
    {
        std::lock_guard<std::mutex> tableLock(deviceTableMutex_);
        auto it = deviceTable_.find(GetDeviceId(dev));
        if (it == deviceTable_.end() || it->second->pid != pid) {
            return AUDIO_DDK_DEVICE_NOT_FOUND;
        }
        if (it->second->state != AudioDeviceState::OPENED || it->second->ctx == nullptr) {
            return AUDIO_DDK_SUCCESS;
        }
        ctx = it->second->ctx;
        std::lock_guard<std::mutex> lock(ctx->captureDeliveryMutex);
        ++ctx->captureReaders;
    }
    std::unique_lock<std::mutex> lock(ctx->captureDeliveryMutex);
    // 在持锁状态撤销等待引用并通知 Close；通知后不再访问上下文。
    struct ReaderGuard {
        AudioDeviceContext* ctx;
        ~ReaderGuard()
        {
            --ctx->captureReaders;
            ctx->captureDeliveryCv.notify_all();
        }
    } guard{ctx};
    if (!ctx->captureReadAvailable || ctx->captureFrameSize == 0 || buffer == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    uint32_t amount = AlignFrameBytes(std::min(length, MAX_READ_BYTES), ctx->captureFrameSize);
    if (amount == 0 || (drain && ctx->isCapturing.load())) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    nextGeneration = ctx->captureReadGeneration;
    if (generation > nextGeneration) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    bool ready = ctx->captureDeliveryCv.wait_for(lock, std::chrono::milliseconds(CAPTURE_READ_WAIT_TIME_MS),
        [ctx, generation]() {
        return ctx->captureReadClosing || ctx->captureReadStopped || !ctx->isCapturing.load() ||
            ctx->captureReadGeneration != generation ||
            ctx->captureBuffer->AvailableToRead() >= ctx->captureFrameSize;
    });
    nextGeneration = ctx->captureReadGeneration;
    if (!ready) {
        state = CAPTURE_READ_CONTINUE;
        return AUDIO_DDK_SUCCESS;
    }
    if (ctx->captureReadClosing || (!drain && ctx->captureReadStopped)) {
        return AUDIO_DDK_SUCCESS;
    }
    if (generation != nextGeneration) {
        state = CAPTURE_READ_INTERRUPTED;
        return AUDIO_DDK_SUCCESS;
    }
    amount = AlignFrameBytes(static_cast<uint32_t>(std::min<size_t>(amount,
        ctx->captureBuffer->AvailableToRead())), ctx->captureFrameSize);
    if (amount > 0) {
        actual = static_cast<uint32_t>(ctx->captureBuffer->Read(buffer, amount));
        overflow = ctx->captureOverflowPending;
        ctx->captureOverflowPending = false;
        state = CAPTURE_READ_DATA;
        return AUDIO_DDK_SUCCESS;
    }
    return ctx->captureError.load();
}

} // 结束 Audio DDK 命名空间。
