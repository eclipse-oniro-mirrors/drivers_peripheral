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

#ifndef NETWORK_DDK_SERVICE_H
#define NETWORK_DDK_SERVICE_H

#include <atomic>
#include <condition_variable>
#include <deque>
#include <cerrno>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <thread>
#include <vector>

#ifndef __LITEOS__
#include <unistd.h>
#endif

#include "v1_0/inetwork_peripheral_ddk.h"
#include "network_ddk_err_code.h"
#include "network_os_adapter.h"

namespace OHOS {
namespace HDI {
namespace Usb {
namespace NetworkDdk {
namespace V1_0 {

static constexpr uint32_t DEFAULT_TIMEOUT_MS = 3000;
static constexpr uint32_t MAX_RX_BUFFER_SIZE = 65536;
static constexpr uint8_t MAC_ADDRESS_LENGTH = 6;
static constexpr uint32_t MAX_MULTICAST_ENTRIES = 64;

// USB 控制请求的 wLength 为 16 位；必须在分配接收数组前限制到 65535 字节。
static constexpr uint32_t MAX_CONTROL_TRANSFER_LENGTH = 65535;

// 本次设备尚未完成协议准备时使用的初始化参数。
static constexpr uint32_t UNKNOWN_NETWORK_PROTOCOL = 0xFF;
static constexpr uint32_t LAST_USB_NETWORK_PROTOCOL = 2;
static constexpr uint16_t DEFAULT_NCM_OUT_PACKET_SIZE = 512;
static constexpr uint16_t DEFAULT_NCM_ALIGNMENT = 4;
static constexpr uint16_t DEFAULT_NCM_MAX_DATAGRAMS = 40;
static constexpr uint32_t TX_TERMINATION_PADDING = 0;
static constexpr uint32_t TX_TERMINATION_ZLP = 1;

// 单次 Open 的服务实例；设备访问、收发、订阅和统计均归本实例管理。
struct NetworkServiceImpl {
    int32_t netFd; // 适配层为本次设备分配的访问句柄。
    // 协调设备准备、关闭及受控重配置。
    std::mutex lifecycleMutex;
    // 实际打开设备的 IPC 调用方，后续访问检查同一所有者。
    int32_t ownerPid = -1;
    uint64_t deviceId;     // 本次 USB 枚举的设备标识。
    uint32_t protocol;     // 与公开协议枚举一致的类型。
    uint32_t capabilities; // NETWORK_CAP_* 能力位图。
    // 设备重配置部分失败后阻止新业务，保留诊断和显式回收能力。
    std::atomic<bool> macReconfigurationFailed{false};
    uint8_t mac[MAC_ADDRESS_LENGTH]; // 当前已确认的工作 MAC。
    uint32_t mtu;                    // 本次打开确认的 MTU。

    // NCM 协议工作参数，只有 NCM 路径使用。
    bool ntbFormat32Bit;      // NDP 索引格式；当前 NCM 打开只使用 16 位。
    uint32_t ntbInMaxSize;    // 设备到主机的 NTB 工作容量。
    uint32_t ntbOutMaxSize;   // 主机到设备的 NTB 工作容量。
    uint16_t ntbOutAlignment; // NDP 起点对齐要求，来自适配层。
    // 本次 Bulk OUT 最大 USB 包长。
    uint16_t ncmOutPacket = DEFAULT_NCM_OUT_PACKET_SIZE;
    // 以太网载荷在 NTB 内的对齐除数。
    uint16_t ntbOutDivisor = DEFAULT_NCM_ALIGNMENT;
    // 载荷对齐余数，与除数共同确定帧起点。
    uint16_t ntbOutRemainder = 0;
    // 每个发送 NTB 的帧数上限。
    uint16_t ntbMaxDatagrams = DEFAULT_NCM_MAX_DATAGRAMS;
    // 设备声明的 OUT NTB 上限，区别于服务选定的工作容量。
    uint32_t ntbOutDeviceMax = 0;
    // 本次打开的 USB 发送结束策略，Stop 保留。
    uint32_t txTerminationMode = TX_TERMINATION_PADDING;
    std::condition_variable txChanged;
    // 协调 Stop 与实际 USB 提交，队列操作由 txMutex 独立保护。
    std::mutex txSubmitMutex;
    // 是否允许接受新的 NCM 帧。
    bool txAccepting = false;
    // 是否允许工作线程搬入批次并发送。
    bool txRunning = false;
    // 工作线程正在处理当前批次；Stop 等待其退出本轮。
    bool txBusy = false;
    // 单发送工作线程复用的 NTB 存储。
    std::vector<uint8_t> txWorkBuffer;
    // 已从等待队列搬出、尚在当前封装或发送中的帧。
    std::vector<std::vector<uint8_t>> txBatch;
    uint16_t ntbSequence; // NTH 的 16 位发送序号。

