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

#include "v1_0/block_storage_peripheral_ddk_stub.h"
#include "blockstorage_ddk_service.h"
#include <hdf_base.h>
#include <hdf_device_desc.h>
#include <hdf_sbuf_ipc.h>
#include "hdf_log.h"

#define HDF_LOG_TAG blockstorage_ddk_driver

using namespace OHOS::HDI::Usb::BlockstorageDdk::V1_0;

struct HdfBlockStorageDdkHost {
    struct IDeviceIoService ioService;
    OHOS::sptr<OHOS::IRemoteObject> stub;
};

static int32_t BlockStorageDdkDriverDispatch(struct HdfDeviceIoClient *client, int cmdId, struct HdfSBuf *data,
    struct HdfSBuf *reply)
{
    auto *hdfBlockStorageDdkHost = CONTAINER_OF(client->device->service, struct HdfBlockStorageDdkHost, ioService);

    OHOS::MessageParcel *dataParcel = nullptr;
    OHOS::MessageParcel *replyParcel = nullptr;
    OHOS::MessageOption option;

    if (SbufToParcel(data, &dataParcel) != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: invalid data sbuf object to dispatch", __func__);
        return HDF_ERR_INVALID_PARAM;
    }
    if (SbufToParcel(reply, &replyParcel) != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: invalid reply sbuf object to dispatch", __func__);
        return HDF_ERR_INVALID_PARAM;
    }

    BlockStorageDdkReplyFd replyFd;
    return hdfBlockStorageDdkHost->stub->SendRequest(cmdId, *dataParcel, *replyParcel, option);
}

static int HdfBlockStorageDdkDriverInit(struct HdfDeviceObject *deviceObject)
{
    HDF_LOGI("%{public}s: driver init start", __func__);
    return HDF_SUCCESS;
}

static int HdfBlockStorageDdkDriverBind(struct HdfDeviceObject *deviceObject)
{
    HDF_LOGI("%{public}s: driver bind start", __func__);
    auto *hdfBlockStorageDdkHost = new (std::nothrow) HdfBlockStorageDdkHost;
    if (hdfBlockStorageDdkHost == nullptr) {
        HDF_LOGE("%{public}s: failed to create HdfBlockStorageDdkHost object", __func__);
        return HDF_FAILURE;
    }

    hdfBlockStorageDdkHost->ioService.Dispatch = BlockStorageDdkDriverDispatch;
    hdfBlockStorageDdkHost->ioService.Open = NULL;
    hdfBlockStorageDdkHost->ioService.Release = NULL;
    auto serviceImpl = BlockStorageDdkImplGetInstance();
    if (serviceImpl == nullptr) {
        HDF_LOGE("%{public}s: failed to get implement service", __func__);
        delete hdfBlockStorageDdkHost;
        return HDF_FAILURE;
    }

    hdfBlockStorageDdkHost->stub = OHOS::HDI::ObjectCollector::GetInstance().GetOrNewObject(serviceImpl,
        OHOS::HDI::Usb::BlockstorageDdk::V1_0::IBlockStoragePeripheralDdk::GetDescriptor());
    if (hdfBlockStorageDdkHost->stub == nullptr) {
        HDF_LOGE("%{public}s: failed to get stub object", __func__);
        delete hdfBlockStorageDdkHost;
        return HDF_FAILURE;
    }

    deviceObject->service = &hdfBlockStorageDdkHost->ioService;
    return HDF_SUCCESS;
}

static void HdfBlockStorageDdkDriverRelease(struct HdfDeviceObject *deviceObject)
{
    HDF_LOGI("%{public}s: driver release start", __func__);

    if (deviceObject->service == nullptr) {
        return;
    }

    auto *hdfBlockStorageDdkHost = CONTAINER_OF(deviceObject->service, struct HdfBlockStorageDdkHost, ioService);
    if (hdfBlockStorageDdkHost != nullptr) {
        delete hdfBlockStorageDdkHost;
    }
}

static struct HdfDriverEntry g_blockstorageDdkDriverEntry = {
    .moduleVersion = 1,
    .moduleName = "",
    .Bind = HdfBlockStorageDdkDriverBind,
    .Init = HdfBlockStorageDdkDriverInit,
    .Release = HdfBlockStorageDdkDriverRelease,
};

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */
HDF_INIT(g_blockstorageDdkDriverEntry);
#ifdef __cplusplus
}
#endif /* __cplusplus */
