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
int32_t LinuxNetworkOsAdapter::InitCdcEcm(int32_t netFd)
{
    return GetCtx(netFd) == nullptr ? NETWORK_DDK_DEVICE_NOT_FOUND : HDF_SUCCESS;
}


int32_t LinuxNetworkOsAdapter::ConfigureNcmMode(int32_t netFd, AdapterMacResult& result)
{
    auto ctx = GetCtx(netFd);
    if (!ctx) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    int32_t transferred = 0;
    auto setMode = [&](uint8_t request, const char* stage) {
        result.stage = stage;
        int32_t ret = ControlTransfer(netFd,
                                      0x21,
                                      request,
                                      0,
                                      ctx->controlInterface,
                                      nullptr,
                                      0,
                                      transferred,
                                      DEFAULT_TIMEOUT_MS,
                                      &result.nativeError);
        return ret != HDF_SUCCESS ? ret : (transferred == 0 ? HDF_SUCCESS : NETWORK_DDK_PROTOCOL_ERROR);
    };
    if (ctx->ntbFormatsSupported & 2) {
        int32_t ret = setMode(NCM_SET_NTB_FORMAT, "select NTB16");
        if (ret != HDF_SUCCESS) {
            return ret;
        }
    }
    if (ctx->ncmNetworkCapabilities & NCM_CAP_CRC_MODE) {
        int32_t ret = setMode(NCM_SET_CRC_MODE, "disable NCM CRC");
        if (ret != HDF_SUCCESS) {
            return ret;
        }
    }
    return HDF_SUCCESS;
}

// 停止态显式重配置；设备步骤全部完成才更新工作 MAC，部分失败保留阶段诊断。
// 恢复重配置所需的帧长和接收容量。
int32_t LinuxNetworkOsAdapter::RestoreNcmSettings(const std::shared_ptr<DeviceCtx>& ctx, NcmIo& io)
{
    int32_t ret;
    if (ctx->ncmNetworkCapabilities & NCM_CAP_MAX_DATAGRAM_SIZE) {
        uint8_t current[2] = {};
        ret = io.Command(0xa1, NCM_GET_MAX_DATAGRAM_SIZE, current, sizeof(current), "query reset maximum frame");
        if (ret != HDF_SUCCESS) {
            return ret;
        }
        uint16_t value = ReadLe16(current);
        if (value <= ETHERNET_HEADER_SIZE || value > ctx->maxSegmentSize) {
            return NETWORK_DDK_PROTOCOL_ERROR;
        }
        if (value != ctx->ecm.maxFrameSize) {
            uint16_t maximum = ctx->ecm.maxFrameSize;
            uint8_t data[2] = {static_cast<uint8_t>(maximum), static_cast<uint8_t>(maximum >> 8)};
            ret = io.Command(0x21, NCM_SET_MAX_DATAGRAM_SIZE, data, sizeof(data), "restore maximum frame");
            if (ret != HDF_SUCCESS) {
                return ret;
            }
        }
    }
    if (ctx->ncm.rxMaxSize != ctx->ncm.deviceInMaxSize) {
        uint32_t capacity = ctx->ncm.rxMaxSize;
        uint8_t data[4] = {static_cast<uint8_t>(capacity),
                           static_cast<uint8_t>(capacity >> 8),
                           static_cast<uint8_t>(capacity >> 16),
                           static_cast<uint8_t>(capacity >> 24)};
        ret = io.Command(0x21, NCM_SET_NTB_INPUT_SIZE, data, sizeof(data), "restore receive NTB capacity");
        if (ret != HDF_SUCCESS) {
            return ret;
        }
    }
    return HDF_SUCCESS;
}

