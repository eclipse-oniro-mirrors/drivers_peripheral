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

#ifndef NETWORK_LINUX_ADAPTER_H
#define NETWORK_LINUX_ADAPTER_H

#include "network_os_adapter.h"
#include <cstddef>
#include <condition_variable>

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <sys/select.h>
#include <thread>
#include <vector>

namespace OHOS {
namespace HDI {
namespace Usb {
namespace NetworkDdk {
namespace V1_0 {


enum class EcmParseResult { NOT_ECM, VALID, INVALID };

// 当前活动配置中已解析的单个 ECM/NCM 功能布局，端点对来自同一数据备用设置。
struct EcmLayout {
    uint8_t controlInterface = 0;
    uint8_t dataInterface = 0;
    // 提供完整 Bulk IN/OUT 对的数据备用设置编号。
    uint8_t dataAlt = 0;
    uint8_t epIn = 0;
    uint8_t epOut = 0;
    // Bulk IN 端点允许的最大 USB 包长。
    uint16_t inMaxPacket = 0;
    // Bulk OUT 的最大 USB 包长，用于发送结束边界。
    uint16_t outMaxPacket = 0;
    // 所属功能的 Interrupt IN 地址，0 表示没有通知端点。
    uint8_t notifyEndpoint = 0;
    // 单次通知接收容量，单位为字节。
    uint16_t notifyMaxPacket = 0;
    // 设备声明的通知调度间隔编码，解释方式与 USB 速度有关。
    uint8_t notifyInterval = 0;
    // iMACAddress 指向的 USB 字符串索引。
    uint8_t macStringIndex = 0;
    // 设备确认的完整帧上限，包含 14 字节基础头、不含 FCS。
    uint16_t maxFrameSize = 0;
    // 描述符声明的组播表容量，已剥离过滤方式标志。
    uint16_t multicastCapacity = 0;
    // 描述符声明是否使用非精确组播过滤。
    bool imperfectMulticast = false;
    uint32_t statisticsBitmap = 0;
    uint8_t ncmCapabilities = 0;
    bool hasNcmDescriptor = false;
};

// 解析指定活动配置，返回协议识别及布局合法性结果。
EcmParseResult ParseEcmConfiguration(const uint8_t* data,
                                     size_t size,
                                     uint8_t activeConfiguration,
                                     bool highSpeed,
                                     EcmLayout& layout,
                                     uint8_t subclass = 6);
// 按实际 USB 字符串长度解析 12 个十六进制字符，输出 6 字节地址。
bool DecodeEcmMacString(const uint8_t* descriptor, size_t size, uint8_t mac[6]);

// 解析 NTB 参数，并验证工作容量能够容纳本次完整帧及必要协议布局。
bool ParseNcmParameters(const uint8_t* raw, size_t size, uint32_t frameSize, uint16_t outPacket, NcmParameters& params);

class EcmNotificationParser {
public:
    // 返回 -1 表示没有连接通知，0/1 表示设备报告的断开/连接。
    int Consume(const uint8_t* data, size_t size);
    void Reset()
    {
        remainingSpeedBytes_ = 0;
    }

private:
    // 跨完成结果保留尚未消费的速率通知载荷长度，避免把续段当作连接通知。
    size_t remainingSpeedBytes_ = 0;
};


struct InterfaceInfo {
    uint8_t intfNumber;
    uint8_t intfClass;
    uint8_t intfSubClass;
    uint8_t intfProtocol;
    std::string sysfsPath;
};

class LinuxNetworkOsAdapter : public NetworkOsAdapter {
public:
    LinuxNetworkOsAdapter();
    ~LinuxNetworkOsAdapter() override;

    LinuxNetworkOsAdapter(const LinuxNetworkOsAdapter&) = delete;
    LinuxNetworkOsAdapter& operator=(const LinuxNetworkOsAdapter&) = delete;

    // 设备打开、关闭及辅助监听收尾。
    int32_t OpenDevice(uint32_t busNum, uint32_t devAddr, int32_t& netFd, AdapterNetDeviceInfo* info) override;
    int32_t CloseDevice(int32_t netFd) override;
    void StopLinkMonitoring() override;

    // 控制主机数据收发的运行状态。
    int32_t StartDevice(int32_t netFd, uint32_t protocol) override;
    int32_t StopDevice(int32_t netFd) override;

    // USB 控制传输。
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

    // Bulk 端点数据收发。
    int32_t BulkWrite(int32_t netFd,
                      const uint8_t* data,
                      uint32_t dataLen,
                      int32_t& sent,
                      uint32_t timeoutMs,
                      int32_t* nativeError = nullptr) override;
    int32_t BulkRead(int32_t netFd, uint8_t* buffer, uint32_t bufLen, int32_t& received, uint32_t timeoutMs) override;

