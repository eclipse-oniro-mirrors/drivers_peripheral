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
namespace {
int32_t RndisUsbError(int e)
{
    if (e == ETIMEDOUT) {
        return NETWORK_DDK_TIMEOUT;
    }
    if (e == ENODEV || e == ESHUTDOWN) {
        return NETWORK_DDK_DISCONNECTED;
    }
    return NETWORK_DDK_IO_ERROR;
}
int32_t RndisStatus(uint32_t status)
{
    if (!status) {
        return HDF_SUCCESS;
    }
    if (status == RNDIS_STATUS_NOT_SUPPORTED) {
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    if (status == RNDIS_STATUS_INVALID_DATA || status == RNDIS_STATUS_INVALID_LENGTH ||
        status == RNDIS_STATUS_INVALID_PARAMETER) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }
    return NETWORK_DDK_IO_ERROR;
}
}

// 所有异步完成都从同一 usbfs 文件读取，再按请求地址分发。
// 按发送期限发起取消，并计算下一次完成等待时间。
int LinuxNetworkOsAdapter::RndisState::CancelExpiredTransfers(const std::shared_ptr<DeviceCtx>& ctx)
{
    auto s = ctx->rndis;
    auto now = RndisState::Clock::now();
    int waitMs = -1;
    for (auto& entry : s->tx) {
        auto& tx = *entry.second;
        if (!tx.cancel && now >= tx.deadline) {
            tx.cancel = 2;
        }
        if (tx.cancel && !tx.cancelIssued) {
            if (ioctl(ctx->usbFd, USBDEVFS_DISCARDURB, &tx.urb) == 0 || errno == EINVAL) {
                tx.cancelIssued = true;
            } else {
                s->reclaimCode = RndisUsbError(errno);
                s->SetError(s->reclaimCode, errno, "RNDIS cancel transmit failed");
                s->changed.notify_all();
            }
        }
        if (!tx.cancel) {
            int ms = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(tx.deadline - now).count());
            waitMs = waitMs < 0 ? std::max(1, ms) : std::min(waitMs, std::max(1, ms));
        }
    }
    if ((s->closing || s->controlFailed) && s->notifyPending && !s->notifyCancelIssued) {
        if (ioctl(ctx->usbFd, USBDEVFS_DISCARDURB, &s->notify) == 0 || errno == EINVAL) {
            s->notifyCancelIssued = true;
        } else {
            s->reclaimCode = RndisUsbError(errno);
            s->SetError(s->reclaimCode, errno, "RNDIS cancel notification failed");
            s->changed.notify_all();
        }
    }
    return waitMs;
}

// 释放状态锁等待完成或唤醒，恢复锁后记录监听错误。
bool LinuxNetworkOsAdapter::RndisState::WaitForCompletions(const std::shared_ptr<DeviceCtx>& ctx,
                                                           std::unique_lock<std::mutex>& lock,
                                                           int waitMs)
{
    auto s = ctx->rndis;
    // 完成接口故障后由 Stop/Close 显式唤醒继续回收，避免错误忙循环。
    if (s->completionFailed && !s->reclaimActive) {
        lock.unlock();
        pollfd wake = {s->wakeFd, POLLIN, 0};
        (void)poll(&wake, 1, -1);
        uint64_t value;
        (void)::read(s->wakeFd, &value, sizeof(value));
        lock.lock();
        return false;
    } else {
        lock.unlock();
        pollfd fds[2] = {{ctx->usbFd, POLLOUT, 0}, {s->wakeFd, POLLIN, 0}};
        int ret = poll(fds, 2, waitMs);
        int native = errno;
        if (fds[1].revents & POLLIN) {
            uint64_t value;
            (void)::read(s->wakeFd, &value, sizeof(value));
        }
        lock.lock();
        if (ret < 0 && native != EINTR) {
            s->completionFailed = true;
            s->reclaimActive = false;
            s->reclaimCode = RndisUsbError(native);
            s->accepting = false;
            s->FailControl(RndisUsbError(native), native);
            return false;
        }
    }
    return true;
}

// 核对通知结果，重新提交接收并唤醒响应读取线程。
void LinuxNetworkOsAdapter::RndisState::CompleteNotification(const std::shared_ptr<DeviceCtx>& ctx, UsbdevfsUrb* urb)
{
    auto s = ctx->rndis;
    s->notifyPending = false;
    bool good =
        urb->status == 0 && urb->actual_length >= 0 && urb->actual_length <= static_cast<int>(s->notification.size());
    bool available = good && urb->actual_length >= 8 && RndisRead32(s->notification.data()) == 1 &&
                     RndisRead32(s->notification.data() + 4) == 0;
    if (!s->closing && !s->controlFailed) {
        if (!good) {
            s->FailControl(urb->status ? RndisUsbError(-urb->status) : NETWORK_DDK_PROTOCOL_ERROR,
                           urb->status < 0 ? -urb->status : 0);
        } else {
            // 先恢复接收，再唤醒独立响应线程处理 EP0 消息。
            s->notify.status = 0;
            s->notify.actual_length = 0;
            if (ioctl(ctx->usbFd, USBDEVFS_SUBMITURB, &s->notify) < 0) {
                s->FailControl(RndisUsbError(errno), errno);
            } else {
                s->notifyPending = true;
            }
            if (available && !s->controlFailed) {
                s->pendingResponse = true;
                s->changed.notify_all();
            }
        }
    }
}

