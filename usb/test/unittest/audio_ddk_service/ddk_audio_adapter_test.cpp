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

#include <future>
#include <array>
#include <random>
#ifndef AUDIO_USB_MOCK_H
#define AUDIO_USB_MOCK_H

#include <cstdint>
#include <deque>
#include <vector>
#include "libusb.h"

namespace AudioUsbMock {
// 保存一次真实适配层发出的控制请求，供测试核对字段及 OUT 数据。
struct ControlCall {
    uint8_t type;
    uint8_t request;
    uint16_t value;
    uint16_t index;
    uint16_t length;
    unsigned int timeout;
    std::vector<uint8_t> payload;
};

struct ControlReply {
    int result;
    std::vector<uint8_t> payload;
};

// 依次消费预设响应；未预设的控制操作返回 IO 错误，暴露额外请求。
struct State {
    std::deque<ControlReply> replies;
    std::vector<ControlCall> calls;
    int speed = LIBUSB_SPEED_FULL;
    int submitResult = LIBUSB_ERROR_NO_DEVICE;
    int allocationLimit = -1;
    int altResult = LIBUSB_ERROR_NO_DEVICE;
    int initResult = LIBUSB_ERROR_NO_DEVICE;
    int stringResult = LIBUSB_ERROR_NO_DEVICE;
    int cancelResult = LIBUSB_ERROR_NOT_FOUND;
    int releaseResult = 0;
    int attachResult = 0;
    std::string stringValue;
    int listCount = LIBUSB_ERROR_NO_DEVICE;
    int openResult = LIBUSB_ERROR_NO_DEVICE;
    int claimResult = LIBUSB_ERROR_NO_DEVICE;
    int detachResult = LIBUSB_ERROR_NOT_FOUND;
    libusb_config_descriptor* config = nullptr;
    int allocated = 0;
    int freed = 0;
};

State& Get();
void Reset();
libusb_device_handle* Handle();
} // 结束 USB 测试替身命名空间。

#endif

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace AudioUsbMock {
State& Get()
{
    static State state;
    return state;
}

void Reset() { Get() = State {}; }

libusb_device_handle* Handle()
{
    static uint8_t token;
    return reinterpret_cast<libusb_device_handle*>(&token);
}
} // 结束 USB 测试替身命名空间。

int libusb_init(libusb_context** ctx)
{
    if (AudioUsbMock::Get().initResult == 0)
        *ctx = reinterpret_cast<libusb_context*>(AudioUsbMock::Handle());
    return AudioUsbMock::Get().initResult;
}
void libusb_exit(libusb_context*) { }
int libusb_set_option(libusb_context*, enum libusb_option, ...) { return 0; }
ssize_t libusb_get_device_list(libusb_context*, libusb_device*** out)
{
    static libusb_device* list[2] = { reinterpret_cast<libusb_device*>(AudioUsbMock::Handle()), nullptr };
    *out = list;
    return AudioUsbMock::Get().listCount;
}
void libusb_free_device_list(libusb_device**, int) { }
uint8_t libusb_get_bus_number(libusb_device*) { return 1; }
uint8_t libusb_get_device_address(libusb_device*) { return 2; }
libusb_device* libusb_ref_device(libusb_device* dev) { return dev; }
void libusb_unref_device(libusb_device*) { }
int libusb_open(libusb_device*, libusb_device_handle** out)
{
    *out = AudioUsbMock::Handle();
    return AudioUsbMock::Get().openResult;
}
void libusb_close(libusb_device_handle*) { }
libusb_device* libusb_get_device(libusb_device_handle* handle) { return reinterpret_cast<libusb_device*>(handle); }
int libusb_get_device_speed(libusb_device*) { return AudioUsbMock::Get().speed; }
int libusb_get_config_descriptor(libusb_device*, uint8_t, libusb_config_descriptor** out)
{
    *out = AudioUsbMock::Get().config;
    return *out ? 0 : LIBUSB_ERROR_NO_DEVICE;
}
void libusb_free_config_descriptor(libusb_config_descriptor*) { }
int libusb_claim_interface(libusb_device_handle*, int) { return AudioUsbMock::Get().claimResult; }
int libusb_release_interface(libusb_device_handle*, int) { return AudioUsbMock::Get().releaseResult; }
int libusb_attach_kernel_driver(libusb_device_handle*, int) { return AudioUsbMock::Get().attachResult; }
int libusb_detach_kernel_driver(libusb_device_handle*, int) { return AudioUsbMock::Get().detachResult; }
int libusb_set_interface_alt_setting(libusb_device_handle*, int, int) { return AudioUsbMock::Get().altResult; }
int libusb_get_string_descriptor_ascii(libusb_device_handle*, uint8_t, unsigned char* out, int length)
{
    auto& s = AudioUsbMock::Get();
    if (s.stringResult > 0)
        std::memcpy(out, s.stringValue.data(),
            std::min<size_t>(length, std::min<size_t>(s.stringResult, s.stringValue.size())));
    return s.stringResult;
}

int libusb_control_transfer(libusb_device_handle*, uint8_t type, uint8_t request, uint16_t value, uint16_t index,
    unsigned char* data, uint16_t length, unsigned int timeout)
{
    auto& state = AudioUsbMock::Get();
    AudioUsbMock::ControlCall call { type, request, value, index, length, timeout, {} };
    if ((type & 0x80) == 0 && data != nullptr) {
        call.payload.assign(data, data + length);
    }
    state.calls.push_back(call);
    if (state.replies.empty()) {
        return -1;
    }
    auto reply = state.replies.front();
    state.replies.pop_front();
    if ((type & 0x80) != 0 && data != nullptr && reply.result > 0) {
        size_t amount = std::min<size_t>(length, std::min<size_t>(reply.result, reply.payload.size()));
        std::memcpy(data, reply.payload.data(), amount);
    }
    return reply.result;
}

libusb_transfer* libusb_alloc_transfer(int packets)
{
    if (packets < 0)
        return nullptr;
    const auto& state = AudioUsbMock::Get();
    if (state.allocationLimit >= 0 && state.allocated >= state.allocationLimit)
        return nullptr;
    size_t count = static_cast<size_t>(std::max(packets, 1));
    auto* transfer = static_cast<libusb_transfer*>(
        std::calloc(1, sizeof(libusb_transfer) + count * sizeof(libusb_iso_packet_descriptor)));
    if (transfer != nullptr)
        AudioUsbMock::Get().allocated++;
    return transfer;
}
void libusb_free_transfer(libusb_transfer* transfer)
{
    if (transfer != nullptr) {
        AudioUsbMock::Get().freed++;
        std::free(transfer);
    }
}

int libusb_submit_transfer(libusb_transfer*) { return AudioUsbMock::Get().submitResult; }
int libusb_cancel_transfer(libusb_transfer*) { return AudioUsbMock::Get().cancelResult; }
int libusb_handle_events_timeout(libusb_context*, timeval*) { return LIBUSB_ERROR_INTERRUPTED; }
const char* libusb_error_name(int) { return "USB 测试替身返回值"; }

#include "gtest/gtest.h"
#include <sstream>
#include <set>
#include <functional>
#include <condition_variable>
#include <thread>
#include <map>
#define private public
#include "audio_linux_adapter.h"
#undef private
#include "audio_linux_adapter.cpp"
namespace OHOS::HDI::Usb::AudioDdk::V1_0 {

class AudioPcmTest : public testing::Test { };
class AudioRingBufferTest : public testing::Test { };
class AudioResourceTest : public testing::Test { };

// 检查公开格式对应的样本容器、有效位深和静音编码。
HWTEST_F(AudioPcmTest, SixFormatsHaveExpectedStorageAndBits, TestSize.Level1)
{
    const std::array<AudioPcmFormat, 6> formats
        = { AUDIO_PCM_S8, AUDIO_PCM_U8, AUDIO_PCM_16, AUDIO_PCM_24_PACKED, AUDIO_PCM_24_IN32, AUDIO_PCM_32 };
    const uint32_t bytes[] = { 1, 1, 2, 3, 4, 4 };
    const uint8_t bits[] = { 8, 8, 16, 24, 24, 32 };
    for (size_t i = 0; i < formats.size(); i++) {
        EXPECT_EQ(bytes[i], AudioPcmFormatBytes(formats[i]));
        EXPECT_EQ(bits[i], AudioPcmFormatBits(formats[i]));
        EXPECT_EQ(formats[i] == AUDIO_PCM_U8 ? 0x80 : 0, AudioPcmFormatSilence(formats[i]));
    }
}

HWTEST_F(AudioPcmTest, FrameBytesIncludeAllChannels, TestSize.Level1)
{
    EXPECT_EQ(4U, AudioPcmFrameBytes(2, AUDIO_PCM_16));
    EXPECT_EQ(6U, AudioPcmFrameBytes(2, AUDIO_PCM_24_PACKED));
    EXPECT_EQ(32U, AudioPcmFrameBytes(8, AUDIO_PCM_32));
    EXPECT_EQ(0U, AudioPcmFrameBytes(0, AUDIO_PCM_16));
}

HWTEST_F(AudioPcmTest, InvalidFormatReturnsZeroSize, TestSize.Level1)
{
    auto invalid = static_cast<AudioPcmFormat>(255);
    EXPECT_EQ(0U, AudioPcmFormatBytes(invalid));
    EXPECT_EQ(0, AudioPcmFormatBits(invalid));
    EXPECT_EQ(0U, AudioPcmFrameBytes(2, invalid));
}

HWTEST_F(AudioPcmTest, IsoPacketCountCoversOneMillisecondWithinLimit, TestSize.Level1)
{
    EXPECT_EQ(8, PlayIsoPacketsForInterval(125));
    EXPECT_EQ(4, PlayIsoPacketsForInterval(250));
    EXPECT_EQ(2, PlayIsoPacketsForInterval(500));
    EXPECT_EQ(1, PlayIsoPacketsForInterval(1000));
    EXPECT_EQ(1, PlayIsoPacketsForInterval(2000));
    EXPECT_EQ(1, PlayIsoPacketsForInterval(0));
    EXPECT_EQ(8, PlayIsoPacketsForInterval(1));
}

HWTEST_F(AudioRingBufferTest, EmptyQueueReservesOneSlot, TestSize.Level1)
{
    RingBuffer queue(8);
    EXPECT_EQ(8U, queue.Capacity());
    EXPECT_EQ(0U, queue.AvailableToRead());
    EXPECT_EQ(7U, queue.AvailableToWrite());
    EXPECT_TRUE(queue.IsEmpty());
    EXPECT_FALSE(queue.IsFull());
}

HWTEST_F(AudioRingBufferTest, FullQueueAcceptsOnlyAvailableBytes, TestSize.Level1)
{
    RingBuffer queue(8);
    const uint8_t data[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    EXPECT_EQ(7U, queue.Write(data, sizeof(data)));
    EXPECT_TRUE(queue.IsFull());
    EXPECT_EQ(0U, queue.Write(data, 1));
    uint8_t out[9] = {};
    EXPECT_EQ(7U, queue.Read(out, sizeof(out)));
    EXPECT_TRUE(std::equal(out, out + 7, data));
    EXPECT_TRUE(queue.IsEmpty());
}

HWTEST_F(AudioRingBufferTest, WraparoundPreservesByteOrder, TestSize.Level1)
{
    RingBuffer queue(8);
    const uint8_t first[] = { 1, 2, 3, 4, 5, 6 };
    const uint8_t next[] = { 7, 8, 9, 10, 11 };
    uint8_t out[8] = {};
    ASSERT_EQ(6U, queue.Write(first, sizeof(first)));
    ASSERT_EQ(4U, queue.Read(out, 4));
    ASSERT_EQ(5U, queue.Write(next, sizeof(next)));
    ASSERT_EQ(7U, queue.Read(out, sizeof(out)));
    const std::vector<uint8_t> expected = { 5, 6, 7, 8, 9, 10, 11 };
    EXPECT_EQ(expected, std::vector<uint8_t>(out, out + 7));
}

HWTEST_F(AudioRingBufferTest, PeekPreservesReadPosition, TestSize.Level1)
{
    RingBuffer queue(8);
    const uint8_t data[] = { 1, 2, 3 };
    queue.Write(data, sizeof(data));
    uint8_t out[8] = {};
    EXPECT_EQ(3U, queue.Peek(out, sizeof(out)));
    EXPECT_EQ(3U, queue.AvailableToRead());
    EXPECT_TRUE(std::equal(out, out + 3, data));
    EXPECT_EQ(3U, queue.Read(out, sizeof(out)));
    EXPECT_TRUE(std::equal(out, out + 3, data));
}

HWTEST_F(AudioRingBufferTest, ResizePreservesWrappedData, TestSize.Level1)
{
    RingBuffer queue(8);
    const uint8_t first[] = { 1, 2, 3, 4, 5, 6 };
    const uint8_t next[] = { 7, 8, 9, 10 };
    uint8_t out[16] = {};
    queue.Write(first, sizeof(first));
    queue.Read(out, 5);
    queue.Write(next, sizeof(next));
    queue.Resize(16);
    EXPECT_EQ(16U, queue.Capacity());
    ASSERT_EQ(5U, queue.Read(out, sizeof(out)));
    EXPECT_EQ((std::vector<uint8_t> { 6, 7, 8, 9, 10 }), std::vector<uint8_t>(out, out + 5));
}

HWTEST_F(AudioRingBufferTest, SmallerResizeKeepsCapacityAndData, TestSize.Level1)
{
    RingBuffer queue(8);
    const uint8_t data[] = { 1, 2 };
    queue.Write(data, sizeof(data));
    queue.Resize(4);
    EXPECT_EQ(8U, queue.Capacity());
    EXPECT_EQ(2U, queue.AvailableToRead());
}

HWTEST_F(AudioRingBufferTest, ClearAllowsReuse, TestSize.Level1)
{
    RingBuffer queue(8);
    uint8_t data[] = { 1, 2, 3 };
    queue.Write(data, sizeof(data));
    queue.Clear();
    EXPECT_TRUE(queue.IsEmpty());
    EXPECT_EQ(7U, queue.AvailableToWrite());
    EXPECT_EQ(3U, queue.Write(data, sizeof(data)));
}

HWTEST_F(AudioRingBufferTest, ZeroLengthKeepsQueueUnchanged, TestSize.Level1)
{
    RingBuffer queue(8);
    uint8_t data = 1;
    EXPECT_EQ(0U, queue.Write(&data, 0));
    EXPECT_EQ(0U, queue.Read(&data, 0));
    EXPECT_EQ(0U, queue.Peek(&data, 0));
    EXPECT_TRUE(queue.IsEmpty());
}

// 固定种子生成跨越游标边界的操作，用独立 FIFO 模型校验内容与容量。
HWTEST_F(AudioRingBufferTest, DeterministicOperationsMatchFifoModel, TestSize.Level1)
{
    RingBuffer queue(31);
    std::deque<uint8_t> model;
    std::mt19937 random(20261204);
    for (int round = 0; round < 500; round++) {
        uint8_t data[17] = {};
        size_t length = random() % sizeof(data);
        if ((random() & 1) == 0) {
            for (size_t i = 0; i < length; i++)
                data[i] = static_cast<uint8_t>(random());
            size_t expected = std::min(length, 30 - model.size());
            ASSERT_EQ(expected, queue.Write(data, length));
            model.insert(model.end(), data, data + expected);
        } else {
            size_t expected = std::min(length, model.size());
            ASSERT_EQ(expected, queue.Read(data, length));
            for (size_t i = 0; i < expected; i++) {
                ASSERT_EQ(model.front(), data[i]);
                model.pop_front();
            }
        }
        ASSERT_EQ(model.size(), queue.AvailableToRead());
        ASSERT_EQ(30 - model.size(), queue.AvailableToWrite());
    }
}

HWTEST_F(AudioResourceTest, DevicesAndDirectionsOwnSeparateQueues, TestSize.Level1)
{
    AudioDeviceContext first;
    AudioDeviceContext second;
    ASSERT_NE(nullptr, first.playBuffer);
    ASSERT_NE(nullptr, first.captureBuffer);
    ASSERT_NE(nullptr, second.playBuffer);
    const uint8_t bytes[] = { 1, 2, 3, 4 };
    EXPECT_EQ(sizeof(bytes), first.playBuffer->Write(bytes, sizeof(bytes)));
    EXPECT_TRUE(first.captureBuffer->IsEmpty());
    EXPECT_TRUE(second.playBuffer->IsEmpty());
    EXPECT_NE(first.playBuffer, first.captureBuffer);
    EXPECT_NE(first.playBuffer, second.playBuffer);
}

} // 结束 Audio DDK 测试命名空间。
namespace OHOS::HDI::Usb::AudioDdk::V1_0 {

class AudioStreamTest : public testing::Test {
protected:
    void SetUp() override
    {
        ASSERT_NE(nullptr, context_.playBuffer);
        ASSERT_NE(nullptr, context_.captureBuffer);
        context_.playConfigured = true;
        context_.playFrameSize = 4;
        context_.captureConfigured = true;
        context_.captureFrameSize = 4;
        context_.captureReadAvailable = true;
    }

    LinuxAudioOsAdapter adapter_;
    AudioDeviceContext context_;
};

HWTEST_F(AudioStreamTest, WriteBeforeStartAcceptsPcm, TestSize.Level1)
{
    const uint8_t data[] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    uint32_t written = 99;
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter_.Write(&context_, data, sizeof(data), sizeof(data), &written));
    EXPECT_EQ(8U, written);
    EXPECT_EQ(8U, context_.playBusinessPending.load());
    EXPECT_FALSE(context_.isPlaying.load());
    uint8_t out[8] = {};
    ASSERT_EQ(8U, context_.playBuffer->Read(out, sizeof(out)));
    EXPECT_TRUE(std::equal(out, out + 8, data));
}

HWTEST_F(AudioStreamTest, WriteRejectsUnalignedOriginalRequest, TestSize.Level1)
{
    uint8_t data[8] = {};
    uint32_t written = 99;
    EXPECT_EQ(AUDIO_DDK_INVALID_PARAMETER, adapter_.Write(&context_, data, 8, 9, &written));
    EXPECT_EQ(0U, written);
    EXPECT_TRUE(context_.playBuffer->IsEmpty());
    EXPECT_EQ(0U, context_.playBusinessPending.load());
}

HWTEST_F(AudioStreamTest, WritePartialCapacityKeepsCompleteFrames, TestSize.Level1)
{
    delete context_.playBuffer;
    context_.playBuffer = new RingBuffer(11);
    uint8_t data[12] = {};
    uint32_t written = 99;
    ASSERT_EQ(AUDIO_DDK_SUCCESS, adapter_.Write(&context_, data, 12, 12, &written));
    EXPECT_EQ(8U, written);
    ASSERT_EQ(AUDIO_DDK_SUCCESS, adapter_.Write(&context_, data, 4, 4, &written));
    EXPECT_EQ(0U, written);
    EXPECT_EQ(8U, context_.playBusinessPending.load());
}

HWTEST_F(AudioStreamTest, WriteReturnsStoredStreamError, TestSize.Level1)
{
    context_.playError = AUDIO_DDK_IO_ERROR;
    uint8_t data[4] = {};
    uint32_t written = 99;
    EXPECT_EQ(AUDIO_DDK_IO_ERROR, adapter_.Write(&context_, data, 4, 4, &written));
    EXPECT_EQ(0U, written);
    EXPECT_TRUE(context_.playBuffer->IsEmpty());
}

HWTEST_F(AudioStreamTest, WriteRequiresConfiguration, TestSize.Level1)
{
    context_.playConfigured = false;
    uint8_t data[4] = {};
    uint32_t written = 99;
    EXPECT_EQ(AUDIO_DDK_INVALID_PARAMETER, adapter_.Write(&context_, data, 4, 4, &written));
    EXPECT_EQ(0U, written);
}

HWTEST_F(AudioStreamTest, ReadRoundsCapacityDownToFrame, TestSize.Level1)
{
    const uint8_t data[] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    context_.captureBuffer->Write(data, sizeof(data));
    uint8_t out[10];
    std::fill(std::begin(out), std::end(out), 0xA5);
    uint32_t read = 99;
    bool overflow = true;
    ASSERT_EQ(AUDIO_DDK_SUCCESS, adapter_.Read(&context_, out, 7, &read, overflow));
    EXPECT_EQ(4U, read);
    EXPECT_TRUE(std::equal(out, out + 4, data));
    EXPECT_EQ(0xA5, out[4]);
    EXPECT_EQ(4U, context_.captureBuffer->AvailableToRead());
    EXPECT_FALSE(overflow);
}

HWTEST_F(AudioStreamTest, ReadCapacityBelowOneFrameKeepsData, TestSize.Level1)
{
    uint8_t data[4] = { 1, 2, 3, 4 };
    context_.captureBuffer->Write(data, sizeof(data));
    uint32_t read = 99;
    bool overflow = false;
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter_.Read(&context_, data, 3, &read, overflow));
    EXPECT_EQ(0U, read);
    EXPECT_EQ(4U, context_.captureBuffer->AvailableToRead());
}

HWTEST_F(AudioStreamTest, ReadEmptyStoppedQueueReturnsZero, TestSize.Level1)
{
    uint8_t data[4] = {};
    uint32_t read = 99;
    bool overflow = true;
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter_.Read(&context_, data, 4, &read, overflow));
    EXPECT_EQ(0U, read);
    EXPECT_FALSE(overflow);
}

HWTEST_F(AudioStreamTest, ReadDeliversTailBeforeTerminalError, TestSize.Level1)
{
    uint8_t data[4] = { 1, 2, 3, 4 };
    context_.captureBuffer->Write(data, sizeof(data));
    context_.captureError = AUDIO_DDK_DEVICE_NOT_FOUND;
    uint32_t read = 99;
    bool overflow = false;
    ASSERT_EQ(AUDIO_DDK_SUCCESS, adapter_.Read(&context_, data, 4, &read, overflow));
    EXPECT_EQ(4U, read);
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter_.Read(&context_, data, 4, &read, overflow));
    EXPECT_EQ(0U, read);
}

HWTEST_F(AudioStreamTest, ReadReportsEachOverflowOnce, TestSize.Level1)
{
    context_.captureOverflowPending = true;
    uint8_t data[4] = {};
    uint32_t read = 0;
    bool overflow = false;
    ASSERT_EQ(AUDIO_DDK_SUCCESS, adapter_.Read(&context_, data, 4, &read, overflow));
    EXPECT_TRUE(overflow);
    ASSERT_EQ(AUDIO_DDK_SUCCESS, adapter_.Read(&context_, data, 4, &read, overflow));
    EXPECT_FALSE(overflow);
    context_.captureOverflowPending = true;
    ASSERT_EQ(AUDIO_DDK_SUCCESS, adapter_.Read(&context_, data, 4, &read, overflow));
    EXPECT_TRUE(overflow);
}



HWTEST_F(AudioStreamTest, ReadCapsDeliveryAtMaximumBytes, TestSize.Level1)
{
    context_.captureBuffer->Resize(MAX_READ_BYTES + 9);
    std::vector<uint8_t> data(MAX_READ_BYTES + 8, 0x35);
    ASSERT_EQ(data.size(), context_.captureBuffer->Write(data.data(), data.size()));
    std::vector<uint8_t> out(data.size(), 0xA5);
    uint32_t read = 0;
    bool overflow = false;
    ASSERT_EQ(AUDIO_DDK_SUCCESS, adapter_.Read(&context_, out.data(), out.size(), &read, overflow));
    EXPECT_EQ(MAX_READ_BYTES, read);
    EXPECT_EQ(8U, context_.captureBuffer->AvailableToRead());
    EXPECT_EQ(0xA5, out[MAX_READ_BYTES]);
}

HWTEST_F(AudioStreamTest, StopPlayPreservesPcmAndConfiguration, TestSize.Level1)
{
    uint8_t data[4] = {};
    uint32_t written = 0;
    adapter_.Write(&context_, data, 4, 4, &written);
    context_.isPlaying = true;
    ASSERT_EQ(AUDIO_DDK_SUCCESS, adapter_.StopPlayStream(&context_));
    EXPECT_FALSE(context_.isPlaying.load());
    EXPECT_TRUE(context_.playConfigured);
    EXPECT_EQ(4U, context_.playBuffer->AvailableToRead());
    EXPECT_EQ(4U, context_.playBusinessPending.load());
}



