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

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include "audio_ddk_service.h"
#include "audio_linux_adapter.h"
#include "ipc_skeleton.h"
#include "usb_ddk_permission.h"
#include <algorithm>
#include <cstring>
#include <new>
#include <string>
#include <vector>
// 测试替身提供明确的调用方身份与权限，覆盖真实服务入口保护。
namespace OHOS {
inline int serviceTestCallingPid = 42;
class AudioServiceIpcDouble {
public:
    static int GetCallingPid() { return serviceTestCallingPid; }
};
}
namespace OHOS::HDI::Usb::Ddk {
inline bool serviceTestPermission = true;
class AudioServicePermissionDouble {
public:
    static bool VerifyPermission(const std::string&) { return serviceTestPermission; }
};
}
#define DdkPermissionManager AudioServicePermissionDouble
#define IPCSkeleton AudioServiceIpcDouble
#include "audio_ddk_service.cpp"
#undef IPCSkeleton
#undef DdkPermissionManager
using namespace testing;
using namespace OHOS;
using namespace OHOS::HDI::Usb::AudioDdk::V1_0;
namespace {
class MockAudioOsAdapter : public AudioOsAdapter {
public:
    MOCK_METHOD(int32_t, Init, (), (override));
    MOCK_METHOD(int32_t, Release, (), (override));
    MOCK_METHOD(int32_t, OpenDevice, (uint64_t, uint8_t, int32_t, AudioDdkDevice&), (override));
    MOCK_METHOD(int32_t, CloseDevice, (const AudioDdkDevice&, int32_t), (override));
    MOCK_METHOD(int32_t, SetInterfaceAltSetting, (AudioDeviceContext*, uint8_t, uint8_t), (override));
    MOCK_METHOD(int32_t, Read, (AudioDeviceContext*, uint8_t*, uint32_t, uint32_t*, bool&), (override));
    MOCK_METHOD(int32_t, Write, (AudioDeviceContext*, const uint8_t*, uint32_t, uint32_t, uint32_t*), (override));
    MOCK_METHOD(int32_t, SendControlRequest,
        (AudioDeviceContext*, uint8_t, uint8_t, uint16_t, uint16_t, uint8_t*, uint16_t, uint32_t, uint32_t&),
        (override));
    MOCK_METHOD(int32_t, GetCurrentDeviceInfo, (AudioDeviceContext*, DeviceInfo&), (override));
    MOCK_METHOD(int32_t, GetClockSources, (AudioDeviceContext*, std::vector<ClockSourceInfo>&), (override));
    MOCK_METHOD(int32_t, SetClockSource, (AudioDeviceContext*, uint8_t), (override));
    MOCK_METHOD(int32_t, GetParamsList, (AudioDeviceContext*, std::vector<AltsettingConfig>&), (override));
    MOCK_METHOD(int32_t, SetAudioParams, (AudioDeviceContext*, const AudioParamsInfo&), (override));
    MOCK_METHOD(int32_t, StartPlayStream, (AudioDeviceContext*), (override));
    MOCK_METHOD(int32_t, StartCaptureStream, (AudioDeviceContext*), (override));
    MOCK_METHOD(int32_t, ReadCaptureWait,
        (const AudioDdkDevice&, int32_t, uint8_t*, uint32_t, uint32_t&, bool&, bool, uint64_t, uint32_t&, uint64_t&),
        (override));
    MOCK_METHOD(int32_t, StopPlayStream, (AudioDeviceContext*), (override));
    MOCK_METHOD(int32_t, StopCaptureStream, (AudioDeviceContext*), (override));
    MOCK_METHOD(int32_t, DrainStream, (AudioDeviceContext*, uint8_t), (override));
    MOCK_METHOD(int32_t, FlushStream, (AudioDeviceContext*, uint8_t), (override));
    MOCK_METHOD(int32_t, SetVolume, (AudioDeviceContext*, uint8_t, uint8_t, int16_t), (override));
    MOCK_METHOD(int32_t, GetVolume, (AudioDeviceContext*, uint8_t, uint8_t, int16_t&), (override));
    MOCK_METHOD(int32_t, SetMute, (AudioDeviceContext*, uint8_t, uint8_t, bool), (override));
    MOCK_METHOD(int32_t, GetMute, (AudioDeviceContext*, uint8_t, uint8_t, bool&), (override));
    MOCK_METHOD(int32_t, GetVolumeRange, (AudioDeviceContext*, uint8_t, uint8_t, AudioVolumeRange&), (override));
    MOCK_METHOD(int32_t, GetControlCapabilities, (AudioDeviceContext*, uint8_t, uint8_t, AudioControlCapabilities&),
        (override));
    MOCK_METHOD(int32_t, AcquireDevice, (const AudioDdkDevice&, int32_t, AudioDeviceContext*&), (override));
};

class AudioDdkServiceTest : public Test {
public:
    std::shared_ptr<NiceMock<MockAudioOsAdapter>> adapter;
    std::unique_ptr<AudioDdkService> service;
    AudioDeviceContext context;
    AudioDdkDevice dev {};
    AudioParamsInfo params {};
    int acquireResult = 0;
    void SetUp() override
    {
        OHOS::HDI::Usb::Ddk::serviceTestPermission = true;
        serviceTestCallingPid = 42;
        DefaultValue<int32_t>::Set(0);
        adapter = std::make_shared<NiceMock<MockAudioOsAdapter>>();
        service = std::make_unique<AudioDdkService>(adapter);
        params.sampleRate = 48000;
        params.channels = 2;
        params.format = AUDIO_PCM_16;
        params.direction = 0;
        params.endpoint = 1;
        ON_CALL(*adapter, AcquireDevice(_, _, _))
            .WillByDefault(Invoke([this](const AudioDdkDevice&, int32_t, AudioDeviceContext*& out) {
                out = &context;
                return acquireResult;
            }));
    }
    void TearDown() override { DefaultValue<int32_t>::Clear(); }
    // 枚举所有需要设备归属校验的服务调用，统一核对入口保护和错误透传。
    std::vector<std::function<int32_t()>> DeviceCalls()
    {
        return { [this] { return service->Close(dev); },
            [this] {
                std::vector<AudioParamsInfo> x;
                return service->GetParams(dev, x);
            },
            [this] { return service->SetParams(dev, params); }, [this] { return service->SetVolume(dev, 0, 0, 0); },
            [this] {
                int16_t x = 0;
                return service->GetVolume(dev, 0, 0, x);
            },
            [this] { return service->SetMute(dev, 0, 0, true); },
            [this] {
                bool x = false;
                return service->GetMute(dev, 0, 0, x);
            },
            [this] {
                AudioVolumeRange x {};
                return service->GetVolumeRange(dev, 0, 0, x);
            },
            [this] {
                AudioControlCapabilities x {};
                return service->GetControlCapabilities(dev, 0, 0, x);
            },
            [this] { return service->StartPlay(dev); }, [this] { return service->StopPlay(dev); },
            [this] { return service->StartCaptureRead(dev); }, [this] { return service->StopCapture(dev); },
            [this] { return service->Drain(dev, 0); }, [this] { return service->Flush(dev, 0); },
            [this] {
                int32_t n;
                return service->Write(dev, { 1, 0, 2, 0 }, 4, n);
            },
            [this] {
                int32_t n;
                bool o;
                std::vector<uint8_t> x;
                return service->Read(dev, x, 4, n, o);
            },
            [this] {
                std::vector<uint8_t> x;
                uint32_t n;
                return service->SendVendorRequest(dev, 0x40, 0, 0, 0, {}, 0, x, n);
            },
            [this] {
                std::vector<AudioClockSourceInfo> x;
                return service->GetClockSources(dev, x);
            },
            [this] { return service->SetClockSource(dev, 1); } };
    }
    void DirectionCalls(uint8_t direction, int32_t expected)
    {
        int16_t v = 0;
        bool m = false;
        AudioVolumeRange r {};
        AudioControlCapabilities c {};
        EXPECT_EQ(expected, service->SetVolume(dev, direction, 0, 0));
        EXPECT_EQ(expected, service->GetVolume(dev, direction, 0, v));
        EXPECT_EQ(expected, service->SetMute(dev, direction, 0, true));
        EXPECT_EQ(expected, service->GetMute(dev, direction, 0, m));
        EXPECT_EQ(expected, service->GetVolumeRange(dev, direction, 0, r));
        EXPECT_EQ(expected, service->GetControlCapabilities(dev, direction, 0, c));
        EXPECT_EQ(expected, service->Drain(dev, direction));
        EXPECT_EQ(expected, service->Flush(dev, direction));
    }
};
HWTEST_F(AudioDdkServiceTest, PermissionAndPid, TestSize.Level1)
{
    OHOS::HDI::Usb::Ddk::serviceTestPermission = false;
    EXPECT_EQ(AUDIO_DDK_NO_PERM, service->Init());
    EXPECT_EQ(AUDIO_DDK_NO_PERM, service->Release());
    EXPECT_EQ(AUDIO_DDK_NO_PERM, service->Open(1, 0, dev));
    for (auto& call : DeviceCalls())
        EXPECT_EQ(AUDIO_DDK_NO_PERM, call());
    OHOS::HDI::Usb::Ddk::serviceTestPermission = true;
    serviceTestCallingPid = 0;
    EXPECT_EQ(AUDIO_DDK_NO_PERM, service->Open(1, 0, dev));
    for (auto& call : DeviceCalls())
        EXPECT_NE(0, call());
    EXPECT_EQ(0, service->Init());
    EXPECT_EQ(0, service->Release());
}
HWTEST_F(AudioDdkServiceTest, NullAdapter, TestSize.Level1)
{
    service = std::make_unique<AudioDdkService>(nullptr);
    EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, service->InitSharedEnvironment());
    EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, service->ReleaseSharedEnvironment());
    EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, service->Open(1, 0, dev));
    for (auto& call : DeviceCalls())
        EXPECT_EQ(AUDIO_DDK_INVALID_OPERATION, call());
}
HWTEST_F(AudioDdkServiceTest, BackendErrors, TestSize.Level1)
{
    DefaultValue<int32_t>::Set(-71);
    EXPECT_EQ(-71, service->InitSharedEnvironment());
    EXPECT_EQ(-71, service->ReleaseSharedEnvironment());
    EXPECT_EQ(-71, service->Open(1, 0, dev));
    acquireResult = -71;
    for (auto& call : DeviceCalls())
        EXPECT_EQ(-71, call());
    acquireResult = 0;
    for (auto& call : DeviceCalls())
        EXPECT_EQ(-71, call());
}
HWTEST_F(AudioDdkServiceTest, BasicSuccess, TestSize.Level1)
{
    EXPECT_EQ(0, service->InitSharedEnvironment());
    EXPECT_EQ(0, service->ReleaseSharedEnvironment());
    EXPECT_EQ(0, service->Open((uint64_t(3) << 32) | 7, 2, dev));
    EXPECT_EQ(3, dev.busNum);
    EXPECT_EQ(7, dev.devAddr);
    int index = 0;
    for (auto& call : DeviceCalls()) {
        EXPECT_EQ(index == 1 ? AUDIO_DDK_NOT_SUPPORTED : 0, call());
        ++index;
    }
    DirectionCalls(1, 0);
    DirectionCalls(2, AUDIO_DDK_INVALID_PARAMETER);
    auto* factory = AudioDdkImplGetInstance();
    ASSERT_NE(nullptr, factory);
    delete factory;
}
HWTEST_F(AudioDdkServiceTest, ParameterBoundaries, TestSize.Level1)
{
    auto valid = params;
    for (int i = 0; i < 8; i++) {
        params = valid;
        switch (i) {
        case 0:
            params.sampleRate = 0;
            break;
        case 1:
            params.channels = 0;
            break;
        case 2:
            params.channels = 9;
            break;
        case 3:
            params.direction = 2;
            break;
        case 4:
            params.format = static_cast<AudioPcmFormat>(-1);
            break;
        case 5:
            params.format = static_cast<AudioPcmFormat>(99);
            break;
        case 6:
            params.endpoint = 0;
            break;
        case 7:
            params.direction = 1;
            break;
        }
        EXPECT_EQ(i == 7 ? 0 : AUDIO_DDK_INVALID_PARAMETER, service->SetParams(dev, params));
    }
    ON_CALL(*adapter, GetParamsList(_, _))
        .WillByDefault(Invoke([](AudioDeviceContext*, std::vector<AltsettingConfig>& out) {
            out.resize(2);
            out[0].sampleRate = 44100;
            out[0].channels = 2;
            out[1].isInput = true;
            return 0;
        }));
    std::vector<AudioParamsInfo> out;
    EXPECT_EQ(0, service->GetParams(dev, out));
    ASSERT_EQ(2, out.size());
    EXPECT_EQ(44100, out[0].sampleRate);
    EXPECT_EQ(1, out[1].direction);
    ON_CALL(*adapter, GetParamsList(_, _)).WillByDefault(Throw(std::bad_alloc()));
    EXPECT_EQ(AUDIO_DDK_MEMORY_ERROR, service->GetParams(dev, out));
    ON_CALL(*adapter, GetClockSources(_, _))
        .WillByDefault(Invoke([](AudioDeviceContext*, std::vector<ClockSourceInfo>& out) {
            ClockSourceInfo x;
            x.clockId = 7;
            x.controls = 3;
            x.clockName = "clock";
            out.push_back(x);
            return 0;
        }));
    std::vector<AudioClockSourceInfo> clocks;
    EXPECT_EQ(0, service->GetClockSources(dev, clocks));
    ASSERT_EQ(1, clocks.size());
    EXPECT_EQ(7, clocks[0].clockId);
    EXPECT_EQ(5, clocks[0].clockName.size());
    ON_CALL(*adapter, GetClockSources(_, _)).WillByDefault(Throw(std::bad_alloc()));
    EXPECT_EQ(AUDIO_DDK_MEMORY_ERROR, service->GetClockSources(dev, clocks));
}
HWTEST_F(AudioDdkServiceTest, WriteBoundaries, TestSize.Level1)
{
    int32_t n = 9;
    EXPECT_EQ(AUDIO_DDK_INVALID_PARAMETER, service->Write(dev, { 1 }, 0, n));
    EXPECT_EQ(0, n);
    EXPECT_EQ(AUDIO_DDK_INVALID_PARAMETER, service->Write(dev, {}, 1, n));
    EXPECT_EQ(AUDIO_DDK_INVALID_PARAMETER, service->Write(dev, std::vector<uint8_t>(65537), 1, n));
    ON_CALL(*adapter, Write(_, _, _, _, _)).WillByDefault(DoAll(SetArgPointee<4>(2), Return(0)));
    for (int i = 0; i < 5; i++)
        EXPECT_EQ(0, service->Write(dev, std::vector<uint8_t>(80, static_cast<uint8_t>(i)), 80, n));
    EXPECT_EQ(2, n);
    ON_CALL(*adapter, Write(_, _, _, _, _)).WillByDefault(DoAll(SetArgPointee<4>(9), Return(0)));
    EXPECT_EQ(AUDIO_DDK_SERVICE_ERROR, service->Write(dev, { 1 }, 1, n));
    ON_CALL(*adapter, Write(_, _, _, _, _)).WillByDefault(Return(-72));
    EXPECT_EQ(-72, service->Write(dev, { 1 }, 1, n));
}
HWTEST_F(AudioDdkServiceTest, ReadBoundaries, TestSize.Level1)
{
    int32_t n = 9;
    bool o = true;
    std::vector<uint8_t> x { 8 };
    EXPECT_EQ(AUDIO_DDK_INVALID_PARAMETER, service->Read(dev, x, 0, n, o));
    EXPECT_EQ(0, n);
    EXPECT_FALSE(o);
    ON_CALL(*adapter, Read(_, _, _, _, _))
        .WillByDefault(Invoke([](AudioDeviceContext*, uint8_t* b, uint32_t size, uint32_t* n, bool& o) {
            b[0] = 7;
            *n = 1;
            o = true;
            return 0;
        }));
    EXPECT_EQ(0, service->Read(dev, x, 600000, n, o));
    ASSERT_EQ(1, x.size());
    EXPECT_EQ(7, x[0]);
    EXPECT_TRUE(o);
    ON_CALL(*adapter, Read(_, _, _, _, _)).WillByDefault(DoAll(SetArgPointee<3>(9), Return(0)));
    EXPECT_EQ(AUDIO_DDK_SERVICE_ERROR, service->Read(dev, x, 4, n, o));
    ON_CALL(*adapter, Read(_, _, _, _, _)).WillByDefault(Return(0));
    EXPECT_EQ(0, service->Read(dev, x, 4, n, o));
    EXPECT_TRUE(x.empty());
    ON_CALL(*adapter, Read(_, _, _, _, _)).WillByDefault(Return(-72));
    EXPECT_EQ(-72, service->Read(dev, x, 4, n, o));
}
HWTEST_F(AudioDdkServiceTest, VendorTransferBoundaries, TestSize.Level1)
{
    std::vector<uint8_t> x;
    uint32_t n;
    auto send = [&](uint8_t type, uint32_t len, const std::vector<uint8_t>& data) {
        return service->SendVendorRequest(dev, type, 2, 3, 4, data, len, x, n);
    };
    EXPECT_EQ(AUDIO_DDK_INVALID_PARAMETER, send(0x40, 65536, {}));
    EXPECT_EQ(AUDIO_DDK_INVALID_PARAMETER, send(0x40, 2, { 1 }));
    EXPECT_EQ(0, send(0x40, 0, {}));
    EXPECT_EQ(0, send(0x40, 1, { 8 }));
    EXPECT_EQ(0, send(0xC0, 0, {}));
    ON_CALL(*adapter, SendControlRequest(_, _, _, _, _, _, _, _, _))
        .WillByDefault(Invoke(
            [](AudioDeviceContext*, uint8_t, uint8_t, uint16_t, uint16_t, uint8_t* b, uint16_t, uint32_t, uint32_t& n) {
                b[0] = 9;
                n = 1;
                return 0;
            }));
    EXPECT_EQ(0, send(0xC0, 4, {}));
    ASSERT_EQ(1, x.size());
    EXPECT_EQ(9, x[0]);
    ON_CALL(*adapter, SendControlRequest(_, _, _, _, _, _, _, _, _))
        .WillByDefault(DoAll(SetArgReferee<8>(5), Return(0)));
    EXPECT_EQ(AUDIO_DDK_SERVICE_ERROR, send(0xC0, 4, {}));
}