// 交付发送完成结果，并在回调结束后释放发送名额。
void LinuxNetworkOsAdapter::RndisState::CompleteTransmit(const std::shared_ptr<DeviceCtx>& ctx,
                                                         UsbdevfsUrb* urb,
                                                         std::unique_lock<std::mutex>& lock)
{
    auto s = ctx->rndis;
    auto found = s->tx.find(urb);
    if (found == s->tx.end()) {
        s->completionFailed = true;
        s->accepting = false;
        s->FailControl(NETWORK_DDK_PROTOCOL_ERROR, 0);
        return;
    }
    auto tx = std::move(found->second);
    s->tx.erase(found);
    AdapterTxResult result;
    result.frameBytes = tx->frame;
    bool success = tx->urb.status == 0 && tx->urb.actual_length == static_cast<int>(tx->wire.size());
    if (!success) {
        result.stopCancelled = tx->cancel == 1 && (tx->urb.status == -ENOENT || tx->urb.status == -ECONNRESET);
        result.nativeError = tx->urb.status < 0 ? -tx->urb.status : 0;
        result.errorCode = tx->cancel == 2 && (tx->urb.status == -ENOENT || tx->urb.status == -ECONNRESET) ?
                               NETWORK_DDK_TIMEOUT :
                               (tx->urb.status ? RndisUsbError(result.nativeError) : NETWORK_DDK_IO_ERROR);
    }
    auto cb = s->txCallback;
    void* context = s->txContext;
    lock.unlock();
    if (cb) {
        cb(context, result);
    }
    tx.reset();
    lock.lock();
    --s->reserved;
    s->changed.notify_all();
}

// 统一取得 usbfs 完成结果并按请求地址分发。
void LinuxNetworkOsAdapter::RndisState::ReapCompletions(const std::shared_ptr<DeviceCtx>& ctx,
                                                        std::unique_lock<std::mutex>& lock)
{
    auto s = ctx->rndis;
    for (;;) {
        UsbdevfsUrb* urb = nullptr;
        if (ioctl(ctx->usbFd, USBDEVFS_REAPURBNDELAY, &urb) < 0) {
            int native = errno;
            if (native == EINTR) {
                continue;
            }
            if (native != EAGAIN) {
                s->completionFailed = true;
                s->reclaimActive = false;
                s->reclaimCode = RndisUsbError(native);
                s->accepting = false;
                s->FailControl(RndisUsbError(native), native);
            }
            break;
        }
        if (urb == &s->notify && s->notifyPending) {
            s->CompleteNotification(ctx, urb);
        } else {
            s->CompleteTransmit(ctx, urb, lock);
        }
    }
}

void LinuxNetworkOsAdapter::RndisCompletionLoop(std::shared_ptr<DeviceCtx> ctx)
{
    auto s = ctx->rndis;
    std::unique_lock<std::mutex> lock(s->mutex);
    for (;;) {
        int waitMs = s->CancelExpiredTransfers(ctx);
        if (s->closing && !s->notifyPending && !s->reserved) {
            break;
        }
        if (!s->WaitForCompletions(ctx, lock, waitMs)) {
            continue;
        }
        s->ReapCompletions(ctx, lock);
    }
    s->completionExit = true;
    s->changed.notify_all();
}

// 响应线程是 GET_ENCAPSULATED_RESPONSE 的唯一读取者。
// 解析设备媒体状态指示并发布连接快照。
void LinuxNetworkOsAdapter::RndisState::ProcessIndication(const std::shared_ptr<DeviceCtx>& ctx,
                                                          const uint8_t* bytes,
                                                          uint32_t size,
                                                          bool framed)
{
    auto s = ctx->rndis;
    if (framed && size >= RNDIS_INDICATE_HEADER_SIZE) {
        uint64_t offset =
            static_cast<uint64_t>(RndisRead32(bytes + RNDIS_INFO_LENGTH_OFFSET)) + RNDIS_COMMON_HEADER_SIZE;
        uint32_t length = RndisRead32(bytes + RNDIS_STATUS_OFFSET);
        if (!length || (offset >= RNDIS_INDICATE_HEADER_SIZE && offset <= size && length <= size - offset)) {
            uint32_t status = RndisRead32(bytes + RNDIS_REQUEST_ID_OFFSET);
            if (status == RNDIS_STATUS_MEDIA_CONNECTED) {
                s->Publish(DEVICE_LINK_CONNECTED, ADAPTER_MONITOR_RUNNING);
            }
            if (status == RNDIS_STATUS_MEDIA_DISCONNECTED) {
                s->Publish(DEVICE_LINK_DISCONNECTED, ADAPTER_MONITOR_RUNNING);
            }
        }
    }
}

// 按设备请求标识发送 KEEPALIVE 应答并记录失败详情。
void LinuxNetworkOsAdapter::RndisState::ReplyKeepalive(const std::shared_ptr<DeviceCtx>& ctx,
                                                       const uint8_t* bytes,
                                                       uint32_t size,
                                                       bool framed,
                                                       std::unique_lock<std::mutex>& lock)
{
    auto s = ctx->rndis;
    if (framed && size >= 12) {
        uint8_t reply[16] = {};
        RndisWrite32(reply, RNDIS_KEEPALIVE_CMPLT);
        RndisWrite32(reply + 4, 16);
        RndisWrite32(reply + 8, RndisRead32(bytes + RNDIS_REQUEST_ID_OFFSET));
        lock.unlock();
        UsbControlRequestData out = {0x21, 0, 0, ctx->controlInterface, sizeof(reply), DEFAULT_TIMEOUT_MS, reply};
        int sent;
        {
            std::lock_guard<std::timed_mutex> io(s->ioMutex);
            sent = ioctl(ctx->usbFd, USBDEVFS_CONTROL, &out);
        }
        lock.lock();
        if (sent != sizeof(reply)) {
            s->SetError(NETWORK_DDK_IO_ERROR, sent < 0 ? errno : 0, "RNDIS KEEPALIVE reply failed");
            HDF_LOGW("RNDIS KEEPALIVE reply failed");
        }
    }
}

