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

#ifndef NETWORK_OS_ADAPTER_H
#define NETWORK_OS_ADAPTER_H

#include <cstdint>
#include <string>
#include <vector>
#include "network_ddk_err_code.h"

namespace OHOS {
namespace HDI {
namespace Usb {
namespace NetworkDdk {
namespace V1_0 {

// 平台边界共同使用的地址长度、协议初值和 NCM 默认布局。
inline constexpr uint32_t ADAPTER_MAC_ADDRESS_LENGTH = 6;
inline constexpr uint32_t ADAPTER_PROTOCOL_UNKNOWN = 0xFF;
inline constexpr uint16_t NCM_DEFAULT_DIVISOR = 4;
inline constexpr uint16_t NCM_DEFAULT_ALIGNMENT = 4;
inline constexpr uint16_t NCM_DEFAULT_MAX_DATAGRAMS = 40;
inline constexpr uint32_t ADAPTER_LINK_UNKNOWN = 2;
inline constexpr uint32_t ADAPTER_MONITOR_RUNNING = 0;

// NCM 声明及本次协商结果；IN/OUT 方向均以 USB 主机为参照。
struct NcmParameters {
    // 设备声明的单次 IN NTB 容量上限，单位为字节。
    uint32_t deviceInMaxSize = 0;
    // 在设备声明上限内选定的接收 NTB 工作容量。
    uint32_t rxMaxSize = 0;
    // 本次发送 NTB 工作容量。
    uint32_t txMaxSize = 0;
    // 设备声明的单次 OUT NTB 容量上限。
    uint32_t deviceOutMaxSize = 0;
    // 发送载荷对齐除数，与 outRemainder 共同约束载荷偏移。
    uint16_t outDivisor = NCM_DEFAULT_DIVISOR;
    // 发送载荷偏移按除数取模的目标余数。
    uint16_t outRemainder = 0;
    // 发送 NDP 起点对齐要求，单位为字节。
    uint16_t outAlignment = NCM_DEFAULT_ALIGNMENT;
    // 单个发送 NTB 可容纳的帧数上限。
    uint16_t maxDatagrams = NCM_DEFAULT_MAX_DATAGRAMS;
    // Bulk OUT 最大 USB 包长，用于判断传输结束边界。
    uint16_t outPacket = 0;
};

// 地址重配置的执行进度与原生错误，用于区分前置拒绝和设备部分完成。
struct AdapterMacResult {
    // 首次设备操作开始前置为真，之后失败须按重配置失败处理。
    bool reconfigurationStarted = false;
    int32_t nativeError = 0;
    // 指向当前执行阶段的静态描述字符串。
    const char* stage = "set MAC";
};

struct AdapterNetDeviceInfo {
    uint16_t vid;
    uint16_t pid;
    uint8_t mac[ADAPTER_MAC_ADDRESS_LENGTH];
    uint32_t maxFrameSize;
    uint32_t maxSegmentSize;
    uint32_t protocol; // 与公开网络协议枚举保持一致。
    uint8_t controlInterface;
    uint8_t dataInterface;
    // 是否存在本次功能可用的标准设备通知来源。
    bool notificationSupported = false;
    NcmParameters ncm;

