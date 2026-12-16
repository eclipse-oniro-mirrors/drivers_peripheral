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


#ifndef NETWORK_LINUX_ADAPTER_STATE_H
#define NETWORK_LINUX_ADAPTER_STATE_H
#include "network_linux_adapter_internal.h"
namespace OHOS {
namespace HDI {
namespace Usb {
namespace NetworkDdk {
namespace V1_0 {
// 组合 NCM 控制请求和本次阶段诊断，精确核对设备实际传输长度。
struct LinuxNetworkOsAdapter::NcmIo {
    LinuxNetworkOsAdapter& adapter;
    int32_t netFd;
    const std::shared_ptr<DeviceCtx>& ctx;
    AdapterMacResult* diagnostic = nullptr;

    int32_t Transfer(uint8_t direction, uint8_t request, uint16_t value, uint8_t* data, uint32_t length)
    {
        int32_t transferred = 0;
        int32_t code = adapter.ControlTransfer(netFd,
                                               direction,
                                               request,
                                               value,
                                               ctx->controlInterface,
                                               data,
                                               length,
                                               transferred,
                                               DEFAULT_TIMEOUT_MS,
                                               diagnostic ? &diagnostic->nativeError : nullptr);
        return code != HDF_SUCCESS ?
                   code :
                   (transferred == static_cast<int32_t>(length) ? HDF_SUCCESS : NETWORK_DDK_PROTOCOL_ERROR);
    }
    int32_t Query(uint8_t request, void* data, uint32_t length)
    {
        return Transfer(0xa1, request, 0, static_cast<uint8_t*>(data), length);
    }
    int32_t Set(uint8_t request, uint16_t value, uint8_t* data, uint32_t length)
    {
        return Transfer(0x21, request, value, data, length);
    }
    int32_t Command(uint8_t direction, uint8_t request, uint8_t* data, uint32_t length, const char* stage)
    {
        diagnostic->stage = stage;
        return Transfer(direction, request, 0, data, length);
    }
    int32_t SelectAlt(uint8_t setting, const char* stage)
    {
        diagnostic->stage = stage;
        UsbdevfsSetinterface alt{ctx->dataInterface, setting};
        if (ioctl(ctx->usbFd, USBDEVFS_SETINTERFACE, &alt) < 0) {
            diagnostic->nativeError = errno;
            return MapUsbFailure(diagnostic->nativeError);
        }
        diagnostic->nativeError = 0;
        return HDF_SUCCESS;
    }
};

struct LinuxNetworkOsAdapter::RndisState {
    using Clock = std::chrono::steady_clock;
    struct Waiter {
        uint32_t id = 0;
        uint32_t type = 0;
        bool done = false;
        int32_t result = HDF_SUCCESS;
        int32_t nativeError = 0;
        std::vector<uint8_t> response;
    };
    struct Tx {
        UsbdevfsUrb urb = {};
        std::vector<uint8_t> wire;
        uint32_t frame = 0;
        Clock::time_point deadline;
        // 0 为正常传输，1 为停止取消，2 为超时取消。
        int cancel = 0;
        bool cancelIssued = false;
    };
    std::mutex mutex;
    std::timed_mutex commandMutex;
    std::timed_mutex ioMutex;
    std::condition_variable changed;
    std::thread completion;
    std::thread response;
    int wakeFd = -1;
    std::vector<uint8_t> notification;
    UsbdevfsUrb notify = {};
    bool notifyPending = false;
    bool notifyCancelIssued = false;
    bool pendingResponse = false;
    bool responseQuit = false;
    bool closing = false;
    bool halting = false;
    int32_t reclaimCode = 0;
    bool accepting = false;
    bool stopping = false;
    bool controlFailed = false;
    int32_t controlCode = NETWORK_DDK_IO_ERROR;
    int32_t controlNative = 0;
    bool completionFailed = false;
    bool reclaimActive = false;
    bool initialized = false;
    bool haltAttempted = false;
    bool completionExit = false;
    uint32_t slots = 1;
    uint32_t reserved = 0;
    uint64_t linkRevision = 0;
    std::map<UsbdevfsUrb*, std::unique_ptr<Tx>> tx;
    std::shared_ptr<Waiter> waiter;
    AdapterLinkStateInfo snapshot;
    EcmLinkCallback linkCallback = nullptr;
    void* linkContext = nullptr;
    AdapterTxCallback txCallback = nullptr;
    void* txContext = nullptr;
    AdapterErrorDetail error;