HWTEST_F(AudioStreamTest, FlushPlayClearsQueueRetryTransferAndCounters, TestSize.Level1)
{
    uint8_t data[4] = {};
    context_.playBuffer->Write(data, 4);
    context_.playPendingPcm = { 1, 2, 3, 4 };
    context_.playBusinessPending = 8;
    context_.playTransferBuf.assign(16, 0x71);
    context_.playTransferBusiness[0] = 4;
    context_.playTransferPacketBusiness[0][0] = 4;
    context_.playSampleAccum = 1;
    context_.playError = AUDIO_DDK_IO_ERROR;
    ASSERT_EQ(AUDIO_DDK_SUCCESS, adapter_.FlushStream(&context_, 0));
    EXPECT_TRUE(context_.playBuffer->IsEmpty());
    EXPECT_TRUE(context_.playPendingPcm.empty());
    EXPECT_EQ(0U, context_.playBusinessPending.load());
    EXPECT_TRUE(std::all_of(
        context_.playTransferBuf.begin(), context_.playTransferBuf.end(), [](uint8_t b) { return b == 0; }));
    EXPECT_EQ(0U, context_.playTransferBusiness[0]);
    EXPECT_EQ(0U, context_.playTransferPacketBusiness[0][0]);
    EXPECT_EQ(0U, context_.playSampleAccum.load());
    EXPECT_EQ(0, context_.playError.load());
    EXPECT_TRUE(context_.playConfigured);
}



HWTEST_F(AudioStreamTest, PlaybackFlushRequiresStopAndCaptureFlushKeepsRunning, TestSize.Level1)
{
    uint8_t data[4] = {};
    context_.playBuffer->Write(data, 4);
    context_.captureBuffer->Write(data, 4);
    context_.isPlaying = true;
    context_.isCapturing = true;
    EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, adapter_.FlushStream(&context_, 0));
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter_.FlushStream(&context_, 1));
    EXPECT_EQ(4U, context_.playBuffer->AvailableToRead());
    EXPECT_EQ(0U, context_.captureBuffer->AvailableToRead());
    EXPECT_TRUE(context_.isCapturing.load());
}

HWTEST_F(AudioStreamTest, PlaybackFlushRejectsActivityAndCaptureFlushAcceptsActivity, TestSize.Level1)
{
    context_.playInflight = 1;
    EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, adapter_.FlushStream(&context_, 0));
    context_.playInflight = 0;
    context_.playCbActive = 1;
    EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, adapter_.FlushStream(&context_, 0));
    context_.captureInflight = 1;
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter_.FlushStream(&context_, 1));
    context_.captureInflight = 0;
    context_.captureCbActive = 1;
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter_.FlushStream(&context_, 1));
}

HWTEST_F(AudioStreamTest, FlushOneDirectionPreservesOtherDirection, TestSize.Level1)
{
    uint8_t data[4] = {};
    context_.captureBuffer->Write(data, 4);
    ASSERT_EQ(AUDIO_DDK_SUCCESS, adapter_.FlushStream(&context_, 0));
    EXPECT_EQ(4U, context_.captureBuffer->AvailableToRead());
}

HWTEST_F(AudioStreamTest, DrainStoppedEmptyPlaySucceeds, TestSize.Level1)
{
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter_.DrainStream(&context_, 0));
}

HWTEST_F(AudioStreamTest, DrainStoppedPlayWithQueuedDataRequiresStart, TestSize.Level1)
{
    context_.playBusinessPending = 4;
    EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, adapter_.DrainStream(&context_, 0));
}



HWTEST_F(AudioStreamTest, InvalidDirectionAndMissingContextReturnErrors, TestSize.Level1)
{
    EXPECT_EQ(AUDIO_DDK_INVALID_PARAMETER, adapter_.FlushStream(&context_, 2));
    EXPECT_EQ(AUDIO_DDK_INVALID_PARAMETER, adapter_.DrainStream(&context_, 2));
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter_.FlushStream(nullptr, 0));
    uint8_t data[4] = {};
    uint32_t actual = 99;
    bool overflow = true;
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter_.Write(nullptr, data, 4, 4, &actual));
    EXPECT_EQ(0U, actual);
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter_.Read(nullptr, data, 4, &actual, overflow));
    EXPECT_EQ(0U, actual);
    EXPECT_FALSE(overflow);
}

} // 结束 Audio DDK 测试命名空间。
// 在同一测试编译单元中编译真实适配层，直接验证内部协议解析及组包函数。

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {

class AudioProtocolTest : public testing::Test {
protected:
    void SetUp() override { AudioUsbMock::Reset(); }
};

HWTEST_F(AudioProtocolTest, Uac1DiscreteRatesParseFromLittleEndian, TestSize.Level1)
{
    const uint8_t raw[] = { 14, 0x24, 2, 1, 2, 2, 16, 2, 0x44, 0xAC, 0, 0x80, 0xBB, 0 };
    AsFormatDesc result;
    ParseUac1FormatDescriptor(raw, sizeof(raw), result);
    ASSERT_TRUE(result.valid);
    EXPECT_EQ(2, result.channels);
    EXPECT_EQ(2, result.subslotSize);
    EXPECT_EQ(16, result.bitResolution);
    EXPECT_EQ((std::vector<uint32_t> { 44100, 48000 }), result.rates);
}

HWTEST_F(AudioProtocolTest, Uac1TruncatedFrequencyListStaysInvalid, TestSize.Level1)
{
    const uint8_t raw[] = { 11, 0x24, 2, 1, 2, 2, 16, 2, 0x44, 0xAC, 0 };
    AsFormatDesc result;
    ParseUac1FormatDescriptor(raw, sizeof(raw), result);
    EXPECT_FALSE(result.valid);
}

HWTEST_F(AudioProtocolTest, Uac1ContinuousRatesIntersectSupportedCandidates, TestSize.Level1)
{
    const uint8_t raw[] = { 14, 0x24, 2, 1, 2, 2, 16, 0, 0, 0x7D, 0, 0x80, 0xBB, 0 };
    AsFormatDesc result;
    ParseUac1FormatDescriptor(raw, sizeof(raw), result);
    ASSERT_TRUE(result.valid);
    EXPECT_EQ((std::vector<uint32_t> { 32000, 44100, 48000 }), result.rates);
}

HWTEST_F(AudioProtocolTest, Uac2FormatPreservesContainerAndValidBits, TestSize.Level1)
{
    const uint8_t raw[] = { 6, 0x24, 2, 1, 4, 24 };
    AsFormatDesc result;
    ParseUac2FormatDescriptor(raw, sizeof(raw), result);
    ASSERT_TRUE(result.valid);
    EXPECT_EQ(4, result.subslotSize);
    EXPECT_EQ(24, result.bitResolution);
}

HWTEST_F(AudioProtocolTest, Uac2TruncatedFormatStaysInvalid, TestSize.Level1)
{
    const uint8_t raw[] = { 5, 0x24, 2, 1, 4 };
    AsFormatDesc result;
    ParseUac2FormatDescriptor(raw, sizeof(raw), result);
    EXPECT_FALSE(result.valid);
}

HWTEST_F(AudioProtocolTest, PcmMappingDistinguishesSigned8AndUnsigned8, TestSize.Level1)
{
    AudioPcmFormat format = AUDIO_PCM_32;
    ASSERT_TRUE(MapPcmFormat(UacVersion::UAC_1_0, 8, 1, 0, 1, format));
    EXPECT_EQ(AUDIO_PCM_S8, format);
    ASSERT_TRUE(MapPcmFormat(UacVersion::UAC_1_0, 8, 1, 0, 2, format));
    EXPECT_EQ(AUDIO_PCM_U8, format);
    ASSERT_TRUE(MapPcmFormat(UacVersion::UAC_2_0, 8, 1, 2, 0, format));
    EXPECT_EQ(AUDIO_PCM_U8, format);
}

HWTEST_F(AudioProtocolTest, PcmMappingDistinguishesPacked24And24In32, TestSize.Level1)
{
    AudioPcmFormat format = AUDIO_PCM_16;
    ASSERT_TRUE(MapPcmFormat(UacVersion::UAC_2_0, 24, 3, 1, 0, format));
    EXPECT_EQ(AUDIO_PCM_24_PACKED, format);
    ASSERT_TRUE(MapPcmFormat(UacVersion::UAC_2_0, 24, 4, 1, 0, format));
    EXPECT_EQ(AUDIO_PCM_24_IN32, format);
    EXPECT_FALSE(MapPcmFormat(UacVersion::UAC_2_0, 32, 4, 4, 0, format));
}

HWTEST_F(AudioProtocolTest, DescriptorWalkerRejectsIncompleteAndZeroLength, TestSize.Level1)
{
    uint8_t length = 0;
    const uint8_t truncated[] = { 6, 0x24, 1 };
    const uint8_t zero[] = { 0, 0x24 };
    EXPECT_FALSE(ReadExtraDescriptor(truncated, sizeof(truncated), 0, length));
    EXPECT_FALSE(ReadExtraDescriptor(zero, sizeof(zero), 0, length));
    EXPECT_FALSE(ReadExtraDescriptor(nullptr, 0, 0, length));
    EXPECT_FALSE(ReadExtraDescriptor(truncated, sizeof(truncated), -1, length));
}

HWTEST_F(AudioProtocolTest, FullSpeedIntervalUsesMilliseconds, TestSize.Level1)
{
    libusb_endpoint_descriptor ep {};
    ep.bInterval = 1;
    EXPECT_EQ(1000U, GetServiceIntervalUs(AudioUsbMock::Handle(), &ep));
    ep.bInterval = 2;
    EXPECT_EQ(2000U, GetServiceIntervalUs(AudioUsbMock::Handle(), &ep));
}

HWTEST_F(AudioProtocolTest, HighSpeedIntervalUsesMicroframes, TestSize.Level1)
{
    AudioUsbMock::Get().speed = LIBUSB_SPEED_HIGH;
    libusb_endpoint_descriptor ep {};
    ep.bInterval = 1;
    EXPECT_EQ(125U, GetServiceIntervalUs(AudioUsbMock::Handle(), &ep));
    ep.bInterval = 4;
    EXPECT_EQ(1000U, GetServiceIntervalUs(AudioUsbMock::Handle(), &ep));
}

HWTEST_F(AudioProtocolTest, EndpointCapacityDecodesHighBandwidthTransactions, TestSize.Level1)
{
    libusb_endpoint_descriptor ep {};
    ep.wMaxPacketSize = 256 | (2 << 11);
    EXPECT_EQ(256, GetEndpointCapacity(AudioUsbMock::Handle(), &ep));
    AudioUsbMock::Get().speed = LIBUSB_SPEED_HIGH;
    EXPECT_EQ(768, GetEndpointCapacity(AudioUsbMock::Handle(), &ep));
}

HWTEST_F(AudioProtocolTest, RingCapacityFollowsDurationLimitsAndFrameAlignment, TestSize.Level1)
{
    EXPECT_EQ(RING_BUFFER_MIN_SIZE, CalcRingBufferSize(8000, 1, AUDIO_PCM_16));
    EXPECT_EQ(38400U, CalcRingBufferSize(48000, 2, AUDIO_PCM_16));
    EXPECT_EQ(1228800U, CalcRingBufferSize(192000, 8, AUDIO_PCM_32));
    size_t maximum = CalcRingBufferSize(1000000, 8, AUDIO_PCM_24_PACKED);
    EXPECT_LE(maximum, RING_BUFFER_MAX_SIZE);
    EXPECT_EQ(0U, maximum % 24);
}

HWTEST_F(AudioProtocolTest, CapabilityDeduplicationKeepsDirectionsAndEndpointsSeparate, TestSize.Level1)
{
    AudioDeviceContext context;
    AltsettingConfig play;
    play.sampleRate = 48000;
    play.channels = 2;
    play.endpoint = 1;
    auto capture = play;
    capture.isInput = true;
    capture.endpoint = 0x81;
    auto otherEndpoint = play;
    otherEndpoint.endpoint = 2;
    context.altsettings = { play, play, capture, otherEndpoint };
    BuildCleanCapsTable(&context);
    ASSERT_EQ(3U, context.capsTable.size());
    EXPECT_EQ(1, context.capsTable[0].endpoint);
    EXPECT_TRUE(context.capsTable[1].isInput);
    EXPECT_EQ(2, context.capsTable[2].endpoint);
}

HWTEST_F(AudioProtocolTest, CapabilityTableLimitsPublicResultTo32Items, TestSize.Level1)
{
    AudioDeviceContext context;
    for (uint32_t i = 0; i < 40; i++) {
        AltsettingConfig cfg;
        cfg.sampleRate = 8000 + i;
        context.altsettings.push_back(cfg);
    }
    BuildCleanCapsTable(&context);
    ASSERT_EQ(32U, context.capsTable.size());
    EXPECT_EQ(8031U, context.capsTable.back().sampleRate);
}

HWTEST_F(AudioProtocolTest, FullSpeedFeedbackConverts10Dot14ToRateQ16, TestSize.Level1)
{
    AudioDeviceContext context;
    context.playFeedbackLength = 3;
    const uint8_t data[] = { 0, 0, 0x0C }; // 每毫秒 48 个音频帧。
    EXPECT_EQ(uint64_t { 48000 } << 16, ParseFeedback(&context, data, sizeof(data)));
    EXPECT_EQ(0U, ParseFeedback(&context, data, 2));
}

HWTEST_F(AudioProtocolTest, HighSpeedFeedbackConverts16Dot16ToRateQ16, TestSize.Level1)
{
    AudioDeviceContext context;
    context.playFeedbackLength = 4;
    const uint8_t data[] = { 0, 0, 6, 0 }; // 每微帧 6 个音频帧。
    EXPECT_EQ(uint64_t { 48000 } << 16, ParseFeedback(&context, data, sizeof(data)));
    const uint8_t zero[] = { 0, 0, 0, 0 };
    EXPECT_EQ(0U, ParseFeedback(&context, zero, sizeof(zero)));
}

HWTEST_F(AudioProtocolTest, CaptureOverflowRetainsWholeFramesAndReportsLoss, TestSize.Level1)
{
    AudioDeviceContext context;
    delete context.captureBuffer;
    context.captureBuffer = new RingBuffer(9);
    context.captureFrameSize = 4;
    const uint8_t data[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
    WriteCaptureFrames(&context, data, sizeof(data));
    EXPECT_TRUE(context.captureOverflowPending);
    EXPECT_EQ(8U, context.captureBuffer->AvailableToRead());
    uint8_t out[8] = {};
    ASSERT_EQ(8U, context.captureBuffer->Read(out, sizeof(out)));
    EXPECT_EQ((std::vector<uint8_t> { 1, 2, 3, 4, 5, 6, 7, 8 }), std::vector<uint8_t>(out, out + 8));
}

class AudioControlTest : public AudioProtocolTest {
protected:
    void SetUp() override
    {
        AudioProtocolTest::SetUp();
        context_.handle = AudioUsbMock::Handle();
        context_.uacVersion = UacVersion::UAC_1_0;
        context_.playTerminalLink = 1;
        FeatureUnitInfo unit;
        unit.unitId = 5;
        unit.sourceId = 1;
        unit.acInterfaceNumber = 2;
        unit.channelCaps.assign(3, AudioControlCapabilities { true, true, true, true });
        context_.featureUnits.push_back(unit);
    }
    LinuxAudioOsAdapter adapter_;
    AudioDeviceContext context_;
};

HWTEST_F(AudioControlTest, SetVolumeEncodesSignedDbAndTargetFields, TestSize.Level1)
{
    AudioUsbMock::Get().replies.push_back({ 2, {} });
    ASSERT_EQ(AUDIO_DDK_SUCCESS, adapter_.SetVolume(&context_, 0, 1, -768));
    ASSERT_EQ(1U, AudioUsbMock::Get().calls.size());
    const auto& call = AudioUsbMock::Get().calls[0];
    EXPECT_EQ(0x21, call.type);
    EXPECT_EQ(1, call.request);
    EXPECT_EQ(0x0201, call.value);
    EXPECT_EQ(0x0502, call.index);
    EXPECT_EQ((std::vector<uint8_t> { 0, 0xFD }), call.payload);
}

HWTEST_F(AudioControlTest, Uac1GetVolumeUsesGetCurAndDecodesSignedValue, TestSize.Level1)
{
    AudioUsbMock::Get().replies.push_back({ 2, { 0, 0xFD } });
    int16_t volume = 99;
    ASSERT_EQ(AUDIO_DDK_SUCCESS, adapter_.GetVolume(&context_, 0, 0, volume));
    EXPECT_EQ(-768, volume);
    ASSERT_EQ(1U, AudioUsbMock::Get().calls.size());
    EXPECT_EQ(0x81, AudioUsbMock::Get().calls[0].request);
    EXPECT_EQ(0xA1, AudioUsbMock::Get().calls[0].type);
}

HWTEST_F(AudioControlTest, Uac2GetVolumeUsesCur, TestSize.Level1)
{
    context_.uacVersion = UacVersion::UAC_2_0;
    AudioUsbMock::Get().replies.push_back({ 2, { 0, 0 } });
    int16_t volume = 99;
    ASSERT_EQ(AUDIO_DDK_SUCCESS, adapter_.GetVolume(&context_, 0, 0, volume));
    EXPECT_EQ(0, volume);
    ASSERT_EQ(1U, AudioUsbMock::Get().calls.size());
    EXPECT_EQ(1, AudioUsbMock::Get().calls[0].request);
}

HWTEST_F(AudioControlTest, ShortVolumeReplyKeepsOutputUnchanged, TestSize.Level1)
{
    AudioUsbMock::Get().replies.push_back({ 1, { 0 } });
    int16_t volume = -123;
    EXPECT_EQ(AUDIO_DDK_IO_ERROR, adapter_.GetVolume(&context_, 0, 0, volume));
    EXPECT_EQ(-123, volume);
}

HWTEST_F(AudioControlTest, UnsupportedControlAvoidsUsbRequest, TestSize.Level1)
{
    context_.featureUnits[0].channelCaps[0].volumeWritable = false;
    EXPECT_EQ(AUDIO_DDK_NOT_SUPPORTED, adapter_.SetVolume(&context_, 0, 0, -768));
    EXPECT_TRUE(AudioUsbMock::Get().calls.empty());
}

HWTEST_F(AudioControlTest, SetAndGetMuteUseIndependentSelector, TestSize.Level1)
{
    AudioUsbMock::Get().replies.push_back({ 1, {} });
    AudioUsbMock::Get().replies.push_back({ 1, { 1 } });
    ASSERT_EQ(AUDIO_DDK_SUCCESS, adapter_.SetMute(&context_, 0, 2, true));
    bool muted = false;
    ASSERT_EQ(AUDIO_DDK_SUCCESS, adapter_.GetMute(&context_, 0, 2, muted));
    EXPECT_TRUE(muted);
    ASSERT_EQ(2U, AudioUsbMock::Get().calls.size());
    EXPECT_EQ(0x0102, AudioUsbMock::Get().calls[0].value);
    EXPECT_EQ((std::vector<uint8_t> { 1 }), AudioUsbMock::Get().calls[0].payload);
}

HWTEST_F(AudioControlTest, Uac1RangeUsesThreeRequestsAndCachesResult, TestSize.Level1)
{
    AudioUsbMock::Get().replies = { { 2, { 0, 0xC4 } }, { 2, { 0, 0 } }, { 2, { 0x80, 0 } } };
    AudioVolumeRange range {};
    ASSERT_EQ(AUDIO_DDK_SUCCESS, adapter_.GetVolumeRange(&context_, 0, 0, range));
    EXPECT_EQ(-15360, range.min);
    EXPECT_EQ(0, range.max);
    EXPECT_EQ(128, range.step);
    ASSERT_EQ(3U, AudioUsbMock::Get().calls.size());
    EXPECT_EQ(0x82, AudioUsbMock::Get().calls[0].request);
    EXPECT_EQ(0x83, AudioUsbMock::Get().calls[1].request);
    EXPECT_EQ(0x84, AudioUsbMock::Get().calls[2].request);
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter_.GetVolumeRange(&context_, 0, 0, range));
    EXPECT_EQ(3U, AudioUsbMock::Get().calls.size());
}

HWTEST_F(AudioControlTest, Uac2RangeDecodesSingleSegment, TestSize.Level1)
{
    context_.uacVersion = UacVersion::UAC_2_0;
    AudioUsbMock::Get().replies.push_back({ 8, { 1, 0, 0, 0xC4, 0, 0, 0x80, 0 } });
    AudioVolumeRange range {};
    ASSERT_EQ(AUDIO_DDK_SUCCESS, adapter_.GetVolumeRange(&context_, 0, 0, range));
    EXPECT_EQ(-15360, range.min);
    EXPECT_EQ(128, range.step);
    ASSERT_EQ(1U, AudioUsbMock::Get().calls.size());
    EXPECT_EQ(2, AudioUsbMock::Get().calls[0].request);
}

HWTEST_F(AudioControlTest, Uac2MultipleRangesPreserveOutputAndReturnUnsupported, TestSize.Level1)
{
    context_.uacVersion = UacVersion::UAC_2_0;
    AudioUsbMock::Get().replies.push_back({ 2, { 2, 0 } });
    AudioVolumeRange range { -123, 45, 6 };
    EXPECT_EQ(AUDIO_DDK_NOT_SUPPORTED, adapter_.GetVolumeRange(&context_, 0, 0, range));
    EXPECT_EQ(-123, range.min);
    EXPECT_EQ(45, range.max);
    EXPECT_EQ(6, range.step);
    EXPECT_TRUE(context_.volumeRangeCache.empty());
}

HWTEST_F(AudioControlTest, RawRequestPreservesFieldsAndAcceptsShortResponse, TestSize.Level1)
{
    AudioUsbMock::Get().replies.push_back({ 2, { 0xAB, 0xCD } });
    uint8_t data[4] = {};
    uint32_t transferred = 99;
    ASSERT_EQ(AUDIO_DDK_SUCCESS,
        adapter_.SendControlRequest(&context_, 0xC1, 0x77, 0x1234, 0x5678, data, 4, 900, transferred));
    EXPECT_EQ(2U, transferred);
    EXPECT_EQ(0xAB, data[0]);
    EXPECT_EQ(0xCD, data[1]);
    ASSERT_EQ(1U, AudioUsbMock::Get().calls.size());
    const auto& call = AudioUsbMock::Get().calls[0];
    EXPECT_EQ(0xC1, call.type);
    EXPECT_EQ(0x77, call.request);
    EXPECT_EQ(0x1234, call.value);
    EXPECT_EQ(0x5678, call.index);
    EXPECT_EQ(4, call.length);
    EXPECT_EQ(900U, call.timeout);
}

HWTEST_F(AudioControlTest, ZeroLengthControlTransferSucceeds, TestSize.Level1)
{
    AudioUsbMock::Get().replies.push_back({ 0, {} });
    uint32_t transferred = 99;
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter_.SendControlRequest(&context_, 0x40, 1, 0, 0, nullptr, 0, 100, transferred));
    EXPECT_EQ(0U, transferred);
}

HWTEST_F(AudioControlTest, UsbErrorsMapToPublicErrorsAndZeroTransferCount, TestSize.Level1)
{
    const int errors[] = { LIBUSB_ERROR_PIPE, LIBUSB_ERROR_TIMEOUT, LIBUSB_ERROR_NO_DEVICE, -1 };
    const int expected[]
        = { AUDIO_DDK_NOT_SUPPORTED, AUDIO_DDK_TIMEOUT, AUDIO_DDK_DEVICE_NOT_FOUND, AUDIO_DDK_IO_ERROR };
    for (size_t i = 0; i < 4; i++) {
        AudioUsbMock::Get().replies.push_back({ errors[i], {} });
        uint32_t transferred = 99;
        EXPECT_EQ(expected[i], adapter_.SendControlRequest(&context_, 0x40, 1, 0, 0, nullptr, 0, 100, transferred));
        EXPECT_EQ(0U, transferred);
    }
}

