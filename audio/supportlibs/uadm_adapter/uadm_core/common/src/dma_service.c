/*
 * Copyright (c) 2026 SwanLink (Jiangsu) Technology Development Co., LTD.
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

#include "audio_codec_if.h"
#include "audio_core.h"
#include "audio_host.h"
#include "audio_parse.h"
#include "audio_sapm.h"
#include "audio_uhdf_log.h"
#include "device_common.h"
#include "dma_driver.h"
#include "osal_mem.h"

#define HDF_LOG_TAG HDF_AUDIO_HAL_HOST

struct AudioDmaOps g_dmaOps = {
    .DmaBufAlloc = DmaBufAlloc,
    .DmaBufFree = DmaBufFree,
    .DmaConfigHwParams = DmaConfigHwParams,
    .DmaPointer = DmaPointer,
    .DmaPrep = DmaPrep,
    .DmaRead = DmaRead,
    .DmaStart = DmaStart,
    .DmaStop = DmaStop,
    .DmaPause = DmaPause,
    .DmaResume = DmaResume,
    .DmaWrite = DmaWrite,
};

int32_t AudioPlatformInit(const struct AudioCard *audioCard, struct PlatformDevice *platform)
{
    int ret;
    struct PlatformData *platformData = NULL;
    const char *devDmaServiceName;

    if (audioCard == NULL || platform == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL");
        return HDF_FAILURE;
    }

    devDmaServiceName = audioCard->configData.platformName;
    if (devDmaServiceName == NULL) {
        AUDIO_FUNC_LOGE("input param platform name is NULL");
        return HDF_FAILURE;
    }

    platformData = (struct PlatformData *)OsalMemCalloc(sizeof(*platformData));
    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("malloc PlatformData fail!");
        return HDF_FAILURE;
    }

    ret = DmaInit(platformData, devDmaServiceName);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("DmaInit fail!");
        OsalMemFree(platformData);
        return HDF_FAILURE;
    }

    platform->devData = platformData;
    platform->devData->ops = &g_dmaOps;

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t PlatformRelease(struct AudioCard *audioCard, struct PlatformDevice *platform)
{
    if (audioCard == NULL || platform == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL");
        return HDF_FAILURE;
    }

    if (platform->devData != NULL) {
        DmaRelease(platform->devData);
        OsalMemFree(platform->devData);
        platform->devData = NULL;
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}
