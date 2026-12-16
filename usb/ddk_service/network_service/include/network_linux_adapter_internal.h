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


#ifndef NETWORK_LINUX_ADAPTER_INTERNAL_H
#define NETWORK_LINUX_ADAPTER_INTERNAL_H
#include "network_linux_adapter.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <poll.h>
#include <sys/eventfd.h>
#include <system_error>
#include <cctype>
#include <cerrno>
#include <vector>
#include <endian.h>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <hdf_base.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <net/if.h>
#include <securec.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <hdf_log.h>
#include "network_ddk_err_code.h"
#include "usbd_wrapper.h"

// 定义控制传输和批量传输使用的 usbfs 数据结构。
struct UsbControlRequestData {
    uint8_t requestType;
    uint8_t requestCmd;
    uint16_t value;
    uint16_t index;
    uint16_t length;
    unsigned int timeout;
    unsigned char* data;
};

struct UsbAdapterBulkTransfer {
    unsigned int ep;
    unsigned int len;
    unsigned int timeout;
    void* data;
};

#define USBDEVFS_CONTROL _IOWR('U', 0, struct UsbControlRequestData)
#define USBDEVFS_BULK _IOWR('U', 2, struct UsbAdapterBulkTransfer)

// 用于分离驱动、占用和释放接口的 usbfs 请求。
#define USBDEVFS_CLAIMINTERFACE _IOR('U', 15, unsigned int)
#define USBDEVFS_RELEASEINTERFACE _IOR('U', 16, unsigned int)

// USBDEVFS_DISCONNECT_CLAIM 将内核驱动分离与接口占用合并为一个操作。
// 适配层按调用结果记录接口占用和可取得的驱动名称。
struct UsbdevfsDisconnectClaim {
    unsigned int interface;
    unsigned int flags;
    char driver[256];
};
#define USBDEVFS_DISCONNECT_CLAIM _IOR('U', 27, struct UsbdevfsDisconnectClaim)

// USBDEVFS_SETINTERFACE 同时通知设备和内核 USB 核心切换备用设置。
// 相比直接经 EP0 发送 SET_INTERFACE，它还会同步主机控制器的端点上下文。
struct UsbdevfsSetinterface {
    unsigned int interface;
    unsigned int altsetting;
};
#define USBDEVFS_SETINTERFACE _IOR('U', 4, struct UsbdevfsSetinterface)

// Open 按设备当前活动配置识别并准备网络功能。

// 清除端点暂停并同步数据切换位；ioctl 编码须与 usbdevice_fs.h 的 _IOR 定义一致。
#define USBDEVFS_CLEAR_HALT _IOR('U', 21, unsigned int)

// usbfs 异步请求接口用于提交和取得 ECM/NCM 设备通知。
struct UsbdevfsUrb {
    unsigned char type; // 批量传输请求类型，对应 USBDEVFS_URB_TYPE_BULK。
    unsigned char endpoint;
    int status;
    unsigned int flags;
    void* buffer;
    int buffer_length;
    int actual_length;
    int start_frame;
    int number_of_packets_or_stream;
    int error_count;
    unsigned int signr;
    void* usercontext;
};
#define USBDEVFS_URB_TYPE_BULK 3
#define USBDEVFS_URB_TYPE_INTERRUPT 1
#define USBDEVFS_DISCARDURB _IO('U', 11)
#define USBDEVFS_SUBMITURB _IOR('U', 10, struct UsbdevfsUrb)
#define USBDEVFS_REAPURB _IOW('U', 12, void*)
#define USBDEVFS_REAPURBNDELAY _IOW('U', 13, void*)

#define HDF_LOG_TAG network_linux_adapter

#include "network_linux_protocol_constants.h"

static constexpr uint32_t MAX_BUFFER_SIZE = 65536;
static constexpr uint32_t NETLINK_BUF_SIZE = 8192;
static constexpr uint32_t DEFAULT_MTU = 1500;
static constexpr uint32_t DEFAULT_MAX_FRAME = 1514;
static constexpr uint8_t MAC_ADDR_LEN = 6;

// 现有兼容路径使用的 NTB 开销估值；当前标准 NCM 工作容量另按完整布局确定。
static constexpr uint32_t NTB16_OVERHEAD = 28;
static constexpr uint32_t NTB32_OVERHEAD = 42;

// USB 及 CDC 描述符类型，供二进制遍历使用。
static constexpr uint8_t USB_DESC_CSINTERFACE = 0x24;
static constexpr uint8_t CDC_SUBTYPE_ETHERNET = 0x0F;
static constexpr uint8_t CDC_SUBTYPE_NCM = 0x1A;
static constexpr uint32_t ETHER_DESC_MIN_SIZE = 13; // 以太网功能描述符最小 13 字节，NCM 功能描述符最小 6 字节。
static constexpr uint32_t NCM_DESC_MIN_SIZE = 6;
// 旧描述符辅助路径的读取上限；活动配置解析另按实际描述符文件长度检查。
static constexpr uint32_t MAX_DESC_BLOB_SIZE = 65600;

