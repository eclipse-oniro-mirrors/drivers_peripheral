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

#include "audio_host.h"
#include "audio_codec_if.h"
#include "audio_core.h"
#include "audio_parse.h"
#include "audio_sapm.h"
#include "audio_uhdf_log.h"
#include "hcs_dm_parser.h"

#define HDF_LOG_TAG HDF_AUDIO_UADM

static const char *CARD_INFO_CONFIG = HDF_CONFIG_DIR "/audio_cards_config.json";
bool g_audioCardInit = false;

static int32_t AudioCardsInit(void);
void AudioCardRelease(void);

struct DListHead *g_cardManagerList = NULL;

/* Get all sound card instance */
const struct DListHead *GetAllCardInstance(void)
{
    int ret;
    AUDIO_FUNC_LOGI("entry");

    if (g_cardManagerList != NULL) {
        AUDIO_FUNC_LOGI("success");
        return g_cardManagerList;
    }

    g_cardManagerList = (struct DListHead *)OsalMemCalloc(sizeof(struct DListHead));
    if (g_cardManagerList == NULL) {
        AUDIO_FUNC_LOGE("g_cardManagerList is null.");
        return NULL;
    }

    DListHeadInit(g_cardManagerList);
    ret = AudioCardsInit();
    if (ret != HDF_SUCCESS) {
        AudioCardRelease();
        AUDIO_FUNC_LOGE("AudioCardsInit failed.");
        return NULL;
    }

    if (DListIsEmpty(g_cardManagerList)) {
        AudioMemFree((void **)&g_cardManagerList);
        AUDIO_FUNC_LOGE("g_cardManager is empty.");
        return NULL;
    }

    AUDIO_FUNC_LOGI("success");
    return g_cardManagerList;
}

/* Get a sound card instance */
struct AudioCard *GetCardInstance(const char *serviceName)
{
    struct AudioCard *audioCard = NULL;

    if (serviceName == NULL) {
        AUDIO_FUNC_LOGE("serviceName is NULL.");
        return NULL;
    }

    if (DListIsEmpty(g_cardManagerList)) {
        AUDIO_FUNC_LOGE("g_cardManager is empty.");
        return NULL;
    }

    DLIST_FOR_EACH_ENTRY(audioCard, g_cardManagerList, struct AudioCard, list) {
        if (strcmp(audioCard->configData.cardServiceName, serviceName) == 0) {
            return audioCard;
        }
    }
    AUDIO_FUNC_LOGE("serviceName is %{public}s.", serviceName);
    return NULL;
}

struct AudioCard *GetCardInstanceFromCodec(const char *codecServiceName)
{
    struct AudioCard *audioCard = NULL;

    if (codecServiceName == NULL) {
        AUDIO_FUNC_LOGE("serviceName is NULL.");
        return NULL;
    }

    AUDIO_FUNC_LOGI("codecServiceName: %{public}s", codecServiceName);

    if (DListIsEmpty(g_cardManagerList)) {
        AUDIO_FUNC_LOGE("g_cardManager is empty.");
        return NULL;
    }

    DLIST_FOR_EACH_ENTRY(audioCard, g_cardManagerList, struct AudioCard, list) {
        AUDIO_FUNC_LOGI("codecName: %{public}s", audioCard->configData.codecName);
        if (strcmp(audioCard->configData.codecName, codecServiceName) == 0) {
            return audioCard;
        }
    }

    AUDIO_FUNC_LOGE("codecServiceName: %{public}s", codecServiceName);
    return NULL;
}

