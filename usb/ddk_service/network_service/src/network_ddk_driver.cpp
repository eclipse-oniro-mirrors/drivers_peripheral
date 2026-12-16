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

#include "v1_0/network_peripheral_ddk_stub.h"
#include "network_ddk_service.h"
#include <hdf_base.h>
#include <hdf_device_desc.h>
#include <hdf_sbuf_ipc.h>
#include "hdf_log.h"
#include <memory>

#define HDF_LOG_TAG network_ddk_driver

using namespace OHOS::HDI::Usb::NetworkDdk::V1_0;

namespace {
constexpr uint32_t NETWORK_DRIVER_MODULE_VERSION = 1;
}

// HDF 驱动宿主，持有请求分发入口、HDI Stub 和服务实例。
struct HdfNetworkDdkHost {
    struct IDeviceIoService ioService;
    OHOS::sptr<OHOS::IRemoteObject> stub;
    OHOS::sptr<NetworkDdkService> service;
};

// 把 HDF 缓冲转为 IPC Parcel，并交给生成的 HDI Stub 分发。
static int32_t
NetworkDdkDriverDispatch(struct HdfDeviceIoClient* client, int cmdId, struct HdfSBuf* data, struct HdfSBuf* reply)
{
    auto* hdfNetworkDdkHost = CONTAINER_OF(client->device->service, struct HdfNetworkDdkHost, ioService);

    OHOS::MessageParcel* dataParcel = nullptr;
    OHOS::MessageParcel* replyParcel = nullptr;
    OHOS::MessageOption option;

    if (SbufToParcel(data, &dataParcel) != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: invalid data sbuf object to dispatch", __func__);
        return HDF_ERR_INVALID_PARAM;
    }
    if (SbufToParcel(reply, &replyParcel) != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: invalid reply sbuf object to dispatch", __func__);
        return HDF_ERR_INVALID_PARAM;
    }

    return hdfNetworkDdkHost->stub->SendRequest(cmdId, *dataParcel, *replyParcel, option);
}

// 校验 Bind 创建的服务对象及其适配层就绪状态。
static int HdfNetworkDdkDriverInit(struct HdfDeviceObject* deviceObject)
{
    if (deviceObject == nullptr || deviceObject->service == nullptr) {
        return HDF_FAILURE;
    }
    auto* host = CONTAINER_OF(deviceObject->service, struct HdfNetworkDdkHost, ioService);
    return host->service->IsReady() ? HDF_SUCCESS : HDF_FAILURE;
}

// 完整准备宿主、服务和 Stub 后才对外发布，失败释放本次已取得对象。
static int HdfNetworkDdkDriverBind(struct HdfDeviceObject* deviceObject)
{
    HDF_LOGI("%{public}s: driver bind start", __func__);
    std::unique_ptr<HdfNetworkDdkHost> hdfNetworkDdkHost(new (std::nothrow) HdfNetworkDdkHost);
    if (hdfNetworkDdkHost == nullptr) {
        HDF_LOGE("%{public}s: failed to create HdfNetworkDdkHost object", __func__);
        return HDF_FAILURE;
    }

    hdfNetworkDdkHost->ioService.Dispatch = NetworkDdkDriverDispatch;
    hdfNetworkDdkHost->ioService.Open = nullptr;
    hdfNetworkDdkHost->ioService.Release = nullptr;
    OHOS::sptr<NetworkDdkService> serviceImpl = static_cast<NetworkDdkService*>(NetworkDdkImplGetInstance());
    if (serviceImpl == nullptr) {
        HDF_LOGE("%{public}s: failed to get implement service", __func__);
        return HDF_FAILURE;
    }

    hdfNetworkDdkHost->service = serviceImpl;
    hdfNetworkDdkHost->stub = OHOS::HDI::ObjectCollector::GetInstance().GetOrNewObject(
        serviceImpl.GetRefPtr(), OHOS::HDI::Usb::NetworkDdk::V1_0::INetworkPeripheralDdk::GetDescriptor());
    if (hdfNetworkDdkHost->stub == nullptr) {
        HDF_LOGE("%{public}s: failed to get stub object", __func__);
        return HDF_FAILURE;
    }

    deviceObject->service = &hdfNetworkDdkHost.release()->ioService;
    return HDF_SUCCESS;
}

// 调用服务整体收尾后释放宿主，正常卸载要求应用已完成设备关闭。
static void HdfNetworkDdkDriverRelease(struct HdfDeviceObject* deviceObject)
{
    HDF_LOGI("%{public}s: driver release start", __func__);

    if (deviceObject == nullptr || deviceObject->service == nullptr) {
        return;
    }

    auto* hdfNetworkDdkHost = CONTAINER_OF(deviceObject->service, struct HdfNetworkDdkHost, ioService);
    deviceObject->service = nullptr;
    hdfNetworkDdkHost->service->Shutdown();
    delete hdfNetworkDdkHost;
}

static struct HdfDriverEntry g_networkDdkDriverEntry = {
    .moduleVersion = NETWORK_DRIVER_MODULE_VERSION,
    .moduleName = "",
    .Bind = HdfNetworkDdkDriverBind,
    .Init = HdfNetworkDdkDriverInit,
    .Release = HdfNetworkDdkDriverRelease,
};

#ifdef __cplusplus
extern "C" {
#endif /* C++ 链接方式 */
HDF_INIT(g_networkDdkDriverEntry);
#ifdef __cplusplus
}
#endif /* C++ 链接方式 */