// 匹配等待命令的类型及请求标识，保存完成结果。
void LinuxNetworkOsAdapter::RndisState::MatchResponse(
    const std::shared_ptr<DeviceCtx>& ctx, const uint8_t* bytes, int got, uint32_t type, uint32_t size, bool framed)
{
    auto s = ctx->rndis;
    auto waiter = s->waiter;
    if (!waiter || waiter->done || got < RNDIS_REQUEST_HEADER_SIZE || type != waiter->type ||
        RndisRead32(bytes + RNDIS_REQUEST_ID_OFFSET) != waiter->id) {
        HDF_LOGW("RNDIS ignored unmatched response type=%{public}08x", type);
        return;
    }
    uint32_t minimum = type == RNDIS_INITIALIZE_CMPLT ?
                           RNDIS_INITIALIZE_CMPLT_SIZE :
                           (type == RNDIS_QUERY_CMPLT ? RNDIS_QUERY_CMPLT_SIZE : RNDIS_STATUS_HEADER_SIZE);
    waiter->result = NETWORK_DDK_PROTOCOL_ERROR;
    if (framed && size >= minimum) {
        waiter->result = RndisStatus(RndisRead32(bytes + RNDIS_STATUS_OFFSET));
        try {
            waiter->response.assign(bytes, bytes + size);
        } catch (const std::bad_alloc&) {
            waiter->result = NETWORK_DDK_MEMORY_ERROR;
        }
    }
    waiter->done = true;
    s->changed.notify_all();
}

// 串行读取封装响应，并在原有锁顺序下记录传输错误。
int LinuxNetworkOsAdapter::RndisState::ReadResponse(const std::shared_ptr<DeviceCtx>& ctx,
                                                    uint8_t* bytes,
                                                    size_t capacity,
                                                    int& native,
                                                    std::unique_lock<std::mutex>& lock)
{
    auto s = ctx->rndis;
    lock.unlock();
    UsbControlRequestData ctrl = {
        0xa1, 1, 0, ctx->controlInterface, static_cast<uint16_t>(capacity), RNDIS_RESPONSE_TIMEOUT_MS, bytes};
    int got;
    {
        std::lock_guard<std::timed_mutex> io(s->ioMutex);
        lock.lock();
        bool readable = !s->controlFailed && !s->responseQuit;
        lock.unlock();
        got = readable ? ioctl(ctx->usbFd, USBDEVFS_CONTROL, &ctrl) : 0;
        native = got < 0 ? errno : 0;
        lock.lock();
        if (got < 0 && !s->controlFailed && !s->responseQuit) {
            s->FailControl(RndisUsbError(native), native);
        }
        lock.unlock();
    }
    lock.lock();
    return got;
}

void LinuxNetworkOsAdapter::RndisResponseLoop(std::shared_ptr<DeviceCtx> ctx)
{
    auto s = ctx->rndis;
    uint8_t bytes[RNDIS_RESPONSE_CAPACITY];
    std::unique_lock<std::mutex> lock(s->mutex);
    for (;;) {
        s->changed.wait(lock, [&] { return s->responseQuit || (!s->controlFailed && s->pendingResponse); });
        if (s->responseQuit) {
            return;
        }
        s->pendingResponse = false;
        for (;;) {
            int native;
            int got = s->ReadResponse(ctx, bytes, sizeof(bytes), native, lock);
            if (s->responseQuit) {
                return;
            }
            if (s->controlFailed) {
                break;
            }
            if (got < 0) {
                s->FailControl(RndisUsbError(native), native);
                break;
            }
            if (got == 1 && bytes[0] == 0) {
                break;
            }
            if (got < 8 || got > static_cast<int>(sizeof(bytes))) {
                HDF_LOGW("RNDIS response has invalid header size");
                continue;
            }
            uint32_t type = RndisRead32(bytes);
            uint32_t size = RndisRead32(bytes + RNDIS_MESSAGE_LENGTH_OFFSET);
            bool framed = size >= 8 && size <= static_cast<uint32_t>(got);
            if (type == RNDIS_MESSAGE_INDICATE) {
                s->ProcessIndication(ctx, bytes, size, framed);
                continue;
            }
            if (type == RNDIS_MESSAGE_KEEPALIVE) {
                s->ReplyKeepalive(ctx, bytes, size, framed, lock);
                continue;
            }
            s->MatchResponse(ctx, bytes, got, type, size, framed);
        }
    }
}