    // 设备链路查询与监听。
    int32_t GetLinkState(int32_t netFd, bool& up) override;
    int32_t RegisterLinkMonitor(int32_t netFd, NetlinkEventCallback cb, void* ctx) override;

    int32_t SetTxTerminationMode(int32_t netFd, uint32_t mode) override;
    int32_t GetEcmLinkState(int32_t netFd, AdapterLinkStateInfo& info) override;
    int32_t SetEcmLinkCallback(int32_t netFd, EcmLinkCallback cb, void* ctx) override;

    // 工作 MAC 地址。
    int32_t GetMacAddr(int32_t netFd, uint8_t* mac) override;
    int32_t SetMacAddr(int32_t netFd, const uint8_t* mac) override;
    int32_t ReconfigureMacAddr(int32_t netFd, const uint8_t* mac, AdapterMacResult& result) override;

    // 本次打开的 MTU。
    int32_t GetMtu(int32_t netFd, uint32_t& mtu) override;

    // 包过滤配置。
    int32_t SetPacketFilter(int32_t netFd, uint16_t filterBitmap, int32_t* nativeError = nullptr) override;

    // 组播地址表配置。
    int32_t
    SetMulticastFilter(int32_t netFd, const uint8_t* macList, uint32_t count, int32_t* nativeError = nullptr) override;

    // 依据设备及协议查询能力。
    int32_t QueryCapabilities(int32_t netFd, uint32_t protocol, uint32_t& caps) override;

    // NCM 专用参数查询。
    int32_t QueryNcmParams(int32_t netFd,
                           bool& format32Bit,
                           uint32_t& ntbInMaxSize,
                           uint32_t& ntbOutMaxSize,
                           uint16_t& ntbOutAlignment) override;

    // 按协议确定接收缓冲容量。
    int32_t GetMaxRxBufferSize(int32_t netFd, uint32_t& rxBufSize) override;

    // 串行发送命令，在统一预算内等待独立响应线程匹配完成结果。
    int32_t SubmitRndisFrame(int32_t, const uint8_t*, uint32_t, int32_t&) override;
    int32_t SetRndisTxCallback(int32_t, AdapterTxCallback, void*) override;
    bool GetErrorDetail(int32_t, AdapterErrorDetail&) override;
    int32_t RndisCommand(int32_t netFd,
                         uint8_t* cmdBuf,
                         uint32_t cmdLen,
                         uint32_t expectedCmplt,
                         uint8_t* rspBuf,
                         uint32_t rspBufSize,
                         int32_t& rspLen);

private:
    struct EcmNotificationState;
    struct RndisState;
    struct NcmIo;
    // 每个打开设备独立持有的资源与协议状态。
    struct DeviceCtx {
        uint32_t busNum;
        uint32_t devAddr;
        uint16_t vid; // USB 厂商编号。
        uint16_t pid; // USB 产品编号。
        uint32_t protocol;
        uint8_t mac[6];
        // Open 读取的原始描述符 MAC，与当前工作地址分别保存。
        uint8_t descriptorMac[6] = {};
        int32_t usbFd;     // 原始 usbfs 文件描述符，用于控制、批量和异步通知传输。
        int32_t netlinkFd; // 辅助 netlink 套接字。
        bool linkUp;
        NetlinkEventCallback linkCb;
        void* linkCtx;
        std::atomic<bool> started;

        // 活动功能的端点及接口信息；ECM/NCM 使用已解析的布局。
        uint8_t epOut;            // Bulk OUT 端点地址。
        uint8_t epIn;             // Bulk IN 端点地址。
        uint8_t controlInterface; // 控制接口号。
        uint8_t dataInterface;    // 数据接口号。

        // 能力位在 network_linux_adapter.cpp 的 DeviceCapBits 中定义，
        // 由功能描述符和相应探测过程确定。
        uint32_t deviceCaps;
        EcmLayout ecm;
        NcmParameters ncm;
        uint32_t txTerminationMode = 0;
        // 独立设备通知资源，跨 Start/Stop 运行，由 Close 最终回收。
        std::shared_ptr<EcmNotificationState> notification;

        // 记录实际占用的接口，关闭时只释放已成功取得的接口资源。
        bool ctrlIfClaimed; // 是否已占用控制接口。
        bool dataIfClaimed; // 是否已独立占用数据接口。

        // NCM 的声明和已确定参数。
        uint32_t ntbInMaxSize;
        uint32_t ntbOutMaxSize;
        uint16_t ntbFormatsSupported;   // 设备格式位图，bit0 为 NTB16，bit1 为 NTB32。
        bool ntbFormat32Bit;            // 是否使用 32 位 NDP；当前 NCM 为 16 位。
        uint16_t ntbOutAlignment;       // 设备声明的 NDP 对齐值。
        uint8_t ncmNetworkCapabilities; // NCM 功能描述符的能力位图，未知时为 0。

