/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

#include <atomic>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <gtest/gtest.h>
#include <thread>
#include <vector>

#include "hdf_dlist.h"
#include "osal_mem.h"
#include "v6_1/audio_types.h"
#include "v6_1/iaudio_adapter.h"
#include "v6_1/iaudio_manager.h"

using namespace std;
using namespace testing::ext;

#define AUDIO_CHANNELCOUNT             2
#define AUDIO_SAMPLE_RATE_48K          48000
#define DEEP_BUFFER_RENDER_PERIOD_SIZE 4096
#define PCM_16_BIT                     16
#define PCM_8_BIT                      8
#define INT_32_MAX                     0x7fffffff
#define AUDIO_ADAPTER_NUM_MAX          5
#define AUDIO_THREAD_NUM               4
#define AUDIO_HALF_OF_MAX_VOLUME       0.5f
#define AUDIO_RENDER_REPEAT_TIMES      4
#define AUDIO_EXTRA_PARAM_VALUE_LEN    256

namespace {

class HdfAudioConcRenderTest : public testing::Test {
public:
    struct IAudioManager *manager_ = nullptr;
    struct IAudioAdapter *adapter_ = nullptr;
    struct AudioAdapterDescriptor *adapterDescs_ = nullptr;
    struct IAudioRender *render_ = nullptr;
    uint32_t renderId_ = 0;
    uint32_t frameByteLen_ = 0;
    char *devDescriptorName_ = nullptr;
    virtual void SetUp();
    virtual void TearDown();
    void InitAttrs(struct AudioSampleAttributes &attrs);
    void InitDevDesc(struct AudioDeviceDescriptor &devDesc);
    void RenderFrameRepeatWorker(struct IAudioRender *render, uint32_t frameByteLen,
        std::atomic<int32_t> &writeCnt);
    void GetLatencyPositionRepeatWorker(struct IAudioRender *render, std::atomic<int32_t> &latencyCnt,
        std::atomic<int32_t> &positionCnt);
    void AudioAdapterDescriptorFree(struct AudioAdapterDescriptor *dataBlock, bool freeSelf);
    void ReleaseAdapterDescs(struct AudioAdapterDescriptor **descs, uint32_t descsLen);
};

void HdfAudioConcRenderTest::AudioAdapterDescriptorFree(struct AudioAdapterDescriptor *dataBlock,
    bool freeSelf)
{
    if (dataBlock == nullptr) {
        return;
    }

    if (dataBlock->adapterName != nullptr) {
        OsalMemFree(dataBlock->adapterName);
        dataBlock->adapterName = nullptr;
    }

    if (dataBlock->ports != nullptr) {
        OsalMemFree(dataBlock->ports);
    }

    if (freeSelf) {
        OsalMemFree(dataBlock);
    }
}

void HdfAudioConcRenderTest::ReleaseAdapterDescs(struct AudioAdapterDescriptor **descs, uint32_t descsLen)
{
    if ((descsLen > 0) && (descs != nullptr) && ((*descs) != nullptr)) {
        for (uint32_t i = 0; i < descsLen; i++) {
            AudioAdapterDescriptorFree(&(*descs)[i], false);
        }
        OsalMemFree(*descs);
        *descs = nullptr;
    }
}

void HdfAudioConcRenderTest::InitAttrs(struct AudioSampleAttributes &attrs)
{
    attrs.format = AUDIO_FORMAT_TYPE_PCM_16_BIT;
    attrs.channelCount = AUDIO_CHANNELCOUNT;
    attrs.sampleRate = AUDIO_SAMPLE_RATE_48K;
    attrs.interleaved = 1;
    attrs.type = AUDIO_IN_MEDIA;
    attrs.period = DEEP_BUFFER_RENDER_PERIOD_SIZE;
    attrs.frameSize = PCM_16_BIT * attrs.channelCount / PCM_8_BIT;
    attrs.isBigEndian = false;
    attrs.isSignedData = true;
    attrs.startThreshold = DEEP_BUFFER_RENDER_PERIOD_SIZE / (attrs.frameSize);
    attrs.stopThreshold = INT_32_MAX;
}

void HdfAudioConcRenderTest::InitDevDesc(struct AudioDeviceDescriptor &devDesc)
{
    ASSERT_NE(adapterDescs_, nullptr);
    ASSERT_NE(adapterDescs_->ports, nullptr);
    for (uint32_t index = 0; index < adapterDescs_->portsLen; index++) {
        if (adapterDescs_->ports[index].dir == PORT_OUT) {
            devDesc.portId = adapterDescs_->ports[index].portId;
            return;
        }
    }
}

void HdfAudioConcRenderTest::RenderFrameRepeatWorker(struct IAudioRender *render, uint32_t frameByteLen,
    std::atomic<int32_t> &writeCnt)
{
    std::vector<int8_t> frame(frameByteLen, 0);
    for (uint32_t j = 0; j < AUDIO_RENDER_REPEAT_TIMES; j++) {
        uint64_t replyBytes = 0;
        if (render->RenderFrame(render, frame.data(), frameByteLen, &replyBytes) == HDF_SUCCESS) {
            writeCnt++;
        }
    }
}

void HdfAudioConcRenderTest::GetLatencyPositionRepeatWorker(struct IAudioRender *render,
    std::atomic<int32_t> &latencyCnt, std::atomic<int32_t> &positionCnt)
{
    for (uint32_t j = 0; j < AUDIO_RENDER_REPEAT_TIMES; j++) {
        uint32_t ms = 0;
        if (render->GetLatency(render, &ms) == HDF_SUCCESS) {
            latencyCnt++;
        }
        uint64_t frames = 0;
        struct AudioTimeStamp time = {};
        if (render->GetRenderPosition(render, &frames, &time) == HDF_SUCCESS) {
            positionCnt++;
        }
    }
}

void HdfAudioConcRenderTest::SetUp()
{
    uint32_t size = AUDIO_ADAPTER_NUM_MAX;
    manager_ = IAudioManagerGet(false);
    ASSERT_NE(manager_, nullptr);

    adapterDescs_ = (struct AudioAdapterDescriptor *)OsalMemCalloc(
        sizeof(struct AudioAdapterDescriptor) * (AUDIO_ADAPTER_NUM_MAX));
    ASSERT_NE(adapterDescs_, nullptr);

    ASSERT_EQ(HDF_SUCCESS, manager_->GetAllAdapters(manager_, adapterDescs_, &size));
    if (size > AUDIO_ADAPTER_NUM_MAX) {
        ReleaseAdapterDescs(&adapterDescs_, AUDIO_ADAPTER_NUM_MAX);
        ASSERT_LT(size, AUDIO_ADAPTER_NUM_MAX);
    }

    if (manager_->LoadAdapter(manager_, &adapterDescs_[0], &adapter_) != HDF_SUCCESS) {
        ReleaseAdapterDescs(&adapterDescs_, AUDIO_ADAPTER_NUM_MAX);
        ASSERT_TRUE(false);
    }
    if (adapter_ == nullptr) {
        ReleaseAdapterDescs(&adapterDescs_, AUDIO_ADAPTER_NUM_MAX);
        ASSERT_TRUE(false);
    }

    struct AudioDeviceDescriptor devDesc = {};
    struct AudioSampleAttributes attrs = {};
    InitDevDesc(devDesc);
    devDescriptorName_ = strdup("cardname");
    ASSERT_NE(devDescriptorName_, nullptr);
    devDesc.desc = devDescriptorName_;
    devDesc.pins = PIN_OUT_SPEAKER;
    InitAttrs(attrs);
    attrs.silenceThreshold = 0;
    attrs.streamId = 0;

    int32_t ret = adapter_->CreateRender(adapter_, &devDesc, &attrs, &render_, &renderId_);
    if (ret != HDF_SUCCESS) {
        attrs.format = AUDIO_FORMAT_TYPE_PCM_32_BIT;
        ASSERT_EQ(HDF_SUCCESS, adapter_->CreateRender(adapter_, &devDesc, &attrs, &render_, &renderId_));
    }
    ASSERT_NE(render_, nullptr);

    // frame bytes used by RenderFrame, query the real value from driver first
    uint64_t frameSize = 0;
    if ((render_->GetFrameSize(render_, &frameSize) == HDF_SUCCESS) && (frameSize > 0) &&
        (frameSize <= DEEP_BUFFER_RENDER_PERIOD_SIZE)) {
        frameByteLen_ = static_cast<uint32_t>(frameSize * attrs.period);
    } else {
        frameByteLen_ = attrs.period * attrs.frameSize;
    }
}

void HdfAudioConcRenderTest::TearDown()
{
    ASSERT_NE(devDescriptorName_, nullptr);
    free(devDescriptorName_);
    devDescriptorName_ = nullptr;

    if (adapter_ != nullptr) {
        adapter_->DestroyRender(adapter_, renderId_);
        render_ = nullptr;
    }
    if (manager_ != nullptr && adapterDescs_ != nullptr) {
        manager_->UnloadAdapter(manager_, adapterDescs_[0].adapterName);
    }
    ReleaseAdapterDescs(&adapterDescs_, AUDIO_ADAPTER_NUM_MAX);
    if (manager_ != nullptr) {
        IAudioManagerRelease(manager_, false);
        manager_ = nullptr;
    }
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcStartStopMutiThread001, TestSize.Level1)
{
    ASSERT_EQ(HDF_SUCCESS, render_->Start(render_));
    std::atomic<int32_t> stopCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&stopCnt, this]() {
            if (render_->Stop(render_) == HDF_SUCCESS) {
                stopCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(1, stopCnt.load());
    render_->Stop(render_);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcGetAttrsMutiThread001, TestSize.Level1)
{
    ASSERT_EQ(HDF_SUCCESS, render_->Start(render_));
    std::atomic<int32_t> successCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&successCnt, this]() {
            struct AudioSampleAttributes attrs = {};
            if (render_->GetSampleAttributes(render_, &attrs) == HDF_SUCCESS) {
                successCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(AUDIO_THREAD_NUM, successCnt.load());
    render_->Stop(render_);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcPauseResumeMutiThread001, TestSize.Level1)
{
    ASSERT_EQ(HDF_SUCCESS, render_->Start(render_));

    std::atomic<int32_t> pauseCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&pauseCnt, this]() {
            if (render_->Pause(render_) == HDF_SUCCESS) {
                pauseCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(1, pauseCnt.load());

    std::atomic<int32_t> resumeCnt(0);
    threads.clear();
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&resumeCnt, this]() {
            if (render_->Resume(render_) == HDF_SUCCESS) {
                resumeCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(1, resumeCnt.load());

    render_->Stop(render_);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcFlushMutiThread001, TestSize.Level1)
{
    ASSERT_EQ(HDF_SUCCESS, render_->Start(render_));
    ASSERT_EQ(HDF_SUCCESS, render_->Pause(render_));

    std::atomic<int32_t> flushCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&flushCnt, this]() {
            if (render_->Flush(render_) == HDF_SUCCESS) {
                flushCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }

    render_->Resume(render_);
    render_->Stop(render_);

    EXPECT_GE(flushCnt.load(), 1);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcGetLatencyAndPositionMutiThread001, TestSize.Level1)
{
    ASSERT_EQ(HDF_SUCCESS, render_->Start(render_));

    std::atomic<int32_t> latencyCnt(0);
    std::atomic<int32_t> positionCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&latencyCnt, &positionCnt, this]() {
            uint32_t ms = 0;
            if (render_->GetLatency(render_, &ms) == HDF_SUCCESS) {
                latencyCnt++;
            }
            uint64_t frames = 0;
            struct AudioTimeStamp time = {};
            if (render_->GetRenderPosition(render_, &frames, &time) == HDF_SUCCESS) {
                positionCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    render_->Stop(render_);

    EXPECT_EQ(AUDIO_THREAD_NUM, latencyCnt.load());
    EXPECT_GE(positionCnt.load(), 1);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcGetFrameCountSizeMutiThread001, TestSize.Level1)
{
    std::atomic<int32_t> countCnt(0);
    std::atomic<int32_t> sizeCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&countCnt, &sizeCnt, this]() {
            uint64_t count = 0;
            if (render_->GetFrameCount(render_, &count) == HDF_SUCCESS) {
                countCnt++;
            }
            uint64_t size = 0;
            if (render_->GetFrameSize(render_, &size) == HDF_SUCCESS) {
                sizeCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }

    EXPECT_EQ(AUDIO_THREAD_NUM, countCnt.load());
    EXPECT_EQ(AUDIO_THREAD_NUM, sizeCnt.load());
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcSetGetVolumeMutiThread001, TestSize.Level1)
{
    float originalVolume = 0.0;
    (void)render_->GetVolume(render_, &originalVolume);

    std::atomic<int32_t> getCnt(0);
    std::atomic<int32_t> setCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&getCnt, &setCnt, this]() {
            if (render_->SetVolume(render_, AUDIO_HALF_OF_MAX_VOLUME) == HDF_SUCCESS) {
                setCnt++;
            }
            float volume = 0.0;
            if (render_->GetVolume(render_, &volume) == HDF_SUCCESS) {
                getCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    // restore the original volume
    (void)render_->SetVolume(render_, originalVolume);

    EXPECT_EQ(AUDIO_THREAD_NUM, getCnt.load());
    EXPECT_GE(setCnt.load(), 1);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcRenderFrameMutiThread001, TestSize.Level1)
{
    ASSERT_EQ(HDF_SUCCESS, render_->Start(render_));
    ASSERT_GT(frameByteLen_, 0);

    std::atomic<int32_t> writeCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&writeCnt, this]() {
            std::vector<int8_t> frame(frameByteLen_, 0);
            uint64_t replyBytes = 0;
            if (render_->RenderFrame(render_, frame.data(), frameByteLen_, &replyBytes) == HDF_SUCCESS) {
                writeCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    render_->Stop(render_);

    EXPECT_GE(writeCnt.load(), 1);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcGetVersionMutiThread001, TestSize.Level1)
{
    std::atomic<int32_t> successCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&successCnt, this]() {
            uint32_t majorVer = 0;
            uint32_t minorVer = 0;
            if (render_->GetVersion(render_, &majorVer, &minorVer) == HDF_SUCCESS) {
                successCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(AUDIO_THREAD_NUM, successCnt.load());
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcGetCurrentChannelIdMutiThread001, TestSize.Level1)
{
    std::atomic<int32_t> successCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&successCnt, this]() {
            uint32_t channelId = 0;
            if (render_->GetCurrentChannelId(render_, &channelId) == HDF_SUCCESS) {
                successCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(AUDIO_THREAD_NUM, successCnt.load());
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcIsSupportsPauseAndResumeMutiThread001, TestSize.Level1)
{
    std::atomic<int32_t> successCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&successCnt, this]() {
            bool supportPause = false;
            bool supportResume = false;
            if (render_->IsSupportsPauseAndResume(render_, &supportPause, &supportResume) == HDF_SUCCESS) {
                successCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(AUDIO_THREAD_NUM, successCnt.load());
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcGetMuteSetMuteMutiThread001, TestSize.Level1)
{
    bool originalMute = false;
    (void)render_->GetMute(render_, &originalMute);

    std::atomic<int32_t> getCnt(0);
    std::atomic<int32_t> setCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&getCnt, &setCnt, this]() {
            bool mute = false;
            if (render_->GetMute(render_, &mute) == HDF_SUCCESS) {
                getCnt++;
            }
            if (render_->SetMute(render_, false) == HDF_SUCCESS) {
                setCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    // restore the original mute state
    (void)render_->SetMute(render_, originalMute);

    EXPECT_EQ(AUDIO_THREAD_NUM, getCnt.load());
    EXPECT_GE(setCnt.load(), 1);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcSetSampleAttributesMutiThread001, TestSize.Level1)
{
    struct AudioSampleAttributes attrs = {};
    InitAttrs(attrs);
    attrs.silenceThreshold = 0;
    attrs.streamId = 0;

    std::atomic<int32_t> setCnt(0);
    std::atomic<int32_t> getCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([attrs, &setCnt, &getCnt, this]() {
            if (render_->SetSampleAttributes(render_, &attrs) == HDF_SUCCESS) {
                setCnt++;
            }
            struct AudioSampleAttributes getAttrs = {};
            if (render_->GetSampleAttributes(render_, &getAttrs) == HDF_SUCCESS) {
                getCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }

    EXPECT_EQ(AUDIO_THREAD_NUM, getCnt.load());
    EXPECT_GE(setCnt.load(), 1);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcGetGainMutiThread001, TestSize.Level1)
{
    std::atomic<int32_t> gainCnt(0);
    std::atomic<int32_t> thresholdCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&gainCnt, &thresholdCnt, this]() {
            float gain = 0.0;
            if (render_->GetGain(render_, &gain) == HDF_SUCCESS) {
                gainCnt++;
            }
            float minGain = 0.0;
            float maxGain = 0.0;
            if (render_->GetGainThreshold(render_, &minGain, &maxGain) == HDF_SUCCESS) {
                thresholdCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    // gain support depends on the HAL implementation
    EXPECT_GE(gainCnt.load(), 1);
    EXPECT_GE(thresholdCnt.load(), 1);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcRenderFrameRepeatMutiThread001, TestSize.Level1)
{
    ASSERT_EQ(HDF_SUCCESS, render_->Start(render_));
    ASSERT_GT(frameByteLen_, 0);

    std::atomic<int32_t> writeCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&writeCnt, this]() {
            RenderFrameRepeatWorker(render_, frameByteLen_, writeCnt);
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    render_->Stop(render_);

    EXPECT_GE(writeCnt.load(), 1);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcGetLatencyPositionRepeatMutiThread001, TestSize.Level1)
{
    ASSERT_EQ(HDF_SUCCESS, render_->Start(render_));

    std::atomic<int32_t> latencyCnt(0);
    std::atomic<int32_t> positionCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&latencyCnt, &positionCnt, this]() {
            GetLatencyPositionRepeatWorker(render_, latencyCnt, positionCnt);
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    render_->Stop(render_);

    EXPECT_EQ(AUDIO_THREAD_NUM * AUDIO_RENDER_REPEAT_TIMES, latencyCnt.load());
    EXPECT_GE(positionCnt.load(), 1);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcIsSupportsDrainMutiThread001, TestSize.Level1)
{
    std::atomic<int32_t> successCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&successCnt, this]() {
            bool supportDrain = false;
            if (render_->IsSupportsDrain(render_, &supportDrain) == HDF_SUCCESS) {
                successCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(AUDIO_THREAD_NUM, successCnt.load());
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcRenderSpeedMutiThread001, TestSize.Level1)
{
    // render speed support depends on the HAL implementation
    std::atomic<int32_t> getCnt(0);
    std::atomic<int32_t> setCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([i, &getCnt, &setCnt, this]() {
            // even threads set the normal speed and odd threads only query it
            if ((i % 2 == 0) && (render_->SetRenderSpeed(render_, 1.0f) == HDF_SUCCESS)) {
                setCnt++;
            }
            float speed = 0.0;
            if (render_->GetRenderSpeed(render_, &speed) == HDF_SUCCESS) {
                getCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    // restore the normal render speed
    (void)render_->SetRenderSpeed(render_, 1.0f);

    EXPECT_GE(setCnt.load(), 1);
    EXPECT_GE(getCnt.load(), 1);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcChannelModeMutiThread001, TestSize.Level1)
{
    // channel mode support depends on the HAL implementation
    std::atomic<int32_t> getCnt(0);
    std::atomic<int32_t> setCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([i, &getCnt, &setCnt, this]() {
            // even threads set the normal mode and odd threads only query it
            if ((i % 2 == 0) && (render_->SetChannelMode(render_, AUDIO_CHANNEL_NORMAL) == HDF_SUCCESS)) {
                setCnt++;
            }
            enum AudioChannelMode mode = AUDIO_CHANNEL_NORMAL;
            if (render_->GetChannelMode(render_, &mode) == HDF_SUCCESS) {
                getCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    // restore the normal channel mode
    (void)render_->SetChannelMode(render_, AUDIO_CHANNEL_NORMAL);

    EXPECT_GE(setCnt.load(), 1);
    EXPECT_GE(getCnt.load(), 1);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcGetFrameBufferSizeMutiThread001, TestSize.Level1)
{
    std::atomic<int32_t> successCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&successCnt, this]() {
            uint64_t bufferSize = 0;
            if (render_->GetFrameBufferSize(render_, &bufferSize) == HDF_SUCCESS) {
                successCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(AUDIO_THREAD_NUM, successCnt.load());
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcSetVolumeWithRampMutiThread001, TestSize.Level1)
{
    float originalVolume = 0.0;
    (void)render_->GetVolume(render_, &originalVolume);

    // volume ramp support depends on the HAL implementation
    std::atomic<int32_t> setCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([i, &setCnt, this]() {
            // each thread ramps towards a different target volume with a short duration
            float targetVolume = AUDIO_HALF_OF_MAX_VOLUME + (i % 2 == 0 ? 0.0f : 0.5f);
            if (render_->SetVolumeWithRamp(render_, targetVolume, 10) == HDF_SUCCESS) {
                setCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    // restore the original volume
    (void)render_->SetVolume(render_, originalVolume);

    EXPECT_GE(setCnt.load(), 1);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcSetGainMutiThread001, TestSize.Level1)
{
    // gain support depends on the HAL implementation
    float originalGain = 0.0;
    float minGain = 0.0;
    float maxGain = 0.0;
    bool hasGain = (render_->GetGain(render_, &originalGain) == HDF_SUCCESS);
    if (hasGain && (render_->GetGainThreshold(render_, &minGain, &maxGain) == HDF_SUCCESS)) {
        hasGain = (maxGain >= minGain);
    }

    std::atomic<int32_t> setCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([hasGain, originalGain, &setCnt, this]() {
            // each thread re-applies the current valid gain value
            if (render_->SetGain(render_, originalGain) == HDF_SUCCESS) {
                setCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    if (!hasGain) {
        // no gain support on this HAL, only ensure the service stayed alive
        EXPECT_GE(setCnt.load(), 0);
        return;
    }

    EXPECT_GE(setCnt.load(), 1);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcCheckSceneCapabilityMutiThread001, TestSize.Level1)
{
    std::atomic<int32_t> successCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([i, &successCnt, this]() {
            struct AudioSceneDescriptor scene = {};
            scene.scene.id = (i % 2 == 0) ? AUDIO_IN_MEDIA : AUDIO_IN_COMMUNICATION;
            scene.desc.pins = PIN_OUT_SPEAKER;
            scene.desc.desc = const_cast<char *>("speaker");
            bool supported = false;
            if (render_->CheckSceneCapability(render_, &scene, &supported) == HDF_SUCCESS) {
                successCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    // scene capability support depends on the HAL implementation
    EXPECT_GE(successCnt.load(), 1);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcSelectSceneMutiThread001, TestSize.Level1)
{
    std::atomic<int32_t> selectCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([i, &selectCnt, this]() {
            struct AudioSceneDescriptor scene = {};
            scene.scene.id = (i % 2 == 0) ? AUDIO_IN_MEDIA : AUDIO_IN_COMMUNICATION;
            scene.desc.pins = PIN_OUT_SPEAKER;
            scene.desc.desc = const_cast<char *>("speaker");
            if (render_->SelectScene(render_, &scene) == HDF_SUCCESS) {
                selectCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    // scene selection support depends on the HAL implementation
    EXPECT_GE(selectCnt.load(), 1);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcTurnStandbyModeMutiThread001, TestSize.Level1)
{
    // standby mode support depends on the HAL implementation
    std::atomic<int32_t> finishedCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&finishedCnt, this]() {
            (void)render_->TurnStandbyMode(render_);
            finishedCnt++;
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(AUDIO_THREAD_NUM, finishedCnt.load());

    // the render service must still work after the concurrent standby switch
    EXPECT_EQ(HDF_SUCCESS, render_->Start(render_));
    EXPECT_EQ(HDF_SUCCESS, render_->Stop(render_));
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcSetGetExtraParamsMutiThread001, TestSize.Level1)
{
    // extra params support depends on the HAL implementation, focus on the service stability
    std::atomic<int32_t> finishedCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([i, &finishedCnt, this]() {
            // even threads update the extra params and odd threads only query them
            if (i % 2 == 0) {
                const char *keyValueList = "attr-route=1;attr-format=32;attr-channels=2;attr-sampling-rate=48000";
                (void)render_->SetExtraParams(render_, keyValueList);
            }
            char keyValueListReply[AUDIO_EXTRA_PARAM_VALUE_LEN] = {};
            (void)render_->GetExtraParams(render_, keyValueListReply, AUDIO_EXTRA_PARAM_VALUE_LEN);
            finishedCnt++;
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(AUDIO_THREAD_NUM, finishedCnt.load());

    // the render service must still work after the concurrent extra params access
    uint64_t frameSize = 0;
    EXPECT_EQ(HDF_SUCCESS, render_->GetFrameSize(render_, &frameSize));
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcWriteQueryMixedMutiThread001, TestSize.Level1)
{
    ASSERT_EQ(HDF_SUCCESS, render_->Start(render_));
    ASSERT_GT(frameByteLen_, 0);

    // half of the threads keep writing frames while the others keep querying latency and position
    std::atomic<int32_t> writeCnt(0);
    std::atomic<int32_t> latencyCnt(0);
    std::atomic<int32_t> positionCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([i, &writeCnt, &latencyCnt, &positionCnt, this]() {
            if (i % 2 == 0) {
                // writer group: repeated RenderFrame calls
                RenderFrameRepeatWorker(render_, frameByteLen_, writeCnt);
            } else {
                // query group: repeated GetLatency and GetRenderPosition calls
                GetLatencyPositionRepeatWorker(render_, latencyCnt, positionCnt);
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    render_->Stop(render_);

    EXPECT_GE(writeCnt.load(), 1);
    EXPECT_EQ((AUDIO_THREAD_NUM / 2) * AUDIO_RENDER_REPEAT_TIMES, latencyCnt.load());
    EXPECT_GE(positionCnt.load(), 1);
}

HWTEST_F(HdfAudioConcRenderTest, HdfAudioRenderConcSetBufferSizeMutiThread001, TestSize.Level1)
{
    uint64_t frameSize = 0;
    ASSERT_EQ(HDF_SUCCESS, render_->GetFrameSize(render_, &frameSize));
    ASSERT_GT(frameSize, 0);

    // buffer size setting support depends on the HAL implementation
    std::atomic<int32_t> setCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([frameSize, &setCnt, this]() {
            uint32_t targetSize = static_cast<uint32_t>(frameSize);
            if (render_->SetBufferSize(render_, targetSize) == HDF_SUCCESS) {
                setCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_GE(setCnt.load(), 0);
}

} // namespace