    AdapterNetDeviceInfo() :
        vid(0),
        pid(0),
        maxFrameSize(0),
        maxSegmentSize(0),
        protocol(ADAPTER_PROTOCOL_UNKNOWN),
        controlInterface(0),
        dataInterface(0)
    {
        for (uint32_t i = 0; i < ADAPTER_MAC_ADDRESS_LENGTH; i++) {
            mac[i] = 0;
        }
    }
};

enum class NetlinkEvent : uint32_t {
    LINK_UP = 0,
    LINK_DOWN = 1,
    UNKNOWN = 2,
};

using NetlinkEventCallback = void (*)(void* ctx, NetlinkEvent event);

// 保存设备连接结论及其通知监听状态的组合快照。
struct AdapterLinkStateInfo {
    uint32_t linkState = ADAPTER_LINK_UNKNOWN;       // 初始连接结论为未知。
    uint32_t monitorState = ADAPTER_MONITOR_RUNNING; // 初始监听状态为运行中。
};
using EcmLinkCallback = void (*)(void* ctx, const AdapterLinkStateInfo& info);

// 异步发送最终完成结果；停止取消只累计丢弃，其他失败同时累计错误。
struct AdapterTxResult {
    uint32_t frameBytes = 0;
    int32_t errorCode = 0;
    int32_t nativeError = 0;
    bool stopCancelled = false;
};
using AdapterTxCallback = void (*)(void*, const AdapterTxResult&);
struct AdapterErrorDetail {
    int32_t errorCode = 0;
    int32_t nativeError = 0;
    std::string description;
    // 单调时钟时刻，用于与服务端错误按发生顺序合并。
    uint64_t occurrence = 0;
};

// 平台访问边界；设备、控制传输、数据传输及通知资源均由具体适配层持有。
class NetworkOsAdapter {
public:
    NetworkOsAdapter() = default;
    virtual ~NetworkOsAdapter() = default;
    // 打开并准备设备，成功后交付适配句柄与设备信息。
    virtual int32_t OpenDevice(uint32_t busNum, uint32_t devAddr, int32_t& netFd, AdapterNetDeviceInfo* info) = 0;
    // 关闭成功表示该设备资源已全部回收。
    // 未完成时保留上下文和在途资源，供下一次 CloseDevice 继续。
    virtual int32_t CloseDevice(int32_t netFd) = 0;
    // 适配层整体收尾时停止辅助共享监听。
    virtual void StopLinkMonitoring()
    {
    }
    virtual int32_t StartDevice(int32_t netFd, uint32_t protocol) = 0;
    virtual int32_t StopDevice(int32_t netFd) = 0;
    // dataLen 为 OUT 字节数或 IN 接收容量；transferred 返回实际字节数，超时单位为毫秒。
    virtual int32_t ControlTransfer(int32_t netFd,
                                    uint8_t requestType,
                                    uint8_t request,
                                    uint16_t value,
                                    uint16_t index,
                                    uint8_t* data,
                                    uint32_t dataLen,
                                    int32_t& transferred,
                                    uint32_t timeoutMs,
                                    int32_t* nativeError = nullptr) = 0;
    // 发送协议封装后的完整数据；sent 返回实际写入量，失败时保留原生错误。
    virtual int32_t BulkWrite(int32_t netFd,
                              const uint8_t* data,
                              uint32_t dataLen,
                              int32_t& sent,
                              uint32_t timeoutMs,
                              int32_t* nativeError = nullptr) = 0;
    // 读取至调用方缓冲，bufLen 为容量，received 为实际收到的字节数。
    virtual int32_t
    BulkRead(int32_t netFd, uint8_t* buffer, uint32_t bufLen, int32_t& received, uint32_t timeoutMs) = 0;
    virtual int32_t GetLinkState(int32_t netFd, bool& up) = 0;
    virtual int32_t RegisterLinkMonitor(int32_t netFd, NetlinkEventCallback cb, void* ctx) = 0;
    virtual int32_t SetTxTerminationMode(int32_t, uint32_t)
    {
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    virtual int32_t GetEcmLinkState(int32_t, AdapterLinkStateInfo&)
    {
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    virtual int32_t SetEcmLinkCallback(int32_t, EcmLinkCallback, void*)
    {
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    // 提交成功表示请求已交给 USB，最终结果由完成回调交付。
    virtual int32_t SubmitRndisFrame(int32_t, const uint8_t*, uint32_t, int32_t&)
    {
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    virtual int32_t SetRndisTxCallback(int32_t, AdapterTxCallback, void*)
    {
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    virtual bool GetErrorDetail(int32_t, AdapterErrorDetail&)
    {
        return false;
    }
    virtual int32_t GetMacAddr(int32_t netFd, uint8_t* mac) = 0;
    virtual int32_t SetMacAddr(int32_t netFd, const uint8_t* mac) = 0;
    // 显式地址重配置入口；默认平台不支持，result 描述设备操作是否已开始。
    virtual int32_t ReconfigureMacAddr(int32_t, const uint8_t*, AdapterMacResult& result)
    {
        result = {};
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    virtual int32_t GetMtu(int32_t netFd, uint32_t& mtu) = 0;
    virtual int32_t SetPacketFilter(int32_t netFd, uint16_t filterBitmap, int32_t* nativeError = nullptr) = 0;
    virtual int32_t
    SetMulticastFilter(int32_t netFd, const uint8_t* macList, uint32_t count, int32_t* nativeError = nullptr) = 0;
    virtual int32_t QueryCapabilities(int32_t netFd, uint32_t protocol, uint32_t& caps) = 0;
    virtual int32_t QueryNcmParams(int32_t netFd,
                                   bool& format32Bit,
                                   uint32_t& ntbInMaxSize,
                                   uint32_t& ntbOutMaxSize,
                                   uint16_t& ntbOutAlignment) = 0;
    // 按本次协议参数返回安全可用的接收缓冲容量。
    virtual int32_t GetMaxRxBufferSize(int32_t netFd, uint32_t& rxBufSize) = 0;
};

} // 命名空间 V1_0
} // 命名空间 NetworkDdk
} // 命名空间 Usb
} // 命名空间 HDI
} // 命名空间 OHOS

#endif // NETWORK_OS_ADAPTER_H 头文件保护
