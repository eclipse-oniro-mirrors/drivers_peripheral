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

// 组织播放传输、反馈处理及流的排空和清空。
#ifdef AUDIO_DDK_PCM_TRACE
namespace AudioAdapterInternal {
uint32_t UpdatePcmDigest(uint32_t state, const uint8_t* data, size_t length)
{
    for (size_t i = 0; i < length; i++) {
        state = static_cast<uint32_t>((static_cast<uint64_t>(state) * PCM_DIGEST_PRIME) ^ data[i]);
    }
    return state;
}
}

namespace AudioAdapterInternal {
AudioPcmPrefix GetPcmPrefix(const uint8_t* data, size_t length)
{
    AudioPcmPrefix result;
    if (data == nullptr) {
        return result;
    }
    const size_t count = std::min<size_t>(length, PCM_DIGEST_PREFIX_BYTES);
    result.digest = UpdatePcmDigest(PCM_DIGEST_OFFSET, data, count);
    for (size_t i = 0; i < count; i++) {
        if (data[i] != 0) {
            ++result.nonzero;
        }
        if (i < PCM_HEX_PREFIX_BYTES) {
            static const char digits[] = "0123456789ABCDEF";
            result.hex[i * PCM_HEX_BYTE_COLUMNS] = digits[data[i] >> PCM_NIBBLE_BITS];
            result.hex[i * PCM_HEX_BYTE_COLUMNS + 1] = digits[data[i] & PCM_NIBBLE_MASK];
            result.hex[i * PCM_HEX_BYTE_COLUMNS + PCM_HEX_SEPARATOR_COLUMN] = ' ';
        }
    }
    return result;
}
}
#endif

namespace AudioAdapterInternal {
// 读取从 Open 起累计的播放诊断计数，输出传输和供数状态。
void LogPlaybackDiagnostics(AudioDeviceContext* ctx, const char* phase, bool force)
{
    auto& diag = ctx->playDiagnostics;
    if (!force) {
        int64_t now =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
                .count();
        int64_t next = diag.nextLogMs.load();
        if (now < next || !diag.nextLogMs.compare_exchange_strong(next, now + PLAY_DIAGNOSTIC_INTERVAL_MS)) {
            return;
        }
    }
    HDF_LOGI(
        "AudioPlayDiag %{public}s ctx=%{public}p accepted=%{public}llu submitted=%{public}llu "
        "callbacks=%{public}llu packetOk=%{public}llu packetError=%{public}llu cancelled=%{public}llu "
        "actual=%{public}llu business=%{public}llu pending=%{public}llu inflight=%{public}d "
        "playing=%{public}d error=%{public}d lastTransfer=%{public}d lastPacket=%{public}d "
        "lastRequested=%{public}u lastActual=%{public}u packetsPerObject=%{public}d "
        "paddingPackets=%{public}llu paddingBytes=%{public}llu shortageCandidates=%{public}llu "
        "maxCallbackGapUs=%{public}lld",
        phase, ctx, static_cast<unsigned long long>(diag.accepted.load()),
        static_cast<unsigned long long>(diag.submitted.load()), static_cast<unsigned long long>(diag.completed.load()),
        static_cast<unsigned long long>(diag.packetOk.load()), static_cast<unsigned long long>(diag.packetError.load()),
        static_cast<unsigned long long>(diag.cancelled.load()),
        static_cast<unsigned long long>(diag.actualBytes.load()),
        static_cast<unsigned long long>(diag.businessBytes.load()),
        static_cast<unsigned long long>(ctx->playBusinessPending.load()), ctx->playInflight.load(),
        static_cast<int>(ctx->isPlaying.load()), ctx->playError.load(), diag.lastTransferStatus.load(),
        diag.lastPacketStatus.load(), diag.lastRequested.load(), diag.lastActual.load(), ctx->playIsoPackets,
        static_cast<unsigned long long>(diag.paddingPackets.load()),
        static_cast<unsigned long long>(diag.paddingBytes.load()),
        static_cast<unsigned long long>(diag.shortagePackets.load()),
        static_cast<long long>(diag.maxCallbackGapUs.load()));
}
}

#ifdef AUDIO_DDK_PCM_TRACE
namespace AudioAdapterInternal {
void ReadPlaybackTraceSamples(AudioDeviceContext* ctx, const uint8_t* data, size_t length,
                              int64_t (&samples)[PCM_TRACE_SAMPLE_COUNT])
{
    uint32_t width = AudioPcmFormatBytes(ctx->playFormat);
    for (size_t i = 0; width != 0 && i < PCM_TRACE_SAMPLE_COUNT && (i + 1) * width <= length; i++) {
        uint64_t raw = 0;
        for (uint32_t byte = 0; byte < width; byte++) {
            raw |= static_cast<uint64_t>(data[i * width + byte]) << (PCM_BITS_PER_BYTE * byte);
        }
        uint32_t bits = width * PCM_BITS_PER_BYTE;
        if (ctx->playFormat == AUDIO_PCM_U8) {
            samples[i] = static_cast<int64_t>(raw) - PCM_UNSIGNED_MIDPOINT;
            continue;
        }
        if (ctx->playFormat == AUDIO_PCM_24_IN32) {
            raw >>= PCM_BITS_PER_BYTE;
            bits = PCM_PACKED_SAMPLE_BITS;
        }
        samples[i] = static_cast<int64_t>(raw);
        if ((raw & (uint64_t{1} << (bits - 1))) != 0) {
            samples[i] -= static_cast<int64_t>(uint64_t{1} << bits);
        }
    }
}
}

