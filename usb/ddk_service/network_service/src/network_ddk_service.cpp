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

#include "network_service_common.h"

#include <cinttypes>

#define HDF_LOG_TAG network_ddk_service
using namespace OHOS::HDI::Usb::Ddk;
namespace OHOS {
namespace HDI {
namespace Usb {
namespace NetworkDdk {
namespace V1_0 {

void NetworkDdkService::RecordError(const std::shared_ptr<NetworkServiceImpl>& impl, int32_t errorCode)
{
    std::lock_guard<std::mutex> lock(impl->errorMutex);
    impl->lastErrorTime = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    impl->lastError.errorCode = errorCode;
    impl->lastError.nativeError = 0;
    impl->lastError.protocol = static_cast<NetworkProtocol>(impl->protocol);
    impl->lastError.description = GetErrorDescription(errorCode);
}

void NetworkDdkService::RecordError(const std::shared_ptr<NetworkServiceImpl>& impl,
                                    int32_t errorCode,
                                    int32_t nativeError)
{
    std::lock_guard<std::mutex> lock(impl->errorMutex);
    impl->lastErrorTime = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    impl->lastError.errorCode = errorCode;
    impl->lastError.nativeError = nativeError;
    impl->lastError.protocol = static_cast<NetworkProtocol>(impl->protocol);
    impl->lastError.description = GetErrorDescription(errorCode);
}

void NetworkDdkService::RecordNotSupported(const std::shared_ptr<NetworkServiceImpl>& impl)
{
    std::lock_guard<std::mutex> lock(impl->errorMutex);
    impl->lastErrorTime = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    impl->lastError.errorCode = NETWORK_DDK_NOT_SUPPORTED;
    impl->lastError.nativeError = 0;
    impl->lastError.protocol = static_cast<NetworkProtocol>(impl->protocol);
    impl->lastError.description = GetErrorDescription(NETWORK_DDK_NOT_SUPPORTED);
}

int32_t NetworkDdkService::MapAdapterError(int32_t nativeError)
{
    switch (nativeError) {
        case HDF_SUCCESS:
            return NETWORK_DDK_SUCCESS;
        case HDF_ERR_TIMEOUT:
            return NETWORK_DDK_TIMEOUT;
        case HDF_DEV_ERR_NO_DEVICE:
            return NETWORK_DDK_DISCONNECTED;
        case HDF_DEV_ERR_OP:
        case HDF_ERR_IO:
            return NETWORK_DDK_IO_ERROR;
        case HDF_DEV_ERR_NODATA:
        case HDF_ERR_NOT_SUPPORT:
            return NETWORK_DDK_NOT_SUPPORTED;
        default:
            break;
    }
    // 正值按已有 DDK 错误码原值传递。
    if (nativeError > 0) {
        return nativeError;
    }
    // 未识别的非正值映射为通用输入输出错误。
    return NETWORK_DDK_IO_ERROR;
}

extern "C" INetworkPeripheralDdk* NetworkDdkImplGetInstance(void)
{
    try {
        std::shared_ptr<NetworkOsAdapter> osAdapter;
#ifdef __LITEOS__
        osAdapter = std::make_shared<LiteOsNetworkOsAdapter>();
#else
        osAdapter = std::make_shared<LinuxNetworkOsAdapter>();
#endif
        return new (std::nothrow) NetworkDdkService(osAdapter);
    } catch (const std::bad_alloc&) {
        return nullptr;
    }
}

void NetworkServiceImpl::StopTxAggregation()
{
    {
        std::lock_guard<std::mutex> lock(txMutex);
        txAccepting = false;
    }
    txChanged.notify_all();
    {
        std::lock_guard<std::mutex> submit(txSubmitMutex);
        std::lock_guard<std::mutex> lock(txMutex);
        txRunning = false;
        txAggrActive.store(false, std::memory_order_release);
    }
    txChanged.notify_all();
    if (txAggrThread.joinable()) {
        txAggrThread.join();
    }
}

NetworkDdkService::NetworkDdkService(std::shared_ptr<NetworkOsAdapter> osAdapter) :
    osAdapter_(osAdapter)
{
}

NetworkDdkService::~NetworkDdkService()
{
}

bool NetworkDdkService::IsReady() const
{
    return osAdapter_ != nullptr;
}

void NetworkDdkService::Shutdown()
{
    if (!IsReady()) {
        return;
    }
    osAdapter_->StopLinkMonitoring();
    // 驱动卸载与请求分发的协调由 HDF 生命周期提供。
    for (auto it = devMap_.begin(); it != devMap_.end();) {
        it->second->StopEcmRx();
        it->second->StopEcmLink();
        int32_t closeResult = CloseOpenedDevice(it->second);
        if (closeResult == HDF_SUCCESS) {
            it = devMap_.erase(it);
        } else {
            HDF_LOGW("Shutdown: device=%{public}" PRIu64 " cleanup returned %{public}d", it->first, closeResult);
            ++it;
        }
    }
}

std::shared_ptr<NetworkServiceImpl> NetworkDdkService::FindDevice(uint64_t deviceId)
{
    std::shared_lock<std::shared_mutex> lock(devMapMutex_);
    auto it = devMap_.find(deviceId);
    return it == devMap_.end() ? nullptr : it->second;
}

std::shared_ptr<NetworkServiceImpl> NetworkDdkService::GetImpl(uint64_t deviceId)
{
    auto impl = FindDevice(deviceId);
    if (impl == nullptr || impl->ownerPid != OHOS::IPCSkeleton::GetCallingPid() || !impl->isOpen || impl->isClosing) {
        return nullptr;
    }
    return impl;
}

void NetworkDdkService::RemoveDevice(uint64_t deviceId)
{
    std::unique_lock<std::shared_mutex> lock(devMapMutex_);
    devMap_.erase(deviceId);
}

uint32_t NetworkDdkService::ProbeCapabilities(const std::shared_ptr<NetworkServiceImpl>& impl)
{
    uint32_t caps = 0;
    int32_t ret = osAdapter_->QueryCapabilities(impl->netFd, impl->protocol, caps);
    if (ret != HDF_SUCCESS) {
        HDF_LOGW("ProbeCapabilities: QueryCapabilities from adapter failed, ret=%{public}d", ret);
        // 适配层查询失败时，按协议提供当前既有能力集合。
        caps = NETWORK_CAP_PACKET_FILTER | NETWORK_CAP_STATS;
        if ((impl->protocol <= NETWORK_PROTO_RNDIS)) {
            caps |= NETWORK_CAP_MULTICAST_FILTER | NETWORK_CAP_SET_MAC_ADDR;
        }
    }
    return caps;
}

int32_t NetworkDdkService::Init()
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return NETWORK_DDK_NO_PERM;
    }
    return IsReady() ? NETWORK_DDK_SUCCESS : NETWORK_DDK_INIT_ERROR;
}

int32_t NetworkDdkService::Release()
{
    return VerifyPermission(PERMISSION_NAME) ? NETWORK_DDK_SUCCESS : NETWORK_DDK_NO_PERM;
}

// 先占设备表项，再取得适配资源；成功完成准备后才向调用方交付。
// 累计已接受发送的最终结果，使用原始以太网帧字节数。
static void OnRndisTxComplete(void* context, const AdapterTxResult& result)
{
    auto* impl = static_cast<NetworkServiceImpl*>(context);
    {
        std::lock_guard<std::mutex> lock(impl->statsMutex);
        if (result.errorCode == HDF_SUCCESS) {
            ++impl->stats.txPackets;
            impl->stats.txBytes += result.frameBytes;
        } else {
            ++impl->stats.txDropped;
            if (!result.stopCancelled) {
                ++impl->stats.txErrors;
            }
        }
    }
    if (result.errorCode != HDF_SUCCESS && !result.stopCancelled) {
        std::lock_guard<std::mutex> lock(impl->errorMutex);
        impl->lastErrorTime = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
        impl->lastError.errorCode = result.errorCode;
        impl->lastError.nativeError = result.nativeError;
        impl->lastError.protocol = static_cast<NetworkProtocol>(impl->protocol);
        impl->lastError.description = "RNDIS asynchronous transmit completion failed";
    }
}

int32_t NetworkDdkService::Open(uint64_t deviceId, NetworkDdkDevice& dev, uint32_t& maxFrameSize)
{
    HDF_LOGI("Open: deviceId=0x%{public}016" PRIx64, deviceId);

    if (!VerifyPermission(PERMISSION_NAME)) {
        return NETWORK_DDK_NO_PERM;
    }

    uint32_t busNum = static_cast<uint32_t>((deviceId >> USB_DEVICE_ADDRESS_BITS) & USB_DEVICE_ADDRESS_MASK);
    uint32_t devAddr = static_cast<uint32_t>(deviceId & USB_DEVICE_ADDRESS_MASK);

    maxFrameSize = 0;
    std::shared_ptr<NetworkServiceImpl> impl;
    try {
        impl = std::make_shared<NetworkServiceImpl>();
        impl->cachedInfo.mac.resize(MAC_ADDRESS_LENGTH);
    } catch (const std::bad_alloc&) {
        return NETWORK_DDK_MEMORY_ERROR;
    }
    if (impl == nullptr) {
        HDF_LOGE("Open: malloc failed");
        return NETWORK_DDK_MEMORY_ERROR;
    }
    impl->deviceId = deviceId;
    impl->ownerPid = OHOS::IPCSkeleton::GetCallingPid();
    if (impl->ownerPid <= 0) {
        return NETWORK_DDK_NO_PERM;
    }
    std::lock_guard<std::mutex> lifecycleLock(impl->lifecycleMutex);
    {
        std::unique_lock<std::shared_mutex> lock(devMapMutex_);
        try {
            if (!devMap_.emplace(deviceId, impl).second) {
                return NETWORK_DDK_DEVICE_BUSY;
            }
        } catch (const std::bad_alloc&) {
            return NETWORK_DDK_MEMORY_ERROR;
        }
    }

    return OpenReservedDevice(impl, busNum, devAddr, dev, maxFrameSize);
}


int32_t NetworkDdkService::Close(const NetworkDdkDevice& dev)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return NETWORK_DDK_NO_PERM;
    }

