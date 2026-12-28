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

#define HDF_LOG_TAG network_ddk_service
using namespace OHOS::HDI::Usb::Ddk;
namespace OHOS {
namespace HDI {
namespace Usb {
namespace NetworkDdk {
namespace V1_0 {

static constexpr uint8_t USB_REQUEST_TYPE_MASK = 0x60;
static constexpr uint8_t USB_REQUEST_TYPE_VENDOR = 0x40;

int32_t NetworkDdkService::GetProtocol(const NetworkDdkDevice& dev, uint32_t& protocol)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return NETWORK_DDK_NO_PERM;
    }
    auto impl = GetImpl(dev.deviceId);
    if (impl == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    protocol = impl->protocol;
    HDF_LOGI("GetProtocol: protocol=%{public}u", protocol);
    return NETWORK_DDK_SUCCESS;
}

int32_t NetworkDdkService::GetDeviceInfo(const NetworkDdkDevice& dev, NetworkDeviceInfo& info)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return NETWORK_DDK_NO_PERM;
    }
    auto impl = GetImpl(dev.deviceId);
    if (impl == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    std::lock_guard<std::mutex> lifecycle(impl->lifecycleMutex);
    if (impl->macReconfigurationFailed.load()) {
        return NETWORK_DDK_IO_ERROR;
    }

    info = impl->cachedInfo;
    HDF_LOGI("GetDeviceInfo: vid=0x%{public}04X pid=0x%{public}04X "
             "ctrlIf=%{public}u dataIf=%{public}u maxFrame=%{public}u maxSeg=%{public}u "
             "proto=%{public}u caps=0x%{public}08X",
             info.vid,
             info.pid,
             info.controlInterface,
             info.dataInterface,
             info.maxFrameSize,
             info.maxSegmentSize,
             static_cast<uint32_t>(info.protocol),
             info.capabilities);
    return NETWORK_DDK_SUCCESS;
}

int32_t NetworkDdkService::GetCapabilities(const NetworkDdkDevice& dev, uint32_t& capFlags)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return NETWORK_DDK_NO_PERM;
    }
    auto impl = GetImpl(dev.deviceId);
    if (impl == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    capFlags = impl->capabilities;
    return NETWORK_DDK_SUCCESS;
}

int32_t NetworkDdkService::GetMacAddr(const NetworkDdkDevice& dev, std::vector<uint8_t>& mac)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return NETWORK_DDK_NO_PERM;
    }
    auto impl = GetImpl(dev.deviceId);
    if (impl == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    std::lock_guard<std::mutex> lifecycle(impl->lifecycleMutex);
    if (impl->macReconfigurationFailed.load()) {
        return NETWORK_DDK_IO_ERROR;
    }

    mac.resize(MAC_ADDRESS_LENGTH);
    std::copy_n(impl->mac, MAC_ADDRESS_LENGTH, mac.begin());

    bool allZero = true;
    for (size_t i = 0; i < MAC_ADDRESS_LENGTH; i++) {
        if (impl->mac[i] != 0) {
            allZero = false;
            break;
        }
    }
    HDF_LOGI("GetMacAddr: %{public}02x:%{public}02x:%{public}02x:%{public}02x:%{public}02x:%{public}02x %{public}s",
             impl->mac[0],
             impl->mac[1],
             impl->mac[2],
             impl->mac[3],
             impl->mac[4],
             impl->mac[5],
             allZero ? "(empty — MAC not available from device)" : "");
    return NETWORK_DDK_SUCCESS;
}

int32_t NetworkDdkService::SetMacAddr(const NetworkDdkDevice& dev, const std::vector<uint8_t>& mac)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return NETWORK_DDK_NO_PERM;
    }
    auto impl = GetImpl(dev.deviceId);
    if (impl == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    if (mac.size() < MAC_ADDRESS_LENGTH) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }
    std::lock_guard<std::mutex> lifecycle(impl->lifecycleMutex);
    if (impl->macReconfigurationFailed.load()) {
        return NETWORK_DDK_IO_ERROR;
    }
    if (impl->protocol == NETWORK_PROTO_CDC_NCM && impl->isStarted) {
        return NETWORK_DDK_DEVICE_BUSY;
    }
    if (!impl->isOpen || impl->isClosing) {
        return NETWORK_DDK_DEVICE_CLOSED;
    }
    if (!(impl->capabilities & NETWORK_CAP_SET_MAC_ADDR)) {
        RecordNotSupported(impl);
        return NETWORK_DDK_NOT_SUPPORTED;
    }

    AdapterMacResult result;
    int32_t ret = impl->protocol == NETWORK_PROTO_CDC_NCM ?
                      osAdapter_->ReconfigureMacAddr(impl->netFd, mac.data(), result) :
                      osAdapter_->SetMacAddr(impl->netFd, mac.data());
    if (ret != HDF_SUCCESS) {
        return RecordMacFailure(impl, result, ret);
    }
    if (impl->protocol == NETWORK_PROTO_CDC_NCM) {
        std::lock_guard<std::mutex> tx(impl->txMutex);
        impl->ntbSequence = 0;
    }

    std::copy_n(mac.data(), MAC_ADDRESS_LENGTH, impl->mac);
    impl->cachedInfo.mac.assign(mac.data(), mac.data() + MAC_ADDRESS_LENGTH);
    HDF_LOGI("SetMacAddr: OK %{public}02x:%{public}02x:%{public}02x:%{public}02x:%{public}02x:%{public}02x",
             mac[0],
             mac[1],
             mac[2],
             mac[3],
             mac[4],
             mac[5]);
    return NETWORK_DDK_SUCCESS;
}