// 模拟启动阶段的实际失败，核对线程、回调和已分配传输对象全部收尾。








} // 结束 Audio DDK 测试命名空间。

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
class AudioTransferCoverageTest : public testing::Test {
protected:
    void SetUp() override { AudioUsbMock::Reset(); }
};
// 按真实回调入口遍历 USB 完成状态，核对错误、计数及 PCM 交付结果。
HWTEST_F(AudioTransferCoverageTest, CaptureCallbackStatusMatrix, TestSize.Level1)
{
    LinuxAudioOsAdapter::CaptureCallback(nullptr);
    for (int active = 0; active < 3; ++active)
        for (int status = 0; status <= 6; ++status)
            for (int submit : { 0, -1 }) {
                AudioDeviceContext ctx;
                auto* t = libusb_alloc_transfer(3);
                ASSERT_NE(nullptr, t);
                uint8_t data[12] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
                t->user_data = &ctx;
                t->buffer = data;
                t->num_iso_packets = 3;
                t->status = static_cast<libusb_transfer_status>(status);
                for (int i = 0; i < 3; ++i) {
                    t->iso_packet_desc[i].length = 4;
                    t->iso_packet_desc[i].actual_length = i == 1 ? 0 : 4;
                    t->iso_packet_desc[i].status = i == 2 ? LIBUSB_TRANSFER_ERROR : LIBUSB_TRANSFER_COMPLETED;
                }
                ctx.captureTransfer[0] = t;
                ctx.captureInflight = 1;
                ctx.captureFrameSize = 4;
                ctx.isCapturing = active != 0;
                ctx.captureDone = active == 2;
                AudioUsbMock::Get().submitResult = submit;
                LinuxAudioOsAdapter::CaptureCallback(t);
                EXPECT_EQ(0, ctx.captureCbActive.load());
                if (active == 1 && status == 0)
                    EXPECT_EQ(4, ctx.captureBuffer->AvailableToRead());
                if (active != 1 || status != 0 || submit != 0)
                    EXPECT_EQ(0, ctx.captureInflight.load());
                libusb_free_transfer(t);
            }
}
HWTEST_F(AudioTransferCoverageTest, PlaybackCallbackStatusMatrix, TestSize.Level1)
{
    LinuxAudioOsAdapter::PlaybackCallback(nullptr);
    for (int active = 0; active < 3; ++active)
        for (int status = 0; status <= 6; ++status)
            for (int submit : { 0, -1 }) {
                AudioDeviceContext ctx;
                auto* t = libusb_alloc_transfer(2);
                ASSERT_NE(nullptr, t);
                uint8_t data[16] = {};
                t->buffer = data;
                t->user_data = &ctx;
                t->num_iso_packets = 2;
                t->status = static_cast<libusb_transfer_status>(status);
                for (int i = 0; i < 2; ++i) {
                    t->iso_packet_desc[i].length = 8;
                    t->iso_packet_desc[i].actual_length = 8;
                    t->iso_packet_desc[i].status = LIBUSB_TRANSFER_COMPLETED;
                }
                ctx.playTransfer[0] = t;
                ctx.playInflight = 1;
                ctx.playFrameSize = 4;
                ctx.playMaxPktBytes = 8;
                ctx.playIsoPackets = 2;
                ctx.playTransferBusiness[0] = 4;
                ctx.playTransferPacketBusiness[0][0] = 4;
                ctx.playBusinessPending = 4;
                ctx.isPlaying = active != 0;
                ctx.playbackDone = active == 2;
                AudioUsbMock::Get().submitResult = submit;
                LinuxAudioOsAdapter::PlaybackCallback(t);
                EXPECT_EQ(0, ctx.playCbActive.load());
                if (active != 1 || status != 0 || submit != 0)
                    EXPECT_EQ(0, ctx.playInflight.load());
                libusb_free_transfer(t);
            }
}
HWTEST_F(AudioTransferCoverageTest, FeedbackCallbackAndSignedRateMatrix, TestSize.Level1)
{
    LinuxAudioOsAdapter::FeedbackCallback(nullptr);
    for (int length : { 2, 3, 4 })
        for (int status = 0; status <= 6; ++status)
            for (int submit : { 0, -1 })
                for (int active : { 0, 1 }) {
                    AudioDeviceContext ctx;
                    auto* t = libusb_alloc_transfer(1);
                    ASSERT_NE(nullptr, t);
                    uint8_t data[4] = { 0, 0, 12, 0 };
                    t->buffer = data;
                    t->user_data = &ctx;
                    t->num_iso_packets = 1;
                    t->status = static_cast<libusb_transfer_status>(status);
                    t->iso_packet_desc[0].status = LIBUSB_TRANSFER_COMPLETED;
                    t->iso_packet_desc[0].actual_length = length;
                    ctx.playFeedbackLength = length == 4 ? 4 : 3;
                    ctx.playFeedbackActive = active != 0;
                    ctx.feedbackInflight = 1;
                    AudioUsbMock::Get().submitResult = submit;
                    LinuxAudioOsAdapter::FeedbackCallback(t);
                    EXPECT_EQ(0, ctx.feedbackCbActive.load());
                    EXPECT_EQ(active && status == 0 && submit == 0, ctx.playFeedbackActive.load());
                    libusb_free_transfer(t);
                }
    AudioDeviceContext ctx;
    uint8_t data[4] = { 0, 0, 0, 0 };
    for (int length : { 3, 4 }) {
        ctx.playFeedbackLength = length;
        EXPECT_EQ(0, ParseFeedback(&ctx, data, length));
        data[length - 1] = 0x80;
        EXPECT_EQ(0, ParseFeedback(&ctx, data, length));
        data[length - 1] = 0;
    }
}
HWTEST_F(AudioTransferCoverageTest, SubmitBatchPreservesCountsAndRollback, TestSize.Level1)
{
    LinuxAudioOsAdapter adapter;
    for (int submit : { 0, -1 }) {
        AudioDeviceContext ctx;
        ctx.handle = AudioUsbMock::Handle();
        ctx.isPlaying = true;
        ctx.playbackDone = false;
        ctx.playFrameSize = 4;
        ctx.playMaxPktBytes = 8;
        ctx.playIsoPackets = 1;
        ctx.captureMaxPacketSize = 8;
        EXPECT_EQ(AUDIO_DDK_MEMORY_ERROR, adapter.SubmitPlayBatch(&ctx));
        EXPECT_EQ(AUDIO_DDK_MEMORY_ERROR, adapter.SubmitCaptureBatch(&ctx));
        ctx.playTransferBuf.resize(64);
        ctx.captureTransferBuf.resize(64);
        for (int i = 0; i < 8; ++i) {
            ctx.playTransfer[i] = libusb_alloc_transfer(1);
            ctx.captureTransfer[i] = libusb_alloc_transfer(1);
        }
        AudioUsbMock::Get().submitResult = submit;
        EXPECT_EQ(submit == 0 ? AUDIO_DDK_SUCCESS : AUDIO_DDK_IO_ERROR, adapter.SubmitPlayBatch(&ctx));
        EXPECT_EQ(submit == 0 ? AUDIO_DDK_SUCCESS : AUDIO_DDK_IO_ERROR, adapter.SubmitCaptureBatch(&ctx));
        EXPECT_EQ(submit == 0 ? 8 : 0, ctx.playInflight.load());
        EXPECT_EQ(submit == 0 ? 8 : 0, ctx.captureInflight.load());
        ctx.playInflight = 0;
        ctx.captureInflight = 0;
        adapter.FreeStreamTransfers(&ctx, true);
        adapter.FreeStreamTransfers(&ctx, false);
        for (int i = 0; i < 8; ++i) {
            EXPECT_EQ(nullptr, ctx.playTransfer[i]);
            EXPECT_EQ(nullptr, ctx.captureTransfer[i]);
        }
    }
}
}
namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
// 描述符参数矩阵同时验证配置内容与端点容量筛选，覆盖采集、同步及反馈播放路径。
HWTEST_F(AudioTransferCoverageTest, Uac1AlternateEndpointMatrix, TestSize.Level1)
{
    for (int channels : { 0, 1, 2, 9 })
        for (int tag : { 1, 2, 3 })
            for (int type : { 1, 2 })
                for (int attributes : { 1, 5, 9, 13, 17, 2 })
                    for (int endpoint : { 1, 129 })
                        for (int capacity : { 0, 8, 192, 512 }) {
                            AudioDeviceContext ctx;
                            ctx.handle = AudioUsbMock::Handle();
                            ctx.uacVersion = UacVersion::UAC_1_0;
                            uint8_t raw[] = { 7, 0x24, 1, 1, 0, static_cast<uint8_t>(tag), 0, 11, 0x24, 2,
                                static_cast<uint8_t>(type), static_cast<uint8_t>(channels), 2, 16, 1, 0x80, 0xbb, 0 };
                            libusb_endpoint_descriptor ep[2] = {};
                            ep[0].bEndpointAddress = endpoint;
                            ep[0].bmAttributes = attributes;
                            ep[0].wMaxPacketSize = capacity;
                            ep[0].bInterval = 1;
                            ep[1].bEndpointAddress = 0x82;
                            ep[1].bmAttributes = 0x11;
                            ep[1].wMaxPacketSize = 3;
                            ep[1].bInterval = 1;
                            libusb_interface_descriptor desc = {};
                            desc.extra = raw;
                            desc.extra_length = sizeof(raw);
                            desc.endpoint = ep;
                            desc.bNumEndpoints = 2;
                            desc.bAlternateSetting = 1;
                            desc.bInterfaceNumber = 2;
                            bool malformed = false;
                            int32_t error = -1;
                            bool accepted = ParseAsInterface(&ctx, &desc, malformed, error);
                            EXPECT_EQ(AUDIO_DDK_SUCCESS, error);
                            if (channels == 0 || channels > 8 || tag == 3 || type != 1)
                                EXPECT_FALSE(accepted);
                            for (const auto& cfg : ctx.altsettings) {
                                EXPECT_EQ(48000, cfg.sampleRate);
                                EXPECT_EQ(channels, cfg.channels);
                                EXPECT_EQ(endpoint, cfg.endpoint);
                                EXPECT_LE(cfg.requiredPacketSize, cfg.maxPacketSize);
                                EXPECT_EQ(endpoint == 129, cfg.isInput);
                            }
                            if (channels == 2 && tag == 1 && type == 1 && attributes == 9 && capacity == 192) {
                                ASSERT_EQ(1, ctx.altsettings.size());
                                EXPECT_EQ(AUDIO_PCM_16, ctx.altsettings[0].format);
                            }
                        }
}
HWTEST_F(AudioTransferCoverageTest, DescriptorFallbackAndMalformedBoundaries, TestSize.Level1)
{
    AudioDeviceContext ctx;
    ctx.handle = AudioUsbMock::Handle();
    ctx.uacVersion = UacVersion::UAC_1_0;
    uint8_t general[] = { 7, 0x24, 1, 1, 0, 1, 0 };
    uint8_t format[] = { 11, 0x24, 2, 1, 2, 2, 16, 1, 0x80, 0xbb, 0 };
    libusb_endpoint_descriptor ep = {};
    ep.bEndpointAddress = 0x81;
    ep.bmAttributes = 1;
    ep.wMaxPacketSize = 192;
    ep.bInterval = 1;
    ep.extra = format;
    ep.extra_length = sizeof(format);
    libusb_interface_descriptor desc = {};
    desc.extra = general;
    desc.extra_length = sizeof(general);
    desc.endpoint = &ep;
    desc.bNumEndpoints = 1;
    bool malformed;
    int32_t error;
    EXPECT_TRUE(ParseAsInterface(&ctx, &desc, malformed, error));
    ASSERT_EQ(1, ctx.altsettings.size());
    for (int length = 0; length < 11; ++length) {
        ctx.altsettings.clear();
        ep.extra_length = length;
        EXPECT_FALSE(ParseAsInterface(&ctx, &desc, malformed, error));
        EXPECT_TRUE(malformed);
    }
    ep.extra_length = 11;
    for (int length = 0; length < 7; ++length) {
        desc.extra_length = length;
        EXPECT_FALSE(ParseAsInterface(&ctx, &desc, malformed, error));
        EXPECT_TRUE(malformed);
    }
    desc.bNumEndpoints = 0;
    EXPECT_FALSE(ParseAsInterface(&ctx, &desc, malformed, error));
}
HWTEST_F(AudioTransferCoverageTest, ClockGraphResolutionAndCycleLimits, TestSize.Level1)
{
    AudioDeviceContext ctx;
    ctx.handle = AudioUsbMock::Handle();
    ctx.uacVersion = UacVersion::UAC_2_0;
    ClockSourceInfo source;
    source.clockId = 10;
    source.acInterfaceNumber = 3;
    source.assocTerminal = 1;
    ctx.clockSources.push_back(source);
    ClockSelectorInfo selector;
    selector.unitId = 20;
    selector.inputClockIds = { 10 };
    selector.nInputPins = 1;
    ctx.clockSelectors.push_back(selector);
    ClockMultiplierInfo mult;
    mult.unitId = 30;
    mult.inputClock = 20;
    ctx.clockMultipliers.push_back(mult);
    for (int entity : { 10, 20, 30 }) {
        EXPECT_TRUE(ClockEntityContainsSource(&ctx, entity, 10, 0));
        uint8_t iface = 0;
        EXPECT_EQ(10, ResolveClockEntity(&ctx, entity, 10, 0, iface));
        EXPECT_EQ(3, iface);
    }
    EXPECT_FALSE(ClockEntityContainsSource(&ctx, 10, 11, 0));
    EXPECT_FALSE(ClockEntityContainsSource(&ctx, 0, 10, 0));
    EXPECT_FALSE(ClockEntityContainsSource(&ctx, 30, 10, 100));
    uint8_t iface = 0;
    EXPECT_EQ(0, ResolveClockEntity(&ctx, 0, 0, 0, iface));
    EXPECT_EQ(0, ResolveClockEntity(&ctx, 30, 10, 100, iface));
    EXPECT_EQ(10, ResolveClockForTerminal(&ctx, 1, 0, iface));
    EXPECT_EQ(3, iface);
    EXPECT_EQ(0, ResolveClockForTerminal(&ctx, 0, 0, iface));
    EXPECT_EQ(0, ResolveClockForTerminal(&ctx, 99, 0, iface));
    ctx.clockSelectors[0].inputClockIds = { 30 };
    EXPECT_FALSE(ClockEntityContainsSource(&ctx, 30, 10, 0));
    EXPECT_EQ(0, ResolveClockEntity(&ctx, 30, 10, 0, iface));
}
}

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
HWTEST_F(AudioTransferCoverageTest, SetSampleRateProtocolAndShortWrites, TestSize.Level1)
{
    LinuxAudioOsAdapter adapter;
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter.SetSampleRate(nullptr, 48000, 0));
    for (int version : { 1, 2 })
        for (int direction : { 0, 1 })
            for (int result : { -4, -7, -9, -1, 0, 1, 2, 3, 4 }) {
                AudioUsbMock::Reset();
                AudioDeviceContext ctx;
                ctx.handle = AudioUsbMock::Handle();
                ctx.uacVersion = version == 1 ? UacVersion::UAC_1_0 : UacVersion::UAC_2_0;
                EXPECT_EQ(AUDIO_DDK_NOT_SUPPORTED, adapter.SetSampleRate(&ctx, 48000, direction));
                ctx.deviceInfo.playEndpoint = 1;
                ctx.deviceInfo.captureEndpoint = 0x81;
                ctx.playClockId = 10;
                ctx.captureClockId = 11;
                ctx.playClockAcInterface = 2;
                ctx.captureClockAcInterface = 3;
                AudioUsbMock::Get().replies.push_back({ result, {} });
                int ret = adapter.SetSampleRate(&ctx, 48000, direction);
                int length = version == 1 ? 3 : 4;
                EXPECT_EQ(result == length, ret == AUDIO_DDK_SUCCESS);
                const auto& call = AudioUsbMock::Get().calls.back();
                EXPECT_EQ(length, call.length);
                EXPECT_EQ((std::vector<uint8_t> { 0x80, 0xbb, 0 }),
                    std::vector<uint8_t>(call.payload.begin(), call.payload.begin() + 3));
                EXPECT_EQ(version == 1 ? (direction ? 129 : 1) : (direction ? 0xb03 : 0xa02), call.index);
            }
}
HWTEST_F(AudioTransferCoverageTest, AudioParamsMatchingAndSharedInterfaceMatrix, TestSize.Level1)
{
    LinuxAudioOsAdapter adapter;
    for (int direction : { 0, 1 })
        for (int shared : { 0, 1 })
            for (int previousAlt : { 0, 1, 2 })
                for (int rateControl : { 0, 1 })
                    for (int altResult : { 0, -1 }) {
                        AudioUsbMock::Reset();
                        AudioUsbMock::Get().altResult = altResult;
                        AudioDeviceContext ctx;
                        ctx.handle = AudioUsbMock::Handle();
                        ctx.uacVersion = UacVersion::UAC_1_0;
                        ctx.playConfigured = true;
                        ctx.captureConfigured = true;
                        ctx.playInterfaceIndex = shared ? 2 : 3;
                        ctx.captureInterfaceIndex = shared ? 2 : 4;
                        ctx.playAltsetting = previousAlt;
                        ctx.captureAltsetting = previousAlt;
                        ctx.interfaceAltSettings[2] = previousAlt;
                        AltsettingConfig cfg;
                        cfg.isInput = direction == 1;
                        cfg.channels = 2;
                        cfg.sampleRate = 48000;
                        cfg.format = AUDIO_PCM_16;
                        cfg.endpoint = direction ? 129 : 1;
                        cfg.interfaceNumber = 2;
                        cfg.altSetting = 1;
                        cfg.maxPacketSize = 192;
                        cfg.framesPerSecond = 1000;
                        cfg.serviceIntervalUs = 1000;
                        cfg.needsRateControl = rateControl != 0;
                        ctx.capsTable.push_back(cfg);
                        AudioParamsInfo params;
                        params.direction = direction;
                        params.channels = 2;
                        params.sampleRate = 48000;
                        params.format = AUDIO_PCM_16;
                        params.endpoint = cfg.endpoint;
                        if (rateControl)
                            AudioUsbMock::Get().replies.push_back({ 3, {} });
                        int ret = adapter.SetAudioParams(&ctx, params);
                        EXPECT_EQ(altResult == 0, ret == AUDIO_DDK_SUCCESS);
                        if (ret == 0) {
                            EXPECT_EQ(4, direction ? ctx.captureFrameSize : ctx.playFrameSize);
                            EXPECT_TRUE(direction ? ctx.captureConfigured : ctx.playConfigured);
                            EXPECT_EQ(48000, direction ? ctx.captureSampleRate : ctx.playSampleRate);
                            if (shared && previousAlt != 1)
                                EXPECT_FALSE(direction ? ctx.playConfigured : ctx.captureConfigured);
                        }
                        params.endpoint = 3;
                        EXPECT_EQ(AUDIO_DDK_NOT_SUPPORTED, adapter.SetAudioParams(&ctx, params));
                        params.endpoint = cfg.endpoint;
                        params.channels = 0;
                        EXPECT_EQ(AUDIO_DDK_INVALID_PARAMETER, adapter.SetAudioParams(&ctx, params));
                    }
}
}
namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
// 使用已过期截止时间确定性触发保留资源的超时路径，避免等待三秒。
HWTEST_F(AudioTransferCoverageTest, PauseDeadlineAndTransferReclamation, TestSize.Level1)
{
    LinuxAudioOsAdapter adapter;
    auto past = std::chrono::steady_clock::now() - std::chrono::seconds(1);
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.PauseStream(nullptr, true, past));
    adapter.FreeStreamTransfers(nullptr, true);
    for (bool play : { false, true })
        for (bool done : { false, true })
            for (int inflight : { 0, 1 })
                for (int active : { 0, 1 }) {
                    AudioDeviceContext ctx;
                    ctx.playbackThreadDone = done;
                    ctx.captureThreadDone = done;
                    ctx.playInflight = inflight;
                    ctx.captureInflight = inflight;
                    ctx.playCbActive = active;
                    ctx.captureCbActive = active;
                    EXPECT_EQ(done && inflight == 0 && active == 0 ? AUDIO_DDK_SUCCESS : AUDIO_DDK_TIMEOUT,
                        adapter.PauseStream(&ctx, play, past));
                    EXPECT_FALSE(play ? ctx.isPlaying.load() : ctx.isCapturing.load());
                    EXPECT_EQ(done, adapter.WaitStreamThreadDone(&ctx, play, past));
                    EXPECT_EQ(inflight == 0 && active == 0, adapter.DrainStreamTransfers(&ctx, play, past));
                }
    AudioDeviceContext ctx;
    ctx.playbackThread = std::thread([] {});
    ctx.captureThread = std::thread([] {});
    adapter.JoinStreamThread(&ctx, true);
    adapter.JoinStreamThread(&ctx, false);
    EXPECT_FALSE(ctx.playbackThread.joinable());
    EXPECT_FALSE(ctx.captureThread.joinable());
    ctx.playFeedbackTransfer = libusb_alloc_transfer(1);
    ctx.playFeedbackBuf.resize(4);
    ctx.playFeedbackValid = true;
    ctx.playFeedbackRateQ16 = 100;
    adapter.FreeFeedbackTransfer(&ctx);
    EXPECT_EQ(nullptr, ctx.playFeedbackTransfer);
    EXPECT_FALSE(ctx.playFeedbackValid);
    EXPECT_TRUE(ctx.playFeedbackBuf.empty());
    adapter.FreeFeedbackTransfer(&ctx);
}
HWTEST_F(AudioTransferCoverageTest, DeviceTableOwnershipAndCloseReclaims, TestSize.Level1)
{
    LinuxAudioOsAdapter adapter;
    AudioDdkDevice dev;
    dev.busNum = 1;
    dev.devAddr = 2;
    uint64_t id = adapter.GetDeviceId(dev);
    AudioDeviceContext* acquired = nullptr;
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter.AcquireDevice(dev, 9, acquired));
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.CloseDevice(dev, 9));
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.CloseDeviceInternal(nullptr, false));
    adapter.FailOpenEntry(nullptr);
    auto entry = std::make_shared<AudioDeviceEntry>();
    entry->deviceId = id;
    entry->pid = 9;
    adapter.deviceTable_[id] = entry;
    EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, adapter.AcquireDevice(dev, 9, acquired));
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter.AcquireDevice(dev, 10, acquired));
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.CloseDevice(dev, 10));
    entry->state = AudioDeviceState::FAILED;
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.CloseDeviceInternal(entry, false));
    entry->state = AudioDeviceState::OPENED;
    EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, adapter.AcquireDevice(dev, 9, acquired));
    entry->ctx = new AudioDeviceContext;
    entry->ctx->handle = AudioUsbMock::Handle();
    entry->ctx->claimedInterfaces = { 1, 2 };
    entry->ctx->detachedInterfaces = { 1 };
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.AcquireDevice(dev, 9, acquired));
    EXPECT_EQ(entry->ctx, acquired);
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.CloseDevice(dev, 9));
    EXPECT_EQ(nullptr, entry->ctx);
    EXPECT_TRUE(adapter.deviceTable_.empty());
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.CloseDeviceInternal(entry, false));
    adapter.deviceTable_[id] = entry;
    entry->state = AudioDeviceState::OPENED;
    adapter.FailOpenEntry(entry);
    EXPECT_EQ(AudioDeviceState::FAILED, entry->state);
    EXPECT_TRUE(adapter.deviceTable_.empty());
    adapter.deviceTable_[id] = std::make_shared<AudioDeviceEntry>();
    adapter.FailOpenEntry(entry);
    EXPECT_EQ(1, adapter.deviceTable_.size());
    adapter.deviceTable_.clear();
}
HWTEST_F(AudioTransferCoverageTest, InitAndOpenFailureBoundaries, TestSize.Level1)
{
    LinuxAudioOsAdapter adapter;
    AudioDdkDevice dev;
    libusb_device* usb = nullptr;
    EXPECT_EQ(AUDIO_DDK_IO_ERROR, adapter.Init());
    EXPECT_EQ(AUDIO_DDK_INVALID_PARAMETER, adapter.FindUsbDevice(0, nullptr));
    EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, adapter.FindUsbDevice(0, &usb));
    EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, adapter.OpenDevice(1, 0, 9, dev));
    EXPECT_TRUE(adapter.deviceTable_.empty());
    auto entry = std::make_shared<AudioDeviceEntry>();
    entry->deviceId = 1;
    entry->state = AudioDeviceState::OPENED;
    adapter.deviceTable_[1] = entry;
    EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, adapter.OpenDevice(1, 0, 9, dev));
    adapter.deviceTable_.clear();
    adapter.ctx_ = reinterpret_cast<libusb_context*>(AudioUsbMock::Handle());
    EXPECT_EQ(AUDIO_DDK_IO_ERROR, adapter.FindUsbDevice(0, &usb));
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.Release());
    EXPECT_EQ(nullptr, adapter.ctx_);
    ReleaseClaimedInterfacesAndClose(nullptr);
    AudioDeviceContext ctx;
    ctx.claimedInterfaces = { 1 };
    ctx.detachedInterfaces = { 2 };
    ReleaseClaimedInterfacesAndClose(&ctx);
    EXPECT_TRUE(ctx.claimedInterfaces.empty());
    EXPECT_TRUE(ctx.detachedInterfaces.empty());
}
}
namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
namespace {
    // 将单个控制接口交给真实解析器，保留上下文供能力和时钟断言。
    static void ParseExtraAc(AudioDeviceContext& ctx, const std::vector<uint8_t>& raw, uint8_t protocol = 0x20)
    {
        libusb_interface_descriptor desc {};
        desc.bInterfaceClass = 1;
        desc.bInterfaceSubClass = 1;
        desc.bInterfaceNumber = 3;
        desc.bInterfaceProtocol = protocol;
        desc.extra = raw.data();
        desc.extra_length = static_cast<int>(raw.size());
        libusb_interface iface {};
        iface.altsetting = &desc;
        iface.num_altsetting = 1;
        libusb_config_descriptor config {};
        config.interface = &iface;
        config.bNumInterfaces = 1;
        ParseAcEntities(&ctx, &config);
    }
    HWTEST_F(AudioTransferCoverageTest, AcTerminalsAndClockDescriptorsPreserveLinks, TestSize.Level1)
    {
        AudioUsbMock::Reset();
        AudioDeviceContext ctx;
        ctx.handle = AudioUsbMock::Handle();
        std::vector<uint8_t> raw = { 17, 0x24, 2, 1, 0, 0, 2, 10, 0, 0, 0, 0, 0, 0, 0, 0, 0, 12, 0x24, 3, 2, 0, 0, 1, 1,
            10, 0, 0, 0, 8, 0x24, 10, 10, 0, 3, 1, 1, 9, 0x24, 11, 20, 2, 10, 11, 3, 1, 7, 0x24, 12, 30, 20, 3, 1 };
        ParseExtraAc(ctx, raw);
        EXPECT_FALSE(ctx.acParseError);
        ASSERT_EQ(2, ctx.audioUnits.size());
        EXPECT_EQ(10, ctx.audioUnits[0].clockSourceId);
        EXPECT_EQ(1, ctx.audioUnits[1].sourceId);
        ASSERT_EQ(1, ctx.clockSources.size());
        EXPECT_EQ(10, ctx.clockSources[0].clockId);
        EXPECT_EQ("Clock 10", ctx.clockSources[0].clockName);
        ASSERT_EQ(1, ctx.clockSelectors.size());
        EXPECT_EQ(2, ctx.clockSelectors[0].inputClockIds.size());
        ASSERT_EQ(1, ctx.clockMultipliers.size());
        EXPECT_EQ(20, ctx.clockMultipliers[0].inputClock);
        EXPECT_EQ(10, GetTerminalClockEntity(&ctx, 1));
        EXPECT_EQ(0, GetTerminalClockEntity(&ctx, 99));
        uint8_t iface = 0;
        EXPECT_EQ(10, ResolveClockForTerminal(&ctx, 1, 0, iface));
        EXPECT_EQ(3, iface);
        ParseExtraAc(ctx, {});
        EXPECT_EQ(2, ctx.audioUnits.size());
    }
    HWTEST_F(AudioTransferCoverageTest, AcFeatureCapabilitiesCoverAllControlBitPatterns, TestSize.Level1)
    {
        for (uint8_t mask = 0; mask < 16; mask++) {
            AudioDeviceContext ctx;
            std::vector<uint8_t> raw = { 10, 0x24, 6, 5, 1, mask, 0, 0, 0, 0 };
            ParseExtraAc(ctx, raw);
            EXPECT_FALSE(ctx.acParseError);
            ASSERT_EQ(1, ctx.featureUnits.size());
            ASSERT_EQ(1, ctx.featureUnits[0].channelCaps.size());
            auto caps = ctx.featureUnits[0].channelCaps[0];
            EXPECT_EQ((mask & 3) == 1 || (mask & 3) == 3, caps.muteReadable);
            EXPECT_EQ((mask & 3) == 3, caps.muteWritable);
            EXPECT_EQ(((mask >> 2) & 3) == 1 || ((mask >> 2) & 3) == 3, caps.volumeReadable);
            EXPECT_EQ(((mask >> 2) & 3) == 3, caps.volumeWritable);
        }
        for (uint8_t mask = 0; mask < 4; mask++) {
            AudioDeviceContext ctx;
            std::vector<uint8_t> raw = { 8, 0x24, 6, 5, 1, 1, mask, 0 };
            ParseExtraAc(ctx, raw, 0);
            EXPECT_FALSE(ctx.acParseError);
            ASSERT_EQ(1, ctx.featureUnits.size());
            EXPECT_EQ((mask & 1) != 0, ctx.featureUnits[0].channelCaps[0].muteReadable);
            EXPECT_EQ((mask & 2) != 0, ctx.featureUnits[0].channelCaps[0].volumeWritable);
        }
        AudioDeviceContext wide;
        ParseExtraAc(wide, { 12, 0x24, 6, 5, 1, 5, 3, 0, 0, 0, 0, 0 }, 0);
        EXPECT_FALSE(wide.acParseError);
        ASSERT_EQ(1, wide.featureUnits.size());
        EXPECT_TRUE(wide.featureUnits[0].channelCaps[0].volumeReadable);
    }
    HWTEST_F(AudioTransferCoverageTest, AcDescriptorLengthAndSourcePinValidation, TestSize.Level1)
    {
        for (uint8_t protocol : { uint8_t(0), uint8_t(0x20) }) {
            for (uint8_t subtype : { 1, 2, 3, 6, 10, 11, 12 }) {
                for (uint8_t length = 3; length < 20; length++) {
                    std::vector<uint8_t> raw(length);
                    raw[0] = length;
                    raw[1] = 0x24;
                    raw[2] = subtype;
                    if (length > 5)
                        raw[5] = 1;
                    if (length > 7)
                        raw[7] = 1;
                    AudioDeviceContext ctx;
                    ParseExtraAc(ctx, raw, protocol);
                    EXPECT_TRUE(ctx.acParsed);
                    EXPECT_TRUE(ctx.acInterfaceFound);
                }
            }
            for (uint8_t subtype : { 4, 5, 7, 8, 9 }) {
                for (uint8_t pins : { uint8_t(0), uint8_t(1), uint8_t(2) }) {
                    for (uint8_t length : { uint8_t(4), uint8_t(6), uint8_t(8), uint8_t(12), uint8_t(20) }) {
                        std::vector<uint8_t> raw(length);
                        raw[0] = length;
                        raw[1] = 0x24;
                        raw[2] = subtype;
                        raw[3] = 9;
                        if (length > 4)
                            raw[4] = pins;
                        if (length > 6)
                            raw[6] = pins;
                        AudioDeviceContext ctx;
                        ParseExtraAc(ctx, raw, protocol);
                        EXPECT_TRUE(ctx.acParsed);
                        if (!ctx.acParseError && !ctx.audioUnits.empty())
                            EXPECT_EQ(9, ctx.audioUnits.back().unitId);
                    }
                }
            }
        }
        AudioDeviceContext malformed;
        ParseExtraAc(malformed, { 0, 0x24 });
        EXPECT_TRUE(malformed.acParseError);
        AudioDeviceContext wrongType;
        ParseExtraAc(wrongType, { 3, 0x23, 0 });
        EXPECT_TRUE(wrongType.acParseError);
        AudioDeviceContext unknown;
        ParseExtraAc(unknown, { 3, 0x24, 0x7f }, 0x10);
        EXPECT_EQ(UacVersion::UAC_UNKNOWN, unknown.uacVersion);
        AudioDeviceContext emptyFu;
        ParseExtraAc(emptyFu, { 7, 0x24, 6, 1, 0, 1, 0 }, 0);
        EXPECT_TRUE(emptyFu.acParseError);
    }
    HWTEST_F(AudioTransferCoverageTest, ClockSelectorUsbReplyAndTerminalFallback, TestSize.Level1)
    {
        AudioUsbMock::Reset();
        AudioDeviceContext ctx;
        ClockSelectorInfo sel;
        sel.unitId = 9;
        sel.inputClockIds = { 10, 11 };
        uint8_t pin = 0;
        EXPECT_FALSE(GetClockSelectorCurrentInput(&ctx, sel, pin));
        ctx.handle = AudioUsbMock::Handle();
        for (auto reply : std::vector<AudioUsbMock::ControlReply> {
                 { -1, {} }, { 0, {} }, { 1, { 0 } }, { 1, { 3 } }, { 1, { 2 } } }) {
            AudioUsbMock::Get().replies.push_back(reply);
            bool ok = GetClockSelectorCurrentInput(&ctx, sel, pin);
            EXPECT_EQ(reply.payload == std::vector<uint8_t> { 2 }, ok);
        }
        EXPECT_EQ(2, pin);
        sel.currentInput = 0;
        sel.inputClockIds.clear();
        EXPECT_FALSE(GetClockSelectorCurrentInput(&ctx, sel, pin));
        ctx.uacVersion = UacVersion::UAC_2_0;
        ClockSourceInfo source;
        source.clockId = 10;
        source.assocTerminal = 1;
        source.acInterfaceNumber = 7;
        ctx.clockSources.push_back(source);
        uint8_t ac = 0;
        EXPECT_EQ(0, ResolveClockForTerminal(&ctx, 0, 0, ac));
        EXPECT_EQ(10, ResolveClockForTerminal(&ctx, 1, 0, ac));
        EXPECT_EQ(7, ac);
        source.clockId = 11;
        ctx.clockSources.push_back(source);
        EXPECT_EQ(0, ResolveClockForTerminal(&ctx, 1, 0, ac));
        AudioUnitInfo unit;
        unit.unitId = 1;
        unit.clockSourceId = 99;
        ctx.audioUnits.push_back(unit);
        EXPECT_EQ(0, ResolveClockForTerminal(&ctx, 1, 0, ac));
        ctx.uacVersion = UacVersion::UAC_1_0;
        EXPECT_EQ(0, ResolveClockForTerminal(&ctx, 1, 0, ac));
    }
    static std::vector<uint8_t> ClockRangeReply(uint32_t min, uint32_t max, uint32_t step)
    {
        std::vector<uint8_t> out { 1, 0 };
        for (auto value : { min, max, step })
            for (int i = 0; i < 4; i++)
                out.push_back(static_cast<uint8_t>(value >> (i * 8)));
        return out;
    }
    HWTEST_F(AudioTransferCoverageTest, Uac2ClockRangeErrorMappingAndCandidateFiltering, TestSize.Level1)
    {
        AudioUsbMock::Reset();
        AudioDeviceContext ctx;
        std::vector<uint32_t> rates { 1 };
        EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, QueryUac2ClockRates(&ctx, 1, 0, rates));
        EXPECT_TRUE(rates.empty());
        ctx.handle = AudioUsbMock::Handle();
        EXPECT_EQ(AUDIO_DDK_NOT_SUPPORTED, QueryUac2ClockRates(&ctx, 0, 0, rates));
        EXPECT_EQ(AUDIO_DDK_NOT_SUPPORTED, QueryUac2ClockRates(&ctx, 1, 0, rates));
        ctx.uacVersion = UacVersion::UAC_2_0;
        for (auto pair : std::vector<std::pair<int, int>> { { LIBUSB_ERROR_TIMEOUT, AUDIO_DDK_TIMEOUT },
                 { LIBUSB_ERROR_NO_DEVICE, AUDIO_DDK_DEVICE_NOT_FOUND }, { LIBUSB_ERROR_PIPE, AUDIO_DDK_NOT_SUPPORTED },
                 { -1, AUDIO_DDK_IO_ERROR }, { 1, AUDIO_DDK_IO_ERROR }, { 2, AUDIO_DDK_IO_ERROR } }) {
            AudioUsbMock::Get().replies.push_back({ pair.first, {} });
            EXPECT_EQ(pair.second, QueryUac2ClockRates(&ctx, 10, 3, rates));
        }
        for (auto data : std::vector<std::vector<uint8_t>> { { 65, 0 }, { 1, 0 }, { 0, 0 } }) {
            AudioUsbMock::Get().replies.push_back({ 2, data });
            EXPECT_EQ(AUDIO_DDK_IO_ERROR, QueryUac2ClockRates(&ctx, 10, 3, rates));
        }
        for (auto tuple :
            std::vector<std::array<uint32_t, 3>> { { 0, 48000, 1 }, { 48000, 44100, 1 }, { 44100, 44100, 0 },
                { 12345, 12345, 0 }, { 8000, 48000, 0 }, { 8000, 48000, 8000 }, { 8000, 48000, 3 } }) {
            auto raw = ClockRangeReply(tuple[0], tuple[1], tuple[2]);
            AudioUsbMock::Get().replies.push_back({ 14, raw });
            EXPECT_EQ(0, QueryUac2ClockRates(&ctx, 10, 3, rates));
            for (auto rate : rates) {
                EXPECT_GE(rate, tuple[0]);
                EXPECT_LE(rate, tuple[1]);
                EXPECT_TRUE(IsSupportedRate(rate));
            }
            if (tuple[0] == 44100)
                EXPECT_EQ(std::vector<uint32_t> { 44100 }, rates);
        }
        auto raw = ClockRangeReply(44100, 44100, 0);
        raw[0] = 2;
        auto second = ClockRangeReply(44100, 44100, 0);
        raw.insert(raw.end(), second.begin() + 2, second.end());
        AudioUsbMock::Get().replies.push_back({ 26, raw });
        EXPECT_EQ(0, QueryUac2ClockRates(&ctx, 10, 3, rates));
        EXPECT_EQ(std::vector<uint32_t> { 44100 }, rates);
    }
    HWTEST_F(AudioTransferCoverageTest, DescriptorHelpersAndSuperSpeedFeedbackBoundaries, TestSize.Level1)
    {
        AudioUsbMock::Reset();
        uint8_t length = 0;
        uint8_t raw[] = { 2, 0x24, 3, 0x24, 1, 2, 0x23 };
        EXPECT_FALSE(ReadExtraDescriptor(raw, 2, 0, length));
        EXPECT_TRUE(ReadExtraDescriptor(raw, 7, 2, length));
        EXPECT_TRUE(ReadExtraDescriptor(raw, 7, 5, length));
        libusb_endpoint_descriptor ep {};
        EXPECT_EQ(0, GetSsBytesPerInterval(nullptr));
        uint8_t ss[] = { 2, 0x23, 6, 0x30, 0, 0, 0x34, 0x12 };
        ep.extra = ss;
        ep.extra_length = 8;
        EXPECT_EQ(0x1234, GetSsBytesPerInterval(&ep));
        ep.wMaxPacketSize = uint16_t(64 | (3 << 11));
        ep.bInterval = 0;
        AudioUsbMock::Get().speed = LIBUSB_SPEED_SUPER;
        EXPECT_EQ(0x1234, GetEndpointCapacity(AudioUsbMock::Handle(), &ep));
        EXPECT_EQ(125, GetServiceIntervalUs(AudioUsbMock::Handle(), &ep));
        ep.extra_length = 1;
        EXPECT_EQ(192, GetEndpointCapacity(AudioUsbMock::Handle(), &ep));
        EXPECT_EQ(64, GetEndpointCapacity(nullptr, &ep));
        EXPECT_EQ(1000, GetServiceIntervalUs(nullptr, &ep));
        AudioDeviceContext ctx;
        ctx.handle = AudioUsbMock::Handle();
        ctx.uacVersion = UacVersion::UAC_2_0;
        for (auto speed : { LIBUSB_SPEED_FULL, LIBUSB_SPEED_HIGH, LIBUSB_SPEED_SUPER, LIBUSB_SPEED_SUPER_PLUS }) {
            AudioUsbMock::Get().speed = speed;
            EXPECT_EQ(speed == LIBUSB_SPEED_FULL ? 3 : 4, GetFeedbackLength(&ctx));
        }
        libusb_endpoint_descriptor endpoints[2] {};
        endpoints[1].bEndpointAddress = 0x81;
        endpoints[1].bmAttributes = 0x11;
        endpoints[1].wMaxPacketSize = 4;
        libusb_interface_descriptor desc {};
        desc.endpoint = endpoints;
        desc.bNumEndpoints = 2;
        EXPECT_FALSE(IsFeedbackEndpoint(nullptr));
        EXPECT_TRUE(IsFeedbackEndpoint(&endpoints[1]));
        EXPECT_EQ(0x81, FindFeedbackEndpoint(&desc, &endpoints[0]));
        endpoints[0].bSynchAddress = 0x82;
        EXPECT_EQ(0, FindFeedbackEndpoint(&desc, &endpoints[0]));
        endpoints[0].bSynchAddress = 0x81;
        EXPECT_EQ(0x81, FindFeedbackEndpoint(&desc, &endpoints[0]));
        EXPECT_EQ(nullptr, FindEndpointByAddress(nullptr, 1));
        EXPECT_EQ(nullptr, FindEndpointByAddress(&desc, 0));
        EXPECT_EQ(nullptr, FindEndpointByAddress(&desc, 0x82));
        EXPECT_EQ(&endpoints[1], FindEndpointByAddress(&desc, 0x81));
        uint8_t control[] = { 4, 0x25, 1, 1 };
        ep.extra = control;
        ep.extra_length = 4;
        EXPECT_TRUE(HasUac1SamplingFreqControl(&ep));
        control[3] = 0;
        EXPECT_FALSE(HasUac1SamplingFreqControl(&ep));
        EXPECT_FALSE(HasUac1SamplingFreqControl(nullptr));
        ep.extra_length = 1;
        EXPECT_FALSE(HasUac1SamplingFreqControl(&ep));
    }
}
}

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
HWTEST_F(AudioTransferCoverageTest, StartAllocationFailuresAndSuccessfulStop, TestSize.Level1)
{
    LinuxAudioOsAdapter adapter;
    for (bool play : { false, true })
        for (int limit = 0; limit <= 9; ++limit) {
            AudioUsbMock::Reset();
            AudioUsbMock::Get().allocationLimit = limit;
            AudioUsbMock::Get().submitResult = 0;
            AudioDeviceContext ctx;
            ctx.handle = AudioUsbMock::Handle();
            ctx.playConfigured = true;
            ctx.captureConfigured = true;
            ctx.playFrameSize = 4;
            ctx.captureFrameSize = 4;
            ctx.playMaxPacketSize = 192;
            ctx.captureMaxPacketSize = 192;
            ctx.playFramesBase = 48;
            ctx.playFramesCeil = 48;
            ctx.playServiceIntervalUs = 1000;
            int ret = play ? adapter.StartPlayStream(&ctx) : adapter.StartCaptureStream(&ctx);
            EXPECT_EQ(limit < 8 ? AUDIO_DDK_MEMORY_ERROR : AUDIO_DDK_SUCCESS, ret);
            if (ret == 0) {
                if (play) {
                    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.StartPlayStream(&ctx));
                    ctx.isPlaying = false;
                    ctx.playbackDone = true;
                    for (auto* t : ctx.playTransfer) {
                        t->status = LIBUSB_TRANSFER_CANCELLED;
                        LinuxAudioOsAdapter::PlaybackCallback(t);
                    }
                    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.StopPlayStream(&ctx));
                } else {
                    EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, adapter.StartCaptureStream(&ctx));
                    ctx.isCapturing = false;
                    ctx.captureDone = true;
                    for (auto* t : ctx.captureTransfer) {
                        t->status = LIBUSB_TRANSFER_CANCELLED;
                        LinuxAudioOsAdapter::CaptureCallback(t);
                    }
                    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.StopCaptureStream(&ctx));
                }
            }
            adapter.FreeStreamTransfers(&ctx, true);
            adapter.FreeStreamTransfers(&ctx, false);
            EXPECT_EQ(AudioUsbMock::Get().allocated, AudioUsbMock::Get().freed);
        }
}
HWTEST_F(AudioTransferCoverageTest, FeedbackStartAllocationAndSubmissionFailures, TestSize.Level1)
{
    LinuxAudioOsAdapter adapter;
    for (int limit : { 8, 9 })
        for (int submit : { 0, -1 }) {
            AudioUsbMock::Reset();
            AudioUsbMock::Get().allocationLimit = limit;
            AudioUsbMock::Get().submitResult = submit;
            AudioDeviceContext ctx;
            ctx.handle = AudioUsbMock::Handle();
            ctx.playConfigured = true;
            ctx.playFrameSize = 4;
            ctx.playMaxPacketSize = 192;
            ctx.playFramesBase = 48;
            ctx.playFramesCeil = 48;
            ctx.playServiceIntervalUs = 1000;
            AltsettingConfig cfg;
            cfg.endpoint = 1;
            cfg.usesFeedback = true;
            cfg.feedbackEndpoint = 0x82;
            ctx.deviceInfo.playEndpoint = 1;
            ctx.capsTable.push_back(cfg);
            int ret = adapter.StartPlayStream(&ctx);
            EXPECT_EQ(
                limit == 8 ? AUDIO_DDK_MEMORY_ERROR : (submit == 0 ? AUDIO_DDK_SUCCESS : AUDIO_DDK_IO_ERROR), ret);
            if (ret == 0) {
                ctx.isPlaying = false;
                ctx.playbackDone = true;
                for (auto* t : ctx.playTransfer) {
                    t->status = LIBUSB_TRANSFER_CANCELLED;
                    LinuxAudioOsAdapter::PlaybackCallback(t);
                }
                ctx.playFeedbackActive = false;
                LinuxAudioOsAdapter::FeedbackCallback(ctx.playFeedbackTransfer);
                EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.StopPlayStream(&ctx));
            }
            adapter.FreeStreamTransfers(&ctx, true);
            adapter.FreeFeedbackTransfer(&ctx);
            EXPECT_EQ(AudioUsbMock::Get().allocated, AudioUsbMock::Get().freed);
        }
}
}
namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
HWTEST_F(AudioTransferCoverageTest, UsbInitializationAndOpenResourceStages, TestSize.Level1)
{
    for (int open : { -4, -1, 0 })
        for (int claim : { -1, 0 })
            for (int detach : { -1, -5, 0 }) {
                AudioUsbMock::Reset();
                auto& usb = AudioUsbMock::Get();
                usb.initResult = 0;
                usb.listCount = 1;
                usb.openResult = open;
                usb.claimResult = claim;
                usb.detachResult = detach;
                LinuxAudioOsAdapter adapter;
                EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.Init());
                EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.Init());
                libusb_device* device = nullptr;
                AudioDdkDevice dev;
                dev.busNum = 1;
                dev.devAddr = 2;
                uint64_t id = adapter.GetDeviceId(dev);
                EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.FindUsbDevice(id, &device));
                EXPECT_NE(nullptr, device);
                EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter.FindUsbDevice(0, &device));
                EXPECT_EQ(nullptr, device);
                AudioDeviceContext* ctx = nullptr;
                int ret = adapter.FindAndOpenDevice(id, 0, ctx);
                EXPECT_EQ(open == -4 ? AUDIO_DDK_DEVICE_NOT_FOUND : AUDIO_DDK_IO_ERROR, ret);
                libusb_config_descriptor config = {};
                usb.config = &config;
                ctx = nullptr;
                ret = adapter.FindAndOpenDevice(id, 0, ctx);
                if (open == 0 && claim == 0) {
                    ASSERT_EQ(AUDIO_DDK_SUCCESS, ret);
                    ASSERT_NE(nullptr, ctx);
                    EXPECT_EQ(1, ctx->claimedInterfaces.size());
                    CleanupFailedOpen(ctx);
                } else
                    EXPECT_NE(AUDIO_DDK_SUCCESS, ret);
                EXPECT_EQ(open == -4 ? AUDIO_DDK_DEVICE_NOT_FOUND
                                     : (open != 0 || claim != 0 ? AUDIO_DDK_IO_ERROR : AUDIO_DDK_NOT_SUPPORTED),
                    adapter.OpenDevice(id, 0, 9, dev));
                EXPECT_TRUE(adapter.deviceTable_.empty());
                usb.config = nullptr;
                EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.Release());
            }
}
}

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {

HWTEST_F(AudioControlTest, ControlTargetMissingAmbiguousAndChannelBoundaries, TestSize.Level1)
{
    FeatureUnitInfo* unit = nullptr;
    EXPECT_EQ(FindControlTarget(nullptr, 0, 0, unit), AUDIO_DDK_INVALID_PARAMETER);
    EXPECT_EQ(FindControlTarget(&context_, 2, 0, unit), AUDIO_DDK_INVALID_PARAMETER);
    EXPECT_EQ(FindControlTarget(&context_, 0, 3, unit), AUDIO_DDK_NOT_SUPPORTED);
    context_.playPathAmbiguous = true;
    EXPECT_EQ(FindControlTarget(&context_, 0, 0, unit), AUDIO_DDK_NOT_SUPPORTED);
    context_.playConfigured = true;
    EXPECT_EQ(FindControlTarget(&context_, 0, 0, unit), AUDIO_DDK_SUCCESS);
    context_.featureUnits.push_back(context_.featureUnits.front());
    EXPECT_EQ(FindControlTarget(&context_, 0, 0, unit), AUDIO_DDK_NOT_SUPPORTED);
    context_.featureUnits.resize(1);
    context_.playTerminalLink = 0;
    EXPECT_EQ(FindControlTarget(&context_, 0, 0, unit), AUDIO_DDK_NOT_SUPPORTED);
    AltsettingConfig capability;
    capability.terminalLink = 1;
    capability.isInput = true;
    context_.capsTable = { capability };
    EXPECT_EQ(FindControlTarget(&context_, 0, 0, unit), AUDIO_DDK_NOT_SUPPORTED);
    context_.capsTable[0].isInput = false;
    EXPECT_EQ(FindControlTarget(&context_, 0, 0, unit), AUDIO_DDK_SUCCESS);
    EXPECT_NE(unit, nullptr);
    context_.captureTerminalLink = 5;
    EXPECT_EQ(FindControlTarget(&context_, 1, 0, unit), AUDIO_DDK_SUCCESS);
    EXPECT_EQ(unit->unitId, 5);
    context_.capturePathAmbiguous = true;
    EXPECT_EQ(FindControlTarget(&context_, 1, 0, unit), AUDIO_DDK_NOT_SUPPORTED);
    context_.captureConfigured = true;
    EXPECT_EQ(FindControlTarget(&context_, 1, 0, unit), AUDIO_DDK_SUCCESS);
    AudioControlCapabilities caps {};
    EXPECT_EQ(adapter_.GetControlCapabilities(&context_, 1, 0, caps), AUDIO_DDK_SUCCESS);
    EXPECT_TRUE(caps.muteWritable);
    EXPECT_EQ(adapter_.GetControlCapabilities(&context_, 1, 4, caps), AUDIO_DDK_NOT_SUPPORTED);
    EXPECT_NE(adapter_.FindFeatureUnit(&context_, 1, 0), nullptr);
    EXPECT_EQ(adapter_.FindFeatureUnit(&context_, 1, 4), nullptr);
}

HWTEST_F(AudioControlTest, ReachableControlGraphHandlesMixersCyclesAndMissingUnits, TestSize.Level1)
{
    EXPECT_TRUE(ReachableFeatureUnits(&context_, 0, 0).empty());
    AudioUnitInfo first;
    first.unitId = 9;
    first.sourceIds = { 5, 7 };
    AudioUnitInfo second;
    second.unitId = 8;
    second.sourceId = 9;
    AudioUnitInfo cycle;
    cycle.unitId = 7;
    cycle.sourceId = 8;
    context_.audioUnits = { first, second, cycle };
    context_.captureTerminalLink = 8;
    auto result = ReachableFeatureUnits(&context_, 1, 8);
    ASSERT_EQ(result.size(), 1U);
    EXPECT_EQ(result[0]->unitId, 5);
    EXPECT_TRUE(ReachableFeatureUnits(&context_, 0, 99).empty());
    EXPECT_EQ(ReachableFeatureUnits(&context_, 0, 1).size(), 1U);
}

HWTEST_F(AudioControlTest, VolumeMutePermissionTransferAndOutputBoundaries, TestSize.Level1)
{
    for (int operation = 0; operation < 4; operation++) {
        for (int reply : { -9, -7, -4, -1, 0, 1, 2 }) {
            AudioUsbMock::Reset();
            AudioUsbMock::Get().replies.push_back({ reply, { 0, 0xFD } });
            int16_t volume = -123;
            bool muted = false;
            int32_t ret = operation == 0 ? adapter_.SetVolume(&context_, 0, 0, -768)
                : operation == 1         ? adapter_.GetVolume(&context_, 0, 0, volume)
                : operation == 2         ? adapter_.SetMute(&context_, 0, 0, true)
                                         : adapter_.GetMute(&context_, 0, 0, muted);
            int required = operation < 2 ? 2 : 1;
            int32_t expected = reply == -9       ? AUDIO_DDK_NOT_SUPPORTED
                : reply == -7                    ? AUDIO_DDK_TIMEOUT
                : reply == -4                    ? AUDIO_DDK_DEVICE_NOT_FOUND
                : reply < 0 || reply != required ? AUDIO_DDK_IO_ERROR
                                                 : AUDIO_DDK_SUCCESS;
            EXPECT_EQ(ret, expected);
            if (operation == 1 && ret != AUDIO_DDK_SUCCESS)
                EXPECT_EQ(volume, -123);
            if (operation == 3 && ret != AUDIO_DDK_SUCCESS)
                EXPECT_FALSE(muted);
        }
    }
    context_.featureUnits[0].channelCaps[0] = { false, false, false, false };
    int16_t volume = 9;
    bool muted = false;
    EXPECT_EQ(adapter_.SetVolume(&context_, 0, 0, 0), AUDIO_DDK_NOT_SUPPORTED);
    EXPECT_EQ(adapter_.GetVolume(&context_, 0, 0, volume), AUDIO_DDK_NOT_SUPPORTED);
    EXPECT_EQ(adapter_.SetMute(&context_, 0, 0, true), AUDIO_DDK_NOT_SUPPORTED);
    EXPECT_EQ(adapter_.GetMute(&context_, 0, 0, muted), AUDIO_DDK_NOT_SUPPORTED);
    EXPECT_EQ(adapter_.SetVolume(&context_, 2, 0, 0), AUDIO_DDK_INVALID_PARAMETER);
    EXPECT_EQ(adapter_.GetVolume(&context_, 2, 0, volume), AUDIO_DDK_INVALID_PARAMETER);
    EXPECT_EQ(adapter_.SetMute(&context_, 2, 0, false), AUDIO_DDK_INVALID_PARAMETER);
    EXPECT_EQ(adapter_.GetMute(&context_, 2, 0, muted), AUDIO_DDK_INVALID_PARAMETER);
}

HWTEST_F(AudioControlTest, VolumeRangeUac1ChecksEveryReplyStage, TestSize.Level1)
{
    for (int failingStage = 0; failingStage < 3; failingStage++) {
        for (int error : { -7, 1 }) {
            AudioUsbMock::Reset();
            context_.volumeRangeCache.clear();
            for (int stage = 0; stage < failingStage; stage++)
                AudioUsbMock::Get().replies.push_back({ 2, { 0, 0 } });
            AudioUsbMock::Get().replies.push_back({ error, { 0 } });
            AudioVolumeRange range { -12, 4, 2 };
            EXPECT_EQ(
                adapter_.GetVolumeRange(&context_, 0, 0, range), error < 0 ? AUDIO_DDK_TIMEOUT : AUDIO_DDK_IO_ERROR);
            EXPECT_EQ(range.min, -12);
            EXPECT_TRUE(context_.volumeRangeCache.empty());
        }
    }
    for (bool zeroStep : { false, true }) {
        AudioUsbMock::Reset();
        context_.volumeRangeCache.clear();
        AudioUsbMock::Get().replies = { { 2, { 1, 0 } }, { 2, { 0, 0 } }, { 2, { 1, 0 } } };
        if (zeroStep) {
            AudioUsbMock::Get().replies[0] = { 2, { 0, 0 } };
            AudioUsbMock::Get().replies[2] = { 2, { 0, 0 } };
        }
        AudioVolumeRange range {};
        EXPECT_EQ(adapter_.GetVolumeRange(&context_, 0, 0, range), AUDIO_DDK_NOT_SUPPORTED);
    }
    AudioVolumeRange range {};
    EXPECT_EQ(adapter_.GetVolumeRange(&context_, 2, 0, range), AUDIO_DDK_INVALID_PARAMETER);
    context_.featureUnits[0].channelCaps[0].volumeReadable = false;
    EXPECT_EQ(adapter_.GetVolumeRange(&context_, 0, 0, range), AUDIO_DDK_NOT_SUPPORTED);
}

HWTEST_F(AudioControlTest, VolumeRangeUac2ValidatesCountLengthAndRange, TestSize.Level1)
{
    context_.uacVersion = UacVersion::UAC_2_0;
    const std::vector<AudioUsbMock::ControlReply> replies = { { -7, {} }, { 1, { 1 } }, { 2, { 0, 0 } },
        { 2, { 2, 0 } }, { 7, { 1, 0, 0, 0, 0, 0, 1 } }, { 8, { 1, 0, 0, 0, 0, 0, 0, 0 } },
        { 8, { 1, 0, 1, 0, 0, 0, 1, 0 } }, { 8, { 1, 0, 0, 0xFD, 0, 0, 1, 0 } } };
    const int32_t errors[] = { AUDIO_DDK_TIMEOUT, AUDIO_DDK_IO_ERROR, AUDIO_DDK_NOT_SUPPORTED, AUDIO_DDK_NOT_SUPPORTED,
        AUDIO_DDK_IO_ERROR, AUDIO_DDK_NOT_SUPPORTED, AUDIO_DDK_NOT_SUPPORTED, AUDIO_DDK_SUCCESS };
    for (size_t i = 0; i < replies.size(); i++) {
        AudioUsbMock::Reset();
        context_.volumeRangeCache.clear();
        AudioUsbMock::Get().replies.push_back(replies[i]);
        AudioVolumeRange range {};
        EXPECT_EQ(adapter_.GetVolumeRange(&context_, 0, 0, range), errors[i]);
        if (errors[i] == AUDIO_DDK_SUCCESS)
            EXPECT_EQ(range.min, -768);
    }
}

HWTEST_F(AudioControlTest, ClockEnumerationCachedFailureAndMissingHandle, TestSize.Level1)
{
    std::vector<ClockSourceInfo> clocks;
    EXPECT_EQ(adapter_.GetClockSources(nullptr, clocks), AUDIO_DDK_DEVICE_NOT_FOUND);
    context_.handle = nullptr;
    EXPECT_EQ(adapter_.GetClockSources(&context_, clocks), AUDIO_DDK_DEVICE_NOT_FOUND);
    context_.handle = AudioUsbMock::Handle();
    context_.acParsed = false;
    EXPECT_EQ(adapter_.GetClockSources(&context_, clocks), AUDIO_DDK_IO_ERROR);
    context_.acParsed = true;
    context_.acParseError = true;
    EXPECT_EQ(adapter_.GetClockSources(&context_, clocks), AUDIO_DDK_IO_ERROR);
    context_.acParseError = false;
    ClockSourceInfo source;
    source.clockId = 30;
    context_.clockSources = { source };
    EXPECT_EQ(adapter_.GetClockSources(&context_, clocks), AUDIO_DDK_SUCCESS);
    ASSERT_EQ(clocks.size(), 1U);
    EXPECT_EQ(clocks[0].clockId, 30);
    EXPECT_EQ(adapter_.SetClockSource(nullptr, 30), AUDIO_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(adapter_.SetClockSource(&context_, 0), AUDIO_DDK_INVALID_PARAMETER);
    EXPECT_EQ(adapter_.SetClockSource(&context_, 99), AUDIO_DDK_INVALID_PARAMETER);
    EXPECT_EQ(adapter_.SetClockSource(&context_, 30), AUDIO_DDK_NOT_SUPPORTED);
}

HWTEST_F(AudioControlTest, ClockSelectorRoutesWritableReadonlyAndFailurePaths, TestSize.Level1)
{
    context_.uacVersion = UacVersion::UAC_2_0;
    context_.acParsed = true;
    context_.playTerminalLink = 1;
    ClockSourceInfo source;
    source.clockId = 30;
    ClockSourceInfo other;
    other.clockId = 31;
    context_.clockSources = { source, other };
    AudioUnitInfo terminal;
    terminal.unitId = 1;
    terminal.clockSourceId = 40;
    context_.audioUnits = { terminal };
    ClockSelectorInfo selector;
    selector.unitId = 40;
    selector.inputClockIds = { 31, 30 };
    selector.nInputPins = 2;
    selector.controls = 3;
    selector.acInterfaceNumber = 2;
    for (int reply : { -7, 0, 1 }) {
        AudioUsbMock::Reset();
        context_.clockSelectors = { selector };
        AudioUsbMock::Get().replies.push_back({ reply, {} });
        EXPECT_EQ(adapter_.SetClockSource(&context_, 30), reply == -7 ? AUDIO_DDK_TIMEOUT : AUDIO_DDK_IO_ERROR);
        ASSERT_EQ(AudioUsbMock::Get().calls.size(), 1U);
        EXPECT_EQ(AudioUsbMock::Get().calls[0].index, 0x2802);
        EXPECT_EQ(AudioUsbMock::Get().calls[0].payload, (std::vector<uint8_t> { 2 }));
        if (reply == 1)
            EXPECT_EQ(context_.clockSelectors[0].currentInput, 2);
    }
    AudioUsbMock::Reset();
    selector.controls = 1;
    context_.clockSelectors = { selector };
    EXPECT_EQ(adapter_.SetClockSource(&context_, 30), AUDIO_DDK_NOT_SUPPORTED);
    EXPECT_TRUE(AudioUsbMock::Get().calls.empty());
    context_.clockSelectors[0].currentInput = 2;
    EXPECT_EQ(adapter_.SetClockSource(&context_, 30), AUDIO_DDK_IO_ERROR);
    EXPECT_TRUE(AudioUsbMock::Get().calls.empty());
    context_.clockSelectors.clear();
    ClockMultiplierInfo multiplier;
    multiplier.unitId = 40;
    multiplier.inputClock = 30;
    context_.clockMultipliers = { multiplier };
    EXPECT_EQ(adapter_.SetClockSource(&context_, 30), AUDIO_DDK_IO_ERROR);
    context_.audioUnits[0].clockSourceId = 31;
    EXPECT_EQ(adapter_.SetClockSource(&context_, 30), AUDIO_DDK_NOT_SUPPORTED);
    context_.audioUnits[0].clockSourceId = 0;
    context_.clockSources[0].assocTerminal = 1;
    EXPECT_EQ(adapter_.SetClockSource(&context_, 30), AUDIO_DDK_IO_ERROR);
    context_.clockSources[0].assocTerminal = 0;
    EXPECT_EQ(adapter_.SetClockSource(&context_, 30), AUDIO_DDK_NOT_SUPPORTED);
}
} // 结束适配层控制链补充测试命名空间。
namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
namespace {
    // 按实际 UAC2 AS 描述符构造格式、端点与时钟路径，核对可交付能力。
    HWTEST_F(AudioTransferCoverageTest, Uac2StreamingFormatClockAndEndpointMatrix, TestSize.Level1)
    {
        for (uint8_t formatMask : { uint8_t(0), uint8_t(1), uint8_t(2), uint8_t(3) })
            for (auto pcm : std::vector<std::pair<uint8_t, uint8_t>> {
                     { 1, 8 }, { 2, 16 }, { 3, 24 }, { 4, 24 }, { 4, 32 }, { 2, 24 }, { 0, 0 } })
                for (uint8_t direction : { uint8_t(0), uint8_t(1) })
                    for (uint8_t sync : { uint8_t(0), uint8_t(1), uint8_t(2), uint8_t(3) }) {
                        AudioUsbMock::Reset();
                        AudioDeviceContext ctx;
                        ctx.uacVersion = UacVersion::UAC_2_0;
                        ctx.handle = AudioUsbMock::Handle();
                        ClockSourceInfo source;
                        source.clockId = 10;
                        source.controls = 3;
                        source.assocTerminal = 1;
                        source.acInterfaceNumber = 3;
                        ctx.clockSources.push_back(source);
                        auto range = ClockRangeReply(48000, 48000, 0);
                        AudioUsbMock::Get().replies.push_back({ 14, range });
                        uint8_t raw[] = { 16, 0x24, 1, 1, 0, 1, formatMask, 0, 0, 0, 2, 0, 0, 0, 0, 0, 6, 0x24, 2, 1,
                            pcm.first, pcm.second };
                        libusb_endpoint_descriptor eps[2] {};
                        eps[0].bEndpointAddress = direction ? 0x81 : 1;
                        eps[0].bmAttributes = 1 | (sync << 2);
                        eps[0].wMaxPacketSize = 512;
                        eps[0].bInterval = 1;
                        eps[1].bEndpointAddress = 0x82;
                        eps[1].bmAttributes = 0x11;
                        eps[1].wMaxPacketSize = 4;
                        eps[1].bInterval = 1;
                        libusb_interface_descriptor desc {};
                        desc.extra = raw;
                        desc.extra_length = sizeof(raw);
                        desc.bNumEndpoints = 2;
                        desc.endpoint = eps;
                        desc.bInterfaceNumber = 4;
                        desc.bAlternateSetting = 2;
                        bool malformed = false;
                        int32_t error = 0;
                        bool accepted = ParseAsInterface(&ctx, &desc, malformed, error);
                        EXPECT_FALSE(malformed);
                        EXPECT_EQ(0, error);
                        AudioPcmFormat mapped;
                        bool supported
                            = MapPcmFormat(UacVersion::UAC_2_0, pcm.second, pcm.first, formatMask, 0, mapped);
                        if (pcm.first == 0 || pcm.second == 0 || !supported) {
                            EXPECT_FALSE(accepted);
                            EXPECT_TRUE(ctx.altsettings.empty());
                            continue;
                        }
                        EXPECT_TRUE(accepted);
                        ASSERT_FALSE(ctx.altsettings.empty());
                        for (auto cfg : ctx.altsettings) {
                            EXPECT_EQ(48000, cfg.sampleRate);
                            EXPECT_EQ(10, cfg.clockId);
                            EXPECT_EQ(direction != 0, cfg.isInput);
                            EXPECT_EQ(2, cfg.channels);
                            EXPECT_EQ(2, cfg.altSetting);
                            EXPECT_EQ(direction == 0 && sync == 1, cfg.usesFeedback);
                        }
                    }
    }
    HWTEST_F(AudioTransferCoverageTest, Uac2StreamingClockReadOnlyAndMissingPaths, TestSize.Level1)
    {
        for (int mode = 0; mode < 9; mode++) {
            AudioUsbMock::Reset();
            AudioDeviceContext ctx;
            ctx.uacVersion = UacVersion::UAC_2_0;
            ctx.handle = AudioUsbMock::Handle();
            ClockSourceInfo source;
            source.clockId = 10;
            source.assocTerminal = 1;
            source.controls = mode == 1 ? 1 : 3;
            ctx.clockSources.push_back(source);
            uint8_t raw[] = { 16, 0x24, 1, 1, 0, 1, 1, 0, 0, 0, 2, 0, 0, 0, 0, 0, 6, 0x24, 2, 1, 2, 16 };
            libusb_endpoint_descriptor ep {};
            ep.bEndpointAddress = 0x81;
            ep.bmAttributes = 1;
            ep.wMaxPacketSize = 512;
            ep.bInterval = 1;
            if (mode == 0)
                ctx.clockSources.clear();
            if (mode == 2)
                raw[10] = 0;
            if (mode == 3)
                raw[10] = 9;
            if (mode == 4)
                raw[5] = 2;
            if (mode == 5)
                ep.wMaxPacketSize = 1;
            if (mode == 6)
                ep.wMaxPacketSize = 0;
            if (mode == 7)
                ep.bmAttributes = 2;
            auto range = ClockRangeReply(mode == 1 ? 8000 : 48000, 48000, mode == 1 ? 8000 : 0);
            AudioUsbMock::Get().replies.push_back({ mode == 8 ? LIBUSB_ERROR_TIMEOUT : 14, range });
            libusb_interface_descriptor desc {};
            desc.extra = raw;
            desc.extra_length = sizeof(raw);
            desc.bNumEndpoints = 1;
            desc.endpoint = &ep;
            bool malformed = false;
            int32_t error = 0;
            bool accepted = ParseAsInterface(&ctx, &desc, malformed, error);
            EXPECT_TRUE(ctx.altsettings.empty());
            if (mode == 2)
                EXPECT_TRUE(malformed);
            if (mode == 3 || mode == 4)
                EXPECT_FALSE(accepted);
            if (mode == 8) {
                EXPECT_FALSE(accepted);
                EXPECT_EQ(AUDIO_DDK_TIMEOUT, error);
            }
        }
    }
    HWTEST_F(AudioTransferCoverageTest, Uac2StreamingMalformedAndEndpointFormatFallback, TestSize.Level1)
    {
        for (int length = 0; length < 22; length++) {
            AudioDeviceContext ctx;
            ctx.uacVersion = UacVersion::UAC_2_0;
            uint8_t raw[] = { 16, 0x24, 1, 1, 0, 1, 1, 0, 0, 0, 2, 0, 0, 0, 0, 0, 6, 0x24, 2, 1, 2, 16 };
            libusb_endpoint_descriptor ep {};
            ep.bmAttributes = 1;
            ep.wMaxPacketSize = 512;
            libusb_interface_descriptor desc {};
            desc.bNumEndpoints = 1;
            desc.endpoint = &ep;
            desc.extra = raw;
            desc.extra_length = length;
            bool malformed = false;
            int32_t error = 0;
            EXPECT_FALSE(ParseAsInterface(&ctx, &desc, malformed, error));
            EXPECT_TRUE(malformed);
        }
        for (int kind = 0; kind < 7; kind++) {
            AudioUsbMock::Reset();
            AudioDeviceContext ctx;
            ctx.uacVersion = UacVersion::UAC_2_0;
            ctx.handle = AudioUsbMock::Handle();
            ClockSourceInfo source;
            source.clockId = 10;
            source.assocTerminal = 1;
            source.controls = 3;
            ctx.clockSources.push_back(source);
            AudioUsbMock::Get().replies.push_back({ 14, ClockRangeReply(48000, 48000, 0) });
            uint8_t general[] = { 16, 0x24, 1, 1, 0, 1, 1, 0, 0, 0, 2, 0, 0, 0, 0, 0 };
            std::vector<uint8_t> format = { 6, 0x24, 2, 1, 2, 16 };
            if (kind == 1)
                format[0] = 0;
            if (kind == 2)
                format[1] = 0x25;
            if (kind == 3)
                format[1] = 0x23;
            if (kind == 4)
                format[2] = 0x7f;
            if (kind == 5)
                format[0] = 5;
            if (kind == 6)
                format[3] = 2;
            libusb_endpoint_descriptor ep {};
            ep.bEndpointAddress = 0x81;
            ep.bmAttributes = 1;
            ep.wMaxPacketSize = 512;
            ep.bInterval = 1;
            ep.extra = format.data();
            ep.extra_length = static_cast<int>(format.size());
            libusb_interface_descriptor desc {};
            desc.bNumEndpoints = 1;
            desc.endpoint = &ep;
            desc.extra = general;
            desc.extra_length = sizeof(general);
            bool malformed = false;
            int32_t error = 0;
            bool accepted = ParseAsInterface(&ctx, &desc, malformed, error);
            if (kind == 0) {
                EXPECT_TRUE(accepted);
                ASSERT_EQ(1, ctx.altsettings.size());
                EXPECT_EQ(48000, ctx.altsettings[0].sampleRate);
            } else {
                EXPECT_FALSE(accepted);
                EXPECT_TRUE(ctx.altsettings.empty());
            }
            EXPECT_EQ(1, GetTerminalLinkFromAs(&desc));
            desc.extra_length = 1;
            EXPECT_EQ(0, GetTerminalLinkFromAs(&desc));
        }
    }
}
}
namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
HWTEST_F(AudioTransferCoverageTest, EnumerateAndOpenBidirectionalDevice, TestSize.Level1)
{
    for (bool discover : { false, true })
        for (bool malformed : { false, true })
            for (int detach : { 0, -1 })
                for (int altResult : { 0, -1 }) {
                    AudioUsbMock::Reset();
                    auto& usb = AudioUsbMock::Get();
                    usb.listCount = 1;
                    usb.openResult = 0;
                    usb.claimResult = 0;
                    usb.detachResult = detach;
                    usb.altResult = altResult;
                    uint8_t acraw[] = { 9, 0x24, 1, 0, 1, 0, 0, 1, 2 };
                    uint8_t raw1[] = { 7, 0x24, 1, 1, 0, 1, 0, 11, 0x24, 2, 1, 2, 2, 16, 1, 0x80, 0xbb, 0 };
                    uint8_t raw2[] = { 7, 0x24, 1, 2, 0, 1, 0, 11, 0x24, 2, 1, 2, 2, 16, 1, 0x80, 0xbb, 0 };
                    libusb_endpoint_descriptor ep[4] = {};
                    for (int i = 0; i < 4; ++i) {
                        ep[i].bEndpointAddress = i % 2 ? 129 : 1;
                        ep[i].bmAttributes = 1;
                        ep[i].wMaxPacketSize = 192;
                        ep[i].bInterval = 1;
                    }
                    libusb_interface_descriptor desc[5] = {};
                    desc[0].bInterfaceClass = 1;
                    desc[0].bInterfaceSubClass = 1;
                    desc[0].extra = acraw;
                    desc[0].extra_length = sizeof(acraw);
                    for (int i = 1; i < 5; ++i) {
                        desc[i].bInterfaceClass = 1;
                        desc[i].bInterfaceSubClass = 2;
                        desc[i].bInterfaceNumber = i;
                        desc[i].bAlternateSetting = 1;
                        desc[i].extra = i > 2 ? raw2 : raw1;
                        desc[i].extra_length = malformed ? 6 : sizeof(raw1);
                        desc[i].endpoint = &ep[i - 1];
                        desc[i].bNumEndpoints = 1;
                    }
                    libusb_interface interfaces[5] = {};
                    for (int i = 0; i < 5; ++i) {
                        interfaces[i].altsetting = &desc[i];
                        interfaces[i].num_altsetting = 1;
                    }
                    libusb_config_descriptor config = {};
                    config.interface = interfaces;
                    config.bNumInterfaces = 5;
                    usb.config = &config;
                    LinuxAudioOsAdapter adapter;
                    AudioDeviceContext ctx;
                    ctx.handle = AudioUsbMock::Handle();
                    EXPECT_EQ(malformed ? AUDIO_DDK_IO_ERROR : AUDIO_DDK_SUCCESS,
                        adapter.EnumerateAltsettings(&ctx, discover));
                    if (!malformed) {
                        EXPECT_EQ(2, ctx.capsTable.size());
                        if (discover) {
                            EXPECT_EQ(1, ctx.deviceInfo.playEndpoint);
                            EXPECT_EQ(129, ctx.deviceInfo.captureEndpoint);
                        }
                    }
                    adapter.ctx_ = reinterpret_cast<libusb_context*>(AudioUsbMock::Handle());
                    AudioDdkDevice dev;
                    dev.busNum = 1;
                    dev.devAddr = 2;
                    uint64_t id = adapter.GetDeviceId(dev);
                    EXPECT_EQ(malformed ? AUDIO_DDK_IO_ERROR : AUDIO_DDK_SUCCESS, adapter.OpenDevice(id, 0, 9, dev));
                    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.CloseDevice(dev, 9));
                    EXPECT_TRUE(adapter.deviceTable_.empty());
                    usb.config = nullptr;
                }
}
}

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
namespace {
    HWTEST_F(AudioTransferCoverageTest, PcmFormatAndUac1RateValidationBoundaries, TestSize.Level1)
    {
        for (auto version : { UacVersion::UAC_1_0, UacVersion::UAC_2_0 })
            for (uint8_t bits : { uint8_t(0), uint8_t(8), uint8_t(16), uint8_t(24), uint8_t(32) })
                for (uint8_t slot : { uint8_t(0), uint8_t(1), uint8_t(2), uint8_t(3), uint8_t(4) })
                    for (uint16_t tag : { uint16_t(0), uint16_t(1), uint16_t(2), uint16_t(3) }) {
                        AudioPcmFormat result = AUDIO_PCM_16;
                        bool ok = MapPcmFormat(version, bits, slot, tag, tag, result);
                        bool integer = (bits == 8 && slot == 1) || (bits == 16 && slot == 2)
                            || (bits == 24 && (slot == 3 || slot == 4)) || (bits == 32 && slot == 4);
                        bool permitted = version == UacVersion::UAC_1_0
                            ? (bits == 8 ? (tag == 1 || tag == 2) : tag == 1)
                            : (bits == 8 ? (tag & 3) != 0 : (tag & 1) != 0);
                        EXPECT_EQ(integer && permitted, ok);
                    }
        for (int mode = 0; mode < 11; mode++) {
            uint8_t raw[] = { 17, 0x24, 2, 1, 2, 2, 16, 0, 0x40, 0x1F, 0, 0x80, 0xBB, 0, 0x40, 0x1F, 0 };
            AsFormatDesc result;
            if (mode == 1)
                raw[14] = 0;
            if (mode == 2)
                raw[2] = 0;
            if (mode == 3)
                raw[3] = 2;
            if (mode == 4)
                raw[4] = 0;
            if (mode == 5)
                raw[5] = 0;
            if (mode == 6)
                raw[6] = 0;
            if (mode == 7)
                raw[7] = 1;
            if (mode == 8)
                raw[7] = 2;
            if (mode == 9) {
                raw[8] = 0;
                raw[9] = 0;
                raw[10] = 0;
            }
            if (mode == 10) {
                raw[11] = 1;
                raw[12] = 0;
                raw[13] = 0;
            }
            ParseUac1FormatDescriptor(raw, mode == 0 ? 14 : 17, result);
            for (auto rate : result.rates)
                EXPECT_TRUE(IsSupportedRate(rate));
            if (mode == 2 || mode == 3 || mode == 4 || mode == 5 || mode == 6 || mode == 10)
                EXPECT_FALSE(result.valid);
        }
        uint8_t shortRaw[] = { 8, 0x24, 2, 1, 2, 2, 16, 0 };
        AsFormatDesc desc;
        ParseUac1FormatDescriptor(shortRaw, 7, desc);
        EXPECT_FALSE(desc.valid);
        ParseUac1FormatDescriptor(shortRaw, 8, desc);
        EXPECT_FALSE(desc.valid);
        for (int mode = 0; mode < 5; mode++) {
            uint8_t raw[] = { 6, 0x24, 2, 1, 2, 16 };
            if (mode == 0)
                raw[2] = 0;
            if (mode == 1)
                raw[3] = 0;
            if (mode == 2)
                raw[4] = 0;
            if (mode == 3)
                raw[5] = 0;
            AsFormatDesc parsed;
            ParseUac2FormatDescriptor(raw, 6, parsed);
            EXPECT_EQ(mode == 4, parsed.valid);
        }
    }
    HWTEST_F(AudioTransferCoverageTest, AcVersionDiscoveryAndInterfaceFiltering, TestSize.Level1)
    {
        for (auto bcd : { uint16_t(0x0100), uint16_t(0x0200), uint16_t(0x0300) }) {
            AudioDeviceContext ctx;
            std::vector<uint8_t> raw = { 9, 0x24, 1, uint8_t(bcd), uint8_t(bcd >> 8), 0, 0, 0, 0 };
            ParseExtraAc(ctx, raw, 0x10);
            EXPECT_EQ(bcd == 0x0100 ? UacVersion::UAC_1_0
                    : bcd == 0x0200 ? UacVersion::UAC_2_0
                                    : UacVersion::UAC_UNKNOWN,
                ctx.uacVersion);
        }
        for (int kind = 0; kind < 3; kind++) {
            AudioDeviceContext ctx;
            libusb_interface_descriptor descs[2] {};
            descs[0].bInterfaceClass = kind == 0 ? 0 : 1;
            descs[0].bInterfaceSubClass = kind == 1 ? 2 : 1;
            descs[0].bInterfaceProtocol = 0;
            descs[0].bInterfaceNumber = 2;
            descs[1] = descs[0];
            libusb_interface iface {};
            iface.altsetting = descs;
            iface.num_altsetting = 2;
            libusb_config_descriptor cfg {};
            cfg.interface = &iface;
            cfg.bNumInterfaces = 1;
            ParseAcEntities(&ctx, &cfg);
            EXPECT_EQ(kind == 2, ctx.acInterfaceFound);
            EXPECT_EQ(kind == 2 ? 1u : 0u, ctx.acInterfaceNumbers.size());
        }
    }
}
}

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {

HWTEST_F(AudioTransferCoverageTest, PendingQueuePreservesByteOrderAndSaturatesCompletion, TestSize.Level1)
{
    AudioDeviceContext ctx;
    const uint8_t first[] = { 1, 2, 3 };
    const uint8_t second[] = { 4, 5 };
    RequeuePlayPcm(&ctx, nullptr, 3);
    RequeuePlayPcm(&ctx, first, 0);
    EXPECT_TRUE(ctx.playPendingPcm.empty());
    RequeuePlayPcm(&ctx, second, 2);
    RequeuePlayPcm(&ctx, first, 3);
    uint8_t output[8] {};
    EXPECT_EQ(2U, TakePlayPendingPcm(&ctx, output, 2));
    EXPECT_EQ((std::vector<uint8_t> { 1, 2 }), std::vector<uint8_t>(output, output + 2));
    EXPECT_EQ(3U, TakePlayPendingPcm(&ctx, output, 8));
    EXPECT_EQ((std::vector<uint8_t> { 3, 4, 5 }), std::vector<uint8_t>(output, output + 3));
    EXPECT_EQ(0U, TakePlayPendingPcm(&ctx, output, 8));
    EXPECT_EQ(3U, ctx.playBuffer->Write(first, 3));
    RequeuePlayPcm(&ctx, second, 2);
    ResetPlayPendingFromBuffer(&ctx);
    EXPECT_EQ(5U, ctx.playBusinessPending.load());
    EXPECT_EQ(3U, CompletePlayPending(&ctx, 2));
    EXPECT_EQ(0U, CompletePlayPending(&ctx, 9));
    EXPECT_EQ(0U, CompletePlayPending(&ctx, 0));
}

HWTEST_F(AudioTransferCoverageTest, PacketPreparationClampsFramesAndCarriesFractionalRate, TestSize.Level1)
{
    AudioDeviceContext ctx;
    uint8_t output[32] {};
    uint32_t send = 99;
    size_t business = 99;
    PreparePlayPacket(&ctx, output, 32, send, business);
    EXPECT_EQ(0U, send);
    EXPECT_EQ(0U, business);
    ctx.playFrameSize = 4;
    ctx.playFramesBase = 2;
    ctx.playFramesCeil = 3;
    ctx.playSampleRem = 1;
    ctx.playFramesPerSecond = 2;
    ctx.playFormat = AUDIO_PCM_U8;
    PreparePlayPacket(&ctx, output, 32, send, business);
    EXPECT_EQ(8U, send);
    EXPECT_EQ(1U, ctx.playSampleAccum.load());
    EXPECT_TRUE(std::all_of(output, output + 8, [](uint8_t b) { return b == 0x80; }));
    PreparePlayPacket(&ctx, output, 32, send, business);
    EXPECT_EQ(12U, send);
    EXPECT_EQ(0U, ctx.playSampleAccum.load());
    PreparePlayPacket(&ctx, output, 5, send, business);
    EXPECT_EQ(4U, send);
    PreparePlayPacket(&ctx, output, 3, send, business);
    EXPECT_EQ(0U, send);
    EXPECT_EQ(0U, business);
    EXPECT_EQ(3U, ctx.playDiagnostics.paddingPackets.load());
    EXPECT_EQ(24U, ctx.playDiagnostics.paddingBytes.load());
}

HWTEST_F(AudioTransferCoverageTest, FeedbackFramesPreserveFractionAndHonorZeroInterval, TestSize.Level1)
{
    AudioDeviceContext ctx;
    EXPECT_EQ(0U, PlayPacketFramesFromFeedback(&ctx));
    ctx.playFeedbackRateQ16 = uint64_t { 44100 } << 16;
    ctx.playServiceIntervalUs = 0;
    EXPECT_EQ(0U, PlayPacketFramesFromFeedback(&ctx));
    ctx.playServiceIntervalUs = 1000;
    uint32_t total = 0;
    for (int i = 0; i < 10; ++i)
        total += PlayPacketFramesFromFeedback(&ctx);
    EXPECT_GE(total, 440U);
    EXPECT_LE(total, 441U);
    EXPECT_LT(ctx.playFeedbackAccumQ16, 65536U);
    ctx.playFeedbackRateQ16 = uint64_t { 500 } << 16;
    ctx.playFeedbackAccumQ16 = 0;
    ctx.playFeedbackValid = true;
    ctx.playFrameSize = 4;
    ctx.playFramesBase = 100;
    uint8_t output[8] {};
    uint32_t send = 99;
    size_t business = 99;
    PreparePlayPacket(&ctx, output, 8, send, business);
    EXPECT_EQ(0U, send);
    EXPECT_EQ(0U, business);
    PreparePlayPacket(&ctx, output, 8, send, business);
    EXPECT_EQ(4U, send);
    EXPECT_EQ(0U, business);
}

HWTEST_F(AudioTransferCoverageTest, PacketPreparationUsesRetryThenRingAndCountsShortages, TestSize.Level1)
{
    for (int mode = 0; mode < 5; ++mode) {
        AudioDeviceContext ctx;
        ctx.playFrameSize = 1;
        ctx.playFramesBase = 4;
        ctx.playFormat = AUDIO_PCM_U8;
        ctx.playBusinessPending = 8;
        ctx.playDraining = mode == 3;
        ctx.playDiagnostics.seenBusiness = mode != 0;
        uint8_t pending[] = { 1, 2 };
        uint8_t ring[] = { 3, 4, 5 };
        if (mode == 4)
            RequeuePlayPcm(&ctx, ring, 3);
        if (mode == 1 || mode == 2) {
            RequeuePlayPcm(&ctx, pending, 2);
            if (mode == 1)
                EXPECT_EQ(3U, ctx.playBuffer->Write(ring, 3));
        }
        if (mode == 2) {
            delete ctx.playBuffer;
            ctx.playBuffer = nullptr;
        }
        uint8_t output[4] {};
        uint32_t send = 0;
        size_t business = 0;
        PreparePlayPacket(&ctx, output, 4, send, business);
        EXPECT_EQ(4U, send);
        EXPECT_EQ(mode == 1 ? 4U : mode == 2 ? 2U : mode == 4 ? 3U : 0U, business);
        if (mode == 1)
            EXPECT_EQ((std::vector<uint8_t> { 1, 2, 3, 4 }), std::vector<uint8_t>(output, output + 4));
        if (mode == 2)
            EXPECT_EQ((std::vector<uint8_t> { 1, 2, 128, 128 }), std::vector<uint8_t>(output, output + 4));
        EXPECT_EQ(mode == 2 || mode == 4 ? 1U : 0U, ctx.playDiagnostics.shortagePackets.load());
    }
}

HWTEST_F(AudioTransferCoverageTest, PreparedTransferRequeuesOnlyBusinessBytesInOriginalOrder, TestSize.Level1)
{
    AudioDeviceContext ctx;
    ctx.playFrameSize = 1;
    ctx.playFramesBase = 4;
    ctx.playMaxPacketSize = 4;
    ctx.playIsoPackets = 2;
    LinuxAudioOsAdapter::PreparePlayTransfer(&ctx, 0); // 传输对象为空时保持现有状态。
    auto* transfer = libusb_alloc_transfer(2);
    ASSERT_NE(nullptr, transfer);
    ctx.playTransfer[0] = transfer;
    ctx.playMaxPacketSize = 0;
    LinuxAudioOsAdapter::PreparePlayTransfer(&ctx, 0);
    EXPECT_EQ(0, transfer->length);
    ctx.playMaxPktBytes = 4;
    ctx.playTransferBuf.resize(8);
    const uint8_t payload[] = { 1, 2, 3, 4, 5, 6 };
    EXPECT_EQ(6U, ctx.playBuffer->Write(payload, 6));
    LinuxAudioOsAdapter::PreparePlayTransfer(&ctx, 0);
    EXPECT_EQ(8, transfer->length);
    EXPECT_EQ(6U, ctx.playTransferBusiness[0]);
    EXPECT_EQ(4U, ctx.playTransferPacketBusiness[0][0]);
    EXPECT_EQ(2U, ctx.playTransferPacketBusiness[0][1]);
    EXPECT_EQ(2U, ctx.playDiagnostics.preparedBlocks.load());
    EXPECT_EQ(6U, ctx.playDiagnostics.tracedPreparedBytes.load());
    RequeuePlayTransfer(&ctx, 0);
    EXPECT_EQ(0U, ctx.playTransferBusiness[0]);
    uint8_t returned[6] {};
    EXPECT_EQ(6U, TakePlayPendingPcm(&ctx, returned, 6));
    EXPECT_EQ(std::vector<uint8_t>(payload, payload + 6), std::vector<uint8_t>(returned, returned + 6));
    ctx.playDiagnostics.preparedBlocks = 3;
    EXPECT_EQ(6U, ctx.playBuffer->Write(payload, 6));
    LinuxAudioOsAdapter::PreparePlayTransfer(&ctx, 0);
    EXPECT_EQ(5U, ctx.playDiagnostics.preparedBlocks.load());
    libusb_free_transfer(transfer);
}

HWTEST_F(AudioTransferCoverageTest, PlaybackCompletionChecksEveryBusinessPacket, TestSize.Level1)
{
    for (int mode = 0; mode < 9; ++mode) {
        AudioDeviceContext ctx;
        auto* t = libusb_alloc_transfer(2);
        ASSERT_NE(nullptr, t);
        ctx.playIsoPackets = 2;
        ctx.playTransfer[0] = t;
        ctx.playTransferBusiness[0] = 4;
        ctx.playTransferPacketBusiness[0][0] = 4;
        ctx.playTransferPacketBusiness[0][1] = 0;
        ctx.playBusinessPending = mode == 8 ? 8 : 4;
        ctx.isPlaying = mode != 1;
        ctx.playbackDone = mode == 2;
        t->status = mode == 3 ? LIBUSB_TRANSFER_ERROR : LIBUSB_TRANSFER_COMPLETED;
        t->num_iso_packets = mode == 4 ? 0 : 2;
        t->iso_packet_desc[0].status = mode == 5 ? LIBUSB_TRANSFER_ERROR : LIBUSB_TRANSFER_COMPLETED;
        t->iso_packet_desc[0].actual_length = mode == 6 ? 2 : 4;
        if (mode == 7) {
            ctx.playTransferBusiness[0] = 0;
            ctx.playBusinessPending = 0;
        }
        HandlePlaybackCompletion(&ctx, t);
        EXPECT_EQ(mode >= 3 && mode <= 6, ctx.playDrainFailure.load());
        EXPECT_EQ(mode == 8 ? 4U : 0U, ctx.playBusinessPending.load());
        EXPECT_EQ(0U, ctx.playTransferBusiness[0]);
        EXPECT_EQ(0U, ctx.playTransferPacketBusiness[0][0]);
        ctx.playTransfer[0] = nullptr;
        ctx.playBusinessPending = 7;
        HandlePlaybackCompletion(&ctx, t);
        EXPECT_EQ(7U, ctx.playBusinessPending.load());
        libusb_free_transfer(t);
    }
}

HWTEST_F(AudioTransferCoverageTest, CompletionDiagnosticsAccountForMissingAndFailedPackets, TestSize.Level1)
{
    for (int mode = 0; mode < 5; ++mode) {
        AudioDeviceContext ctx;
        auto* t = libusb_alloc_transfer(2);
        ASSERT_NE(nullptr, t);
        uint8_t pcm[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
        ctx.playIsoPackets = 2;
        ctx.playTransfer[0] = mode == 4 ? nullptr : t;
        ctx.playTransferPacketBusiness[0][0] = 4;
        ctx.playDiagnostics.lastCallbackUs = mode == 0 ? 0 : 1;
        ctx.playDiagnostics.maxCallbackGapUs = mode == 2 ? INT64_MAX : 0;
        ctx.playDiagnostics.completedBlocks = mode == 3 ? 3 : 0;
        t->status = mode == 0 ? LIBUSB_TRANSFER_CANCELLED
            : mode == 1       ? LIBUSB_TRANSFER_ERROR
                              : LIBUSB_TRANSFER_COMPLETED;
        t->num_iso_packets = mode == 2 ? 1 : 2;
        t->buffer = pcm;
        for (int i = 0; i < 2; ++i) {
            t->iso_packet_desc[i].length = 4;
            t->iso_packet_desc[i].actual_length = 3;
            t->iso_packet_desc[i].status = i == 1 ? LIBUSB_TRANSFER_ERROR : LIBUSB_TRANSFER_COMPLETED;
        }
        RecordPlaybackCompletion(&ctx, t);
        EXPECT_EQ(1U, ctx.playDiagnostics.completed.load());
        EXPECT_EQ(mode == 0 ? 1U : 0U, ctx.playDiagnostics.cancelled.load());
        EXPECT_EQ(mode >= 2 ? 1U : 0U, ctx.playDiagnostics.packetOk.load());
        EXPECT_EQ(mode == 0 ? 0U : mode == 1 ? 2U : 1U, ctx.playDiagnostics.packetError.load());
        EXPECT_EQ(mode >= 2 ? 3U : 0U, ctx.playDiagnostics.actualBytes.load());
        EXPECT_EQ(mode == 2 || mode == 3 ? 3U : 0U, ctx.playDiagnostics.businessBytes.load());
        libusb_free_transfer(t);
    }
}

HWTEST_F(AudioTransferCoverageTest, PcmTraceHandlesAllContainersAndPrefixLimits, TestSize.Level1)
{
    AudioDeviceContext ctx;
    uint8_t bytes[65] {};
    bytes[0] = 0xff;
    bytes[1] = 0x80;
    bytes[64] = 1;
    EXPECT_EQ(0U, GetPcmPrefix(nullptr, 4).digest);
    EXPECT_EQ(2U, GetPcmPrefix(bytes, 65).nonzero);
    EXPECT_EQ('\0', GetPcmPrefix(bytes, 65).hex[48]);
    for (auto format : { AUDIO_PCM_U8, AUDIO_PCM_S8, AUDIO_PCM_16, AUDIO_PCM_24_PACKED, AUDIO_PCM_24_IN32, AUDIO_PCM_32,
             static_cast<AudioPcmFormat>(99) }) {
        ctx.playFormat = format;
        TracePlaybackBytes(&ctx, "test", bytes, 0, 0);
        TracePlaybackBytes(&ctx, "test", bytes, 16, 1);
        EXPECT_EQ(0U, ctx.playDiagnostics.tracedPreparedBytes.load());
    }
    LogPlaybackDiagnostics(&ctx, "forced", true);
    ctx.playDiagnostics.nextLogMs = INT64_MAX;
    LogPlaybackDiagnostics(&ctx, "suppressed");
    EXPECT_EQ(INT64_MAX, ctx.playDiagnostics.nextLogMs.load());
    LogPlaybackDigests(&ctx, "test");
}

HWTEST_F(AudioTransferCoverageTest, FeedbackCallbackRejectsMissingPacketsAndContext, TestSize.Level1)
{
    auto* t = libusb_alloc_transfer(1);
    ASSERT_NE(nullptr, t);
    LinuxAudioOsAdapter::FeedbackCallback(t);
    AudioDeviceContext ctx;
    uint8_t data[4] = { 0, 0, 12, 0 };
    t->user_data = &ctx;
    t->buffer = data;
    t->status = LIBUSB_TRANSFER_COMPLETED;
    AudioUsbMock::Get().submitResult = 0;
    ctx.playFeedbackActive = true;
    ctx.playFeedbackLength = 4;
    for (int mode = 0; mode < 2; ++mode) {
        t->num_iso_packets = mode;
        t->iso_packet_desc[0].status = LIBUSB_TRANSFER_ERROR;
        LinuxAudioOsAdapter::FeedbackCallback(t);
        EXPECT_FALSE(ctx.playFeedbackValid);
        EXPECT_TRUE(ctx.playFeedbackActive);
        EXPECT_EQ(1, ctx.feedbackInflight.load());
    }
    ctx.playFeedbackActive = false;
    ctx.feedbackInflight = 0;
    libusb_free_transfer(t);
    EXPECT_EQ(AudioUsbMock::Get().allocated, AudioUsbMock::Get().freed);
}
} // 结束 Audio DDK 测试命名空间。
namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
namespace {
    HWTEST_F(AudioTransferCoverageTest, ClockGraphUnknownSourceSingleInputAndCachedSelection, TestSize.Level1)
    {
        AudioUsbMock::Reset();
        AudioDeviceContext ctx;
        ctx.uacVersion = UacVersion::UAC_2_0;
        ClockSourceInfo source;
        source.clockId = 10;
        source.acInterfaceNumber = 4;
        ctx.clockSources.push_back(source);
        ClockSelectorInfo sel;
        sel.unitId = 20;
        sel.inputClockIds = { 10 };
        ctx.clockSelectors.push_back(sel);
        uint8_t ac = 0;
        EXPECT_EQ(10, ResolveClockEntity(&ctx, 20, 0, 0, ac));
        EXPECT_EQ(4, ac);
        EXPECT_FALSE(ClockEntityContainsSource(&ctx, 99, 10, 0));
        EXPECT_EQ(0, ResolveClockEntity(&ctx, 99, 0, 0, ac));
        ctx.clockSelectors[0].inputClockIds = { 10, 11 };
        EXPECT_EQ(0, ResolveClockEntity(&ctx, 20, 0, 0, ac));
        ctx.clockSelectors[0].currentInput = 1;
        EXPECT_EQ(10, ResolveClockEntity(&ctx, 20, 99, 0, ac));
        uint8_t pin = 0;
        EXPECT_TRUE(GetClockSelectorCurrentInput(&ctx, ctx.clockSelectors[0], pin));
        EXPECT_EQ(1, pin);
        ClockMultiplierInfo multiplier;
        multiplier.unitId = 30;
        multiplier.inputClock = 99;
        ctx.clockMultipliers.push_back(multiplier);
        EXPECT_FALSE(ClockEntityContainsSource(&ctx, 30, 10, 0));
        EXPECT_EQ(0, ResolveClockEntity(&ctx, 30, 0, 0, ac));
        AudioUnitInfo unrelated;
        unrelated.unitId = 2;
        unrelated.clockSourceId = 10;
        ctx.audioUnits.push_back(unrelated);
        AudioUnitInfo missing;
        missing.unitId = 1;
        missing.clockSourceId = 0;
        ctx.audioUnits.push_back(missing);
        EXPECT_EQ(0, ResolveClockForTerminal(&ctx, 1, 0, ac));
        source.assocTerminal = 1;
        ctx.clockSources[0] = source;
        ctx.clockSources.push_back(source);
        EXPECT_EQ(10, ResolveClockForTerminal(&ctx, 1, 0, ac));
    }
    HWTEST_F(AudioTransferCoverageTest, FeedbackEndpointAndSamplingControlEachValidationField, TestSize.Level1)
    {
        libusb_endpoint_descriptor good {};
        good.bEndpointAddress = 0x81;
        good.bmAttributes = 0x11;
        good.wMaxPacketSize = 4;
        for (int field = 0; field < 4; field++) {
            auto ep = good;
            if (field == 0)
                ep.bEndpointAddress = 1;
            if (field == 1)
                ep.bmAttributes = 0x12;
            if (field == 2)
                ep.bmAttributes = 1;
            if (field == 3)
                ep.wMaxPacketSize = 0;
            EXPECT_FALSE(IsFeedbackEndpoint(&ep));
        }
        libusb_endpoint_descriptor eps[2] {};
        eps[0].bSynchAddress = 0x81;
        eps[1] = good;
        eps[1].bmAttributes = 1;
        libusb_interface_descriptor desc {};
        desc.endpoint = eps;
        desc.bNumEndpoints = 2;
        EXPECT_EQ(0, FindFeedbackEndpoint(&desc, &eps[0]));
        eps[0].bSynchAddress = 0;
        EXPECT_EQ(0, FindFeedbackEndpoint(&desc, &eps[0]));
        uint8_t extra[] = { 3, 0x24, 0, 4, 0x25, 1, 1 };
        good.extra = extra;
        good.extra_length = sizeof(extra);
        EXPECT_TRUE(HasUac1SamplingFreqControl(&good));
        extra[5] = 2;
        EXPECT_FALSE(HasUac1SamplingFreqControl(&good));
        EXPECT_TRUE(ReadStringDescriptor(nullptr, 1).empty());
        EXPECT_TRUE(ReadStringDescriptor(AudioUsbMock::Handle(), 0).empty());
        AudioDeviceContext ctx;
        ctx.uacVersion = UacVersion::UAC_1_0;
        EXPECT_EQ(3, GetFeedbackLength(&ctx));
        EXPECT_EQ(LIBUSB_SPEED_UNKNOWN, GetDeviceSpeed(nullptr));
    }
    HWTEST_F(AudioTransferCoverageTest, Uac1AsGeneralAndEndpointFallbackValidationMatrix, TestSize.Level1)
    {
        for (int kind = 0; kind < 12; kind++) {
            AudioDeviceContext ctx;
            ctx.uacVersion = UacVersion::UAC_1_0;
            std::vector<uint8_t> general = { 7, 0x24, 1, 1, 0, 1, 0 };
            std::vector<uint8_t> format = { 11, 0x24, 2, 1, 2, 2, 16, 1, 0x80, 0xBB, 0 };
            if (kind == 1)
                general[5] = 3;
            if (kind == 2)
                general[0] = 6;
            if (kind == 3)
                format[0] = 5;
            if (kind == 4)
                format[0] = 7;
            if (kind == 5)
                format[7] = 0;
            if (kind == 6)
                format[7] = 2;
            if (kind == 7)
                format[3] = 2;
            if (kind == 8)
                format[4] = 0;
            if (kind == 9)
                format[4] = 9;
            if (kind == 10)
                format[1] = 0x25;
            if (kind == 11)
                format[1] = 0x23;
            libusb_endpoint_descriptor ep {};
            ep.bEndpointAddress = 0x81;
            ep.bmAttributes = 1;
            ep.wMaxPacketSize = 512;
            ep.bInterval = 1;
            ep.extra = format.data();
            ep.extra_length = static_cast<int>(format.size());
            libusb_interface_descriptor desc {};
            desc.bNumEndpoints = 1;
            desc.endpoint = &ep;
            desc.extra = general.data();
            desc.extra_length = static_cast<int>(general.size());
            bool malformed = false;
            int32_t error = 0;
            bool accepted = ParseAsInterface(&ctx, &desc, malformed, error);
            EXPECT_EQ(0, error);
            if (kind == 0) {
                EXPECT_TRUE(accepted);
                ASSERT_EQ(1, ctx.altsettings.size());
                EXPECT_EQ(AUDIO_PCM_16, ctx.altsettings[0].format);
            } else {
                EXPECT_FALSE(accepted);
                EXPECT_TRUE(ctx.altsettings.empty());
            }
        }
    }
}
}
namespace OHOS::HDI::Usb::AudioDdk::V1_0 {


}

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
namespace {
    HWTEST_F(AudioTransferCoverageTest, ClockDescriptorNamesUseUsbStrings, TestSize.Level1)
    {
        AudioUsbMock::Reset();
        AudioUsbMock::Get().stringResult = 5;
        AudioUsbMock::Get().stringValue = "named";
        EXPECT_EQ("named", ReadStringDescriptor(AudioUsbMock::Handle(), 1));
        AudioDeviceContext ctx;
        ctx.handle = AudioUsbMock::Handle();
        ParseExtraAc(ctx, { 8, 0x24, 10, 10, 0, 3, 1, 1, 8, 0x24, 11, 20, 1, 10, 3, 1, 7, 0x24, 12, 30, 20, 3, 1 });
        ASSERT_EQ(1, ctx.clockSources.size());
        EXPECT_EQ("named", ctx.clockSources[0].clockName);
        ASSERT_EQ(1, ctx.clockSelectors.size());
        EXPECT_EQ("named", ctx.clockSelectors[0].selectorName);
        ASSERT_EQ(1, ctx.clockMultipliers.size());
        EXPECT_EQ("named", ctx.clockMultipliers[0].multiplierName);
        AudioUsbMock::Get().stringResult = 0;
        EXPECT_TRUE(ReadStringDescriptor(AudioUsbMock::Handle(), 1).empty());
    }
    HWTEST_F(AudioTransferCoverageTest, AcInvalidControlWidthAndMixedInterfaceScan, TestSize.Level1)
    {
        for (auto raw : std::vector<std::vector<uint8_t>> { { 8, 0x24, 6, 1, 0, 0, 0, 0 },
                 { 9, 0x24, 6, 1, 0, 3, 0, 0, 0 }, { 11, 0x24, 6, 1, 0, 0, 0, 0, 0, 0, 0 } }) {
            AudioDeviceContext ctx;
            ParseExtraAc(ctx, raw, raw.size() == 11 ? 0x20 : 0);
            EXPECT_TRUE(ctx.acParseError);
        }
        AudioDeviceContext ctx;
        libusb_interface_descriptor descs[3] {};
        descs[0].bInterfaceClass = 0;
        descs[1].bInterfaceClass = 1;
        descs[1].bInterfaceSubClass = 2;
        descs[2].bInterfaceClass = 1;
        descs[2].bInterfaceSubClass = 1;
        descs[2].bInterfaceProtocol = 0;
        libusb_interface iface {};
        iface.altsetting = descs;
        iface.num_altsetting = 3;
        libusb_config_descriptor cfg {};
        cfg.interface = &iface;
        cfg.bNumInterfaces = 1;
        ParseAcEntities(&ctx, &cfg);
        EXPECT_EQ(UacVersion::UAC_1_0, ctx.uacVersion);
        EXPECT_FALSE(ctx.acParseError);
        EXPECT_EQ(1, ctx.acInterfaceNumbers.size());
    }
    HWTEST_F(AudioTransferCoverageTest, Uac2SingleReadonlyRateAndUnsupportedClockRanges, TestSize.Level1)
    {
        for (int mode = 0; mode < 4; mode++) {
            AudioUsbMock::Reset();
            AudioDeviceContext ctx;
            ctx.handle = AudioUsbMock::Handle();
            ctx.uacVersion = UacVersion::UAC_2_0;
            ClockSourceInfo unrelated;
            unrelated.clockId = 99;
            ctx.clockSources.push_back(unrelated);
            ClockSourceInfo source;
            source.clockId = 10;
            source.assocTerminal = 1;
            source.controls = mode == 0 ? 1 : 3;
            ctx.clockSources.push_back(source);
            AudioUsbMock::Get().replies.push_back(
                { 14, ClockRangeReply(mode == 1 ? 12345 : 48000, mode == 1 ? 12345 : 48000, 0) });
            uint8_t raw[] = { 16, 0x24, 1, 1, 0, 1, 1, 0, 0, 0, 2, 0, 0, 0, 0, 0, 6, 0x24, 2, 1, 2, 16 };
            libusb_endpoint_descriptor ep {};
            ep.bEndpointAddress = mode == 2 ? 1 : 0x81;
            ep.bmAttributes = mode == 2 ? 5 : 1;
            ep.wMaxPacketSize = 512;
            ep.bInterval = 1;
            libusb_interface_descriptor desc {};
            desc.endpoint = &ep;
            desc.bNumEndpoints = 1;
            desc.extra = raw;
            desc.extra_length = sizeof(raw);
            if (mode == 3)
                raw[1] = 0x23;
            bool malformed = false;
            int32_t error = 0;
            bool accepted = ParseAsInterface(&ctx, &desc, malformed, error);
            if (mode == 0) {
                EXPECT_TRUE(accepted);
                ASSERT_EQ(1, ctx.altsettings.size());
                EXPECT_FALSE(ctx.altsettings[0].needsRateControl);
            } else
                EXPECT_TRUE(ctx.altsettings.empty());
            if (mode == 3) {
                EXPECT_FALSE(accepted);
                EXPECT_TRUE(malformed);
            }
        }
    }
    HWTEST_F(AudioTransferCoverageTest, Uac1MultipleRatesRequireEndpointSamplingControl, TestSize.Level1)
    {
        for (uint8_t supports : { uint8_t(0), uint8_t(1) }) {
            AudioDeviceContext ctx;
            ctx.uacVersion = UacVersion::UAC_1_0;
            uint8_t raw[] = { 7, 0x24, 1, 1, 0, 1, 0, 14, 0x24, 2, 1, 2, 2, 16, 2, 0x44, 0xAC, 0, 0x80, 0xBB, 0 };
            uint8_t control[] = { 4, 0x25, 1, supports };
            libusb_endpoint_descriptor ep {};
            ep.bEndpointAddress = 0x81;
            ep.bmAttributes = 1;
            ep.wMaxPacketSize = 512;
            ep.bInterval = 1;
            ep.extra = control;
            ep.extra_length = sizeof(control);
            libusb_interface_descriptor desc {};
            desc.bNumEndpoints = 1;
            desc.endpoint = &ep;
            desc.extra = raw;
            desc.extra_length = sizeof(raw);
            bool malformed = false;
            int32_t error = 0;
            EXPECT_TRUE(ParseAsInterface(&ctx, &desc, malformed, error));
            ASSERT_EQ(2, ctx.altsettings.size());
            for (auto cfg : ctx.altsettings)
                EXPECT_EQ(supports != 0, cfg.needsRateControl);
        }
        uint8_t raw[] = { 3, 0x24, 3, 4, 0x24, 1, 8 };
        libusb_interface_descriptor desc {};
        desc.extra = raw;
        desc.extra_length = sizeof(raw);
        EXPECT_EQ(8, GetTerminalLinkFromAs(&desc));
        raw[1] = 0x23;
        EXPECT_EQ(0, GetTerminalLinkFromAs(&desc));
    }
}
}

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
namespace {
    HWTEST_F(AudioTransferCoverageTest, DescriptorScalarBoundariesAndSpeedFamilies, TestSize.Level1)
    {
        EXPECT_FALSE(IsSupportedRate(12345));
        EXPECT_EQ(0, AlignFrameBytes(9, 0));
        EXPECT_EQ(8, AlignFrameBytes(9, 4));
        uint8_t continuous[] = { 17, 0x24, 2, 1, 2, 2, 16, 0, 0x40, 0x1F, 0, 0x80, 0xBB, 0, 0, 0, 0 };
        AsFormatDesc format;
        ParseUac1FormatDescriptor(continuous, sizeof(continuous), format);
        EXPECT_TRUE(format.valid);
        EXPECT_EQ(8000, format.rates.front());
        uint8_t raw[] = { 2, 0x23 };
        uint8_t length = 0;
        EXPECT_FALSE(ReadExtraDescriptor(raw, 1, 0, length));
        libusb_endpoint_descriptor ep {};
        uint8_t shortSs[] = { 5, 0x30, 0, 0, 0 };
        ep.extra = shortSs;
        ep.extra_length = sizeof(shortSs);
        EXPECT_EQ(0, GetSsBytesPerInterval(&ep));
        ep.extra = nullptr;
        ep.extra_length = 0;
        ep.wMaxPacketSize = uint16_t(32 | (1 << 11));
        ep.bInterval = 2;
        for (int speed :
            { LIBUSB_SPEED_LOW, LIBUSB_SPEED_FULL, LIBUSB_SPEED_HIGH, LIBUSB_SPEED_SUPER, LIBUSB_SPEED_SUPER_PLUS }) {
            AudioUsbMock::Get().speed = speed;
            bool high = speed == LIBUSB_SPEED_HIGH || speed == LIBUSB_SPEED_SUPER || speed == LIBUSB_SPEED_SUPER_PLUS;
            EXPECT_EQ(high ? 250 : 2000, GetServiceIntervalUs(AudioUsbMock::Handle(), &ep));
            EXPECT_EQ(high ? 64 : 32, GetEndpointCapacity(AudioUsbMock::Handle(), &ep));
        }
        AudioDeviceContext ctx;
        ClockSelectorInfo sel;
        sel.inputClockIds = { 10 };
        sel.currentInput = 2;
        uint8_t pin = 0;
        EXPECT_FALSE(GetClockSelectorCurrentInput(&ctx, sel, pin));
    }
}
}
namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
HWTEST_F(AudioTransferCoverageTest, PublicNullAndStreamPreconditions, TestSize.Level1)
{
    LinuxAudioOsAdapter adapter;
    DeviceInfo info;
    std::vector<AltsettingConfig> configs;
    AudioDeviceContext ctx;
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter.GetCurrentDeviceInfo(nullptr, info));
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.GetCurrentDeviceInfo(&ctx, info));
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter.GetParamsList(nullptr, configs));
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.GetParamsList(&ctx, configs));
    AudioOsAdapter* owned = CreateAudioOsAdapter();
    ASSERT_NE(nullptr, owned);
    DestroyAudioOsAdapter(owned);
    DestroyAudioOsAdapter(nullptr);
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter.StartPlayStream(nullptr));
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter.StartCaptureStream(nullptr));
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter.StartPlayStream(&ctx));
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter.StartCaptureStream(&ctx));
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter.StopPlayStream(nullptr));
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter.StopCaptureStream(nullptr));
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter.DrainStream(nullptr, 0));
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter.FlushStream(nullptr, 0));
    ctx.handle = AudioUsbMock::Handle();
    for (int configured : { 0, 1 })
        for (int frame : { 0, 4 })
            for (int packet : { 0, 192 }) {
                if (configured && frame && packet)
                    continue;
                ctx.playConfigured = configured;
                ctx.captureConfigured = configured;
                ctx.playFrameSize = frame;
                ctx.captureFrameSize = frame;
                ctx.playMaxPacketSize = packet;
                ctx.captureMaxPacketSize = packet;
                EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, adapter.StartPlayStream(&ctx));
                EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, adapter.StartCaptureStream(&ctx));
            }
    ctx.playConfigured = true;
    ctx.playFrameSize = 4;
    ctx.playMaxPacketSize = 192;
    ctx.playError = AUDIO_DDK_IO_ERROR;
    EXPECT_EQ(AUDIO_DDK_IO_ERROR, adapter.StartPlayStream(&ctx));
    EXPECT_EQ(AUDIO_DDK_IO_ERROR, adapter.DrainStream(&ctx, 0));
    ctx.playError = 0;
    ctx.playConfigured = false;
    EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, adapter.DrainStream(&ctx, 0));
    ctx.playConfigured = true;
    ctx.playBusinessPending = 4;
    EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, adapter.DrainStream(&ctx, 0));
    for (int flag = 0; flag < 4; ++flag) {
        ctx.playInflight = flag == 0;
        ctx.playCbActive = flag == 1;
        ctx.playFeedbackActive = flag == 2;
        ctx.feedbackCbActive = flag == 3;
        EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, adapter.FlushStream(&ctx, 0));
    }
    ctx.playInflight = 0;
    ctx.playCbActive = 0;
    ctx.playFeedbackActive = false;
    ctx.feedbackCbActive = 0;
    for (int flag = 0; flag < 2; ++flag) {
        ctx.captureInflight = flag == 0;
        ctx.captureCbActive = flag == 1;
        EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.FlushStream(&ctx, 1));
    }
    ctx.captureInflight = 0;
    ctx.captureCbActive = 0;
    EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, adapter.SubmitPlayTransfer(&ctx, 0, nullptr, 0));
    EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, adapter.SubmitCaptureTransfer(&ctx, 0, nullptr, 0));
    ctx.playFeedbackEndpoint = 0;
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.SubmitFeedback(&ctx));
    ctx.playFeedbackEndpoint = 0x82;
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.SubmitFeedback(&ctx));
    ctx.playFeedbackTransfer = libusb_alloc_transfer(1);
    ctx.feedbackInflight = 1;
    EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, adapter.SubmitFeedback(&ctx));
    ctx.feedbackInflight = 0;
    AudioUsbMock::Get().submitResult = -1;
    EXPECT_EQ(AUDIO_DDK_IO_ERROR, adapter.SubmitFeedback(&ctx));
    adapter.FreeFeedbackTransfer(&ctx);
}
}

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {

HWTEST_F(AudioControlTest, SetParamsRejectsEachInvalidInputAndNonmatchingField, TestSize.Level1)
{
    AudioParamsInfo params { 48000, 2, AUDIO_PCM_16, 0, 1, 192 };
    EXPECT_EQ(adapter_.SetAudioParams(nullptr, params), AUDIO_DDK_DEVICE_NOT_FOUND);
    context_.handle = nullptr;
    EXPECT_EQ(adapter_.SetAudioParams(&context_, params), AUDIO_DDK_DEVICE_NOT_FOUND);
    context_.handle = AudioUsbMock::Handle();
    for (int field = 0; field < 5; field++) {
        auto invalid = params;
        if (field == 0)
            invalid.direction = 2;
        if (field == 1)
            invalid.channels = 0;
        if (field == 2)
            invalid.channels = 9;
        if (field == 3)
            invalid.sampleRate = 0;
        if (field == 4)
            invalid.endpoint = 0;
        EXPECT_EQ(adapter_.SetAudioParams(&context_, invalid), AUDIO_DDK_INVALID_PARAMETER);
    }
    AltsettingConfig selected;
    selected.sampleRate = 48000;
    selected.channels = 2;
    selected.format = AUDIO_PCM_16;
    selected.endpoint = 1;
    for (int field = 0; field < 5; field++) {
        auto mismatch = selected;
        if (field == 0)
            mismatch.isInput = true;
        if (field == 1)
            mismatch.sampleRate = 44100;
        if (field == 2)
            mismatch.channels = 1;
        if (field == 3)
            mismatch.format = AUDIO_PCM_24_PACKED;
        if (field == 4)
            mismatch.endpoint = 2;
        context_.capsTable = { mismatch };
        EXPECT_EQ(adapter_.SetAudioParams(&context_, params), AUDIO_DDK_NOT_SUPPORTED);
    }
    context_.capsTable = { selected };
    context_.uacVersion = UacVersion::UAC_2_0;
    EXPECT_EQ(adapter_.SetAudioParams(&context_, params), AUDIO_DDK_NOT_SUPPORTED);
}

HWTEST_F(AudioControlTest, Uac2ParamsResolveClockForBothDirectionsAndRateFailures, TestSize.Level1)
{
    for (uint8_t direction : { 0, 1 }) {
        for (int reply : { -7, 3, 4 }) {
            AudioUsbMock::Reset();
            AudioUsbMock::Get().altResult = 0;
            AudioUsbMock::Get().replies.push_back({ reply, {} });
            AudioDeviceContext ctx;
            ctx.handle = AudioUsbMock::Handle();
            ctx.uacVersion = UacVersion::UAC_2_0;
            ctx.interfaceAltSettings[2] = 0;
            ClockSourceInfo clock;
            clock.clockId = 30;
            clock.assocTerminal = 1;
            ctx.clockSources = { clock };
            AudioUnitInfo terminal;
            terminal.unitId = 1;
            terminal.clockSourceId = 30;
            ctx.audioUnits = { terminal };
            AltsettingConfig cfg;
            cfg.sampleRate = 48000;
            cfg.channels = 2;
            cfg.format = AUDIO_PCM_16;
            cfg.endpoint = direction == 0 ? 1 : 0x81;
            cfg.isInput = direction == 1;
            cfg.interfaceNumber = 2;
            cfg.altSetting = 1;
            cfg.terminalLink = 1;
            cfg.maxPacketSize = 192;
            cfg.needsRateControl = true;
            ctx.capsTable = { cfg };
            AudioParamsInfo params { 48000, 2, AUDIO_PCM_16, direction, cfg.endpoint, 192 };
            EXPECT_EQ(adapter_.SetAudioParams(&ctx, params),
                reply == -7      ? AUDIO_DDK_TIMEOUT
                    : reply == 3 ? AUDIO_DDK_IO_ERROR
                                 : AUDIO_DDK_SUCCESS);
            EXPECT_EQ(direction == 0 ? ctx.playConfigured : ctx.captureConfigured, reply == 4);
            ASSERT_EQ(AudioUsbMock::Get().calls.size(), 1U);
            EXPECT_EQ(AudioUsbMock::Get().calls[0].length, 4);
            EXPECT_EQ(AudioUsbMock::Get().calls[0].index, 30 << 8);
            if (reply == 4)
                EXPECT_EQ(ctx.interfaceAltSettings[2], 1);
        }
    }
}

HWTEST_F(AudioControlTest, ParamsIdleAltAndExistingBufferCapacityPreserveSelection, TestSize.Level1)
{
    AudioUsbMock::Reset();
    AudioUsbMock::Get().altResult = 0;
    context_.interfaceAltSettings[2] = 0;
    context_.playBuffer->Resize(65536);
    AltsettingConfig cfg;
    cfg.sampleRate = 48000;
    cfg.channels = 2;
    cfg.format = AUDIO_PCM_16;
    cfg.endpoint = 1;
    cfg.interfaceNumber = 2;
    cfg.altSetting = 1;
    cfg.maxPacketSize = 192;
    context_.capsTable = { cfg };
    AudioParamsInfo params { 48000, 2, AUDIO_PCM_16, 0, 1, 192 };
    EXPECT_EQ(adapter_.SetAudioParams(&context_, params), AUDIO_DDK_SUCCESS);
    EXPECT_EQ(context_.playBuffer->Capacity(), 65536U);
    EXPECT_EQ(context_.playFrameSize, 4U);
    EXPECT_EQ(context_.playSampleRate, 48000U);
    EXPECT_TRUE(context_.volumeRangeCache.empty());
}

HWTEST_F(AudioControlTest, ReadWriteAdditionalConfigurationAndRequestBoundaries, TestSize.Level1)
{
    uint8_t buffer[8] = {};
    uint32_t actual = 99;
    bool overflow = true;
    context_.captureReadAvailable = false;
    EXPECT_EQ(adapter_.Read(&context_, buffer, 8, &actual, overflow), AUDIO_DDK_INVALID_OPERATION);
    context_.captureReadAvailable = true;
    context_.captureFrameSize = 0;
    EXPECT_EQ(adapter_.Read(&context_, buffer, 8, &actual, overflow), AUDIO_DDK_INVALID_OPERATION);
    context_.captureFrameSize = 4;
    context_.captureError = AUDIO_DDK_IO_ERROR;
    context_.isCapturing = true;
    EXPECT_EQ(adapter_.Read(&context_, buffer, 8, &actual, overflow), AUDIO_DDK_SUCCESS);
    EXPECT_EQ(actual, 0U);
    context_.captureBuffer->Write(buffer, 4);
    context_.isCapturing = false;
    EXPECT_EQ(adapter_.Read(&context_, buffer, 3, &actual, overflow), AUDIO_DDK_IO_ERROR);
    EXPECT_EQ(actual, 0U);
    context_.playConfigured = true;
    context_.playFrameSize = 0;
    EXPECT_EQ(adapter_.Write(&context_, buffer, 4, 4, &actual), AUDIO_DDK_INVALID_PARAMETER);
    context_.playFrameSize = 4;
    EXPECT_EQ(adapter_.Write(&context_, buffer, 4, 0, &actual), AUDIO_DDK_INVALID_PARAMETER);
    EXPECT_EQ(adapter_.Write(&context_, buffer, 0, 4, &actual), AUDIO_DDK_INVALID_PARAMETER);
    delete context_.playBuffer;
    context_.playBuffer = nullptr;
    EXPECT_EQ(adapter_.Write(&context_, buffer, 4, 4, &actual), AUDIO_DDK_MEMORY_ERROR);
    context_.playBuffer = new RingBuffer(32);
    for (int i = 0; i < 5; i++) {
        EXPECT_EQ(adapter_.Write(&context_, buffer, 4, 4, &actual), AUDIO_DDK_SUCCESS);
        EXPECT_EQ(actual, 4U);
    }
}
} // 结束适配层配置与数据边界补充测试命名空间。
namespace OHOS::HDI::Usb::AudioDdk::V1_0 {

HWTEST_F(AudioTransferCoverageTest, CloseOpeningWaitAndReleaseOwnedEntries, TestSize.Level1)
{
    for (bool fail : { false, true }) {
        LinuxAudioOsAdapter adapter;
        auto entry = std::make_shared<AudioDeviceEntry>();
        entry->deviceId = 42;
        entry->pid = 9;
        adapter.deviceTable_[42] = entry;
        int ret = -1;
        std::thread closer([&] { ret = adapter.CloseDeviceInternal(entry, false); });
        while (true) {
            std::lock_guard<std::mutex> guard(adapter.deviceTableMutex_);
            if (entry->closeRequested) {
                entry->state = fail ? AudioDeviceState::FAILED : AudioDeviceState::OPENED;
                break;
            }
        }
        entry->stateCv.notify_all();
        closer.join();
        EXPECT_EQ(AUDIO_DDK_SUCCESS, ret);
        if (!fail)
            EXPECT_TRUE(adapter.deviceTable_.empty());
        adapter.deviceTable_.clear();
    }
    LinuxAudioOsAdapter adapter;
    auto entry = std::make_shared<AudioDeviceEntry>();
    entry->state = AudioDeviceState::OPENED;
    entry->deviceId = 1;
    entry->ctx = new AudioDeviceContext;
    adapter.deviceTable_[1] = entry;
    adapter.deviceTable_[2] = nullptr;
    EXPECT_EQ(AUDIO_DDK_SUCCESS, adapter.Release());
    EXPECT_TRUE(adapter.deviceTable_.empty());
}
}

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
HWTEST_F(AudioTransferCoverageTest, StartReusesTransfersAndCompletedWorker, TestSize.Level1)
{
    LinuxAudioOsAdapter adapter;
    for (bool play : { false, true }) {
        AudioUsbMock::Reset();
        AudioUsbMock::Get().submitResult = 0;
        AudioDeviceContext ctx;
        ctx.handle = AudioUsbMock::Handle();
        ctx.playConfigured = true;
        ctx.captureConfigured = true;
        ctx.playFrameSize = 4;
        ctx.captureFrameSize = 4;
        ctx.playMaxPacketSize = 192;
        ctx.captureMaxPacketSize = 192;
        ctx.playMaxPktBytes = 192;
        ctx.playServiceIntervalUs = 1000;
        for (int i = 0; i < 8; ++i) {
            if (play)
                ctx.playTransfer[i] = libusb_alloc_transfer(8);
            else
                ctx.captureTransfer[i] = libusb_alloc_transfer(1);
        }
        ctx.playTransferBuf.resize(4096);
        ctx.captureTransferBuf.resize(4096);
        if (play)
            ctx.playbackThread = std::thread([] {});
        else
            ctx.captureThread = std::thread([] {});
        EXPECT_EQ(AUDIO_DDK_SUCCESS,
            play ? adapter.StartPlayStream(&ctx) : adapter.StartCaptureStream(&ctx));
        AudioUsbMock::Get().cancelResult = -1;
        ctx.playInflight = 0;
        ctx.captureInflight = 0;
        EXPECT_EQ(AUDIO_DDK_SUCCESS, play ? adapter.StopPlayStream(&ctx) : adapter.StopCaptureStream(&ctx));
        adapter.FreeStreamTransfers(&ctx, play);
        EXPECT_EQ(AudioUsbMock::Get().allocated, AudioUsbMock::Get().freed);
    }
}
HWTEST_F(AudioTransferCoverageTest, CallbackNullAndResourceErrorBranches, TestSize.Level1)
{
    LinuxAudioOsAdapter adapter;
    auto* t = libusb_alloc_transfer(1);
    t->user_data = nullptr;
    LinuxAudioOsAdapter::PlaybackCallback(t);
    LinuxAudioOsAdapter::CaptureCallback(t);
    LinuxAudioOsAdapter::FeedbackCallback(t);
    libusb_free_transfer(t);
    for (int result : { -1, -5, 0 }) {
        AudioDeviceContext ctx;
        ctx.handle = AudioUsbMock::Handle();
        ctx.claimedInterfaces = { 1 };
        ctx.detachedInterfaces = { 2 };
        AudioUsbMock::Get().releaseResult = result;
        AudioUsbMock::Get().attachResult = result;
        ReleaseClaimedInterfacesAndClose(&ctx);
        EXPECT_EQ(nullptr, ctx.handle);
        EXPECT_TRUE(ctx.claimedInterfaces.empty());
    }
    MarkStreamError(nullptr, true, AUDIO_DDK_IO_ERROR);
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter.SetInterfaceAltSetting(nullptr, 1, 1));
    AudioDeviceContext ctx;
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter.SetInterfaceAltSetting(&ctx, 1, 1));
    uint32_t transferred = 0;
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter.SendControlRequest(nullptr, 0, 0, 0, 0, nullptr, 0, 0, transferred));
    EXPECT_EQ(AUDIO_DDK_DEVICE_NOT_FOUND, adapter.SendControlRequest(&ctx, 0, 0, 0, 0, nullptr, 0, 0, transferred));
}
}
namespace OHOS::HDI::Usb::AudioDdk::V1_0 {


}

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {

}
namespace OHOS::HDI::Usb::AudioDdk::V1_0 {

HWTEST_F(AudioControlTest, ClockEnumerationParsesFreshDescriptorAndReportsMalformedAc, TestSize.Level1)
{
    uint8_t raw[] = { 9, 0x24, 1, 0, 1, 0, 0, 0, 0 };
    libusb_interface_descriptor description {};
    description.bInterfaceClass = 1;
    description.bInterfaceSubClass = 1;
    description.bInterfaceProtocol = 0;
    description.extra = raw;
    description.extra_length = sizeof(raw);
    libusb_interface interface {
    };
    interface.altsetting = &description;
    interface.num_altsetting = 1;
    libusb_config_descriptor configuration {};
    configuration.bNumInterfaces = 1;
    configuration.interface = &interface;
    AudioUsbMock::Get().config = &configuration;
    for (bool malformed : { false, true }) {
        AudioDeviceContext ctx;
        ctx.handle = AudioUsbMock::Handle();
        raw[0] = malformed ? 1 : 9;
        EXPECT_EQ(adapter_.EnumerateClockSources(&ctx), malformed ? AUDIO_DDK_IO_ERROR : AUDIO_DDK_SUCCESS);
        EXPECT_TRUE(ctx.acParsed);
        EXPECT_EQ(ctx.acParseError, malformed);
    }
    AudioUsbMock::Get().config = nullptr;
    AudioUsbMock::Get().replies.push_back({ 1, {} });
    EXPECT_EQ(adapter_.SetMute(&context_, 0, 0, false), AUDIO_DDK_SUCCESS);
    ASSERT_FALSE(AudioUsbMock::Get().calls.empty());
    EXPECT_EQ(AudioUsbMock::Get().calls.back().payload, (std::vector<uint8_t> { 0 }));
}

HWTEST_F(AudioControlTest, ParamsUac2FinalAltFailureAndIdleSharedDirection, TestSize.Level1)
{
    context_.uacVersion = UacVersion::UAC_2_0;
    context_.interfaceAltSettings[2] = 0;
    context_.captureInterfaceIndex = 2;
    context_.captureConfigured = false;
    ClockSourceInfo clock;
    clock.clockId = 30;
    clock.assocTerminal = 1;
    context_.clockSources = { clock };
    AudioUnitInfo terminal;
    terminal.unitId = 1;
    terminal.clockSourceId = 30;
    context_.audioUnits = { terminal };
    AltsettingConfig cfg;
    cfg.sampleRate = 48000;
    cfg.channels = 2;
    cfg.format = AUDIO_PCM_16;
    cfg.endpoint = 1;
    cfg.interfaceNumber = 2;
    cfg.altSetting = 1;
    cfg.terminalLink = 1;
    context_.capsTable = { cfg };
    AudioParamsInfo params { 48000, 2, AUDIO_PCM_16, 0, 1, 192 };
    AudioUsbMock::Get().altResult = -1;
    EXPECT_EQ(adapter_.SetAudioParams(&context_, params), AUDIO_DDK_IO_ERROR);
    EXPECT_FALSE(context_.playConfigured);
    AudioUsbMock::Get().altResult = 0;
    context_.interfaceAltSettings[2] = 0;
    delete context_.playBuffer;
    context_.playBuffer = nullptr;
    EXPECT_EQ(adapter_.SetAudioParams(&context_, params), AUDIO_DDK_SUCCESS);
    EXPECT_TRUE(context_.playConfigured);
    EXPECT_FALSE(context_.captureConfigured);
}

HWTEST_F(AudioControlTest, LongControlGraphStopsAtDepthBound, TestSize.Level1)
{
    context_.featureUnits.clear();
    context_.audioUnits.clear();
    for (uint8_t i = 1; i < 40; i++) {
        AudioUnitInfo unit;
        unit.unitId = i + 1;
        unit.sourceId = i;
        context_.audioUnits.push_back(unit);
    }
    EXPECT_TRUE(ReachableFeatureUnits(&context_, 0, 1).empty());
    context_.acParsed = true;
    context_.uacVersion = UacVersion::UAC_2_0;
    context_.audioUnits.clear();
    ClockSourceInfo other;
    other.clockId = 31;
    other.assocTerminal = 1;
    ClockSourceInfo requested;
    requested.clockId = 30;
    requested.assocTerminal = 1;
    context_.clockSources = { other, requested };
    EXPECT_EQ(adapter_.SetClockSource(&context_, 30), AUDIO_DDK_IO_ERROR);
}
} // 结束适配层控制保护分支补充测试命名空间。

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
HWTEST_F(AudioControlTest, UnifiedCaptureAllocationFailureReclaimsTransfers, TestSize.Level1)
{
    context_.captureConfigured = true;
    context_.captureFrameSize = 4;
    context_.captureMaxPacketSize = 192;
    AudioUsbMock::Get().allocationLimit = 3;
    EXPECT_EQ(adapter_.StartCaptureStream(&context_), AUDIO_DDK_MEMORY_ERROR);
    EXPECT_EQ(AudioUsbMock::Get().allocated, AudioUsbMock::Get().freed);
}

} // 结束统一采集回归测试命名空间。

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
// 直接执行真实适配层等待路径，USB 替身只负责设备访问。
class AudioCaptureWaitTest : public testing::Test {
protected:
    LinuxAudioOsAdapter adapter;
    AudioDdkDevice dev{};
    AudioDeviceContext* ctx = nullptr;
    static constexpr int32_t PID = 42;