// 按设备容量确定完整帧上限、发送名额和打开结果。
int32_t LinuxNetworkOsAdapter::ConfigureRndisFrame(int32_t fd,
                                                   const std::shared_ptr<DeviceCtx>& ctx,
                                                   AdapterNetDeviceInfo* info)
{
    auto s = ctx->rndis;
    uint32_t maxWire = std::min(ctx->rndisMaxTransferSize, MAX_BUFFER_SIZE);
    if (maxWire <= RNDIS_PACKET_HEADER_SIZE + ETHERNET_HEADER_SIZE || !ctx->ecm.outMaxPacket) {
        return NETWORK_DDK_PROTOCOL_ERROR;
    }
    uint32_t frame = static_cast<uint32_t>(std::min<uint64_t>(
        static_cast<uint64_t>(ctx->rndisRawMtu) + ETHERNET_HEADER_SIZE, maxWire - RNDIS_PACKET_HEADER_SIZE));
    if ((frame + RNDIS_PACKET_HEADER_SIZE) % ctx->ecm.outMaxPacket == 0 &&
        frame + RNDIS_PACKET_HEADER_SIZE + 1 > maxWire) {
        --frame;
    }
    if (frame <= ETHERNET_HEADER_SIZE) {
        return NETWORK_DDK_PROTOCOL_ERROR;
    }
    ctx->rndisFrameSize = frame;
    uint32_t wire =
        frame + RNDIS_PACKET_HEADER_SIZE + ((frame + RNDIS_PACKET_HEADER_SIZE) % ctx->ecm.outMaxPacket == 0 ? 1 : 0);
    s->slots = ctx->usbSpeed < USB_HIGH_SPEED_MBPS ?
                   RNDIS_FULL_SPEED_TX_SLOTS :
                   std::max(1u,
                            (ctx->usbSpeed >= USB_SUPER_SPEED_MBPS ? RNDIS_SUPER_SPEED_TX_BUDGET :
                                                                     RNDIS_HIGH_SPEED_TX_BUDGET) /
                                wire);
    RndisDoQueryMediaStatus(fd);
    {
        std::lock_guard<std::mutex> lock(s->mutex);
        if (s->controlFailed) {
            return s->controlCode;
        }
    }
    std::copy_n(ctx->mac, 6, info->mac);
    info->maxFrameSize = frame;
    info->maxSegmentSize = frame - ETHERNET_HEADER_SIZE;
    info->notificationSupported = true;
    return HDF_SUCCESS;
}

// 查询本次会话的帧长、组播容量和工作地址。
int32_t LinuxNetworkOsAdapter::QueryRndisOpenParameters(int32_t fd,
                                                        const std::shared_ptr<DeviceCtx>& ctx,
                                                        AdapterNetDeviceInfo* info)
{
    int32_t result = InitRndis(fd);
    if (result != HDF_SUCCESS) {
        return result;
    }
    uint32_t mtu;
    result = RndisQuery(fd, RNDIS_OID_MAXIMUM_FRAME_SIZE, reinterpret_cast<uint8_t*>(&mtu), 4);
    if (result != HDF_SUCCESS) {
        return result;
    }
    ctx->rndisRawMtu = RndisRead32(reinterpret_cast<uint8_t*>(&mtu));
    uint32_t capacity;
    result = RndisQuery(fd, RNDIS_OID_MULTICAST_CAPACITY, reinterpret_cast<uint8_t*>(&capacity), 4);
    if (result != HDF_SUCCESS) {
        return result;
    }
    ctx->rndisMulticastCapacity = RndisRead32(reinterpret_cast<uint8_t*>(&capacity));
    result = RndisQuery(fd, RNDIS_OID_CURRENT_ADDRESS, ctx->mac, 6);
    if (result != HDF_SUCCESS) {
        return result;
    }
    return ConfigureRndisFrame(fd, ctx, info);
}

int32_t
LinuxNetworkOsAdapter::PrepareRndisOpen(int32_t fd, const std::shared_ptr<DeviceCtx>& ctx, AdapterNetDeviceInfo* info)
{
    int32_t result = DetachAndClaimInterface(ctx->usbFd, ctx->dataInterface, nullptr, 0);
    if (result != HDF_SUCCESS) {
        return result;
    }
    ctx->dataIfClaimed = true;
    UsbdevfsSetinterface alt = {ctx->dataInterface, ctx->ecm.dataAlt};
    if (ioctl(ctx->usbFd, USBDEVFS_SETINTERFACE, &alt) < 0) {
        return RndisUsbError(errno);
    }
    auto s = std::make_shared<RndisState>();
    ctx->rndis = s;
    ctx->rndisRxCapacity = ctx->usbSpeed >= USB_HIGH_SPEED_MBPS ? MAX_BUFFER_SIZE : RNDIS_FULL_SPEED_RX_CAPACITY;
    s->notification.resize(std::max<uint16_t>(8, ctx->ecm.notifyMaxPacket));
    s->notify.type = USBDEVFS_URB_TYPE_INTERRUPT;
    s->notify.endpoint = ctx->ecm.notifyEndpoint;
    s->notify.buffer = s->notification.data();
    s->notify.buffer_length = static_cast<int>(s->notification.size());
    s->wakeFd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (s->wakeFd < 0) {
        return RndisUsbError(errno);
    }
    // 工作线程先建立，首笔请求提交时已具备完整回收能力。
    s->completion = std::thread(RndisCompletionLoop, ctx);
    s->response = std::thread(RndisResponseLoop, ctx);
    {
        std::lock_guard<std::mutex> lock(s->mutex);
        if (ioctl(ctx->usbFd, USBDEVFS_SUBMITURB, &s->notify) < 0) {
            return RndisUsbError(errno);
        }
        s->notifyPending = true;
        s->Wake();
    }
    return QueryRndisOpenParameters(fd, ctx, info);
}