int32_t LinuxNetworkOsAdapter::ReconfigureMacAddr(int32_t netFd, const uint8_t* mac, AdapterMacResult& result)
{
    result = {};
    auto ctx = GetCtx(netFd);
    if (!ctx || !mac) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    if (ctx->protocol != NET_PROTO_CDC_NCM || !(ctx->ncmNetworkCapabilities & NCM_CAP_NETWORK_ADDRESS)) {
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    if (ctx->started) {
        return NETWORK_DDK_DEVICE_BUSY;
    }
    // 前置检查通过后执行设备重配置，主机收发保持停止，独立通知继续运行。
    result.reconfigurationStarted = true;
    NcmIo io{*this, netFd, ctx, &result};
    int32_t ret = io.SelectAlt(0, "enter data alt 0");
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    ret = ConfigureNcmMode(netFd, result);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    ret = RestoreNcmSettings(ctx, io);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    uint8_t data[6];
    std::copy_n(mac, MAC_ADDR_LEN, data);
    ret = io.Command(0x21, NCM_SET_NET_ADDRESS, data, sizeof(data), "set MAC address");
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    ret = io.SelectAlt(ctx->ecm.dataAlt, "restore data transfer alt");
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    // 所有设备操作完成后才发布新 MAC，避免暴露部分完成结果。
    std::copy_n(data, MAC_ADDR_LEN, ctx->mac);
    return HDF_SUCCESS;
}

// 在 Open 查询并配置 NCM 格式、帧长及 NTB 工作容量。
// 输出设备 NTB 参数及本次工作布局。
void LinuxNetworkOsAdapter::DumpNcmParameters(const std::shared_ptr<DeviceCtx>& ctx, const uint8_t* raw)
{
    auto ntbValue32 = [&](size_t offset) {
        return static_cast<uint32_t>(ReadLe16(raw + offset)) |
               (static_cast<uint32_t>(ReadLe16(raw + offset + sizeof(uint16_t))) << (BITS_PER_BYTE * sizeof(uint16_t)));
    };
    HDF_LOGI("NCM NTB parameters: length=%{public}u formats=0x%{public}x "
             "inMax=%{public}u inDiv=%{public}u inRem=%{public}u inAlign=%{public}u "
             "outMax=%{public}u outDiv=%{public}u outRem=%{public}u outAlign=%{public}u "
             "outDatagrams=%{public}u frameMax=%{public}u outPacket=%{public}u caps=0x%{public}x",
             static_cast<uint32_t>(ReadLe16(raw)),
             static_cast<uint32_t>(ReadLe16(raw + NCM_PARAMETER_FORMATS_OFFSET)),
             ntbValue32(4),
             static_cast<uint32_t>(ReadLe16(raw + NCM_PARAMETER_IN_DIVISOR_OFFSET)),
             static_cast<uint32_t>(ReadLe16(raw + NCM_PARAMETER_IN_REMAINDER_OFFSET)),
             static_cast<uint32_t>(ReadLe16(raw + NCM_PARAMETER_IN_ALIGNMENT_OFFSET)),
             ntbValue32(16),
             static_cast<uint32_t>(ReadLe16(raw + NCM_PARAMETER_OUT_DIVISOR_OFFSET)),
             static_cast<uint32_t>(ReadLe16(raw + NCM_PARAMETER_OUT_REMAINDER_OFFSET)),
             static_cast<uint32_t>(ReadLe16(raw + NCM_PARAMETER_OUT_ALIGNMENT_OFFSET)),
             static_cast<uint32_t>(ReadLe16(raw + NCM_PARAMETER_OUT_DATAGRAMS_OFFSET)),
             ctx->ecm.maxFrameSize,
             static_cast<uint32_t>(ctx->ecm.outMaxPacket),
             static_cast<uint32_t>(ctx->ncmNetworkCapabilities));
}

// 验证 NTB 布局并设置本次接收工作容量。
int32_t LinuxNetworkOsAdapter::ApplyNcmCapacity(const std::shared_ptr<DeviceCtx>& ctx, const uint8_t* raw, NcmIo& io)
{
    int32_t ret;
    if (!ParseNcmParameters(raw, NCM_PARAMETER_SIZE, ctx->ecm.maxFrameSize, ctx->ecm.outMaxPacket, ctx->ncm)) {
        HDF_LOGE("NCM Open: NTB parameter validation failed");
        return NETWORK_DDK_PROTOCOL_ERROR;
    }
    uint32_t deviceIn = static_cast<uint32_t>(ReadLe16(raw + NCM_PARAMETER_IN_MAX_OFFSET)) |
                        (static_cast<uint32_t>(ReadLe16(raw + 6)) << 16);
    if (ctx->ncm.rxMaxSize != deviceIn) {
        uint32_t value = ctx->ncm.rxMaxSize;
        uint8_t data[4] = {static_cast<uint8_t>(value),
                           static_cast<uint8_t>(value >> 8),
                           static_cast<uint8_t>(value >> 16),
                           static_cast<uint8_t>(value >> 24)};
        ret = io.Set(NCM_SET_NTB_INPUT_SIZE, 0, data, sizeof(data));
        if (ret != HDF_SUCCESS) {
            return ret;
        }
    }
    ctx->ntbInMaxSize = ctx->ncm.rxMaxSize;
    ctx->ntbOutMaxSize = ctx->ncm.txMaxSize;
    ctx->ntbOutAlignment = ctx->ncm.outAlignment;
    ctx->ntbFormat32Bit = false;
    return HDF_SUCCESS;
}

int32_t LinuxNetworkOsAdapter::InitCdcNcm(int32_t netFd)
{
    auto ctx = GetCtx(netFd);
    if (!ctx) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    uint8_t raw[NCM_PARAMETER_SIZE] = {};
    NcmIo io{*this, netFd, ctx};
    int32_t ret = io.Query(NCM_GET_NTB_PARAMETERS, raw, sizeof(raw));
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    ctx->ntbFormatsSupported = ReadLe16(raw + NCM_PARAMETER_FORMATS_OFFSET);
    if (!(ctx->ntbFormatsSupported & 1)) {
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    AdapterMacResult modeResult;
    ret = ConfigureNcmMode(netFd, modeResult);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    if (ctx->ncmNetworkCapabilities & NCM_CAP_MAX_DATAGRAM_SIZE) {
        uint8_t length[2] = {};
        ret = io.Query(NCM_GET_MAX_DATAGRAM_SIZE, length, 2);
        if (ret != HDF_SUCCESS) {
            return ret;
        }
        uint16_t current = ReadLe16(length);
        if (current <= ETHERNET_HEADER_SIZE || current > ctx->ecm.maxFrameSize) {
            return NETWORK_DDK_PROTOCOL_ERROR;
        }
        ctx->ecm.maxFrameSize = current;
    }
    if (ctx->ncmNetworkCapabilities & NCM_CAP_NETWORK_ADDRESS) {
        ret = io.Query(NCM_GET_NET_ADDRESS, ctx->mac, 6);
        if (ret != HDF_SUCCESS) {
            return ret;
        }
    }
    DumpNcmParameters(ctx, raw);
    return ApplyNcmCapacity(ctx, raw, io);
}

// RNDIS 在 Open 完成会话初始化和必要查询。
// 初始化完成响应确认协议模式与设备发送容量。

int32_t LinuxNetworkOsAdapter::RndisDoSetPacketFilter(int32_t netFd, uint32_t ndisFilter)
{
    auto ctx = GetCtx(netFd);
    if (ctx == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }

    uint8_t setBuf[32] = {};
    RndisWrite32(setBuf, 5);
    RndisWrite32(setBuf + RNDIS_MESSAGE_LENGTH_OFFSET, sizeof(setBuf));
    RndisWrite32(setBuf + RNDIS_OID_OFFSET, RNDIS_OID_GEN_CURRENT_PACKET_FILTER);
    RndisWrite32(setBuf + RNDIS_INFO_LENGTH_OFFSET, 4);
    RndisWrite32(setBuf + RNDIS_INFO_OFFSET_OFFSET, 20);
    RndisWrite32(setBuf + RNDIS_QUERY_HEADER_SIZE, ndisFilter);

    int32_t rspLen = 0;
    uint8_t rspBuf[64] = {0};
    int32_t ret = RndisCommand(netFd, setBuf, sizeof(setBuf), RNDIS_MSG_SET_CMPLT, rspBuf, sizeof(rspBuf), rspLen);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("RndisDoSetPacketFilter: failed, ret=%{public}d", ret);
        return ret;
    }
    return HDF_SUCCESS;
}


int32_t LinuxNetworkOsAdapter::GetMacAddr(int32_t netFd, uint8_t* mac)
{
    auto ctx = GetCtx(netFd);
    if (ctx == nullptr || mac == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }

    std::copy_n(ctx->mac, MAC_ADDR_LEN, mac);
    return HDF_SUCCESS;
}

int32_t LinuxNetworkOsAdapter::SetMacAddr(int32_t netFd, const uint8_t* mac)
{
    auto ncmCtx = GetCtx(netFd);
    if (ncmCtx && ncmCtx->protocol == NET_PROTO_RNDIS) {
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    if (ncmCtx && ncmCtx->protocol == NET_PROTO_CDC_NCM) {
        AdapterMacResult result;
        return ReconfigureMacAddr(netFd, mac, result);
    }
    auto ecmCtx = GetCtx(netFd);
    if (ecmCtx && ecmCtx->protocol == NET_PROTO_CDC_ECM) {
        return NETWORK_DDK_NOT_SUPPORTED;
    }

    auto ctx = GetCtx(netFd);
    if (ctx == nullptr || mac == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }

    // 设备能力检查通过后发送工作地址设置请求。
    if (!HasCap(ctx->deviceCaps, DeviceCapBits::SET_NET_ADDRESS)) {
        HDF_LOGW("SetMacAddr: device lacks SET_NET_ADDRESS capability");
        return NETWORK_DDK_NOT_SUPPORTED;
    }

    // 发送 CDC 工作地址设置请求。
    int32_t transferred = 0;
    uint8_t macBuf[MAC_ADDR_LEN];
    std::copy_n(mac, MAC_ADDR_LEN, macBuf);

    int32_t ret = ControlTransfer(netFd,
                                  CDC_REQ_TYPE_CLASS_OUT,
                                  CDC_REQ_SET_ETHERNET_MAC_ADDR,
                                  0,
                                  ctx->controlInterface,
                                  macBuf,
                                  MAC_ADDR_LEN,
                                  transferred,
                                  DEFAULT_TIMEOUT_MS);
    if (ret != HDF_SUCCESS) {
        return ret;
    }

    std::copy_n(mac, MAC_ADDR_LEN, ctx->mac);
    return HDF_SUCCESS;
}


int32_t LinuxNetworkOsAdapter::GetMtu(int32_t netFd, uint32_t& mtu)
{
    auto ecmCtx = GetCtx(netFd);
    if (ecmCtx && (ecmCtx->protocol == NET_PROTO_CDC_ECM || ecmCtx->protocol == NET_PROTO_CDC_NCM)) {
        mtu = ecmCtx->ecm.maxFrameSize - ETHERNET_HEADER_SIZE;
        return HDF_SUCCESS;
    }

    auto ctx = GetCtx(netFd);
    if (ctx && ctx->protocol == NET_PROTO_RNDIS) {
        mtu = ctx->rndisFrameSize - ETHERNET_HEADER_SIZE;
        return HDF_SUCCESS;
    }
    mtu = DEFAULT_MTU;

    if (ctx != nullptr) {
        // ECM/NCM 直接使用本次确定的 MTU；其他兼容路径保留描述符、NTB 估算或默认值来源。
        if (ctx->maxSegmentSize > 0) {
            mtu = ctx->maxSegmentSize;
        } else if (ctx->protocol == NET_PROTO_CDC_NCM && ctx->ntbInMaxSize > 0) {
            uint32_t overhead = ctx->ntbFormat32Bit ? NTB32_OVERHEAD : NTB16_OVERHEAD;
            mtu = ctx->ntbInMaxSize > overhead ? (ctx->ntbInMaxSize - overhead) : DEFAULT_MTU;
        }
    }
    return HDF_SUCCESS;
}

int32_t LinuxNetworkOsAdapter::GetMaxRxBufferSize(int32_t netFd, uint32_t& rxBufSize)
{
    auto ctx = GetCtx(netFd);
    rxBufSize = MAX_BUFFER_SIZE; // 兼容路径的默认接收容量为 64 KiB。

    if (ctx == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    if (ctx->protocol == NET_PROTO_RNDIS) {
        rxBufSize = ctx->rndisRxCapacity;
        return HDF_SUCCESS;
    }
    if (ctx->protocol == NET_PROTO_CDC_NCM) {
        rxBufSize = ctx->ncm.rxMaxSize;
        return HDF_SUCCESS;
    }
    if (ctx->protocol == NET_PROTO_CDC_ECM) {
        uint32_t packet = ctx->ecm.inMaxPacket;
        rxBufSize = ((ctx->ecm.maxFrameSize + packet - 1) / packet) * packet;
        return HDF_SUCCESS;
    }


    switch (ctx->protocol) {
        case NET_PROTO_CDC_NCM:
            // 按设备到主机 NTB 上限选择接收容量，并限制在服务可用范围。
            if (ctx->ntbInMaxSize > 0 && ctx->ntbInMaxSize <= MAX_BUFFER_SIZE) {
                rxBufSize = ctx->ntbInMaxSize;
            }
            break;
        case NET_PROTO_RNDIS:
            // 使用 RNDIS 初始化完成响应的传输容量。
            if (ctx->rndisMaxTransferSize > 0 && ctx->rndisMaxTransferSize <= MAX_BUFFER_SIZE) {
                rxBufSize = ctx->rndisMaxTransferSize;
            }
            break;
        case NET_PROTO_CDC_ECM:
            // ECM 接收容量依据描述符帧长。
            if (ctx->maxSegmentSize > 0) {
                rxBufSize = ctx->maxSegmentSize;
            }
            break;
        default:
            break;
    }
    return HDF_SUCCESS;
}


// 将应用提供的 CDC 过滤位逐位转换为 RNDIS 使用的 NDIS 位图。
static uint32_t MapCdcFilterToNdis(uint16_t cdcFilter)
{
    uint32_t ndisFilter = 0;
    if (cdcFilter & 0x0001) {
        ndisFilter |= 0x00000020; // 混杂接收位。
    }
    if (cdcFilter & 0x0002) {
        ndisFilter |= 0x00000004; // 全部组播位。
    }
    if (cdcFilter & 0x0004) {
        ndisFilter |= 0x00000001; // 定向单播位。
    }
    if (cdcFilter & 0x0008) {
        ndisFilter |= 0x00000008; // 广播位。
    }
    if (cdcFilter & 0x0010) {
        ndisFilter |= 0x00000002; // 列表组播位。
    }
    return ndisFilter;
}

int32_t LinuxNetworkOsAdapter::SetPacketFilter(int32_t netFd, uint16_t filterBitmap, int32_t* nativeError)
{
    if (nativeError) {
        *nativeError = 0;
    }
    auto ctx = GetCtx(netFd);
    if (ctx == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }


    if (ctx->protocol == NET_PROTO_RNDIS) {
        return RndisDoSetPacketFilter(netFd, MapCdcFilterToNdis(filterBitmap));
    }

    // 未声明 SET_PKT_FILTER 的设备不支持此控制路径，按实际能力拒绝。
    if (ctx->protocol == NET_PROTO_CDC_NCM && !(ctx->ncmNetworkCapabilities & NCM_CAP_PACKET_FILTER)) {
        HDF_LOGW("SetPacketFilter: NCM device lacks SET_PKT_FILTER capability");
        return NETWORK_DDK_NOT_SUPPORTED;
    }

    HDF_LOGI("SetPacketFilter: filter=0x%{public}04x", filterBitmap);
    int32_t transferred = 0;
    int32_t ret = ControlTransfer(netFd,
                                  CDC_REQ_TYPE_CLASS_OUT,
                                  CDC_REQ_SET_ETHERNET_PACKET_FILTER,
                                  filterBitmap,
                                  ctx->controlInterface,
                                  nullptr,
                                  0,
                                  transferred,
                                  DEFAULT_TIMEOUT_MS,
                                  nativeError);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("SetPacketFilter: CDC SET_PACKET_FILTER failed, ret=%{public}d", ret);
    } else {
        HDF_LOGI("SetPacketFilter: OK");
    }
    return ret;
}

// 按设备容量封装并发送 RNDIS 组播地址表。
int32_t LinuxNetworkOsAdapter::SetRndisMulticast(int32_t netFd,
                                                 const std::shared_ptr<DeviceCtx>& ctx,
                                                 const uint8_t* macList,
                                                 uint32_t count)
{
    if (!ctx->rndisMulticastCapacity) {
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    if (count > std::min(RNDIS_MULTICAST_LIMIT, ctx->rndisMulticastCapacity)) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }
    uint32_t dataLen = count * MAC_ADDR_LEN;
    uint8_t setBuf[RNDIS_QUERY_HEADER_SIZE + RNDIS_MULTICAST_LIMIT * MAC_ADDR_LEN] = {};
    RndisWrite32(setBuf, 5);
    RndisWrite32(setBuf + RNDIS_MESSAGE_LENGTH_OFFSET, RNDIS_QUERY_HEADER_SIZE + dataLen);
    RndisWrite32(setBuf + RNDIS_OID_OFFSET, RNDIS_OID8023_MULTICAST_LIST);
    RndisWrite32(setBuf + RNDIS_INFO_LENGTH_OFFSET, dataLen);
    RndisWrite32(setBuf + RNDIS_INFO_OFFSET_OFFSET, 20);
    if (dataLen) {
        std::copy_n(macList, dataLen, setBuf + RNDIS_QUERY_HEADER_SIZE);
    }

    int32_t rspLen = 0;
    uint8_t rspBuf[64] = {0};
    int32_t ret = RndisCommand(
        netFd, setBuf, RNDIS_QUERY_HEADER_SIZE + dataLen, RNDIS_MSG_SET_CMPLT, rspBuf, sizeof(rspBuf), rspLen);
    if (ret != HDF_SUCCESS) {
        HDF_LOGW("SetMulticastFilter: RNDIS SET multicast list failed, ret=%{public}d", ret);
        return ret;
    }
    HDF_LOGI("SetMulticastFilter: RNDIS OID_802_3_MULTICAST_LIST OK, count=%{public}u", count);
    return HDF_SUCCESS;
}

int32_t
LinuxNetworkOsAdapter::SetMulticastFilter(int32_t netFd, const uint8_t* macList, uint32_t count, int32_t* nativeError)
{
    if (nativeError) {
        *nativeError = 0;
    }
    auto ctx = GetCtx(netFd);
    if (ctx == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }

    if (macList == nullptr && count > 0) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }

    if ((ctx->protocol == NET_PROTO_CDC_ECM || ctx->protocol == NET_PROTO_CDC_NCM) &&
        count > ctx->ecm.multicastCapacity) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }

    // RNDIS 通过组播 OID 设置连续的 count × 6 字节地址，count 为零表示清空。
    // 设备按 RNDIS 组播 OID 处理该地址列表。
    if (ctx->protocol == NET_PROTO_RNDIS) {
        return SetRndisMulticast(netFd, ctx, macList, count);
    }

    // ECM/NCM 使用 CDC 组播请求，能力由设备声明的地址表容量决定。
    if (ctx->protocol == NET_PROTO_RNDIS && !HasCap(ctx->deviceCaps, DeviceCapBits::MULTICAST_FILTER)) {
        HDF_LOGW("SetMulticastFilter: device lacks MULTICAST_FILTER capability");
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    if (ctx->etherMcFilterCount == 0) {
        HDF_LOGW("SetMulticastFilter: device declares no multicast filter support (wNumberMCFilters=0)");
        return NETWORK_DDK_NOT_SUPPORTED;
    }

    int32_t transferred = 0;
    // 发送 CDC 组播地址表请求。
    uint32_t dataLen = count * MAC_ADDR_LEN;
    return ControlTransfer(netFd,
                           CDC_REQ_TYPE_CLASS_OUT,
                           CDC_REQ_SET_ETHERNET_MULTICAST_FILTER,
                           static_cast<uint16_t>(count),
                           ctx->controlInterface,
                           const_cast<uint8_t*>(macList),
                           dataLen,
                           transferred,
                           DEFAULT_TIMEOUT_MS,
                           nativeError);
}

// 按兼容路径的描述符和协议组合能力位图。
int32_t LinuxNetworkOsAdapter::QueryCompatibleCapabilities(int32_t netFd, uint32_t protocol, uint32_t& caps)
{
    caps = 0;
    auto ctx = GetCtx(netFd);
    if (ctx == nullptr || ctx->usbFd < 0) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }

    // ECM/NCM 已在前面按专用描述符分支返回；这里保留其他协议的能力推导。
    if (ctx->etherDescFound) {
        // 该兼容分支按已存在的以太网描述符提供包过滤能力。
        caps |= NETWORK_CAP_PACKET_FILTER;
        // 设备声明容量大于 0 才提供组播表能力。
        if (ctx->etherMcFilterCount > 0) {
            caps |= NETWORK_CAP_MULTICAST_FILTER;
        }
        // 该兼容分支保留设备统计声明与能力位的现有关联。
        if (ctx->etherStatsBitmap != 0) {
            caps |= NETWORK_CAP_STATS;
        }
    } else {
        // 没有以太网功能描述符时仍可提供服务软件统计。
        caps |= NETWORK_CAP_STATS;
    }

    HDF_LOGI("QueryCapabilities: etherDesc=%{public}d st=0x%{public}08x mc=%{public}u",
             ctx->etherDescFound,
             ctx->etherStatsBitmap,
             ctx->etherMcFilterCount);

    // 按已实现的设备操作组合能力位图。

    // 其余协议的能力分支。
    switch (protocol) {
        case NET_PROTO_CDC_NCM:
            // 现有兼容 NCM 能力处理，标准 NCM 已在前面返回。
            if (ctx->etherDescFound) {
                caps |= NETWORK_CAP_SET_MAC_ADDR; // 设置工作地址的能力位。
            }
            if (ctx->ntbFormatsSupported & NTB_FORMAT32_BIT) {
                caps |= NETWORK_CAP_NCM_NTB32;
            }
            break;
        case NET_PROTO_CDC_ECM:
            caps |= NETWORK_CAP_SET_MAC_ADDR; // 现有兼容分支的地址设置能力位。
            break;
        case NET_PROTO_RNDIS:
            // RNDIS 包过滤通过 OID_GEN_CURRENT_PACKET_FILTER。
            caps |= NETWORK_CAP_PACKET_FILTER;
            // RNDIS 组播表通过属性设置消息。
            caps |= NETWORK_CAP_MULTICAST_FILTER;
            break;
        default:
            break;
    }

    HDF_LOGI("QueryCapabilities: protocol=%{public}u, caps=0x%{public}x, ntbFormats=0x%{public}04x",
             protocol,
             caps,
             ctx->ntbFormatsSupported);
    return HDF_SUCCESS;
}

