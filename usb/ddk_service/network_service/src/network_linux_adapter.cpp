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
int32_t LinuxNetworkOsAdapter::AllocFd()
{
    return nextFd_.fetch_add(1, std::memory_order_relaxed);
}

std::shared_ptr<LinuxNetworkOsAdapter::DeviceCtx> LinuxNetworkOsAdapter::GetCtx(int32_t netFd)
{
    std::lock_guard<std::mutex> lock(devMutex_);
    auto it = devices_.find(netFd);
    if (it == devices_.end()) {
        return nullptr;
    }
    return it->second;
}

void LinuxNetworkOsAdapter::RemoveDevice(int32_t netFd)
{
    std::lock_guard<std::mutex> lock(devMutex_);
    devices_.erase(netFd);
}

// 按总线号和本次设备地址定位 sysfs 设备目录。
// 设备目录下的配置/接口子目录包含类别、协议和端点声明。


LinuxNetworkOsAdapter::LinuxNetworkOsAdapter()
{
}

LinuxNetworkOsAdapter::~LinuxNetworkOsAdapter()
{
    StopLinkMonitoring();
    // 等待已打开设备的异步请求完成回收，再结束适配层卸载。
    std::vector<int32_t> handles;
    {
        std::lock_guard<std::mutex> lock(devMutex_);
        for (const auto& entry : devices_) {
            handles.push_back(entry.first);
        }
    }
    for (int32_t handle : handles) {
        (void)CloseDevice(handle);
    }
}


// 按识别的协议完成准备，并在失败时保留原有关闭结果。
int32_t LinuxNetworkOsAdapter::PrepareOpenProtocol(int32_t fd,
                                                   const std::shared_ptr<DeviceCtx>& ctx,
                                                   AdapterNetDeviceInfo* info,
                                                   int32_t& netFd)
{
    int32_t ret;
    auto cleanup = [&]() {
        if (CloseDevice(fd) != HDF_SUCCESS) {
            netFd = fd;
        }
    };
    if (ctx->protocol == NET_PROTO_CDC_ECM || ctx->protocol == NET_PROTO_CDC_NCM) {
        try {
            ret = PrepareEcmOpen(fd, ctx, info);
        } catch (const std::bad_alloc&) {
            ret = NETWORK_DDK_MEMORY_ERROR;
        }
        if (ret != HDF_SUCCESS) {
            int32_t cleanupResult = CloseDevice(fd);
            if (cleanupResult != HDF_SUCCESS) {
                netFd = fd;
            }
            return ret;
        }
        netFd = fd;
        return HDF_SUCCESS;
    }
    try {
        ret = PrepareRndisOpen(fd, ctx, info);
    } catch (const std::bad_alloc&) {
        ret = NETWORK_DDK_MEMORY_ERROR;
    } catch (const std::system_error&) {
        ret = NETWORK_DDK_MEMORY_ERROR;
    }
    if (ret != HDF_SUCCESS) {
        cleanup();
        return ret;
    }

    return HDF_SUCCESS;
}

// 按总线地址打开 usbfs 节点，分别返回状态和文件描述符。
static int32_t OpenUsbFile(uint32_t busNum, uint32_t devAddr, int32_t& usbFd)
{
    std::string deviceDir;
    if (!FindUsbDeviceDir(busNum, devAddr, deviceDir)) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    char devPath[64];
    snprintf(devPath, sizeof(devPath), "/dev/bus/usb/%03u/%03u", busNum, devAddr);
    HDF_LOGI("OpenDevice: trying device path=%{public}s", devPath);

    usbFd = open(devPath, O_RDWR);
    if (usbFd < 0) {
        HDF_LOGE("OpenDevice: open failed, errno=%{public}d", errno);
        return NETWORK_DDK_IO_ERROR;
    }

    return HDF_SUCCESS;
}

// 解析本次设备描述符，并保存后续协议准备使用的标识。
int32_t LinuxNetworkOsAdapter::ParseOpenDescriptor(int32_t fd,
                                                   const std::shared_ptr<DeviceCtx>& ctx,
                                                   AdapterNetDeviceInfo* info)
{
    int32_t ret;
    try {
        ret = ParseUsbDescriptor(fd, info);
    } catch (const std::bad_alloc&) {
        return NETWORK_DDK_MEMORY_ERROR;
    }
    if (ret != HDF_SUCCESS) {
        return ret;
    }

    ctx->vid = info->vid;
    ctx->pid = info->pid;
    ctx->protocol = info->protocol;
    // 后续协议准备负责查询本次工作地址。

    return HDF_SUCCESS;
}