int32_t NetworkDdkService::GetMtu(const NetworkDdkDevice& dev, uint32_t& mtu)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return NETWORK_DDK_NO_PERM;
    }
    auto impl = GetImpl(dev.deviceId);
    if (impl == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    mtu = impl->mtu;
    HDF_LOGI("GetMtu: mtu=%{public}u", mtu);
    return NETWORK_DDK_SUCCESS;
}

int32_t NetworkDdkService::GetLinkState(const NetworkDdkDevice& dev, NetworkLinkStateInfo& info)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return NETWORK_DDK_NO_PERM;
    }
    auto impl = GetImpl(dev.deviceId);
    if (!impl) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    if ((impl->protocol <= NETWORK_PROTO_RNDIS)) {
        if (!impl->notificationSupported) {
            return NETWORK_DDK_NOT_SUPPORTED;
        }
        std::lock_guard<std::mutex> lock(impl->ecmLinkMutex);
        info = impl->ecmLinkState;
        return NETWORK_DDK_SUCCESS;
    }
    bool up = false;
    int32_t ret = osAdapter_->GetLinkState(impl->netFd, up);
    if (ret != HDF_SUCCESS) {
        RecordError(impl, MapAdapterError(ret));
        return MapAdapterError(ret);
    }
    impl->linkUp = up;
    info.linkState = up ? 1 : 0;
    info.monitorState = 0;
    return NETWORK_DDK_SUCCESS;
}

int32_t NetworkDdkService::SetPacketFilter(const NetworkDdkDevice& dev, uint16_t filterBitmap)
{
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
    if (!(impl->capabilities & NETWORK_CAP_PACKET_FILTER)) {
        RecordNotSupported(impl);
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    // Open 完成协议准备后即可配置过滤位图。
    if (((impl->protocol > NETWORK_PROTO_RNDIS) && !impl->isStarted) || impl->isClosing) {
        return NETWORK_DDK_DEVICE_CLOSED;
    }

    uint64_t operationStart = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    int32_t nativeError = 0;
    int32_t ret = osAdapter_->SetPacketFilter(impl->netFd, filterBitmap, &nativeError);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("SetPacketFilter: FAILED filter=0x%{public}04X ret=%{public}d", filterBitmap, ret);
        RecordFilterFailure(impl, operationStart, ret, nativeError);
        return MapAdapterError(ret);
    }
    HDF_LOGI("SetPacketFilter: OK filter=0x%{public}04X", filterBitmap);
    return NETWORK_DDK_SUCCESS;
}

int32_t
NetworkDdkService::SetMulticastFilter(const NetworkDdkDevice& dev, const std::vector<uint8_t>& macList, uint32_t count)
{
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
    if (count > MAX_MULTICAST_ENTRIES) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }
    if (count > 0 && macList.empty()) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }
    if (count > 0 && macList.size() < count * MAC_ADDRESS_LENGTH) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }
    if (!(impl->capabilities & NETWORK_CAP_MULTICAST_FILTER)) {
        RecordNotSupported(impl);
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    // Open 后按设备声明容量配置组播地址表。
    if (((impl->protocol > NETWORK_PROTO_RNDIS) && !impl->isStarted) || impl->isClosing) {
        return NETWORK_DDK_DEVICE_CLOSED;
    }

    const uint8_t* data = count > 0 ? macList.data() : nullptr;
    uint64_t operationStart = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    int32_t nativeError = 0;
    int32_t ret = osAdapter_->SetMulticastFilter(impl->netFd, data, count, &nativeError);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("SetMulticastFilter: FAILED count=%{public}u ret=%{public}d", count, ret);
        RecordFilterFailure(impl, operationStart, ret, nativeError);
        return MapAdapterError(ret);
    }
    HDF_LOGI("SetMulticastFilter: OK count=%{public}u", count);
    return NETWORK_DDK_SUCCESS;
}

