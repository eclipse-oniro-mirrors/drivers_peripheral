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

#include "network_ddk_service.h"
#include "v1_0/network_peripheral_ddk_stub.h"
#include <gtest/gtest.h>
#include <hdf_device_desc.h>
#include <hdf_sbuf_ipc.h>
#include <ipc_object_stub.h>
#include <new>
#include <object_collector.h>
using namespace testing::ext;
namespace {
thread_local bool failHostAllocation = false;
}
// 只对下一次宿主分配注入失败，检查服务发布前的资源回收。
void *operator new(std::size_t size, const std::nothrow_t &) noexcept {
    if (failHostAllocation) {
        failHostAllocation = false;
        return nullptr;
    }
    try {
        return ::operator new(size);
    } catch (...) {
        return nullptr;
    }
}
void operator delete(void *memory, const std::nothrow_t &) noexcept {
    ::operator delete(memory);
}
namespace OHOS::HDI::Usb::NetworkDdk::V1_0 {
class NetworkDriverServiceDouble : public OHOS::RefBase {
  public:
    bool ready = true;
    int shutdowns = 0;
    bool IsReady() const {
        return ready;
    }
    void Shutdown() {
        ++shutdowns;
    }
};
bool failFactory = false;
NetworkDriverServiceDouble *lastService = nullptr;
extern "C" NetworkDriverServiceDouble *CreateNetworkDriverTestService() {
    if (failFactory) {
        return nullptr;
    }
    lastService = new NetworkDriverServiceDouble;
    return lastService;
}
} // namespace OHOS::HDI::Usb::NetworkDdk::V1_0
namespace {
class NetworkDriverRemote : public OHOS::IPCObjectStub {
  public:
    int calls = 0;
    uint32_t command = 0;
    int32_t OnRemoteRequest(uint32_t code, OHOS::MessageParcel &, OHOS::MessageParcel &,
                            OHOS::MessageOption &) override {
        ++calls;
        command = code;
        return 73;
    }
};
OHOS::sptr<NetworkDriverRemote> remote;
bool failStub = false;
int parcelCalls = 0;
int failParcelAt = 0;
OHOS::MessageParcel inputParcel;
OHOS::MessageParcel outputParcel;
int32_t NetworkTestSbufToParcel(HdfSBuf *, OHOS::MessageParcel **parcel) {
    ++parcelCalls;
    if (parcelCalls == failParcelAt) {
        return HDF_ERR_INVALID_PARAM;
    }
    *parcel = parcelCalls == 1 ? &inputParcel : &outputParcel;
    return HDF_SUCCESS;
}
} // namespace
namespace OHOS::HDI {
class NetworkDriverObjectCollector {
  public:
    static NetworkDriverObjectCollector &GetInstance() {
        static NetworkDriverObjectCollector value;
        return value;
    }
    template <class T, class D> OHOS::sptr<OHOS::IRemoteObject> GetOrNewObject(T *, const D &) {
        if (failStub) {
            return nullptr;
        }
        remote = new NetworkDriverRemote;
        return remote;
    }
};
} // namespace OHOS::HDI
#define NetworkDdkService NetworkDriverServiceDouble
#define NetworkDdkImplGetInstance CreateNetworkDriverTestService
#define ObjectCollector NetworkDriverObjectCollector
#define SbufToParcel NetworkTestSbufToParcel
#undef HDF_INIT
#define HDF_INIT(entry)
#include "network_ddk_driver.cpp"
#undef SbufToParcel
#undef ObjectCollector
#undef NetworkDdkImplGetInstance
#undef NetworkDdkService
namespace {
class NetworkDdkDriverTest : public testing::Test {
  protected:
    void SetUp() override {
        failFactory = false;
        failStub = false;
        parcelCalls = failParcelAt = 0;
        lastService = nullptr;
    }
    void Release() {
        HdfNetworkDdkDriverRelease(&device);
    }
    void TearDown() override {
        if (device.service) {
            Release();
        }
        remote = nullptr;
    }
    HdfDeviceObject device{};
};
HWTEST_F(NetworkDdkDriverTest, BindPublishesAndReleaseStopsService, TestSize.Level1) {
    ASSERT_EQ(HdfNetworkDdkDriverBind(&device), HDF_SUCCESS);
    ASSERT_NE(device.service, nullptr);
    EXPECT_EQ(device.service->Dispatch, NetworkDdkDriverDispatch);
    EXPECT_EQ(device.service->Open, nullptr);
    EXPECT_EQ(device.service->Release, nullptr);
    auto service = CONTAINER_OF(device.service, HdfNetworkDdkHost, ioService)->service;
    EXPECT_EQ(HdfNetworkDdkDriverInit(&device), HDF_SUCCESS);
    service->ready = false;
    EXPECT_EQ(HdfNetworkDdkDriverInit(&device), HDF_FAILURE);
    Release();
    ASSERT_EQ(device.service, nullptr);
    Release();
    EXPECT_EQ(service->shutdowns, 1);
}
HWTEST_F(NetworkDdkDriverTest, BindFailureKeepsDeviceUnpublished, TestSize.Level1) {
    failHostAllocation = true;
    EXPECT_EQ(HdfNetworkDdkDriverBind(&device), HDF_FAILURE);
    EXPECT_FALSE(failHostAllocation);
    EXPECT_EQ(device.service, nullptr);
    failFactory = true;
    EXPECT_EQ(HdfNetworkDdkDriverBind(&device), HDF_FAILURE);
    EXPECT_EQ(device.service, nullptr);
    failFactory = false;
    failStub = true;
    EXPECT_EQ(HdfNetworkDdkDriverBind(&device), HDF_FAILURE);
    EXPECT_EQ(device.service, nullptr);
}
HWTEST_F(NetworkDdkDriverTest, InitAndEmptyReleaseHandleMissingHost, TestSize.Level1) {
    EXPECT_EQ(HdfNetworkDdkDriverInit(nullptr), HDF_FAILURE);
    EXPECT_EQ(HdfNetworkDdkDriverInit(&device), HDF_FAILURE);
    HdfNetworkDdkDriverRelease(&device);
}
HWTEST_F(NetworkDdkDriverTest, DispatchValidatesBothParcelsAndForwardsCommand, TestSize.Level1) {
    ASSERT_EQ(HdfNetworkDdkDriverBind(&device), HDF_SUCCESS);
    HdfDeviceIoClient client{};
    client.device = &device;
    failParcelAt = 1;
    EXPECT_EQ(NetworkDdkDriverDispatch(&client, 17, nullptr, nullptr), HDF_ERR_INVALID_PARAM);
    parcelCalls = 0;
    failParcelAt = 2;
    EXPECT_EQ(NetworkDdkDriverDispatch(&client, 17, nullptr, nullptr), HDF_ERR_INVALID_PARAM);
    parcelCalls = 0;
    failParcelAt = 0;
    EXPECT_EQ(NetworkDdkDriverDispatch(&client, 17, nullptr, nullptr), 73);
    ASSERT_NE(remote, nullptr);
    EXPECT_EQ(remote->calls, 1);
    EXPECT_EQ(remote->command, 17U);
}
} // namespace