    void SetUp() override
    {
        AudioUsbMock::Reset();
        dev.busNum = 1;
        dev.devAddr = 2;
        ctx = new AudioDeviceContext();
        ctx->captureFrameSize = 4;
        ctx->captureReadAvailable = true;
        ctx->captureReadStopped = false;
        ctx->isCapturing = true;
        auto entry = std::make_shared<AudioDeviceEntry>();
        entry->deviceId = (uint64_t{1} << 32) | 2;
        entry->pid = PID;
        entry->state = AudioDeviceState::OPENED;
        entry->ctx = ctx;
        adapter.deviceTable_[entry->deviceId] = entry;
    }

    void TearDown() override
    {
        EXPECT_EQ(adapter.CloseDevice(dev, PID), AUDIO_DDK_SUCCESS);
    }

    struct Result {
        uint8_t data[8] = {};
        uint32_t actual = 0;
        bool overflow = false;
        uint32_t state = 99;
        uint64_t next = 0;
        int32_t error = 0;
    };

    Result Read(bool drain = false, uint64_t generation = 0, uint32_t length = 8)
    {
        Result result;
        result.error = adapter.ReadCaptureWait(dev, PID, result.data, length, result.actual,
            result.overflow, drain, generation, result.state, result.next);
        return result;
    }
};

