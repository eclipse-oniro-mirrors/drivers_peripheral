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

#define HDF_LOG_TAG network_ddk_service
using namespace OHOS::HDI::Usb::Ddk;
namespace OHOS {
namespace HDI {
namespace Usb {
namespace NetworkDdk {
namespace V1_0 {

int32_t
NetworkDdkService::Send(const NetworkDdkDevice& dev, const std::vector<uint8_t>& data, uint32_t len, int32_t& bytesSent)
{
    bytesSent = 0;
    if (!VerifyPermission(PERMISSION_NAME)) {
        return NETWORK_DDK_NO_PERM;
    }
    auto impl = GetImpl(dev.deviceId);
    if (impl == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    if (impl->macReconfigurationFailed.load()) {
        return NETWORK_DDK_IO_ERROR;
    }
    if (data.empty() || len == 0 || len > data.size()) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }
    // 发送状态检查和数据访问在 txMutex 下执行，与停止/关闭过程协调。
    // 发送锁独立于接收，Bulk IN 和 OUT 分别传输。
    std::lock_guard<std::mutex> lock(impl->txMutex);

    if (!impl->isStarted || impl->isClosing || impl->stopIncomplete) {
        return NETWORK_DDK_DEVICE_CLOSED;
    }
    if ((impl->protocol > NETWORK_PROTO_RNDIS) && !impl->linkUp) {
        return NETWORK_DDK_LINK_DOWN;
    }
    if ((impl->protocol <= NETWORK_PROTO_RNDIS) &&
        (len < ETHERNET_HEADER_LENGTH || len > impl->cachedInfo.maxFrameSize)) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }
    return SendPreparedFrame(impl, data, len, bytesSent);
}


void NetworkDdkService::TxFlush(std::shared_ptr<NetworkServiceImpl> impl)
{
    // 发送工作线程使用当前批次及 NTB 缓冲完成一次封装和写入。
    uint64_t bytes = 0;
    for (const auto& frame : impl->txBatch) {
        bytes += frame.size();
    }
    size_t count = impl->txBatch.size();
    std::vector<uint8_t> ntb;
    int32_t ret = NETWORK_DDK_MEMORY_ERROR;
    try {
        auto encoded = EncapsulateNtb(impl->txBatch, impl);
        ntb = std::move(encoded.first);
        if (encoded.second != count || ntb.empty()) {
            ret = NETWORK_DDK_PROTOCOL_ERROR;
        } else {
            bool cancelled = false;
            ret = SubmitNcmBlock(impl, ntb, count, cancelled);
            if (cancelled) {
                return;
            }
        }
    } catch (const std::bad_alloc&) {
        ret = NETWORK_DDK_MEMORY_ERROR;
    }
    {
        std::lock_guard<std::mutex> stats(impl->statsMutex);
        if (ret == HDF_SUCCESS) {
            impl->stats.txPackets += count;
            impl->stats.txBytes += bytes;
        } else {
            impl->stats.txErrors += count;
            impl->stats.txDropped += count;
        }
    }
    if (ret != HDF_SUCCESS) {
        HDF_LOGW("NCM NTB transmit failed: %{public}d", ret);
    }
    impl->txBatch.clear();
    impl->txWorkBuffer.swap(ntb);
}

// 在发送锁下将等待帧搬入当前批次。
static bool FillNcmBatch(const std::shared_ptr<NetworkServiceImpl>& impl, uint32_t& length)
{
    while (!impl->txPendingFrames.empty()) {
        const auto& front = impl->txPendingFrames.front();
        uint32_t at = NcmFrameStart(*impl, length);
        if (impl->txBatch.size() == impl->ntbMaxDatagrams || at > impl->ntbOutMaxSize ||
            front.size() > impl->ntbOutMaxSize - at) {
            return true;
        }
        length = at + static_cast<uint32_t>(front.size());
        impl->txBatch.push_back(std::move(impl->txPendingFrames.front()));
        impl->txPendingFrames.pop_front();
        if (impl->txBatch.size() == impl->ntbMaxDatagrams) {
            return true;
        }
    }
    return false;
}

// 在既定聚合时间内收集可装入当前 NTB 的帧。
static void CollectNcmBatch(const std::shared_ptr<NetworkServiceImpl>& impl, std::unique_lock<std::mutex>& lock)
{
    uint32_t length = NcmAlign(NTH16_HEADER_LENGTH, impl->ntbOutAlignment, 0) + NDP16_HEADER_LENGTH +
                      NDP16_ENTRY_LENGTH * (impl->ntbMaxDatagrams + 1);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::microseconds(TX_AGGREGATION_DELAY_US);
    bool full = false;
    while (impl->txRunning && impl->txAccepting && impl->txAggrActive && !full) {
        full = FillNcmBatch(impl, length);
        if (full || std::chrono::steady_clock::now() >= deadline) {
            break;
        }
        impl->txChanged.wait_until(lock, deadline, [&] {
            return !impl->txRunning || !impl->txAccepting || !impl->txAggrActive || !impl->txPendingFrames.empty();
        });
    }
}

void NetworkDdkService::TxAggregationLoop(std::shared_ptr<NetworkServiceImpl> impl)
{
    std::unique_lock<std::mutex> lock(impl->txMutex);
    while (impl->txAggrActive) {
        impl->txChanged.wait(lock, [&] {
            return !impl->txAggrActive || (impl->txRunning && impl->txAccepting && !impl->txPendingFrames.empty());
        });
        if (!impl->txAggrActive) {
            break;
        }
        impl->txBusy = true;
        CollectNcmBatch(impl, lock);
        if (!impl->txRunning || !impl->txAccepting || !impl->txAggrActive) {
            std::lock_guard<std::mutex> stats(impl->statsMutex);
            impl->stats.txDropped += impl->txBatch.size();
            impl->txBatch.clear();
        } else {
            lock.unlock();
            TxFlush(impl);
            lock.lock();
        }
        impl->txBusy = false;
        impl->txChanged.notify_all();
    }
    impl->txBusy = false;
    impl->txChanged.notify_all();
}


// 记录本次发送所使用的协议和帧长度。
static void LogSendProtocol(const std::shared_ptr<NetworkServiceImpl>& impl, uint32_t len)
{
    const char* protoName = "UNKNOWN";
    switch (impl->protocol) {
        case NETWORK_PROTO_CDC_NCM:
            protoName = "NCM";
            break;
        case NETWORK_PROTO_RNDIS:
            protoName = "RNDIS";
            break;
        case NETWORK_PROTO_CDC_ECM:
            protoName = "ECM";
            break;
        default:
            break;
    }
    HDF_LOGI(
        "[Send] protocol=%{public}s, ethFrameLen=%{public}u, linkUp=%{public}d", protoName, len, impl->linkUp.load());
}

// 在发送锁下选择协议并提交以太网帧。
int32_t NetworkDdkService::SendPreparedFrame(const std::shared_ptr<NetworkServiceImpl>& impl,
                                             const std::vector<uint8_t>& data,
                                             uint32_t len,
                                             int32_t& bytesSent)
{
    const uint8_t* txData = data.data();
    uint32_t txLen = len;

    LogSendProtocol(impl, len);

    switch (impl->protocol) {
        case NETWORK_PROTO_CDC_NCM: {
            if (!impl->txRunning || !impl->txAccepting) {
                return NETWORK_DDK_DEVICE_CLOSED;
            }
            if (impl->txPendingFrames.size() >= MAX_PENDING_FRAMES) {
                return NETWORK_DDK_DEVICE_BUSY;
            }
            try {
                impl->txPendingFrames.emplace_back(data.begin(), data.begin() + len);
            } catch (const std::bad_alloc&) {
                return NETWORK_DDK_MEMORY_ERROR;
            }
            bytesSent = static_cast<int32_t>(len);
            impl->txChanged.notify_all();
            return NETWORK_DDK_SUCCESS;
        }
        case NETWORK_PROTO_RNDIS: {
            int32_t nativeError = 0;
            int32_t result = osAdapter_->SubmitRndisFrame(impl->netFd, data.data(), len, nativeError);
            if (result == HDF_SUCCESS) {
                bytesSent = static_cast<int32_t>(len);
            } else {
                RecordError(impl, MapAdapterError(result), nativeError);
            }
            return MapAdapterError(result);
        }
        case NETWORK_PROTO_CDC_ECM:
        default:
            // ECM 直接传送完整以太网帧。
            HDF_LOGI("[Send] ECM: sending raw eth frame, len=%{public}u", len);
            break;
    }

    return SendRawFrame(impl, txData, txLen, bytesSent);
}

// 完成原始以太网帧写入并更新结果和软件统计。
int32_t NetworkDdkService::SendRawFrame(const std::shared_ptr<NetworkServiceImpl>& impl,
                                        const uint8_t* txData,
                                        uint32_t len,
                                        int32_t& bytesSent)
{
    int32_t nativeError = 0;
    int32_t ret = osAdapter_->BulkWrite(impl->netFd, txData, len, bytesSent, DEFAULT_TIMEOUT_MS, &nativeError);
    if (ret == HDF_SUCCESS && (impl->protocol <= NETWORK_PROTO_RNDIS) && bytesSent != static_cast<int32_t>(len)) {
        ret = NETWORK_DDK_IO_ERROR;
    }
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("[Send] BulkWrite FAILED, ret=%{public}d", ret);
        RecordError(impl, MapAdapterError(ret), nativeError);
        {
            std::lock_guard<std::mutex> sLock(impl->statsMutex);
            if ((impl->protocol > NETWORK_PROTO_RNDIS) || ret == NETWORK_DDK_IO_ERROR || ret == NETWORK_DDK_TIMEOUT ||
                ret == NETWORK_DDK_DISCONNECTED) {
                ++impl->stats.txErrors;
            }
            if ((impl->protocol > NETWORK_PROTO_RNDIS)) {
                ++impl->stats.txDropped;
            }
        }
        bytesSent = 0;
        return MapAdapterError(ret);
    }

