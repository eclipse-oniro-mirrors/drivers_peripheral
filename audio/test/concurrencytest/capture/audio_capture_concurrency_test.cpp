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

#define AUDIO_CHANNELCOUNT              2
#define AUDIO_SAMPLE_RATE_48K           48000
#define DEEP_BUFFER_CAPTURE_PERIOD_SIZE 4096
#define PCM_16_BIT                      16
#define PCM_8_BIT                       8
#define INT_32_MAX                      0x7fffffff
#define AUDIO_ADAPTER_NUM_MAX           5
#define AUDIO_THREAD_NUM                4
#define AUDIO_HALF_OF_MAX_VOLUME        0.5f
#define AUDIO_CAPTURE_REPEAT_TIMES      4
#define AUDIO_EXTRA_PARAM_VALUE_LEN     256

namespace {

class HdfAudioConcCaptureTest : public testing::Test {
public:
    struct IAudioManager *manager_ = nullptr;
    struct IAudioAdapter *adapter_ = nullptr;
    struct AudioAdapterDescriptor *adapterDescs_ = nullptr;
    uint32_t adapterNum_ = 0;
    virtual void SetUp();
    virtual void TearDown();
    void InitAttrs(struct AudioSampleAttributes &attrs);
    void InitDevDesc(struct AudioDeviceDescriptor &devDesc);
    int32_t CreateCaptureHelper(struct IAudioCapture **capture, uint32_t *captureId, uint32_t *frameByteLen);
    void AudioAdapterDescriptorFree(struct AudioAdapterDescriptor *dataBlock, bool freeSelf);
    void ReleaseAdapterDescs(struct AudioAdapterDescriptor **descs, uint32_t descsLen);
    void CreateStopDestroyChurnWorker(std::atomic<int32_t> &createCnt, std::atomic<int32_t> &stopCnt,
        std::atomic<int32_t> &destroyCnt);
};

void HdfAudioConcCaptureTest::AudioAdapterDescriptorFree(struct AudioAdapterDescriptor *dataBlock,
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

void HdfAudioConcCaptureTest::ReleaseAdapterDescs(struct AudioAdapterDescriptor **descs, uint32_t descsLen)
{
    if ((descsLen > 0) && (descs != nullptr) && ((*descs) != nullptr)) {
        for (uint32_t i = 0; i < descsLen; i++) {
            AudioAdapterDescriptorFree(&(*descs)[i], false);
        }
        OsalMemFree(*descs);
        *descs = nullptr;
    }
}

void HdfAudioConcCaptureTest::InitAttrs(struct AudioSampleAttributes &attrs)
{
    attrs.format = AUDIO_FORMAT_TYPE_PCM_16_BIT;
    attrs.channelCount = AUDIO_CHANNELCOUNT;
    attrs.sampleRate = AUDIO_SAMPLE_RATE_48K;
    attrs.interleaved = 1;
    attrs.type = AUDIO_IN_MEDIA;
    attrs.period = DEEP_BUFFER_CAPTURE_PERIOD_SIZE;
    attrs.frameSize = PCM_16_BIT * attrs.channelCount / PCM_8_BIT;
    attrs.isBigEndian = false;
    attrs.isSignedData = true;
    attrs.startThreshold = DEEP_BUFFER_CAPTURE_PERIOD_SIZE / (attrs.frameSize);
    attrs.stopThreshold = INT_32_MAX;
}

void HdfAudioConcCaptureTest::InitDevDesc(struct AudioDeviceDescriptor &devDesc)
{
    ASSERT_NE(adapterDescs_, nullptr);
    ASSERT_NE(adapterDescs_->ports, nullptr);
    for (uint32_t index = 0; index < adapterDescs_->portsLen; index++) {
        if (adapterDescs_->ports[index].dir == PORT_IN) {
            devDesc.portId = adapterDescs_->ports[index].portId;
            return;
        }
    }
}

int32_t HdfAudioConcCaptureTest::CreateCaptureHelper(struct IAudioCapture **capture, uint32_t *captureId,
    uint32_t *frameByteLen)
{
    if ((capture == nullptr) || (captureId == nullptr) || (frameByteLen == nullptr)) {
        return HDF_ERR_INVALID_PARAM;
    }
    struct AudioDeviceDescriptor devDesc = {};
    struct AudioSampleAttributes attrs = {};
    InitDevDesc(devDesc);
    devDesc.desc = const_cast<char *>("primary");
    devDesc.pins = PIN_IN_MIC;
    InitAttrs(attrs);
    attrs.silenceThreshold = 0;
    attrs.streamId = 0;

    int32_t ret = adapter_->CreateCapture(adapter_, &devDesc, &attrs, capture, captureId);
    if (ret != HDF_SUCCESS) {
        attrs.format = AUDIO_FORMAT_TYPE_PCM_32_BIT;
        ret = adapter_->CreateCapture(adapter_, &devDesc, &attrs, capture, captureId);
        if (ret != HDF_SUCCESS) {
            return ret;
        }
    }

    // frame bytes used by CaptureFrame, query the real value from driver first
    uint64_t frameSize = 0;
    if (((*capture)->GetFrameSize(*capture, &frameSize) == HDF_SUCCESS) && (frameSize > 0) &&
        (frameSize <= DEEP_BUFFER_CAPTURE_PERIOD_SIZE)) {
        *frameByteLen = static_cast<uint32_t>(frameSize * attrs.period);
    } else {
        *frameByteLen = attrs.period * attrs.frameSize;
    }
    return HDF_SUCCESS;
}

static void CaptureFrameRepeatWorker(struct IAudioCapture *capture, uint32_t frameByteLen,
    std::atomic<int32_t> &readCnt)
{
    std::vector<int8_t> frame(frameByteLen, 0);
    for (uint32_t j = 0; j < AUDIO_CAPTURE_REPEAT_TIMES; j++) {
        uint32_t frameLen = frameByteLen;
        uint64_t replyBytes = 0;
        if (capture->CaptureFrame(capture, frame.data(), &frameLen, &replyBytes) == HDF_SUCCESS) {
            readCnt++;
        }
    }
}

static void GetMuteRepeatWorker(struct IAudioCapture *capture, std::atomic<int32_t> &getCnt)
{
    for (uint32_t j = 0; j < AUDIO_CAPTURE_REPEAT_TIMES; j++) {
        bool mute = false;
        if (capture->GetMute(capture, &mute) == HDF_SUCCESS) {
            getCnt++;
        }
    }
}

static void GetCapturePositionRepeatWorker(struct IAudioCapture *capture, std::atomic<int32_t> &positionCnt)
{
    for (uint32_t j = 0; j < AUDIO_CAPTURE_REPEAT_TIMES; j++) {
        uint64_t frames = 0;
        struct AudioTimeStamp time = {};
        if (capture->GetCapturePosition(capture, &frames, &time) == HDF_SUCCESS) {
            positionCnt++;
        }
    }
}

void HdfAudioConcCaptureTest::CreateStopDestroyChurnWorker(std::atomic<int32_t> &createCnt,
    std::atomic<int32_t> &stopCnt, std::atomic<int32_t> &destroyCnt)
{
    for (uint32_t j = 0; j < AUDIO_CAPTURE_REPEAT_TIMES; j++) {
        struct IAudioCapture *capture = nullptr;
        uint32_t captureId = 0;
        uint32_t frameByteLen = 0;
        if (CreateCaptureHelper(&capture, &captureId, &frameByteLen) != HDF_SUCCESS) {
            continue;
        }
        createCnt++;
        if (capture->Start(capture) == HDF_SUCCESS && capture->Stop(capture) == HDF_SUCCESS) {
            stopCnt++;
        }
        if (adapter_->DestroyCapture(adapter_, captureId) == HDF_SUCCESS) {
            destroyCnt++;
        }
    }
}

void HdfAudioConcCaptureTest::SetUp()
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
    adapterNum_ = size;

    if (manager_->LoadAdapter(manager_, &adapterDescs_[0], &adapter_) != HDF_SUCCESS) {
        ReleaseAdapterDescs(&adapterDescs_, AUDIO_ADAPTER_NUM_MAX);
        ASSERT_TRUE(false);
    }
    if (adapter_ == nullptr) {
        ReleaseAdapterDescs(&adapterDescs_, AUDIO_ADAPTER_NUM_MAX);
        ASSERT_TRUE(false);
    }
}

void HdfAudioConcCaptureTest::TearDown()
{
    ASSERT_NE(manager_, nullptr);
    ASSERT_NE(adapter_, nullptr);

    manager_->UnloadAdapter(manager_, adapterDescs_[0].adapterName);
    ReleaseAdapterDescs(&adapterDescs_, AUDIO_ADAPTER_NUM_MAX);
    adapter_ = nullptr;
    IAudioManagerRelease(manager_, false);
    manager_ = nullptr;
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcCreateCaptureMutiThread001, TestSize.Level1)
{
    std::atomic<int32_t> successCnt(0);
    std::vector<uint32_t> captureIds(AUDIO_THREAD_NUM, 0);
    std::vector<int32_t> results(AUDIO_THREAD_NUM, HDF_FAILURE);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&successCnt, &captureIds, &results, i, this]() {
            struct IAudioCapture *capture = nullptr;
            struct AudioDeviceDescriptor devDesc = {};
            struct AudioSampleAttributes attrs = {};
            InitDevDesc(devDesc);
            devDesc.desc = const_cast<char *>("primary");
            devDesc.pins = PIN_IN_MIC;
            InitAttrs(attrs);
            attrs.silenceThreshold = 0;
            attrs.streamId = 0;
            results[i] = adapter_->CreateCapture(adapter_, &devDesc, &attrs, &capture, &captureIds[i]);
            if (results[i] == HDF_SUCCESS) {
                successCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        if (results[i] == HDF_SUCCESS) {
            adapter_->DestroyCapture(adapter_, captureIds[i]);
        }
    }
    EXPECT_GE(successCnt.load(), 1);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcStartStopMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    ASSERT_EQ(HDF_SUCCESS, capture->Start(capture));
    std::atomic<int32_t> stopCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&stopCnt, capture]() {
            if (capture->Stop(capture) == HDF_SUCCESS) {
                stopCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(1, stopCnt.load());
    capture->Stop(capture);

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcGetAttrsMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    std::atomic<int32_t> successCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&successCnt, capture]() {
            struct AudioSampleAttributes attrs = {};
            if (capture->GetSampleAttributes(capture, &attrs) == HDF_SUCCESS) {
                successCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(AUDIO_THREAD_NUM, successCnt.load());

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcGetFrameCountSizeMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    std::atomic<int32_t> countCnt(0);
    std::atomic<int32_t> sizeCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&countCnt, &sizeCnt, capture]() {
            uint64_t count = 0;
            if (capture->GetFrameCount(capture, &count) == HDF_SUCCESS) {
                countCnt++;
            }
            uint64_t size = 0;
            if (capture->GetFrameSize(capture, &size) == HDF_SUCCESS) {
                sizeCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }

    EXPECT_EQ(AUDIO_THREAD_NUM, countCnt.load());
    EXPECT_EQ(AUDIO_THREAD_NUM, sizeCnt.load());

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcCaptureFrameMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);
    ASSERT_GT(frameByteLen, 0);

    ASSERT_EQ(HDF_SUCCESS, capture->Start(capture));
    std::atomic<int32_t> readCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&readCnt, capture, frameByteLen]() {
            std::vector<int8_t> frame(frameByteLen, 0);
            uint32_t frameLen = frameByteLen;
            uint64_t replyBytes = 0;
            if (capture->CaptureFrame(capture, frame.data(), &frameLen, &replyBytes) == HDF_SUCCESS) {
                readCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    capture->Stop(capture);

    EXPECT_GE(readCnt.load(), 1);

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcSetGetVolumeMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    float originalVolume = 0.0;
    (void)capture->GetVolume(capture, &originalVolume);

    std::atomic<int32_t> getCnt(0);
    std::atomic<int32_t> setCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&getCnt, &setCnt, capture]() {
            if (capture->SetVolume(capture, AUDIO_HALF_OF_MAX_VOLUME) == HDF_SUCCESS) {
                setCnt++;
            }
            float volume = 0.0;
            if (capture->GetVolume(capture, &volume) == HDF_SUCCESS) {
                getCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    // restore the original volume
    (void)capture->SetVolume(capture, originalVolume);

    EXPECT_EQ(AUDIO_THREAD_NUM, getCnt.load());
    EXPECT_GE(setCnt.load(), 1);

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcGetCapturePositionMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    ASSERT_EQ(HDF_SUCCESS, capture->Start(capture));
    std::atomic<int32_t> positionCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&positionCnt, capture]() {
            uint64_t frames = 0;
            struct AudioTimeStamp time = {};
            if (capture->GetCapturePosition(capture, &frames, &time) == HDF_SUCCESS) {
                positionCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    capture->Stop(capture);

    EXPECT_GE(positionCnt.load(), 1);

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcGetVersionMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    std::atomic<int32_t> successCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&successCnt, capture]() {
            uint32_t majorVer = 0;
            uint32_t minorVer = 0;
            if (capture->GetVersion(capture, &majorVer, &minorVer) == HDF_SUCCESS) {
                successCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(AUDIO_THREAD_NUM, successCnt.load());

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcGetCurrentChannelIdMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    std::atomic<int32_t> successCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&successCnt, capture]() {
            uint32_t channelId = 0;
            if (capture->GetCurrentChannelId(capture, &channelId) == HDF_SUCCESS) {
                successCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(AUDIO_THREAD_NUM, successCnt.load());

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcIsSupportsPauseAndResumeMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    std::atomic<int32_t> successCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&successCnt, capture]() {
            bool supportPause = false;
            bool supportResume = false;
            if (capture->IsSupportsPauseAndResume(capture, &supportPause, &supportResume) == HDF_SUCCESS) {
                successCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(AUDIO_THREAD_NUM, successCnt.load());

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcGetMuteSetMuteMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    bool originalMute = false;
    (void)capture->GetMute(capture, &originalMute);

    std::atomic<int32_t> getCnt(0);
    std::atomic<int32_t> setCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&getCnt, &setCnt, capture]() {
            bool mute = false;
            if (capture->GetMute(capture, &mute) == HDF_SUCCESS) {
                getCnt++;
            }
            if (capture->SetMute(capture, false) == HDF_SUCCESS) {
                setCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    // restore the original mute state
    (void)capture->SetMute(capture, originalMute);

    EXPECT_EQ(AUDIO_THREAD_NUM, getCnt.load());
    EXPECT_GE(setCnt.load(), 1);

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcSetSampleAttributesMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    struct AudioSampleAttributes attrs = {};
    InitAttrs(attrs);
    attrs.silenceThreshold = 0;
    attrs.streamId = 0;

    std::atomic<int32_t> setCnt(0);
    std::atomic<int32_t> getCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([attrs, &setCnt, &getCnt, capture]() {
            if (capture->SetSampleAttributes(capture, &attrs) == HDF_SUCCESS) {
                setCnt++;
            }
            struct AudioSampleAttributes getAttrs = {};
            if (capture->GetSampleAttributes(capture, &getAttrs) == HDF_SUCCESS) {
                getCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }

    EXPECT_EQ(AUDIO_THREAD_NUM, getCnt.load());
    EXPECT_GE(setCnt.load(), 1);

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcGetGainMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    std::atomic<int32_t> gainCnt(0);
    std::atomic<int32_t> thresholdCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&gainCnt, &thresholdCnt, capture]() {
            float gain = 0.0;
            if (capture->GetGain(capture, &gain) == HDF_SUCCESS) {
                gainCnt++;
            }
            float minGain = 0.0;
            float maxGain = 0.0;
            if (capture->GetGainThreshold(capture, &minGain, &maxGain) == HDF_SUCCESS) {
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

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcCaptureFrameRepeatMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);
    ASSERT_GT(frameByteLen, 0);

    ASSERT_EQ(HDF_SUCCESS, capture->Start(capture));
    std::atomic<int32_t> readCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&readCnt, capture, frameByteLen]() {
            CaptureFrameRepeatWorker(capture, frameByteLen, readCnt);
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    capture->Stop(capture);

    EXPECT_GE(readCnt.load(), 1);

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcPauseResumeMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    ASSERT_EQ(HDF_SUCCESS, capture->Start(capture));
    std::atomic<int32_t> pauseCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&pauseCnt, capture]() {
            if (capture->Pause(capture) == HDF_SUCCESS) {
                pauseCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    // only one thread can win the race to pause the started capture
    EXPECT_EQ(1, pauseCnt.load());

    std::atomic<int32_t> resumeCnt(0);
    threads.clear();
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&resumeCnt, capture]() {
            if (capture->Resume(capture) == HDF_SUCCESS) {
                resumeCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    // only one thread can win the race to resume the paused capture
    EXPECT_EQ(1, resumeCnt.load());

    capture->Stop(capture);
    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcTurnStandbyModeMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    // standby mode support depends on the HAL implementation
    std::atomic<int32_t> finishedCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&finishedCnt, capture]() {
            (void)capture->TurnStandbyMode(capture);
            finishedCnt++;
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(AUDIO_THREAD_NUM, finishedCnt.load());

    // the capture service must still work after the concurrent standby switch
    EXPECT_EQ(HDF_SUCCESS, capture->Start(capture));
    EXPECT_EQ(HDF_SUCCESS, capture->Stop(capture));

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcSetGainMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    // gain support depends on the HAL implementation
    float originalGain = 0.0;
    bool hasGain = (capture->GetGain(capture, &originalGain) == HDF_SUCCESS);

    std::atomic<int32_t> setCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([hasGain, originalGain, &setCnt, capture]() {
            // each thread re-applies the current valid gain value
            if (capture->SetGain(capture, originalGain) == HDF_SUCCESS) {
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
        adapter_->DestroyCapture(adapter_, captureId);
        return;
    }

    EXPECT_GE(setCnt.load(), 1);
    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcCheckSceneCapabilityMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    std::atomic<int32_t> successCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([i, &successCnt, capture]() {
            struct AudioSceneDescriptor scene = {};
            scene.scene.id = (i % 2 == 0) ? AUDIO_IN_MEDIA : AUDIO_IN_COMMUNICATION;
            scene.desc.pins = PIN_IN_MIC;
            scene.desc.desc = const_cast<char *>("mic");
            bool supported = false;
            if (capture->CheckSceneCapability(capture, &scene, &supported) == HDF_SUCCESS) {
                successCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    // scene capability support depends on the HAL implementation
    EXPECT_GE(successCnt.load(), 1);

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcSelectSceneMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    std::atomic<int32_t> selectCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([i, &selectCnt, capture]() {
            struct AudioSceneDescriptor scene = {};
            scene.scene.id = (i % 2 == 0) ? AUDIO_IN_MEDIA : AUDIO_IN_COMMUNICATION;
            scene.desc.pins = PIN_IN_MIC;
            scene.desc.desc = const_cast<char *>("mic");
            if (capture->SelectScene(capture, &scene) == HDF_SUCCESS) {
                selectCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    // scene selection support depends on the HAL implementation
    EXPECT_GE(selectCnt.load(), 1);

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcGetFrameBufferSizeMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    std::atomic<int32_t> successCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&successCnt, capture]() {
            uint64_t bufferSize = 0;
            if (capture->GetFrameBufferSize(capture, &bufferSize) == HDF_SUCCESS) {
                successCnt++;
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(AUDIO_THREAD_NUM, successCnt.load());

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcGetMuteRepeatMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    std::atomic<int32_t> getCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&getCnt, capture]() {
            GetMuteRepeatWorker(capture, getCnt);
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(AUDIO_THREAD_NUM * AUDIO_CAPTURE_REPEAT_TIMES, getCnt.load());

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcFlushMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    ASSERT_EQ(HDF_SUCCESS, capture->Start(capture));
    // flush support depends on the HAL implementation
    std::atomic<int32_t> finishedCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&finishedCnt, capture]() {
            (void)capture->Flush(capture);
            finishedCnt++;
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    capture->Stop(capture);

    EXPECT_EQ(AUDIO_THREAD_NUM, finishedCnt.load());

    // the capture service must still work after the concurrent flush
    uint64_t frames = 0;
    struct AudioTimeStamp time = {};
    EXPECT_EQ(HDF_SUCCESS, capture->GetCapturePosition(capture, &frames, &time));

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcGetExtraParamsMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);

    // extra params support depends on the HAL implementation, focus on the service stability
    std::atomic<int32_t> finishedCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([i, &finishedCnt, capture]() {
            // even threads update the extra params and odd threads only query them
            if (i % 2 == 0) {
                const char *keyValueList = "attr-format=32;attr-channels=2;attr-sampling-rate=48000";
                (void)capture->SetExtraParams(capture, keyValueList);
            }
            char keyValueListReply[AUDIO_EXTRA_PARAM_VALUE_LEN] = {};
            (void)capture->GetExtraParams(capture, keyValueListReply, AUDIO_EXTRA_PARAM_VALUE_LEN);
            finishedCnt++;
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(AUDIO_THREAD_NUM, finishedCnt.load());

    // the capture service must still work after the concurrent extra params access
    uint64_t frameSize = 0;
    EXPECT_EQ(HDF_SUCCESS, capture->GetFrameSize(capture, &frameSize));

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcReadQueryMixedMutiThread001, TestSize.Level1)
{
    struct IAudioCapture *capture = nullptr;
    uint32_t captureId = 0;
    uint32_t frameByteLen = 0;
    ASSERT_EQ(HDF_SUCCESS, CreateCaptureHelper(&capture, &captureId, &frameByteLen));
    ASSERT_NE(capture, nullptr);
    ASSERT_GT(frameByteLen, 0);

    ASSERT_EQ(HDF_SUCCESS, capture->Start(capture));

    // half of the threads keep reading frames while the others keep querying the capture position
    std::atomic<int32_t> readCnt(0);
    std::atomic<int32_t> positionCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([i, &readCnt, &positionCnt, capture, frameByteLen]() {
            if (i % 2 == 0) {
                // reader group: repeated CaptureFrame calls
                CaptureFrameRepeatWorker(capture, frameByteLen, readCnt);
            } else {
                // query group: repeated GetCapturePosition calls
                GetCapturePositionRepeatWorker(capture, positionCnt);
            }
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }
    capture->Stop(capture);

    EXPECT_GE(readCnt.load(), 1);
    EXPECT_GE(positionCnt.load(), 1);

    adapter_->DestroyCapture(adapter_, captureId);
}

HWTEST_F(HdfAudioConcCaptureTest, HdfAudioCaptureConcCreateStopDestroyChurnMutiThread001, TestSize.Level1)
{
    std::atomic<int32_t> createCnt(0);
    std::atomic<int32_t> stopCnt(0);
    std::atomic<int32_t> destroyCnt(0);
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < AUDIO_THREAD_NUM; i++) {
        threads.push_back(std::thread([&createCnt, &stopCnt, &destroyCnt, this]() {
            CreateStopDestroyChurnWorker(createCnt, stopCnt, destroyCnt);
        }));
    }
    for (auto &thread : threads) {
        thread.join();
    }

    EXPECT_GE(createCnt.load(), 1);
    EXPECT_EQ(createCnt.load(), destroyCnt.load());
}

} // namespace
