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

#ifndef NETWORK_SERVICE_TEST_SUPPORT_H
#define NETWORK_SERVICE_TEST_SUPPORT_H
#include "hdf_base.h"
#include "network_linux_adapter.h"
#include "network_os_adapter.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <thread>
extern thread_local int serviceAllocationCountdown;
namespace OHOS::HDI::Usb::NetworkDdk::V1_0 {
// 记录设备边界结果，真实服务负责协议、队列、状态及错误转换。
class ServiceTestAdapter : public NetworkOsAdapter {
  public:
    bool failAfterCapabilities = false, failAfterCapacityQuery = false, throwOnOpen = false;
    uint32_t protocol = 0, caps = 15;
    bool notification = true, partialMac = false, shortWrite = false;
    int openResult = 0, openFd = 20, closeResult = 0, startResult = 0, stopResult = 0, capResult = 0, linkResult = 0;
    int macResult = 0, filterResult = 0, multiResult = 0, controlResult = 0, writeResult = 0, capacityResult = 0,
        terminationResult = 0;
    int transferred = 2, native = 110;
    EcmLinkCallback listener = nullptr;
    void *context = nullptr;
    int32_t OpenDevice(uint32_t, uint32_t, int32_t &fd, AdapterNetDeviceInfo *info) override {
        fd = openFd;
        if (throwOnOpen) {
            throw std::bad_alloc();
        }
        info->protocol = protocol;
        info->maxFrameSize = 1514;
        info->maxSegmentSize = 1500;
        info->notificationSupported = notification;
        info->ncm.rxMaxSize = 16384;
        info->ncm.txMaxSize = 16384;
        info->ncm.deviceOutMaxSize = 32768;
        info->ncm.outPacket = 512;
        info->ncm.maxDatagrams = 4;
        return openResult;
    }
    int32_t CloseDevice(int32_t) override {
        return closeResult;
    }
    int32_t StartDevice(int32_t, uint32_t) override {
        return startResult;
    }
    int32_t StopDevice(int32_t) override {
        return stopResult;
    }
    int32_t QueryCapabilities(int32_t, uint32_t, uint32_t &value) override {
        value = caps;
        if (failAfterCapabilities) {
            serviceAllocationCountdown = 0;
        }
        return capResult;
    }
    int32_t SetEcmLinkCallback(int32_t, EcmLinkCallback cb, void *ctx) override {
        listener = cb;
        context = ctx;
        return linkResult;
    }
    int32_t GetMaxRxBufferSize(int32_t, uint32_t &value) override {
        value = 16384;
        if (failAfterCapacityQuery) {
            serviceAllocationCountdown = 0;
        }
        return capacityResult;
    }
    int32_t ControlTransfer(int32_t, uint8_t, uint8_t, uint16_t, uint16_t, uint8_t *data, uint32_t len, int32_t &n,
                            uint32_t, int32_t *error = nullptr) override {
        n = transferred;
        if (error)
            *error = native;
        if (data && len)
            std::memset(data, 42, len);
        return controlResult;
    }
    int32_t BulkWrite(int32_t, const uint8_t *, uint32_t len, int32_t &n, uint32_t, int32_t *error = nullptr) override {
        n = len - (shortWrite ? 1 : 0);
        if (error)
            *error = native;
        return writeResult;
    }
    int32_t BulkRead(int32_t, uint8_t *, uint32_t, int32_t &n, uint32_t) override {
        n = 0;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        return NETWORK_DDK_TIMEOUT;
    }
    int32_t GetLinkState(int32_t, bool &up) override {
        up = true;
        return linkResult;
    }
    int32_t RegisterLinkMonitor(int32_t, NetlinkEventCallback, void *) override {
        return 0;
    }
    int32_t SetTxTerminationMode(int32_t, uint32_t) override {
        return terminationResult;
    }
    int32_t GetMacAddr(int32_t, uint8_t *) override {
        return macResult;
    }
    int32_t SetMacAddr(int32_t, const uint8_t *) override {
        return macResult;
    }
    int32_t ReconfigureMacAddr(int32_t, const uint8_t *, AdapterMacResult &r) override {
        r.reconfigurationStarted = partialMac;
        r.nativeError = native;
        return macResult;
    }
    int32_t GetMtu(int32_t, uint32_t &value) override {
        value = 1500;
        return 0;
    }
    int32_t SetPacketFilter(int32_t, uint16_t, int32_t *error = nullptr) override {
        if (error)
            *error = native;
        return filterResult;
    }
    int32_t SetMulticastFilter(int32_t, const uint8_t *, uint32_t, int32_t *error = nullptr) override {
        if (error)
            *error = native;
        return multiResult;
    }
    int32_t QueryNcmParams(int32_t, bool &, uint32_t &, uint32_t &, uint16_t &) override {
        return 0;
    }
};
} // namespace OHOS::HDI::Usb::NetworkDdk::V1_0
#endif