        // 保存以太网功能描述符中的帧长、组播和统计能力声明。
        bool etherDescFound;         // 是否确实解析到以太网功能描述符。
        uint32_t etherStatsBitmap;   // 设备统计能力位图，为 0 时未声明硬件统计能力。
        uint16_t etherMcFilterCount; // 设备声明的组播过滤信息，0 表示不支持地址表。
        uint16_t maxSegmentSize;     // 设备声明的完整帧长，0 表示尚未获得。

        // RNDIS 专用参数。
        uint32_t rndisMaxTransferSize; // RNDIS 初始化完成响应给出的传输上限。
        std::shared_ptr<RndisState> rndis;
        uint32_t rndisRxCapacity = 65536;
        uint32_t rndisFrameSize = 0;
        uint32_t rndisRawMtu = 0;
        uint32_t rndisMulticastCapacity = 0;
        uint32_t usbSpeed = 0;
        uint32_t rndisXid; // 递增请求标识，与命令完成响应匹配。

        DeviceCtx() :
            busNum(0),
            devAddr(0),
            vid(0),
            pid(0),
            protocol(0xFF),
            usbFd(-1),
            netlinkFd(-1),
            linkUp(false),
            linkCb(nullptr),
            linkCtx(nullptr),
            started(false),
            epOut(0x01),
            epIn(0x81),
            controlInterface(0),
            dataInterface(1),
            deviceCaps(0),
            ctrlIfClaimed(false),
            dataIfClaimed(false),
            ntbInMaxSize(0),
            ntbOutMaxSize(0),
            ntbFormatsSupported(0),
            ntbFormat32Bit(false),
            ntbOutAlignment(4),
            ncmNetworkCapabilities(0),
            etherDescFound(false),
            etherStatsBitmap(0),
            etherMcFilterCount(0),
            maxSegmentSize(0),
            rndisMaxTransferSize(65536),
            rndisXid(0)
        {
            for (int i = 0; i < 6; i++) {
                mac[i] = 0;
            }
        }
    };

    // netlink 待处理事件，持有设备引用直到接收和回调结束。
    struct NetlinkPendingEvent {
        int netlinkFd;
        NetlinkEventCallback cb;
        void* ctx;
        bool* linkUpRef;
        std::shared_ptr<DeviceCtx> holder;
    };

    std::mutex devMutex_;
    std::map<int32_t, std::shared_ptr<DeviceCtx>> devices_;
    std::atomic<int32_t> nextFd_{1};

    // 设备上下文与协议准备的内部辅助方法。
    int32_t ParseCompatibleLayout(const std::string& devDir,
                                  const std::vector<InterfaceInfo>& interfaces,
                                  std::shared_ptr<DeviceCtx>& ctx,
                                  AdapterNetDeviceInfo* info);
    int32_t ParseActiveLayout(const std::string& devDir,
                              const std::shared_ptr<DeviceCtx>& ctx,
                              AdapterNetDeviceInfo* info,
                              bool isEcm,
                              bool isNcm,
                              bool isRndis);
    int32_t ApplyActiveLayout(const EcmLayout& layout,
                              const std::shared_ptr<DeviceCtx>& ctx,
                              AdapterNetDeviceInfo* info,
                              bool isEcm,
                              bool isNcm);
    int32_t ParseCompatibleCapabilities(const std::string& devDir,
                                        const std::shared_ptr<DeviceCtx>& ctx,
                                        AdapterNetDeviceInfo* info);
    int32_t QueryRndisOpenParameters(int32_t fd, const std::shared_ptr<DeviceCtx>& ctx, AdapterNetDeviceInfo* info);
    int32_t
    PrepareOpenProtocol(int32_t fd, const std::shared_ptr<DeviceCtx>& ctx, AdapterNetDeviceInfo* info, int32_t& netFd);
    int32_t ReadEcmAddress(const std::shared_ptr<DeviceCtx>& ctx);
    static int32_t ReclaimEcmNotification(const std::shared_ptr<DeviceCtx>& ctx);
    static int32_t CancelEcmRequest(const std::shared_ptr<DeviceCtx>& ctx);
    static bool ProcessEcmCompletion(const std::shared_ptr<DeviceCtx>& ctx, short events);
    static void PublishEcmNotification(const std::shared_ptr<DeviceCtx>& ctx, int actual);
    int32_t RestoreNcmSettings(const std::shared_ptr<DeviceCtx>& ctx, NcmIo& io);
    void DumpNcmParameters(const std::shared_ptr<DeviceCtx>& ctx, const uint8_t* raw);
    int32_t ApplyNcmCapacity(const std::shared_ptr<DeviceCtx>& ctx, const uint8_t* raw, NcmIo& io);
    int32_t
    SetRndisMulticast(int32_t netFd, const std::shared_ptr<DeviceCtx>& ctx, const uint8_t* macList, uint32_t count);
    int32_t QueryCompatibleCapabilities(int32_t netFd, uint32_t protocol, uint32_t& caps);
    int32_t ParseOpenDescriptor(int32_t fd, const std::shared_ptr<DeviceCtx>& ctx, AdapterNetDeviceInfo* info);
    static void ReadSysfsEndpoints(const std::string& dataIfacePath, const std::shared_ptr<DeviceCtx>& ctx);
    void DispatchNetlinkEvent(NetlinkPendingEvent& pe, char* buf, std::ptrdiff_t len);
    int32_t ConfigureRndisFrame(int32_t fd, const std::shared_ptr<DeviceCtx>& ctx, AdapterNetDeviceInfo* info);
    int32_t WriteBulkPayload(const std::shared_ptr<DeviceCtx>& ctx,
                             const uint8_t* data,
                             uint32_t wireLength,
                             uint32_t dataLen,
                             int32_t& sent,
                             uint32_t timeoutMs,
                             int32_t* nativeError,
                             bool terminate);
    int32_t AllocFd();
    std::shared_ptr<DeviceCtx> GetCtx(int32_t netFd);
    void RemoveDevice(int32_t netFd);

