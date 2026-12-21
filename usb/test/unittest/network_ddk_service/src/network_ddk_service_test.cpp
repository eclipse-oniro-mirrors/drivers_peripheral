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

#include "ipc_skeleton.h"
#include "network_service_test_support.h"
#include "usb_ddk_permission.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <future>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <shared_mutex>
#define private public
#include "network_ddk_service.h"
#undef private
namespace OHOS {
inline int serviceTestPid = 100;
class NetworkTestIdentity {
  public:
    static int GetCallingPid() {
        return serviceTestPid;
    }
};
} // namespace OHOS
namespace OHOS::HDI::Usb::Ddk {
inline bool serviceTestPermission = true;
class NetworkTestPermission {
  public:
    static bool VerifyPermission(const std::string &) {
        return serviceTestPermission;
    }
};
} // namespace OHOS::HDI::Usb::Ddk
#define DdkPermissionManager NetworkTestPermission
#define IPCSkeleton NetworkTestIdentity
#define private public
#define LinuxNetworkOsAdapter ServiceTestAdapter
#include "network_ddk_service.cpp"
#include "network_service_config.cpp"
#include "network_service_tx.cpp"
#include "network_service_rx.cpp"
#undef LinuxNetworkOsAdapter
#undef private
#undef IPCSkeleton
#undef DdkPermissionManager
// 线程局部故障点仅用于精确验证生产代码的内存失败返回及资源回收。
thread_local int serviceAllocationCountdown = -1;
void *operator new(size_t size) {
    if (serviceAllocationCountdown >= 0 && serviceAllocationCountdown-- == 0) {
        serviceAllocationCountdown = -1;
        throw std::bad_alloc();
    }
    if (void *value = std::malloc(size ? size : 1))
        return value;
    throw std::bad_alloc();
}
void operator delete(void *value) noexcept {
    std::free(value);
}
void operator delete(void *value, size_t) noexcept {
    std::free(value);
}
using namespace testing;
using namespace testing::ext;
using namespace OHOS::HDI::Usb::NetworkDdk::V1_0;
#ifndef HWTEST_F
#define HWTEST_F(fixture, name, size) TEST_F(fixture, name)
#endif
class NetworkDdkServiceTest : public testing::Test {};
// 收集当前逐帧解析接口的实际输出，验证完整帧及失败前已交付的帧。
static bool CollectNcmFrames(const uint8_t *data, uint32_t size, std::vector<std::vector<uint8_t>> &frames)
{
    frames.clear();
    return VisitNcmFrames(data, size, UINT16_MAX, [&](const uint8_t *frame, uint32_t length) {
        frames.emplace_back(frame, frame + length);
    });
}

// 在失败或异常返回时先放行测试回调，再注销线程并回收设备。
class ServiceScopeExit {
  public:
    explicit ServiceScopeExit(std::function<void()> cleanup) : cleanup_(std::move(cleanup)) {}
    ~ServiceScopeExit() {
        cleanup_();
    }

  private:
    std::function<void()> cleanup_;
};

