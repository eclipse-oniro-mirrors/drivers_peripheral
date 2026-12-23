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

#include "audio_codec_base.h"
#include "audio_codec_if.h"
#include "audio_core.h"
#include "audio_host.h"
#include "audio_parse.h"
#include "audio_sapm.h"
#include "audio_uhdf_log.h"
#include "hcs_dm_parser.h"
#include "codec_driver.h"
#include "device_common.h"
#include "osal_mem.h"
#include "osal_mutex.h"
#include <unistd.h>

#define HDF_LOG_TAG HDF_AUDIO_HAL_HOST

const char *CONFIG_PATH_NAME = HDF_CONFIG_DIR "/audio_codec_path_config.hcb";

struct AudioCodecOps g_codecOps = {
    .HwParams = HwParams,
    .Read = Read,
    .Write = Write,
    .Startup = Startup,
    .SceneSelect = SceneSelect,
    .UpdateRoute = UpdateRoute,
    .Start = Start,
    .Stop = Stop,
    .SetVolume = SetVolume,
    .GetVolume = GetVolume,
    .SetMute = SetMute,
    .GetMute = GetMute,
    .SetGain = SetGain,
    .GetGain = GetGain,
    .SetChannelMode = SetChannelMode,
    .GetChannelMode = GetChannelMode,
    .GetVolumeThreshold = GetVolumeThreshold,
    .GetGainThreshold = GetGainThreshold,
    .ShutDown = ShutDown,
};

static int32_t ParseHCSConfiguration(struct CodecDevice *codec, const char *devCodecServiceName)
{
    const struct DeviceResourceIface *devResIns = NULL;
    const struct DeviceResourceNode *rootNode = NULL;
    const struct DeviceResourceNode *codecNode = NULL;
    struct AudioRegCfgData *configData = NULL;
    int ret;

    if (codec == NULL || devCodecServiceName == NULL) {
        AUDIO_FUNC_LOGE("input param is null.");
        return HDF_FAILURE;
    }

    ReleaseHcsTree();
    devResIns = DeviceResourceGetIfaceInstance(HDF_CONFIG_SOURCE);
    if (devResIns == NULL) {
        AUDIO_FUNC_LOGE("get hcs interface failed.");
        return HDF_FAILURE;
    }

    SetHcsBlobPath(CONFIG_PATH_NAME);
    rootNode = devResIns->GetRootNode();
    if (rootNode == NULL) {
        AUDIO_FUNC_LOGE("GetRootNode failed");
        return HDF_FAILURE;
    }
    if (rootNode->name != NULL) {
        AUDIO_FUNC_LOGI("rootNode = %{public}s", rootNode->name);
    }
    codecNode = devResIns->GetChildNode(rootNode, devCodecServiceName);
    if (codecNode == NULL) {
        AUDIO_FUNC_LOGW("codecNode is null");
        return HDF_ERR_NOT_SUPPORT;
    }
    codec->devData->regConfig = (struct AudioRegCfgData *)OsalMemCalloc(sizeof(*(codec->devData->regConfig)));
    if (codec->devData->regConfig == NULL) {
        AUDIO_FUNC_LOGE("malloc AudioRegCfgData fail!");
        return HDF_FAILURE;
    }
    configData = codec->devData->regConfig;
    ret = AudioGetSapmPathConfig(devResIns, codecNode, configData);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioMemFree((void **)&codec->devData->regConfig);
        return ret;
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

static int32_t InitCodecData(struct CodecData *devData, const char *devCodecServiceName, struct CodecDevice *codec)
{
    int32_t ret;

    ret = Init(devData, devCodecServiceName);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("codec device init failed");
        return ret;
    }

    devData->ops = &g_codecOps;
    codec->devData = devData;
    devData->portInfo.capture.portDirection = PORT_IN;
    devData->portInfo.render.portDirection = PORT_OUT;
    devData->renderRunning = false;
    devData->captureRunning = false;
    OsalMutexInit(&codec->devData->mutex);
    return HDF_SUCCESS;
}

