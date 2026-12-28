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
// 按语言描述符读取设备 MAC 字符串，保存原始地址。
int32_t LinuxNetworkOsAdapter::ReadEcmAddress(const std::shared_ptr<DeviceCtx>& ctx)
{
    uint8_t stringData[255] = {};
    UsbControlRequestData request{};
    request.requestType = 0x80;
    request.requestCmd = 6;
    request.value = 0x0300;
    request.length = sizeof(stringData);
    request.data = stringData;
    request.timeout = DEFAULT_TIMEOUT_MS;
    int count = ioctl(ctx->usbFd, USBDEVFS_CONTROL, &request);
    if (count < 0) {
        return MapUsbFailure(errno);
    }
    if (count < 4 || stringData[1] != 3 || stringData[0] < 4 || stringData[0] > count || (stringData[0] & 1)) {
        return NETWORK_DDK_PROTOCOL_ERROR;
    }
    request.index = static_cast<uint16_t>(stringData[2] | (stringData[3] << 8));
    request.value = static_cast<uint16_t>(0x0300 | ctx->ecm.macStringIndex);
    count = ioctl(ctx->usbFd, USBDEVFS_CONTROL, &request);
    if (count < 0) {
        return MapUsbFailure(errno);
    }
    if (!DecodeEcmMacString(stringData, static_cast<size_t>(count), ctx->mac)) {
        return NETWORK_DDK_PROTOCOL_ERROR;
    }
    std::copy_n(ctx->mac, 6, ctx->descriptorMac);
    return HDF_SUCCESS;
}

int32_t
LinuxNetworkOsAdapter::PrepareEcmOpen(int32_t netFd, const std::shared_ptr<DeviceCtx>& ctx, AdapterNetDeviceInfo* info)
{
    if (ctx->dataInterface != ctx->controlInterface) {
        char driver[256] = {};
        int32_t ret = DetachAndClaimInterface(ctx->usbFd, ctx->dataInterface, driver, sizeof(driver));
        if (ret != HDF_SUCCESS) {
            return ret;
        }
        ctx->dataIfClaimed = true;
    }
    const bool ncm = ctx->protocol == NET_PROTO_CDC_NCM;
    UsbdevfsSetinterface alt{ctx->dataInterface, ncm ? 0u : ctx->ecm.dataAlt};
    if (ioctl(ctx->usbFd, USBDEVFS_SETINTERFACE, &alt) < 0) {
        return MapUsbFailure(errno);
    }
    if (ncm) {
        int32_t ret = StartEcmNotification(ctx);
        if (ret != HDF_SUCCESS) {
            return ret;
        }
    }

    int32_t addressResult = ReadEcmAddress(ctx);
    if (addressResult != HDF_SUCCESS) {
        return addressResult;
    }
    if (ncm) {
        HDF_LOGI("NCM MAC bus=%{public}u dev=%{public}u ctrl=%{public}u stage=descriptor "
                 "mac=%{public}02X:%{public}02X:%{public}02X:%{public}02X:%{public}02X:%{public}02X",
                 ctx->busNum, ctx->devAddr, ctx->controlInterface,
                 ctx->descriptorMac[0], ctx->descriptorMac[1], ctx->descriptorMac[2],
                 ctx->descriptorMac[3], ctx->descriptorMac[4], ctx->descriptorMac[5]);
        int32_t ret = InitCdcNcm(netFd);
        if (ret != HDF_SUCCESS) {
            return ret;
        }
        alt.altsetting = ctx->ecm.dataAlt;
        if (ioctl(ctx->usbFd, USBDEVFS_SETINTERFACE, &alt) < 0) {
            return MapUsbFailure(errno);
        }
        info->maxFrameSize = ctx->ecm.maxFrameSize;
        info->maxSegmentSize = info->maxFrameSize - ETHERNET_HEADER_SIZE;
        info->ncm = ctx->ncm;
    }
    std::copy_n(ctx->mac, 6, info->mac);
    if (ncm) {
        HDF_LOGI("NCM MAC bus=%{public}u dev=%{public}u ctrl=%{public}u stage=open_result "
                 "mac=%{public}02X:%{public}02X:%{public}02X:%{public}02X:%{public}02X:%{public}02X",
                 ctx->busNum, ctx->devAddr, ctx->controlInterface,
                 info->mac[0], info->mac[1], info->mac[2], info->mac[3], info->mac[4], info->mac[5]);
    }
    return ncm ? HDF_SUCCESS : StartEcmNotification(ctx);
}

