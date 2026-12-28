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

/**
 * @file network_liteos_adapter.cpp
 * @brief LiteOS 网络适配占位实现，未提供实际 USB 网络业务。
 * 设备打开和业务操作返回不支持，关闭用于完成空资源收尾。
 */

#include "network_liteos_adapter.h"
#include "network_ddk_err_code.h"
#include "hdf_log.h"

#define HDF_LOG_TAG network_liteos_adapter

namespace OHOS {
namespace HDI {
namespace Usb {
namespace NetworkDdk {
namespace V1_0 {

int32_t
LiteOsNetworkOsAdapter::OpenDevice(uint32_t busNum, uint32_t devAddr, int32_t& netFd, AdapterNetDeviceInfo* info)
{
    (void)busNum;
    (void)devAddr;
    (void)info;
    netFd = -1;
    HDF_LOGE("LiteOS: OpenDevice not supported");
    return NETWORK_DDK_NOT_SUPPORTED;
}

int32_t LiteOsNetworkOsAdapter::CloseDevice(int32_t netFd)
{
    (void)netFd;
    return NETWORK_DDK_SUCCESS;
}

int32_t LiteOsNetworkOsAdapter::StartDevice(int32_t netFd, uint32_t protocol)
{
    return NETWORK_DDK_NOT_SUPPORTED;
}

int32_t LiteOsNetworkOsAdapter::StopDevice(int32_t netFd)
{
    return NETWORK_DDK_NOT_SUPPORTED;
}

int32_t LiteOsNetworkOsAdapter::ControlTransfer(int32_t netFd,
                                                uint8_t requestType,
                                                uint8_t request,
                                                uint16_t value,
                                                uint16_t index,
                                                uint8_t* data,
                                                uint32_t dataLen,
                                                int32_t& transferred,
                                                uint32_t timeoutMs,
                                                int32_t* nativeError)
{
    return NETWORK_DDK_NOT_SUPPORTED;
}

int32_t LiteOsNetworkOsAdapter::BulkWrite(
    int32_t netFd, const uint8_t* data, uint32_t dataLen, int32_t& sent, uint32_t timeoutMs, int32_t* nativeError)
{
    return NETWORK_DDK_NOT_SUPPORTED;
}

int32_t
LiteOsNetworkOsAdapter::BulkRead(int32_t netFd, uint8_t* buffer, uint32_t bufLen, int32_t& received, uint32_t timeoutMs)
{
    return NETWORK_DDK_NOT_SUPPORTED;
}

int32_t LiteOsNetworkOsAdapter::GetLinkState(int32_t netFd, bool& up)
{
    return NETWORK_DDK_NOT_SUPPORTED;
}

int32_t LiteOsNetworkOsAdapter::RegisterLinkMonitor(int32_t netFd, NetlinkEventCallback cb, void* ctx)
{
    return NETWORK_DDK_NOT_SUPPORTED;
}

int32_t LiteOsNetworkOsAdapter::GetMacAddr(int32_t netFd, uint8_t* mac)
{
    return NETWORK_DDK_NOT_SUPPORTED;
}

int32_t LiteOsNetworkOsAdapter::SetMacAddr(int32_t netFd, const uint8_t* mac)
{
    return NETWORK_DDK_NOT_SUPPORTED;
}

int32_t LiteOsNetworkOsAdapter::GetMtu(int32_t netFd, uint32_t& mtu)
{
    return NETWORK_DDK_NOT_SUPPORTED;
}

int32_t LiteOsNetworkOsAdapter::SetPacketFilter(int32_t netFd, uint16_t filterBitmap, int32_t* nativeError)
{
    return NETWORK_DDK_NOT_SUPPORTED;
}

int32_t
LiteOsNetworkOsAdapter::SetMulticastFilter(int32_t netFd, const uint8_t* macList, uint32_t count, int32_t* nativeError)
{
    return NETWORK_DDK_NOT_SUPPORTED;
}

int32_t LiteOsNetworkOsAdapter::QueryCapabilities(int32_t netFd, uint32_t protocol, uint32_t& caps)
{
    return NETWORK_DDK_NOT_SUPPORTED;
}

int32_t LiteOsNetworkOsAdapter::QueryNcmParams(
    int32_t netFd, bool& format32Bit, uint32_t& ntbInMaxSize, uint32_t& ntbOutMaxSize, uint16_t& ntbOutAlignment)
{
    return NETWORK_DDK_NOT_SUPPORTED;
}

int32_t LiteOsNetworkOsAdapter::GetMaxRxBufferSize(int32_t netFd, uint32_t& rxBufSize)
{
    return NETWORK_DDK_NOT_SUPPORTED;
}

} // 命名空间 V1_0
} // 命名空间 NetworkDdk
} // 命名空间 Usb
} // 命名空间 HDI
} // 命名空间 OHOS
