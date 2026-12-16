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
 * @file network_liteos_adapter.h
 * @brief LiteOS 网络适配占位实现，未提供实际 USB 网络业务。
 * 设备打开和业务操作返回不支持，关闭用于完成空资源收尾。
 */

#ifndef NETWORK_LITEOS_ADAPTER_H
#define NETWORK_LITEOS_ADAPTER_H

#include "network_os_adapter.h"

namespace OHOS {
namespace HDI {
namespace Usb {
namespace NetworkDdk {
namespace V1_0 {

class LiteOsNetworkOsAdapter : public NetworkOsAdapter {
public:
    LiteOsNetworkOsAdapter() = default;
    ~LiteOsNetworkOsAdapter() override = default;

    int32_t OpenDevice(uint32_t busNum, uint32_t devAddr, int32_t& netFd, AdapterNetDeviceInfo* info) override;
    int32_t CloseDevice(int32_t netFd) override;

    int32_t StartDevice(int32_t netFd, uint32_t protocol) override;
    int32_t StopDevice(int32_t netFd) override;

    int32_t ControlTransfer(int32_t netFd,
                            uint8_t requestType,
                            uint8_t request,
                            uint16_t value,
                            uint16_t index,
                            uint8_t* data,
                            uint32_t dataLen,
                            int32_t& transferred,
                            uint32_t timeoutMs,
                            int32_t* nativeError = nullptr) override;

    int32_t BulkWrite(int32_t netFd,
                      const uint8_t* data,
                      uint32_t dataLen,
                      int32_t& sent,
                      uint32_t timeoutMs,
                      int32_t* nativeError = nullptr) override;
    int32_t BulkRead(int32_t netFd, uint8_t* buffer, uint32_t bufLen, int32_t& received, uint32_t timeoutMs) override;

    int32_t GetLinkState(int32_t netFd, bool& up) override;
    int32_t RegisterLinkMonitor(int32_t netFd, NetlinkEventCallback cb, void* ctx) override;
    int32_t GetMacAddr(int32_t netFd, uint8_t* mac) override;
    int32_t SetMacAddr(int32_t netFd, const uint8_t* mac) override;
    int32_t GetMtu(int32_t netFd, uint32_t& mtu) override;
    int32_t SetPacketFilter(int32_t netFd, uint16_t filterBitmap, int32_t* nativeError = nullptr) override;
    int32_t
    SetMulticastFilter(int32_t netFd, const uint8_t* macList, uint32_t count, int32_t* nativeError = nullptr) override;
    int32_t QueryCapabilities(int32_t netFd, uint32_t protocol, uint32_t& caps) override;
    int32_t QueryNcmParams(int32_t netFd,
                           bool& format32Bit,
                           uint32_t& ntbInMaxSize,
                           uint32_t& ntbOutMaxSize,
                           uint16_t& ntbOutAlignment) override;
    int32_t GetMaxRxBufferSize(int32_t netFd, uint32_t& rxBufSize) override;
};

} // 命名空间 V1_0
} // 命名空间 NetworkDdk
} // 命名空间 Usb
} // 命名空间 HDI
} // 命名空间 OHOS

#endif // NETWORK_LITEOS_ADAPTER_H 头文件保护