    // RNDIS 独立使用的传输参数。
    uint32_t rndisMaxTransferSize; // RNDIS 初始化完成响应声明的传输上限。

    std::atomic<bool> isOpen;
    std::atomic<bool> isStarted; // 主机数据通路是否已 Start。
    std::atomic<bool> linkUp;    // 现有辅助路径维护的链路值。
    std::atomic<bool> isClosing;
    // 停止回收尚未完成时保持关门，允许再次 Stop 或 Close 继续。
    std::atomic<bool> stopIncomplete{false};

    // 本次打开的设备聚合快照，供 GetDeviceInfo 直接读取。
    NetworkDeviceInfo cachedInfo;

    // 所有协议自本次 Open 累计的软件收发统计。
    NetworkStats stats;

    // 最近一次操作或异步发送完成错误。
    NetworkErrorDetail lastError;
    // 最近错误的单调时钟时刻，用于合并适配层诊断。
    uint64_t lastErrorTime = 0;

    // 适配层到服务的内部辅助链路回调，与应用链路订阅分别管理。
    NetlinkEventCallback linkMonitorCb;
    void* linkMonitorCtx;
    bool linkMonitorRegistered;

    // 保护发送操作与发送队列状态。
    std::mutex txMutex;

    // 串行安排接收回调的注册与注销。
    std::mutex rxRegMutex;

    // 保护统计快照及计数更新的独立互斥锁。
    std::mutex statsMutex;

    // 保护最近错误记录的并发读写，与收发及统计锁分别管理。
    mutable std::mutex errorMutex;

    // 设备持有读取线程，析构时先唤醒并等待线程退出。
    std::thread rxPollThread;
    std::atomic<bool> rxPollActive;

    // NCM 单工作线程聚合多个以太网帧形成 NTB。
    std::deque<std::vector<uint8_t>> txPendingFrames; // 尚未搬入当前 NTB 批次的等待帧。
    std::thread txAggrThread;                         // 一次处理一个 NTB 的发送工作线程。
    std::atomic<bool> txAggrActive;                   // 发送工作线程的存续标志。

    // 是否存在本次网络功能可用的设备通知来源。
    bool notificationSupported = false;
    // 保护接收运行状态、等待帧和 USB 读取标志。
    std::mutex ecmRxMutex;
    std::condition_variable ecmRxChanged;
    // 等待交付的完整帧，按先入先出顺序处理；满时丢弃新帧。
    std::deque<std::vector<uint8_t>> ecmRxQueue;
    // USB 接收工作缓冲，按本次协议确定容量。
    std::vector<uint8_t> ecmRxBuffer;
    // 结束本次接收注册的退出标志。
    bool ecmRxQuit = true;
    // Start/Stop 控制的收发运行状态，区别于注册是否存在。
    bool ecmRxRunning = false;
    // 读取或拆包尚未完成，Stop 等待该标志清除。
    bool ecmReadBusy = false;
    // 串行安排链路订阅注册与注销。
    std::mutex ecmLinkRegMutex;
    // 保护链路快照、待交付槽和退出状态。
    std::mutex ecmLinkMutex;
    std::condition_variable ecmLinkChanged;
    // 同源查询与订阅使用的最新组合快照，初始为未知且监听运行。
    NetworkLinkStateInfo ecmLinkState{2, 0};
    // 首次订阅需要交付的初始快照。
    NetworkLinkStateInfo linkInitial{};
    // 只保留尚未开始交付的最新状态变化。
    NetworkLinkStateInfo linkLatest{};
    bool ecmLinkQuit = true;
    bool linkInitialPending = false;
    bool linkLatestPending = false;
    // 终结监听故障待交付，优先于普通状态。
    bool linkFaultPending = false;
    // 结束接收订阅，等待 USB 读取结束后释放工作缓冲。
    void StopEcmRx();
    // 清除待交付事件并唤醒链路等待，底层设备通知持续运行。
    void StopEcmLink();

    NetworkServiceImpl() :
        netFd(-1),
        deviceId(0),
        protocol(UNKNOWN_NETWORK_PROTOCOL),
        capabilities(0),
        mtu(0),
        ntbFormat32Bit(false),
        ntbInMaxSize(0),
        ntbOutMaxSize(0),
        ntbOutAlignment(DEFAULT_NCM_ALIGNMENT),
        ntbSequence(0),
        rndisMaxTransferSize(MAX_RX_BUFFER_SIZE),
        isOpen(false),
        isStarted(false),
        linkUp(false),
        isClosing(false),
        linkMonitorCb(nullptr),
        linkMonitorCtx(nullptr),
        linkMonitorRegistered(false),
        rxPollActive(false),
        txAggrActive(false)
    {
        for (int i = 0; i < MAC_ADDRESS_LENGTH; i++) {
            mac[i] = 0;
        }
        cachedInfo = {};
        stats = {};
        lastError = {};
    }

