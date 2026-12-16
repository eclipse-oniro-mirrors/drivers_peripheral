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

#include <gtest/gtest.h>
#include <gmock/gmock.h>
#include <new>
#include <ipc_object_stub.h>
#include <hdf_device_desc.h>
#include <hdf_sbuf_ipc.h>
#include <object_collector.h>
#include "audio_ddk_service.h"
#include "v1_0/audio_ddk_stub.h"

using namespace testing::ext;

namespace {
thread_local bool g_failDriverAllocation = false;
}

// 单次注入宿主对象分配失败，验证驱动在发布服务前返回失败。
void* operator new(std::size_t size, const std::nothrow_t&) noexcept
{
    if (g_failDriverAllocation) {
        g_failDriverAllocation = false;
        return nullptr;
    }
    try {
        return ::operator new(size);
    } catch (...) {
        return nullptr;
    }
}

void operator delete(void* memory, const std::nothrow_t&) noexcept { ::operator delete(memory); }

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
// 驱动测试通过独立的服务替身控制共享环境初始化和释放结果。
class AudioDriverServiceDouble : public OHOS::RefBase {
public:
    int32_t initResult = HDF_SUCCESS;
    int32_t releaseResult = HDF_SUCCESS;
    int initCalls = 0;
    int releaseCalls = 0;
    int32_t InitSharedEnvironment()
    {
        ++initCalls;
        return initResult;
    }
    int32_t ReleaseSharedEnvironment()
    {
        ++releaseCalls;
        return releaseResult;
    }
};

AudioDriverServiceDouble* g_driverService = nullptr;
bool g_factoryFails = false;

extern "C" AudioDriverServiceDouble* CreateAudioDriverTestService()
{
    if (g_factoryFails)
        return nullptr;
    g_driverService = new AudioDriverServiceDouble();
    return g_driverService;
}
} // 结束 Audio 驱动服务替身命名空间。

namespace {
class DriverRemote : public OHOS::IPCObjectStub {
public:
    int requests = 0;
    uint32_t lastCommand = 0;
    int32_t OnRemoteRequest(uint32_t command, OHOS::MessageParcel&, OHOS::MessageParcel&, OHOS::MessageOption&) override
    {
        ++requests;
        lastCommand = command;
        return 73;
    }
};

OHOS::sptr<DriverRemote> g_driverRemote;
bool g_stubFails = false;
int g_parcelCalls = 0;
int g_failParcelCall = 0;
OHOS::MessageParcel g_driverData;
OHOS::MessageParcel g_driverReply;

int32_t AudioDriverSbufToParcel(HdfSBuf*, OHOS::MessageParcel** parcel)
{
    ++g_parcelCalls;
    if (g_parcelCalls == g_failParcelCall)
        return HDF_ERR_INVALID_PARAM;
    *parcel = g_parcelCalls == 1 ? &g_driverData : &g_driverReply;
    return HDF_SUCCESS;
}
} // 结束驱动 IPC 测试状态命名空间。

namespace OHOS::HDI {
// 记录驱动绑定过程请求的对象，测试实际驱动的发布与失败回收逻辑。
class AudioDriverObjectCollector {
public:
    static AudioDriverObjectCollector& GetInstance()
    {
        static AudioDriverObjectCollector collector;
        return collector;
    }
    OHOS::sptr<OHOS::IRemoteObject> GetOrNewObject(
        Usb::AudioDdk::V1_0::AudioDriverServiceDouble* service, const std::u16string&)
    {
        (void)service;
        if (g_stubFails)
            return nullptr;
        g_driverRemote = new DriverRemote();
        return g_driverRemote;
    }
};
} // 结束驱动对象收集器替身命名空间。

// 将驱动依赖映射到本编译单元内的替身，实际驱动函数保持原样编译。
#define AudioDdkService AudioDriverServiceDouble
#define AudioDdkImplGetInstance CreateAudioDriverTestService
#define ObjectCollector AudioDriverObjectCollector
#define SbufToParcel AudioDriverSbufToParcel
#undef HDF_INIT
#define HDF_INIT(entry)
#include "audio_ddk_driver.cpp"
#undef AudioDdkService
#undef AudioDdkImplGetInstance
#undef ObjectCollector
#undef SbufToParcel

