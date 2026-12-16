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

#ifndef NETWORK_SERVICE_COMMON_H
#define NETWORK_SERVICE_COMMON_H

#include "network_ddk_service.h"
#include <array>
#include "ipc_skeleton.h"
#include <cinttypes>
#include <chrono>

#include <cstdlib>
#include <cerrno>
#include <cstring>
#include <cstdio>
#include <unistd.h>
#include <hdf_base.h>
#include <securec.h>
#include <algorithm>
#include <system_error>

#include "network_ddk_err_code.h"
#include "hdf_log.h"
#include "usbd_wrapper.h"
#include "usb_ddk_permission.h"

#ifdef __LITEOS__
#include "network_liteos_adapter.h"
#else
#include "network_linux_adapter.h"
#endif

// 协议及能力常量，与公开 network_ddk_types.h 保持数值一致。
#define NETWORK_PROTO_CDC_ECM 0
#define NETWORK_PROTO_CDC_NCM 1
#define NETWORK_PROTO_RNDIS 2
#define NETWORK_CAP_SET_MAC_ADDR (1U << 0)
#define NETWORK_CAP_MULTICAST_FILTER (1U << 1)
#define NETWORK_CAP_PACKET_FILTER (1U << 2)
#define NETWORK_CAP_STATS (1U << 3)
#define NETWORK_CAP_NCM_NTB32 (1U << 4)
#define NETWORK_CAP_SET_MTU (1U << 6)


namespace OHOS {
namespace HDI {
namespace Usb {
namespace NetworkDdk {
namespace V1_0 {
// USB、以太网和聚合队列使用的固定边界。
static constexpr uint8_t USB_DIRECTION_IN = 0x80;
static constexpr uint32_t ETHERNET_HEADER_LENGTH = 14;
static constexpr size_t MAX_PENDING_FRAMES = 256;
static constexpr uint32_t RX_POLL_TIMEOUT_MS = 500;
static constexpr uint32_t RX_ERROR_BACKOFF_MS = 100;
static constexpr uint32_t TX_AGGREGATION_DELAY_US = 400;
static constexpr uint32_t NTH16_HEADER_LENGTH = 12;
static constexpr uint32_t NDP16_HEADER_LENGTH = 8;
static constexpr uint32_t NDP16_ENTRY_LENGTH = 4;
static constexpr uint32_t NCM_MAX_BLOCK_LENGTH = 65535;
static constexpr size_t NCM_MAX_DATAGRAMS = 40;
static constexpr uint32_t NCM_VISITED_BYTES = 8192;
static constexpr uint32_t NCM_MIN_TRANSFER_LENGTH = 20;
static constexpr uint32_t NDP16_MIN_TABLE_LENGTH = 16;
static constexpr uint32_t NTH_HEADER_LENGTH_OFFSET = 4;
static constexpr uint32_t USB_DEVICE_ADDRESS_BITS = 32;
static constexpr uint64_t USB_DEVICE_ADDRESS_MASK = 0xFFFFFFFF;
static constexpr uint32_t MESSAGE_LENGTH_OFFSET = 4;
static constexpr uint32_t RNDIS_DATA_OFFSET = 8;
static constexpr uint32_t RNDIS_DATA_LENGTH_OFFSET = 12;
static constexpr uint32_t NTH_SEQUENCE_OFFSET = 6;
static constexpr uint32_t NTH_BLOCK_LENGTH_OFFSET = 8;
static constexpr uint32_t NTH_NDP_OFFSET = 10;
static constexpr uint32_t NDP_LENGTH_OFFSET = 4;
static constexpr uint32_t NDP_NEXT_OFFSET = 6;
static constexpr uint32_t NDP_DATAGRAM_LENGTH_OFFSET = 2;
static constexpr uint32_t BITS_PER_BYTE = 8;
inline const std::string PERMISSION_NAME = "ohos.permission.ACCESS_DDK_NETWORK";

// NCM 传输块签名，用于识别 NTH16 和不带 CRC 的 NDP16。
static constexpr uint32_t NTH16_SIGNATURE = 0x484D434E; // NTH16 的小端签名，对应字符 NCMH。
static constexpr uint32_t NDP16_SIGNATURE = 0x304D434E; // 不带 CRC 的 NDP16 小端签名，对应字符 NCM0。

// RNDIS 数据消息类型。
static constexpr uint32_t RNDIS_PACKET_MESSAGE = 0x00000001;
static constexpr uint32_t RNDIS_PACKET_HEADER_LENGTH = 44; // RNDIS 基础数据头长度，单位为字节。

// RNDIS DataOffset 相对于该字段自身，即消息绝对偏移 8。
// 基础头为 44 字节时编码为 36，载荷位置是 8 + 36 = 44。
// 与 Linux rndis_tx_fixup 的 sizeof(*hdr) - 8 编码保持一致。

__attribute__((unused)) static bool VerifyPermission(const std::string& permissionName)
{
    return OHOS::HDI::Usb::Ddk::DdkPermissionManager::VerifyPermission(permissionName);
}


inline const char* GetErrorDescription(int32_t errorCode)
{
    switch (errorCode) {
        case NETWORK_DDK_SUCCESS:
            return "Success";
        case NETWORK_DDK_NO_PERM:
            return "Permission denied";
        case NETWORK_DDK_INVALID_PARAMETER:
            return "Invalid parameter";
        case NETWORK_DDK_INIT_ERROR:
            return "DDK not initialized";
        case NETWORK_DDK_INVALID_OPERATION:
            return "Invalid operation";
        case NETWORK_DDK_IO_ERROR:
            return "Device I/O error";
        case NETWORK_DDK_TIMEOUT:
            return "Transmission timeout";
        case NETWORK_DDK_MEMORY_ERROR:
            return "Memory allocation error";
        case NETWORK_DDK_SERVICE_ERROR:
            return "DDK service error";
        case NETWORK_DDK_DEVICE_NOT_FOUND:
            return "Device not found";
        case NETWORK_DDK_NOT_SUPPORTED:
            return "Operation not supported";
        case NETWORK_DDK_DISCONNECTED:
            return "Device disconnected";
        case NETWORK_DDK_LINK_DOWN:
            return "Link is down";
        case NETWORK_DDK_DEVICE_CLOSED:
            return "Device closed/not started";
        case NETWORK_DDK_PROTOCOL_ERROR:
            return "Protocol bring-up error";
        case NETWORK_DDK_DEVICE_BUSY:
            return "Device busy";
        default:
            return "Unknown error";
    }
}

} // 命名空间 V1_0
} // 命名空间 NetworkDdk
} // 命名空间 Usb
} // 命名空间 HDI
} // 命名空间 OHOS

#endif
