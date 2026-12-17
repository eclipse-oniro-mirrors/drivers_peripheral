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

#include "audio_core.h"
#include "audio_dai_if.h"
#include "audio_host.h"
#include "audio_parse.h"
#include "audio_sapm.h"
#include "audio_uhdf_log.h"
#include "dai_driver.h"
#include "device_common.h"
#include "osal_mem.h"

#define HDF_LOG_TAG HDF_AUDIO_HAL_HOST

struct AudioDaiOps g_daiOps = {
    .Read = DaiRead,
    .Write = DaiWrite,
    .Startup = DaiStartup,
    .HwParams = DaiHwParams,
    .Start = DaiStart,
    .Stop = DaiStop,
    .Shutdown = DaiShutdown,
};

int32_t AudioDaiInit(struct AudioCard *audioCard, struct DaiDevice *cpuDai)
{
    int ret;
    struct DaiData *devData = NULL;
    const char *devDaiServiceName = NULL;

    if (audioCard == NULL || cpuDai == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL");
        return HDF_FAILURE;
    }

    devDaiServiceName = audioCard->configData.cpuDaiName;
    if (devDaiServiceName == NULL) {
        AUDIO_FUNC_LOGW("input param platform name is NULL");
        return HDF_SUCCESS;
    }

    devData = (struct DaiData *)OsalMemCalloc(sizeof(*devData));
    if (devData == NULL) {
        AUDIO_FUNC_LOGE("malloc PlatformData fail!");
        return HDF_FAILURE;
    }

    ret = DaiInit(devData, devDaiServiceName);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        OsalMemFree(devData);
        return ret;
    }

    devData->ops = &g_daiOps;
    cpuDai->devData = devData;

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioDaiRelease(struct AudioCard *audioCard, struct DaiDevice *dai)
{
    if (dai->devData != NULL) {
        DaiRelease(dai->devData);
        OsalMemFree(dai->devData);
        dai->devData = NULL;
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}