namespace AudioAdapterInternal {
void TracePlaybackBytes(AudioDeviceContext* ctx, const char* phase, const uint8_t* data, size_t length,
                        uint64_t sequence)
{
    const auto prefix = GetPcmPrefix(data, length);
    int64_t samples[PCM_TRACE_SAMPLE_COUNT] = {0};
    ReadPlaybackTraceSamples(ctx, data, length, samples);
    HDF_LOGI("AudioPcmTrace %{public}s ctx=%{public}p round=%{public}llu seq=%{public}llu "
             "bytes=%{public}llu format=%{public}d digest64=0x%{public}08X nonzero64=%{public}u "
             "head16=%{public}s samples4=%{public}lld,%{public}lld,%{public}lld,%{public}lld",
             phase, ctx, static_cast<unsigned long long>(ctx->playDiagnostics.traceRound.load()),
             static_cast<unsigned long long>(sequence), static_cast<unsigned long long>(length),
             static_cast<int>(ctx->playFormat), prefix.digest, prefix.nonzero, prefix.hex,
             static_cast<long long>(samples[0]), static_cast<long long>(samples[1]),
             static_cast<long long>(samples[PCM_TRACE_THIRD_SAMPLE]),
             static_cast<long long>(samples[PCM_TRACE_FOURTH_SAMPLE]));
}
}

namespace AudioAdapterInternal {
void LogPlaybackDigests(AudioDeviceContext* ctx, const char* phase)
{
    const auto& d = ctx->playDiagnostics;
    HDF_LOGI("AudioPcmTrace %{public}s ctx=%{public}p round=%{public}llu acceptedBytes=%{public}llu "
             "preparedBytes=%{public}llu acceptedDigest=0x%{public}08X preparedDigest=0x%{public}08X",
             phase, ctx, static_cast<unsigned long long>(d.traceRound.load()),
             static_cast<unsigned long long>(d.tracedAcceptedBytes.load()),
             static_cast<unsigned long long>(d.tracedPreparedBytes.load()), d.acceptedDigest.load(),
             d.preparedDigest.load());
}
}
#endif

namespace AudioAdapterInternal {
void RecordPlaybackCallbackGap(AudioDeviceContext* ctx)
{
    auto& diag = ctx->playDiagnostics;
    const int64_t now =
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch())
            .count();
    const int64_t previous = diag.lastCallbackUs.exchange(now);
    if (previous != 0) {
        const int64_t gap = now - previous;
        int64_t maximum = diag.maxCallbackGapUs.load();
        while (gap > maximum) {
            if (diag.maxCallbackGapUs.compare_exchange_weak(maximum, gap)) {
                break;
            }
        }
    }
}
}

namespace AudioAdapterInternal {
int FindPlaybackTransferIndex(const AudioDeviceContext* ctx, const libusb_transfer* transfer)
{
    for (int i = 0; i < ISO_TRANSFER_COUNT; i++) {
        if (ctx->playTransfer[i] == transfer) {
            return i;
        }
    }
    return -1;
}
}

namespace AudioAdapterInternal {
void RecordPlaybackCompletion(AudioDeviceContext* ctx, const libusb_transfer* transfer)
{
    auto& diag = ctx->playDiagnostics;
    diag.completed.fetch_add(1);
    RecordPlaybackCallbackGap(ctx);
    diag.lastTransferStatus = static_cast<int>(transfer->status);
    diag.lastPacketStatus = -1;
    diag.lastRequested = 0;
    diag.lastActual = 0;
    if (transfer->status == LIBUSB_TRANSFER_CANCELLED) {
        diag.cancelled.fetch_add(1);
        LogPlaybackDiagnostics(ctx, "complete");
        return;
    }
    int index = FindPlaybackTransferIndex(ctx, transfer);
    const int count = std::min(transfer->num_iso_packets, ctx->playIsoPackets);
#ifdef AUDIO_DDK_PCM_TRACE
    size_t offset = 0;
#endif
    for (int packetIndex = 0; packetIndex < count; packetIndex++) {
        const auto& packet = transfer->iso_packet_desc[packetIndex];
        const size_t business = index < 0 ? 0 : ctx->playTransferPacketBusiness[index][packetIndex];
        diag.lastPacketStatus = static_cast<int>(packet.status);
        diag.lastRequested = packet.length;
        diag.lastActual = packet.actual_length;
        if (transfer->status == LIBUSB_TRANSFER_COMPLETED && packet.status == LIBUSB_TRANSFER_COMPLETED) {
            diag.packetOk.fetch_add(1);
            diag.actualBytes.fetch_add(packet.actual_length);
            diag.businessBytes.fetch_add(std::min<size_t>(business, packet.actual_length));
        } else {
            diag.packetError.fetch_add(1);
        }
#ifdef AUDIO_DDK_PCM_TRACE
        if (business != 0) {
            const uint64_t sequence = diag.completedBlocks.fetch_add(1);
            if (sequence < PCM_TRACE_BLOCK_LIMIT) {
                HDF_LOGI("AudioPcmTrace usb-complete ctx=%{public}p index=%{public}d packet=%{public}d "
                         "transferStatus=%{public}d packetStatus=%{public}d requested=%{public}u "
                         "actual=%{public}u business=%{public}llu",
                         ctx, index, packetIndex, static_cast<int>(transfer->status), static_cast<int>(packet.status),
                         packet.length, packet.actual_length, static_cast<unsigned long long>(business));
                TracePlaybackBytes(ctx, "usb-complete-buffer", transfer->buffer + offset, business, sequence);
            }
        }
        offset += packet.length;
#endif
    }
    if (count < ctx->playIsoPackets) {
        diag.packetError.fetch_add(static_cast<uint64_t>(ctx->playIsoPackets - count));
    }
    LogPlaybackDiagnostics(ctx, "complete");
}
}