int32_t LinuxNetworkOsAdapter::StartEcmNotification(const std::shared_ptr<DeviceCtx>& ctx)
{
    if (!ctx->ecm.notifyEndpoint) {
        return HDF_SUCCESS;
    }
    auto state = std::make_shared<EcmNotificationState>();
    state->receive.resize(ctx->ecm.notifyMaxPacket);
    state->staging.resize(ctx->ecm.notifyMaxPacket);
    state->request.reset(new UsbdevfsUrb{});
    state->request->type = USBDEVFS_URB_TYPE_INTERRUPT;
    state->request->endpoint = ctx->ecm.notifyEndpoint;
    state->request->buffer = state->receive.data();
    state->request->buffer_length = static_cast<int>(state->receive.size());
    state->wakeFd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (state->wakeFd < 0) {
        return NETWORK_DDK_IO_ERROR;
    }
    ctx->notification = state;
    std::unique_lock<std::mutex> lock(state->mutex);
    try {
        // Open 持有通知锁，直到首笔提交结果被记录。
        state->worker = std::thread(&LinuxNetworkOsAdapter::EcmNotificationLoop, ctx);
    } catch (const std::exception&) {
        ctx->notification.reset();
        return NETWORK_DDK_MEMORY_ERROR;
    }
    if (ioctl(ctx->usbFd, USBDEVFS_SUBMITURB, state->request.get()) < 0) {
        int savedError = errno;
        state->closing = true;
        state->closeRequested = true;
        lock.unlock();
        uint64_t value = 1;
        (void)write(state->wakeFd, &value, sizeof(value));
        state->worker.join();
        ctx->notification.reset();
        return MapUsbFailure(savedError);
    }
    state->pending = true;
    HDF_LOGI("ECM notify armed: bus=%{public}u dev=%{public}u vid=%{public}04x pid=%{public}04x ctrl=%{public}u "
             "ep=%{public}02x capacity=%{public}zu",
             ctx->busNum,
             ctx->devAddr,
             ctx->vid,
             ctx->pid,
             ctx->controlInterface,
             ctx->ecm.notifyEndpoint,
             state->receive.size());
    return HDF_SUCCESS;
}

// 取消通知请求并等待 usbfs 归还，返回本次回收结果。
int32_t LinuxNetworkOsAdapter::CancelEcmRequest(const std::shared_ptr<DeviceCtx>& ctx)
{
    auto state = ctx->notification;
    int32_t result = HDF_SUCCESS;
    int cancel = ioctl(ctx->usbFd, USBDEVFS_DISCARDURB, state->request.get());
    int cancelError = cancel < 0 ? errno : 0;
    void* completed = nullptr;
    int reap;
    for (;;) {
        reap = ioctl(ctx->usbFd, USBDEVFS_REAPURBNDELAY, &completed);
        if (reap >= 0) {
            break;
        }
        const int reapError = errno;
        if (reapError == EINTR) {
            continue;
        }
        if (reapError != EAGAIN || (cancelError != 0 && cancelError != EINVAL)) {
            break;
        }
        // 请求取消后继续取得最终完成结果，再结束资源回收。
        pollfd ready{ctx->usbFd, POLLOUT, 0};
        int waitResult;
        do {
            waitResult = poll(&ready, 1, -1);
        } while (waitResult < 0 && errno == EINTR);
        if (waitResult < 0) {
            break;
        }
        if ((ready.revents & (POLLERR | POLLHUP)) && !(ready.revents & POLLOUT)) {
            // 通信断开时再尝试取得已经完成的请求。
            reap = ioctl(ctx->usbFd, USBDEVFS_REAPURBNDELAY, &completed);
            break;
        }
    }
    if (reap == 0 && completed == state->request.get()) {
        state->pending = false;
    } else {
        result = NETWORK_DDK_IO_ERROR;
        HDF_LOGE("ECM notification close: cancel errno=%{public}d, reap errno=%{public}d",
                 cancelError,
                 reap < 0 ? errno : 0);
    }
    return result;
}

// 发布关闭尝试结果，并在回收完成时结束通知状态。
int32_t LinuxNetworkOsAdapter::ReclaimEcmNotification(const std::shared_ptr<DeviceCtx>& ctx)
{
    auto state = ctx->notification;
    int32_t result = HDF_SUCCESS;
    if (state->pending) {
        result = CancelEcmRequest(ctx);
    }
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        state->closeRequested = false;
        state->closeResult = result;
        state->closeDone = true;
        if (result == HDF_SUCCESS) {
            state->parser.Reset();
            state->exited = true;
        }
        state->closed.notify_all();
    }
    return result;
}