static int32_t ParseCodecSapmConfig(struct CodecDevice *codec, const char *devCodecServiceName)
{
    int32_t ret;

    if (access(CONFIG_PATH_NAME, F_OK) != 0) {
        AUDIO_FUNC_LOGW("Codec does not have a sapm configuration file!");
        return HDF_SUCCESS;
    }

    ret = ParseHCSConfiguration(codec, devCodecServiceName);
    if (ret != HDF_SUCCESS) {
        if (ret == HDF_ERR_NOT_SUPPORT) {
            AUDIO_FUNC_LOGW("Codec is not support sapm");
            return HDF_SUCCESS;
        }
        AUDIO_FUNC_LOGE("ParseHCSConfiguration failed");
        return ret;
    }

    ret = CodecSetConfigInfoOfControls(codec->devData);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("CodecSetConfigInfoOfControls failed");
        return ret;
    }
    return HDF_SUCCESS;
}

static int32_t InitSapmComponentsAndControls(struct AudioCard *audioCard, struct CodecData *devData)
{
    if (AudioSapmNewComponents(audioCard, devData->sapmComponents, devData->numSapmComponent) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("new components failed.");
        return HDF_FAILURE;
    }

    if (AudioSapmAddRoutes(audioCard, devData->sapmRoutes, devData->numSapmRoutes) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("add route failed.");
        return HDF_FAILURE;
    }

    if (AudioSapmNewControls(audioCard) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("add sapm controls failed.");
        return HDF_FAILURE;
    }

    if (AudioSapmSleep(audioCard) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("add sapm sleep modular failed.");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static void ReleaseCodecData(struct CodecData *devData)
{
    if (devData == NULL) {
        return;
    }

    if (devData->codecService != NULL) {
        (void)Release(devData);
    }
    AudioReleaseSapmPathConfig(devData->regConfig);
    AudioMemFree((void **)&devData->regConfig);
    AudioMemFree((void **)&devData->sapmComponents);
    AudioMemFree((void **)&devData->sapmRoutes);
    AudioMemFree((void **)&devData->controls);
    (void)OsalMutexDestroy(&devData->mutex);
    OsalMemFree(devData);
}

int32_t AudioCodecInit(struct AudioCard *audioCard, struct CodecDevice *codec)
{
    int32_t ret;
    struct CodecData *devData = NULL;
    const char *devCodecServiceName = NULL;

    if (audioCard == NULL || codec == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL");
        return HDF_FAILURE;
    }

    devCodecServiceName = audioCard->configData.codecName;
    if (devCodecServiceName == NULL) {
        AUDIO_FUNC_LOGE("input param platform name is NULL");
        return HDF_FAILURE;
    }

    devData = (struct CodecData *)OsalMemCalloc(sizeof(*devData));
    if (devData == NULL) {
        AUDIO_FUNC_LOGE("malloc PlatformData fail!");
        return HDF_FAILURE;
    }

    ret = InitCodecData(devData, devCodecServiceName, codec);
    if (ret != HDF_SUCCESS) {
        OsalMemFree(devData);
        return ret;
    }

    ret = ParseCodecSapmConfig(codec, devCodecServiceName);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("ParseCodecSapmConfig failed");
        ReleaseCodecData(devData);
        codec->devData = NULL;
        return ret;
    }

    if (devData->sapmComponents != NULL) {
        ret = InitSapmComponentsAndControls(audioCard, devData);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("InitSapmComponentsAndControls failed");
            ReleaseCodecData(devData);
            codec->devData = NULL;
            return HDF_FAILURE;
        }
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCodecRelease(struct AudioCard *audioCard, struct CodecDevice *device)
{
    if (device == NULL) {
        AUDIO_FUNC_LOGE("input param device is NULL");
        return HDF_ERR_INVALID_OBJECT;
    }

    ReleaseCodecData(device->devData);
    device->devData = NULL;

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}