int32_t NetworkDdkService::GetStats(const NetworkDdkDevice& dev, NetworkStats& stats)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return NETWORK_DDK_NO_PERM;
    }
    auto impl = GetImpl(dev.deviceId);
    if (impl == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }

    // 持有独立统计锁复制计数快照。
    std::lock_guard<std::mutex> lock(impl->statsMutex);
    stats = impl->stats;
    HDF_LOGI("GetStats: rxPackets=%{public}llu rxBytes=%{public}llu txPackets=%{public}llu "
             "txBytes=%{public}llu rxErrors=%{public}llu rxDropped=%{public}llu",
             static_cast<unsigned long long>(stats.rxPackets),
             static_cast<unsigned long long>(stats.rxBytes),
             static_cast<unsigned long long>(stats.txPackets),
             static_cast<unsigned long long>(stats.txBytes),
             static_cast<unsigned long long>(stats.rxErrors),
             static_cast<unsigned long long>(stats.rxDropped));
    return NETWORK_DDK_SUCCESS;
}

int32_t NetworkDdkService::GetLastError(const NetworkDdkDevice& dev, NetworkErrorDetail& errorDetail)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return NETWORK_DDK_NO_PERM;
    }
    auto impl = GetImpl(dev.deviceId);
    if (impl == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }

    AdapterErrorDetail adapterError;
    if (osAdapter_->GetErrorDetail(impl->netFd, adapterError)) {
        std::lock_guard<std::mutex> lock(impl->errorMutex);
        if (adapterError.occurrence > impl->lastErrorTime) {
            impl->lastErrorTime = adapterError.occurrence;
            impl->lastError.errorCode = adapterError.errorCode;
            impl->lastError.nativeError = adapterError.nativeError;
            impl->lastError.description = adapterError.description;
        }
    }
    {
        std::lock_guard<std::mutex> lock(impl->errorMutex);
        errorDetail = impl->lastError;
    }
    HDF_LOGI("GetLastError: errorCode=%{public}d, nativeError=%{public}d, protocol=%{public}d, desc=%{public}s",
             errorDetail.errorCode,
             errorDetail.nativeError,
             static_cast<int>(errorDetail.protocol),
             errorDetail.description.c_str());
    return NETWORK_DDK_SUCCESS;
}


// 按传输方向准备调用方数据或接收存储。
static int32_t PrepareVendorBuffer(
    bool isIn, const std::vector<uint8_t>& data, uint32_t dataLen, std::vector<uint8_t>& rxData, uint8_t*& dataPtr)
{
    if (isIn) {
        // IN 方向分配接收数组，设备响应直接写入其数据区域。
        // 适配层使用数组实际容量作为控制传输的接收边界。
        try {
            rxData.resize(dataLen);
        } catch (const std::bad_alloc&) {
            return NETWORK_DDK_MEMORY_ERROR;
        }
        dataPtr = rxData.data();
    } else {
        // OUT 方向检查结构合法性后使用调用方载荷。
        if (dataLen > 0) {
            if (data.empty() || dataLen > data.size()) {
                return NETWORK_DDK_INVALID_PARAMETER;
            }
            dataPtr = const_cast<uint8_t*>(data.data());
        }
    }

    return NETWORK_DDK_SUCCESS;
}

int32_t NetworkDdkService::SendVendorRequest(const NetworkDdkDevice& dev,
                                             uint8_t requestType,
                                             uint8_t request,
                                             uint16_t value,
                                             uint16_t index,
                                             const std::vector<uint8_t>& data,
                                             uint32_t dataLen,
                                             std::vector<uint8_t>& rxData,
                                             int32_t& bytesTransferred)
{
    bytesTransferred = 0;
    rxData.clear();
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

    if ((requestType & USB_REQUEST_TYPE_MASK) != USB_REQUEST_TYPE_VENDOR) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }
    bool isIn = (requestType & USB_DIRECTION_IN) != 0;
    HDF_LOGI("SendVendorRequest: dir=%{public}s reqType=0x%{public}02X req=0x%{public}02X "
             "value=0x%{public}04X index=0x%{public}04X dataLen=%{public}u",
             isIn ? "IN" : "OUT",
             requestType,
             request,
             value,
             index,
             dataLen);

    // 按 USB 16 位 wLength 检查容量后分配接收数组。
    if (dataLen > MAX_CONTROL_TRANSFER_LENGTH) {
        HDF_LOGE("SendVendorRequest: dataLen=%{public}u exceeds control transfer limit %{public}u",
                 dataLen,
                 MAX_CONTROL_TRANSFER_LENGTH);
        return NETWORK_DDK_INVALID_PARAMETER;
    }

    return TransferVendorRequest(impl, requestType, request, value, index, data, dataLen, rxData, bytesTransferred);
}