    int32_t ParseUsbDescriptor(int32_t netFd, AdapterNetDeviceInfo* info);
    static void DiscoverBulkEndpoints(const std::vector<InterfaceInfo>& interfaces,
                                      uint8_t dataIf,
                                      uint8_t ctrlIf,
                                      const std::string& devDir,
                                      std::shared_ptr<DeviceCtx>& ctx);
    // 占用关联数据接口、准备地址和协议，再激活实际数据备用设置。
    int32_t PrepareEcmOpen(int32_t netFd, const std::shared_ptr<DeviceCtx>& ctx, AdapterNetDeviceInfo* info);
    // 准备通知缓冲和异步请求，首笔提交成功后才完成监听建立。
    int32_t StartEcmNotification(const std::shared_ptr<DeviceCtx>& ctx);
    // 请求取消并最终回收通知传输；未确认归还时保留请求、缓冲和设备句柄。
    int32_t StopEcmNotification(const std::shared_ptr<DeviceCtx>& ctx);
    // 取得完成结果，暂存通知、接续提交并解析状态；关闭须确认无在途请求。
    static void EcmNotificationLoop(std::shared_ptr<DeviceCtx> ctx);
    int32_t InitCdcEcm(int32_t netFd);
    int32_t InitCdcNcm(int32_t netFd);
    // 按能力建立 NTB16 和无 CRC 工作模式，记录实际失败阶段。
    int32_t ConfigureNcmMode(int32_t netFd, AdapterMacResult& result);
    int32_t InitRndis(int32_t netFd);
    // 建立通知与统一完成资源，然后执行正式初始化及必要查询。
    int32_t PrepareRndisOpen(int32_t, const std::shared_ptr<DeviceCtx>&, AdapterNetDeviceInfo*);
    int32_t StopRndis(const std::shared_ptr<DeviceCtx>&, bool close);
    static void RndisCompletionLoop(std::shared_ptr<DeviceCtx>);
    static void RndisResponseLoop(std::shared_ptr<DeviceCtx>);
    int32_t RndisQuery(int32_t, uint32_t, uint8_t*, uint32_t);


    // RNDIS 初始化、状态查询与过滤请求。
    int32_t RndisDoInitialize(int32_t netFd);
    void RndisDoQueryMediaStatus(int32_t netFd);
    int32_t RndisDoSetPacketFilter(int32_t netFd, uint32_t ndisFilter);

    // 辅助 netlink 监听线程及其受保护状态。
    void NetlinkMonitorLoop();
    int32_t BuildNetlinkFdSet(fd_set& fds);
    void CollectNetlinkPending(fd_set& fds, std::vector<NetlinkPendingEvent>& pending);
    // 协调共享辅助线程的文件描述符集合与套接字关闭。
    std::mutex netlinkPollMutex_;
    std::unique_ptr<std::thread> netlinkThread_;
    std::atomic<bool> netlinkRunning_{false};
};

} // 命名空间 V1_0
} // 命名空间 NetworkDdk
} // 命名空间 Usb
} // 命名空间 HDI
} // 命名空间 OHOS

#endif // NETWORK_LINUX_ADAPTER_H 头文件保护