int32_t LinuxNetworkOsAdapter::InitRndis(int32_t fd)
{
    return RndisDoInitialize(fd);
}
int32_t LinuxNetworkOsAdapter::RndisDoInitialize(int32_t fd)
{
    auto ctx = GetCtx(fd);
    uint8_t request[RNDIS_INITIALIZE_SIZE] = {};
    RndisWrite32(request, RNDIS_MESSAGE_INITIALIZE);
    RndisWrite32(request + RNDIS_MESSAGE_LENGTH_OFFSET, RNDIS_INITIALIZE_SIZE);
    RndisWrite32(request + 12, 1);
    RndisWrite32(request + 20, ctx->rndisRxCapacity);
    uint8_t reply[RNDIS_RESPONSE_CAPACITY];
    int32_t size = 0;
    int32_t result = RndisCommand(fd, request, sizeof(request), RNDIS_INITIALIZE_CMPLT, reply, sizeof(reply), size);
    if (result != HDF_SUCCESS) {
        return result;
    }
    // 设备确认初始化后，即使后续字段不受支持，关闭仍执行 HALT。
    {
        std::lock_guard<std::mutex> lock(ctx->rndis->mutex);
        ctx->rndis->initialized = true;
    }
    if (RndisRead32(reply + RNDIS_INIT_MAJOR_VERSION_OFFSET) != 1 ||
        RndisRead32(reply + RNDIS_INIT_MINOR_VERSION_OFFSET) != 0 ||
        !(RndisRead32(reply + RNDIS_INIT_DEVICE_FLAGS_OFFSET) & 1) ||
        RndisRead32(reply + RNDIS_INIT_MEDIUM_OFFSET) != 0) {
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    if (!RndisRead32(reply + RNDIS_INIT_MAX_PACKETS_OFFSET) || !RndisRead32(reply + RNDIS_INIT_MAX_TRANSFER_OFFSET)) {
        return NETWORK_DDK_PROTOCOL_ERROR;
    }
    uint32_t afSize = RndisRead32(reply + RNDIS_INIT_AF_SIZE_OFFSET);
    uint64_t afOffset =
        static_cast<uint64_t>(RndisRead32(reply + RNDIS_INIT_AF_OFFSET_OFFSET)) + RNDIS_COMMON_HEADER_SIZE;
    if (afSize && (afOffset < RNDIS_INITIALIZE_CMPLT_SIZE || afOffset > static_cast<uint32_t>(size) ||
                   afSize > size - afOffset)) {
        return NETWORK_DDK_PROTOCOL_ERROR;
    }
    ctx->rndisMaxTransferSize = RndisRead32(reply + RNDIS_INIT_MAX_TRANSFER_OFFSET);
    return HDF_SUCCESS;
}
int32_t LinuxNetworkOsAdapter::RndisQuery(int32_t fd, uint32_t oid, uint8_t* value, uint32_t length)
{
    uint8_t request[RNDIS_QUERY_HEADER_SIZE] = {};
    RndisWrite32(request, RNDIS_MESSAGE_QUERY);
    RndisWrite32(request + RNDIS_MESSAGE_LENGTH_OFFSET, RNDIS_QUERY_HEADER_SIZE);
    RndisWrite32(request + RNDIS_OID_OFFSET, oid);
    uint8_t reply[RNDIS_RESPONSE_CAPACITY];
    int32_t size = 0;
    int32_t result = RndisCommand(fd, request, sizeof(request), RNDIS_QUERY_CMPLT, reply, sizeof(reply), size);
    if (result != HDF_SUCCESS) {
        return result;
    }
    uint64_t offset = static_cast<uint64_t>(RndisRead32(reply + RNDIS_INFO_OFFSET_OFFSET)) + RNDIS_COMMON_HEADER_SIZE;
    if (RndisRead32(reply + RNDIS_INFO_LENGTH_OFFSET) != length || offset < RNDIS_QUERY_CMPLT_SIZE ||
        offset > static_cast<uint32_t>(size) || length > size - offset) {
        return NETWORK_DDK_PROTOCOL_ERROR;
    }
    std::copy_n(reply + offset, length, value);
    return HDF_SUCCESS;
}
void LinuxNetworkOsAdapter::RndisDoQueryMediaStatus(int32_t fd)
{
    auto ctx = GetCtx(fd);
    uint64_t revision;
    {
        std::lock_guard<std::mutex> lock(ctx->rndis->mutex);
        revision = ctx->rndis->linkRevision;
    }
    uint8_t value[4];
    if (RndisQuery(fd, RNDIS_OID_MEDIA_STATUS, value, sizeof(value)) != HDF_SUCCESS) {
        return;
    }
    uint32_t media = RndisRead32(value);
    std::lock_guard<std::mutex> lock(ctx->rndis->mutex);
    if (revision == ctx->rndis->linkRevision && !ctx->rndis->controlFailed && media <= RNDIS_MEDIA_DISCONNECTED) {
        ctx->rndis->Publish(media == RNDIS_MEDIA_CONNECTED ? DEVICE_LINK_CONNECTED : DEVICE_LINK_DISCONNECTED,
                            ADAPTER_MONITOR_RUNNING);
    }
}

// 构造 RNDIS 数据封装及其持久异步发送缓冲。
std::unique_ptr<LinuxNetworkOsAdapter::RndisState::Tx> LinuxNetworkOsAdapter::RndisState::BuildTransmit(
    const std::shared_ptr<DeviceCtx>& ctx, const uint8_t* data, uint32_t length)
{
    auto tx = std::make_unique<RndisState::Tx>();
    uint32_t wire = RNDIS_PACKET_HEADER_SIZE + length;
    tx->wire.resize(wire + (wire % ctx->ecm.outMaxPacket == 0 ? 1 : 0));
    RndisWrite32(tx->wire.data(), RNDIS_MESSAGE_PACKET);
    RndisWrite32(tx->wire.data() + RNDIS_MESSAGE_LENGTH_OFFSET, wire);
    RndisWrite32(tx->wire.data() + RNDIS_REQUEST_ID_OFFSET, RNDIS_PACKET_DATA_OFFSET);
    RndisWrite32(tx->wire.data() + 12, length);
    std::copy_n(data, length, tx->wire.data() + RNDIS_PACKET_HEADER_SIZE);
    tx->frame = length;
    tx->urb.type = USBDEVFS_URB_TYPE_BULK;
    tx->urb.endpoint = ctx->epOut;
    tx->urb.buffer = tx->wire.data();
    tx->urb.buffer_length = static_cast<int>(tx->wire.size());
    return tx;
}

// 在状态锁内检查发送条件并占用发送名额。
int32_t LinuxNetworkOsAdapter::RndisState::ReserveTransmit(bool started)
{
    if (completionFailed) {
        return NETWORK_DDK_IO_ERROR;
    }
    if (!started || !accepting || stopping || closing) {
        return NETWORK_DDK_DEVICE_CLOSED;
    }
    if (reserved >= slots) {
        return NETWORK_DDK_DEVICE_BUSY;
    }
    ++reserved;
    return HDF_SUCCESS;
}

// 建立发送资源，分配失败时归还已占用的名额。
int32_t LinuxNetworkOsAdapter::RndisState::AllocateTransmit(const std::shared_ptr<DeviceCtx>& ctx,
                                                            const uint8_t* data,
                                                            uint32_t length,
                                                            std::unique_ptr<Tx>& tx,
                                                            std::unique_lock<std::mutex>& lock)
{
    auto s = ctx->rndis;
    try {
        tx = s->BuildTransmit(ctx, data, length);
    } catch (const std::bad_alloc&) {
        lock.lock();
        --s->reserved;
        s->changed.notify_all();
        return NETWORK_DDK_MEMORY_ERROR;
    }
    return HDF_SUCCESS;
}

int32_t LinuxNetworkOsAdapter::SubmitRndisFrame(int32_t fd, const uint8_t* data, uint32_t length, int32_t& native)
{
    native = 0;
    auto ctx = GetCtx(fd);
    if (!ctx || !ctx->rndis) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    if (!data || length < ETHERNET_HEADER_SIZE || length > ctx->rndisFrameSize) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }
    auto s = ctx->rndis;
    std::unique_lock<std::mutex> lock(s->mutex);
    int32_t reserved = s->ReserveTransmit(ctx->started);
    if (reserved != HDF_SUCCESS) {
        return reserved;
    }
    lock.unlock();
    std::unique_ptr<RndisState::Tx> tx;
    int32_t allocated = s->AllocateTransmit(ctx, data, length, tx, lock);
    if (allocated != HDF_SUCCESS) {
        return allocated;
    }
    lock.lock();
    if (!s->accepting || s->stopping || s->closing || s->completionFailed) {
        --s->reserved;
        s->changed.notify_all();
        return NETWORK_DDK_DEVICE_CLOSED;
    }
    UsbdevfsUrb* urb = &tx->urb;
    tx->deadline = RndisState::Clock::now() + std::chrono::seconds(RNDIS_TRANSFER_TIMEOUT_SECONDS);
    try {
        s->tx.emplace(urb, std::move(tx));
    } catch (const std::bad_alloc&) {
        --s->reserved;
        s->changed.notify_all();
        return NETWORK_DDK_MEMORY_ERROR;
    }
    if (ioctl(ctx->usbFd, USBDEVFS_SUBMITURB, urb) < 0) {
        native = errno;
        s->tx.erase(urb);
        --s->reserved;
        s->changed.notify_all();
        return RndisUsbError(native);
    }
    s->Wake();
    return HDF_SUCCESS;
}
int32_t LinuxNetworkOsAdapter::SetRndisTxCallback(int32_t fd, AdapterTxCallback cb, void* context)
{
    auto ctx = GetCtx(fd);
    if (!ctx || !ctx->rndis) {
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    std::lock_guard<std::mutex> lock(ctx->rndis->mutex);
    ctx->rndis->txCallback = cb;
    ctx->rndis->txContext = context;
    return HDF_SUCCESS;
}
bool LinuxNetworkOsAdapter::GetErrorDetail(int32_t fd, AdapterErrorDetail& detail)
{
    auto ctx = GetCtx(fd);
    if (!ctx || !ctx->rndis) {
        return false;
    }
    std::lock_guard<std::mutex> lock(ctx->rndis->mutex);
    detail = ctx->rndis->error;
    return detail.errorCode != 0;
}

// Stop 等待最终完成；Close 在此基础上结束协议并回收通知和线程。
// 在原有预算内尝试结束会话，保留 HALT 的诊断结果。
void LinuxNetworkOsAdapter::RndisState::SendHalt(const std::shared_ptr<DeviceCtx>& ctx, bool halt)
{
    auto s = ctx->rndis;
    if (halt) {
        uint8_t request[RNDIS_REQUEST_HEADER_SIZE] = {};
        RndisWrite32(request, RNDIS_MESSAGE_HALT);
        RndisWrite32(request + 4, sizeof(request));
        UsbControlRequestData ctrl = {0x21, 0, 0, ctx->controlInterface, sizeof(request), DEFAULT_TIMEOUT_MS, request};
        std::unique_lock<std::timed_mutex> io(s->ioMutex, std::defer_lock);
        auto deadline = RndisState::Clock::now() + std::chrono::seconds(RNDIS_COMMAND_TIMEOUT_SECONDS);
        int sent = -1;
        int native = ETIMEDOUT;
        if (io.try_lock_until(deadline)) {
            sent = ioctl(ctx->usbFd, USBDEVFS_CONTROL, &ctrl);
            native = sent < 0 ? errno : 0;
        }
        if (sent != sizeof(request)) {
            HDF_LOGW(
                "RNDIS HALT failed: bus=%{public}u dev=%{public}u ctrl=%{public}u bytes=%{public}d errno=%{public}d",
                ctx->busNum,
                ctx->devAddr,
                ctx->controlInterface,
                sent,
                native);
        }
    }
}

// 结束响应与完成线程，并在请求回收后释放会话。
int32_t LinuxNetworkOsAdapter::RndisState::CloseSession(const std::shared_ptr<DeviceCtx>& ctx,
                                                        std::unique_lock<std::mutex>& lock)
{
    auto s = ctx->rndis;
    bool halt = s->initialized && !s->haltAttempted;
    s->haltAttempted = true;
    s->halting = true;
    lock.unlock();
    s->SendHalt(ctx, halt);
    lock.lock();
    s->closing = true;
    s->halting = false;
    s->responseQuit = true;
    s->Wake();
    // 线程尚未创建时，没有待回收的异步请求。
    if (!s->completion.joinable()) {
        s->completionExit = !s->notifyPending;
    }
    if (!s->changed.wait_for(lock, std::chrono::seconds(RNDIS_CLOSE_TIMEOUT_SECONDS), [&] {
            return s->completionExit || s->reclaimCode != 0;
        })) {
        return NETWORK_DDK_TIMEOUT;
    }
    if (!s->completionExit) {
        return s->reclaimCode;
    }
    lock.unlock();
    if (s->response.joinable()) {
        s->response.join();
    }
    if (s->completion.joinable()) {
        s->completion.join();
    }
    if (s->wakeFd >= 0) {
        ::close(s->wakeFd);
        s->wakeFd = -1;
    }
    ctx->rndis.reset();
    return HDF_SUCCESS;
}

int32_t LinuxNetworkOsAdapter::StopRndis(const std::shared_ptr<DeviceCtx>& ctx, bool closing)
{
    auto s = ctx->rndis;
    if (!s) {
        return HDF_SUCCESS;
    }
    std::unique_lock<std::mutex> lock(s->mutex);
    s->accepting = false;
    s->stopping = true;
    s->reclaimCode = 0;
    s->reclaimActive = true;
    for (auto& entry : s->tx) {
        if (!entry.second->cancel) {
            entry.second->cancel = 1;
        }
    }
    s->Wake();
    if (!s->changed.wait_for(lock, std::chrono::seconds(RNDIS_TRANSFER_TIMEOUT_SECONDS), [&] {
            return s->reserved == 0 || s->reclaimCode != 0;
        })) {
        return NETWORK_DDK_TIMEOUT;
    }
    if (s->reserved) {
        return s->reclaimCode;
    }
    s->stopping = false;
    if (!closing) {
        s->reclaimActive = false;
        return HDF_SUCCESS;
    }
    return s->CloseSession(ctx, lock);
}


// 记录命令、OID 和设备状态对应的错误详情。
void LinuxNetworkOsAdapter::RndisState::RecordCommandError(const std::shared_ptr<DeviceCtx>& ctx,
                                                           const uint8_t* cmdBuf,
                                                           uint32_t cmdLen,
                                                           const std::shared_ptr<Waiter>& waiter,
                                                           int32_t result,
                                                           int native)
{
    auto s = ctx->rndis;
    if (result != HDF_SUCCESS) {
        char description[128];
        uint32_t oid = cmdLen >= 16 && (RndisRead32(cmdBuf) == 4 || RndisRead32(cmdBuf) == 5) ?
                           RndisRead32(cmdBuf + RNDIS_OID_OFFSET) :
                           0;
        uint32_t status = waiter->response.size() >= 16 ? RndisRead32(waiter->response.data() + 12) : 0;
        snprintf(
            description,
            sizeof(description),
            "RNDIS command=0x%08x OID=0x%08x status=0x%08x (%s)",
            RndisRead32(cmdBuf),
            oid,
            status,
            status == 0 ?
                "no device rejection" :
                (status == RNDIS_STATUS_NOT_SUPPORTED ?
                     "not supported" :
                     (status == RNDIS_STATUS_INVALID_LENGTH ?
                          "invalid length" :
                          (status == RNDIS_STATUS_INVALID_DATA ?
                               "invalid data" :
                               (status == RNDIS_STATUS_INVALID_PARAMETER ? "invalid parameter" : "device failure")))));
        s->SetError(result, native, description);
        HDF_LOGE("%{public}s ret=%{public}d errno=%{public}d", description, result, native);
    }
}

// 在统一截止时间内发送命令，保留状态变化的立即返回路径。
int32_t LinuxNetworkOsAdapter::RndisState::SendCommand(const std::shared_ptr<DeviceCtx>& ctx,
                                                       uint8_t* cmdBuf,
                                                       uint32_t cmdLen,
                                                       Clock::time_point deadline,
                                                       int& native,
                                                       bool& aborted)
{
    auto s = ctx->rndis;
    int32_t result = NETWORK_DDK_TIMEOUT;
    std::unique_lock<std::timed_mutex> io(s->ioMutex, std::defer_lock);
    if (io.try_lock_until(deadline)) {
        {
            std::lock_guard<std::mutex> state(s->mutex);
            if (s->controlFailed || s->closing || s->halting) {
                s->waiter.reset();
                aborted = true;
                if (s->controlFailed) {
                    s->SetError(s->controlCode, s->controlNative, "RNDIS control listener unavailable");
                    return s->controlCode;
                }
                return NETWORK_DDK_DEVICE_CLOSED;
            }
        }
        auto remaining =
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - RndisState::Clock::now()).count();
        if (remaining > 0) {
            UsbControlRequestData ctrl = {0x21,
                                          0,
                                          0,
                                          ctx->controlInterface,
                                          static_cast<uint16_t>(cmdLen),
                                          static_cast<unsigned>(remaining),
                                          cmdBuf};
            int sent = ioctl(ctx->usbFd, USBDEVFS_CONTROL, &ctrl);
            native = sent < 0 ? errno : 0;
            result = sent < 0 ? RndisUsbError(native) :
                                (sent == static_cast<int>(cmdLen) ? HDF_SUCCESS : NETWORK_DDK_IO_ERROR);
        }
        io.unlock();
    }
    return result;
}