// 解析通知内容并在锁内发布连接状态。
void LinuxNetworkOsAdapter::PublishEcmNotification(const std::shared_ptr<DeviceCtx>& ctx, int actual)
{
    auto state = ctx->notification;
    int connection = state->parser.Consume(state->staging.data(), static_cast<size_t>(actual));
    char header[25] = {};
    for (size_t i = 0; i < std::min<size_t>(static_cast<size_t>(actual), 8); ++i) {
        (void)snprintf(header + i * 3, sizeof(header) - i * 3, "%02x ", state->staging[i]);
    }
    HDF_LOGI("ECM notify received: bus=%{public}u dev=%{public}u ctrl=%{public}u ep=%{public}02x length=%{public}d "
             "head=%{public}s parsedLink=%{public}d",
             ctx->busNum,
             ctx->devAddr,
             ctx->controlInterface,
             ctx->ecm.notifyEndpoint,
             actual,
             header,
             connection);
    if (connection >= 0) {
        std::lock_guard<std::mutex> lock(state->mutex);
        if (!state->closing) {
            state->Publish(static_cast<uint32_t>(connection), ADAPTER_MONITOR_RUNNING);
        }
    }
    return;
}

// 取得通知完成结果，恢复接收后交付解析快照。
bool LinuxNetworkOsAdapter::ProcessEcmCompletion(const std::shared_ptr<DeviceCtx>& ctx, short events)
{
    auto state = ctx->notification;
    void* completed = nullptr;
    int ret = ioctl(ctx->usbFd, USBDEVFS_REAPURBNDELAY, &completed);
    if (ret < 0) {
        if (errno == EINTR || (errno == EAGAIN && !(events & (POLLERR | POLLHUP)))) {
            return true;
        }
        std::lock_guard<std::mutex> lock(state->mutex);
        HDF_LOGE("ECM notification reap failed errno=%{public}d", errno);
        state->Publish(ADAPTER_LINK_UNKNOWN, DEVICE_MONITOR_FAILED);
        return true;
    }
    if (completed != state->request.get()) {
        std::lock_guard<std::mutex> lock(state->mutex);
        state->Publish(ADAPTER_LINK_UNKNOWN, DEVICE_MONITOR_FAILED);
        return true;
    }
    state->pending = false;
    int actual = state->request->actual_length;
    if (state->request->status != 0 || actual < 0 || static_cast<size_t>(actual) > state->receive.size()) {
        std::lock_guard<std::mutex> lock(state->mutex);
        HDF_LOGE("ECM notification completion failed status=%{public}d", state->request->status);
        state->Publish(ADAPTER_LINK_UNKNOWN, DEVICE_MONITOR_FAILED);
        state->exited = true;
        state->closed.notify_all();
        return false;
    }
    std::copy_n(state->receive.data(), actual, state->staging.data());
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if (state->closing) {
            return true;
        }
        state->request->status = 0;
        state->request->actual_length = 0;
        if (ioctl(ctx->usbFd, USBDEVFS_SUBMITURB, state->request.get()) < 0) {
            HDF_LOGE("ECM notification resubmit failed errno=%{public}d", errno);
            state->Publish(ADAPTER_LINK_UNKNOWN, DEVICE_MONITOR_FAILED);
            state->exited = true;
            state->closed.notify_all();
            return false;
        }
        state->pending = true;
    }
    PublishEcmNotification(ctx, actual);
    return true;
}

void LinuxNetworkOsAdapter::EcmNotificationLoop(std::shared_ptr<DeviceCtx> ctx)
{
    auto state = ctx->notification;
    for (;;) {
        bool closing;
        bool failed;
        bool closeRequested;
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            closing = state->closing;
            failed = state->snapshot.monitorState != ADAPTER_MONITOR_RUNNING;
            closeRequested = state->closeRequested;
        }
        if (closeRequested) {
            int32_t result = ReclaimEcmNotification(ctx);
            if (result == HDF_SUCCESS) {
                return;
            }
            // 保留本次回收剩余的线程和请求，等待下一次显式 Close 继续处理。
            closing = true;
        }
        pollfd fds[2] = {{ctx->usbFd, static_cast<short>(POLLOUT), 0}, {state->wakeFd, POLLIN, 0}};
        if (closing || failed) {
            fds[0].fd = -1;
        }
        int ret = poll(fds, 2, -1);
        if (ret < 0 && errno == EINTR) {
            continue;
        }
        if (ret < 0) {
            std::lock_guard<std::mutex> lock(state->mutex);
            HDF_LOGE("ECM notification poll failed errno=%{public}d", errno);
            state->Publish(ADAPTER_LINK_UNKNOWN, DEVICE_MONITOR_FAILED);
            continue;
        }
        if (fds[1].revents & POLLIN) {
            uint64_t value;
            (void)read(state->wakeFd, &value, sizeof(value));
            continue; // 同时发生关闭和 USB 事件时，先重新检查关闭标志。
        }
        if (!fds[0].revents) {
            continue;
        }
        if (!ProcessEcmCompletion(ctx, fds[0].revents)) {
            return;
        }
    }
}