static int32_t AudioCodecDevInit(struct AudioCard *audioCard)
{
    struct AudioRuntimeDevices *rtd = NULL;
    struct CodecDevice *codec = NULL;
    int ret;
    AUDIO_FUNC_LOGD("entry.");

    if (audioCard == NULL) {
        AUDIO_FUNC_LOGE("audioCard is NULL.");
        return HDF_ERR_IO;
    }
    rtd = audioCard->rtd;
    if (rtd == NULL) {
        AUDIO_FUNC_LOGE("rtd is NULL.");
        return HDF_ERR_IO;
    }

    codec = (struct CodecDevice *)OsalMemCalloc(sizeof(*codec));
    if (codec == NULL) {
        AUDIO_FUNC_LOGE("malloc codec fail!");
        return HDF_FAILURE;
    }

    rtd->codec = codec;

    ret = AudioCodecInit(audioCard, codec);
    if (ret != HDF_SUCCESS) {
        OsalMemFree(codec);
        rtd->codec = NULL;
        AUDIO_FUNC_LOGE("AudioCodecInit fail!");
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI("success.");
    return HDF_SUCCESS;
}

static int32_t AudioPlatformDevInit(const struct AudioCard *audioCard)
{
    struct AudioRuntimeDevices *rtd = NULL;
    struct PlatformDevice *platform = NULL;
    int ret;

    if (audioCard == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL.");
        return HDF_ERR_IO;
    }
    AUDIO_FUNC_LOGD("entry.");

    rtd = audioCard->rtd;
    if (rtd == NULL) {
        AUDIO_FUNC_LOGE("Platform rtd is NULL.");
        return HDF_ERR_IO;
    }

    platform = (struct PlatformDevice *)OsalMemCalloc(sizeof(*platform));
    if (platform == NULL) {
        AUDIO_FUNC_LOGE("malloc PlatformData fail!");
        return HDF_FAILURE;
    }

    ret = AudioPlatformInit(audioCard, platform);
    if (ret != HDF_SUCCESS) {
        OsalMemFree(platform);
        AUDIO_FUNC_LOGE("AudioPlatformInit fail!");
        return HDF_FAILURE;
    }

    rtd->platform = platform;
    AUDIO_FUNC_LOGI("success.");
    return HDF_SUCCESS;
}

static int32_t AudioDspDevInit(const struct AudioCard *audioCard)
{
    struct AudioRuntimeDevices *rtd = NULL;
    struct DspDevice *dsp = NULL;
    int ret;

    if (audioCard == NULL) {
        AUDIO_FUNC_LOGE("audioCard is NULL.");
        return HDF_ERR_IO;
    }
    AUDIO_FUNC_LOGD("entry.");

    rtd = audioCard->rtd;
    if (rtd == NULL) {
        AUDIO_FUNC_LOGE("audioCard rtd object is NULL.");
        return HDF_ERR_IO;
    }

    dsp = (struct DspDevice *)OsalMemCalloc(sizeof(*dsp));
    if (dsp == NULL) {
        AUDIO_FUNC_LOGE("malloc dsp fail!");
        return HDF_FAILURE;
    }
    ret = AudioDspInit(audioCard, dsp);
    if (ret != HDF_SUCCESS) {
        OsalMemFree(dsp);
        AUDIO_FUNC_LOGE("AudioDspInit fail!");
        return HDF_FAILURE;
    }

    rtd->dsp = dsp;
    AUDIO_FUNC_LOGI("success.");
    return HDF_SUCCESS;
}

static int32_t AudioCpuDaiDevInit(struct AudioCard *audioCard)
{
    struct AudioRuntimeDevices *rtd = NULL;
    struct DaiDevice *cpuDai = NULL;
    int ret;

    if (audioCard == NULL) {
        AUDIO_FUNC_LOGE("audioCard is NULL.");
        return HDF_ERR_IO;
    }
    AUDIO_FUNC_LOGD("entry.");

    rtd = audioCard->rtd;
    if (rtd == NULL) {
        AUDIO_FUNC_LOGE("cpuDai rtd is NULL.");
        return HDF_ERR_IO;
    }

    cpuDai = (struct DaiDevice *)OsalMemCalloc(sizeof(*cpuDai));
    if (cpuDai == NULL) {
        AUDIO_FUNC_LOGE("malloc cpuDai fail!");
        return HDF_FAILURE;
    }

    ret = AudioDaiInit(audioCard, cpuDai);
    if (ret != HDF_SUCCESS) {
        OsalMemFree(cpuDai);
        AUDIO_FUNC_LOGE("AudioDaiInit fail!");
        return HDF_FAILURE;
    }
    rtd->cpuDai = cpuDai;

    AUDIO_FUNC_LOGI("success.");
    return HDF_SUCCESS;
}

static int32_t AudioInitDaiLink(struct AudioCard *audioCard)
{
    if (audioCard == NULL) {
        AUDIO_FUNC_LOGE("audioCard is NULL.");
        return HDF_ERR_IO;
    }
    AUDIO_FUNC_LOGD("entry.");

    if (AudioPlatformDevInit(audioCard) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Platform init fail.");
        return HDF_FAILURE;
    }

    if (AudioCpuDaiDevInit(audioCard) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("CpuDai init fail.");
        return HDF_FAILURE;
    }

    if (AudioCodecDevInit(audioCard) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("codec Device init fail.");
        return HDF_FAILURE;
    }

    if (AudioDspDevInit(audioCard) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Dsp Device init fail.");
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGD("success.");
    return HDF_SUCCESS;
}

static int32_t AudioCardDeviceInit(struct AudioCard *audioCard)
{
    int ret;

    if (audioCard == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    audioCard->standbyMode = AUDIO_TURN_STANDBY_LATER;
    audioCard->rtd = (struct AudioRuntimeDevices *)OsalMemCalloc(sizeof(struct AudioRuntimeDevices));
    if (audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("Malloc audioCard->rtd fail!");
        return HDF_ERR_MALLOC_FAIL;
    }

    /* Initialize controls list */
    DListHeadInit(&audioCard->list);
    DListHeadInit(&audioCard->controls);
    DListHeadInit(&audioCard->components);
    DListHeadInit(&audioCard->paths);
    DListHeadInit(&audioCard->sapmDirty);
    /* Initialize hardware device */
    ret = AudioInitDaiLink(audioCard);
    if (ret != HDF_SUCCESS) {
        OsalMemFree(audioCard->rtd);
        audioCard->rtd = NULL;
        AUDIO_FUNC_LOGE("AudioInitDaiLink fail ret=%d", ret);
        return HDF_ERR_IO;
    }

    return HDF_SUCCESS;
}

int32_t AudioCardsInitByConfigData(struct AudioConfigInfo *configData)
{
    struct AudioCard *audioCard = NULL;
    int ret;

    if (configData == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    audioCard = (struct AudioCard *)OsalMemCalloc(sizeof(struct AudioCard));
    if (audioCard == NULL) {
        AUDIO_FUNC_LOGE("Malloc audioCard fail!");
        return HDF_FAILURE;
    }
    (void)memset_s(audioCard, sizeof(struct AudioCard), 0, sizeof(struct AudioCard));

    if (strcpy_s(audioCard->configData.cardServiceName, AUDIO_NAME_LENTH, configData->cardServiceName) != EOK ||
        strcpy_s(audioCard->configData.codecName, AUDIO_NAME_LENTH, configData->codecName) != EOK ||
        strcpy_s(audioCard->configData.platformName, AUDIO_NAME_LENTH, configData->platformName) != EOK ||
        strcpy_s(audioCard->configData.cpuDaiName, AUDIO_NAME_LENTH, configData->cpuDaiName) != EOK ||
        strcpy_s(audioCard->configData.dspName, AUDIO_NAME_LENTH, configData->dspName) != EOK) {
        AUDIO_FUNC_LOGE("copy card config names failed!");
        OsalMemFree(audioCard);
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI("cardServiceName: %{public}s", audioCard->configData.cardServiceName);
    AUDIO_FUNC_LOGI("cardServiceName = %{public}s", audioCard->configData.cardServiceName);
    AUDIO_FUNC_LOGI("codecName       = %{public}s", audioCard->configData.codecName);
    AUDIO_FUNC_LOGI("platformName    = %{public}s, cpuDaiNamei = %{public}s", audioCard->configData.platformName,
        audioCard->configData.cpuDaiName);
    AUDIO_FUNC_LOGI("dspName         = %{public}s", audioCard->configData.dspName);

    if (configData->deviceDescription != NULL) {
        audioCard->deviceDesc = configData->deviceDescription;
    }

    ret = AudioCardDeviceInit(audioCard);
    if (ret != HDF_SUCCESS) {
        OsalMemFree(audioCard);
        AUDIO_FUNC_LOGE("AudioCardDeviceInit fail ret=%d", ret);
        return ret;
    }
    /* sound card added to list */
    DListInsertTail(&audioCard->list, g_cardManagerList);
    return HDF_SUCCESS;
}

static int32_t AudioCardsInit(void)
{
    int32_t ret;
    struct AudioConfigInfo configData[MAX_CARD_NUMBER];
    uint32_t cardNumber = 0;

    (void)memset_s(configData, sizeof(configData), 0, sizeof(configData));
    AUDIO_FUNC_LOGI("entry");
    if (g_audioCardInit) {
        AUDIO_FUNC_LOGI("AudioCard already init");
        return HDF_SUCCESS;
    }

    ret = CfgSaveAdapterFromFile(CARD_INFO_CONFIG, configData, &cardNumber);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("CfgSaveAdapterFromFile fail!");
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI("cardNumber = %{public}d", cardNumber);
    for (uint32_t num = 0; num < cardNumber; num++) {
        ret = AudioCardsInitByConfigData(&configData[num]);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("AudioCardsInitByConfigData fail!");
            for (uint32_t idx = num; idx < cardNumber; idx++) {
                if (configData[idx].deviceDescription != NULL) {
                    OsalMemFree(configData[idx].deviceDescription->renderDevFormat);
                    OsalMemFree(configData[idx].deviceDescription->captureDevFormat);
                    OsalMemFree(configData[idx].deviceDescription);
                    configData[idx].deviceDescription = NULL;
                }
            }
            return HDF_FAILURE;
        }
    }

    g_audioCardInit = true;
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

static int32_t AudioPlatformDevRelease(struct AudioCard *audioCard)
{
    struct AudioRuntimeDevices *rtd = NULL;
    int ret;

    if (audioCard == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL.");
        return HDF_ERR_IO;
    }
    AUDIO_FUNC_LOGD("entry.");

    rtd = audioCard->rtd;
    if (rtd == NULL) {
        AUDIO_FUNC_LOGE("Platform rtd is NULL.");
        return HDF_ERR_IO;
    }

    ret = PlatformRelease(audioCard, rtd->platform);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("PlatformRelease fail!");
        return HDF_FAILURE;
    }
    OsalMemFree(rtd->platform);
    rtd->platform = NULL;
    AUDIO_FUNC_LOGI("success.");
    return HDF_SUCCESS;
}

static int32_t AudioCpuDaiDevRelease(struct AudioCard *audioCard)
{
    struct AudioRuntimeDevices *rtd = NULL;
    int ret;

    if (audioCard == NULL) {
        AUDIO_FUNC_LOGE("audioCard is NULL.");
        return HDF_ERR_IO;
    }
    AUDIO_FUNC_LOGD("entry.");

    rtd = audioCard->rtd;
    if (rtd == NULL) {
        AUDIO_FUNC_LOGE("cpuDai rtd is NULL.");
        return HDF_ERR_IO;
    }

    ret = AudioDaiRelease(audioCard, rtd->cpuDai);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioDaiRelease fail!");
        return HDF_FAILURE;
    }
    OsalMemFree(rtd->cpuDai);
    rtd->cpuDai = NULL;
    AUDIO_FUNC_LOGI("success.");
    return HDF_SUCCESS;
}

static int32_t AudioCodecDevRelease(struct AudioCard *audioCard)
{
    struct AudioRuntimeDevices *rtd = NULL;
    int ret;
    AUDIO_FUNC_LOGD("entry.");

    if (audioCard == NULL) {
        AUDIO_FUNC_LOGE("audioCard is NULL.");
        return HDF_ERR_IO;
    }
    rtd = audioCard->rtd;
    if (rtd == NULL) {
        AUDIO_FUNC_LOGE("rtd is NULL.");
        return HDF_ERR_IO;
    }

    ret = AudioCodecRelease(audioCard, rtd->codec);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodecRelease fail!");
        return HDF_FAILURE;
    }
    OsalMemFree(rtd->codec);
    rtd->codec = NULL;
    AUDIO_FUNC_LOGI("success.");
    return HDF_SUCCESS;
}

static int32_t AudioDspDevRelease(struct AudioCard *audioCard)
{
    struct AudioRuntimeDevices *rtd = NULL;
    int ret;

    if (audioCard == NULL) {
        AUDIO_FUNC_LOGE("audioCard is NULL.");
        return HDF_ERR_IO;
    }
    AUDIO_FUNC_LOGD("entry.");

    rtd = audioCard->rtd;
    if (rtd == NULL) {
        AUDIO_FUNC_LOGE("audioCard rtd object is NULL.");
        return HDF_ERR_IO;
    }

    ret = AudioDspRelease(audioCard, rtd->dsp);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioDspRelease fail!");
        return HDF_FAILURE;
    }
    OsalMemFree(rtd->dsp);
    rtd->dsp = NULL;
    AUDIO_FUNC_LOGI("success.");
    return HDF_SUCCESS;
}

int32_t AudioReleaseDaiLink(struct AudioCard *audioCard)
{
    if (audioCard == NULL) {
        AUDIO_FUNC_LOGE("audioCard is NULL.");
        return HDF_ERR_IO;
    }
    AUDIO_FUNC_LOGD("entry.");

    /* Stop SAPM thread before releasing resources */
    if (AudioSapmWakeup(audioCard) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioSapmWakeup fail!");
        return HDF_FAILURE;
    }

    if (AudioPlatformDevRelease(audioCard) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Platform release fail.");
        return HDF_FAILURE;
    }

    if (AudioCpuDaiDevRelease(audioCard) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("CpuDai release fail.");
        return HDF_FAILURE;
    }

    if (AudioCodecDevRelease(audioCard) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("codec Device release fail.");
        return HDF_FAILURE;
    }

    if (AudioDspDevRelease(audioCard) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Dsp Device release fail.");
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGD("success.");
    return HDF_SUCCESS;
}

static void AudioReleaseSapmComponents(struct DListHead *componentHead)
{
    struct AudioSapmComponent *componentReq = NULL;
    struct AudioSapmComponent *componentTmp = NULL;

    if (DListIsEmpty(componentHead)) {
        return;
    }

    DLIST_FOR_EACH_ENTRY_SAFE(componentReq, componentTmp, componentHead, struct AudioSapmComponent, list) {
        if (componentReq == NULL) {
            break;
        }
        DListRemove(&componentReq->list);
        AudioMemFree((void **)&componentReq->componentName);
        AudioMemFree((void **)&componentReq->kcontrolNews);
        AudioMemFree((void **)&componentReq);
    }
}

static void AudioReleaseControls(struct DListHead *controlHead)
{
    struct AudioKcontrol *ctrlReq = NULL;
    struct AudioKcontrol *ctrlTmp = NULL;

    if (DListIsEmpty(controlHead)) {
        return;
    }

    DLIST_FOR_EACH_ENTRY_SAFE(ctrlReq, ctrlTmp, controlHead, struct AudioKcontrol, list) {
        if (ctrlReq == NULL) {
            break;
        }
        DListRemove(&ctrlReq->list);
        AudioMemFree((void **)&ctrlReq->name);
        AudioMemFree((void **)&ctrlReq->privateData);
        AudioMemFree((void **)&ctrlReq);
    }
}

static void AudioReleaseSingleCard(struct AudioCard *audioCard)
{
    struct DListHead *componentHead = NULL;
    struct DListHead *controlHead = NULL;

    if (audioCard == NULL) {
        return;
    }

    AudioReleaseDaiLink(audioCard);

    componentHead = &audioCard->components;
    AudioReleaseSapmComponents(componentHead);

    controlHead = &audioCard->controls;
    AudioReleaseControls(controlHead);

    DListRemove(&audioCard->list);
    if (audioCard->deviceDesc != NULL) {
        AudioMemFree((void **)&audioCard->deviceDesc->renderDevFormat);
        AudioMemFree((void **)&audioCard->deviceDesc->captureDevFormat);
    }
    AudioMemFree((void **)&audioCard->rtd);
    AudioMemFree((void **)&audioCard->deviceDesc);
    AudioMemFree((void **)&audioCard);
}

void AudioCardRelease(void)
{
    struct AudioCard *audioCard = NULL;
    struct AudioCard *audioCardTmp = NULL;

    AUDIO_FUNC_LOGD("entry.");

    if (g_cardManagerList == NULL) {
        return;
    }

    if (DListIsEmpty(g_cardManagerList)) {
        AUDIO_FUNC_LOGE("g_cardManager is empty.");
        return;
    }

    DLIST_FOR_EACH_ENTRY_SAFE(audioCard, audioCardTmp, g_cardManagerList, struct AudioCard, list) {
        AudioReleaseSingleCard(audioCard);
    }

    g_audioCardInit = false;
    AudioMemFree((void **)&g_cardManagerList);

    AUDIO_FUNC_LOGI("success.");
}