int32_t LinuxNetworkOsAdapter::QueryCapabilities(int32_t netFd, uint32_t protocol, uint32_t& caps)
{
    auto ecmCtx = GetCtx(netFd);
    if (ecmCtx && ecmCtx->protocol == NET_PROTO_CDC_ECM) {
        if (ecmCtx->usbFd < 0) {
            return NETWORK_DDK_DEVICE_NOT_FOUND;
        }
        caps = NETWORK_CAP_PACKET_FILTER | NETWORK_CAP_STATS;
        if (ecmCtx->ecm.multicastCapacity) {
            caps |= NETWORK_CAP_MULTICAST_FILTER;
        }
        return HDF_SUCCESS;
    }

    if (ecmCtx && ecmCtx->protocol == NET_PROTO_CDC_NCM) {
        caps = NETWORK_CAP_STATS;
        if (ecmCtx->ncmNetworkCapabilities & NCM_CAP_PACKET_FILTER) {
            caps |= NETWORK_CAP_PACKET_FILTER;
        }
        if (ecmCtx->ncmNetworkCapabilities & NCM_CAP_NETWORK_ADDRESS) {
            caps |= NETWORK_CAP_SET_MAC_ADDR;
        }
        if (ecmCtx->ecm.multicastCapacity) {
            caps |= NETWORK_CAP_MULTICAST_FILTER;
        }
        return HDF_SUCCESS;
    }
    if (ecmCtx && ecmCtx->protocol == NET_PROTO_RNDIS) {
        caps = NETWORK_CAP_STATS | NETWORK_CAP_PACKET_FILTER;
        if (ecmCtx->rndisMulticastCapacity) {
            caps |= NETWORK_CAP_MULTICAST_FILTER;
        }
        return HDF_SUCCESS;
    }
    return QueryCompatibleCapabilities(netFd, protocol, caps);
}

int32_t LinuxNetworkOsAdapter::QueryNcmParams(
    int32_t netFd, bool& format32Bit, uint32_t& ntbInMaxSize, uint32_t& ntbOutMaxSize, uint16_t& ntbOutAlignment)
{
    auto ctx = GetCtx(netFd);
    if (ctx == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    format32Bit = ctx->ntbFormat32Bit;
    ntbInMaxSize = ctx->ntbInMaxSize;
    ntbOutMaxSize = ctx->ntbOutMaxSize;
    ntbOutAlignment = ctx->ntbOutAlignment;
    return HDF_SUCCESS;
}

}
}
}
}
}