namespace AudioAdapterInternal {
size_t TakePlayPendingPcm(AudioDeviceContext* ctx, uint8_t* buffer, size_t maxBytes)
{
    std::lock_guard<std::mutex> lock(ctx->playRetryMutex);
    size_t count = std::min(maxBytes, ctx->playPendingPcm.size());
    for (size_t i = 0; i < count; i++) {
        buffer[i] = ctx->playPendingPcm.front();
        ctx->playPendingPcm.pop_front();
    }
    return count;
}
}

namespace AudioAdapterInternal {
void RequeuePlayPcm(AudioDeviceContext* ctx, const uint8_t* buffer, size_t bytes)
{
    if (buffer == nullptr || bytes == 0) {
        return;
    }
    std::lock_guard<std::mutex> lock(ctx->playRetryMutex);
    try {
        for (size_t i = bytes; i > 0; i--) {
            ctx->playPendingPcm.push_front(buffer[i - 1]);
        }
    } catch (const std::bad_alloc&) {
        ctx->playError.store(AUDIO_DDK_MEMORY_ERROR);
        HDF_LOGE("%{public}s: no memory to retain playback PCM", __func__);
    }
}
}

namespace AudioAdapterInternal {
void ClearPlayTransferBusiness(AudioDeviceContext* ctx, int index)
{
    ctx->playTransferBusiness[index] = 0;
    for (auto& business : ctx->playTransferPacketBusiness[index]) {
        business = 0;
    }
}
}

namespace AudioAdapterInternal {
// 仅在整笔传输从未成功提交时调用，以保留未发出的业务数据。
void RequeuePlayTransfer(AudioDeviceContext* ctx, int index)
{
    const auto* transfer = ctx->playTransfer[index];
    size_t offset = static_cast<size_t>(transfer->length);
    for (int packetIndex = transfer->num_iso_packets - 1; packetIndex >= 0; packetIndex--) {
        offset -= transfer->iso_packet_desc[packetIndex].length;
        RequeuePlayPcm(ctx, transfer->buffer + offset, ctx->playTransferPacketBusiness[index][packetIndex]);
    }
    ClearPlayTransferBusiness(ctx, index);
}
}

namespace AudioAdapterInternal {
uint32_t PlayPacketFramesFromFeedback(AudioDeviceContext* ctx)
{
    uint64_t rate = ctx->playFeedbackRateQ16.load();
    if (rate == 0 || ctx->playServiceIntervalUs == 0) {
        return 0;
    }
    uint64_t framesQ16 =
        (rate / STREAM_MICROSECONDS_PER_SECOND) * ctx->playServiceIntervalUs +
        ((rate % STREAM_MICROSECONDS_PER_SECOND) * ctx->playServiceIntervalUs) / STREAM_MICROSECONDS_PER_SECOND;
    std::lock_guard<std::mutex> lock(ctx->playRateMutex);
    uint64_t total = ctx->playFeedbackAccumQ16 + framesQ16;
    ctx->playFeedbackAccumQ16 = total & FEEDBACK_FRACTION_MASK;
    return static_cast<uint32_t>(total >> FEEDBACK_FRACTION_BITS);
}
}

namespace AudioAdapterInternal {
void PreparePlayPacket(AudioDeviceContext* ctx, uint8_t* buffer, uint32_t bufferSize, uint32_t& sendLen,
                       size_t& businessBytes)
{
    uint32_t frameBytes = ctx->playFrameSize;
    uint32_t frames = ctx->playFramesBase;
    if (frameBytes == 0) {
        sendLen = 0;
        businessBytes = 0;
        return;
    }
    if (ctx->playFeedbackValid.load()) {
        // 有效反馈可能要求本服务间隔发送零个音频帧。
        frames = PlayPacketFramesFromFeedback(ctx);
    } else if (ctx->playSampleRem != 0) {
        uint32_t accum = ctx->playSampleAccum.fetch_add(ctx->playSampleRem) + ctx->playSampleRem;
        if (accum >= ctx->playFramesPerSecond) {
            ctx->playSampleAccum.fetch_sub(ctx->playFramesPerSecond);
            frames = ctx->playFramesCeil;
        }
    }
    uint32_t maxFrames = bufferSize / frameBytes;
    frames = std::min(frames, maxFrames);
    sendLen = frames * frameBytes;
    if (sendLen == 0) {
        businessBytes = 0;
        return;
    }
    size_t fromPending = TakePlayPendingPcm(ctx, buffer, sendLen);
    size_t fromRing = 0;
    if (fromPending < sendLen && ctx->playBuffer != nullptr) {
        fromRing = ctx->playBuffer->Read(buffer + fromPending, sendLen - fromPending);
    }
    businessBytes = fromPending + fromRing;
    if (businessBytes != 0) {
        ctx->playDiagnostics.seenBusiness = true;
    }
    if (businessBytes < sendLen) {
        auto& diag = ctx->playDiagnostics;
        diag.paddingPackets.fetch_add(1);
        diag.paddingBytes.fetch_add(sendLen - businessBytes);
        if (diag.seenBusiness.load() && ctx->playBusinessPending.load() != 0 && !ctx->playDraining.load()) {
            diag.shortagePackets.fetch_add(1);
        }
        std::fill_n(buffer + businessBytes, sendLen - businessBytes, AudioPcmFormatSilence(ctx->playFormat));
    }
}
}