HWTEST_F(AudioCaptureWaitTest, WaitsForDataAndReturnsWholeFrames, TestSize.Level1)
{
    auto future = std::async(std::launch::async, [this]() { return Read(false, 0, 7); });
    EXPECT_EQ(future.wait_for(std::chrono::milliseconds(20)), std::future_status::timeout);
    uint8_t bytes[] = {1, 2, 3, 4, 5, 6, 7, 8};
    WriteCaptureFrames(ctx, bytes, sizeof(bytes));
    auto result = future.get();
    EXPECT_EQ(result.error, 0);
    EXPECT_EQ(result.state, CAPTURE_READ_DATA);
    EXPECT_EQ(result.actual, 4U);
    EXPECT_TRUE(std::equal(result.data, result.data + 4, bytes));
    EXPECT_EQ(ctx->captureBuffer->AvailableToRead(), 4U);
}

HWTEST_F(AudioCaptureWaitTest, StopWakesEmptyReadAndRetainsTail, TestSize.Level1)
{
    auto future = std::async(std::launch::async, [this]() { return Read(); });
    EXPECT_EQ(future.wait_for(std::chrono::milliseconds(20)), std::future_status::timeout);
    EXPECT_EQ(adapter.StopCaptureStream(ctx), 0);
    auto result = future.get();
    EXPECT_EQ(result.error, 0);
    EXPECT_EQ(result.state, CAPTURE_READ_STOPPED);
    uint8_t bytes[] = {1, 2, 3, 4};
    WriteCaptureFrames(ctx, bytes, sizeof(bytes));
    EXPECT_EQ(Read().actual, 0U);
    auto tail = Read(true);
    EXPECT_EQ(tail.actual, 4U);
    EXPECT_EQ(Read(true).state, CAPTURE_READ_STOPPED);
}