    auto impl = FindDevice(dev.deviceId);
    if (impl == nullptr || impl->ownerPid != OHOS::IPCSkeleton::GetCallingPid()) {
        return NETWORK_DDK_SUCCESS;
    }

    std::lock_guard<std::mutex> lock(impl->lifecycleMutex);
    if (!impl->isOpen && impl->netFd < 0) {
        return NETWORK_DDK_SUCCESS;
    }
    int32_t closeResult = CloseOpenedDevice(impl);
    if (closeResult != HDF_SUCCESS) {
        return closeResult;
    }
    RemoveDevice(dev.deviceId);
    return NETWORK_DDK_SUCCESS;
}

// 按当前进度释放适配资源，返回设备回收结果。
int32_t NetworkDdkService::CloseOpenedDevice(const std::shared_ptr<NetworkServiceImpl>& impl)
{
    // 未发布的 Open 失败实例仍按适配句柄继续回收已取得资源。
    if (!impl->isOpen && impl->netFd >= 0) {
        int32_t result = osAdapter_->CloseDevice(impl->netFd);
        if (result != HDF_SUCCESS) {
            return MapAdapterError(result);
        }
        impl->netFd = -1;
        return HDF_SUCCESS;
    }

    if ((impl->protocol <= NETWORK_PROTO_RNDIS)) {
        // 回收设备持有的发送与适配资源。
        if (impl->protocol == NETWORK_PROTO_CDC_NCM) {
            impl->StopTxAggregation();
            {
                std::lock_guard<std::mutex> stats(impl->statsMutex);
                impl->stats.txDropped += impl->txPendingFrames.size();
            }
            impl->txPendingFrames.clear();
            std::vector<uint8_t>().swap(impl->txWorkBuffer);
            std::vector<std::vector<uint8_t>>().swap(impl->txBatch);
        }
        impl->isClosing = true;
        if (impl->isStarted) {
            int32_t ret = osAdapter_->StopDevice(impl->netFd);
            if (ret != HDF_SUCCESS) {
                return MapAdapterError(ret);
            }
            impl->isStarted = false;
        }
        int32_t ret = impl->netFd < 0 ? HDF_SUCCESS : osAdapter_->CloseDevice(impl->netFd);
        if (ret != HDF_SUCCESS) {
            return MapAdapterError(ret);
        }
        impl->netFd = -1;
        impl->isOpen = false;
        return HDF_SUCCESS;
    }

    return NETWORK_DDK_NOT_SUPPORTED;
}

int32_t NetworkDdkService::Start(const NetworkDdkDevice& dev)
{
    HDF_LOGI("Start: device=%{public}" PRIu64, dev.deviceId);
    if (!VerifyPermission(PERMISSION_NAME)) {
        return NETWORK_DDK_NO_PERM;
    }

    auto impl = GetImpl(dev.deviceId);
    if (impl == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    if (!impl->isOpen || impl->isClosing) {
        return NETWORK_DDK_DEVICE_CLOSED;
    }

    if ((impl->protocol <= NETWORK_PROTO_RNDIS)) {
        std::lock_guard<std::mutex> lifecycle(impl->lifecycleMutex);
        if (impl->macReconfigurationFailed.load()) {
            return NETWORK_DDK_IO_ERROR;
        }
        if (impl->stopIncomplete) {
            return NETWORK_DDK_IO_ERROR;
        }
        if (impl->isStarted) {
            return NETWORK_DDK_SUCCESS;
        }
        int32_t ret = osAdapter_->StartDevice(impl->netFd, impl->protocol);
        if (ret != HDF_SUCCESS) {
            RecordError(impl, MapAdapterError(ret));
            return MapAdapterError(ret);
        }
        if (impl->protocol == NETWORK_PROTO_CDC_NCM) {
            {
                std::lock_guard<std::mutex> tx(impl->txMutex);
                impl->txAccepting = true;
                impl->txRunning = true;
            }
            impl->txChanged.notify_all();
        }
        impl->isStarted = true;
        {
            std::lock_guard<std::mutex> lock(impl->ecmRxMutex);
            impl->ecmRxRunning = true;
        }
        impl->ecmRxChanged.notify_all();
        return NETWORK_DDK_SUCCESS;
    }

    return NETWORK_DDK_NOT_SUPPORTED;
}

int32_t NetworkDdkService::Stop(const NetworkDdkDevice& dev)
{
    HDF_LOGI("Stop: device=%{public}" PRIu64, dev.deviceId);
    if (!VerifyPermission(PERMISSION_NAME)) {
        return NETWORK_DDK_NO_PERM;
    }

    auto impl = GetImpl(dev.deviceId);
    if (impl == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    if (!impl->isStarted) {
        return NETWORK_DDK_SUCCESS; // 重复停止已停止的设备按成功处理。
    }

    if ((impl->protocol <= NETWORK_PROTO_RNDIS)) {
        impl->stopIncomplete = true;
        int32_t rndisStopResult = HDF_SUCCESS;

        if (impl->protocol == NETWORK_PROTO_RNDIS) {
            {
                std::lock_guard<std::mutex> rx(impl->ecmRxMutex);
                impl->ecmRxRunning = false;
                impl->ecmRxChanged.notify_all();
            }
            std::lock_guard<std::mutex> tx(impl->txMutex);
            rndisStopResult = osAdapter_->StopDevice(impl->netFd);
        }
        if (impl->protocol == NETWORK_PROTO_CDC_NCM) {
            StopNcmTransfer(impl);
        }
        DrainRxForStop(impl);
        if (rndisStopResult != HDF_SUCCESS) {
            RecordError(impl, MapAdapterError(rndisStopResult));
            return MapAdapterError(rndisStopResult);
        }
        std::lock_guard<std::mutex> tx(impl->txMutex);
        if (impl->protocol != NETWORK_PROTO_RNDIS) {
            int32_t ret = osAdapter_->StopDevice(impl->netFd);
            if (ret != HDF_SUCCESS) {
                RecordError(impl, MapAdapterError(ret));
                return MapAdapterError(ret);
            }
        }
        impl->isStarted = false;
        impl->stopIncomplete = false;
        return NETWORK_DDK_SUCCESS;
    }

    return NETWORK_DDK_NOT_SUPPORTED;
}


// 保存适配层已确认的设备信息。
void NetworkDdkService::CacheOpenedDevice(const std::shared_ptr<NetworkServiceImpl>& impl,
                                          int32_t adapterFd,
                                          const AdapterNetDeviceInfo& adapterInfo)
{
    impl->netFd = adapterFd;
    impl->protocol = adapterInfo.protocol;
    impl->lastError.protocol = static_cast<NetworkProtocol>(adapterInfo.protocol);
    std::copy_n(adapterInfo.mac, MAC_ADDRESS_LENGTH, impl->mac);
    impl->mtu = adapterInfo.maxSegmentSize;
    // 保存本次打开已确认的设备信息。
    impl->cachedInfo.vid = adapterInfo.vid;
    impl->cachedInfo.pid = adapterInfo.pid;
    impl->cachedInfo.mac.assign(adapterInfo.mac, adapterInfo.mac + MAC_ADDRESS_LENGTH);
    impl->cachedInfo.controlInterface = adapterInfo.controlInterface;
    impl->cachedInfo.dataInterface = adapterInfo.dataInterface;
    impl->cachedInfo.maxFrameSize = adapterInfo.maxFrameSize;
    impl->cachedInfo.maxSegmentSize = adapterInfo.maxSegmentSize;
    impl->cachedInfo.protocol = static_cast<NetworkProtocol>(adapterInfo.protocol);
}

// 按设备参数准备 NCM 单发送线程。
int32_t NetworkDdkService::PrepareNcmTransfer(const std::shared_ptr<NetworkServiceImpl>& impl,
                                              const AdapterNetDeviceInfo& adapterInfo)
{
    if (impl->protocol != NETWORK_PROTO_CDC_NCM) {
        return NETWORK_DDK_SUCCESS;
    }
    impl->ntbInMaxSize = adapterInfo.ncm.rxMaxSize;
    impl->ntbOutMaxSize = adapterInfo.ncm.txMaxSize;
    impl->ncmOutPacket = adapterInfo.ncm.outPacket;
    impl->ntbOutDeviceMax = adapterInfo.ncm.deviceOutMaxSize;
    impl->ntbOutAlignment = adapterInfo.ncm.outAlignment;
    impl->ntbOutDivisor = adapterInfo.ncm.outDivisor;
    impl->ntbOutRemainder = adapterInfo.ncm.outRemainder;
    impl->ntbMaxDatagrams = adapterInfo.ncm.maxDatagrams;
    try {
        impl->txWorkBuffer.reserve(impl->ntbOutMaxSize + 1);
        impl->txBatch.reserve(impl->ntbMaxDatagrams);
        impl->txAggrActive = true;
        impl->txAggrThread = std::thread(&NetworkDdkService::TxAggregationLoop, this, impl);
    } catch (const std::exception&) {
        impl->StopTxAggregation();
        if (CloseOpenedDevice(impl) == HDF_SUCCESS) {
            RemoveDevice(impl->deviceId);
        }
        return NETWORK_DDK_MEMORY_ERROR;
    }
    return NETWORK_DDK_SUCCESS;
}

// 在已保留表项和生命周期锁下完成适配准备。
int32_t NetworkDdkService::OpenReservedDevice(const std::shared_ptr<NetworkServiceImpl>& impl,
                                              uint32_t busNum,
                                              uint32_t devAddr,
                                              NetworkDdkDevice& dev,
                                              uint32_t& maxFrameSize)
{
    AdapterNetDeviceInfo adapterInfo;
    int32_t adapterFd = -1;
    int32_t ret;
    try {
        ret = osAdapter_->OpenDevice(busNum, devAddr, adapterFd, &adapterInfo);
    } catch (const std::bad_alloc&) {
        ret = NETWORK_DDK_MEMORY_ERROR;
    }
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("Open: OpenDevice failed, ret=%{public}d", ret);
        impl->netFd = adapterFd;
        impl->isClosing = adapterFd >= 0;
        if (adapterFd < 0) {
            RemoveDevice(impl->deviceId);
        }
        return ret;
    }

    CacheOpenedDevice(impl, adapterFd, adapterInfo);

    ret = PrepareDeviceCapabilities(impl, adapterInfo);
    if (ret != NETWORK_DDK_SUCCESS) {
        return ret;
    }

    // 按协议准备发送资源和完成回调。

    ret = PrepareNcmTransfer(impl, adapterInfo);
    if (ret != NETWORK_DDK_SUCCESS) {
        return ret;
    }
    if (impl->protocol == NETWORK_PROTO_RNDIS) {
        ret = osAdapter_->SetRndisTxCallback(impl->netFd, OnRndisTxComplete, impl.get());
        if (ret != HDF_SUCCESS) {
            if (CloseOpenedDevice(impl) == HDF_SUCCESS) {
                RemoveDevice(impl->deviceId);
            }
            return MapAdapterError(ret);
        }
    }
    dev.deviceId = impl->deviceId;
    maxFrameSize = (impl->protocol <= NETWORK_PROTO_RNDIS) ? adapterInfo.maxFrameSize : 0;
    impl->isOpen = true;
    return NETWORK_DDK_SUCCESS;
}

// 查询能力并建立设备通知。
int32_t NetworkDdkService::PrepareDeviceCapabilities(const std::shared_ptr<NetworkServiceImpl>& impl,
                                                     const AdapterNetDeviceInfo& adapterInfo)
{
    int32_t ret;
    // 由适配层依据设备协议与声明查询能力。
    if ((impl->protocol <= NETWORK_PROTO_RNDIS)) {
        ret = osAdapter_->QueryCapabilities(impl->netFd, impl->protocol, impl->capabilities);
        if (ret != HDF_SUCCESS) {
            if (CloseOpenedDevice(impl) == HDF_SUCCESS) {
                RemoveDevice(impl->deviceId);
            }
            return MapAdapterError(ret);
        }
        impl->notificationSupported = adapterInfo.notificationSupported;
        if (impl->notificationSupported) {
            ret = osAdapter_->SetEcmLinkCallback(impl->netFd, OnEcmLinkState, impl.get());
            if (ret != HDF_SUCCESS) {
                if (CloseOpenedDevice(impl) == HDF_SUCCESS) {
                    RemoveDevice(impl->deviceId);
                }
                return MapAdapterError(ret);
            }
        }
    } else {
        impl->capabilities = ProbeCapabilities(impl);
    }
    impl->cachedInfo.capabilities = impl->capabilities;

    return NETWORK_DDK_SUCCESS;
}

// 停止 NCM 提交并等待当前批次结束后清理等待帧。
void NetworkDdkService::StopNcmTransfer(const std::shared_ptr<NetworkServiceImpl>& impl)
{
    {
        std::lock_guard<std::mutex> tx(impl->txMutex);
        impl->txAccepting = false;
    }
    impl->txChanged.notify_all();
    {
        std::lock_guard<std::mutex> submit(impl->txSubmitMutex);
        std::lock_guard<std::mutex> tx(impl->txMutex);
        impl->txRunning = false;
    }
    impl->txChanged.notify_all();
    std::unique_lock<std::mutex> tx(impl->txMutex);
    impl->txChanged.wait(tx, [&] { return !impl->txBusy; });
    {
        std::lock_guard<std::mutex> stats(impl->statsMutex);
        impl->stats.txDropped += impl->txPendingFrames.size();
    }
    impl->txPendingFrames.clear();
}

// 停止接收并等待正在读取和交付的工作结束。
void NetworkDdkService::DrainRxForStop(const std::shared_ptr<NetworkServiceImpl>& impl)
{
    std::unique_lock<std::mutex> lock(impl->ecmRxMutex);
    impl->ecmRxRunning = false;
    impl->ecmRxChanged.notify_all();
    impl->ecmRxChanged.wait(lock, [&] { return !impl->ecmReadBusy; });
    impl->ecmRxQueue.clear();
    lock.unlock();
}
} // 命名空间 V1_0
} // 命名空间 NetworkDdk
} // 命名空间 Usb
} // 命名空间 HDI
} // 命名空间 OHOS