// 通过 USB 总线号及设备地址查找对应 sysfs 网络目录。

inline std::string ReadSysfsFile(const std::string& path)
{
    std::ifstream f(path);
    if (!f.is_open()) {
        return {};
    }
    std::string val;
    std::getline(f, val);
    // 去除 sysfs 字符串中的空白字符，再交给数值转换。
    val.erase(std::remove_if(val.begin(), val.end(), [](unsigned char c) { return std::isspace(c); }), val.end());
    return val;
}


// 包过滤采用 CDC 和 NDIS 两套编码，按位映射后用于对应协议。
// CDC：混杂 0x01，全部组播 0x02，定向 0x04，广播 0x08，列表组播 0x10。
// NDIS：定向 0x01，列表组播 0x02，全部组播 0x04，广播 0x08，混杂 0x20。
// 当前 RNDIS 初始化使用定向、广播、全部组播和混杂组合 0x002D。
// 该默认策略只属于现有 RNDIS 路径，ECM/NCM 的过滤由应用选择。

// 协议常量与公开 Network_Protocol 枚举保持一致。
static constexpr uint32_t NET_PROTO_CDC_ECM = 0;
static constexpr uint32_t NET_PROTO_CDC_NCM = 1;
static constexpr uint32_t NET_PROTO_RNDIS = 2;

// 同步 USB 控制和批量传输的默认超时，单位为毫秒。
static constexpr uint32_t DEFAULT_TIMEOUT_MS = 3000;

// CDC 通信和数据类别编码。
static constexpr uint8_t CDC_CLASS = 0x02;
static constexpr uint8_t CDC_ECM_SUBCLASS = 0x06;
static constexpr uint8_t CDC_NCM_SUBCLASS = 0x0D;

// RNDIS 的接口识别编码。
static constexpr uint8_t WIRELESS_CLASS = 0xE0;
static constexpr uint8_t RNDIS_SUBCLASS = 0x01;
static constexpr uint8_t RNDIS_PROTO = 0x03;

// 内部设备能力位，由描述符识别及相应探测过程累积。
// 标准 ECM/NCM 的实际工作布局和可选能力使用专用描述符解析结果。
namespace DeviceCapBits {
constexpr uint32_t NONE = 0x0000;
constexpr uint32_t SET_PKT_FILTER = 0x0001;   // 支持 CDC 包过滤请求。
constexpr uint32_t SET_INTERFACE = 0x0002;    // 兼容路径支持通过备用设置启用数据端点。
constexpr uint32_t GET_NET_ADDRESS = 0x0004;  // 支持 CDC 工作地址读取。
constexpr uint32_t SET_NET_ADDRESS = 0x0008;  // 支持 CDC 工作地址设置。
constexpr uint32_t MULTICAST_FILTER = 0x0010; // 支持 CDC 组播表设置。
constexpr uint32_t SINGLE_INTERFACE = 0x0020; // 单接口布局，数据接口与控制接口相同。
constexpr uint32_t GET_NTB_PARAMS = 0x0100;   // 支持 NCM NTB 参数查询。
constexpr uint32_t SET_NTB_FORMAT = 0x0200;   // 支持 NCM NTB 格式设置。
constexpr uint32_t CDC_LINK_PROBE = 0x0400;   // 现有兼容控制探测能力。

// 标准 CDC 功能的内部能力组合，实际可选能力仍按所属协议及描述符处理。
constexpr uint32_t STANDARD_CDC_ECM =
    SET_PKT_FILTER | SET_INTERFACE | GET_NET_ADDRESS | SET_NET_ADDRESS | MULTICAST_FILTER | CDC_LINK_PROBE;
constexpr uint32_t STANDARD_CDC_NCM = STANDARD_CDC_ECM | GET_NTB_PARAMS | SET_NTB_FORMAT;
}

// 检查指定内部能力位是否存在。
static inline bool HasCap(uint32_t caps, uint32_t flag)
{
    return (caps & flag) != 0;
}

// 设备 NTB 格式位图，对应 bmNtbFormatsSupported。
static constexpr uint16_t NTB_FORMAT32_BIT = 0x0002;

// CDC 类请求码。
static constexpr uint8_t CDC_REQ_SET_ETHERNET_PACKET_FILTER = 0x43;
static constexpr uint8_t CDC_REQ_SET_ETHERNET_MULTICAST_FILTER = 0x40;
static constexpr uint8_t CDC_REQ_SET_ETHERNET_MAC_ADDR = 0x42;

// 接收者为接口的 CDC 类请求类型。
static constexpr uint8_t CDC_REQ_TYPE_CLASS_OUT = 0x21;