HWTEST_F(AudioCaptureWaitTest, FlushWakesReadAndRejectsLateOldGeneration, TestSize.Level1)
{
    auto future = std::async(std::launch::async, [this]() { return Read(); });
    EXPECT_EQ(future.wait_for(std::chrono::milliseconds(20)), std::future_status::timeout);
    EXPECT_EQ(adapter.FlushStream(ctx, 1), 0);
    auto result = future.get();
    EXPECT_EQ(result.state, CAPTURE_READ_INTERRUPTED);
    EXPECT_EQ(result.next, 1U);
    uint8_t bytes[] = {9, 8, 7, 6};
    WriteCaptureFrames(ctx, bytes, sizeof(bytes));
    EXPECT_EQ(Read(false, 0).state, CAPTURE_READ_INTERRUPTED);
    auto fresh = Read(false, 1);
    EXPECT_EQ(fresh.state, CAPTURE_READ_DATA);
    EXPECT_EQ(fresh.actual, 4U);
    EXPECT_TRUE(std::equal(fresh.data, fresh.data + 4, bytes));
}

HWTEST_F(AudioCaptureWaitTest, CloseWakesReadBeforeContextReclamation, TestSize.Level1)
{
    auto future = std::async(std::launch::async, [this]() { return Read(); });
    EXPECT_EQ(future.wait_for(std::chrono::milliseconds(20)), std::future_status::timeout);
    EXPECT_EQ(adapter.CloseDevice(dev, PID), 0);
    auto result = future.get();
    EXPECT_EQ(result.error, 0);
    EXPECT_EQ(result.state, CAPTURE_READ_STOPPED);
    EXPECT_TRUE(adapter.deviceTable_.empty());
    ctx = nullptr;
}

