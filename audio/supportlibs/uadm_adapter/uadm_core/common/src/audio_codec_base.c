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
#include "audio_parse.h"
#include "audio_sapm.h"
#include "audio_uhdf_log.h"
#include "hdf_base.h"
#include "osal_time.h"

#define HDF_LOG_TAG HDF_AUDIO_UADM

#define COMM_SHIFT_8BIT 8
#define COMM_MASK_FF    0xFF
#define COMM_WAIT_TIMES 10 // ms

#define I2C_REG_LEN        1
#define I2C_REG_MSGLEN     3
#define I2C_MSG_NUM        2
#define I2C_MSG_BUF_SIZE_1 1
#define I2C_MSG_BUF_SIZE_2 2
#define MIXER_IFACE_INDEX  2

int32_t AudioCodecStartup(struct CodecDevice *codec, enum AudioStreamType streamType)
{
    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL &&
        codec->devData->ops->Startup != NULL) {
        return codec->devData->ops->Startup(codec->devData, streamType);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCodecSceneSelect(struct CodecDevice *codec, enum AudioStreamType streamType, enum AudioCategory type)
{
    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL &&
        codec->devData->ops->SceneSelect != NULL) {
        return codec->devData->ops->SceneSelect(codec->devData, streamType, type);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCodecUpdateRoute(struct CodecDevice *codec, enum AudioStreamType streamType, enum AudioPortPin descPins)
{
    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL &&
        codec->devData->ops->UpdateRoute != NULL) {
        return codec->devData->ops->UpdateRoute(codec->devData, streamType, descPins);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCodeHwParams(
    struct CodecDevice *codec, const struct AudioPcmHwParams *param, enum AudioStreamType streamType)
{
    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL &&
        codec->devData->ops->HwParams != NULL) {
        return codec->devData->ops->HwParams(codec->devData, param, streamType);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCodeStart(struct AudioCard *card, struct CodecDevice *codec, enum AudioStreamType streamType)
{
    int32_t ret;

    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL && codec->devData->ops->Start != NULL) {
        ret = codec->devData->ops->Start(codec->devData, streamType);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("Start fail.");
            return HDF_FAILURE;
        }

        if (streamType == AUDIO_RENDER_STREAM) {
            codec->devData->renderRunning = true;
        } else {
            codec->devData->captureRunning = true;
        }
    }

    if (card != NULL) {
        if (AudioSampPowerUp(card) != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("PowerUp fail.");
            return HDF_FAILURE;
        }

        if (AudioSampSetPowerMonitor(card, false) != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("Set power monitor fail.");
            return HDF_FAILURE;
        }
    }
    AUDIO_FUNC_LOGI("Success");

    return HDF_SUCCESS;
}

int32_t AudioCodeStop(struct AudioCard *card, struct CodecDevice *codec, enum AudioStreamType streamType)
{
    int ret;

    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL && codec->devData->ops->Stop != NULL) {
        ret = codec->devData->ops->Stop(codec->devData, streamType);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("Stop fail.");
            return HDF_FAILURE;
        }

        if (streamType == AUDIO_RENDER_STREAM) {
            codec->devData->renderRunning = false;
        } else {
            codec->devData->captureRunning = false;
        }
    }

    if (card != NULL && !codec->devData->renderRunning && !codec->devData->captureRunning) {
        if (AudioSampSetPowerMonitor(card, true) != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("Set power monitor fail.");
            return HDF_FAILURE;
        }
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCodePause(struct AudioCard *card, struct CodecDevice *codec, enum AudioStreamType streamType)
{
    int ret;

    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL && codec->devData->ops->Pause != NULL) {
        ret = codec->devData->ops->Pause(codec->devData, streamType);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("Pause fail.");
            return HDF_FAILURE;
        }

        if (streamType == AUDIO_RENDER_STREAM) {
            codec->devData->renderRunning = false;
        } else {
            codec->devData->captureRunning = false;
        }
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCodeResume(struct AudioCard *card, struct CodecDevice *codec, enum AudioStreamType streamType)
{
    int ret;

    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL && codec->devData->ops->Resume != NULL) {
        ret = codec->devData->ops->Resume(codec->devData, streamType);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("Resume fail.");
            return HDF_FAILURE;
        }

        if (streamType == AUDIO_RENDER_STREAM) {
            codec->devData->renderRunning = true;
        } else {
            codec->devData->captureRunning = true;
        }
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCodeSetVolume(struct CodecDevice *codec, enum AudioStreamType streamType, uint32_t value)
{
    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL &&
        codec->devData->ops->SetVolume != NULL) {
        return codec->devData->ops->SetVolume(codec->devData, streamType, value);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCodeGetVolume(struct CodecDevice *codec, enum AudioStreamType streamType, uint32_t *value)
{
    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL &&
        codec->devData->ops->GetVolume != NULL) {
        return codec->devData->ops->GetVolume(codec->devData, streamType, value);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCodeSetMute(struct CodecDevice *codec, enum AudioStreamType streamType, bool value)
{
    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL &&
        codec->devData->ops->SetMute != NULL) {
        return codec->devData->ops->SetMute(codec->devData, streamType, value);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCodeGetMute(struct CodecDevice *codec, enum AudioStreamType streamType, bool *value)
{
    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL &&
        codec->devData->ops->GetMute != NULL) {
        return codec->devData->ops->GetMute(codec->devData, streamType, value);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCodeSetGain(struct CodecDevice *codec, enum AudioStreamType streamType, uint32_t value)
{
    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL &&
        codec->devData->ops->SetGain != NULL) {
        return codec->devData->ops->SetGain(codec->devData, streamType, value);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCodeGetGain(struct CodecDevice *codec, enum AudioStreamType streamType, uint32_t *value)
{
    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL &&
        codec->devData->ops->GetGain != NULL) {
        return codec->devData->ops->GetGain(codec->devData, streamType, value);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCodeSetChannelMode(struct CodecDevice *codec, enum AudioStreamType streamType, enum AudioChannelMode value)
{
    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL &&
        codec->devData->ops->SetChannelMode != NULL) {
        return codec->devData->ops->SetChannelMode(codec->devData, streamType, value);
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCodeGetChannelMode(
    struct CodecDevice *codec, enum AudioStreamType streamType, enum AudioChannelMode *value)
{
    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL &&
        codec->devData->ops->GetChannelMode != NULL) {
        return codec->devData->ops->GetChannelMode(codec->devData, streamType, value);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCodeGetVolumeThreshold(
    struct CodecDevice *codec, enum AudioStreamType streamType, uint32_t *min, uint32_t *max)
{
    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL &&
        codec->devData->ops->GetVolumeThreshold != NULL) {
        return codec->devData->ops->GetVolumeThreshold(codec->devData, streamType, min, max);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCodeGetGainThreshold(
    struct CodecDevice *codec, enum AudioStreamType streamType, uint32_t *min, uint32_t *max)
{
    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL &&
        codec->devData->ops->GetGainThreshold != NULL) {
        return codec->devData->ops->GetGainThreshold(codec->devData, streamType, min, max);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCodecShutDown(struct CodecDevice *codec, enum AudioStreamType streamType)
{
    if (codec != NULL && codec->devData != NULL && codec->devData->ops != NULL &&
        codec->devData->ops->ShutDown != NULL) {
        return codec->devData->ops->ShutDown(codec->devData, streamType);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

static int32_t SapmCtrlToSapmComp(
    struct AudioSapmComponent *sapmComponents, struct AudioRegCfgGroupNode **regCfgGroup, uint16_t index)
{
    struct AudioSapmCompConfig *sapmCompItem = NULL;

    if (sapmComponents == NULL || regCfgGroup == NULL || regCfgGroup[AUDIO_SAPM_COMP_GROUP] == NULL) {
        AUDIO_FUNC_LOGE("input para is NULL.");
        return HDF_FAILURE;
    }

    sapmCompItem = regCfgGroup[AUDIO_SAPM_COMP_GROUP]->sapmCompItem;
    if (sapmCompItem == NULL) {
        AUDIO_FUNC_LOGE("sapmCompItem is NULL.");
        return HDF_FAILURE;
    }

    sapmComponents[index].componentName = (char *)sapmCompItem[index].name;
    sapmComponents[index].reg = sapmCompItem[index].reg;
    sapmComponents[index].sapmType = sapmCompItem[index].sapmType;
    sapmComponents[index].mask = sapmCompItem[index].mask;
    sapmComponents[index].shift = sapmCompItem[index].shift;
    sapmComponents[index].invert = sapmCompItem[index].invert;
    sapmComponents[index].kcontrolsNum = sapmCompItem[index].kcontrolsNum;

    return HDF_SUCCESS;
}

static int32_t CodecSetSapmKcontrolInfo(
    struct AudioKcontrol *audioSapmControls, struct AudioRegCfgGroupNode **regCfgGroup)
{
    uint16_t index;
    struct AudioSapmCtrlConfig *ctlSapmRegCfgItem = NULL;

    if (audioSapmControls == NULL || regCfgGroup == NULL) {
        AUDIO_FUNC_LOGE("input para is NULL.");
        return HDF_FAILURE;
    }
    if (regCfgGroup[AUDIO_SAPM_CTRL_GROUP] == NULL) {
        AUDIO_FUNC_LOGE("codec config hcs configuration file is no configuration information for sapm");
        return HDF_SUCCESS;
    }

    ctlSapmRegCfgItem = regCfgGroup[AUDIO_SAPM_CTRL_GROUP]->regCfgItem;
    if (ctlSapmRegCfgItem == NULL) {
        AUDIO_FUNC_LOGE("sapmCtrlItem, ctlSapmRegCfgItem is NULL.");
        return HDF_FAILURE;
    }

    for (index = 0; index < regCfgGroup[AUDIO_SAPM_CTRL_GROUP]->itemNum; index++) {
        audioSapmControls[index].iface = MIXER_IFACE_INDEX;
        audioSapmControls[index].name = ctlSapmRegCfgItem[index].name;
        audioSapmControls[index].privateValue = (unsigned long)(uintptr_t)(void *)(&ctlSapmRegCfgItem[index]);
        audioSapmControls[index].Info = AudioInfoCtrlOps;
        audioSapmControls[index].Get = AudioCodecSapmGetCtrlOps;
        audioSapmControls[index].Set = AudioCodecSapmSetCtrlOps;
    }

    return HDF_SUCCESS;
}

static int32_t CodecSetSapmRouteInfo(struct CodecData *codeData, struct AudioRegCfgGroupNode **regCfgGroup)
{
    uint32_t index;

    if (codeData == NULL || regCfgGroup == NULL) {
        AUDIO_FUNC_LOGE("input para is NULL.");
        return HDF_FAILURE;
    }
    if (regCfgGroup[AUDIO_ROUTE_CFG_GROUP] == NULL) {
        AUDIO_FUNC_LOGW("codec config hcs configuration file is no configuration route for sapm");
        return HDF_SUCCESS;
    }
    codeData->numSapmRoutes = regCfgGroup[AUDIO_ROUTE_CFG_GROUP]->itemNum;

    if (codeData->numSapmRoutes == 0) {
        AUDIO_FUNC_LOGE("numSapmRoutes is 0.");
        return HDF_FAILURE;
    }
    codeData->sapmRoutes =
        (struct AudioSapmRoute *)OsalMemCalloc(codeData->numSapmRoutes * sizeof(struct AudioSapmRoute));
    if (codeData->sapmRoutes == NULL) {
        AUDIO_FUNC_LOGE("OsalMemCalloc failed.");
        return HDF_FAILURE;
    }

    if (regCfgGroup[AUDIO_ROUTE_CFG_GROUP]->routeItem == NULL) {
        AUDIO_FUNC_LOGE("routeItem is NULL.");
        return HDF_FAILURE;
    }

    for (index = 0; index < codeData->numSapmRoutes; index++) {
        codeData->sapmRoutes[index].sink = regCfgGroup[AUDIO_ROUTE_CFG_GROUP]->routeItem[index].sink;
        if (strcmp(regCfgGroup[AUDIO_ROUTE_CFG_GROUP]->routeItem[index].control, "NULL") == 0) {
            codeData->sapmRoutes[index].control = NULL;
        } else {
            codeData->sapmRoutes[index].control = regCfgGroup[AUDIO_ROUTE_CFG_GROUP]->routeItem[index].control;
        }
        codeData->sapmRoutes[index].source = regCfgGroup[AUDIO_ROUTE_CFG_GROUP]->routeItem[index].source;
    }

    return HDF_SUCCESS;
}

static int32_t ValidateSapmConfigParams(struct CodecData *codeData, struct AudioRegCfgGroupNode **regCfgGroup)
{
    if (codeData == NULL || regCfgGroup == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL.");
        return HDF_FAILURE;
    }
    if (regCfgGroup[AUDIO_SAPM_COMP_GROUP] == NULL || regCfgGroup[AUDIO_SAPM_CTRL_GROUP] == NULL) {
        AUDIO_FUNC_LOGW("codec config hcs configuration file is no configuration information for sapm");
        return HDF_SUCCESS;
    }
    if (regCfgGroup[AUDIO_SAPM_COMP_GROUP]->sapmCompItem == NULL) {
        AUDIO_FUNC_LOGE("sapmCompItem is NULL.");
        return HDF_FAILURE;
    }
    if (regCfgGroup[AUDIO_SAPM_CTRL_GROUP]->itemNum == 0) {
        AUDIO_FUNC_LOGE("itemNum is 0.");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static struct AudioKcontrol *AllocAudioSapmControls(uint32_t itemNum)
{
    struct AudioKcontrol *audioSapmControls = NULL;

    audioSapmControls = (struct AudioKcontrol *)OsalMemCalloc(itemNum * sizeof(struct AudioKcontrol));
    if (audioSapmControls == NULL) {
        AUDIO_FUNC_LOGE("OsalMemCalloc failed.");
    }
    return audioSapmControls;
}

static struct AudioSapmComponent *AllocSapmComponents(uint32_t numSapmComponent)
{
    struct AudioSapmComponent *sapmComponents = NULL;

    sapmComponents = (struct AudioSapmComponent *)OsalMemCalloc(numSapmComponent * sizeof(struct AudioSapmComponent));
    if (sapmComponents == NULL) {
        AUDIO_FUNC_LOGE("OsalMemCalloc failed.");
    }
    return sapmComponents;
}

static int32_t InitSapmComponentKcontrols(struct AudioSapmComponent *sapmComponent,
    const struct AudioSapmCompConfig *sapmCompItem, uint32_t index, uint32_t kcontrolsNum)
{
    sapmComponent[index].kcontrolNews =
        (struct AudioKcontrol **)OsalMemCalloc(kcontrolsNum * sizeof(struct AudioKcontrol *));
    if (sapmComponent[index].kcontrolNews == NULL) {
        AUDIO_FUNC_LOGE("OsalMemCalloc failed.");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static void MatchKcontrolToComponent(struct AudioKcontrol **kcontrolNews, const struct AudioKcontrol *audioSapmControls,
    const char **controlName, uint32_t kcontrolsNum, uint32_t controlNum)
{
    for (uint32_t i = 0; i < kcontrolsNum; i++) {
        for (uint32_t j = 0; j < controlNum; j++) {
            if (strcmp(controlName[i], audioSapmControls[j].name) == 0) {
                kcontrolNews[i] = (struct AudioKcontrol *)&audioSapmControls[j];
            }
        }
    }
}

static void FreeSapmConfigResources(struct AudioKcontrol *audioSapmControls, struct AudioSapmComponent *sapmComponents)
{
    if (audioSapmControls != NULL) {
        OsalMemFree(audioSapmControls);
    }
    if (sapmComponents != NULL) {
        OsalMemFree(sapmComponents);
    }
}

static int32_t ProcessSapmComponents(struct CodecData *codeData, struct AudioRegCfgGroupNode **regCfgGroup,
    struct AudioKcontrol *audioSapmControls, uint32_t controlNum)
{
    uint16_t index;
    struct AudioSapmCompConfig *sapmCompItem = NULL;

    sapmCompItem = regCfgGroup[AUDIO_SAPM_COMP_GROUP]->sapmCompItem;
    for (index = 0; index < codeData->numSapmComponent; index++) {
        if (SapmCtrlToSapmComp(codeData->sapmComponents, regCfgGroup, index)) {
            AUDIO_FUNC_LOGE("SapmCtrlToSapmComp failed.");
            FreeSapmConfigResources(audioSapmControls, codeData->sapmComponents);
            codeData->sapmComponents = NULL;
            return HDF_FAILURE;
        }
        if (sapmCompItem[index].kcontrolsNum == 0) {
            continue;
        }
        if (InitSapmComponentKcontrols(codeData->sapmComponents, sapmCompItem,
                                       index, sapmCompItem[index].kcontrolsNum) != HDF_SUCCESS) {
            FreeSapmConfigResources(audioSapmControls, codeData->sapmComponents);
            codeData->sapmComponents = NULL;
            return HDF_FAILURE;
        }
        MatchKcontrolToComponent(codeData->sapmComponents[index].kcontrolNews, audioSapmControls,
            (const char **)sapmCompItem[index].controlName, sapmCompItem[index].kcontrolsNum, controlNum);
    }
    return HDF_SUCCESS;
}

static int32_t CodecSetSapmConfigInfo(struct CodecData *codeData, struct AudioRegCfgGroupNode **regCfgGroup)
{
    int32_t ret;
    uint32_t controlNum;
    struct AudioKcontrol *audioSapmControls = NULL;

    if (ValidateSapmConfigParams(codeData, regCfgGroup) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }
    if (regCfgGroup[AUDIO_SAPM_COMP_GROUP] == NULL || regCfgGroup[AUDIO_SAPM_CTRL_GROUP] == NULL) {
        return HDF_SUCCESS;
    }

    audioSapmControls = AllocAudioSapmControls(regCfgGroup[AUDIO_SAPM_CTRL_GROUP]->itemNum);
    if (audioSapmControls == NULL) {
        return HDF_FAILURE;
    }

    controlNum = regCfgGroup[AUDIO_SAPM_CTRL_GROUP]->itemNum;
    if (CodecSetSapmKcontrolInfo(audioSapmControls, regCfgGroup) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("CodecSetSapmKcontrolInfo failed.");
        OsalMemFree(audioSapmControls);
        return HDF_FAILURE;
    }

    codeData->numSapmComponent = regCfgGroup[AUDIO_SAPM_COMP_GROUP]->itemNum;
    if (codeData->numSapmComponent == 0) {
        AUDIO_FUNC_LOGE("numSapmComponent is 0.");
        OsalMemFree(audioSapmControls);
        return HDF_FAILURE;
    }

    codeData->sapmComponents = AllocSapmComponents(codeData->numSapmComponent);
    if (codeData->sapmComponents == NULL) {
        OsalMemFree(audioSapmControls);
        return HDF_FAILURE;
    }

    ret = ProcessSapmComponents(codeData, regCfgGroup, audioSapmControls, controlNum);
    if (ret != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

int32_t CodecSetConfigInfoOfControls(struct CodecData *codeData)
{
    struct AudioIdInfo *audioIdInfo = NULL;
    struct AudioRegCfgGroupNode **regCfgGroup = NULL;

    if (codeData == NULL || codeData->regConfig == NULL) {
        AUDIO_FUNC_LOGE("input para is NULL.");
        return HDF_FAILURE;
    }

    audioIdInfo = &(codeData->regConfig->audioIdInfo);
    regCfgGroup = codeData->regConfig->audioRegParams;
    if (audioIdInfo == NULL || regCfgGroup == NULL) {
        AUDIO_FUNC_LOGE("audioIdInfo or regCfgGroup is NULL.");
        return HDF_FAILURE;
    }

    if (CodecSetSapmConfigInfo(codeData, regCfgGroup) != HDF_SUCCESS) {
        if (codeData->controls != NULL) {
            OsalMemFree(codeData->controls);
        }
        codeData->controls = NULL;
        AUDIO_FUNC_LOGE("CodecSetSapmConfigInfo failed");
        return HDF_FAILURE;
    }

    if (CodecSetSapmRouteInfo(codeData, regCfgGroup) != HDF_SUCCESS) {
        if (codeData->sapmRoutes != NULL) {
            OsalMemFree(codeData->sapmRoutes);
        }
        if (codeData->controls != NULL) {
            OsalMemFree(codeData->controls);
        }

        codeData->sapmRoutes = NULL;
        codeData->controls = NULL;
        AUDIO_FUNC_LOGE("CodecSetSapmRouteInfo failed");
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI("success");
    return HDF_SUCCESS;
}