HWTEST_F(AudioDdkServiceTest, PcmPrefixSummarizesPayloadAndEmptyInput, TestSize.Level1)
{
    auto empty = GetPcmPrefix(nullptr, 8);
    EXPECT_EQ(0, empty.digest);
    EXPECT_EQ(0, empty.nonzero);
    EXPECT_EQ('\0', empty.hex[0]);
    uint8_t bytes[] = { 0, 1, 0xAB };
    auto prefix = GetPcmPrefix(bytes, sizeof(bytes));
    EXPECT_EQ(2, prefix.nonzero);
    EXPECT_STREQ("00 01 AB ", prefix.hex);
    EXPECT_EQ(UpdatePcmDigest(2166136261U, bytes, sizeof(bytes)), prefix.digest);
}
}

namespace {
HWTEST_F(AudioDdkServiceTest, WaitReadChecksPermissionAndLength, TestSize.Level1)
{
    std::vector<uint8_t> data{1};
    bool overflow = true;
    uint32_t state = 99;
    uint64_t generation = 0;
    OHOS::HDI::Usb::Ddk::serviceTestPermission = false;
    EXPECT_EQ(service->ReadCaptureWait(dev, 8, false, 0, data, overflow, state, generation), AUDIO_DDK_NO_PERM);
    EXPECT_TRUE(data.empty());
    OHOS::HDI::Usb::Ddk::serviceTestPermission = true;
    serviceTestCallingPid = 0;
    EXPECT_EQ(service->ReadCaptureWait(dev, 8, false, 0, data, overflow, state, generation), AUDIO_DDK_NO_PERM);
    serviceTestCallingPid = 42;
    EXPECT_EQ(service->ReadCaptureWait(dev, 0, false, 0, data, overflow, state, generation), AUDIO_DDK_INVALID_PARAMETER);
}

HWTEST_F(AudioDdkServiceTest, WaitReadReturnsDataAndControlState, TestSize.Level1)
{
    EXPECT_CALL(*adapter, ReadCaptureWait(_, 42, _, 8, _, _, false, 7, _, _))
        .WillOnce([](const AudioDdkDevice&, int32_t, uint8_t* buffer, uint32_t,
            uint32_t& actual, bool& overflow, bool, uint64_t, uint32_t& state, uint64_t& next) {
            const uint8_t pcm[] = {1, 2, 3, 4};
            std::copy_n(pcm, sizeof(pcm), buffer);
            actual = 4; overflow = true; state = CAPTURE_READ_DATA; next = 7; return 0;
        }).WillOnce([](const AudioDdkDevice&, int32_t, uint8_t*, uint32_t,
            uint32_t& actual, bool&, bool, uint64_t, uint32_t& state, uint64_t& next) {
            actual = 0; state = CAPTURE_READ_INTERRUPTED; next = 8; return 0;
        });
    std::vector<uint8_t> data;
    bool overflow = false;
    uint32_t state = 99;
    uint64_t next = 0;
    EXPECT_EQ(service->ReadCaptureWait(dev, 8, false, 7, data, overflow, state, next), 0);
    EXPECT_EQ(data, (std::vector<uint8_t>{1, 2, 3, 4}));
    EXPECT_TRUE(overflow);
    EXPECT_EQ(state, CAPTURE_READ_DATA);
    EXPECT_EQ(service->ReadCaptureWait(dev, 8, false, 7, data, overflow, state, next), 0);
    EXPECT_TRUE(data.empty());
    EXPECT_EQ(state, CAPTURE_READ_INTERRUPTED);
    EXPECT_EQ(next, 8U);
}

HWTEST_F(AudioDdkServiceTest, WaitReadCapsRequestAndRejectsOversizedReply, TestSize.Level1)
{
    EXPECT_CALL(*adapter, ReadCaptureWait(_, 42, _, 512 * 1024, _, _, false, 0, _, _))
        .WillOnce([](const AudioDdkDevice&, int32_t, uint8_t*, uint32_t len,
            uint32_t& actual, bool&, bool, uint64_t, uint32_t&, uint64_t&) {
            actual = len + 1; return 0;
        });
    std::vector<uint8_t> data;
    bool overflow = false;
    uint32_t state = 99;
    uint64_t next = 0;
    EXPECT_EQ(service->ReadCaptureWait(dev, UINT32_MAX, false, 0, data, overflow, state, next), AUDIO_DDK_SERVICE_ERROR);
    EXPECT_TRUE(data.empty());
}
} // 结束内部读取服务入口测试命名空间。

namespace {
HWTEST_F(AudioDdkServiceTest, VendorRequestRejectsNonVendorTypesBeforeUsbTransfer, TestSize.Level1)
{
    EXPECT_CALL(*adapter, SendControlRequest(_, _, _, _, _, _, _, _, _)).Times(0);
    for (unsigned int type = 0; type <= UINT8_MAX; ++type) {
        if ((type & 0x60) == 0x40) {
            continue;
        }
        std::vector<uint8_t> output { 99 };
        uint32_t transferred = 99;
        EXPECT_EQ(service->SendVendorRequest(dev, static_cast<uint8_t>(type), 9, 0, 0, {}, 0, output, transferred),
            AUDIO_DDK_INVALID_PARAMETER)
            << type;
        EXPECT_TRUE(output.empty());
        EXPECT_EQ(transferred, 0U);
    }
}
}