HWTEST_F(AudioCaptureWaitTest, TerminalErrorFollowsBufferedFrames, TestSize.Level1)
{
    uint8_t bytes[] = {1, 2, 3, 4};
    WriteCaptureFrames(ctx, bytes, sizeof(bytes));
    MarkStreamError(ctx, false, AUDIO_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(Read().actual, 4U);
    EXPECT_EQ(Read().error, AUDIO_DDK_DEVICE_NOT_FOUND);
}

HWTEST_F(AudioCaptureWaitTest, ReadOwnershipAndDrainPreconditions, TestSize.Level1)
{
    Result result;
    EXPECT_EQ(adapter.ReadCaptureWait(dev, PID + 1, result.data, 8, result.actual, result.overflow,
        false, 0, result.state, result.next), AUDIO_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(Read(true).error, AUDIO_DDK_INVALID_PARAMETER);
    EXPECT_EQ(Read(false, 0, 3).error, AUDIO_DDK_INVALID_PARAMETER);
}

HWTEST_F(AudioCaptureWaitTest, OverflowSnapshotClearsOnlyAfterDeliveryOrFlush, TestSize.Level1)
{
    ctx->captureBuffer->Resize(8);
    ctx->captureOverflowPending = true;
    uint8_t bytes[] = {1, 2, 3, 4};
    WriteCaptureFrames(ctx, bytes, sizeof(bytes));
    EXPECT_TRUE(Read().overflow);
    WriteCaptureFrames(ctx, bytes, sizeof(bytes));
    EXPECT_FALSE(Read().overflow);
    ctx->captureOverflowPending = true;
    EXPECT_EQ(adapter.FlushStream(ctx, 1), 0);
    EXPECT_FALSE(ctx->captureOverflowPending);
}
} // 结束内部等待读取测试命名空间。

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
HWTEST_F(AudioCaptureWaitTest, EmptyReadReturnsContinueWithoutStoppingCapture, TestSize.Level1)
{
    auto future = std::async(std::launch::async, [this]() { return Read(); });
    auto status = future.wait_for(std::chrono::milliseconds(500));
    EXPECT_EQ(status, std::future_status::ready);
    // 回归失败时先终止旧的无限等待，保证测试进程能够正常退出。
    if (status != std::future_status::ready) {
        adapter.StopCaptureStream(ctx);
    }
    auto result = future.get();
    EXPECT_EQ(result.error, 0);
    EXPECT_EQ(result.actual, 0U);
    EXPECT_EQ(result.state, 3U);
    if (status == std::future_status::ready) {
        EXPECT_TRUE(ctx->isCapturing.load());
        EXPECT_FALSE(ctx->captureReadStopped);
    }
}
} // 结束内部等待周期测试命名空间。

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
HWTEST_F(AudioTransferCoverageTest, ExclusiveOpenRejectsOtherInterfacesAndProcesses, TestSize.Level1)
{
    LinuxAudioOsAdapter adapter;
    auto entry = std::make_shared<AudioDeviceEntry>();
    entry->deviceId = 42;
    entry->pid = 9;
    entry->interfaceIndex = 1;
    adapter.deviceTable_[42] = entry;
    for (auto state : { AudioDeviceState::OPENING, AudioDeviceState::OPENED, AudioDeviceState::CLOSING }) {
        entry->state = state;
        for (int32_t pid : { 9, 10 }) {
            AudioDdkDevice result {};
            EXPECT_EQ(adapter.OpenDevice(42, 2, pid, result), AUDIO_DDK_INVALID_OPERATION);
            EXPECT_EQ(adapter.deviceTable_[42], entry);
            EXPECT_EQ(entry->interfaceIndex, 1);
            EXPECT_EQ(entry->pid, 9);
        }
    }
    adapter.deviceTable_.clear();
}
}

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
HWTEST_F(AudioCaptureWaitTest, FutureGenerationIsRejectedWithoutConsumingFrames, TestSize.Level1)
{
    ctx->captureReadGeneration = 7;
    ctx->captureOverflowPending = true;
    uint8_t bytes[] = { 1, 2, 3, 4 };
    WriteCaptureFrames(ctx, bytes, sizeof(bytes));
    for (uint64_t generation : { uint64_t { 8 }, UINT64_MAX }) {
        auto result = Read(false, generation);
        EXPECT_EQ(result.error, AUDIO_DDK_INVALID_PARAMETER);
        EXPECT_EQ(result.actual, 0U);
        EXPECT_EQ(result.next, 7U);
        EXPECT_EQ(ctx->captureBuffer->AvailableToRead(), sizeof(bytes));
        EXPECT_TRUE(ctx->captureOverflowPending);
    }
    auto stale = Read(false, 6);
    EXPECT_EQ(stale.error, AUDIO_DDK_SUCCESS);
    EXPECT_EQ(stale.state, CAPTURE_READ_INTERRUPTED);
    EXPECT_EQ(stale.next, 7U);
    EXPECT_EQ(stale.actual, 0U);
    EXPECT_EQ(ctx->captureBuffer->AvailableToRead(), sizeof(bytes));
    auto current = Read(false, 7);
    EXPECT_EQ(current.error, AUDIO_DDK_SUCCESS);
    EXPECT_EQ(current.state, CAPTURE_READ_DATA);
    EXPECT_EQ(current.actual, sizeof(bytes));
    EXPECT_TRUE(current.overflow);
    WriteCaptureFrames(ctx, bytes, sizeof(bytes));
    EXPECT_EQ(Read(false, 7).actual, sizeof(bytes));
}
}