    ~NetworkServiceImpl()
    {
        StopTxAggregation();
        StopEcmLink();
        if (protocol <= LAST_USB_NETWORK_PROTOCOL) {
            StopEcmRx();
        } else {
            StopRxPoll();
        }
    }

    // 请求接收轮询退出，并等待线程执行结束。
    void StopRxPoll()
    {
        rxPollActive.store(false, std::memory_order_release);
        if (rxPollThread.joinable()) {
            rxPollThread.join();
        }
    }

    // 停止并唤醒发送线程，等待退出后才能释放发送资源。
    void StopTxAggregation();
};

class NetworkDdkService : public INetworkPeripheralDdk {
public:
    explicit NetworkDdkService(std::shared_ptr<NetworkOsAdapter> osAdapter);
    ~NetworkDdkService();

    NetworkDdkService(const NetworkDdkService&) = delete;
    NetworkDdkService& operator=(const NetworkDdkService&) = delete;
    // 判断服务持有的适配层是否已就绪。
    bool IsReady() const;
    // 驱动整体收尾，按每个设备的实际回收结果处理资源。
    void Shutdown();
    int32_t Init() override;
    int32_t Release() override;
    int32_t Open(uint64_t deviceId, NetworkDdkDevice& dev, uint32_t& maxFrameSize) override;
    int32_t Close(const NetworkDdkDevice& dev) override;
    int32_t Start(const NetworkDdkDevice& dev) override;
    int32_t Stop(const NetworkDdkDevice& dev) override;
    int32_t GetProtocol(const NetworkDdkDevice& dev, uint32_t& protocol) override;
    int32_t GetDeviceInfo(const NetworkDdkDevice& dev, NetworkDeviceInfo& info) override;
    int32_t GetCapabilities(const NetworkDdkDevice& dev, uint32_t& capFlags) override;
    int32_t GetMacAddr(const NetworkDdkDevice& dev, std::vector<uint8_t>& mac) override;
    int32_t SetMacAddr(const NetworkDdkDevice& dev, const std::vector<uint8_t>& mac) override;
    int32_t GetMtu(const NetworkDdkDevice& dev, uint32_t& mtu) override;
    int32_t GetLinkState(const NetworkDdkDevice& dev, NetworkLinkStateInfo& info) override;
    int32_t SetPacketFilter(const NetworkDdkDevice& dev, uint16_t filterBitmap) override;
    int32_t
    SetMulticastFilter(const NetworkDdkDevice& dev, const std::vector<uint8_t>& macList, uint32_t count) override;
    int32_t
    Send(const NetworkDdkDevice& dev, const std::vector<uint8_t>& data, uint32_t len, int32_t& bytesSent) override;
    int32_t GetStats(const NetworkDdkDevice& dev, NetworkStats& stats) override;
    int32_t GetLastError(const NetworkDdkDevice& dev, NetworkErrorDetail& errorDetail) override;
    int32_t SendVendorRequest(const NetworkDdkDevice& dev,
                              uint8_t requestType,
                              uint8_t request,
                              uint16_t value,
                              uint16_t index,
                              const std::vector<uint8_t>& data,
                              uint32_t dataLen,
                              std::vector<uint8_t>& rxData,
                              int32_t& bytesTransferred) override;

    int32_t SetTxTerminationMode(const NetworkDdkDevice& dev, uint32_t mode) override;
    int32_t SubscribeRx(const NetworkDdkDevice& dev, bool& running) override;
    int32_t ReadRxWait(const NetworkDdkDevice& dev,
                       std::vector<uint8_t>& data,
                       std::vector<uint32_t>& frameLengths,
                       uint32_t& state) override;
    int32_t UnsubscribeRx(const NetworkDdkDevice& dev) override;
    int32_t SubscribeLink(const NetworkDdkDevice& dev) override;
    int32_t ReadLinkWait(const NetworkDdkDevice& dev,
                         uint32_t& eventType,
                         NetworkLinkStateInfo& info,
                         uint32_t& state) override;
    int32_t UnsubscribeLink(const NetworkDdkDevice& dev) override;

private:
    // 记录 MAC 配置的阶段和错误。
    int32_t
    RecordMacFailure(const std::shared_ptr<NetworkServiceImpl>& impl, const AdapterMacResult& result, int32_t ret);
    // 合并本次过滤配置的底层错误。
    void RecordFilterFailure(const std::shared_ptr<NetworkServiceImpl>& impl,
                             uint64_t operationStart,
                             int32_t ret,
                             int32_t nativeError);
    // 执行控制传输并记录结果。
    int32_t TransferVendorRequest(const std::shared_ptr<NetworkServiceImpl>& impl,
                                  uint8_t requestType,
                                  uint8_t request,
                                  uint16_t value,
                                  uint16_t index,
                                  const std::vector<uint8_t>& data,
                                  uint32_t dataLen,
                                  std::vector<uint8_t>& rxData,
                                  int32_t& bytesTransferred);
    // 停止接收并等待在途工作结束。
    void DrainRxForStop(const std::shared_ptr<NetworkServiceImpl>& impl);
    // 在提交锁下执行一次 NTB 写入。
    int32_t SubmitNcmBlock(const std::shared_ptr<NetworkServiceImpl>& impl,
                           std::vector<uint8_t>& ntb,
                           size_t count,
                           bool& cancelled);

