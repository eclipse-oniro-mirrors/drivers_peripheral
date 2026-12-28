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

#include "v1_0/audio_ddk_stub.h"
#include "audio_ddk_service.h"
#include <hdf_base.h>
#include <hdf_device_desc.h>
#include <hdf_sbuf_ipc.h>
#include "hdf_log.h"

#include <new>

#define HDF_LOG_TAG audio_ddk_driver

using namespace OHOS::HDI::Usb::AudioDdk::V1_0;

// 本次 HDF 绑定的宿主对象，持有同一服务实例及其 IPC 桩。
struct HdfAudioDdkHost {
    struct IDeviceIoService ioService;
    OHOS::sptr<OHOS::IRemoteObject> stub;
    OHOS::sptr<OHOS::HDI::Usb::AudioDdk::V1_0::AudioDdkService> service;
};

// 将 HDF 消息缓冲转换为 IPC 数据包，并分发到本实例的 Audio 桩。
static int32_t AudioDdkDriverDispatch(struct HdfDeviceIoClient *client, int cmdId, struct HdfSBuf *data,
    struct HdfSBuf *reply)
{
    auto *hdfAudioDdkHost = CONTAINER_OF(client->device->service, struct HdfAudioDdkHost, ioService);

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
    if (hdfAudioDdkHost == nullptr || hdfAudioDdkHost->stub == nullptr) {
        HDF_LOGE("%{public}s: audio ddk stub is null", __func__);
        return HDF_FAILURE;
    }

    return hdfAudioDdkHost->stub->SendRequest(cmdId, *dataParcel, *replyParcel, option);
}

// 创建本服务实例共享的 USB 上下文及事件线程。
static int HdfAudioDdkDriverInit(struct HdfDeviceObject *deviceObject)
{
    HDF_LOGI("%{public}s: driver init start", __func__);
    if (deviceObject == nullptr || deviceObject->service == nullptr) {
        HDF_LOGE("%{public}s: device service is null", __func__);
        return HDF_FAILURE;
    }
    auto *hdfAudioDdkHost = CONTAINER_OF(deviceObject->service, struct HdfAudioDdkHost, ioService);
    if (hdfAudioDdkHost == nullptr || hdfAudioDdkHost->service == nullptr) {
        HDF_LOGE("%{public}s: audio ddk service is null", __func__);
        return HDF_FAILURE;
    }
    int32_t result = hdfAudioDdkHost->service->InitSharedEnvironment();
    if (result != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: init shared environment failed, result=%{public}d", __func__, result);
        return HDF_FAILURE;
    }
    HDF_LOGI("%{public}s: driver init success", __func__);
    return HDF_SUCCESS;
}

// 创建服务与桩后发布本实例的 IDeviceIoService，失败时回收临时宿主。
static int HdfAudioDdkDriverBind(struct HdfDeviceObject *deviceObject)
{
    HDF_LOGI("%{public}s: driver bind start", __func__);
    auto *hdfAudioDdkHost = new (std::nothrow) HdfAudioDdkHost;
    if (hdfAudioDdkHost == nullptr) {
        HDF_LOGE("%{public}s: failed to create HdfAudioDdkHost object", __func__);
        return HDF_FAILURE;
    }

    hdfAudioDdkHost->ioService.Dispatch = AudioDdkDriverDispatch;
    hdfAudioDdkHost->ioService.Open = nullptr;
    hdfAudioDdkHost->ioService.Release = nullptr;

    OHOS::sptr<OHOS::HDI::Usb::AudioDdk::V1_0::AudioDdkService> service = AudioDdkImplGetInstance();
    if (service == nullptr) {
        HDF_LOGE("%{public}s: failed to get implement service", __func__);
        delete hdfAudioDdkHost;
        return HDF_FAILURE;
    }

    hdfAudioDdkHost->stub = OHOS::HDI::ObjectCollector::GetInstance().GetOrNewObject(service.GetRefPtr(),
        OHOS::HDI::Usb::AudioDdk::V1_0::IAudioDdk::GetDescriptor());
    if (hdfAudioDdkHost->stub == nullptr) {
        HDF_LOGE("%{public}s: failed to get stub object", __func__);
        delete hdfAudioDdkHost;
        return HDF_FAILURE;
    }

    hdfAudioDdkHost->service = service;
    deviceObject->service = &hdfAudioDdkHost->ioService;
    return HDF_SUCCESS;
}

// 先完成适配层共享环境收尾，再解除桩、服务与 HDF 宿主的关联。
static void HdfAudioDdkDriverRelease(struct HdfDeviceObject *deviceObject)
{
    HDF_LOGI("%{public}s: driver release start", __func__);
    if (deviceObject == nullptr || deviceObject->service == nullptr) {
        return;
    }

    auto *hdfAudioDdkHost = CONTAINER_OF(deviceObject->service, struct HdfAudioDdkHost, ioService);
    if (hdfAudioDdkHost != nullptr) {
        if (hdfAudioDdkHost->service != nullptr) {
            int32_t result = hdfAudioDdkHost->service->ReleaseSharedEnvironment();
            if (result != HDF_SUCCESS) {
                HDF_LOGE("%{public}s: release shared environment failed, result=%{public}d", __func__, result);
            }
        }
        hdfAudioDdkHost->stub.clear();
        hdfAudioDdkHost->service.clear();
        deviceObject->service = nullptr;
        delete hdfAudioDdkHost;
    }
}

static struct HdfDriverEntry g_audioDdkDriverEntry = {
    .moduleVersion = 1,
    .moduleName = "",
    .Bind = HdfAudioDdkDriverBind,
    .Init = HdfAudioDdkDriverInit,
    .Release = HdfAudioDdkDriverRelease,
};

#ifdef __cplusplus
extern "C" {
#endif
HDF_INIT(g_audioDdkDriverEntry);
#ifdef __cplusplus
}
#endif
