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


#include "network_linux_adapter_state.h"
namespace OHOS {
namespace HDI {
namespace Usb {
namespace NetworkDdk {
namespace V1_0 {
int32_t DetachAndClaimInterface(int32_t usbFd, unsigned int ifNum, char* driverOut, size_t driverOutLen)
{
    struct UsbdevfsDisconnectClaim dc = {};
    dc.interface = ifNum;
    dc.flags = 0;

    int32_t ret = ioctl(usbFd, USBDEVFS_DISCONNECT_CLAIM, &dc);
    if (ret < 0) {
        if (errno == ENODATA) {
            // 没有原驱动时尝试直接占用接口。
            ret = ioctl(usbFd, USBDEVFS_CLAIMINTERFACE, &ifNum);
            if (ret < 0) {
                HDF_LOGE("[接口Claim] 接口%{public}u CLAIMINTERFACE 失败, errno=%{public}d", ifNum, errno);
                return NETWORK_DDK_IO_ERROR;
            }
            if (driverOut != nullptr && driverOutLen > 0) {
                driverOut[0] = '\0';
            }
            HDF_LOGI("[接口Claim] 接口%{public}u 成功占用 (无内核驱动绑定)", ifNum);
            return HDF_SUCCESS;
        }
        if (errno == EINVAL) {
            // 接口编号不合法，按无效参数返回。
            return NETWORK_DDK_INVALID_PARAMETER;
        }
        // 组合操作失败时，现有路径继续尝试直接占用。
        HDF_LOGW(
            "[接口Claim] 接口%{public}u DISCONNECT_CLAIM 不支持(errno=%{public}d), 改用 CLAIMINTERFACE", ifNum, errno);
        ret = ioctl(usbFd, USBDEVFS_CLAIMINTERFACE, &ifNum);
        if (ret < 0) {
            HDF_LOGE("[接口Claim] 接口%{public}u CLAIMINTERFACE 失败, errno=%{public}d", ifNum, errno);
            return NETWORK_DDK_IO_ERROR;
        }
        if (driverOut != nullptr && driverOutLen > 0) {
            driverOut[0] = '\0';
        }
        HDF_LOGI("[接口Claim] 接口%{public}u 成功占用 (DISCONNECT_CLAIM不支持, 降级)", ifNum);
        return HDF_SUCCESS;
    }

    if (driverOut != nullptr && driverOutLen > 0) {
        strncpy(driverOut, dc.driver, driverOutLen - 1);
        driverOut[driverOutLen - 1] = '\0';
    }
    if (dc.driver[0] != '\0') {
        HDF_LOGI("[接口Claim] 接口%{public}u 已从驱动'%{public}s'剥离并成功占用", ifNum, dc.driver);
    } else {
        HDF_LOGI("[接口Claim] 接口%{public}u 成功占用 (无驱动绑定)", ifNum);
    }
    return HDF_SUCCESS;
}

void ReleaseInterface(int32_t usbFd, unsigned int ifNum)
{
    int32_t ret = ioctl(usbFd, USBDEVFS_RELEASEINTERFACE, &ifNum);
    if (ret < 0) {
        HDF_LOGW("[接口释放] 接口%{public}u RELEASEINTERFACE 失败, errno=%{public}d", ifNum, errno);
    } else {
        HDF_LOGI("[接口释放] 接口%{public}u 释放成功", ifNum);
    }
}


int32_t MapUsbFailure(int savedError)
{
    if (savedError == ETIMEDOUT) {
        return NETWORK_DDK_TIMEOUT;
    }
    if (savedError == ENODEV || savedError == ESHUTDOWN) {
        return NETWORK_DDK_DISCONNECTED;
    }
    return NETWORK_DDK_IO_ERROR;
}


int32_t LinuxNetworkOsAdapter::StartDevice(int32_t netFd, uint32_t protocol)
{
    HDF_LOGI("StartDevice: netFd=%{public}d, protocol=%{public}u", netFd, protocol);
    auto ctx = GetCtx(netFd);
    if (ctx == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }

    int32_t ret = HDF_SUCCESS;
    switch (protocol) {
        case NET_PROTO_CDC_ECM:
            ret = InitCdcEcm(netFd);
            break;
        case NET_PROTO_CDC_NCM:
            ret = HDF_SUCCESS;
            break;
        case NET_PROTO_RNDIS:
            if (!ctx->rndis) {
                return NETWORK_DDK_DEVICE_CLOSED;
            }
            {
                std::lock_guard<std::mutex> lock(ctx->rndis->mutex);
                if (ctx->rndis->stopping || ctx->rndis->closing || ctx->rndis->halting ||
                    ctx->rndis->completionFailed) {
                    return NETWORK_DDK_IO_ERROR;
                }
                ctx->rndis->accepting = true;
            }
            ret = HDF_SUCCESS;
            break;
        default:
            HDF_LOGW("StartDevice: unknown protocol=%{public}u", protocol);
            ret = NETWORK_DDK_PROTOCOL_ERROR;
            break;
    }

    if (ret == HDF_SUCCESS) {
        ctx->started = true;
        HDF_LOGI("StartDevice success: protocol=%{public}u", protocol);
    }
    return ret;
}

int32_t LinuxNetworkOsAdapter::StopDevice(int32_t netFd)
{
    HDF_LOGI("StopDevice: netFd=%{public}d", netFd);
    auto ctx = GetCtx(netFd);
    if (ctx == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }

    ctx->started = false;
    if (ctx->protocol == NET_PROTO_RNDIS) {
        return StopRndis(ctx, false);
    }
    return HDF_SUCCESS;
}

// 执行 USB 控制请求并返回原生错误及实际传输长度。
static int32_t TransferUsbControl(
    int32_t usbFd, UsbControlRequestData& ctrl, uint32_t dataLen, int32_t& transferred, int32_t* nativeError)
{
    int32_t ret = ioctl(usbFd, USBDEVFS_CONTROL, &ctrl);
    if (ret < 0) {
        int32_t savedError = errno;
        if (nativeError) {
            *nativeError = savedError;
        }
        HDF_LOGE("ControlTransfer: FAILED reqType=0x%{public}02X req=0x%{public}02X "
                 "value=0x%{public}04X index=0x%{public}04X len=%{public}u, errno=%{public}d",
                 ctrl.requestType,
                 ctrl.requestCmd,
                 ctrl.value,
                 ctrl.index,
                 dataLen,
                 errno);
        transferred = 0;
        if (savedError == ETIMEDOUT) {
            return NETWORK_DDK_TIMEOUT;
        }
        if (savedError == ENODEV || savedError == ESHUTDOWN) {
            return NETWORK_DDK_DISCONNECTED;
        }
        return NETWORK_DDK_IO_ERROR;
    }

    transferred = ret;
    HDF_LOGI("ControlTransfer: OK reqType=0x%{public}02X req=0x%{public}02X "
             "value=0x%{public}04X index=0x%{public}04X len=%{public}u -> transferred=%{public}d",
             ctrl.requestType,
             ctrl.requestCmd,
             ctrl.value,
             ctrl.index,
             dataLen,
             transferred);
    return HDF_SUCCESS;
}

int32_t LinuxNetworkOsAdapter::ControlTransfer(int32_t netFd,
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
    transferred = 0;
    if (nativeError) {
        *nativeError = 0;
    }
    auto ctx = GetCtx(netFd);
    if (ctx == nullptr || ctx->usbFd < 0) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }

    struct UsbControlRequestData ctrl = {};
    ctrl.requestType = requestType;
    ctrl.requestCmd = request;
    ctrl.value = value;
    ctrl.index = index;
    ctrl.length = static_cast<uint16_t>(dataLen);
    ctrl.data = data;
    ctrl.timeout = timeoutMs;

    return TransferUsbControl(ctx->usbFd, ctrl, dataLen, transferred, nativeError);
}

// RNDIS 命令交换参考 Linux rndis_command：发送后多次读取封装响应。
// 按消息类型与递增请求标识匹配，期间处理状态指示及 KEEPALIVE。
// 各响应读取仍受长度及缓冲边界约束。

static void DumpEthFrame(const uint8_t* data, uint32_t len)
{
    if (data == nullptr || len == 0) {
        HDF_LOGW("DumpEthFrame: empty frame");
        return;
    }
    if (len >= ETHERNET_HEADER_SIZE) {
        HDF_LOGI(
            "TX-FRAME len=%{public}u dst=%{public}02x:%{public}02x:%{public}02x:%{public}02x:%{public}02x:%{public}02x "
            "src=%{public}02x:%{public}02x:%{public}02x:%{public}02x:%{public}02x:%{public}02x "
            "ethertype=0x%{public}02x%{public}02x",
            len,
            data[0],
            data[1],
            data[2],
            data[3],
            data[4],
            data[5],
            data[6],
            data[7],
            data[8],
            data[9],
            data[10],
            data[11],
            data[12],
            data[13]);
    } else {
        HDF_LOGI("TX-FRAME len=%{public}u (too short for an ethernet header)", len);
    }
    constexpr uint32_t BYTES_PER_LINE = 16;
    constexpr uint32_t MAX_DUMP_BYTES = 128;
    uint32_t nBytes = std::min(len, MAX_DUMP_BYTES);
    uint32_t nLines = (nBytes + BYTES_PER_LINE - 1) / BYTES_PER_LINE;
    for (uint32_t line = 0; line < nLines; ++line) {
        uint32_t off = line * BYTES_PER_LINE;
        uint32_t cnt = std::min(BYTES_PER_LINE, nBytes - off);
        char tmp[8];
        std::string hex;
        for (uint32_t i = 0; i < cnt; ++i) {
            int n = snprintf(tmp, sizeof(tmp), "%02x ", data[off + i]);
            if (n > 0) {
                hex += tmp;
            }
        }
        HDF_LOGI("TX-FRAME [%{public}04x] %{public}s", off, hex.c_str());
    }
    if (len > MAX_DUMP_BYTES) {
        HDF_LOGI("TX-FRAME ... (%{public}u bytes total, truncated display)", len);
    }
}

// 执行完整 USB 数据写入和所选结束处理，二者共用一次超时预算。
// 在剩余超时预算内发送零长度结束包。
static int32_t WriteBulkTerminator(int32_t usbFd,
                                   UsbAdapterBulkTransfer& bulk,
                                   std::chrono::steady_clock::time_point began,
                                   uint32_t timeoutMs,
                                   int32_t* nativeError)
{
    const auto elapsed =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count();
    if (timeoutMs != 0 && elapsed >= timeoutMs) {
        return NETWORK_DDK_TIMEOUT;
    }
    bulk.len = 0;
    bulk.timeout = timeoutMs == 0 ? 0 : timeoutMs - static_cast<uint32_t>(elapsed);
    int ret = ioctl(usbFd, USBDEVFS_BULK, &bulk);
    if (ret < 0) {
        const int saved = errno;
        if (nativeError) {
            *nativeError = saved;
        }
        return MapUsbFailure(saved);
    }
    if (ret != 0) {
        return NETWORK_DDK_IO_ERROR;
    }
    return HDF_SUCCESS;
}

// 执行批量数据发送，并按协议完成发送边界处理。
int32_t LinuxNetworkOsAdapter::WriteBulkPayload(const std::shared_ptr<DeviceCtx>& ctx,
                                                const uint8_t* data,
                                                uint32_t wireLength,
                                                uint32_t dataLen,
                                                int32_t& sent,
                                                uint32_t timeoutMs,
                                                int32_t* nativeError,
                                                bool terminate)
{
    const bool ecm = ctx->protocol == NET_PROTO_CDC_ECM;
    const bool ncm = ctx->protocol == NET_PROTO_CDC_NCM;
    const auto began = std::chrono::steady_clock::now();
    UsbAdapterBulkTransfer bulk{};
    bulk.ep = ctx->epOut;
    bulk.len = wireLength;
    bulk.data = const_cast<uint8_t*>(data);
    bulk.timeout = timeoutMs;
    int ret = ioctl(ctx->usbFd, USBDEVFS_BULK, &bulk);
    if (ret < 0) {
        const int saved = errno;
        if (nativeError) {
            *nativeError = saved;
        }
        return MapUsbFailure(saved);
    }
    if (!ecm && !ncm) {
        sent = ret;
        return HDF_SUCCESS;
    }
    if (ret != static_cast<int>(wireLength)) {
        return NETWORK_DDK_IO_ERROR;
    }
    if (terminate && ctx->txTerminationMode == TX_TERMINATION_ZLP) {
        int32_t terminated = WriteBulkTerminator(ctx->usbFd, bulk, began, timeoutMs, nativeError);
        if (terminated != HDF_SUCCESS) {
            return terminated;
        }
    }
    sent = static_cast<int32_t>(dataLen);
    return HDF_SUCCESS;
}

int32_t LinuxNetworkOsAdapter::BulkWrite(
    int32_t netFd, const uint8_t* data, uint32_t dataLen, int32_t& sent, uint32_t timeoutMs, int32_t* nativeError)
{
    sent = 0;
    if (nativeError) {
        *nativeError = 0;
    }
    auto ctx = GetCtx(netFd);
    if (!ctx || ctx->usbFd < 0) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    if (!data || !dataLen) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }
    if (!ctx->started) {
        return NETWORK_DDK_DEVICE_CLOSED;
    }
    const bool ecm = ctx->protocol == NET_PROTO_CDC_ECM;
    const bool ncm = ctx->protocol == NET_PROTO_CDC_NCM;
    if (!ecm && !ncm) {
        DumpEthFrame(data, dataLen);
    }
    if (ecm && (dataLen < ETHERNET_HEADER_SIZE || dataLen > ctx->ecm.maxFrameSize)) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }
    bool terminate = (ecm || ncm) && dataLen % ctx->ecm.outMaxPacket == 0;
    std::vector<uint8_t> padded;
    uint32_t wireLength = dataLen;
    if (ecm && terminate && ctx->txTerminationMode == TX_TERMINATION_PADDING) {
        try {
            padded.assign(data, data + dataLen);
            padded.push_back(0);
        } catch (const std::bad_alloc&) {
            return NETWORK_DDK_MEMORY_ERROR;
        }
        data = padded.data();
        ++wireLength;
    }
    return WriteBulkPayload(ctx, data, wireLength, dataLen, sent, timeoutMs, nativeError, terminate);
}

int32_t
LinuxNetworkOsAdapter::BulkRead(int32_t netFd, uint8_t* buffer, uint32_t bufLen, int32_t& received, uint32_t timeoutMs)
{
    auto ctx = GetCtx(netFd);
    if (ctx == nullptr || ctx->usbFd < 0) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    if (buffer == nullptr || bufLen == 0) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }
    if (!ctx->started) {
        HDF_LOGW("BulkRead: device not started");
        return NETWORK_DDK_DEVICE_CLOSED;
    }

    struct UsbAdapterBulkTransfer bulk = {};
    bulk.ep = static_cast<unsigned int>(ctx->epIn);
    bulk.len = static_cast<unsigned int>(bufLen);
    bulk.data = buffer;
    bulk.timeout = static_cast<unsigned int>(timeoutMs);

    int32_t ret = ioctl(ctx->usbFd, USBDEVFS_BULK, &bulk);
    if (ret < 0) {
        if (errno == ETIMEDOUT) {
            received = 0;
            return NETWORK_DDK_TIMEOUT;
        }
        HDF_LOGE("BulkRead: ioctl(ep=0x%{public}02x) failed, errno=%{public}d", ctx->epIn, errno);
        received = 0;
        if (errno == ENODEV || errno == ESHUTDOWN) {
            ctx->linkUp = false;
            return NETWORK_DDK_DISCONNECTED;
        }
        return NETWORK_DDK_IO_ERROR;
    }

    received = ret;
    HDF_LOGI("BulkRead: OK %{public}d bytes from ep=0x%{public}02X", received, ctx->epIn);
    return HDF_SUCCESS;
}

}
}
}
}
}