int32_t LinuxNetworkOsAdapter::StopEcmNotification(const std::shared_ptr<DeviceCtx>& ctx)
{
    auto state = ctx->notification;
    if (!state) {
        return HDF_SUCCESS;
    }
    std::unique_lock<std::mutex> lock(state->mutex);
    state->closing = true;
    if (!state->exited) {
        state->closeDone = false;
        state->closeRequested = true;
        uint64_t value = 1;
        if (write(state->wakeFd, &value, sizeof(value)) < 0 && errno != EAGAIN) {
            return NETWORK_DDK_IO_ERROR;
        }
        state->closed.wait(lock, [&] { return state->closeDone || state->exited; });
        if (state->closeResult != HDF_SUCCESS) {
            return state->closeResult;
        }
    }
    if (state->pending) {
        return NETWORK_DDK_IO_ERROR;
    }
    lock.unlock();
    if (state->worker.joinable()) {
        state->worker.join();
    }
    ctx->notification.reset();
    return HDF_SUCCESS;
}

int32_t LinuxNetworkOsAdapter::GetEcmLinkState(int32_t netFd, AdapterLinkStateInfo& info)
{
    auto ctx = GetCtx(netFd);
    if (!ctx) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    if (ctx->rndis) {
        std::lock_guard<std::mutex> lock(ctx->rndis->mutex);
        info = ctx->rndis->snapshot;
        return HDF_SUCCESS;
    }
    auto state = ctx->notification;
    if (!state) {
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    std::lock_guard<std::mutex> lock(state->mutex);
    info = state->snapshot;
    return HDF_SUCCESS;
}

int32_t LinuxNetworkOsAdapter::SetEcmLinkCallback(int32_t netFd, EcmLinkCallback cb, void* callbackCtx)
{
    auto ctx = GetCtx(netFd);
    if (!ctx) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    if (ctx->rndis) {
        std::lock_guard<std::mutex> lock(ctx->rndis->mutex);
        ctx->rndis->linkCallback = cb;
        ctx->rndis->linkContext = callbackCtx;
        if (cb) {
            cb(callbackCtx, ctx->rndis->snapshot);
        }
        return HDF_SUCCESS;
    }
    auto state = ctx->notification;
    if (!state) {
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    std::lock_guard<std::mutex> lock(state->mutex);
    state->callback = cb;
    state->callbackCtx = callbackCtx;
    if (cb) {
        cb(callbackCtx, state->snapshot);
    }
    return HDF_SUCCESS;
}

int32_t LinuxNetworkOsAdapter::SetTxTerminationMode(int32_t netFd, uint32_t mode)
{
    auto ctx = GetCtx(netFd);
    if (!ctx) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    if (ctx->protocol != NET_PROTO_CDC_ECM && ctx->protocol != NET_PROTO_CDC_NCM) {
        return NETWORK_DDK_NOT_SUPPORTED;
    }
    if (mode > TX_TERMINATION_ZLP) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }
    if (ctx->started) {
        return NETWORK_DDK_DEVICE_BUSY;
    }
    ctx->txTerminationMode = mode;
    return HDF_SUCCESS;
}


int32_t LinuxNetworkOsAdapter::GetLinkState(int32_t netFd, bool& up)
{
    AdapterLinkStateInfo snapshot;
    int32_t ret = GetEcmLinkState(netFd, snapshot);
    up = snapshot.linkState == DEVICE_LINK_CONNECTED;
    return ret;
}

// 停止辅助内核链路监听，并等待其工作线程退出。
void LinuxNetworkOsAdapter::StopLinkMonitoring()
{
    netlinkRunning_.store(false);
    if (netlinkThread_ && netlinkThread_->joinable()) {
        netlinkThread_->join();
    }
}

int32_t LinuxNetworkOsAdapter::RegisterLinkMonitor(int32_t netFd, NetlinkEventCallback cb, void* userCtx)
{
    HDF_LOGI("RegisterLinkMonitor: netFd=%{public}d", netFd);
    auto devCtx = GetCtx(netFd);
    if (devCtx == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }

    std::lock_guard<std::mutex> lock(devMutex_);
    devCtx->linkCb = cb;
    devCtx->linkCtx = userCtx;

    // 创建辅助链路监听的 netlink 套接字。
    if (devCtx->netlinkFd < 0) {
        devCtx->netlinkFd = socket(AF_NETLINK, SOCK_RAW, NETLINK_ROUTE);
        if (devCtx->netlinkFd < 0) {
            HDF_LOGE("RegisterLinkMonitor: socket failed, errno=%{public}d", errno);
            return NETWORK_DDK_IO_ERROR;
        }

        // 订阅内核链路事件组。
        struct sockaddr_nl addr = {};
        addr.nl_family = AF_NETLINK;
        addr.nl_groups = RTMGRP_LINK;
        if (bind(devCtx->netlinkFd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) < 0) {
            HDF_LOGE("RegisterLinkMonitor: bind failed, errno=%{public}d", errno);
            close(devCtx->netlinkFd);
            devCtx->netlinkFd = -1;
            return NETWORK_DDK_IO_ERROR;
        }

        // 不存在共享监听线程时再创建。
        if (!netlinkRunning_.load()) {
            netlinkRunning_.store(true);
            netlinkThread_ = std::make_unique<std::thread>(&LinuxNetworkOsAdapter::NetlinkMonitorLoop, this);
        }
    }

    return HDF_SUCCESS;
}

int32_t LinuxNetworkOsAdapter::BuildNetlinkFdSet(fd_set& fds)
{
    int maxFd = -1;
    std::lock_guard<std::mutex> lock(devMutex_);
    for (auto& entry : devices_) {
        if (entry.second && entry.second->netlinkFd >= 0) {
            FD_SET(entry.second->netlinkFd, &fds);
            if (entry.second->netlinkFd > maxFd) {
                maxFd = entry.second->netlinkFd;
            }
        }
    }
    return maxFd;
}

void LinuxNetworkOsAdapter::CollectNetlinkPending(fd_set& fds, std::vector<NetlinkPendingEvent>& pending)
{
    std::lock_guard<std::mutex> lock(devMutex_);
    for (auto& entry : devices_) {
        if (!entry.second || entry.second->netlinkFd < 0) {
            continue;
        }
        if (!FD_ISSET(entry.second->netlinkFd, &fds)) {
            continue;
        }

        NetlinkPendingEvent pe;
        pe.holder = entry.second;
        pe.netlinkFd = entry.second->netlinkFd;
        pe.cb = entry.second->linkCb;
        pe.ctx = entry.second->linkCtx;
        pe.linkUpRef = &entry.second->linkUp;
        pending.push_back(pe);
    }
}

// 解析链路事件并同步回调和缓存状态。
void LinuxNetworkOsAdapter::DispatchNetlinkEvent(NetlinkPendingEvent& pe, char* buf, std::ptrdiff_t len)
{
    struct nlmsghdr* nlh = reinterpret_cast<struct nlmsghdr*>(buf);
    for (; NLMSG_OK(nlh, static_cast<size_t>(len)); nlh = NLMSG_NEXT(nlh, len)) {
        if (nlh->nlmsg_type == RTM_NEWLINK) {
            struct ifinfomsg* ifi = static_cast<struct ifinfomsg*>(NLMSG_DATA(nlh));
            bool up = (ifi->ifi_flags & IFF_RUNNING) != 0;
            if (pe.cb) {
                NetlinkEvent event = up ? NetlinkEvent::LINK_UP : NetlinkEvent::LINK_DOWN;
                pe.cb(pe.ctx, event);
            }
            *pe.linkUpRef = up;
        }
    }
}

void LinuxNetworkOsAdapter::NetlinkMonitorLoop()
{
    HDF_LOGI("NetlinkMonitorLoop: started");
    char buf[NETLINK_BUF_SIZE];

    while (netlinkRunning_.load()) {
        std::unique_lock<std::mutex> pollLock(netlinkPollMutex_);
        fd_set fds;
        FD_ZERO(&fds);
        int maxFd = BuildNetlinkFdSet(fds);

        if (maxFd < 0) {
            pollLock.unlock();
            usleep(100000);
            continue;
        }

        struct timeval tv = {.tv_sec = 1, .tv_usec = 0};
        int32_t ret = select(maxFd + 1, &fds, nullptr, nullptr, &tv);
        if (ret <= 0) {
            continue;
        }

        std::vector<NetlinkPendingEvent> pending;
        CollectNetlinkPending(fds, pending);

        for (auto& pe : pending) {
            ssize_t len = recv(pe.netlinkFd, buf, sizeof(buf), MSG_DONTWAIT);
            if (len <= 0) {
                continue;
            }

            DispatchNetlinkEvent(pe, buf, len);
        }
    }
    HDF_LOGI("NetlinkMonitorLoop: stopped");
}

}
}
}
}
}