// 建立等待项并分配与响应匹配的请求标识。
int32_t LinuxNetworkOsAdapter::RndisState::PrepareCommand(const std::shared_ptr<DeviceCtx>& ctx,
                                                          uint8_t* cmdBuf,
                                                          uint32_t expectedCmplt,
                                                          std::shared_ptr<Waiter>& waiter)
{
    auto s = ctx->rndis;
    try {
        waiter = std::make_shared<RndisState::Waiter>();
    } catch (const std::bad_alloc&) {
        return NETWORK_DDK_MEMORY_ERROR;
    }
    {
        std::lock_guard<std::mutex> lock(s->mutex);
        if (s->controlFailed) {
            s->SetError(s->controlCode, s->controlNative, "RNDIS control listener unavailable");
            return s->controlCode;
        }
        if (s->closing || s->halting) {
            return NETWORK_DDK_DEVICE_CLOSED;
        }
        if (++ctx->rndisXid == 0) {
            ++ctx->rndisXid;
        }
        waiter->id = ctx->rndisXid;
        waiter->type = expectedCmplt;
        RndisWrite32(cmdBuf + RNDIS_REQUEST_ID_OFFSET, waiter->id);
        s->waiter = waiter;
    }
    return HDF_SUCCESS;
}

// 等待已匹配的完成结果，并核对输出容量及记录错误。
int32_t LinuxNetworkOsAdapter::RndisState::FinishCommand(const std::shared_ptr<DeviceCtx>& ctx,
                                                         const std::shared_ptr<Waiter>& waiter,
                                                         Clock::time_point deadline,
                                                         int32_t result,
                                                         int native,
                                                         const uint8_t* cmdBuf,
                                                         uint32_t cmdLen,
                                                         uint8_t* rspBuf,
                                                         uint32_t rspBufSize,
                                                         int32_t& rspLen)
{
    auto s = ctx->rndis;
    std::unique_lock<std::mutex> lock(s->mutex);
    if (result == HDF_SUCCESS) {
        if (!s->changed.wait_until(lock, deadline, [&] { return waiter->done; })) {
            result = NETWORK_DDK_TIMEOUT;
        } else {
            result = waiter->result;
            native = waiter->nativeError;
        }
    }
    s->waiter.reset();
    if (result == HDF_SUCCESS) {
        if (waiter->response.size() > rspBufSize) {
            result = NETWORK_DDK_PROTOCOL_ERROR;
        } else {
            rspLen = static_cast<int32_t>(waiter->response.size());
            std::copy(waiter->response.begin(), waiter->response.end(), rspBuf);
        }
    }
    s->RecordCommandError(ctx, cmdBuf, cmdLen, waiter, result, native);
    return result;
}