// RNDIS 控制消息类型。
static constexpr uint32_t RNDIS_MSG_SET_CMPLT = 0x80000005;

// RNDIS 完成状态值。

// RNDIS 标准对象标识。
static constexpr uint32_t RNDIS_OID_GEN_CURRENT_PACKET_FILTER = 0x0001010E;
static constexpr uint32_t RNDIS_OID8023_MULTICAST_LIST = 0x01010103; // 组播列表的 OID 编码。

// RNDIS 控制消息结构，数值字段在线上使用小端编码。
// RNDIS 通用消息头，共 8 字节。
struct RndisMsgHeader {
    uint32_t messageType;
    uint32_t messageLength;
} __attribute__((packed));

// RNDIS 初始化请求结构。
struct RndisInitMsg {
    RndisMsgHeader hdr;       // 初始化消息类型及 24 字节长度。
    uint32_t requestId;       // 主机分配并用于匹配响应的请求标识。
    uint32_t majorVersion;    // 主版本号，当前发送 1。
    uint32_t minorVersion;    // 次版本号，当前发送 0。
    uint32_t maxTransferSize; // 主机可接收的传输容量。
} __attribute__((packed));

// RNDIS 初始化完成响应，共 52 字节。
struct RndisInitCmplt {
    RndisMsgHeader hdr; // 初始化完成消息头。
    uint32_t requestId; // 回显原请求标识。
    uint32_t status;    // 完成状态，0 表示 RNDIS_STATUS_SUCCESS。
    uint32_t majorVersion;
    uint32_t minorVersion;
    uint32_t deviceFlags;
    uint32_t medium; // 媒体类型，0 表示以太网。
    uint32_t maxPacketsPerTransfer;
    uint32_t maxTransferSize;
    uint32_t packetAlignmentFactor;
    uint32_t reserved[2];
} __attribute__((packed));

// RNDIS 属性查询请求。
struct RndisQueryMsg {
    RndisMsgHeader hdr; // 查询消息类型及 28 字节基础长度。
    uint32_t requestId;
    uint32_t oid;
    uint32_t infoBufLen;
    uint32_t infoBufOffset;
    uint32_t reserved;
} __attribute__((packed));

// RNDIS 查询完成头，后接可变长度信息。
struct RndisQueryCmplt {
    RndisMsgHeader hdr; // 查询完成消息类型。
    uint32_t requestId;
    uint32_t status;
    uint32_t infoBufLen;
    uint32_t infoBufOffset;
} __attribute__((packed));

// RNDIS 属性设置请求。
struct RndisSetMsg {
    RndisMsgHeader hdr; // 设置消息长度为基础头 28 字节加实际载荷。
    uint32_t requestId;
    uint32_t oid;
    uint32_t infoBufLen;
    uint32_t infoBufOffset;
    uint32_t reserved;
} __attribute__((packed));

// 设备 KEEPALIVE 的应答结构，共 12 字节。
struct RndisKeepaliveCMsg {
    RndisMsgHeader hdr; // KEEPALIVE 完成消息头。
    uint32_t status;    // 成功状态编码。
} __attribute__((packed));


// RNDIS 控制封装：类接口 OUT 请求发送消息，类接口 IN 请求取得响应。

// 公开能力位，与 network_ddk_types.h 一致。
#define NETWORK_CAP_SET_MAC_ADDR (1U << 0)
#define NETWORK_CAP_MULTICAST_FILTER (1U << 1)
#define NETWORK_CAP_PACKET_FILTER (1U << 2)
#define NETWORK_CAP_STATS (1U << 3)
#define NETWORK_CAP_NCM_NTB32 (1U << 4)
#define NETWORK_CAP_SET_MTU (1U << 6)

// 系统 USB 设备的 sysfs 根目录。
static const char* SYSFS_USB_DEVICES = "/sys/bus/usb/devices";


namespace OHOS {
namespace HDI {
namespace Usb {
namespace NetworkDdk {
namespace V1_0 {

inline uint16_t ReadLe16(const uint8_t* p)
{
    return static_cast<uint16_t>(p[0]) | static_cast<uint16_t>(p[1] << 8);
}
inline uint32_t RndisRead32(const uint8_t* p)
{
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}
inline void RndisWrite32(uint8_t* p, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) {
        p[i] = static_cast<uint8_t>(value >> (8 * i));
    }
}
bool FindUsbDeviceDir(uint32_t busNum, uint32_t devAddr, std::string& devDir);
int32_t DetachAndClaimInterface(int32_t usbFd, unsigned int ifNum, char* driverOut, size_t driverOutLen);
void ReleaseInterface(int32_t usbFd, unsigned int ifNum);
int32_t MapUsbFailure(int savedError);

}
}
}
}
}

#endif