int32_t LinuxNetworkOsAdapter::OpenDevice(uint32_t busNum, uint32_t devAddr, int32_t& netFd, AdapterNetDeviceInfo* info)
{
    HDF_LOGI("OpenDevice: busNum=%{public}u, devAddr=%{public}u", busNum, devAddr);
    netFd = -1;

    // 为本次 Open 建立独立设备上下文。
    auto ctx = std::make_shared<DeviceCtx>();
    ctx->busNum = busNum;
    ctx->devAddr = devAddr;

    int32_t usbFd = -1;
    int32_t openResult = OpenUsbFile(busNum, devAddr, usbFd);
    if (openResult != HDF_SUCCESS) {
        return openResult;
    }
    ctx->usbFd = usbFd;

    int32_t fd = AllocFd();
    {
        std::lock_guard<std::mutex> lock(devMutex_);
        try {
            devices_.emplace(fd, ctx);
        } catch (const std::bad_alloc&) {
            ::close(usbFd);
            return NETWORK_DDK_MEMORY_ERROR;
        }
    }

    // 失败路径按已取得的资源执行关闭；未完成回收则保留适配句柄。
    auto cleanup = [&]() {
        if (CloseDevice(fd) != HDF_SUCCESS) {
            netFd = fd;
        }
    };

    // Open 解析当前活动配置及其网络功能。
    // 配置切换影响整个设备的接口与端点，由应用外部工具先处理，再重新打开。

    // 从 sysfs 解析设备描述符。
    int32_t ret = ParseOpenDescriptor(fd, ctx, info);
    if (ret != HDF_SUCCESS) {
        cleanup();
        return ret;
    }

    // 分离并占用控制接口，取得本次控制传输的访问权。
    char driverName[256] = {};
    ret = DetachAndClaimInterface(usbFd, ctx->controlInterface, driverName, sizeof(driverName));
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("OpenDevice: failed to detach+claim control interface %{public}u", ctx->controlInterface);
        cleanup();
        return ret;
    }
    ctx->ctrlIfClaimed = true;

    ret = PrepareOpenProtocol(fd, ctx, info, netFd);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    netFd = fd;
    return HDF_SUCCESS;
}

int32_t LinuxNetworkOsAdapter::CloseDevice(int32_t netFd)
{
    HDF_LOGI("CloseDevice: netFd=%{public}d", netFd);
    auto ctx = GetCtx(netFd);
    if (ctx == nullptr) {
        return HDF_SUCCESS;
    }

    if (ctx->protocol == NET_PROTO_CDC_ECM || ctx->protocol == NET_PROTO_CDC_NCM) {
        int32_t notificationResult = StopEcmNotification(ctx);
        if (notificationResult != HDF_SUCCESS) {
            return notificationResult;
        }
    }

    if (ctx->protocol == NET_PROTO_RNDIS && ctx->rndis) {
        int32_t result = StopRndis(ctx, true);
        if (result != HDF_SUCCESS) {
            return result;
        }
    }

    // 释放实际占用的控制和数据接口。
    if (ctx->usbFd >= 0) {
        if (ctx->dataIfClaimed) {
            ReleaseInterface(ctx->usbFd, ctx->dataInterface);
        }
        if (ctx->ctrlIfClaimed) {
            ReleaseInterface(ctx->usbFd, ctx->controlInterface);
        }
        if (close(ctx->usbFd) < 0) {
            HDF_LOGW("CloseDevice: USB fd close failed, errno=%{public}d", errno);
        }
        // Linux close 返回后按描述符已释放处理，记录其晚期错误供诊断。
        // 关闭 usbfs 文件同时解除该文件剩余的接口占用。
        ctx->usbFd = -1;
        ctx->dataIfClaimed = false;
        ctx->ctrlIfClaimed = false;
    }
    int32_t netlinkFd = -1;
    {
        std::lock_guard<std::mutex> lock(devMutex_);
        netlinkFd = ctx->netlinkFd;
        ctx->netlinkFd = -1;
    }
    if (netlinkFd >= 0) {
        std::lock_guard<std::mutex> pollLock(netlinkPollMutex_);
        if (close(netlinkFd) < 0) {
            HDF_LOGW("CloseDevice: netlink fd close failed, errno=%{public}d", errno);
        }
    }

    RemoveDevice(netFd);
    return HDF_SUCCESS;
}

}
}
}
}
}
