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

#include "adm_audio_common.h"
#include "audio_codec_base.h"
#include "audio_dai_base.h"
#include "audio_dsp_base.h"
#include "audio_internal.h"
#include "audio_uhdf_log.h"
#include "osal_mem.h"

#define DECADE            10
#define PORTNUM_FIRST     1
#define PORTNUM_SECOND    2
#define CARD_NAME_MAX_LEN 32

#define HDF_LOG_TAG HDF_AUDIO_HAL_LIB

int32_t AudioDaiDeviceStartup(const struct AudioCard *audioCard, enum AudioStreamType streamType)
{
    struct DaiDevice *cpuDai = NULL;
    struct CodecDevice *codec = NULL;
    struct DspDevice *dsp = NULL;
    int32_t ret;

    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("audioCard is null.");
        return HDF_FAILURE;
    }
    cpuDai = audioCard->rtd->cpuDai;
    ret = AudioDaiStartup(cpuDai, streamType);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioDaiStartup failed.");
        return HDF_FAILURE;
    }
    codec = audioCard->rtd->codec;
    ret = AudioCodecStartup(codec, streamType);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodecStartup failed.");
        return HDF_FAILURE;
    }
    dsp = audioCard->rtd->dsp;
    ret = AudioDspStartup(dsp, streamType);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioDspStartup failed.");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

int32_t AudioDaiDeviceShutdown(const struct AudioCard *audioCard, enum AudioStreamType streamType)
{
    struct DaiDevice *cpuDai = NULL;
    struct CodecDevice *codec = NULL;
    struct DspDevice *dsp = NULL;
    int32_t ret;

    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("audioCard is null.");
        return HDF_FAILURE;
    }
    cpuDai = audioCard->rtd->cpuDai;
    ret = AudioDaiShutdown(cpuDai, streamType);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioDaiShutdown failed.");
        return HDF_FAILURE;
    }
    codec = audioCard->rtd->codec;
    ret = AudioCodecShutDown(codec, streamType);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodecShutDown failed.");
        return HDF_FAILURE;
    }
    dsp = audioCard->rtd->dsp;
    ret = AudioDspShutDown(dsp, streamType);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioDspShutDown failed.");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static int32_t StreamTriggerRouteStart(struct AudioCard *audioCard, struct CodecDevice *codec, struct DaiDevice *cpuDai,
    struct DspDevice *dsp, enum AudioStreamType streamType)
{
    int32_t ret;

    if (codec != NULL) {
        ret = AudioCodeStart(audioCard, codec, streamType);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("codec start failed.");
            return HDF_FAILURE;
        }
    }
    if (cpuDai != NULL) {
        ret = AudioDaiStart(cpuDai, streamType);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("cpuDai start failed.");
            return HDF_FAILURE;
        }
    }
    if (dsp != NULL) {
        ret = AudioDspStart(dsp, streamType);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("dsp start failed.");
            return HDF_FAILURE;
        }
    }
    return HDF_SUCCESS;
}

static int32_t StreamTriggerRoutePause(
    struct CodecDevice *codec, struct DaiDevice *cpuDai, struct DspDevice *dsp, enum AudioStreamType streamType)
{
    int32_t ret;

    if (codec != NULL) {
        ret = AudioCodePause(NULL, codec, streamType);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("codec pause failed.");
            return HDF_FAILURE;
        }
    }
    if (cpuDai != NULL) {
        ret = AudioDaiPause(cpuDai, streamType);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("cpuDai pause failed.");
            return HDF_FAILURE;
        }
    }
    if (dsp != NULL) {
        ret = AudioDspPause(dsp, streamType);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("dsp pause failed.");
            return HDF_FAILURE;
        }
    }
    return HDF_SUCCESS;
}

static int32_t StreamTriggerRouteResume(struct AudioCard *audioCard, struct CodecDevice *codec,
    struct DaiDevice *cpuDai, struct DspDevice *dsp, enum AudioStreamType streamType)
{
    int32_t ret;