    // 保存打开成功后的设备快照。
    void CacheOpenedDevice(const std::shared_ptr<NetworkServiceImpl>& impl,
                           int32_t adapterFd,
                           const AdapterNetDeviceInfo& adapterInfo);
    // 按设备参数准备 NCM 发送资源。
    int32_t PrepareNcmTransfer(const std::shared_ptr<NetworkServiceImpl>& impl,
                               const AdapterNetDeviceInfo& adapterInfo);
    // 完成已保留设备的适配准备和发布。
    int32_t OpenReservedDevice(const std::shared_ptr<NetworkServiceImpl>& impl,
                               uint32_t busNum,
                               uint32_t devAddr,
                               NetworkDdkDevice& dev,
                               uint32_t& maxFrameSize);
    // 查询协议能力并登记通知回调。
    int32_t PrepareDeviceCapabilities(const std::shared_ptr<NetworkServiceImpl>& impl,
                                      const AdapterNetDeviceInfo& adapterInfo);
    // 停止 NCM 提交并清理等待队列。
    void StopNcmTransfer(const std::shared_ptr<NetworkServiceImpl>& impl);
    // 在发送锁下选择协议并提交帧。
    int32_t SendPreparedFrame(const std::shared_ptr<NetworkServiceImpl>& impl,
                              const std::vector<uint8_t>& data,
                              uint32_t len,
                              int32_t& bytesSent);
    // 写入原始帧并更新软件统计。
    int32_t SendRawFrame(const std::shared_ptr<NetworkServiceImpl>& impl,
                         const uint8_t* txData,
                         uint32_t len,
                         int32_t& bytesSent);
    // 在接收锁下入队并记录计数。
    void EnqueueRxFrame(NetworkServiceImpl& impl, const uint8_t* data, uint32_t length);
    // 处理一次 USB 读取结果和协议帧。
    void ProcessRxRead(NetworkServiceImpl& impl, int32_t ret, int32_t received);

    int32_t GetSubscriptionDevice(const NetworkDdkDevice& dev, std::shared_ptr<NetworkServiceImpl>& impl);
    // 独立读取 USB 数据并拆出完整帧，避免应用回调拖住 USB 接收。
    void EcmRxReadLoop(NetworkServiceImpl& impl);
    static void OnEcmLinkState(void* context, const AdapterLinkStateInfo& state);
    // 查找包含正在回收实例的表项，供继续 Close 使用。
    std::shared_ptr<NetworkServiceImpl> FindDevice(uint64_t deviceId);
    // 查询可访问实例并校验实际 IPC 所有者。
    std::shared_ptr<NetworkServiceImpl> GetImpl(uint64_t deviceId);
    void RemoveDevice(uint64_t deviceId);
    // 按当前进度回收资源，保存剩余表项供后续 Close 继续处理。
    int32_t CloseOpenedDevice(const std::shared_ptr<NetworkServiceImpl>& impl);
    static void RecordError(const std::shared_ptr<NetworkServiceImpl>& impl, int32_t errorCode);
    static void RecordError(const std::shared_ptr<NetworkServiceImpl>& impl, int32_t errorCode, int32_t nativeError);
    static void RecordNotSupported(const std::shared_ptr<NetworkServiceImpl>& impl);
    uint32_t ProbeCapabilities(const std::shared_ptr<NetworkServiceImpl>& impl);
    static int32_t MapAdapterError(int32_t nativeError);

    void TxAggregationLoop(std::shared_ptr<NetworkServiceImpl> impl);
    void TxFlush(std::shared_ptr<NetworkServiceImpl> impl);

private:
    std::shared_ptr<NetworkOsAdapter> osAdapter_;
    // 保护设备表，设备独占覆盖整个 USB 逻辑设备。
    std::shared_mutex devMapMutex_;
    std::map<uint64_t, std::shared_ptr<NetworkServiceImpl>> devMap_;
};

extern "C" INetworkPeripheralDdk* NetworkDdkImplGetInstance(void);

} // 命名空间 V1_0
} // 命名空间 NetworkDdk
} // 命名空间 Usb
} // 命名空间 HDI
} // 命名空间 OHOS

#endif // NETWORK_DDK_SERVICE_H 头文件保护