namespace serviceRegression {

using namespace OHOS::HDI::Usb::NetworkDdk::V1_0;
using OHOS::sptr;

#define CHECK(x) EXPECT_TRUE(x)
template <class F> void Wait(F f) {
    auto end = std::chrono::steady_clock::now() + std::chrono::seconds(4);
    while (!f()) {
        if (std::chrono::steady_clock::now() >= end)
            throw std::runtime_error("等待服务状态超时");
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

class FakeAdapter : public ServiceTestAdapter {
  public:
    std::mutex mutex;
    std::condition_variable changed;
    std::deque<std::vector<uint8_t>> incoming;
    EcmLinkCallback listener = nullptr;
    void *context = nullptr;
    bool notify = true;
    int closeFailures = 0;
    int opens = 0;
    int writes = 0;
    int writeError = 0;
    int writeNative = 0;
    bool shortWrite = false;

    int32_t OpenDevice(uint32_t, uint32_t, int32_t &fd, AdapterNetDeviceInfo *info) override {
        ++opens;
        fd = 20;
        info->protocol = 0;
        info->maxFrameSize = 1514;
        info->maxSegmentSize = 1500;
        info->notificationSupported = notify;
        info->controlInterface = 3;
        info->dataInterface = 7;
        return 0;
    }
    int32_t CloseDevice(int32_t) override {
        if (closeFailures-- > 0) {
            return NETWORK_DDK_IO_ERROR;
        }
        listener = nullptr;
        return 0;
    }
    int32_t StartDevice(int32_t, uint32_t) override {
        return 0;
    }
    int32_t StopDevice(int32_t) override {
        return 0;
    }
    int32_t QueryCapabilities(int32_t, uint32_t, uint32_t &caps) override {
        caps = 0x0e;
        return 0;
    }
    int32_t SetEcmLinkCallback(int32_t, EcmLinkCallback cb, void *ctx) override {
        listener = cb;
        context = ctx;
        if (cb) {
            cb(ctx, {});
        }
        return 0;
    }
    int32_t GetMaxRxBufferSize(int32_t, uint32_t &size) override {
        size = 1536;
        return 0;
    }
    int32_t SetPacketFilter(int32_t, uint16_t, int32_t *native = nullptr) override {
        if (native)
            *native = 0;
        return 0;
    }
    int32_t SetMulticastFilter(int32_t, const uint8_t *, uint32_t, int32_t *native = nullptr) override {
        if (native)
            *native = 0;
        return 0;
    }
    int32_t SetTxTerminationMode(int32_t, uint32_t) override {
        return 0;
    }
    int32_t BulkWrite(int32_t, const uint8_t *, uint32_t len, int32_t &sent, uint32_t,
                      int32_t *native = nullptr) override {
        ++writes;
        sent = shortWrite ? static_cast<int32_t>(len) - 1 : static_cast<int32_t>(len);
        if (native)
            *native = writeNative;
        return writeError;
    }
    int32_t BulkRead(int32_t, uint8_t *data, uint32_t capacity, int32_t &received, uint32_t) override {
        std::unique_lock<std::mutex> lock(mutex);
        changed.wait_for(lock, std::chrono::milliseconds(10), [&] { return !incoming.empty(); });
        received = 0;
        if (incoming.empty())
            return NETWORK_DDK_TIMEOUT;
        auto frame = std::move(incoming.front());
        incoming.pop_front();
        if (frame.size() > capacity) {
            ADD_FAILURE() << "接收替身载荷超过服务提供的缓冲容量";
            return HDF_ERR_IO;
        }
        std::copy(frame.begin(), frame.end(), data);
        received = static_cast<int32_t>(frame.size());
        return 0;
    }
    void Push(unsigned id, size_t size = 14) {
        std::lock_guard<std::mutex> lock(mutex);
        incoming.emplace_back(size, static_cast<uint8_t>(id));
        changed.notify_all();
    }
    void State(uint32_t link, uint32_t monitor = 0) {
        ASSERT_NE(listener, nullptr);
        listener(context, {link, monitor});
    }
};

void RunRegression() {
    auto adapter = std::make_shared<FakeAdapter>();
    NetworkDdkService service(adapter);
    NetworkDdkDevice dev{};
    uint32_t maximum = 0;
    bool running = false;
    std::vector<uint8_t> batch;
    std::vector<uint32_t> lengths;
    uint32_t result = 0;
    ServiceScopeExit cleanup([&] {
        service.UnsubscribeRx(dev);
        service.UnsubscribeLink(dev);
        service.Shutdown();
    });
    CHECK(service.Init() == 0);
    CHECK(service.Open(1, dev, maximum) == 0);
    CHECK(maximum == 1514);
    NetworkLinkStateInfo state{};
    CHECK(service.GetLinkState(dev, state) == 0);
    CHECK(state.linkState == 2 && state.monitorState == 0);
    CHECK(service.SetPacketFilter(dev, 0xffff) == 0);
    CHECK(service.SetMulticastFilter(dev, {}, 0) == 0);
    CHECK(service.SetTxTerminationMode(dev, 1) == 0);
    CHECK(service.SubscribeRx(dev, running) == 0 && !running);
    CHECK(service.SubscribeRx(dev, running) == NETWORK_DDK_DEVICE_BUSY);
    CHECK(service.Start(dev) == 0);
    CHECK(service.SetTxTerminationMode(dev, 0) == NETWORK_DDK_DEVICE_BUSY);
    std::vector<uint8_t> frame(14);
    int32_t sent = 99;
    CHECK(service.Send(dev, frame, 13, sent) == NETWORK_DDK_INVALID_PARAMETER && sent == 0 && adapter->writes == 0);
    CHECK(service.Send(dev, std::vector<uint8_t>(1515), 1515, sent) == NETWORK_DDK_INVALID_PARAMETER &&
          adapter->writes == 0);
    CHECK(service.Send(dev, frame, 14, sent) == 0 && sent == 14); // 未知链路状态下允许发送以太网帧。
    adapter->shortWrite = true;
    CHECK(service.Send(dev, frame, 14, sent) == NETWORK_DDK_IO_ERROR && sent == 0);
    NetworkErrorDetail error{};
    CHECK(service.GetLastError(dev, error) == 0 && error.nativeError == 0);
    adapter->shortWrite = false;
    adapter->writeError = NETWORK_DDK_TIMEOUT;
    adapter->writeNative = 110;
    CHECK(service.Send(dev, frame, 14, sent) == NETWORK_DDK_TIMEOUT && sent == 0);
    adapter->writeError = 0;
    adapter->writeNative = 0;
    CHECK(service.Send(dev, frame, 14, sent) == 0);
    CHECK(service.GetLastError(dev, error) == 0 && error.nativeError == 110 && error.errorCode == NETWORK_DDK_TIMEOUT);
    adapter->Push(250);
    CHECK(service.ReadRxWait(dev, batch, lengths, result) == 0);
    CHECK(result == NETWORK_READ_READY && lengths.size() == 1 && batch.size() == 14 && batch[0] == 250);
    for (unsigned i = 0; i < 300; ++i)
        adapter->Push(i);
    NetworkStats stats{};
    Wait([&] {
        EXPECT_EQ(service.GetStats(dev, stats), 0);
        return stats.rxPackets == 301;
    });
    CHECK(stats.rxDropped == 44 && stats.rxBytes == 301 * 14 && stats.txPackets == 2 && stats.txBytes == 28 &&
          stats.txErrors == 2 && stats.txDropped == 0);
    CHECK(service.ReadRxWait(dev, batch, lengths, result) == 0);
    CHECK(result == NETWORK_READ_READY && lengths.size() == 32 && batch.size() == 32 * 14);
    CHECK(batch.front() == 0 && batch.back() == 31);
    CHECK(service.Stop(dev) == 0);
    CHECK(service.ReadRxWait(dev, batch, lengths, result) == 0);
    CHECK(result == NETWORK_READ_STOPPED && batch.empty() && lengths.empty());
    CHECK(service.SubscribeRx(dev, running) == NETWORK_DDK_DEVICE_BUSY); // Stop 保留原有接收注册。
    CHECK(service.SetTxTerminationMode(dev, 0) == 0);
    CHECK(service.Start(dev) == 0);
    adapter->Push(99, 13);
    adapter->Push(98, 0);
    adapter->Push(97);
    Wait([&] {
        EXPECT_EQ(service.GetStats(dev, stats), 0);
        return stats.rxErrors == 1 && stats.rxPackets == 302;
    });
    CHECK(stats.rxPackets == 302 && stats.rxBytes == 302 * 14 && stats.rxDropped == 44);
    CHECK(service.GetLastError(dev, error) == 0 &&
          error.nativeError == 110); // 后台接收错误保留同步操作的原生错误记录。
    CHECK(service.Stop(dev) == 0);
    CHECK(service.UnsubscribeRx(dev) == 0);
    uint32_t event = 0;
    CHECK(service.SubscribeLink(dev) == 0);
    CHECK(service.SubscribeLink(dev) == NETWORK_DDK_DEVICE_BUSY);
    adapter->State(1);
    adapter->State(0);
    adapter->State(1);
    CHECK(service.ReadLinkWait(dev, event, state, result) == 0);
    CHECK(result == NETWORK_READ_READY && state.linkState == 2 && event == 0);
    CHECK(service.ReadLinkWait(dev, event, state, result) == 0);
    CHECK(result == NETWORK_READ_READY && state.linkState == 1);
    CHECK(service.ReadLinkWait(dev, event, state, result) == 0 && result == NETWORK_READ_CONTINUE);
    CHECK(service.UnsubscribeLink(dev) == 0);
    CHECK(service.SubscribeLink(dev) == 0);
    adapter->State(0);
    adapter->State(2, 1);
    CHECK(service.GetLinkState(dev, state) == 0 && state.linkState == 2 && state.monitorState == 1);
    CHECK(service.ReadLinkWait(dev, event, state, result) == 0);
    CHECK(result == NETWORK_READ_READY && event == 1 && state.monitorState == 1);
    CHECK(service.UnsubscribeLink(dev) == 0);
    CHECK(service.SubscribeLink(dev) == NETWORK_DDK_IO_ERROR);
    adapter->closeFailures = 1;
    CHECK(service.Close(dev) == NETWORK_DDK_IO_ERROR);
    NetworkDdkDevice duplicate{};
    CHECK(service.Open(1, duplicate, maximum) == NETWORK_DDK_DEVICE_BUSY);
    CHECK(service.Close(dev) == 0);
    CHECK(service.Close(dev) == 0);
    adapter->notify = false;
    CHECK(service.Open(1, dev, maximum) == 0);
    CHECK(service.GetLinkState(dev, state) == NETWORK_DDK_NOT_SUPPORTED);
    CHECK(service.SubscribeLink(dev) == NETWORK_DDK_NOT_SUPPORTED);
    CHECK(service.Start(dev) == 0);
    CHECK(service.Send(dev, frame, 14, sent) == 0);
    CHECK(service.Stop(dev) == 0);
    CHECK(service.Close(dev) == 0);
    CHECK(service.Release() == 0);
}
} // namespace serviceRegression
#undef CHECK
HWTEST_F(NetworkDdkServiceTest, EcmLifecycleReceiveQueueAndCallbacks, TestSize.Level1) {
    serviceRegression::RunRegression();
}

namespace ncm_serviceRegression {
using namespace OHOS::HDI::Usb::NetworkDdk::V1_0;

#define CHECK(x) EXPECT_TRUE(x)
template <class F> void Wait(F fn) {
    auto end = std::chrono::steady_clock::now() + std::chrono::seconds(4);
    while (!fn()) {
        if (std::chrono::steady_clock::now() >= end)
            throw std::runtime_error("等待服务状态超时");
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
class Adapter : public ServiceTestAdapter {
  public:
    std::mutex mutex;
    std::condition_variable changed;
    std::deque<std::vector<uint8_t>> incoming;
    std::vector<std::vector<uint8_t>> writes;
    bool block = false, entered = false, shortWrite = false, closed = false;
    int starts = 0, stops = 0;
    EcmLinkCallback link = nullptr;
    void *linkContext = nullptr;
    int32_t OpenDevice(uint32_t, uint32_t, int32_t &fd, AdapterNetDeviceInfo *info) override {
        fd = 20;
        info->protocol = 1;
        info->maxFrameSize = 1514;
        info->maxSegmentSize = 1500;
        info->notificationSupported = true;
        info->ncm.rxMaxSize = 16384;
        info->ncm.txMaxSize = 16384;
        info->ncm.deviceOutMaxSize = 32768;
        info->ncm.outPacket = 512;
        info->ncm.maxDatagrams = 4;
        return 0;
    }
    int32_t QueryCapabilities(int32_t, uint32_t, uint32_t &caps) override {
        caps = 0x0e;
        return 0;
    }
    int32_t SetEcmLinkCallback(int32_t, EcmLinkCallback cb, void *ctx) override {
        link = cb;
        linkContext = ctx;
        if (cb)
            cb(ctx, {});
        return 0;
    }
    int32_t StartDevice(int32_t, uint32_t) override {
        ++starts;
        return 0;
    }
    int32_t StopDevice(int32_t) override {
        ++stops;
        return 0;
    }
    int32_t CloseDevice(int32_t) override {
        closed = true;
        link = nullptr;
        return 0;
    }
    int32_t GetMaxRxBufferSize(int32_t, uint32_t &size) override {
        size = 16384;
        return 0;
    }
    int32_t BulkWrite(int32_t, const uint8_t *data, uint32_t len, int32_t &sent, uint32_t,
                      int32_t *native = nullptr) override {
        std::unique_lock<std::mutex> lock(mutex);
        writes.emplace_back(data, data + len);
        entered = true;
        changed.notify_all();
        changed.wait(lock, [&] { return !block; });
        sent = static_cast<int32_t>(len) - (shortWrite ? 1 : 0);
        if (native)
            *native = 0;
        return 0;
    }
    int32_t BulkRead(int32_t, uint8_t *data, uint32_t size, int32_t &received, uint32_t) override {
        std::unique_lock<std::mutex> lock(mutex);
        changed.wait_for(lock, std::chrono::milliseconds(5), [&] { return !incoming.empty(); });
        received = 0;
        if (incoming.empty())
            return NETWORK_DDK_TIMEOUT;
        auto frame = std::move(incoming.front());
        incoming.pop_front();
        if (frame.size() > size) {
            ADD_FAILURE() << "NCM 接收替身载荷超过服务提供的缓冲容量";
            return HDF_ERR_IO;
        }
        std::copy(frame.begin(), frame.end(), data);
        received = static_cast<int32_t>(frame.size());
        return 0;
    }
    void Push(std::vector<uint8_t> frame) {
        std::lock_guard<std::mutex> lock(mutex);
        incoming.push_back(std::move(frame));
        changed.notify_all();
    }
    bool Entered() {
        std::lock_guard<std::mutex> lock(mutex);
        return entered;
    }
    size_t Writes() {
        std::lock_guard<std::mutex> lock(mutex);
        return writes.size();
    }
    void ReleaseWrite() {
        std::lock_guard<std::mutex> lock(mutex);
        block = false;
        changed.notify_all();
    }
};
static void Service() {
    auto adapter = std::make_shared<Adapter>();
    NetworkDdkService service(adapter);
    NetworkDdkDevice dev{};
    uint32_t maximum = 0;
    std::future<int32_t> stopping;
    ServiceScopeExit cleanup([&] {
        adapter->ReleaseWrite();
        if (stopping.valid()) {
            stopping.wait();
        }
        service.UnsubscribeRx(dev);
        service.Shutdown();
    });
    CHECK(service.Init() == 0);
    CHECK(service.Open(1, dev, maximum) == 0);
    CHECK(maximum == 1514);
    NetworkDeviceInfo info{};
    CHECK(service.GetDeviceInfo(dev, info) == 0 && info.maxSegmentSize == 1500);
    uint32_t mtu = 0;
    CHECK(service.GetMtu(dev, mtu) == 0 && mtu == 1500);
    NetworkLinkStateInfo state{};
    CHECK(service.GetLinkState(dev, state) == 0 && state.linkState == 2 && state.monitorState == 0);
    CHECK(service.Start(dev) == 0);
    CHECK(service.Start(dev) == 0 && adapter->starts == 1);
    std::vector<uint8_t> frame(982, 0x41);
    int32_t accepted = 0;
    adapter->block = true;
    CHECK(service.Send(dev, frame, 982, accepted) == 0 && accepted == 982);
    Wait([&] { return adapter->Entered(); });
    NetworkStats stats{};
    CHECK(service.GetStats(dev, stats) == 0 && stats.txPackets == 0 && stats.txBytes == 0);
    std::vector<uint8_t> small(14, 0x12);
    for (int i = 0; i < 256; ++i)
        CHECK(service.Send(dev, small, 14, accepted) == 0 && accepted == 14);
    CHECK(service.Send(dev, small, 14, accepted) == NETWORK_DDK_DEVICE_BUSY && accepted == 0);
    auto impl = service.FindDevice(dev.deviceId);
    ASSERT_NE(impl, nullptr);
    stopping = std::async(std::launch::async, [&] { return service.Stop(dev); });
    Wait([&] {
        std::lock_guard<std::mutex> lock(impl->txMutex);
        return !impl->txAccepting;
    });
    CHECK(stopping.wait_for(std::chrono::milliseconds(25)) == std::future_status::timeout);
    CHECK(service.Send(dev, small, 14, accepted) == NETWORK_DDK_DEVICE_CLOSED && accepted == 0);
    adapter->ReleaseWrite();
    CHECK(stopping.get() == 0);
    ASSERT_EQ(adapter->Writes(), 1u);
    ASSERT_GE(adapter->writes[0].size(), 12u);
    CHECK(adapter->writes[0].size() == 1025 && ReadU16LE(adapter->writes[0].data() + 8) == 1025);
    CHECK(service.GetStats(dev, stats) == 0 && stats.txPackets == 1 && stats.txBytes == 982 && stats.txDropped == 256 &&
          stats.txErrors == 0);
    CHECK(service.Start(dev) == 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    CHECK(adapter->Writes() == 1);
    adapter->shortWrite = true;
    CHECK(service.Send(dev, small, 14, accepted) == 0);
    Wait([&] {
        EXPECT_EQ(service.GetStats(dev, stats), 0);
        return stats.txErrors == 1;
    });
    CHECK(stats.txDropped == 257 && stats.txPackets == 1);
    auto proto = std::make_shared<NetworkServiceImpl>();
    proto->ntbOutMaxSize = 16384;
    proto->ntbMaxDatagrams = 4;
    std::vector<uint8_t> eth(60, 0x33);
    auto ntb = EncapsulateNtb({eth, eth}, proto);
    bool running = false;
    auto receive = [&](size_t count) {
        uint32_t state = 0;
        std::vector<uint8_t> batch;
        std::vector<uint32_t> lengths;
        CHECK(service.ReadRxWait(dev, batch, lengths, state) == 0);
        CHECK(state == NETWORK_READ_READY && lengths == std::vector<uint32_t>(count, 60));
        CHECK(batch.size() == count * 60);
    };
    CHECK(service.SubscribeRx(dev, running) == 0 && running);
    CHECK(service.SubscribeRx(dev, running) == NETWORK_DDK_DEVICE_BUSY);
    adapter->Push(ntb.first);
    receive(2);
    CHECK(service.Stop(dev) == 0);
    CHECK(service.Start(dev) == 0);
    adapter->Push(ntb.first);
    receive(2);
    auto bad = ntb.first;
    WriteU16LE(bad.data() + ReadU16LE(bad.data() + 10) + 12, 0xfff0);
    adapter->Push(bad);
    Wait([&] {
        EXPECT_EQ(service.GetStats(dev, stats), 0);
        return stats.rxErrors == 1;
    });
    receive(1);
    CHECK(stats.rxPackets == 5);
    std::vector<uint8_t> oversized(1515, 0x44);
    auto oversizedNtb = EncapsulateNtb({oversized}, proto);
    adapter->Push(oversizedNtb.first);
    Wait([&] {
        EXPECT_EQ(service.GetStats(dev, stats), 0);
        return stats.rxErrors == 2;
    });
    CHECK(stats.rxPackets == 5 && stats.rxDropped == 0);
    CHECK(service.UnsubscribeRx(dev) == 0);
    CHECK(service.Close(dev) == 0 && adapter->closed);
    CHECK(service.Release() == 0);
}
void RunRegression() {
    auto impl = std::make_shared<NetworkServiceImpl>();
    impl->ntbOutMaxSize = 16384;
    impl->ntbOutAlignment = 4;
    std::vector<uint8_t> frame(60, 0x41);
    auto block = EncapsulateNtb({frame}, impl);
    CHECK(block.second == 1);
    CHECK(ReadU16LE(block.first.data() + ReadU16LE(block.first.data() + 10) + 4) == 16);
    std::vector<std::vector<uint8_t>> frames;
    CollectNcmFrames(block.first.data(), static_cast<uint32_t>(block.first.size()), frames);
    CHECK(frames.size() == 1 && frames[0] == frame);
    CHECK((ReadU16LE(block.first.data() + ReadU16LE(block.first.data() + 10) + 8) + 14) % 4 == 0);
    for (unsigned alignment : {4u, 8u, 16u}) {
        impl->ntbOutAlignment = static_cast<uint16_t>(alignment);
        impl->ntbOutDivisor = 8;
        impl->ntbOutRemainder = 3;
        auto multi = EncapsulateNtb({frame, frame, frame}, impl);
        CHECK(multi.second == 3);
        auto ndp = ReadU16LE(multi.first.data() + 10);
        CHECK(ndp % alignment == 0 && ReadU16LE(multi.first.data() + ndp + 4) == 24);
        for (unsigned i = 0; i < 3; ++i)
            CHECK((ReadU16LE(multi.first.data() + ndp + 8 + i * 4) + 14) % 8 == 3);
        CHECK(CollectNcmFrames(multi.first.data(), static_cast<uint32_t>(multi.first.size()), frames) &&
              frames.size() == 3);
        WriteU16LE(multi.first.data() + 8, 20); // 解析以实际接收容量约束帧访问范围。
        CHECK(CollectNcmFrames(multi.first.data(), static_cast<uint32_t>(multi.first.size()), frames) &&
              frames.size() == 3);
    }
    std::vector<uint8_t> chain(300, 0);
    WriteU32LE(chain.data(), NTH16_SIGNATURE);
    WriteU16LE(chain.data() + 8, 300);
    WriteU16LE(chain.data() + 10, 120);
    for (unsigned ndp : {120u, 40u}) {
        WriteU32LE(chain.data() + ndp, NDP16_SIGNATURE);
        WriteU16LE(chain.data() + ndp + 4, 16);
        WriteU16LE(chain.data() + ndp + 8, static_cast<uint16_t>(ndp == 120 ? 200 : 220));
        WriteU16LE(chain.data() + ndp + 10, 14);
    }
    WriteU16LE(chain.data() + 126, 40);
    CHECK(CollectNcmFrames(chain.data(), 300, frames) && frames.size() == 2);
    WriteU16LE(chain.data() + 46, 120);
    CHECK(!CollectNcmFrames(chain.data(), 300, frames) && frames.size() == 2);
    WriteU16LE(chain.data() + 46, 0);
    WriteU16LE(chain.data() + 50, 400);
    CHECK(!CollectNcmFrames(chain.data(), 300, frames) && frames.size() == 1);
    std::vector<uint8_t> noEnd(100, 0);
    WriteU32LE(noEnd.data(), NTH16_SIGNATURE);
    WriteU16LE(noEnd.data() + 8, 100);
    WriteU16LE(noEnd.data() + 10, 12);
    WriteU32LE(noEnd.data() + 12, NDP16_SIGNATURE);
    WriteU16LE(noEnd.data() + 16, 16);
    WriteU16LE(noEnd.data() + 20, 40);
    WriteU16LE(noEnd.data() + 22, 14);
    WriteU16LE(noEnd.data() + 24, 60);
    WriteU16LE(noEnd.data() + 26, 14);
    CHECK(!CollectNcmFrames(noEnd.data(), 100, frames) && frames.size() == 1);
    Service();
}
} // namespace ncm_serviceRegression
#undef CHECK
HWTEST_F(NetworkDdkServiceTest, NcmEncapsulationAndQueuedSend, TestSize.Level1) {
    ncm_serviceRegression::RunRegression();
}

namespace {
// 每个测试独立拥有设备和适配层，结束前回收真实工作线程。
class ServiceFixture : public testing::Test {
  public:
    std::shared_ptr<ServiceTestAdapter> adapter = std::make_shared<ServiceTestAdapter>();
    NetworkDdkService service{adapter};
    NetworkDdkDevice dev{};
    uint32_t maximum = 0;
    void SetUp() override {
        OHOS::serviceTestPid = 100;
        OHOS::HDI::Usb::Ddk::serviceTestPermission = true;
    }
    void TearDown() override {
        OHOS::serviceTestPid = 100;
        OHOS::HDI::Usb::Ddk::serviceTestPermission = true;
        service.UnsubscribeRx(dev);
        service.UnsubscribeLink(dev);
        adapter->stopResult = 0;
        adapter->closeResult = 0;
        service.Shutdown();
    }
    void Open(uint32_t protocol = 0) {
        adapter->protocol = protocol;
        ASSERT_EQ(service.Open(1, dev, maximum), 0);
    }
    std::shared_ptr<NetworkServiceImpl> Impl() {
        return service.FindDevice(dev.deviceId);
    }
    std::vector<int> Results() {
        uint32_t v = 0;
        int32_t n = 0;
        std::vector<uint8_t> b(14), out;
        NetworkStats stats{};
        NetworkDeviceInfo info{};
        NetworkErrorDetail error{};
        NetworkLinkStateInfo link{};
        return { service.Start(dev), service.Stop(dev), service.GetProtocol(dev, v), service.GetDeviceInfo(dev, info),
            service.GetCapabilities(dev, v), service.GetMacAddr(dev, out), service.SetMacAddr(dev, b),
            service.GetMtu(dev, v), service.GetLinkState(dev, link), service.SetPacketFilter(dev, 0),
            service.SetMulticastFilter(dev, {}, 0), service.Send(dev, b, 14, n), service.UnsubscribeRx(dev),
            service.UnsubscribeLink(dev), service.GetStats(dev, stats), service.GetLastError(dev, error),
            service.SetTxTerminationMode(dev, 0), service.SendVendorRequest(dev, 0x40, 0, 0, 0, {}, 0, out, n) };
    }
};
HWTEST_F(ServiceFixture, PermissionGatesEveryPublicEntry, TestSize.Level1) {
    Open();
    OHOS::HDI::Usb::Ddk::serviceTestPermission = false;
    for (auto result : Results())
        EXPECT_EQ(result, NETWORK_DDK_NO_PERM);
    EXPECT_EQ(service.Init(), NETWORK_DDK_NO_PERM);
    EXPECT_EQ(service.Release(), NETWORK_DDK_NO_PERM);
    EXPECT_EQ(service.Open(2, dev, maximum), NETWORK_DDK_NO_PERM);
    EXPECT_EQ(service.Close(dev), NETWORK_DDK_NO_PERM);
}
HWTEST_F(ServiceFixture, MissingDeviceAndOwnerAreRejected, TestSize.Level1) {
    dev.deviceId = 44;
    for (auto result : Results())
        EXPECT_EQ(result, NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service.Close(dev), 0);
    Open();
    OHOS::serviceTestPid = 101;
    for (auto result : Results())
        EXPECT_EQ(result, NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service.Close(dev), 0);
    EXPECT_NE(service.FindDevice(1), nullptr);
    OHOS::serviceTestPid = 0;
    NetworkDdkDevice other{};
    EXPECT_EQ(service.Open(2, other, maximum), NETWORK_DDK_NO_PERM);
    OHOS::serviceTestPid = 100;
    Impl()->isOpen = false;
    EXPECT_EQ(service.GetImpl(1), nullptr);
    Impl()->isOpen = true;
    Impl()->isClosing = true;
    EXPECT_EQ(service.GetImpl(1), nullptr);
}
HWTEST_F(ServiceFixture, LifecycleErrorAndCloseProgress, TestSize.Level1) {
    std::unique_ptr<INetworkPeripheralDdk> factory(NetworkDdkImplGetInstance());
    ASSERT_NE(factory, nullptr);
    EXPECT_EQ(factory->Init(), 0);
    EXPECT_EQ(factory->Release(), 0);
    serviceAllocationCountdown = 0;
    auto *failedFactory = NetworkDdkImplGetInstance();
    serviceAllocationCountdown = -1;
    EXPECT_EQ(failedFactory, nullptr);
    delete failedFactory;
    auto stopped = std::make_shared<NetworkServiceImpl>();
    stopped->rxPollActive = true;
    stopped->StopRxPoll();
    EXPECT_FALSE(stopped->rxPollActive);
    NetworkDdkService missing(nullptr);
    EXPECT_FALSE(missing.IsReady());
    EXPECT_EQ(missing.Init(), NETWORK_DDK_INIT_ERROR);
    missing.Shutdown();
    Open();
    adapter->startResult = HDF_ERR_TIMEOUT;
    EXPECT_EQ(service.Start(dev), NETWORK_DDK_TIMEOUT);
    adapter->startResult = 0;
    ASSERT_EQ(service.Start(dev), 0);
    EXPECT_EQ(service.Start(dev), 0);
    adapter->stopResult = HDF_ERR_IO;
    EXPECT_EQ(service.Stop(dev), NETWORK_DDK_IO_ERROR);
    EXPECT_EQ(service.Close(dev), NETWORK_DDK_IO_ERROR);
    EXPECT_TRUE(Impl()->isClosing);
    EXPECT_EQ(service.Open(1, dev, maximum), NETWORK_DDK_DEVICE_BUSY);
    adapter->stopResult = 0;
    adapter->closeResult = HDF_ERR_TIMEOUT;
    EXPECT_EQ(service.Close(dev), NETWORK_DDK_TIMEOUT);
    service.Shutdown();
    EXPECT_NE(service.FindDevice(1), nullptr);
    adapter->closeResult = 0;
    EXPECT_EQ(service.Close(dev), 0);
    EXPECT_EQ(service.Close(dev), 0);
    Open();
    EXPECT_EQ(service.Stop(dev), 0);
    Impl()->isOpen = false;
    Impl()->netFd = -1;
    EXPECT_EQ(service.Close(dev), 0);
}
HWTEST_F(ServiceFixture, OpenFailuresReleaseOrRetainResources, TestSize.Level1) {
    adapter->openResult = HDF_ERR_IO;
    adapter->openFd = -1;
    EXPECT_EQ(service.Open(1, dev, maximum), HDF_ERR_IO);
    EXPECT_EQ(service.FindDevice(1), nullptr);
    adapter->openFd = 20;
    EXPECT_EQ(service.Open(1, dev, maximum), HDF_ERR_IO);
    EXPECT_NE(service.FindDevice(1), nullptr);
    dev.deviceId = 1;
    EXPECT_EQ(service.Close(dev), 0);
    adapter->openResult = 0;
    adapter->capResult = HDF_ERR_TIMEOUT;
    EXPECT_EQ(service.Open(1, dev, maximum), NETWORK_DDK_TIMEOUT);
    EXPECT_EQ(service.FindDevice(1), nullptr);
    adapter->capResult = 0;
    adapter->linkResult = HDF_ERR_IO;
    EXPECT_EQ(service.Open(1, dev, maximum), NETWORK_DDK_IO_ERROR);
    adapter->closeResult = HDF_ERR_IO;
    EXPECT_EQ(service.Open(1, dev, maximum), NETWORK_DDK_IO_ERROR);
    EXPECT_NE(service.FindDevice(1), nullptr);
}
HWTEST_F(ServiceFixture, FiltersValidateCapabilityLengthAndNativeError, TestSize.Level1) {
    Open();
    auto impl = Impl();
    std::vector<uint8_t> mac{2, 3, 4, 5, 6, 7}, empty;
    EXPECT_EQ(service.SetMacAddr(dev, empty), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(service.SetMulticastFilter(dev, {}, 65), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(service.SetMulticastFilter(dev, {}, 1), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(service.SetMulticastFilter(dev, {1}, 1), NETWORK_DDK_INVALID_PARAMETER);
    impl->capabilities = 0;
    EXPECT_EQ(service.SetMacAddr(dev, mac), NETWORK_DDK_NOT_SUPPORTED);
    EXPECT_EQ(service.SetPacketFilter(dev, 0), NETWORK_DDK_NOT_SUPPORTED);
    EXPECT_EQ(service.SetMulticastFilter(dev, {}, 0), NETWORK_DDK_NOT_SUPPORTED);
    impl->capabilities = 15;
    adapter->macResult = HDF_ERR_IO;
    EXPECT_EQ(service.SetMacAddr(dev, mac), NETWORK_DDK_IO_ERROR);
    adapter->macResult = 0;
    EXPECT_EQ(service.SetMacAddr(dev, mac), 0);
    EXPECT_EQ(service.GetMacAddr(dev, empty), 0);
    EXPECT_EQ(empty, mac);
    adapter->filterResult = HDF_ERR_TIMEOUT;
    EXPECT_EQ(service.SetPacketFilter(dev, 1), NETWORK_DDK_TIMEOUT);
    NetworkErrorDetail detail{};
    EXPECT_EQ(service.GetLastError(dev, detail), 0);
    EXPECT_EQ(detail.nativeError, 110);
    adapter->multiResult = HDF_ERR_IO;
    EXPECT_EQ(service.SetMulticastFilter(dev, mac, 1), NETWORK_DDK_IO_ERROR);
    adapter->multiResult = 0;
    EXPECT_EQ(service.SetMulticastFilter(dev, mac, 1), 0);
    EXPECT_EQ(service.SetMulticastFilter(dev, {}, 0), 0);
    EXPECT_EQ(service.SetTxTerminationMode(dev, 2), NETWORK_DDK_INVALID_PARAMETER);
    adapter->terminationResult = HDF_ERR_IO;
    EXPECT_EQ(service.SetTxTerminationMode(dev, 1), NETWORK_DDK_IO_ERROR);
    adapter->terminationResult = 0;
    EXPECT_EQ(service.SetTxTerminationMode(dev, 1), 0);
    EXPECT_EQ(impl->txTerminationMode, 1u);
}
HWTEST_F(ServiceFixture, NcmMacFailureBlocksBusinessAndPreservesDiagnostics, TestSize.Level1) {
    Open(1);
    std::vector<uint8_t> mac{2, 3, 4, 5, 6, 7};
    ASSERT_EQ(service.Start(dev), 0);
    EXPECT_EQ(service.SetMacAddr(dev, mac), NETWORK_DDK_DEVICE_BUSY);
    ASSERT_EQ(service.Stop(dev), 0);
    Impl()->ntbSequence = 45;
    EXPECT_EQ(service.SetMacAddr(dev, mac), 0);
    EXPECT_EQ(Impl()->ntbSequence, 0);
    adapter->macResult = HDF_ERR_NOT_SUPPORT;
    EXPECT_EQ(service.SetMacAddr(dev, mac), NETWORK_DDK_NOT_SUPPORTED);
    EXPECT_FALSE(Impl()->macReconfigurationFailed);
    adapter->partialMac = true;
    adapter->macResult = HDF_ERR_TIMEOUT;
    EXPECT_EQ(service.SetMacAddr(dev, mac), NETWORK_DDK_TIMEOUT);
    EXPECT_TRUE(Impl()->macReconfigurationFailed);
    uint32_t value = 0;
    NetworkDeviceInfo info{};
    NetworkStats stats{};
    NetworkErrorDetail error{};
    std::vector<uint8_t> out;
    EXPECT_EQ(service.GetProtocol(dev, value), 0);
    EXPECT_EQ(value, 1u);
    EXPECT_EQ(service.GetCapabilities(dev, value), 0);
    EXPECT_EQ(service.GetStats(dev, stats), 0);
    EXPECT_EQ(service.GetLastError(dev, error), 0);
    EXPECT_EQ(error.nativeError, 110);
    EXPECT_NE(error.description.find("NCM MAC reconfiguration"), std::string::npos);
    EXPECT_EQ(service.GetMtu(dev, value), 0);
    EXPECT_EQ(service.GetDeviceInfo(dev, info), NETWORK_DDK_IO_ERROR);
    EXPECT_EQ(service.GetMacAddr(dev, out), NETWORK_DDK_IO_ERROR);
    EXPECT_EQ(service.SetMacAddr(dev, mac), NETWORK_DDK_IO_ERROR);
    EXPECT_EQ(service.Start(dev), NETWORK_DDK_IO_ERROR);
    int32_t n = 99;
    EXPECT_EQ(service.Send(dev, std::vector<uint8_t>(14), 14, n), NETWORK_DDK_IO_ERROR);
    EXPECT_EQ(n, 0);
    EXPECT_EQ(service.SetPacketFilter(dev, 0), NETWORK_DDK_IO_ERROR);
    EXPECT_EQ(service.SetMulticastFilter(dev, {}, 0), NETWORK_DDK_IO_ERROR);
    EXPECT_EQ(service.SetTxTerminationMode(dev, 0), NETWORK_DDK_IO_ERROR);
    EXPECT_EQ(service.SendVendorRequest(dev, 0x40, 0, 0, 0, {}, 0, out, n), NETWORK_DDK_IO_ERROR);
    bool running = false;
    EXPECT_EQ(service.SubscribeRx(dev, running), NETWORK_DDK_IO_ERROR);
    EXPECT_EQ(service.SubscribeLink(dev), NETWORK_DDK_IO_ERROR);
    EXPECT_EQ(service.UnsubscribeRx(dev), 0);
    EXPECT_EQ(service.UnsubscribeLink(dev), 0);
}
HWTEST_F(ServiceFixture, VendorRequestRejectsNonVendorTypes, TestSize.Level1)
{
    Open();
    adapter->controlResult = HDF_ERR_TIMEOUT;
    for (unsigned int type = 0; type <= UINT8_MAX; ++type) {
        if ((type & 0x60) == 0x40) {
            continue;
        }
        std::vector<uint8_t> output { 99 };
        int32_t transferred = 99;
        EXPECT_EQ(service.SendVendorRequest(dev, static_cast<uint8_t>(type), 9, 0, 0, {}, 0, output, transferred),
            NETWORK_DDK_INVALID_PARAMETER)
            << type;
        EXPECT_TRUE(output.empty());
        EXPECT_EQ(transferred, 0);
    }
}
HWTEST_F(ServiceFixture, VendorTransferChecksDirectionAndRetainsNativeError, TestSize.Level1) {
    Open();
    std::vector<uint8_t> out;
    int32_t n = 0;
    EXPECT_EQ(service.SendVendorRequest(dev, 0x40, 0, 0, 0, {}, 65536, out, n), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(service.SendVendorRequest(dev, 0x40, 0, 0, 0, {}, 1, out, n), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(service.SendVendorRequest(dev, 0x40, 0, 0, 0, { 1 }, 2, out, n), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(service.SendVendorRequest(dev, 0x40, 0, 0, 0, {}, 0, out, n), 0);
    EXPECT_EQ(service.SendVendorRequest(dev, 0x40, 0, 0, 0, { 1, 2 }, 2, out, n), 0);
    EXPECT_EQ(service.SendVendorRequest(dev, 0xC0, 0, 0, 0, {}, 4, out, n), 0);
    EXPECT_EQ(out, std::vector<uint8_t>({42, 42}));
    EXPECT_EQ(service.SendVendorRequest(dev, 0xC0, 0, 0, 0, {}, 2, out, n), 0);
    EXPECT_EQ(out.size(), 2u);
    adapter->transferred = 0;
    EXPECT_EQ(service.SendVendorRequest(dev, 0xC0, 0, 0, 0, {}, 2, out, n), 0);
    EXPECT_TRUE(out.empty());
    adapter->controlResult = HDF_ERR_TIMEOUT;
    EXPECT_EQ(service.SendVendorRequest(dev, 0xC0, 0, 0, 0, {}, 2, out, n), NETWORK_DDK_TIMEOUT);
    EXPECT_EQ(Impl()->lastError.nativeError, 110);
}
HWTEST_F(ServiceFixture, SendChecksLengthStateAndMappedErrors, TestSize.Level1) {
    Open();
    std::vector<uint8_t> frame(14);
    int32_t n = 99;
    EXPECT_EQ(service.Send(dev, {}, 0, n), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(n, 0);
    EXPECT_EQ(service.Send(dev, frame, 0, n), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(service.Send(dev, frame, 15, n), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(service.Send(dev, frame, 14, n), NETWORK_DDK_DEVICE_CLOSED);
    ASSERT_EQ(service.Start(dev), 0);
    EXPECT_EQ(service.Send(dev, frame, 13, n), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(service.Send(dev, std::vector<uint8_t>(1515), 1515, n), NETWORK_DDK_INVALID_PARAMETER);
    for (int code : std::vector<int>{NETWORK_DDK_IO_ERROR, NETWORK_DDK_TIMEOUT, NETWORK_DDK_DISCONNECTED, HDF_ERR_IO}) {
        adapter->writeResult = code;
        EXPECT_EQ(service.Send(dev, frame, 14, n), NetworkDdkService::MapAdapterError(code));
        EXPECT_EQ(n, 0);
    }
    adapter->writeResult = 0;
    EXPECT_EQ(service.Send(dev, frame, 14, n), 0);
    EXPECT_EQ(n, 14);
    adapter->shortWrite = true;
    EXPECT_EQ(service.Send(dev, frame, 14, n), NETWORK_DDK_IO_ERROR);
}
HWTEST_F(ServiceFixture, ErrorMappingAndDescriptionsCoverKnownDomain, TestSize.Level1) {
    for (int code :
         {NETWORK_DDK_SUCCESS, NETWORK_DDK_NO_PERM, NETWORK_DDK_INVALID_PARAMETER, NETWORK_DDK_INIT_ERROR,
          NETWORK_DDK_INVALID_OPERATION, NETWORK_DDK_IO_ERROR, NETWORK_DDK_TIMEOUT, NETWORK_DDK_MEMORY_ERROR,
          NETWORK_DDK_SERVICE_ERROR, NETWORK_DDK_DEVICE_NOT_FOUND, NETWORK_DDK_NOT_SUPPORTED, NETWORK_DDK_DISCONNECTED,
          NETWORK_DDK_LINK_DOWN, NETWORK_DDK_DEVICE_CLOSED, NETWORK_DDK_PROTOCOL_ERROR, NETWORK_DDK_DEVICE_BUSY})
        EXPECT_STRNE(GetErrorDescription(code), "Unknown error");
    EXPECT_STREQ(GetErrorDescription(-11111), "Unknown error");
    EXPECT_EQ(NetworkDdkService::MapAdapterError(0), 0);
    EXPECT_EQ(NetworkDdkService::MapAdapterError(HDF_ERR_TIMEOUT), NETWORK_DDK_TIMEOUT);
    EXPECT_EQ(NetworkDdkService::MapAdapterError(HDF_DEV_ERR_NO_DEVICE), NETWORK_DDK_DISCONNECTED);
    EXPECT_EQ(NetworkDdkService::MapAdapterError(HDF_DEV_ERR_OP), NETWORK_DDK_IO_ERROR);
    EXPECT_EQ(NetworkDdkService::MapAdapterError(HDF_ERR_IO), NETWORK_DDK_IO_ERROR);
    EXPECT_EQ(NetworkDdkService::MapAdapterError(HDF_DEV_ERR_NODATA), NETWORK_DDK_NOT_SUPPORTED);
    EXPECT_EQ(NetworkDdkService::MapAdapterError(HDF_ERR_NOT_SUPPORT), NETWORK_DDK_NOT_SUPPORTED);
    EXPECT_EQ(NetworkDdkService::MapAdapterError(12345), 12345);
    EXPECT_EQ(NetworkDdkService::MapAdapterError(-999), NETWORK_DDK_IO_ERROR);
    Open();
    auto impl = Impl();
    adapter->capResult = HDF_ERR_IO;
    EXPECT_EQ(service.ProbeCapabilities(impl), 15u);
    impl->protocol = 1;
    EXPECT_EQ(service.ProbeCapabilities(impl), 15u);
    adapter->capResult = 0;
    EXPECT_EQ(service.ProbeCapabilities(impl), 15u);
}
HWTEST_F(ServiceFixture, RxRegistrationReportsCapacityFailureAndLinkUnsupported, TestSize.Level1) {
    adapter->notification = false;
    Open();
    NetworkLinkStateInfo link{};
    bool running = false;
    EXPECT_EQ(service.GetLinkState(dev, link), NETWORK_DDK_NOT_SUPPORTED);
    EXPECT_EQ(service.SubscribeLink(dev), NETWORK_DDK_NOT_SUPPORTED);
    adapter->capacityResult = HDF_ERR_IO;
    EXPECT_EQ(service.SubscribeRx(dev, running), NETWORK_DDK_IO_ERROR);
    adapter->capacityResult = 0;
    EXPECT_EQ(service.SubscribeRx(dev, running), 0);
    EXPECT_EQ(service.UnsubscribeRx(dev), 0);
}
} // namespace

namespace {
// 每种坏报文只改动一个边界，分别验证解析结论并经过真实接收线程。
std::vector<std::vector<uint8_t>> ParserCases() {
    auto proto = std::make_shared<NetworkServiceImpl>();
    proto->ntbOutMaxSize = 16384;
    proto->ntbMaxDatagrams = 4;
    auto good = EncapsulateNtb({std::vector<uint8_t>(60, 1), std::vector<uint8_t>(60, 2)}, proto).first;
    std::vector<std::vector<uint8_t>> cases{good, std::vector<uint8_t>(10), std::vector<uint8_t>(30)};
    auto mutate = [&](unsigned off, uint16_t value) {
        auto v = good;
        WriteU16LE(v.data() + off, value);
        cases.push_back(v);
    };
    unsigned ndp = ReadU16LE(good.data() + 10);
    mutate(8, 65535);
    mutate(10, 65535);
    mutate(10, static_cast<uint16_t>(good.size() - 4));
    mutate(ndp + 6, ndp);
    mutate(ndp + 4, 12);
    mutate(ndp + 4, 65532);
    mutate(ndp + 4, 17);
    mutate(ndp, 0);
    mutate(ndp + 8, 0);
    mutate(ndp + 10, 0);
    mutate(ndp + 8, 65535);
    mutate(ndp + 10, 65535);
    mutate(ndp + 10, 1515);
    mutate(ndp + 10, 13);
    mutate(ndp + 16, 1);
    mutate(ndp + 18, 1);
    return cases;
}
HWTEST_F(ServiceFixture, NcmParserRejectsMalformedChainsAndAcceptsBoundedFrames, TestSize.Level1) {
    std::vector<std::vector<uint8_t>> frames;
    EXPECT_FALSE(CollectNcmFrames(nullptr, 50, frames));
    auto cases = ParserCases();
    for (size_t i = 0; i < cases.size(); ++i) {
        bool valid = CollectNcmFrames(cases[i].data(), cases[i].size(), frames);
        EXPECT_EQ(valid, i == 0 || i == 3 || i == 11 || i == 12);
    }
    auto proto = std::make_shared<NetworkServiceImpl>();
    proto->ntbOutMaxSize = 20000;
    proto->ntbMaxDatagrams = 4;
    auto oversized = EncapsulateNtb({std::vector<uint8_t>(17000)}, proto).first;
    auto sink = [](const uint8_t *, uint32_t) {};
    EXPECT_FALSE(VisitNcmFrames(oversized.data(), oversized.size(), 16384, sink));
}
HWTEST_F(ServiceFixture, NcmEncoderChecksEveryCapacityAndDatagramLimit, TestSize.Level1) {
    auto impl = std::make_shared<NetworkServiceImpl>();
    std::vector<uint8_t> frame(14, 9);
    EXPECT_TRUE(EncapsulateNtb({}, impl).first.empty());
    EXPECT_TRUE(EncapsulateNtb({frame}, impl).first.empty());
    impl->ntbOutMaxSize = 65535;
    impl->ntbOutDivisor = 0;
    EXPECT_TRUE(EncapsulateNtb({frame}, impl).first.empty());
    impl->ntbOutDivisor = 4;
    impl->ntbOutAlignment = 0;
    EXPECT_TRUE(EncapsulateNtb({frame}, impl).first.empty());
    impl->ntbOutAlignment = 4;
    EXPECT_TRUE(EncapsulateNtb({{}}, impl).first.empty());
    impl->ntbOutMaxSize = 10;
    EXPECT_TRUE(EncapsulateNtb({frame}, impl).first.empty());
    impl->ntbOutMaxSize = 200;
    EXPECT_TRUE(EncapsulateNtb({std::vector<uint8_t>(100)}, impl).first.empty());
    impl->ntbOutMaxSize = 100000;
    EXPECT_TRUE(EncapsulateNtb({std::vector<uint8_t>(65535)}, impl).first.empty());
    impl->ntbOutMaxSize = 65535;
    impl->ntbMaxDatagrams = 1;
    EXPECT_EQ(EncapsulateNtb({frame, frame}, impl).second, 1u);
    impl->ntbMaxDatagrams = 41;
    EXPECT_EQ(EncapsulateNtb(std::vector<std::vector<uint8_t>>(42, frame), impl).second, 40u);
}
HWTEST_F(ServiceFixture, NcmFlushCountsRejectedBatchShortWriteAndTerminationPolicy, TestSize.Level1) {
    auto impl = std::make_shared<NetworkServiceImpl>();
    impl->protocol = 1;
    impl->ntbOutMaxSize = 16384;
    impl->ntbOutDeviceMax = 32768;
    impl->ntbMaxDatagrams = 4;
    impl->ncmOutPacket = 512;
    impl->txRunning = true;
    impl->txAccepting = true;
    impl->txAggrActive = true;
    auto flush = [&](size_t size = 14) {
        impl->txBatch = {std::vector<uint8_t>(size)};
        service.TxFlush(impl);
    };
    flush();
    EXPECT_EQ(impl->stats.txPackets, 1u);
    impl->txTerminationMode = 1;
    flush(982);
    EXPECT_EQ(impl->stats.txPackets, 2u);
    impl->txTerminationMode = 0;
    impl->ntbOutDeviceMax = 1024;
    flush(982);
    EXPECT_EQ(impl->stats.txPackets, 3u);
    impl->ntbOutDeviceMax = 32768;
    flush(982);
    EXPECT_EQ(impl->stats.txPackets, 4u);
    adapter->shortWrite = true;
    flush();
    EXPECT_EQ(impl->stats.txErrors, 1u);
    adapter->shortWrite = false;
    adapter->writeResult = HDF_ERR_IO;
    flush();
    EXPECT_EQ(impl->stats.txErrors, 2u);
    adapter->writeResult = 0;
    impl->ntbOutMaxSize = 0;
    flush();
    EXPECT_EQ(impl->stats.txErrors, 3u);
    impl->ntbOutMaxSize = 16384;
    impl->txRunning = false;
    flush();
    EXPECT_EQ(impl->stats.txDropped, 4u);
    impl->txRunning = true;
    impl->txAccepting = false;
    flush();
    EXPECT_EQ(impl->stats.txDropped, 5u);
    impl->txAccepting = true;
    impl->txAggrActive = false;
    flush();
    EXPECT_EQ(impl->stats.txDropped, 6u);
    impl->txAggrActive = true;
    impl->txBatch.clear();
    service.TxFlush(impl);
    EXPECT_EQ(impl->stats.txErrors, 3u);
    impl->txAggrActive = false;
}
class ScriptReadAdapter : public ServiceTestAdapter {
  public:
    std::mutex mutex;
    std::deque<std::pair<int, std::vector<uint8_t>>> reads;
    std::atomic<unsigned> consumed{0};
    int32_t BulkRead(int32_t, uint8_t *data, uint32_t size, int32_t &n, uint32_t) override {
        std::lock_guard<std::mutex> lock(mutex);
        n = 0;
        if (reads.empty()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            return NETWORK_DDK_TIMEOUT;
        }
        auto value = std::move(reads.front());
        reads.pop_front();
        ++consumed;
        n = static_cast<int32_t>(value.second.size());
        if (value.first == 777) {
            n = size + 1;
            return 0;
        }
        if (value.first == 778) {
            n = -1;
            return 0;
        }
        std::copy(value.second.begin(), value.second.end(), data);
        return value.first;
    }
};
HWTEST_F(ServiceFixture, NcmReadThreadCountsMalformedUsbPayloadsAndBackoff, TestSize.Level1) {
    auto a = std::make_shared<ScriptReadAdapter>();
    a->protocol = 1;
    NetworkDdkService s(a);
    NetworkDdkDevice d{};
    uint32_t max = 0;
    ServiceScopeExit cleanup([&] {
        s.UnsubscribeRx(d);
        s.Shutdown();
    });
    ASSERT_EQ(s.Open(2, d, max), 0);
    auto cases = ParserCases();
    for (auto &v : cases)
        a->reads.push_back({0, v});
    auto proto = std::make_shared<NetworkServiceImpl>();
    proto->ntbMaxDatagrams = 4;
    proto->ntbOutMaxSize = 20000;
    auto large = EncapsulateNtb({std::vector<uint8_t>(1515)}, proto).first;
    a->reads.push_back({0, large});
    auto rxLimit = cases[0];
    WriteU16LE(rxLimit.data() + 24, 16500);
    a->reads.push_back({0, rxLimit});
    a->reads.push_back({0, {}});
    a->reads.push_back({HDF_ERR_TIMEOUT, {}});
    a->reads.push_back({777, {}});
    a->reads.push_back({778, {}});
    a->reads.push_back({HDF_ERR_IO, {}});
    bool running = false;
    ASSERT_EQ(s.SubscribeRx(d, running), 0);
    ASSERT_EQ(s.Start(d), 0);
    ncm_serviceRegression::Wait([&] { return a->consumed.load() == 26; });
    EXPECT_EQ(s.Stop(d), 0);
    EXPECT_EQ(s.UnsubscribeRx(d), 0);
    NetworkStats stats{};
    EXPECT_EQ(s.GetStats(d, stats), 0);
    EXPECT_GT(stats.rxErrors, 15u);
    EXPECT_GT(stats.rxPackets, 0u);
    EXPECT_EQ(s.Close(d), 0);
}
HWTEST_F(ServiceFixture, LinkDeliveryPreservesLatestAndFaultSlots, TestSize.Level1) {
    Open();
    auto impl = Impl();
    uint32_t event = 0;
    uint32_t state = 0;
    NetworkLinkStateInfo info{};
    EXPECT_EQ(service.ReadLinkWait(dev, event, info, state), NETWORK_DDK_INVALID_OPERATION);
    ASSERT_EQ(service.SubscribeLink(dev), 0);
    ASSERT_EQ(service.ReadLinkWait(dev, event, info, state), 0);
    EXPECT_EQ(state, NETWORK_READ_READY);
    NetworkDdkService::OnEcmLinkState(impl.get(), {2, 0});
    NetworkDdkService::OnEcmLinkState(impl.get(), {2, 1});
    ASSERT_EQ(service.ReadLinkWait(dev, event, info, state), 0);
    EXPECT_EQ(event, 1u);
    EXPECT_EQ(info.monitorState, 1u);
    EXPECT_EQ(service.UnsubscribeLink(dev), 0);
    EXPECT_EQ(service.UnsubscribeLink(dev), 0);
}

HWTEST_F(ServiceFixture, BatchKeepsWholeFrameAtQueueHead, TestSize.Level1)
{
    Open();
    auto impl = Impl();
    std::vector<uint8_t> batch;
    std::vector<uint32_t> lengths;
    uint32_t state = 0;
    EXPECT_EQ(service.ReadRxWait(dev, batch, lengths, state), NETWORK_DDK_INVALID_OPERATION);
    impl->ecmRxQuit = false;
    impl->ecmRxRunning = true;
    impl->ecmRxQueue.emplace_back(65000, 1);
    impl->ecmRxQueue.emplace_back(1514, 2);
    ASSERT_EQ(service.ReadRxWait(dev, batch, lengths, state), 0);
    ASSERT_EQ(batch.size(), 65000u);
    EXPECT_EQ(impl->ecmRxQueue.size(), 1u);
    ASSERT_EQ(service.ReadRxWait(dev, batch, lengths, state), 0);
    ASSERT_EQ(batch.size(), 1514u);
    EXPECT_EQ(batch.front(), 2);
    ASSERT_EQ(service.ReadRxWait(dev, batch, lengths, state), 0);
    EXPECT_EQ(state, NETWORK_READ_CONTINUE);
    EXPECT_TRUE(batch.empty());
    EXPECT_TRUE(lengths.empty());
    EXPECT_EQ(service.UnsubscribeRx(dev), 0);
}

HWTEST_F(ServiceFixture, CachedZeroMacAndNcmSendQueueState, TestSize.Level1) {
    Open();
    std::vector<uint8_t> mac;
    EXPECT_EQ(service.GetMacAddr(dev, mac), 0);
    EXPECT_EQ(mac, std::vector<uint8_t>(6));
    EXPECT_EQ(service.Close(dev), 0);
    Open(1);
    auto impl = Impl();
    std::vector<uint8_t> frame(14);
    int32_t sent = 0;
    impl->isStarted = true;
    impl->txRunning = false;
    EXPECT_EQ(service.Send(dev, frame, 14, sent), NETWORK_DDK_DEVICE_CLOSED);
    impl->txRunning = true;
    impl->txAccepting = false;
    EXPECT_EQ(service.Send(dev, frame, 14, sent), NETWORK_DDK_DEVICE_CLOSED);
    impl->isStarted = false;
}
} // namespace

namespace {
HWTEST_F(ServiceFixture, AllocationFailuresReturnMemoryErrorAndAllowRetry, TestSize.Level1) {
    serviceAllocationCountdown = 0;
    int openResult = service.Open(1, dev, maximum);
    serviceAllocationCountdown = -1;
    EXPECT_EQ(openResult, NETWORK_DDK_MEMORY_ERROR);
    EXPECT_EQ(service.FindDevice(1), nullptr);
    adapter->throwOnOpen = true;
    adapter->openFd = -1;
    EXPECT_EQ(service.Open(1, dev, maximum), NETWORK_DDK_MEMORY_ERROR);
    EXPECT_EQ(service.FindDevice(1), nullptr);
    adapter->throwOnOpen = false;
    adapter->openFd = 20;
    Open();
    bool running = false;
    adapter->failAfterCapacityQuery = true;
    int registrationResult = service.SubscribeRx(dev, running);
    serviceAllocationCountdown = -1;
    adapter->failAfterCapacityQuery = false;
    EXPECT_EQ(registrationResult, NETWORK_DDK_MEMORY_ERROR);
    EXPECT_TRUE(Impl()->ecmRxQuit);
    int result = service.SubscribeLink(dev);
    EXPECT_EQ(result, 0);
    EXPECT_EQ(service.UnsubscribeLink(dev), 0);
    std::vector<uint8_t> out;
    int32_t n = 0;
    serviceAllocationCountdown = 0;
    result = service.SendVendorRequest(dev, 0xC0, 0, 0, 0, {}, 400, out, n);
    serviceAllocationCountdown = -1;
    EXPECT_EQ(result, NETWORK_DDK_MEMORY_ERROR);
    EXPECT_EQ(service.Close(dev), 0);
    adapter->protocol = 1;
    adapter->failAfterCapabilities = true;
    result = service.Open(1, dev, maximum);
    serviceAllocationCountdown = -1;
    adapter->failAfterCapabilities = false;
    EXPECT_EQ(result, NETWORK_DDK_MEMORY_ERROR);
    EXPECT_EQ(service.FindDevice(1), nullptr);
    Open(1);
    std::vector<uint8_t> frame(14);
    ASSERT_EQ(service.Start(dev), 0);
    serviceAllocationCountdown = 0;
    result = service.Send(dev, frame, 14, n);
    serviceAllocationCountdown = -1;
    EXPECT_EQ(result, NETWORK_DDK_MEMORY_ERROR);
    auto impl = Impl();
    EXPECT_EQ(service.Stop(dev), 0);
    impl->txBatch = {frame};
    impl->txRunning = true;
    impl->txAccepting = true;
    std::vector<uint8_t>().swap(impl->txWorkBuffer);
    serviceAllocationCountdown = 0;
    service.TxFlush(impl);
    serviceAllocationCountdown = -1;
    EXPECT_GE(impl->stats.txErrors, 1u);
    impl->txRunning = false;
    impl->txAccepting = false;
}
HWTEST_F(ServiceFixture, NcmWorkerAggregatesFullBatchAndDropsBatchOnStop, TestSize.Level1) {
    Open(1);
    auto impl = Impl();
    ASSERT_EQ(service.Start(dev), 0);
    {
        std::lock_guard<std::mutex> lock(impl->txMutex);
        for (int i = 0; i < 8; ++i)
            impl->txPendingFrames.emplace_back(14, 42);
    }
    impl->txChanged.notify_all();
    NetworkStats stats{};
    ncm_serviceRegression::Wait([&] {
        EXPECT_EQ(service.GetStats(dev, stats), 0);
        return stats.txPackets == 8;
    });
    EXPECT_EQ(stats.txBytes, 112u);
    EXPECT_EQ(service.Stop(dev), 0);
}
HWTEST_F(ServiceFixture, NcmFlushLargestNtbChecksPaddingOverflow, TestSize.Level1) {
    auto impl = std::make_shared<NetworkServiceImpl>();
    impl->protocol = 1;
    impl->ntbOutMaxSize = 65535;
    impl->ntbOutDeviceMax = 65536;
    impl->ntbMaxDatagrams = 1;
    impl->ncmOutPacket = 1;
    impl->txRunning = true;
    impl->txAccepting = true;
    impl->txAggrActive = true;
    impl->txBatch = {std::vector<uint8_t>(65535 - 30)};
    service.TxFlush(impl);
    EXPECT_EQ(impl->stats.txErrors, 1u);
    EXPECT_EQ(impl->stats.txDropped, 1u);
    impl->txAggrActive = false;
}
} // namespace

namespace {
HWTEST_F(ServiceFixture, NcmWorkerTransmitsPreparedAndQueuedFrames, TestSize.Level1) {
    auto impl = std::make_shared<NetworkServiceImpl>();
    impl->protocol = 1;
    impl->ntbOutMaxSize = 16384;
    impl->ntbMaxDatagrams = 1;
    impl->txRunning = true;
    impl->txAccepting = true;
    impl->txAggrActive = true;
    impl->txBatch.emplace_back(14, 1);
    impl->txPendingFrames.emplace_back(14, 2);
    std::thread worker([&] { service.TxAggregationLoop(impl); });
    ServiceScopeExit cleanup([&] {
        impl->StopTxAggregation();
        if (worker.joinable())
            worker.join();
    });
    ncm_serviceRegression::Wait([&] {
        std::lock_guard<std::mutex> lock(impl->statsMutex);
        return impl->stats.txPackets == 2;
    });
    impl->StopTxAggregation();
    worker.join();
    EXPECT_TRUE(impl->txPendingFrames.empty());
    EXPECT_EQ(impl->stats.txBytes, 28u);
}
HWTEST_F(ServiceFixture, FallbackCleanupRetainsResourcesUntilAdapterCompletes, TestSize.Level1) {
    // 未发布实例保留失败句柄供重试，已启动实例分步记录停止和关闭进度。
    auto impl = std::make_shared<NetworkServiceImpl>();
    impl->netFd = 20;
    adapter->closeResult = HDF_ERR_IO;
    EXPECT_EQ(service.CloseOpenedDevice(impl), NETWORK_DDK_IO_ERROR);
    EXPECT_FALSE(impl->isClosing);
    EXPECT_FALSE(impl->isStarted);
    EXPECT_FALSE(impl->linkMonitorRegistered);
    EXPECT_EQ(impl->netFd, 20);
    adapter->closeResult = 0;
    EXPECT_EQ(service.CloseOpenedDevice(impl), 0);
    EXPECT_EQ(impl->netFd, -1);
    EXPECT_FALSE(impl->isOpen);
    EXPECT_EQ(service.CloseOpenedDevice(impl), NETWORK_DDK_NOT_SUPPORTED);
    auto other = std::make_shared<NetworkServiceImpl>();
    other->protocol = 0;
    other->isOpen = true;
    other->netFd = 21;
    other->isStarted = true;
    adapter->stopResult = HDF_ERR_IO;
    EXPECT_EQ(service.CloseOpenedDevice(other), NETWORK_DDK_IO_ERROR);
    EXPECT_TRUE(other->isClosing);
    EXPECT_TRUE(other->isStarted);
    EXPECT_EQ(other->netFd, 21);
    adapter->stopResult = 0;
    adapter->closeResult = HDF_ERR_IO;
    EXPECT_EQ(service.CloseOpenedDevice(other), NETWORK_DDK_IO_ERROR);
    EXPECT_FALSE(other->isStarted);
    EXPECT_EQ(other->netFd, 21);
    adapter->closeResult = 0;
    EXPECT_EQ(service.CloseOpenedDevice(other), 0);
    EXPECT_EQ(other->netFd, -1);
    EXPECT_FALSE(other->isOpen);
    adapter->capResult = HDF_ERR_IO;
    EXPECT_EQ(service.ProbeCapabilities(impl), 12u);
    EXPECT_EQ(service.ProbeCapabilities(other), 15u);
}
HWTEST_F(ServiceFixture, OpenPreparationFailuresPreserveFailedCleanupEntry, TestSize.Level1) {
    adapter->capResult = HDF_ERR_TIMEOUT;
    adapter->closeResult = HDF_ERR_IO;
    EXPECT_EQ(service.Open(1, dev, maximum), NETWORK_DDK_TIMEOUT);
    EXPECT_NE(service.FindDevice(1), nullptr);
    dev.deviceId = 1;
    adapter->closeResult = 0;
    EXPECT_EQ(service.Close(dev), 0);
    adapter->capResult = 0;
    adapter->protocol = 1;
    adapter->closeResult = HDF_ERR_IO;
    adapter->failAfterCapabilities = true;
    int result = service.Open(1, dev, maximum);
    serviceAllocationCountdown = -1;
    adapter->failAfterCapabilities = false;
    EXPECT_EQ(result, NETWORK_DDK_MEMORY_ERROR);
    EXPECT_NE(service.FindDevice(1), nullptr);
}
} // namespace

HWTEST_F(ServiceFixture, SubscriptionOwnershipAndCapacity, TestSize.Level1)
{
    Open();
    auto other = dev;
    ++other.deviceId;
    uint32_t state = 0;
    uint32_t event = 0;
    bool running = false;
    NetworkLinkStateInfo info{};
    std::vector<uint8_t> data;
    std::vector<uint32_t> lengths;
    EXPECT_EQ(service.ReadLinkWait(other, event, info, state), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service.ReadRxWait(other, data, lengths, state), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service.SubscribeLink(other), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service.SubscribeRx(other, running), NETWORK_DDK_DEVICE_NOT_FOUND);
    auto impl = Impl();
    impl->ecmRxQuit = false;
    impl->ecmRxRunning = true;
    impl->ecmRxQueue.emplace_back(MAX_RX_BUFFER_SIZE, 1);
    serviceAllocationCountdown = 0;
    int32_t ret = service.ReadRxWait(dev, data, lengths, state);
    serviceAllocationCountdown = -1;
    EXPECT_EQ(ret, NETWORK_DDK_MEMORY_ERROR);
    EXPECT_EQ(impl->ecmRxQueue.size(), 1u);
    EXPECT_EQ(service.ReadRxWait(dev, data, lengths, state), 0);
    EXPECT_EQ(data.size(), MAX_RX_BUFFER_SIZE);
    EXPECT_EQ(service.UnsubscribeRx(dev), 0);
}

namespace {
class RndisTestAdapter : public ncm_serviceRegression::Adapter {
public:
    AdapterTxCallback complete = nullptr;
    void* context = nullptr;
    int32_t registration = 0;
    int32_t submission = 0;

    int32_t OpenDevice(uint32_t bus, uint32_t address, int32_t& fd, AdapterNetDeviceInfo* info) override
    {
        int32_t result = Adapter::OpenDevice(bus, address, fd, info);
        info->protocol = NETWORK_PROTO_RNDIS;
        return result;
    }

    int32_t SetRndisTxCallback(int32_t, AdapterTxCallback cb, void* arg) override
    {
        complete = cb;
        context = arg;
        return registration;
    }

    int32_t SubmitRndisFrame(int32_t, const uint8_t*, uint32_t length, int32_t& native) override
    {
        EXPECT_EQ(length, 60u);
        native = 0;
        return submission;
    }

    int32_t StopDevice(int32_t) override
    {
        return stopResult;
    }
};

class RndisServiceTest : public testing::Test {
public:
    std::shared_ptr<RndisTestAdapter> adapter = std::make_shared<RndisTestAdapter>();
    NetworkDdkService service{adapter};
    NetworkDdkDevice dev{};
    uint32_t maximum = 0;
    void SetUp() override
    {
        OHOS::serviceTestPid = 100;
        OHOS::HDI::Usb::Ddk::serviceTestPermission = true;
        ASSERT_EQ(service.Init(), 0);
    }
    void TearDown() override
    {
        adapter->stopResult = 0;
        service.UnsubscribeRx(dev);
        service.UnsubscribeLink(dev);
        service.Shutdown();
    }
};

void AppendRndisFrame(std::vector<uint8_t>& buffer, uint32_t length, uint8_t value)
{
    size_t start = buffer.size();
    buffer.resize(start + RNDIS_PACKET_HEADER_LENGTH);
    auto* message = buffer.data() + start;
    WriteU32LE(message, RNDIS_PACKET_MESSAGE);
    WriteU32LE(message + 4, RNDIS_PACKET_HEADER_LENGTH + length);
    WriteU32LE(message + RNDIS_DATA_OFFSET, RNDIS_PACKET_HEADER_LENGTH - RNDIS_DATA_OFFSET);
    WriteU32LE(message + RNDIS_DATA_LENGTH_OFFSET, length);
    buffer.insert(buffer.end(), length, value);
}
}

HWTEST_F(RndisServiceTest, CompletionOwnsTransmitStatistics, TestSize.Level1)
{
    ASSERT_EQ(service.Open(1, dev, maximum), 0);
    ASSERT_NE(adapter->complete, nullptr);
    ASSERT_EQ(service.Start(dev), 0);
    std::vector<uint8_t> frame(60, 1);
    int32_t accepted = 0;
    NetworkStats stats{};
    for (int i = 0; i < 3; ++i) {
        ASSERT_EQ(service.Send(dev, frame, frame.size(), accepted), 0);
        EXPECT_EQ(accepted, 60);
    }
    ASSERT_EQ(service.GetStats(dev, stats), 0);
    EXPECT_EQ(stats.txPackets, 0u);
    adapter->complete(adapter->context, {60, 0, 0, false});
    adapter->complete(adapter->context, {60, NETWORK_DDK_IO_ERROR, EIO, false});
    adapter->complete(adapter->context, {60, NETWORK_DDK_IO_ERROR, ENOENT, true});
    ASSERT_EQ(service.GetStats(dev, stats), 0);
    EXPECT_EQ(stats.txPackets, 1u);
    EXPECT_EQ(stats.txBytes, 60u);
    EXPECT_EQ(stats.txErrors, 1u);
    EXPECT_EQ(stats.txDropped, 2u);
    NetworkErrorDetail detail{};
    ASSERT_EQ(service.GetLastError(dev, detail), 0);
    EXPECT_EQ(detail.nativeError, EIO);
    adapter->submission = NETWORK_DDK_DEVICE_BUSY;
    EXPECT_EQ(service.Send(dev, frame, frame.size(), accepted), NETWORK_DDK_DEVICE_BUSY);
    EXPECT_EQ(accepted, 0);
    EXPECT_EQ(service.Stop(dev), 0);
    EXPECT_EQ(service.Close(dev), 0);
}

HWTEST_F(RndisServiceTest, MultiMessageBatchSkipsShortFrame, TestSize.Level1)
{
    ASSERT_EQ(service.Open(1, dev, maximum), 0);
    bool running = true;
    ASSERT_EQ(service.SubscribeRx(dev, running), 0);
    EXPECT_FALSE(running);
    ASSERT_EQ(service.Start(dev), 0);
    std::vector<uint8_t> wire;
    AppendRndisFrame(wire, 60, 1);
    AppendRndisFrame(wire, 13, 2);
    AppendRndisFrame(wire, 64, 3);
    adapter->Push(wire);
    uint32_t state = 0;
    std::vector<uint8_t> batch;
    std::vector<uint32_t> lengths;
    ASSERT_EQ(service.ReadRxWait(dev, batch, lengths, state), 0);
    ASSERT_EQ(state, NETWORK_READ_READY);
    EXPECT_EQ(lengths, (std::vector<uint32_t>{60, 64}));
    std::vector<uint8_t> expected(60, 1);
    expected.insert(expected.end(), 64, 3);
    EXPECT_EQ(batch, expected);
    NetworkStats stats{};
    ASSERT_EQ(service.GetStats(dev, stats), 0);
    EXPECT_EQ(stats.rxPackets, 2u);
    EXPECT_EQ(stats.rxBytes, 124u);
    EXPECT_EQ(stats.rxErrors, 1u);
    EXPECT_EQ(service.Stop(dev), 0);
    EXPECT_EQ(service.UnsubscribeRx(dev), 0);
    EXPECT_EQ(service.Close(dev), 0);
}

HWTEST_F(RndisServiceTest, InvalidOffsetsCannotReachNextMessage, TestSize.Level1)
{
    for (auto field : {0u, 4u, 8u, 12u}) {
        std::vector<uint8_t> wire;
        AppendRndisFrame(wire, 60, 1);
        size_t start = wire.size();
        AppendRndisFrame(wire, 60, 2);
        WriteU32LE(wire.data() + start + field, UINT32_MAX);
        unsigned visits = 0;
        EXPECT_FALSE(VisitRndisFrames(wire.data(), wire.size(), [&](const uint8_t* data, uint32_t length) {
            EXPECT_EQ(length, 60u);
            EXPECT_EQ(data[0], 1);
            ++visits;
        }));
        EXPECT_EQ(visits, 1u);
    }
}

HWTEST_F(RndisServiceTest, FailedStopRequiresExplicitRetry, TestSize.Level1)
{
    ASSERT_EQ(service.Open(1, dev, maximum), 0);
    ASSERT_EQ(service.Start(dev), 0);
    adapter->stopResult = NETWORK_DDK_TIMEOUT;
    EXPECT_EQ(service.Stop(dev), NETWORK_DDK_TIMEOUT);
    EXPECT_EQ(service.Start(dev), NETWORK_DDK_IO_ERROR);
    adapter->stopResult = 0;
    EXPECT_EQ(service.Stop(dev), 0);
    EXPECT_EQ(service.Start(dev), 0);
    EXPECT_EQ(service.Stop(dev), 0);
    EXPECT_EQ(service.Close(dev), 0);
}

HWTEST_F(RndisServiceTest, RegistrationFailureReleasesOpenResources, TestSize.Level1)
{
    adapter->registration = NETWORK_DDK_IO_ERROR;
    EXPECT_EQ(service.Open(1, dev, maximum), NETWORK_DDK_IO_ERROR);
    EXPECT_TRUE(adapter->closed);
    adapter->registration = 0;
    ASSERT_EQ(service.Open(1, dev, maximum), 0);
    EXPECT_EQ(service.Close(dev), 0);
}