void LinuxAudioOsAdapter::PreparePlayTransfer(AudioDeviceContext* ctx, int index)
{
    const uint32_t capacity = ctx->playMaxPktBytes > 0 ? ctx->playMaxPktBytes : ctx->playMaxPacketSize;
    auto* transfer = ctx->playTransfer[index];
    if (capacity == 0 || transfer == nullptr) {
        return;
    }
    const size_t stride = static_cast<size_t>(capacity) * ctx->playIsoPackets;
    uint8_t* buffer = ctx->playTransferBuf.data() + static_cast<size_t>(index) * stride;
    transfer->buffer = buffer;
    transfer->num_iso_packets = ctx->playIsoPackets;
    ClearPlayTransferBusiness(ctx, index);
    size_t offset = 0;
    for (int packetIndex = 0; packetIndex < ctx->playIsoPackets; packetIndex++) {
        uint32_t sendLen = 0;
        size_t business = 0;
        PreparePlayPacket(ctx, buffer + offset, capacity, sendLen, business);
        transfer->iso_packet_desc[packetIndex].length = sendLen;
        ctx->playTransferPacketBusiness[index][packetIndex] = business;
        ctx->playTransferBusiness[index] += business;
#ifdef AUDIO_DDK_PCM_TRACE
        if (business != 0) {
            auto& diag = ctx->playDiagnostics;
            const uint64_t sequence = diag.preparedBlocks.fetch_add(1);
            diag.preparedDigest = UpdatePcmDigest(diag.preparedDigest.load(), buffer + offset, business);
            diag.tracedPreparedBytes.fetch_add(business);
            if (sequence < PCM_TRACE_BLOCK_LIMIT) {
                TracePlaybackBytes(ctx, "usb-prepare-business", buffer + offset, business, sequence);
                HDF_LOGI("AudioPcmTrace usb-layout ctx=%{public}p index=%{public}d packet=%{public}d "
                         "offset=%{public}llu sendLen=%{public}u business=%{public}llu ep=0x%{public}02X",
                         ctx, index, packetIndex, static_cast<unsigned long long>(offset), sendLen,
                         static_cast<unsigned long long>(business), static_cast<unsigned int>(transfer->endpoint));
            }
        }
#endif
        offset += sendLen;
    }
    transfer->length = static_cast<int>(offset);
}