namespace {
class AudioDriverTest : public testing::Test {
protected:
    void SetUp() override
    {
        g_factoryFails = false;
        g_stubFails = false;
        g_parcelCalls = 0;
        g_failParcelCall = 0;
        device_ = {};
    }
    void TearDown() override
    {
        HdfAudioDdkDriverRelease(&device_);
        g_driverService = nullptr;
        g_driverRemote = nullptr;
    }
    HdfDeviceObject device_ {};
};

HWTEST_F(AudioDriverTest, BindPublishesDispatchAndService, TestSize.Level1)
{
    ASSERT_EQ(HdfAudioDdkDriverBind(&device_), HDF_SUCCESS);
    ASSERT_NE(device_.service, nullptr);
    EXPECT_EQ(device_.service->Dispatch, AudioDdkDriverDispatch);
    EXPECT_EQ(device_.service->Open, nullptr);
    EXPECT_EQ(device_.service->Release, nullptr);
    EXPECT_EQ(HdfAudioDdkDriverInit(&device_), HDF_SUCCESS);
    ASSERT_NE(g_driverService, nullptr);
    EXPECT_EQ(g_driverService->initCalls, 1);
    auto service = CONTAINER_OF(device_.service, HdfAudioDdkHost, ioService)->service;
    HdfAudioDdkDriverRelease(&device_);
    EXPECT_EQ(service->releaseCalls, 1);
    EXPECT_EQ(device_.service, nullptr);
}

HWTEST_F(AudioDriverTest, BindServiceCreationFailureKeepsDeviceUnpublished, TestSize.Level1)
{
    g_factoryFails = true;
    EXPECT_EQ(HdfAudioDdkDriverBind(&device_), HDF_FAILURE);
    EXPECT_EQ(device_.service, nullptr);
}

HWTEST_F(AudioDriverTest, BindHostAllocationFailureKeepsDeviceUnpublished, TestSize.Level1)
{
    g_failDriverAllocation = true;
    EXPECT_EQ(HdfAudioDdkDriverBind(&device_), HDF_FAILURE);
    EXPECT_FALSE(g_failDriverAllocation);
    EXPECT_EQ(device_.service, nullptr);
}

HWTEST_F(AudioDriverTest, BindStubCreationFailureKeepsDeviceUnpublished, TestSize.Level1)
{
    g_stubFails = true;
    EXPECT_EQ(HdfAudioDdkDriverBind(&device_), HDF_FAILURE);
    EXPECT_EQ(device_.service, nullptr);
}

HWTEST_F(AudioDriverTest, InitRejectsMissingDeviceAndService, TestSize.Level1)
{
    EXPECT_EQ(HdfAudioDdkDriverInit(nullptr), HDF_FAILURE);
    EXPECT_EQ(HdfAudioDdkDriverInit(&device_), HDF_FAILURE);
    auto* host = new HdfAudioDdkHost();
    device_.service = &host->ioService;
    EXPECT_EQ(HdfAudioDdkDriverInit(&device_), HDF_FAILURE);
}

HWTEST_F(AudioDriverTest, InitEnvironmentFailureReturnsFailure, TestSize.Level1)
{
    ASSERT_EQ(HdfAudioDdkDriverBind(&device_), HDF_SUCCESS);
    g_driverService->initResult = 31800003;
    EXPECT_EQ(HdfAudioDdkDriverInit(&device_), HDF_FAILURE);
}

HWTEST_F(AudioDriverTest, DispatchConvertsParcelsAndForwardsCommand, TestSize.Level1)
{
    ASSERT_EQ(HdfAudioDdkDriverBind(&device_), HDF_SUCCESS);
    HdfDeviceIoClient client {};
    client.device = &device_;
    EXPECT_EQ(AudioDdkDriverDispatch(&client, 17, nullptr, nullptr), 73);
    EXPECT_EQ(g_parcelCalls, 2);
    ASSERT_NE(g_driverRemote, nullptr);
    EXPECT_EQ(g_driverRemote->requests, 1);
    EXPECT_EQ(g_driverRemote->lastCommand, 17U);
}

HWTEST_F(AudioDriverTest, DispatchDataConversionFailureStopsForwarding, TestSize.Level1)
{
    ASSERT_EQ(HdfAudioDdkDriverBind(&device_), HDF_SUCCESS);
    g_failParcelCall = 1;
    HdfDeviceIoClient client {};
    client.device = &device_;
    EXPECT_EQ(AudioDdkDriverDispatch(&client, 17, nullptr, nullptr), HDF_ERR_INVALID_PARAM);
    EXPECT_EQ(g_parcelCalls, 1);
    EXPECT_EQ(g_driverRemote->requests, 0);
}

HWTEST_F(AudioDriverTest, DispatchReplyConversionFailureStopsForwarding, TestSize.Level1)
{
    ASSERT_EQ(HdfAudioDdkDriverBind(&device_), HDF_SUCCESS);
    g_failParcelCall = 2;
    HdfDeviceIoClient client {};
    client.device = &device_;
    EXPECT_EQ(AudioDdkDriverDispatch(&client, 17, nullptr, nullptr), HDF_ERR_INVALID_PARAM);
    EXPECT_EQ(g_parcelCalls, 2);
    EXPECT_EQ(g_driverRemote->requests, 0);
}

HWTEST_F(AudioDriverTest, DispatchMissingStubReturnsFailure, TestSize.Level1)
{
    auto* host = new HdfAudioDdkHost();
    device_.service = &host->ioService;
    HdfDeviceIoClient client {};
    client.device = &device_;
    EXPECT_EQ(AudioDdkDriverDispatch(&client, 1, nullptr, nullptr), HDF_FAILURE);
}

HWTEST_F(AudioDriverTest, ReleaseHandlesEmptyAndFailedEnvironment, TestSize.Level1)
{
    HdfAudioDdkDriverRelease(nullptr);
    HdfAudioDdkDriverRelease(&device_);
    ASSERT_EQ(HdfAudioDdkDriverBind(&device_), HDF_SUCCESS);
    auto service = CONTAINER_OF(device_.service, HdfAudioDdkHost, ioService)->service;
    service->releaseResult = 31800003;
    HdfAudioDdkDriverRelease(&device_);
    EXPECT_EQ(service->releaseCalls, 1);
    EXPECT_EQ(device_.service, nullptr);
}
} // 结束 Audio 驱动测试命名空间。