    if (codec != NULL) {
        ret = AudioCodeResume(audioCard, codec, streamType);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("codec resume failed.");
            return HDF_FAILURE;
        }
    }
    if (cpuDai != NULL) {
        ret = AudioDaiResume(cpuDai, streamType);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("cpuDai resume failed.");
            return HDF_FAILURE;
        }
    }
    if (dsp != NULL) {
        ret = AudioDspResume(dsp, streamType);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("dsp resume failed.");
            return HDF_FAILURE;
        }
    }
    return HDF_SUCCESS;
}

static int32_t StreamTriggerRouteStop(struct AudioCard *audioCard, struct CodecDevice *codec, struct DaiDevice *cpuDai,
    struct DspDevice *dsp, enum AudioStreamType streamType)
{
    int32_t ret;

    if (codec != NULL) {
        ret = AudioCodeStop(audioCard, codec, streamType);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("codec stop failed.");
            return HDF_FAILURE;
        }
    }
    if (cpuDai != NULL) {
        ret = AudioDaiStop(cpuDai, streamType);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("cpuDai stop failed.");
            return HDF_FAILURE;
        }
    }
    if (dsp != NULL) {
        ret = AudioDspStop(dsp, streamType);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("dsp stop failed.");
            return HDF_FAILURE;
        }
    }
    return HDF_SUCCESS;
}

int32_t StreamTriggerRouteImpl(struct AudioCard *audioCard, const struct AudioRuntimeDevices *rtd,
    enum AudioInterfaceLibParaCmdList methodCmd, enum AudioStreamType streamType)
{
    struct DaiDevice *cpuDai = NULL;
    struct CodecDevice *codec = NULL;
    struct DspDevice *dsp = NULL;

    if (audioCard == NULL || rtd == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL.");
        return HDF_FAILURE;
    }

    codec = rtd->codec;
    cpuDai = rtd->cpuDai;
    dsp = rtd->dsp;

    switch (methodCmd) {
        case AUDIO_DRV_PCM_IOCTRL_START:
        case AUDIO_DRV_PCM_IOCTRL_START_CAPTURE:
            return StreamTriggerRouteStart(audioCard, codec, cpuDai, dsp, streamType);
        case AUDIO_DRV_PCM_IOCTRL_PAUSE:
        case AUDIO_DRV_PCM_IOCTRL_PAUSE_CAPTURE:
            return StreamTriggerRoutePause(codec, cpuDai, dsp, streamType);
        case AUDIO_DRV_PCM_IOCTRL_RESUME:
        case AUDIO_DRV_PCM_IOCTRL_RESUME_CAPTURE:
            return StreamTriggerRouteResume(audioCard, codec, cpuDai, dsp, streamType);
        case AUDIO_DRV_PCM_IOCTRL_STOP:
        case AUDIO_DRV_PCM_IOCTRL_STOP_CAPTURE:
            return StreamTriggerRouteStop(audioCard, codec, cpuDai, dsp, streamType);
        default:
            AUDIO_FUNC_LOGE("methodCmd is invalid.");
            return HDF_FAILURE;
    }
}

static struct AudioKcontrol *AudioGetKctrlInstance(const struct AudioCtrlElemId *ctrlElemId)
{
    struct AudioKcontrol *kctrl = NULL;
    struct AudioCard *audioCard = NULL;

    if (ctrlElemId == NULL || ctrlElemId->itemName == NULL || ctrlElemId->cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("input params check error: ctrlElemId is NULL.");
        return NULL;
    }

    audioCard = GetCardInstance(ctrlElemId->cardServiceName);
    if (audioCard == NULL) {
        AUDIO_FUNC_LOGE("get kcontrol instance fail!");
        return NULL;
    }

    DLIST_FOR_EACH_ENTRY(kctrl, &audioCard->controls, struct AudioKcontrol, list) {
        if (kctrl->name == NULL) {
            continue;
        }
        if (strcmp(kctrl->name, ctrlElemId->itemName) != 0) {
            continue;
        }
        if (kctrl->iface != ctrlElemId->iface) {
            continue;
        }
        return kctrl;
    }
    return NULL;
}

