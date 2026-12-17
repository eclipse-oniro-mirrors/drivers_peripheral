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

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "adm_audio_common.h"
#include "audio_codec_base.h"
#include "audio_common.h"
#include "audio_dai_base.h"
#include "audio_dsp_base.h"
#include "audio_host.h"
#include "audio_if_lib_render.h"
#include "audio_platform_base.h"
#include "audio_uhdf_log.h"
#include "hdf_base.h"
#include "hdf_io_service_if.h"
#include "osal_mem.h"
#include "osal_time.h"
#include "securec.h"

#define HDF_LOG_TAG                 HDF_AUDIO_HAL_LIB
#define AUDIO_SBUF_EXTEND           64
#define AUDIO_RENDER_SLEEP_MIN_TIME 10

struct OsalMutex g_renderMutex;

int32_t AudioCtlRenderSceneSelectSBuf(
    struct AudioCtrlElemValue *elemValue, const struct AudioHwRenderParam *handleData, const int32_t deviceIndex)
{
    if (handleData == NULL || elemValue == NULL) {
        AUDIO_FUNC_LOGE("RenderSceneSelectSBuf handleData or sBuf is NULL!");
        return HDF_FAILURE;
    }
    if (deviceIndex < 0 || deviceIndex > PATHPLAN_COUNT - 1) {
        AUDIO_FUNC_LOGE("deviceIndex is error!");
        return HDF_FAILURE;
    }
    elemValue->id.cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    elemValue->id.iface = AUDIODRV_CTL_ELEM_IFACE_MIXER;
    elemValue->id.itemName =
        handleData->renderMode.hwInfo.pathSelect.deviceInfo.deviceSwitchs[deviceIndex].deviceSwitch;
#ifdef AUDIO_HAL_P7885
    elemValue->value[0] =
        (uint32_t)atoi(handleData->renderMode.hwInfo.pathSelect.deviceInfo.deviceSwitchs[deviceIndex].value);
#else
    elemValue->value[0] = handleData->renderMode.hwInfo.pathSelect.deviceInfo.deviceSwitchs[deviceIndex].value;
#endif

    return HDF_SUCCESS;
}

static int32_t WritePathSelectControls(const struct AudioHwRenderParam *handleData, int32_t deviceNum)
{
    int32_t index;
    int ret;
    struct AudioCtrlElemValue elemValue;

    for (index = 0; index < deviceNum; index++) {
        if (AudioCtlRenderSceneSelectSBuf(&elemValue, handleData, index) != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("AudioCtlRenderSceneSelectSBuf Failed!");
            return HDF_FAILURE;
        }

        ret = ControlHostElemWrite(&elemValue);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("ControlHostElemWrite Failed! itemName=%{public}s, ret=%d",
                elemValue.id.itemName != NULL ? elemValue.id.itemName : "", ret);
            return HDF_FAILURE;
        }
    }
    return HDF_SUCCESS;
}

static int32_t AudioCtlRenderSceneSelectCodec(struct AudioCard *audioCard, enum AudioCategory type)
{
    int32_t ret;

    ret = AudioCodecSceneSelect(audioCard->rtd->codec, AUDIO_RENDER_STREAM, type);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodecSceneSelect failed.");
        return ret;
    }
    return HDF_SUCCESS;
}