int32_t LinuxNetworkOsAdapter::RndisCommand(int32_t netFd,
                                            uint8_t* cmdBuf,
                                            uint32_t cmdLen,
                                            uint32_t expectedCmplt,
                                            uint8_t* rspBuf,
                                            uint32_t rspBufSize,
                                            int32_t& rspLen)
{
    rspLen = 0;
    auto ctx = GetCtx(netFd);
    if (!ctx || !ctx->rndis) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    if (!cmdBuf || cmdLen < 12 || !rspBuf) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }
    auto s = ctx->rndis;
    std::unique_lock<std::timed_mutex> serial(s->commandMutex);
    auto deadline = RndisState::Clock::now() + std::chrono::seconds(RNDIS_COMMAND_TIMEOUT_SECONDS);
    std::shared_ptr<RndisState::Waiter> waiter;
    int32_t prepared = s->PrepareCommand(ctx, cmdBuf, expectedCmplt, waiter);
    if (prepared != HDF_SUCCESS) {
        return prepared;
    }
    int native = 0;
    bool aborted = false;
    int32_t result = s->SendCommand(ctx, cmdBuf, cmdLen, deadline, native, aborted);
    if (aborted) {
        return result;
    }
    return s->FinishCommand(ctx, waiter, deadline, result, native, cmdBuf, cmdLen, rspBuf, rspBufSize, rspLen);
}

}
}
}
}
}
