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

#include "network_service_protocol.h"
#include <functional>

#define HDF_LOG_TAG network_ddk_service
using namespace OHOS::HDI::Usb::Ddk;
namespace OHOS {
namespace HDI {
namespace Usb {
namespace NetworkDdk {
namespace V1_0 {

namespace {
constexpr auto READ_WAIT_TIME = std::chrono::milliseconds(100);
constexpr size_t MAX_BATCH_FRAMES = 32;
constexpr uint32_t LINK_EVENT_STATE = 0;
constexpr uint32_t LINK_EVENT_FAILED = 1;
constexpr uint32_t MONITOR_FAILED = 1;

// 先计算可完整返回的前缀，两个数组均准备成功后再释放队列名额。
int32_t TakeRxBatch(NetworkServiceImpl& impl, std::vector<uint8_t>& data, std::vector<uint32_t>& lengths)
{
    size_t bytes = 0;
    size_t count = 0;
    for (const auto& frame : impl.ecmRxQueue) {
        if (count == MAX_BATCH_FRAMES || frame.size() > MAX_RX_BUFFER_SIZE - bytes) {
            break;
        }
        bytes += frame.size();
        ++count;
    }
    if (count == 0) {
        return NETWORK_DDK_IO_ERROR;
    }
    try {
        data.reserve(bytes);
        lengths.reserve(count);
    } catch (const std::bad_alloc&) {
        std::lock_guard<std::mutex> stats(impl.statsMutex);
        ++impl.stats.rxErrors;
        return NETWORK_DDK_MEMORY_ERROR;
    }
    for (size_t i = 0; i < count; ++i) {
        const auto& frame = impl.ecmRxQueue.front();
        lengths.push_back(static_cast<uint32_t>(frame.size()));
        data.insert(data.end(), frame.begin(), frame.end());
        impl.ecmRxQueue.pop_front();
    }
    return NETWORK_DDK_SUCCESS;
}
} // 命名空间

int32_t NetworkDdkService::GetSubscriptionDevice(const NetworkDdkDevice& dev, std::shared_ptr<NetworkServiceImpl>& impl)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return NETWORK_DDK_NO_PERM;
    }
    impl = GetImpl(dev.deviceId);
    if (!impl) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    return impl->protocol <= NETWORK_PROTO_RNDIS ? NETWORK_DDK_SUCCESS : NETWORK_DDK_NOT_SUPPORTED;
}

// 释放本次显式注册创建的公共接收工作线程及其资源。
void NetworkServiceImpl::StopEcmRx()
{
    {
        std::lock_guard<std::mutex> lock(ecmRxMutex);
        ecmRxQuit = true;
        ecmRxRunning = false;
        ecmRxQueue.clear();
    }
    ecmRxChanged.notify_all();
    if (rxPollThread.joinable()) {
        rxPollThread.join();
    }
    std::vector<uint8_t>().swap(ecmRxBuffer);
}

void NetworkServiceImpl::StopEcmLink()
{
    {
        std::lock_guard<std::mutex> lock(ecmLinkMutex);
        ecmLinkQuit = true;
        linkInitialPending = false;
        linkLatestPending = false;
        linkFaultPending = false;
    }
    ecmLinkChanged.notify_all();
}

int32_t NetworkDdkService::SubscribeRx(const NetworkDdkDevice& dev, bool& running)
{
    running = false;
    std::shared_ptr<NetworkServiceImpl> impl;
    int32_t result = GetSubscriptionDevice(dev, impl);
    if (result != NETWORK_DDK_SUCCESS) {
        return result;
    }
    std::lock_guard<std::mutex> registration(impl->rxRegMutex);
    if (impl->macReconfigurationFailed.load()) {
        return NETWORK_DDK_IO_ERROR;
    }
    if (!impl->ecmRxQuit) {
        return NETWORK_DDK_DEVICE_BUSY;
    }
    uint32_t capacity = 0;
    int32_t ret = osAdapter_->GetMaxRxBufferSize(impl->netFd, capacity);
    if (ret != HDF_SUCCESS) {
        return MapAdapterError(ret);
    }
    std::unique_lock<std::mutex> lock(impl->ecmRxMutex);
    try {
        impl->ecmRxBuffer.resize(capacity);
        impl->ecmRxQuit = false;
        impl->rxPollThread = std::thread(&NetworkDdkService::EcmRxReadLoop, this, std::ref(*impl));
        impl->ecmRxRunning = impl->isStarted && !impl->stopIncomplete;
        running = impl->ecmRxRunning;
    } catch (const std::exception&) {
        lock.unlock();
        impl->StopEcmRx();
        return NETWORK_DDK_MEMORY_ERROR;
    }
    lock.unlock();
    impl->ecmRxChanged.notify_all();
    return NETWORK_DDK_SUCCESS;
}

// USB 读取与应用交付分离；等待队列满时丢弃新帧，并记录软件计数。
void NetworkDdkService::EcmRxReadLoop(NetworkServiceImpl& impl)
{
    std::unique_lock<std::mutex> lock(impl.ecmRxMutex);
    while (!impl.ecmRxQuit) {
        impl.ecmRxChanged.wait(lock, [&] { return impl.ecmRxQuit || impl.ecmRxRunning; });
        if (impl.ecmRxQuit) {
            break;
        }
        impl.ecmReadBusy = true;
        lock.unlock();
        int32_t received = 0;
        int32_t ret = osAdapter_->BulkRead(impl.netFd,
                                           impl.ecmRxBuffer.data(),
                                           static_cast<uint32_t>(impl.ecmRxBuffer.size()),
                                           received,
                                           RX_POLL_TIMEOUT_MS);
        lock.lock();
        ProcessRxRead(impl, ret, received);
        impl.ecmReadBusy = false;
        impl.ecmRxChanged.notify_all();
        if (ret != HDF_SUCCESS && ret != NETWORK_DDK_TIMEOUT && ret != HDF_ERR_TIMEOUT) {
            // 连续 USB 错误沿用 100 毫秒间隔，Stop 或注销可立即唤醒。
            impl.ecmRxChanged.wait_for(lock, std::chrono::milliseconds(RX_ERROR_BACKOFF_MS), [&] {
                return impl.ecmRxQuit || !impl.ecmRxRunning;
            });
        }
    }
}

int32_t NetworkDdkService::UnsubscribeRx(const NetworkDdkDevice& dev)
{
    std::shared_ptr<NetworkServiceImpl> impl;
    int32_t ret = GetSubscriptionDevice(dev, impl);
    if (ret == NETWORK_DDK_SUCCESS) {
        std::lock_guard<std::mutex> registration(impl->rxRegMutex);
        impl->StopEcmRx();
    }
    return ret;
}

// 暂停和注销都能唤醒在途等待，空闲超时由客户端继续发起下一次读取。
int32_t NetworkDdkService::ReadRxWait(const NetworkDdkDevice& dev,
                                      std::vector<uint8_t>& data,
                                      std::vector<uint32_t>& frameLengths,
                                      uint32_t& state)
{
    data.clear();
    frameLengths.clear();
    state = NETWORK_READ_STOPPED;
    std::shared_ptr<NetworkServiceImpl> impl;
    int32_t ret = GetSubscriptionDevice(dev, impl);
    if (ret != NETWORK_DDK_SUCCESS) {
        return ret;
    }
    std::unique_lock<std::mutex> lock(impl->ecmRxMutex);
    if (impl->ecmRxQuit) {
        return NETWORK_DDK_INVALID_OPERATION;
    }
    if (!impl->ecmRxChanged.wait_for(lock, READ_WAIT_TIME, [&] {
            return impl->ecmRxQuit || !impl->ecmRxRunning || !impl->ecmRxQueue.empty();
        })) {
        state = NETWORK_READ_CONTINUE;
        return NETWORK_DDK_SUCCESS;
    }
    if (!impl->ecmRxRunning || impl->ecmRxQuit) {
        return NETWORK_DDK_SUCCESS;
    }
    ret = TakeRxBatch(*impl, data, frameLengths);
    if (ret == NETWORK_DDK_SUCCESS) {
        state = NETWORK_READ_READY;
    }
    return ret;
}

// 终止故障优先于尚未交付的初始快照和最新变化。
void NetworkDdkService::OnEcmLinkState(void* context, const AdapterLinkStateInfo& state)
{
    auto* impl = static_cast<NetworkServiceImpl*>(context);
    std::lock_guard<std::mutex> lock(impl->ecmLinkMutex);
    bool changed =
        impl->ecmLinkState.linkState != state.linkState || impl->ecmLinkState.monitorState != state.monitorState;
    impl->ecmLinkState.linkState = state.linkState;
    impl->ecmLinkState.monitorState = state.monitorState;
    if (!changed || impl->ecmLinkQuit) {
        return;
    }
    if (state.monitorState == MONITOR_FAILED) {
        impl->linkInitialPending = false;
        impl->linkLatestPending = false;
        impl->linkFaultPending = true;
    } else {
        impl->linkLatest = impl->ecmLinkState;
        impl->linkLatestPending = true;
    }
    impl->ecmLinkChanged.notify_all();
}

int32_t NetworkDdkService::SubscribeLink(const NetworkDdkDevice& dev)
{
    std::shared_ptr<NetworkServiceImpl> impl;
    int32_t ret = GetSubscriptionDevice(dev, impl);
    if (ret != NETWORK_DDK_SUCCESS) {
        return ret;
    }
    if (!impl->notificationSupported) {
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    std::lock_guard<std::mutex> registration(impl->ecmLinkRegMutex);
    std::lock_guard<std::mutex> lock(impl->ecmLinkMutex);
    if (!impl->ecmLinkQuit) {
        return NETWORK_DDK_DEVICE_BUSY;
    }
    if (impl->macReconfigurationFailed.load() || impl->ecmLinkState.monitorState == MONITOR_FAILED) {
        return NETWORK_DDK_IO_ERROR;
    }
    impl->ecmLinkQuit = false;
    impl->linkInitial = impl->ecmLinkState;
    impl->linkInitialPending = true;
    return NETWORK_DDK_SUCCESS;
}

int32_t NetworkDdkService::UnsubscribeLink(const NetworkDdkDevice& dev)
{
    std::shared_ptr<NetworkServiceImpl> impl;
    int32_t ret = GetSubscriptionDevice(dev, impl);
    if (ret == NETWORK_DDK_SUCCESS) {
        std::lock_guard<std::mutex> registration(impl->ecmLinkRegMutex);
        impl->StopEcmLink();
    }
    return ret;
}

int32_t NetworkDdkService::ReadLinkWait(const NetworkDdkDevice& dev,
                                        uint32_t& eventType,
                                        NetworkLinkStateInfo& info,
                                        uint32_t& state)
{
    state = NETWORK_READ_STOPPED;
    info = {};
    eventType = LINK_EVENT_STATE;
    std::shared_ptr<NetworkServiceImpl> impl;
    int32_t ret = GetSubscriptionDevice(dev, impl);
    if (ret != NETWORK_DDK_SUCCESS) {
        return ret;
    }
    std::unique_lock<std::mutex> lock(impl->ecmLinkMutex);
    if (impl->ecmLinkQuit) {
        return NETWORK_DDK_INVALID_OPERATION;
    }
    if (!impl->ecmLinkChanged.wait_for(lock, READ_WAIT_TIME, [&] {
            return impl->ecmLinkQuit || impl->linkFaultPending || impl->linkInitialPending || impl->linkLatestPending;
        })) {
        state = NETWORK_READ_CONTINUE;
        return NETWORK_DDK_SUCCESS;
    }
    if (impl->ecmLinkQuit) {
        return NETWORK_DDK_SUCCESS;
    }
    state = NETWORK_READ_READY;
    if (impl->linkFaultPending) {
        info = impl->ecmLinkState;
        eventType = LINK_EVENT_FAILED;
        impl->linkFaultPending = false;
    } else if (impl->linkInitialPending) {
        info = impl->linkInitial;
        impl->linkInitialPending = false;
    } else {
        info = impl->linkLatest;
        impl->linkLatestPending = false;
    }
    return NETWORK_DDK_SUCCESS;
}

// 接收锁保护队列，统计锁保护本次接收计数。
void NetworkDdkService::EnqueueRxFrame(NetworkServiceImpl& impl, const uint8_t* data, uint32_t length)
{

    {
        std::lock_guard<std::mutex> stats(impl.statsMutex);
        ++impl.stats.rxPackets;
        impl.stats.rxBytes += length;
    }
    if (impl.ecmRxQueue.size() >= MAX_PENDING_FRAMES) {
        std::lock_guard<std::mutex> stats(impl.statsMutex);
        ++impl.stats.rxDropped;
    } else {
        try {
            impl.ecmRxQueue.emplace_back(data, data + length);
        } catch (const std::bad_alloc&) {
            std::lock_guard<std::mutex> stats(impl.statsMutex);
            ++impl.stats.rxErrors;
        }
    }
}

// 按当前运行状态解析一次 USB 读取结果。
void NetworkDdkService::ProcessRxRead(NetworkServiceImpl& impl, int32_t ret, int32_t received)
{
    if (impl.ecmRxQuit || !impl.ecmRxRunning) {
        return;
    }
    if (ret == HDF_SUCCESS && received > 0 && static_cast<size_t>(received) <= impl.ecmRxBuffer.size()) {
        auto enqueue = [&](const uint8_t* data, uint32_t length) { EnqueueRxFrame(impl, data, length); };
        bool valid = true;
        if (impl.protocol == NETWORK_PROTO_CDC_NCM) {
            valid = VisitNcmFrames(impl.ecmRxBuffer.data(),
                                   static_cast<uint32_t>(received),
                                   impl.ntbInMaxSize,
                                   enqueue,
                                   impl.cachedInfo.maxFrameSize);
        } else if (impl.protocol == NETWORK_PROTO_RNDIS) {
            valid = VisitRndisFrames(impl.ecmRxBuffer.data(), static_cast<uint32_t>(received), enqueue);
        } else if (received < ETHERNET_HEADER_LENGTH) {
            valid = false;
        } else {
            enqueue(impl.ecmRxBuffer.data(), static_cast<uint32_t>(received));
        }
        if (!valid) {
            std::lock_guard<std::mutex> stats(impl.statsMutex);
            ++impl.stats.rxErrors;
        }
    } else if (ret != NETWORK_DDK_TIMEOUT && ret != HDF_ERR_TIMEOUT && !(ret == HDF_SUCCESS && received == 0)) {
        std::lock_guard<std::mutex> stats(impl.statsMutex);
        ++impl.stats.rxErrors;
    }
}
} // 命名空间 V1_0
} // 命名空间 NetworkDdk
} // 命名空间 Usb
} // 命名空间 HDI
} // 命名空间 OHOS