int32_t AudioCtlRenderSceneSelect(
    const struct DevHandle *handle, int cmdId, const struct AudioHwRenderParam *handleData)
{
    int32_t deviceNum;
    struct AudioCard *audioCard = NULL;
    enum AudioCategory type;

    if (handle == NULL || handle->object == NULL || handleData == NULL) {
        AUDIO_FUNC_LOGE("RenderSceneSelect paras is NULL!");
        return HDF_FAILURE;
    }

    if (strstr(handleData->renderMode.hwInfo.adapterName, USB) != NULL ||
        strstr(handleData->renderMode.hwInfo.adapterName, HDMI) != NULL) {
        return HDF_SUCCESS;
    }

    deviceNum = handleData->renderMode.hwInfo.pathSelect.deviceInfo.deviceNum;
    if (deviceNum < AUDIO_MIN_DEVICENUM) {
        AUDIO_FUNC_LOGE("AUDIO_MIN_ADAPTERNUM Failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(handleData->renderMode.hwInfo.cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    type = handleData->frameRenderMode.attrs.type;
    return AudioCtlRenderSceneSelectCodec(audioCard, type);
}

int32_t AudioCtlRenderSceneGetGainThreshold(
    const struct DevHandle *handle, int cmdId, struct AudioHwRenderParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("RenderGetVolume parameter is empty!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName;
    uint32_t min;
    uint32_t max;
    int ret;

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    ret = AudioCodeGetGainThreshold(audioCard->rtd->codec, AUDIO_RENDER_STREAM, &min, &max);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodeGetVolumeThreshold failed.");
        return ret;
    }
    handleData->renderMode.ctlParam.audioGain.gainMax = max;
    handleData->renderMode.ctlParam.audioGain.gainMin = min;

    return HDF_SUCCESS;
}

int32_t AudioCtlRenderGetVolThreshold(const struct DevHandle *handle, int cmdId, struct AudioHwRenderParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("RenderGetVolume parameter is empty!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName;
    uint32_t min;
    uint32_t max;
    int ret;

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    ret = AudioCodeGetVolumeThreshold(audioCard->rtd->codec, AUDIO_RENDER_STREAM, &min, &max);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodeGetVolumeThreshold failed.");
        return ret;
    }
    handleData->renderMode.ctlParam.volThreshold.volMax = max;
    handleData->renderMode.ctlParam.volThreshold.volMin = min;

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCtlRenderSetChannelMode(
    const struct DevHandle *handle, int cmdId, const struct AudioHwRenderParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("RenderGetVolume parameter is empty!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName;
    enum AudioChannelMode volume;
    int ret;

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    volume = handleData->frameRenderMode.mode;
    ret = AudioCodeSetChannelMode(audioCard->rtd->codec, AUDIO_RENDER_STREAM, volume);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodeSetChannelMode failed.");
        return ret;
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCtlRenderGetChannelMode(const struct DevHandle *handle, int cmdId, struct AudioHwRenderParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("RenderGetVolume parameter is empty!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName;
    enum AudioChannelMode volume;
    int ret;

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    ret = AudioCodeGetChannelMode(audioCard->rtd->codec, AUDIO_RENDER_STREAM, &volume);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodeGetChannelMode failed.");
        return ret;
    }
    handleData->frameRenderMode.mode = volume;

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCtlRenderSetMuteStu(const struct DevHandle *handle, int cmdId, const struct AudioHwRenderParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("RenderGetVolume parameter is empty!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName;
    bool volume;
    int ret;

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    volume = handleData->renderMode.ctlParam.mute;
    ret = AudioCodeSetMute(audioCard->rtd->codec, AUDIO_RENDER_STREAM, volume);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodeSetMute failed.");
        return ret;
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCtlRenderGetMuteStu(const struct DevHandle *handle, int cmdId, struct AudioHwRenderParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("RenderGetVolume parameter is empty!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName;
    bool volume;
    int ret;

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    ret = AudioCodeGetMute(audioCard->rtd->codec, AUDIO_RENDER_STREAM, &volume);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodeGetMute failed.");
        return ret;
    }

    handleData->renderMode.ctlParam.mute = volume;

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCtlRenderSetGainStu(const struct DevHandle *handle, int cmdId, const struct AudioHwRenderParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("RenderGetVolume parameter is empty!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName;
    uint32_t volume;
    int ret;

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    volume = (uint32_t)handleData->renderMode.ctlParam.audioGain.gain;
    ret = AudioCodeSetGain(audioCard->rtd->codec, AUDIO_RENDER_STREAM, volume);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodeSetGain failed.");
        return ret;
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCtlRenderGetGainStu(const struct DevHandle *handle, int cmdId, struct AudioHwRenderParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("RenderGetVolume parameter is empty!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName;
    uint32_t volume;
    int ret;

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    ret = AudioCodeGetGain(audioCard->rtd->codec, AUDIO_RENDER_STREAM, &volume);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodeGetGain failed.");
        return ret;
    }

    handleData->renderMode.ctlParam.audioGain.gain = (float)volume;
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCtlRenderSetVolume(const struct DevHandle *handle, int cmdId, const struct AudioHwRenderParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("RenderGetVolume parameter is empty!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName;
    uint32_t volume;
    int ret;

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }
    volume = handleData->renderMode.ctlParam.volume;

    ret = AudioCodeSetVolume(audioCard->rtd->codec, AUDIO_RENDER_STREAM, volume);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodeSetVolume failed.");
        return ret;
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCtlRenderGetVolume(const struct DevHandle *handle, int cmdId, struct AudioHwRenderParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("RenderGetVolume parameter is empty!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName;
    uint32_t volume;
    int ret;

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    ret = AudioCodeGetVolume(audioCard->rtd->codec, AUDIO_RENDER_STREAM, &volume);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodeGetVolume failed.");
        return ret;
    }
    handleData->renderMode.ctlParam.volume = volume;

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioInterfaceLibCtlRender(const struct DevHandle *handle, int cmdId, struct AudioHwRenderParam *handleData)
{
    if (handle == NULL || handle->object == NULL || handleData == NULL) {
        AUDIO_FUNC_LOGE("paras is NULL!");
        return HDF_FAILURE;
    }
    if (cmdId < AUDIODRV_CTL_IOCTL_ELEM_INFO || cmdId > AUDIODRV_CTL_IOCTL_VOL_THRESHOLD_READ) {
        AUDIO_FUNC_LOGE("cmdId Not Supported!");
        return HDF_FAILURE;
    }
    switch (cmdId) {
        case AUDIODRV_CTL_IOCTL_ELEM_READ:
            return (AudioCtlRenderGetVolume(handle, cmdId, handleData));
        case AUDIODRV_CTL_IOCTL_ELEM_WRITE:
            return (AudioCtlRenderSetVolume(handle, cmdId, handleData));
        case AUDIODRV_CTL_IOCTL_MUTE_READ:
            return (AudioCtlRenderGetMuteStu(handle, cmdId, handleData));
        case AUDIODRV_CTL_IOCTL_MUTE_WRITE:
            return (AudioCtlRenderSetMuteStu(handle, cmdId, handleData));
        case AUDIODRV_CTL_IOCTL_CHANNEL_MODE_READ:
            return (AudioCtlRenderGetChannelMode(handle, cmdId, handleData));
        case AUDIODRV_CTL_IOCTL_CHANNEL_MODE_WRITE:
            return (AudioCtlRenderSetChannelMode(handle, cmdId, handleData));
        case AUDIODRV_CTL_IOCTL_GAIN_WRITE:
            return (AudioCtlRenderSetGainStu(handle, cmdId, handleData));
        case AUDIODRV_CTL_IOCTL_GAIN_READ:
            return (AudioCtlRenderGetGainStu(handle, cmdId, handleData));
        case AUDIODRV_CTL_IOCTL_SCENESELECT_WRITE:
            return (AudioCtlRenderSceneSelect(handle, cmdId, handleData));
        case AUDIODRV_CTL_IOCTL_GAINTHRESHOLD_READ:
            return (AudioCtlRenderSceneGetGainThreshold(handle, cmdId, handleData));
        case AUDIODRV_CTL_IOCTL_VOL_THRESHOLD_READ:
            return (AudioCtlRenderGetVolThreshold(handle, cmdId, handleData));
        default:
            AUDIO_FUNC_LOGE("Output Mode not support!");
            break;
    }
    return HDF_FAILURE;
}

int32_t SetHwParams(const struct AudioHwRenderParam *handleData, struct AudioPcmHwParams *hwParams)
{
    if (handleData == NULL || hwParams == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL!");
        return HDF_FAILURE;
    }
    (void)memset_s(hwParams, sizeof(struct AudioPcmHwParams), 0, sizeof(struct AudioPcmHwParams));
    hwParams->streamType = AUDIO_RENDER_STREAM;
    hwParams->channels = handleData->frameRenderMode.attrs.channelCount;
    hwParams->rate = handleData->frameRenderMode.attrs.sampleRate;
    hwParams->periodSize = handleData->frameRenderMode.periodSize;
    hwParams->periodCount = handleData->frameRenderMode.periodCount;
    hwParams->cardServiceName = (char *)handleData->renderMode.hwInfo.cardServiceName;
    hwParams->format = handleData->frameRenderMode.attrs.format;
    hwParams->period = handleData->frameRenderMode.attrs.period;
    hwParams->frameSize = handleData->frameRenderMode.attrs.frameSize;
    hwParams->isBigEndian = handleData->frameRenderMode.attrs.isBigEndian;
    hwParams->isSignedData = handleData->frameRenderMode.attrs.isSignedData;
    hwParams->startThreshold = handleData->frameRenderMode.attrs.startThreshold;
    hwParams->stopThreshold = handleData->frameRenderMode.attrs.stopThreshold;
    hwParams->silenceThreshold = handleData->frameRenderMode.attrs.silenceThreshold;

    return HDF_SUCCESS;
}

int32_t AudioCtlRenderSetPauseStu(
    const struct DevHandle *handle, int cmdId, const struct AudioHwRenderParam *handleData)
{
    if (handle == NULL || handle->object == NULL || handleData == NULL) {
        AUDIO_FUNC_LOGE("RenderSetPauseStu parameter is empty!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;
    struct AudioRuntimeDevices *rtd = NULL;
    int ret;

    cmdId = handleData->renderMode.ctlParam.pause ? AUDIO_DRV_PCM_IOCTRL_PAUSE : AUDIO_DRV_PCM_IOCTRL_RESUME;

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    rtd = audioCard->rtd;
    ret = StreamTriggerRouteImpl(audioCard, rtd, cmdId, AUDIO_RENDER_STREAM);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("StreamTriggerRouteImpl failed");
        return HDF_FAILURE;
    }
    ret = AudioRenderTrigger(audioCard, cmdId);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("platform render pause failed ret=%d", ret);
        return HDF_ERR_IO;
    }

    AUDIO_FUNC_LOGD("success.");
    return HDF_SUCCESS;
}

static int32_t HwPlatformDispatch(const struct AudioCard *audioCard, const struct AudioPcmHwParams *params)
{
    int32_t ret;
    struct AudioRuntimeDevices *rtd = NULL;
    if ((audioCard == NULL) || (params == NULL)) {
        AUDIO_FUNC_LOGE("Platform input param is NULL.");
        return HDF_FAILURE;
    }

    rtd = audioCard->rtd;
    if (rtd == NULL) {
        AUDIO_FUNC_LOGE("audioCard rtd is NULL.");
        return HDF_FAILURE;
    }

    /* If there are HwParams function, it will be executed directly.
     * If not, skip the if statement and execute in sequence.
     */
    ret = AudioHwParams(audioCard, params);
    if (ret < 0) {
        AUDIO_FUNC_LOGE("platform hardware params failed ret=%d", ret);
        return HDF_ERR_IO;
    }

    return HDF_SUCCESS;
}

static int32_t RenderMatchParameters(
    struct AudioPcmHwParams *params, struct AudioDeviceDescription *deviceDesc, bool *support)
{
    uint32_t sampleFormat;
    int32_t ret;

    if (!deviceDesc->supportRender) {
        AUDIO_FUNC_LOGE("card device does not support render.");
        return HDF_FAILURE;
    }
    ret = AudioFormatToSampleFormat(params->format, &sampleFormat);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioFormatToBitWidth failed.");
        return HDF_FAILURE;
    }

    for (uint32_t i = 0; i < deviceDesc->renderFormatCount; i++) {
        if (deviceDesc->renderDevFormat[i].devChannls != params->channels) {
            continue;
        }
        if (deviceDesc->renderDevFormat[i].devPcmFormat != sampleFormat) {
            continue;
        }
        for (uint32_t j = 0; j < deviceDesc->renderDevFormat[i].devRateCount; j++) {
            if (deviceDesc->renderDevFormat[i].devRate[j] == params->rate) {
                *support = true;
                return HDF_SUCCESS;
            }
        }
    }

    *support = false;
    return HDF_SUCCESS;
}

static int32_t AudioPcmFmtToRsmplFmt(enum AudioFormat format, enum AVSampleFormat *sampleFmt)
{
    if (sampleFmt == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }
    switch (format) {
        case AUDIO_FORMAT_TYPE_PCM_8_BIT:
            *sampleFmt = AV_SAMPLE_FMT_U8;
            break;

        case AUDIO_FORMAT_TYPE_PCM_16_BIT:
            *sampleFmt = AV_SAMPLE_FMT_S16;
            break;

        case AUDIO_FORMAT_TYPE_PCM_32_BIT:
            *sampleFmt = AV_SAMPLE_FMT_S32;
            break;

        default:
            AUDIO_FUNC_LOGE("format: %d is not define.", format);
            return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static int32_t AudioResampleContextSetup(struct AudioCard *audioCard)
{
    int32_t ret;

    ret = AudioResampleSetParam(audioCard->resample.renderSwr, &audioCard->resample.renderRspParam);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioResampleSetParam failed.");
        return HDF_FAILURE;
    }

    if (audioCard->resample.outputRenderBuffer == NULL) {
        audioCard->resample.outputRenderBuffer = OsalMemCalloc(AUDIO_RESAMPLE_OUTPUT_BUFFER_SIZE);
        if (audioCard->resample.outputRenderBuffer == NULL) {
            AUDIO_FUNC_LOGE("OsalMemAlloc failed.");
            return HDF_FAILURE;
        }
    }
    return HDF_SUCCESS;
}

static int32_t AudioResampleInit(struct AudioCard *audioCard, struct AudioPcmHwParams *params)
{
    int32_t ret;
    enum AVSampleFormat sampleFmt;

    ret = AudioResampleContextInit(&audioCard->resample.renderSwr);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("input param is NULL.");
        return ret;
    }

    audioCard->resample.renderRspParam.inputChannel = params->channels;
    ret = AudioPcmFmtToRsmplFmt(params->format, &sampleFmt);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioFormatToBitWidth failed.");
        return HDF_FAILURE;
    }
    audioCard->resample.renderRspParam.inputFmt = sampleFmt;
    audioCard->resample.renderRspParam.inputRate = params->rate;

    audioCard->resample.renderRspParam.outputChannel = audioCard->deviceDesc->renderDevFormat[0].devChannls;
    ret = AudioSampFmtToRsmplFmt(audioCard->deviceDesc->renderDevFormat[0].devPcmFormat, &sampleFmt);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioSampFmtToRsmplFmt failed.");
        return HDF_FAILURE;
    }
    audioCard->resample.renderRspParam.outputFmt = sampleFmt;
    audioCard->resample.renderRspParam.outputRate = audioCard->deviceDesc->renderDevFormat[0].devRate[0];

    if (AudioResampleContextSetup(audioCard) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI("inputFmt: %{public}d inputRate: %{public}d inputChannel: %{public}d "
                    "outputFmt: %{public}d outputRate: %{public}d outputChannel: %{public}d",
        audioCard->resample.renderRspParam.inputFmt, audioCard->resample.renderRspParam.inputRate,
        audioCard->resample.renderRspParam.inputChannel, audioCard->resample.renderRspParam.outputFmt,
        audioCard->resample.renderRspParam.outputRate, audioCard->resample.renderRspParam.outputChannel);

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

static int32_t RenderCheckAndInitResample(struct AudioCard *audioCard, struct AudioPcmHwParams *params)
{
    bool supportParam = false;
    enum AudioFormat format;
    int32_t ret;

    if (audioCard->deviceDesc == NULL) {
        AUDIO_FUNC_LOGE("deviceDesc is NULL.");
        return HDF_SUCCESS;
    }

    if (RenderMatchParameters(params, audioCard->deviceDesc, &supportParam) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("RenderMatchParameters failed.");
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI("supportParam: %{public}d", supportParam);

    if (!supportParam) {
        ret = AudioResampleInit(audioCard, params);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("AudioResampleInit failed.");
            return HDF_FAILURE;
        }
        params->channels = audioCard->deviceDesc->renderDevFormat[0].devChannls;
        if (AudioSampleFormatToFormat(audioCard->deviceDesc->renderDevFormat[0].devPcmFormat, &format) != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("AudioSampleFormatToFormat failed.");
            return HDF_FAILURE;
        }
        params->format = format;
        params->rate = audioCard->deviceDesc->renderDevFormat[0].devRate[0];
        audioCard->resample.renderNeedResemple = true;

        AUDIO_FUNC_LOGI(
            "channels: %{public}d, format: %{public}d rate: %{public}d", params->channels, format, params->rate);
    }
    return HDF_SUCCESS;
}

static int32_t HwParamsDispatchDrivers(struct AudioCard *audioCard, struct AudioPcmHwParams *params)
{
    if (AudioCodeHwParams(audioCard->rtd->codec, params, AUDIO_RENDER_STREAM) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("codec dai hardware params failed.");
        return HDF_FAILURE;
    }

    if (AudioDaiHwParams(audioCard->rtd->cpuDai, params, AUDIO_RENDER_STREAM) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("cpu dai hardware params failed.");
        return HDF_FAILURE;
    }

    if (HwPlatformDispatch(audioCard, params) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("platform dai hardware params failed.");
        return HDF_FAILURE;
    }

    if (AudioDspHwParams(audioCard->rtd->dsp, params, AUDIO_RENDER_STREAM) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("dsp dai hardware params failed.");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static int32_t HwParamsDispatch(struct AudioCard *audioCard, struct AudioPcmHwParams *params)
{
    int32_t ret;

    if ((audioCard == NULL) || (audioCard->rtd == NULL) || (params == NULL)) {
        AUDIO_FUNC_LOGE("input param is NULL.");
        return HDF_FAILURE;
    }

    audioCard->resample.renderNeedResemple = false;

    ret = RenderCheckAndInitResample(audioCard, params);
    if (ret != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    return HwParamsDispatchDrivers(audioCard, params);
}

int32_t AudioOutputRenderHwParams(
    const struct DevHandle *handle, int cmdId, const struct AudioHwRenderParam *handleData)
{
    if (handle == NULL || handle->object == NULL || handleData == NULL) {
        AUDIO_FUNC_LOGE("The parameter is empty");
        return HDF_FAILURE;
    }

    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;
    struct AudioPcmHwParams hwParams;
    int ret;

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    if (SetHwParams(handleData, &hwParams) < 0) {
        AUDIO_FUNC_LOGE("SetHwParams failed!");
        return HDF_FAILURE;
    }

    ret = HwParamsDispatch(audioCard, &hwParams);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("hwparams dispatch failed ret=%d", ret);
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGD("success.");
    return HDF_SUCCESS;
}

int32_t AudioCallbackModeStatus(const struct AudioHwRenderParam *handleData, enum AudioCallbackType callbackType)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("param handleData is null!");
        return HDF_FAILURE;
    }

    bool callBackStatus = handleData->renderMode.hwInfo.callBackEnable;
    if (callBackStatus) {
        handleData->frameRenderMode.callbackProcess(handleData->frameRenderMode.renderhandle, callbackType);
    }
    return HDF_SUCCESS;
}

static int32_t StreamTransferWrite(struct AudioCard *audioCard, struct AudioTxData *transfer)
{
    int32_t ret;

    if (audioCard == NULL || transfer == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL.");
        return HDF_FAILURE;
    }

    ret = AudioPcmWrite(audioCard, transfer);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("pcm write failed ret=%d", ret);
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

static int32_t AudioOutputRenderResample(
    struct AudioCard *audioCard, struct AudioTxData *transfer, struct AudioTxData *outTransfer)
{
    int32_t ret;
    struct AudioResampleData resampleData;

    resampleData.inputSamples = transfer->frames;
    resampleData.inputData = (uint8_t *)transfer->buf;

    if (audioCard->resample.outputRenderBuffer == NULL) {
        AUDIO_FUNC_LOGE("resample outputRenderBuffer is null");
        return HDF_FAILURE;
    }
    resampleData.outputData = audioCard->resample.outputRenderBuffer;
    ret = AudioResamplePcmData(audioCard->resample.renderSwr, &resampleData);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioResamplePcmData failed ret=%d", ret);
        return HDF_FAILURE;
    }

    outTransfer->buf = (char *)resampleData.outputData;
    outTransfer->frames = resampleData.outputSamples;
    return HDF_SUCCESS;
}

static void AudioOutputRenderPrepareTransfer(
    struct AudioCard *audioCard, struct AudioTxData *transfer, struct AudioTxData *outTransfer)
{
    if (audioCard->resample.renderNeedResemple) {
        (void)AudioOutputRenderResample(audioCard, transfer, outTransfer);
    } else {
        outTransfer->frames = transfer->frames;
        outTransfer->buf = transfer->buf;
    }
}

static int32_t AudioOutputRenderWriteLoop(
    struct AudioCard *audioCard, struct AudioTxData *outTransfer, const struct AudioHwRenderParam *handleData)
{
    int32_t ret;
    int32_t tryNum = 50;
    int32_t buffStatus = 0;
    uint32_t sleepTime;

    do {
        ret = StreamTransferWrite(audioCard, outTransfer);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("write reg value failed ret=%d", ret);
            return HDF_FAILURE;
        }

        buffStatus = outTransfer->status;
        if (buffStatus != CIR_BUFF_NORMAL) {
            (void)AudioCallbackModeStatus(handleData, AUDIO_RENDER_FULL);
            tryNum--;
            sleepTime = outTransfer->waitTime == 0 ? AUDIO_RENDER_SLEEP_MIN_TIME : outTransfer->waitTime;
            OsalMSleep(sleepTime);
            continue;
        }
        break;
    } while (tryNum > 0);

    if (tryNum > 0) {
        (void)AudioCallbackModeStatus(handleData, AUDIO_NONBLOCK_WRITE_COMPLETED);
        return HDF_SUCCESS;
    } else {
        (void)AudioCallbackModeStatus(handleData, AUDIO_ERROR_OCCUR);
        AUDIO_FUNC_LOGE("Out of tryNum!");
        return HDF_FAILURE;
    }
}

int32_t AudioOutputRenderWriteFrame(
    struct AudioCard *audioCard, struct AudioTxData *transfer, const struct AudioHwRenderParam *handleData)
{
    struct AudioTxData outTransfer;

    if (audioCard == NULL || transfer == NULL || handleData == NULL) {
        AUDIO_FUNC_LOGE("param or handleData is null!");
        return HDF_FAILURE;
    }

    AudioOutputRenderPrepareTransfer(audioCard, transfer, &outTransfer);

    return AudioOutputRenderWriteLoop(audioCard, &outTransfer, handleData);
}

int32_t AudioOutputRenderWrite(const struct DevHandle *handle, int cmdId, const struct AudioHwRenderParam *handleData)
{
    if (handle == NULL || handle->object == NULL || handleData == NULL) {
        return HDF_FAILURE;
    }

    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;
    struct AudioTxData transfer;

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }
    OsalMutexLock(&g_renderMutex);
    transfer.buf = handleData->frameRenderMode.buffer;
    transfer.frames = handleData->frameRenderMode.bufferFrameSize;

    int32_t ret = AudioOutputRenderWriteFrame(audioCard, &transfer, handleData);
    if (ret != HDF_SUCCESS) {
        OsalMutexUnlock(&g_renderMutex);
        AUDIO_FUNC_LOGE("AudioOutputRenderWriteFrame is Fail!");
        return HDF_FAILURE;
    }
    OsalMutexUnlock(&g_renderMutex);

    return HDF_SUCCESS;
}

int32_t AudioOutputRenderStart(const struct DevHandle *handle, int cmdId, const struct AudioHwRenderParam *handleData)
{
    int32_t ret = HDF_SUCCESS;
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;
    struct AudioRuntimeDevices *rtd = NULL;

    if (handle == NULL || handle->object == NULL || handleData == NULL) {
        AUDIO_FUNC_LOGE("Invalid parameters!");
        return HDF_FAILURE;
    }

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }
    ret = AudioRenderPrepare(audioCard);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("RenderPrepare failed ret=%d", ret);
        return HDF_ERR_IO;
    }

    rtd = audioCard->rtd;
    audioCard->standbyMode = AUDIO_TURN_STANDBY_LATER;
    ret = StreamTriggerRouteImpl(audioCard, rtd, AUDIO_DRV_PCM_IOCTRL_START, AUDIO_RENDER_STREAM);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("StreamTriggerRouteImpl failed");
        return HDF_FAILURE;
    }
    ret = AudioRenderTrigger(audioCard, AUDIO_DRV_PCM_IOCTRL_START);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("platform render start failed ret=%d", ret);
        return HDF_ERR_IO;
    }

    AUDIO_FUNC_LOGI("cardServiceName: %{public}s success.", cardServiceName);
    return ret;
}

int32_t AudioOutputRenderPrepare(const struct DevHandle *handle, int cmdId, const struct AudioHwRenderParam *handleData)
{
    int32_t ret;
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;

    if (handle == NULL || handle->object == NULL || handleData == NULL) {
        AUDIO_FUNC_LOGE("Invalid parameters!");
        return HDF_FAILURE;
    }

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    ret = AudioRenderPrepare(audioCard);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("platform RenderPrepare failed ret=%d", ret);
        return HDF_ERR_IO;
    }

    AUDIO_FUNC_LOGI("cardServiceName: %{public}s success.", cardServiceName);
    return ret;
}

int32_t AudioOutputRenderStop(const struct DevHandle *handle, int cmdId, const struct AudioHwRenderParam *handleData)
{
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;
    struct AudioRuntimeDevices *rtd = NULL;
    int ret;

    if (handle == NULL || handle->object == NULL || handleData == NULL) {
        AUDIO_FUNC_LOGE("handle or handle->object or handleData is null!");
        return HDF_FAILURE;
    }

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }
    audioCard->standbyMode = handleData->renderMode.ctlParam.turnStandbyStatus;

    rtd = audioCard->rtd;
    ret = StreamTriggerRouteImpl(audioCard, rtd, AUDIO_DRV_PCM_IOCTRL_STOP, AUDIO_RENDER_STREAM);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("StreamTriggerRouteImpl failed");
        return HDF_FAILURE;
    }

    ret = AudioRenderTrigger(audioCard, AUDIO_DRV_PCM_IOCTRL_STOP);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("platform render stop failed ret=%d", ret);
        return HDF_ERR_IO;
    }

    AUDIO_FUNC_LOGI("cardServiceName: %{public}s success.", cardServiceName);
    return ret;
}

int32_t AudioOutputRenderOpen(const struct DevHandle *handle, int cmdId, const struct AudioHwRenderParam *handleData)
{
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;

    if (handle == NULL || handle->object == NULL || handleData == NULL) {
        AUDIO_FUNC_LOGE("handle or handle->object or handleData is null!");
        return HDF_FAILURE;
    }

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    if (AudioRenderOpen(audioCard) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("platform RenderOpen failed.");
        return HDF_FAILURE;
    }

    if (AudioDaiDeviceStartup(audioCard, AUDIO_RENDER_STREAM) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Dai Device Startup failed.");
        return HDF_FAILURE;
    }

    OsalMutexInit(&g_renderMutex);
    AUDIO_FUNC_LOGD("success.");
    return HDF_SUCCESS;
}

int32_t AudioOutputRenderClose(const struct DevHandle *handle, int cmdId, const struct AudioHwRenderParam *handleData)
{
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;
    int ret;

    if (handle == NULL || handle->object == NULL || handleData == NULL) {
        AUDIO_FUNC_LOGE("handle or handle->object or handleData is null!");
        return HDF_FAILURE;
    }

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    if (AudioDaiDeviceShutdown(audioCard, AUDIO_RENDER_STREAM) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Dai Device Shutdown failed.");
        return HDF_FAILURE;
    }

    ret = AudioRenderClose(audioCard);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("platform RenderClose failed ret=%d", ret);
        return HDF_ERR_IO;
    }

    if (audioCard->resample.renderSwr != NULL) {
        AudioResampleContextRelease(&audioCard->resample.renderSwr);
        audioCard->resample.renderSwr = NULL;
    }
    if (audioCard->resample.outputRenderBuffer != NULL) {
        OsalMemFree(audioCard->resample.outputRenderBuffer);
        audioCard->resample.outputRenderBuffer = NULL;
    }

    AUDIO_FUNC_LOGD("success.");

    return ret;
}

static int32_t StreamTransferMmapWrite(const struct AudioCard *audioCard, const struct AudioMmapData *txMmapData)
{
    int32_t ret;

    if (audioCard == NULL || txMmapData == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL.");
        return HDF_FAILURE;
    }

    ret = AudioPcmMmapWrite(audioCard, txMmapData);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("platform write failed ret=%d", ret);
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI("success.");
    return HDF_SUCCESS;
}

int32_t AudioOutputRenderReqMmapBuffer(
    const struct DevHandle *handle, int cmdId, const struct AudioHwRenderParam *handleData)
{
    struct AudioMmapData txMmapData;
    uint64_t mAddress;
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;

    if (handle == NULL || handle->object == NULL || handleData == NULL) {
        AUDIO_FUNC_LOGE("handle or handle->object or handleData is null!");
        return HDF_FAILURE;
    }

    (void)memset_s(&txMmapData, sizeof(struct AudioMmapData), 0, sizeof(struct AudioMmapData));

    mAddress = (uint64_t)(uintptr_t)(handleData->frameRenderMode.mmapBufDesc.memoryAddress);
    txMmapData.memoryAddress = (void *)((uintptr_t)mAddress);
    if (txMmapData.memoryAddress == NULL) {
        AUDIO_FUNC_LOGE("txMmapData.memoryAddress is NULL.");
        return HDF_FAILURE;
    }
    txMmapData.memoryFd = handleData->frameRenderMode.mmapBufDesc.memoryFd;
    txMmapData.totalBufferFrames = handleData->frameRenderMode.mmapBufDesc.totalBufferFrames;
    txMmapData.transferFrameSize = handleData->frameRenderMode.mmapBufDesc.transferFrameSize;
    txMmapData.isShareable = handleData->frameRenderMode.mmapBufDesc.isShareable;
    txMmapData.offset = handleData->frameRenderMode.mmapBufDesc.offset;

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    if (StreamTransferMmapWrite(audioCard, &txMmapData) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("render mmap write reg value failed!");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

int32_t AudioOutputRenderGetMmapPosition(
    const struct DevHandle *handle, int cmdId, struct AudioHwRenderParam *handleData)
{
    uint32_t frames = 0;
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;
    int ret;

    if (handle == NULL || handle->object == NULL || handleData == NULL) {
        AUDIO_FUNC_LOGE("handle or handle->object or handleData is null!");
        return HDF_FAILURE;
    }

    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    ret = AudioPcmPointer(audioCard, &frames, AUDIO_RENDER_STREAM);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioPcmPointer is failed!");
        return HDF_FAILURE;
    }

    handleData->frameRenderMode.frames = frames;
    return HDF_SUCCESS;
}

int32_t AudioOutputRenderSetRenderRoute(
    const struct DevHandle *handle, int cmdId, struct AudioHwRenderParam *handleData)
{
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;
    enum AudioPortPin descPins;
    uint32_t deviceNum = 0;
    int ret = HDF_SUCCESS;
    if (handle == NULL || handle->object == NULL || handleData == NULL) {
        AUDIO_FUNC_LOGE("handle or handle->object or handleData is null!");
        return HDF_FAILURE;
    }
    cardServiceName = handleData->renderMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    descPins = handleData->renderMode.hwInfo.deviceDescript.pins;
    if (descPins == PIN_OUT_HDMI || descPins == PIN_OUT_USB_HEADSET || descPins == PIN_OUT_USB_EXT) {
        AUDIO_FUNC_LOGI("descPins is %d does not require setting up route", descPins);
        return HDF_SUCCESS;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    deviceNum = handleData->renderMode.hwInfo.pathSelect.deviceInfo.deviceNum;
    if (deviceNum < AUDIO_MIN_DEVICENUM) {
        AUDIO_FUNC_LOGE("AUDIO_MIN_ADAPTERNUM Failed!");
        return HDF_FAILURE;
    }
    ret = WritePathSelectControls(handleData, deviceNum);
    if (ret != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    ret = AudioCodecUpdateRoute(audioCard->rtd->codec, AUDIO_RENDER_STREAM, descPins);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodecUpdateRoute is failed!");
        return HDF_FAILURE;
    }
    AUDIO_FUNC_LOGI("Enter.");
    return HDF_SUCCESS;
}

int32_t AudioInterfaceLibOutputRender(const struct DevHandle *handle, int cmdId, struct AudioHwRenderParam *handleData)
{
    if (handle == NULL) {
        AUDIO_FUNC_LOGE("Input Render handle is NULL!");
        return HDF_FAILURE;
    }
    if (handle->object == NULL || handleData == NULL) {
        AUDIO_FUNC_LOGE("handle->object or handleData is null!");
        return HDF_FAILURE;
    }

    switch (cmdId) {
        case AUDIO_DRV_PCM_IOCTL_HW_PARAMS:
            return AudioOutputRenderHwParams(handle, cmdId, handleData);
        case AUDIO_DRV_PCM_IOCTL_WRITE:
            return AudioOutputRenderWrite(handle, cmdId, handleData);
        case AUDIO_DRV_PCM_IOCTRL_STOP:
            return AudioOutputRenderStop(handle, cmdId, handleData);
        case AUDIO_DRV_PCM_IOCTRL_START:
            return AudioOutputRenderStart(handle, cmdId, handleData);
        case AUDIO_DRV_PCM_IOCTL_PREPARE:
            return AudioOutputRenderPrepare(handle, cmdId, handleData);
        case AUDIO_DRV_PCM_IOCTRL_RENDER_CLOSE:
            return AudioOutputRenderClose(handle, cmdId, handleData);
        case AUDIO_DRV_PCM_IOCTRL_RENDER_OPEN:
            return AudioOutputRenderOpen(handle, cmdId, handleData);
        case AUDIODRV_CTL_IOCTL_PAUSE_WRITE:
            return AudioCtlRenderSetPauseStu(handle, cmdId, handleData);
        case AUDIO_DRV_PCM_IOCTL_MMAP_BUFFER:
            return AudioOutputRenderReqMmapBuffer(handle, cmdId, handleData);
        case AUDIO_DRV_PCM_IOCTL_MMAP_POSITION:
            return (AudioOutputRenderGetMmapPosition(handle, cmdId, handleData));
        default:
            AUDIO_FUNC_LOGE("Output Mode not support!");
            return HDF_FAILURE;
    }
}

int32_t AudioInterfaceLibModeRender(const struct DevHandle *handle, struct AudioHwRenderParam *handleData, int cmdId)
{
    if (handle == NULL || handle->object == NULL || handleData == NULL) {
        AUDIO_FUNC_LOGE("paras is NULL!");
        return HDF_FAILURE;
    }
    switch (cmdId) {
        case AUDIO_DRV_PCM_IOCTL_HW_PARAMS:
        case AUDIO_DRV_PCM_IOCTL_WRITE:
        case AUDIO_DRV_PCM_IOCTRL_STOP:
        case AUDIO_DRV_PCM_IOCTRL_START:
        case AUDIO_DRV_PCM_IOCTL_PREPARE:
        case AUDIODRV_CTL_IOCTL_PAUSE_WRITE:
        case AUDIO_DRV_PCM_IOCTL_MMAP_BUFFER:
        case AUDIO_DRV_PCM_IOCTL_MMAP_POSITION:
        case AUDIO_DRV_PCM_IOCTRL_RENDER_OPEN:
        case AUDIO_DRV_PCM_IOCTRL_RENDER_CLOSE:
            return (AudioInterfaceLibOutputRender(handle, cmdId, handleData));
        case AUDIODRV_CTL_IOCTL_UPDATE_ROUTER:
            return AudioOutputRenderSetRenderRoute(handle, cmdId, handleData);
        case AUDIODRV_CTL_IOCTL_ELEM_WRITE:
        case AUDIODRV_CTL_IOCTL_ELEM_READ:
        case AUDIODRV_CTL_IOCTL_ELEM_LIST:
        case AUDIODRV_CTL_IOCTL_ELEM_CARD:
        case AUDIODRV_CTL_IOCTL_ELEM_HDMI:
        case AUDIODRV_CTL_IOCTL_MUTE_WRITE:
        case AUDIODRV_CTL_IOCTL_MUTE_READ:
        case AUDIODRV_CTL_IOCTL_GAIN_WRITE:
        case AUDIODRV_CTL_IOCTL_GAIN_READ:
        case AUDIODRV_CTL_IOCTL_CHANNEL_MODE_WRITE:
        case AUDIODRV_CTL_IOCTL_CHANNEL_MODE_READ:
        case AUDIODRV_CTL_IOCTL_SCENESELECT_WRITE:
        case AUDIODRV_CTL_IOCTL_GAINTHRESHOLD_READ:
        case AUDIODRV_CTL_IOCTL_VOL_THRESHOLD_READ:
            return (AudioInterfaceLibCtlRender(handle, cmdId, handleData));
        default:
            AUDIO_FUNC_LOGE("Mode Error!");
            break;
    }
    return HDF_ERR_NOT_SUPPORT;
}
