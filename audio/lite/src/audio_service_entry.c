/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/**
 * @file audio_service_entry.c
 *
 * @brief HDF driver entry of the lite audio HDI service (mini platform).
 *
 * On small (L1 linux) the upper layer obtains the manager through the passthrough
 * proxy: IAudioManagerGet(true) -> dlopen -> AudioManagerImplGetInstance. On mini
 * (liteos-m) there is no dlopen; the manager must be registered through the HDF
 * service manager so that the generated IAudioManagerGet(serviceName) ->
 * DevSvcManagerClntGetService(serviceName) can find it. This file provides the
 * HdfDriverEntry for that registration. Compile it on mini only (the small build
 * does not need it; the passthrough dlopen path is the primary entry there).
 *
 * HCS reference (see lite/hdf_config/audio_lite.hcs):
 *   moduleName = "lite_audio_service";
 *   serviceName = "audio_manager_service";
 */

#include "hdf_device_desc.h"
#include "hdf_log.h"

#include "audio_service.h"

#define HDF_LOG_TAG audio_service_entry

static int HdfAudioManagerBind(struct HdfDeviceObject *deviceObject)
{
    if (deviceObject == NULL) {
        return HDF_ERR_INVALID_PARAM;
    }
    /*
     * The service is the IAudioManager function table itself; the generated
     * header casts the DevSvcManagerClntGetService return value back to
     * struct IAudioManager*.
     */
    deviceObject->service = (struct IDeviceIoService *)AudioManagerImplGetInstance();
    if (deviceObject->service == NULL) {
        HDF_LOGE("%{public}s: AudioManagerImplGetInstance failed", __func__);
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static int HdfAudioManagerInit(struct HdfDeviceObject *deviceObject)
{
    (void)deviceObject;
    return HDF_SUCCESS;
}

static void HdfAudioManagerRelease(struct HdfDeviceObject *deviceObject)
{
    (void)deviceObject;
}

struct HdfDriverEntry g_audioManagerEntry = {
    .moduleVersion = 1,
    .moduleName = "lite_audio_service",
    .Bind = HdfAudioManagerBind,
    .Init = HdfAudioManagerInit,
    .Release = HdfAudioManagerRelease,
};

HDF_INIT(g_audioManagerEntry);