int32_t NetworkDdkService::SetTxTerminationMode(const NetworkDdkDevice& dev, uint32_t mode)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return NETWORK_DDK_NO_PERM;
    }
    auto impl = GetImpl(dev.deviceId);
    if (!impl) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    if (impl->macReconfigurationFailed.load()) {
        return NETWORK_DDK_IO_ERROR;
    }
    if (mode > TX_TERMINATION_ZLP) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }
    std::lock_guard<std::mutex> lifecycle(impl->lifecycleMutex);
    if (impl->isStarted) {
        return NETWORK_DDK_DEVICE_BUSY;
    }
    int32_t ret = osAdapter_->SetTxTerminationMode(impl->netFd, mode);
    if (ret == HDF_SUCCESS) {
        impl->txTerminationMode = mode;
    }
    return MapAdapterError(ret);
}


// 保存 MAC 重配置阶段和底层错误。
int32_t NetworkDdkService::RecordMacFailure(const std::shared_ptr<NetworkServiceImpl>& impl,
                                            const AdapterMacResult& result,
                                            int32_t ret)
{
    if (result.reconfigurationStarted) {
        impl->macReconfigurationFailed.store(true);
    }
    const int32_t code = MapAdapterError(ret);
    std::lock_guard<std::mutex> error(impl->errorMutex);
    impl->lastErrorTime = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    impl->lastError.errorCode = code;
    impl->lastError.nativeError = result.nativeError;
    impl->lastError.protocol = static_cast<NetworkProtocol>(impl->protocol);
    impl->lastError.description =
        std::string(result.reconfigurationStarted ? "NCM MAC reconfiguration: " : "SetMacAddr: ") + result.stage +
        ": " + GetErrorDescription(code);
    HDF_LOGE(
        "SetMacAddr failed: stage=%{public}s ret=%{public}d native=%{public}d", result.stage, code, result.nativeError);
    return code;
}

// 合并本次过滤配置的适配层诊断。
void NetworkDdkService::RecordFilterFailure(const std::shared_ptr<NetworkServiceImpl>& impl,
                                            uint64_t operationStart,
                                            int32_t ret,
                                            int32_t nativeError)
{
    AdapterErrorDetail detail;
    if (impl->protocol == NETWORK_PROTO_RNDIS && osAdapter_->GetErrorDetail(impl->netFd, detail) &&
        detail.occurrence >= operationStart) {
        std::lock_guard<std::mutex> lock(impl->errorMutex);
        if (detail.occurrence > impl->lastErrorTime) {
            impl->lastErrorTime = detail.occurrence;
            impl->lastError.errorCode = detail.errorCode;
            impl->lastError.description = detail.description;
            impl->lastError.nativeError = detail.nativeError;
        }
    } else {
        RecordError(impl, MapAdapterError(ret), nativeError);
    }
}

// 完成控制传输并按实际字节数交付响应。
int32_t NetworkDdkService::TransferVendorRequest(const std::shared_ptr<NetworkServiceImpl>& impl,
                                                 uint8_t requestType,
                                                 uint8_t request,
                                                 uint16_t value,
                                                 uint16_t index,
                                                 const std::vector<uint8_t>& data,
                                                 uint32_t dataLen,
                                                 std::vector<uint8_t>& rxData,
                                                 int32_t& bytesTransferred)
{
    bool isIn = (requestType & USB_DIRECTION_IN) != 0;
    uint8_t* dataPtr = nullptr;
    int32_t preparation = PrepareVendorBuffer(isIn, data, dataLen, rxData, dataPtr);
    if (preparation != NETWORK_DDK_SUCCESS) {
        return preparation;
    }

    int32_t nativeError = 0;
    int32_t ret = osAdapter_->ControlTransfer(impl->netFd,
                                              requestType,
                                              request,
                                              value,
                                              index,
                                              dataPtr,
                                              dataLen,
                                              bytesTransferred,
                                              DEFAULT_TIMEOUT_MS,
                                              &nativeError);

    if (isIn && bytesTransferred > 0) {
        // 按设备实际返回字节数收缩数组，交付有效响应数据。
        if (static_cast<size_t>(bytesTransferred) < rxData.size()) {
            rxData.resize(static_cast<size_t>(bytesTransferred));
        }
    } else if (isIn && bytesTransferred <= 0) {
        rxData.clear();
    }

    if (ret != HDF_SUCCESS) {
        HDF_LOGE("SendVendorRequest: FAILED ret=%{public}d bytesTransferred=%{public}d", ret, bytesTransferred);
        RecordError(impl, MapAdapterError(ret), nativeError);
        return MapAdapterError(ret);
    }
    HDF_LOGI("SendVendorRequest: OK bytesTransferred=%{public}d rxLen=%{public}zu", bytesTransferred, rxData.size());
    return NETWORK_DDK_SUCCESS;
}
} // 命名空间 V1_0
} // 命名空间 NetworkDdk
} // 命名空间 Usb
} // 命名空间 HDI
} // 命名空间 OHOS