int32_t ControlHostElemWrite(struct AudioCtrlElemValue *elemValue)
{
    int32_t result;
    struct AudioKcontrol *kctrl = NULL;

    elemValue->value[1] = elemValue->value[0];
    if (elemValue->id.cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }

    if (elemValue->id.itemName == NULL) {
        AUDIO_FUNC_LOGE("Read request itemName failed!");
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI("itemName: %{public}s, cardServiceName: %{public}s, iface: %{public}d, value: %{public}d.",
        elemValue->id.itemName, elemValue->id.cardServiceName, elemValue->id.iface, elemValue->value[0]);

    kctrl = AudioGetKctrlInstance(&elemValue->id);
    if (kctrl == NULL || kctrl->Set == NULL) {
        AUDIO_FUNC_LOGE("itemname: %{public}s, iface: %{public}d, kctrl or Set not support!", elemValue->id.itemName,
            elemValue->id.iface);
        return HDF_ERR_NOT_SUPPORT;
    }

    result = kctrl->Set(kctrl, elemValue);
    if (result != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Get control value fail result=%d", result);
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static int8_t AudioCardParsePortId(const char *name)
{
    if (name == NULL) {
        AUDIO_FUNC_LOGE("adapterName is null");
        return HDF_FAILURE;
    }

    uint8_t i = 0;
    uint8_t portId = 0;
    size_t nameLen = strlen(name);

    for (i = PORTNUM_SECOND; i > 0; i--) {
        if (name[nameLen - i] > '9' || name[nameLen - i] < '0') {
            continue;
        }

        portId += (name[nameLen - i] - '0') * ((i - 1) ? DECADE : 1);
    }

    return portId;
}

static char *AudioCardNameTransform(const char *name, int8_t *portId)
{
    char *nameTemp = NULL;
    if (name == NULL || portId == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return NULL;
    }
    AUDIO_FUNC_LOGD("name: %{public}s", name);

    *portId = AudioCardParsePortId(name);
    if (*portId < 0) {
        AUDIO_FUNC_LOGE("AudioCardParsePortId failed");
        return NULL;
    }

    if (strstr(name, "primary") != NULL) {
        return strdup("primary");
    } else if (strstr(name, "hdmi") != NULL) {
        return strdup("hdmi");
    } else if (strstr(name, "usb") != NULL) {
        if (*portId != 0) {
            nameTemp = OsalMemCalloc(CARD_NAME_MAX_LEN);
            if (nameTemp == NULL) {
                AUDIO_FUNC_LOGE("OsalMemCalloc failed");
                return NULL;
            }
            sprintf_s(nameTemp, CARD_NAME_MAX_LEN - 1, "usb%d", *portId);
            return nameTemp;
        }
        return strdup("usb");
    } else {
        AUDIO_FUNC_LOGI("audio card fail to identify");
        return NULL;
    }
}

static int32_t ValidateCardInfoParams(struct AudioCard *audioCard, struct AudioAdapterDescriptor *desc)
{
    if (desc == NULL || audioCard == NULL) {
        AUDIO_FUNC_LOGE("param is null!");
        return HDF_ERR_INVALID_PARAM;
    }

    if (audioCard->rtd == NULL || audioCard->rtd->codec == NULL || audioCard->rtd->codec->devData == NULL) {
        AUDIO_FUNC_LOGE("audio card initialized error!");
        return HDF_ERR_INVALID_PARAM;
    }

    struct AudioPortInfo *portInfo = &(audioCard->rtd->codec->devData->portInfo);
    if (portInfo->render.portDirection != PORT_OUT && portInfo->capture.portDirection != PORT_IN) {
        AUDIO_FUNC_LOGE("audio card not initialized! %s", audioCard->configData.cardServiceName);
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static int32_t AllocAndInitPorts(struct AudioAdapterDescriptor *desc, struct AudioPortInfo *portInfo,
    int8_t portId, uint32_t portNumber)
{
    desc->ports = (struct AudioPort *)OsalMemCalloc(sizeof(struct AudioPort) * portNumber);
    if (desc->ports == NULL) {
        AUDIO_FUNC_LOGE("OsalMemCalloc failed!");
        return HDF_FAILURE;
    }

    if (portNumber == PORTNUM_FIRST) {
        desc->ports[0].dir = portInfo->render.portDirection;
        desc->ports[0].portName = strdup("AOP");
        desc->ports[0].portId = portId;
    } else if (portNumber == PORTNUM_SECOND) {
        desc->ports[0].dir = portInfo->render.portDirection;
        desc->ports[0].portName = strdup("AOP");
        desc->ports[0].portId = portId;
        desc->ports[1].dir = portInfo->capture.portDirection;
        desc->ports[1].portName = strdup("AIP");
        desc->ports[1].portId = portId;
    }
    return HDF_SUCCESS;
}

static int32_t WriteCardInfoToRspData(struct AudioCard *audioCard, struct AudioAdapterDescriptor *desc)
{
    struct AudioPortInfo *portInfo = NULL;
    uint32_t portNumber;
    int8_t portId;

    if (ValidateCardInfoParams(audioCard, desc) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    portInfo = &(audioCard->rtd->codec->devData->portInfo);
    desc->adapterName = AudioCardNameTransform(audioCard->configData.cardServiceName, &portId);

    portNumber = portInfo->render.portDirection | portInfo->capture.portDirection;
    if (portNumber == PORT_IN || portNumber == PORT_OUT) {
        portNumber = PORTNUM_FIRST;
    } else if (portNumber == PORT_OUT_IN) {
        portNumber = PORTNUM_SECOND;
    } else {
        AUDIO_FUNC_LOGE("portNum value failed!");
        return HDF_FAILURE;
    }

#ifndef AUDIO_HDI_SERVICE_MODE
    desc->portNum = portNumber;
#else
    desc->portsLen = portNumber;
#endif

    if (AllocAndInitPorts(desc, portInfo, portId, portNumber) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI("AdapterName %{public}s Success", desc->adapterName);
    return HDF_SUCCESS;
}

int32_t AudioGetAllCardInfo(struct AudioAdapterDescriptor **descs, int32_t *sndCardNum)
{
    struct AudioCard *audioCard = NULL;
    const struct DListHead *cardManager = NULL;
    uint32_t index = 0;
    bool descMemFlag = false;

    if (descs == NULL || sndCardNum == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    /* Always query uadm_core so capture and render adapters share one card list. */
    cardManager = GetAllCardInstance();
    if (cardManager == NULL) {
        AUDIO_FUNC_LOGE("cardManager is NULL fail.");
        return HDF_FAILURE;
    }

    *sndCardNum = DListGetCount(cardManager);
    if (*sndCardNum == 0) {
        AUDIO_FUNC_LOGE("card count is zero fail.");
        return HDF_FAILURE;
    }

    if (*descs == NULL) {
        AUDIO_FUNC_LOGI("*descs is NULL");
        *descs = (struct AudioAdapterDescriptor *)OsalMemCalloc(sizeof(struct AudioAdapterDescriptor) * (*sndCardNum));
        if (*descs == NULL) {
            AUDIO_FUNC_LOGE("OsalMemCalloc descs is NULL");
            return HDF_FAILURE;
        }
        descMemFlag = true;
    }

    DLIST_FOR_EACH_ENTRY(audioCard, cardManager, struct AudioCard, list) {
        if (WriteCardInfoToRspData(audioCard, &(*descs)[index]) != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("WriteCardInfoToRspData failed");
            if (descMemFlag) {
                OsalMemFree(*descs);
                *descs = NULL;
            }
            return HDF_FAILURE;
        }
        index++;
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

struct DevHandle *AudioBindService(const char *name)
{
    struct DevHandle *handle = NULL;
    const struct DListHead *cardManager = NULL;

    if (name == NULL) {
        AUDIO_FUNC_LOGE("service name NULL!");
        return NULL;
    }
    AUDIO_FUNC_LOGD("name = %{public}s", name);

    cardManager = GetAllCardInstance();
    if (cardManager == NULL) {
        AUDIO_FUNC_LOGE("Card Manager is null");
        return NULL;
    }

    handle = (struct DevHandle *)OsalMemCalloc(sizeof(struct DevHandle));
    if (handle == NULL) {
        AUDIO_FUNC_LOGE("OsalMemCalloc handle failed!!!");
        return NULL;
    }

    handle->object = (void *)cardManager;
    AUDIO_FUNC_LOGI("BIND SERVICE SUCCESS!");
    return handle;
}

void AudioCloseService(const struct DevHandle *handle)
{
    if (handle != NULL) {
        AudioMemFree((void **)&handle);
    }
    AUDIO_FUNC_LOGI("CLOSE SERVICE SUCCESS!");
}