    HDF_LOGI("[Send] BulkWrite OK, wireBytes=%{public}d, ethFrameLen=%{public}u", bytesSent, len);

    // 返回本次原始以太网帧的字节数。
    bytesSent = static_cast<int32_t>(len);

    {
        std::lock_guard<std::mutex> sLock(impl->statsMutex);
        impl->stats.txBytes += static_cast<uint64_t>(len);
        impl->stats.txPackets += 1;
    }
    return NETWORK_DDK_SUCCESS;
}

// 以提交锁协调停止与本次 USB 写入。
int32_t NetworkDdkService::SubmitNcmBlock(const std::shared_ptr<NetworkServiceImpl>& impl,
                                          std::vector<uint8_t>& ntb,
                                          size_t count,
                                          bool& cancelled)
{
    int32_t sent = 0;
    int32_t ret;
    uint32_t packet = impl->ncmOutPacket;
    if (impl->txTerminationMode == TX_TERMINATION_PADDING && ntb.size() % packet == 0 &&
        ntb.size() < impl->ntbOutDeviceMax) {
        if (ntb.size() >= NCM_MAX_BLOCK_LENGTH) {
            throw std::bad_alloc();
        }
        ntb.push_back(0);
        WriteU16LE(ntb.data() + NTH_BLOCK_LENGTH_OFFSET, static_cast<uint16_t>(ntb.size()));
    }
    // 以提交锁协调 Stop 与实际 USB 写入，释放队列锁后执行输入输出。
    std::lock_guard<std::mutex> submit(impl->txSubmitMutex);
    std::unique_lock<std::mutex> lock(impl->txMutex);
    if (!impl->txRunning || !impl->txAccepting || !impl->txAggrActive) {
        std::lock_guard<std::mutex> stats(impl->statsMutex);
        impl->stats.txDropped += count;
        impl->txBatch.clear();
        impl->txWorkBuffer.swap(ntb);
        cancelled = true;
        return HDF_SUCCESS;
    }
    // 实际提交边界；Stop 等待这一笔有限时长的 USB 写入结束。
    lock.unlock();
    ret = osAdapter_->BulkWrite(impl->netFd, ntb.data(), static_cast<uint32_t>(ntb.size()), sent, DEFAULT_TIMEOUT_MS);
    if (ret == HDF_SUCCESS && sent != static_cast<int32_t>(ntb.size())) {
        ret = NETWORK_DDK_IO_ERROR;
    }
    return ret;
}
} // 命名空间 V1_0
} // 命名空间 NetworkDdk
} // 命名空间 Usb
} // 命名空间 HDI
} // 命名空间 OHOS