    int CancelExpiredTransfers(const std::shared_ptr<DeviceCtx>& ctx);
    bool WaitForCompletions(const std::shared_ptr<DeviceCtx>& ctx, std::unique_lock<std::mutex>& lock, int waitMs);
    void CompleteNotification(const std::shared_ptr<DeviceCtx>& ctx, UsbdevfsUrb* urb);
    void CompleteTransmit(const std::shared_ptr<DeviceCtx>& ctx, UsbdevfsUrb* urb, std::unique_lock<std::mutex>& lock);
    void ReapCompletions(const std::shared_ptr<DeviceCtx>& ctx, std::unique_lock<std::mutex>& lock);
    void ProcessIndication(const std::shared_ptr<DeviceCtx>& ctx, const uint8_t* bytes, uint32_t size, bool framed);
    void ReplyKeepalive(const std::shared_ptr<DeviceCtx>& ctx,
                        const uint8_t* bytes,
                        uint32_t size,
                        bool framed,
                        std::unique_lock<std::mutex>& lock);
    void MatchResponse(const std::shared_ptr<DeviceCtx>& ctx,
                       const uint8_t* bytes,
                       int got,
                       uint32_t type,
                       uint32_t size,
                       bool framed);
    int ReadResponse(const std::shared_ptr<DeviceCtx>& ctx,
                     uint8_t* bytes,
                     size_t capacity,
                     int& native,
                     std::unique_lock<std::mutex>& lock);
    std::unique_ptr<Tx> BuildTransmit(const std::shared_ptr<DeviceCtx>& ctx, const uint8_t* data, uint32_t length);
    void SendHalt(const std::shared_ptr<DeviceCtx>& ctx, bool halt);
    int32_t CloseSession(const std::shared_ptr<DeviceCtx>& ctx, std::unique_lock<std::mutex>& lock);
    void RecordCommandError(const std::shared_ptr<DeviceCtx>& ctx,
                            const uint8_t* cmdBuf,
                            uint32_t cmdLen,
                            const std::shared_ptr<Waiter>& waiter,
                            int32_t result,
                            int native);
    int32_t SendCommand(const std::shared_ptr<DeviceCtx>& ctx,
                        uint8_t* cmdBuf,
                        uint32_t cmdLen,
                        Clock::time_point deadline,
                        int& native,
                        bool& aborted);
    int32_t PrepareCommand(const std::shared_ptr<DeviceCtx>& ctx,
                           uint8_t* cmdBuf,
                           uint32_t expectedCmplt,
                           std::shared_ptr<Waiter>& waiter);
    int32_t ReserveTransmit(bool started);
    int32_t AllocateTransmit(const std::shared_ptr<DeviceCtx>& ctx,
                             const uint8_t* data,
                             uint32_t length,
                             std::unique_ptr<Tx>& tx,
                             std::unique_lock<std::mutex>& lock);
    int32_t FinishCommand(const std::shared_ptr<DeviceCtx>& ctx,
                          const std::shared_ptr<Waiter>& waiter,
                          Clock::time_point deadline,
                          int32_t result,
                          int native,
                          const uint8_t* cmdBuf,
                          uint32_t cmdLen,
                          uint8_t* rspBuf,
                          uint32_t rspBufSize,
                          int32_t& rspLen);
    void SetError(int32_t code, int32_t native, const char* text)
    {
        error.errorCode = code;
        error.nativeError = native;
        try {
            error.description = text;
        } catch (const std::bad_alloc&) {
            error.description.clear();
        }
        error.occurrence = static_cast<uint64_t>(Clock::now().time_since_epoch().count());
    }
    void Wake()
    {
        uint64_t one = 1;
        if (wakeFd >= 0) {
            (void)::write(wakeFd, &one, sizeof(one));
        }
        changed.notify_all();
    }
    // 调用方持有状态锁，服务内部回调只交付快照。
    void Publish(uint32_t link, uint32_t monitor)
    {
        if (snapshot.linkState == link && snapshot.monitorState == monitor) {
            return;
        }
        snapshot = {link, monitor};
        ++linkRevision;
        if (linkCallback) {
            linkCallback(linkContext, snapshot);
        }
    }
    void FailControl(int32_t code, int32_t native)
    {
        controlFailed = true;
        controlCode = code;
        controlNative = native;
        SetError(code, native, "RNDIS control listener failed");
        Publish(ADAPTER_LINK_UNKNOWN, DEVICE_MONITOR_FAILED);
        if (waiter && !waiter->done) {
            waiter->result = code;
            waiter->nativeError = native;
            waiter->done = true;
        }
        if (!completionFailed) {
            Wake();
        } else {
            changed.notify_all();
        }
    }
};

// 每设备独立的异步通知状态，资源在最终完成回收后才可释放。
struct LinuxNetworkOsAdapter::EcmNotificationState {
    std::mutex mutex;
    std::condition_variable closed;
    std::thread worker;
    // 异步 USB 请求的写入缓冲，存续至请求完成归还。
    std::vector<uint8_t> receive;
    // 保存上一次完成的数据，允许接收缓冲重新提交后再解析。
    std::vector<uint8_t> staging;
    // 异步请求存储，提交后须等 usbfs 完成归还。
    std::unique_ptr<UsbdevfsUrb> request;
    EcmNotificationParser parser;
    AdapterLinkStateInfo snapshot;
    EcmLinkCallback callback = nullptr;
    void* callbackCtx = nullptr;
    // 唤醒 select，使工作线程及时处理关闭请求。
    int wakeFd = -1;
    // 内核持有请求时为真，取得完成结果后清除。
    bool pending = false;
    // 关闭阶段标志，用于协调请求回收和线程退出。
    bool closing = false;
    // 本次显式 Close 要求工作线程执行剩余回收。
    bool closeRequested = false;
    // 本次关闭尝试已有结果，与最终资源是否回收成功分别表达。
    bool closeDone = false;
    // 工作线程已完成最终退出，可由关闭线程 join。
    bool exited = false;
    // 本次回收尝试的实际结果，失败时保留上下文。
    int32_t closeResult = HDF_SUCCESS;

    ~EcmNotificationState()
    {
        if (wakeFd >= 0) {
            ::close(wakeFd);
        }
    }

    // 在调用方持有通知锁时，更新快照并交给内部服务回调。
    void Publish(uint32_t connection, uint32_t monitor)
    {
        if (snapshot.linkState == connection && snapshot.monitorState == monitor) {
            return;
        }
        snapshot.linkState = connection;
        snapshot.monitorState = monitor;
        if (callback != nullptr && !closing) {
            callback(callbackCtx, snapshot);
        }
    }
};


}
}
}
}
}

#endif