int32_t LinuxAudioOsAdapter::SubmitPlayTransfer(AudioDeviceContext* ctx, int index, uint8_t* buffer, int length)
{
    // 与 PlaybackCallback 和 Stop 协调，保证 PCM 消费与传输提交顺序一致。
    std::lock_guard<std::mutex> submitLock(ctx->streamSubmitMutex);
    if (!ctx->isPlaying.load() || ctx->playTransfer[index] == nullptr || ctx->handle == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    libusb_fill_iso_transfer(ctx->playTransfer[index], ctx->handle, ctx->deviceInfo.playEndpoint, buffer, length,
                             ctx->playIsoPackets, PlaybackCallback, ctx, DEFAULT_TIMEOUT_MS);
    PreparePlayTransfer(ctx, index);
    ctx->playInflight.fetch_add(1);
    int ret = libusb_submit_transfer(ctx->playTransfer[index]);
    if (ret < 0) {
        RequeuePlayTransfer(ctx, index);
        TrackTerminate(ctx, true);
        HDF_LOGE("%{public}s: submit failed: %{public}s", __func__, libusb_error_name(ret));
        return AUDIO_DDK_IO_ERROR;
    }
    ctx->playDiagnostics.submitted.fetch_add(1);
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::SubmitPlayBatch(AudioDeviceContext* ctx)
{
    const uint32_t capacity = ctx->playMaxPktBytes > 0 ? ctx->playMaxPktBytes : ctx->playMaxPacketSize;
    const size_t stride = static_cast<size_t>(capacity) * ctx->playIsoPackets;
    if (capacity == 0 || ctx->playTransferBuf.size() < stride * ISO_TRANSFER_COUNT) {
        return AUDIO_DDK_MEMORY_ERROR;
    }
    for (int i = 0; i < ISO_TRANSFER_COUNT; i++) {
        uint8_t* buffer = ctx->playTransferBuf.data() + static_cast<size_t>(i) * stride;
        int32_t ret = SubmitPlayTransfer(ctx, i, buffer, static_cast<int>(stride));
        if (ret != AUDIO_DDK_SUCCESS) {
            return ret;
        }
    }
    return AUDIO_DDK_SUCCESS;
}

void LinuxAudioOsAdapter::PlaybackThread(AudioDeviceContext* ctx)
{
    StreamThreadDoneGuard guard(ctx, true);
    int32_t result = SubmitPlayBatch(ctx);
    {
        std::lock_guard<std::mutex> lock(ctx->streamStartMutex);
        ctx->playStartResult = result;
        ctx->playStartComplete = true;
    }
    ctx->streamStartCv.notify_all();
}

int32_t LinuxAudioOsAdapter::SubmitFeedback(AudioDeviceContext* ctx)
{
    if (ctx->playFeedbackEndpoint == 0 || ctx->playFeedbackTransfer == nullptr) {
        return AUDIO_DDK_SUCCESS;
    }
    uint32_t length =
        ctx->playFeedbackLength == FEEDBACK_HIGH_SPEED_BYTES ? FEEDBACK_HIGH_SPEED_BYTES : FEEDBACK_FULL_SPEED_BYTES;
    std::lock_guard<std::recursive_mutex> submitLock(ctx->feedbackSubmitMutex);
    if (ctx->feedbackInflight.load() != 0) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    if (ctx->playFeedbackBuf.size() < length) {
        try {
            ctx->playFeedbackBuf.resize(length, 0);
        } catch (const std::bad_alloc&) {
            return AUDIO_DDK_MEMORY_ERROR;
        }
    }
    libusb_fill_iso_transfer(ctx->playFeedbackTransfer, ctx->handle, ctx->playFeedbackEndpoint,
                             ctx->playFeedbackBuf.data(), length, 1, FeedbackCallback, ctx, DEFAULT_TIMEOUT_MS);
    libusb_set_iso_packet_lengths(ctx->playFeedbackTransfer, length);
    ctx->feedbackInflight = 1;
    ctx->playFeedbackActive = true;
    int ret = libusb_submit_transfer(ctx->playFeedbackTransfer);
    if (ret < 0) {
        ctx->feedbackInflight = 0;
        ctx->playFeedbackActive = false;
        HDF_LOGE("%{public}s: feedback submit failed: %{public}s", __func__, libusb_error_name(ret));
        return AUDIO_DDK_IO_ERROR;
    }
    return AUDIO_DDK_SUCCESS;
}

void LinuxAudioOsAdapter::ResetPlaybackStartState(AudioDeviceContext* ctx)
{
    ResetPlayPendingFromBuffer(ctx);
    ctx->playDraining = false;
    ctx->playError = 0;
    ResetFeedbackRate(ctx);
    ctx->playDrainFailure = false;
    ctx->playSampleAccum = 0;
    ctx->playIsoPackets = PlayIsoPacketsForInterval(ctx->playServiceIntervalUs);
    ctx->playDiagnostics.seenBusiness = false;
    ctx->playDiagnostics.lastCallbackUs = 0;
    ctx->playDiagnostics.maxCallbackGapUs = 0;
}

int32_t LinuxAudioOsAdapter::AllocatePlaybackTransfers(AudioDeviceContext* ctx)
{
    uint32_t capacity = ctx->playMaxPktBytes > 0 ? ctx->playMaxPktBytes : ctx->playMaxPacketSize;
    const size_t bufferSize = static_cast<size_t>(capacity) * ctx->playIsoPackets * ISO_TRANSFER_COUNT;
    for (int i = 0; i < ISO_TRANSFER_COUNT; i++) {
        if (ctx->playTransfer[i] == nullptr) {
            ctx->playTransfer[i] = libusb_alloc_transfer(PLAY_ISO_PACKETS_MAX);
            if (ctx->playTransfer[i] == nullptr) {
                FreeStreamTransfers(ctx, true);
                return AUDIO_DDK_MEMORY_ERROR;
            }
        }
    }
    if (ctx->playTransferBuf.size() < bufferSize) {
        try {
            ctx->playTransferBuf.resize(bufferSize, 0);
        } catch (const std::bad_alloc&) {
            return AUDIO_DDK_MEMORY_ERROR;
        }
    }
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::PreparePlaybackFeedback(AudioDeviceContext* ctx)
{
    if (ctx->playFeedbackEndpoint == 0) {
        for (const auto& cfg : ctx->capsTable) {
            if (!cfg.isInput && cfg.endpoint == ctx->deviceInfo.playEndpoint && cfg.usesFeedback) {
                ctx->playFeedbackEndpoint = cfg.feedbackEndpoint;
                break;
            }
        }
    }
    if (ctx->playFeedbackEndpoint != 0) {
        if (ctx->playFeedbackBuf.size() < FEEDBACK_HIGH_SPEED_BYTES) {
            try {
                ctx->playFeedbackBuf.resize(FEEDBACK_HIGH_SPEED_BYTES, 0);
            } catch (const std::bad_alloc&) {
                return AUDIO_DDK_MEMORY_ERROR;
            }
        }
        if (ctx->playFeedbackTransfer == nullptr) {
            ctx->playFeedbackTransfer = libusb_alloc_transfer(1);
            if (ctx->playFeedbackTransfer == nullptr) {
                return AUDIO_DDK_MEMORY_ERROR;
            }
        }
        int32_t ret = SubmitFeedback(ctx);
        if (ret != AUDIO_DDK_SUCCESS) {
            return ret;
        }
    }
    return AUDIO_DDK_SUCCESS;
}

void LinuxAudioOsAdapter::LogPlaybackStart(AudioDeviceContext* ctx)
{
    const uint32_t capacity = ctx->playMaxPktBytes > 0 ? ctx->playMaxPktBytes : ctx->playMaxPacketSize;
    const size_t bufferSize = static_cast<size_t>(capacity) * ctx->playIsoPackets * ISO_TRANSFER_COUNT;
    HDF_LOGI("AudioPlayDiag start ctx=%{public}p if=%{public}d alt=%{public}u ep=0x%{public}02X "
             "rate=%{public}u channels=%{public}u format=%{public}d clock=%{public}u "
             "frameBytes=%{public}u capacity=%{public}u intervalUs=%{public}u",
             ctx, ctx->playInterfaceIndex, static_cast<unsigned int>(ctx->playAltsetting),
             static_cast<unsigned int>(ctx->deviceInfo.playEndpoint), ctx->playSampleRate,
             static_cast<unsigned int>(ctx->playChannels), static_cast<int>(ctx->playFormat),
             static_cast<unsigned int>(ctx->playClockId), ctx->playFrameSize, capacity, ctx->playServiceIntervalUs);
    HDF_LOGI("AudioPlayDiag queue ctx=%{public}p packetsPerObject=%{public}d objects=%{public}d "
             "objectUs=%{public}u queuedUs=%{public}u bufferBytes=%{public}llu",
             ctx, ctx->playIsoPackets, ISO_TRANSFER_COUNT,
             ctx->playServiceIntervalUs * static_cast<uint32_t>(ctx->playIsoPackets),
             ctx->playServiceIntervalUs * static_cast<uint32_t>(ctx->playIsoPackets * ISO_TRANSFER_COUNT),
             static_cast<unsigned long long>(bufferSize));
}

int32_t LinuxAudioOsAdapter::LaunchPlaybackThread(AudioDeviceContext* ctx)
{
    ctx->playDiagnostics.nextLogMs = 0;
    ctx->isPlaying = true;
    ctx->playbackDone = false;
    ctx->playbackThreadDone = false;
    ctx->playStartComplete = false;
    ctx->playStartResult = AUDIO_DDK_SUCCESS;
    try {
        ctx->playbackThread = std::thread(&LinuxAudioOsAdapter::PlaybackThread, this, ctx);
    } catch (const std::system_error& e) {
        ctx->isPlaying = false;
        ctx->playbackDone = true;
        ctx->playbackThreadDone = true;
        if (!StopFeedback(ctx, std::chrono::steady_clock::time_point::max())) {
            return AUDIO_DDK_TIMEOUT;
        }
        FreeFeedbackTransfer(ctx);
        return AUDIO_DDK_IO_ERROR;
    }
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::FinishPlaybackStart(AudioDeviceContext* ctx)
{
    if (ctx->playStartResult != AUDIO_DDK_SUCCESS) {
        ctx->isPlaying = false;
        ctx->playbackDone = true;
        int32_t pauseRet = PauseStream(ctx, true);
        if (pauseRet != AUDIO_DDK_SUCCESS) {
            return pauseRet;
        }
        if (!StopFeedback(ctx, std::chrono::steady_clock::time_point::max())) {
            return AUDIO_DDK_TIMEOUT;
        }
        FreeStreamTransfers(ctx, true);
        FreeFeedbackTransfer(ctx);
        return ctx->playStartResult;
    }
    LogPlaybackDiagnostics(ctx, "start-ready", true);
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::StartPlayStream(AudioDeviceContext* ctx)
{
    if (ctx == nullptr || ctx->handle == nullptr) {
        return AUDIO_DDK_DEVICE_NOT_FOUND;
    }
    if (!ctx->playConfigured || ctx->playFrameSize == 0 || ctx->playMaxPacketSize == 0) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    if (ctx->playError.load() != 0) {
        return ctx->playError.load();
    }
    if (ctx->isPlaying.load()) {
        return AUDIO_DDK_SUCCESS;
    }
    if (ctx->playbackThread.joinable() || ctx->playInflight.load() != 0 || ctx->playCbActive.load() != 0) {
        int32_t ret = PauseStream(ctx, true);
        if (ret != AUDIO_DDK_SUCCESS) {
            return ret;
        }
    }
    ResetPlaybackStartState(ctx);
    int32_t ret = AllocatePlaybackTransfers(ctx);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    ret = PreparePlaybackFeedback(ctx);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    LogPlaybackStart(ctx);
    ret = LaunchPlaybackThread(ctx);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    {
        std::unique_lock<std::mutex> lock(ctx->streamStartMutex);
        ctx->streamStartCv.wait(lock, [ctx]() { return ctx->playStartComplete; });
    }
    return FinishPlaybackStart(ctx);
}

int32_t LinuxAudioOsAdapter::StopPlayStream(AudioDeviceContext* ctx)
{
    if (ctx == nullptr) {
        return AUDIO_DDK_DEVICE_NOT_FOUND;
    }
    int32_t ret = PauseStream(ctx, true);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    if (!StopFeedback(ctx, std::chrono::steady_clock::time_point::max())) {
        return AUDIO_DDK_TIMEOUT;
    }
    ctx->playDraining = false;
    ctx->playDrainFailure = false;
    ResetPlayPendingFromBuffer(ctx);
    ctx->playError = 0;
    LogPlaybackDiagnostics(ctx, "stop-ready", true);
#ifdef AUDIO_DDK_PCM_TRACE
    LogPlaybackDigests(ctx, "stop-digests");
#endif
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::DrainStream(AudioDeviceContext* ctx, uint8_t direction)
{
    if (ctx == nullptr) {
        return AUDIO_DDK_DEVICE_NOT_FOUND;
    }
    if (direction == STREAM_DIRECTION_PLAYBACK) {
        return DrainPlayback(ctx);
    }
    if (direction != STREAM_DIRECTION_CAPTURE) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    return DrainCapture(ctx);
}

int32_t LinuxAudioOsAdapter::DrainEmptyPlayback(AudioDeviceContext* ctx)
{
    bool failed = ctx->playDrainFailure.exchange(false);
    int32_t ret = PauseStream(ctx, true);
    if (ret == AUDIO_DDK_SUCCESS) {
        if (!StopFeedback(ctx, std::chrono::steady_clock::time_point::max())) {
            return AUDIO_DDK_TIMEOUT;
        }
    }
    if (ret == AUDIO_DDK_SUCCESS && failed) {
        return AUDIO_DDK_IO_ERROR;
    }
    return ret;
}

int32_t LinuxAudioOsAdapter::DrainPlayback(AudioDeviceContext* ctx)
{
    if (!ctx->playConfigured) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    if (ctx->playError.load() != 0) {
        return ctx->playError.load();
    }
    if (!ctx->isPlaying.load()) {
        return ctx->playBusinessPending.load() == 0 ? AUDIO_DDK_SUCCESS : AUDIO_DDK_INVALID_OPERATION;
    }
    if (ctx->playBusinessPending.load() == 0) {
        return DrainEmptyPlayback(ctx);
    }
    ctx->playDraining = true;
    {
        std::unique_lock<std::mutex> lock(ctx->streamStopMutex);
        ctx->streamStopCv.wait(lock,
                               [ctx]() { return ctx->playBusinessPending.load() == 0 || ctx->playError.load() != 0; });
    }
    if (ctx->playError.load() != 0) {
        ctx->playDraining = false;
        return ctx->playError.load();
    }
    int32_t ret = PauseStream(ctx, true);
    if (!StopFeedback(ctx, std::chrono::steady_clock::time_point::max())) {
        return AUDIO_DDK_TIMEOUT;
    }
    bool failed = ctx->playDrainFailure.exchange(false);
    ctx->playDraining = false;
    ctx->playError = 0;
    ResetPlayPendingFromBuffer(ctx);
    if (ret == AUDIO_DDK_SUCCESS && failed) {
        return AUDIO_DDK_IO_ERROR;
    }
    return ret;
}

int32_t LinuxAudioOsAdapter::DrainCapture(AudioDeviceContext* ctx)
{
    // 数据排空由客户端读取并执行本地回调；服务只确认采集已停止。
    if (!ctx->captureReadAvailable || ctx->isCapturing.load() || ctx->captureInflight.load() != 0 ||
        ctx->captureCbActive.load() != 0) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::FlushStream(AudioDeviceContext* ctx, uint8_t direction)
{
    if (ctx == nullptr) {
        return AUDIO_DDK_DEVICE_NOT_FOUND;
    }
    if (direction == STREAM_DIRECTION_PLAYBACK) {
        return FlushPlayback(ctx);
    }
    if (direction != STREAM_DIRECTION_CAPTURE) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    return FlushCapture(ctx);
}

int32_t LinuxAudioOsAdapter::FlushPlayback(AudioDeviceContext* ctx)
{
    if (ctx->isPlaying.load() || ctx->playbackThread.joinable() || ctx->playInflight.load() != 0 ||
        ctx->playCbActive.load() != 0 || ctx->playFeedbackActive.load() || ctx->feedbackCbActive.load() != 0) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    ctx->playBuffer->Clear();
    SetPlayPending(ctx, 0);
    {
        std::lock_guard<std::mutex> lock(ctx->playRetryMutex);
        ctx->playPendingPcm.clear();
    }
    ResetFeedbackRate(ctx);
    ctx->playDrainFailure = false;
    ctx->playTransferBuf.assign(ctx->playTransferBuf.size(), 0);
    for (int index = 0; index < ISO_TRANSFER_COUNT; index++) {
        ClearPlayTransferBusiness(ctx, index);
    }
    ctx->playSampleAccum = 0;
    ctx->playError = 0;
    LogPlaybackDiagnostics(ctx, "flush-ready", true);
#ifdef AUDIO_DDK_PCM_TRACE
    LogPlaybackDigests(ctx, "flush-digests");
    auto& diag = ctx->playDiagnostics;
    diag.traceRound.fetch_add(1);
    diag.serviceWrites = 0;
    diag.queueWrites = 0;
    diag.preparedBlocks = 0;
    diag.completedBlocks = 0;
    diag.acceptedDigest = PCM_DIGEST_OFFSET;
    diag.preparedDigest = PCM_DIGEST_OFFSET;
    diag.tracedAcceptedBytes = 0;
    diag.tracedPreparedBytes = 0;
#endif
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::FlushCapture(AudioDeviceContext* ctx)
{
    std::lock_guard<std::mutex> lock(ctx->captureDeliveryMutex);
    ctx->captureBuffer->Clear();
    ctx->captureOverflowPending = false;
    ++ctx->captureReadGeneration;
    ctx->captureDeliveryCv.notify_all();
    return AUDIO_DDK_SUCCESS;
}

namespace AudioAdapterInternal {
void HandlePlaybackCompletion(AudioDeviceContext* ctx, struct libusb_transfer* transfer)
{
    int index = FindPlaybackTransferIndex(ctx, transfer);
    if (index < 0) {
        return;
    }
    const size_t business = ctx->playTransferBusiness[index];
    if (business > 0 && ctx->isPlaying.load() && !ctx->playbackDone.load()) {
        for (int packetIndex = 0; packetIndex < ctx->playIsoPackets; packetIndex++) {
            const size_t packetBusiness = ctx->playTransferPacketBusiness[index][packetIndex];
            if (packetBusiness == 0) {
                continue;
            }
            bool packetOk = transfer->status == LIBUSB_TRANSFER_COMPLETED && packetIndex < transfer->num_iso_packets;
            if (packetOk) {
                const auto& packet = transfer->iso_packet_desc[packetIndex];
                packetOk = packet.status == LIBUSB_TRANSFER_COMPLETED && packet.actual_length >= packetBusiness;
            }
            if (!packetOk) {
                ctx->playDrainFailure = true;
            }
        }
    }
    ClearPlayTransferBusiness(ctx, index);
    if (CompletePlayPending(ctx, business) == 0) {
        ctx->streamStopCv.notify_all();
    }
}
}

void LinuxAudioOsAdapter::ResubmitPlayback(AudioDeviceContext* ctx, struct libusb_transfer* transfer)
{
    std::lock_guard<std::mutex> submitLock(ctx->streamSubmitMutex);
    int index = -1;
    for (int i = 0; i < ISO_TRANSFER_COUNT; i++) {
        if (ctx->playTransfer[i] == transfer) {
            index = i;
            break;
        }
    }
    if (index < 0) {
        TrackTerminate(ctx, true);
        return;
    }
    if (!ctx->playDraining && ctx->playBusinessPending.load() == 0) {
        ctx->streamStopCv.notify_all();
    }
    if (!ctx->isPlaying.load()) {
        TrackTerminate(ctx, true);
        return;
    }
    PreparePlayTransfer(ctx, index);
    int ret = libusb_submit_transfer(transfer);
    if (ret == 0) {
        ctx->playDiagnostics.submitted.fetch_add(1);
        return;
    }
    RequeuePlayTransfer(ctx, index);
    MarkStreamError(ctx, true, AUDIO_DDK_IO_ERROR);
    TrackTerminate(ctx, true);
    return;
}

void LIBUSB_CALL LinuxAudioOsAdapter::PlaybackCallback(struct libusb_transfer* transfer)
{
    if (transfer == nullptr) {
        return;
    }
    AudioDeviceContext* ctx = static_cast<AudioDeviceContext*>(transfer->user_data);
    if (ctx == nullptr) {
        return;
    }
    CallbackActiveGuard guard(ctx, ctx->playCbActive);
    RecordPlaybackCompletion(ctx, transfer);
    if (ctx->playbackDone || !ctx->isPlaying) {
        HandlePlaybackCompletion(ctx, transfer);
        TrackTerminate(ctx, true);
        return;
    }
    if (transfer->status == LIBUSB_TRANSFER_COMPLETED) {
        HandlePlaybackCompletion(ctx, transfer);
        ResubmitPlayback(ctx, transfer);
        return;
    }
    if (transfer->status == LIBUSB_TRANSFER_CANCELLED) {
        HandlePlaybackCompletion(ctx, transfer);
        TrackTerminate(ctx, true);
        return;
    }
    HDF_LOGE("%{public}s: playback transfer status=%{public}d", __func__, transfer->status);
    MarkStreamError(ctx, true,
                    transfer->status == LIBUSB_TRANSFER_NO_DEVICE ? AUDIO_DDK_DEVICE_NOT_FOUND : AUDIO_DDK_IO_ERROR);
    for (int i = 0; i < ISO_TRANSFER_COUNT; i++) {
        if (ctx->playTransfer[i] != nullptr) {
            (void)libusb_cancel_transfer(ctx->playTransfer[i]);
        }
    }
    TrackTerminate(ctx, true);
}

namespace AudioAdapterInternal {
uint32_t ReadFeedbackWord(const uint8_t* data, uint32_t bytes)
{
    uint32_t raw = 0;
    for (uint32_t index = 0; index < bytes; index++) {
        raw |= static_cast<uint32_t>(data[index]) << (PCM_BITS_PER_BYTE * index);
    }
    return raw;
}
}

namespace AudioAdapterInternal {
uint64_t ParseFeedback(const AudioDeviceContext* ctx, const uint8_t* data, uint32_t length)
{
    if (ctx->playFeedbackLength == FEEDBACK_HIGH_SPEED_BYTES) {
        if (length < FEEDBACK_HIGH_SPEED_BYTES) {
            return 0;
        }
        uint32_t raw = ReadFeedbackWord(data, FEEDBACK_HIGH_SPEED_BYTES);
        int32_t signedRaw = static_cast<int32_t>(raw);
        if (signedRaw <= 0) {
            return 0;
        }
        // 高速 UAC2 反馈使用每微帧样本数的 16.16 格式，转换为 Q16 每秒样本数。
        return static_cast<uint64_t>(signedRaw) * FEEDBACK_HIGH_SPEED_INTERVALS;
    }
    if (length < FEEDBACK_FULL_SPEED_BYTES) {
        return 0;
    }
    uint32_t raw = ReadFeedbackWord(data, FEEDBACK_FULL_SPEED_BYTES);
    int32_t signedRaw = static_cast<int32_t>(raw);
    if ((raw & FEEDBACK_FULL_SPEED_SIGN_MASK) != 0) {
        signedRaw = static_cast<int32_t>(raw | FEEDBACK_FULL_SPEED_SIGN_EXTENSION);
    }
    if (signedRaw <= 0) {
        return 0;
    }
    // UAC1 或全速 UAC2 反馈使用每毫秒帧样本数的 10.14 格式。
    return static_cast<uint64_t>(signedRaw) * FEEDBACK_FULL_SPEED_Q16_SCALE;
}
}

void LIBUSB_CALL LinuxAudioOsAdapter::FeedbackCallback(struct libusb_transfer* transfer)
{
    if (transfer == nullptr) {
        return;
    }
    AudioDeviceContext* ctx = static_cast<AudioDeviceContext*>(transfer->user_data);
    if (ctx == nullptr) {
        return;
    }
    CallbackActiveGuard guard(ctx, ctx->feedbackCbActive);
    bool failed = false;
    {
        std::lock_guard<std::recursive_mutex> submitLock(ctx->feedbackSubmitMutex);
        ctx->feedbackInflight = 0;
        if (!ctx->playFeedbackActive.load()) {
            return;
        }
        if (transfer->status == LIBUSB_TRANSFER_COMPLETED) {
            uint32_t length =
                transfer->num_iso_packets > 0 && transfer->iso_packet_desc[0].status == LIBUSB_TRANSFER_COMPLETED
                    ? transfer->iso_packet_desc[0].actual_length
                    : 0;
            uint64_t rateQ16 = ParseFeedback(ctx, transfer->buffer, length);
            if (rateQ16 > 0) {
                ctx->playFeedbackRateQ16 = rateQ16;
                ctx->playFeedbackValid = true;
            }
            if (!ctx->playFeedbackActive.load()) {
                return;
            }
            ctx->feedbackInflight = 1;
            int ret = libusb_submit_transfer(transfer);
            if (ret == 0) {
                return;
            }
            ctx->feedbackInflight = 0;
        }
        ctx->playFeedbackActive = false;
        failed = true;
    }
    if (failed) {
        MarkStreamError(ctx, true, AUDIO_DDK_IO_ERROR);
    }
}
} // 结束 Audio DDK 命名空间。
