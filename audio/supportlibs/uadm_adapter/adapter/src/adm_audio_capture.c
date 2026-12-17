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
#include "audio_common.h"
#include "audio_dai_base.h"
#include "audio_dsp_base.h"
#include "audio_if_lib_capture.h"
#include "audio_if_lib_render.h"
#include "audio_platform_base.h"
#include "audio_uhdf_log.h"
#include "osal_mem.h"
#include "osal_time.h"
#include "securec.h"
#include <stdlib.h>
#include <unistd.h>

#define HDF_LOG_TAG HDF_AUDIO_HAL_LIB

/* virtual mixer device */
#define AUDIO_REPLY_EXTEND           64
#define AUDIO_SIZE_FRAME_16K         (16 * 1024)
#define AUDIO_TRYNUM                 2
#define AUDIO_US_TO_MS               1000
#define AUDIO_CAPTURE_SLEEP_MIN_TIME 10
#define AUDIO_TRYNUM_TIME            ((AUDIO_US_TO_MS)*1)
#define AUDIO_CAP_WAIT_DELAY         ((AUDIO_US_TO_MS)*5)
#define BIT_TO_BYTE                  8

int32_t SetHwParamsCapture(const struct AudioHwCaptureParam * const handleData, struct AudioPcmHwParams *hwParams)
{
    if (handleData == NULL || hwParams == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL!");
        return HDF_FAILURE;
    }
    (void)memset_s(hwParams, sizeof(struct AudioPcmHwParams), 0, sizeof(struct AudioPcmHwParams));
    hwParams->streamType = AUDIO_CAPTURE_STREAM;
    hwParams->channels = handleData->frameCaptureMode.attrs.channelCount;
    hwParams->rate = handleData->frameCaptureMode.attrs.sampleRate;
    hwParams->periodSize = handleData->frameCaptureMode.periodSize;
    hwParams->periodCount = handleData->frameCaptureMode.periodCount;
    hwParams->cardServiceName = (char *)handleData->captureMode.hwInfo.cardServiceName;
    hwParams->format = handleData->frameCaptureMode.attrs.format;
    hwParams->period = handleData->frameCaptureMode.attrs.period;
    hwParams->frameSize = handleData->frameCaptureMode.attrs.frameSize;
    hwParams->isBigEndian = handleData->frameCaptureMode.attrs.isBigEndian;
    hwParams->isSignedData = handleData->frameCaptureMode.attrs.isSignedData;
    hwParams->startThreshold = handleData->frameCaptureMode.attrs.startThreshold;
    hwParams->stopThreshold = handleData->frameCaptureMode.attrs.stopThreshold;
    hwParams->silenceThreshold = handleData->frameCaptureMode.attrs.silenceThreshold;

    AUDIO_FUNC_LOGI("silenceThreshold: %{public}d", hwParams->silenceThreshold);
    return HDF_SUCCESS;
}

int32_t AudioCtlCaptureSetPauseStu(
    const struct DevHandle *handle, int cmdId, const struct AudioHwCaptureParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("CaptureSetPauseStu paras is NULL!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;
    struct AudioRuntimeDevices *rtd = NULL;
    int ret;

    cmdId = handleData->captureMode.ctlParam.pause ? AUDIO_DRV_PCM_IOCTRL_PAUSE_CAPTURE :
                                                     AUDIO_DRV_PCM_IOCTRL_RESUME_CAPTURE;

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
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
    ret = StreamTriggerRouteImpl(audioCard, rtd, cmdId, AUDIO_CAPTURE_STREAM);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("StreamTriggerRouteImpl failed");
        return HDF_FAILURE;
    }
    ret = AudioCaptureTrigger(audioCard, cmdId);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("platform captur pause failed ret=%d", ret);
        return HDF_ERR_IO;
    }

    return ret;
}

int32_t AudioCtlCaptureGetVolume(const struct DevHandle *handle, int cmdId, struct AudioHwCaptureParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("CaptureGetVolume paras is NULL!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;
    uint32_t volume;
    int ret;

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    ret = AudioCodeGetVolume(audioCard->rtd->codec, AUDIO_CAPTURE_STREAM, &volume);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodeGetVolume failed.");
        return ret;
    }
    handleData->captureMode.ctlParam.volume = volume;
    return ret;
}

int32_t AudioCtlCaptureSetVolume(
    const struct DevHandle *handle, int cmdId, const struct AudioHwCaptureParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("CaptureSetVolume paras is NULL!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName;
    uint32_t volume;
    int ret;

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }
    volume = handleData->captureMode.ctlParam.volume;

    ret = AudioCodeSetVolume(audioCard->rtd->codec, AUDIO_CAPTURE_STREAM, volume);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodeSetVolume failed.");
        return ret;
    }

    AUDIO_FUNC_LOGD("Success");
    return ret;
}

int32_t AudioCtlCaptureSetMuteStu(
    const struct DevHandle *handle, int cmdId, const struct AudioHwCaptureParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("CaptureSetMuteStu paras is NULL!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName;
    bool volume;
    int ret;

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    volume = handleData->captureMode.ctlParam.mute;
    ret = AudioCodeSetMute(audioCard->rtd->codec, AUDIO_CAPTURE_STREAM, volume);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodeSetMute failed.");
        return ret;
    }

    AUDIO_FUNC_LOGD("Success");
    return ret;
}

int32_t AudioCtlCaptureGetMuteStu(const struct DevHandle *handle, int cmdId, struct AudioHwCaptureParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("CaptureGetMuteStu paras is NULL!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName;
    bool volume;
    int ret;

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    ret = AudioCodeGetMute(audioCard->rtd->codec, AUDIO_CAPTURE_STREAM, &volume);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodeGetMute failed.");
        return ret;
    }

    handleData->captureMode.ctlParam.mute = volume;
    return HDF_SUCCESS;
}

int32_t AudioCtlCaptureSetGainStu(
    const struct DevHandle *handle, int cmdId, const struct AudioHwCaptureParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("CaptureSetGainStu paras is NULL!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName;
    uint32_t volume;
    int ret;

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    volume = (uint32_t)handleData->captureMode.ctlParam.audioGain.gain;
    ret = AudioCodeSetGain(audioCard->rtd->codec, AUDIO_CAPTURE_STREAM, volume);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodeSetGain failed.");
        return ret;
    }

    AUDIO_FUNC_LOGD("Success");
    return ret;
}

int32_t AudioCtlCaptureGetGainStu(const struct DevHandle *handle, int cmdId, struct AudioHwCaptureParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("CaptureGetGainStu paras is NULL!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName;
    uint32_t volume;
    int ret;

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    ret = AudioCodeGetGain(audioCard->rtd->codec, AUDIO_CAPTURE_STREAM, &volume);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodeGetGain failed.");
        return ret;
    }

    handleData->captureMode.ctlParam.audioGain.gain = (float)volume;
    AUDIO_FUNC_LOGD("Success");
    return ret;
}

int32_t AudioCtlCaptureSceneSelectSBuf(
    const struct AudioHwCaptureParam *handleData, int32_t deviceIndex, struct AudioCtrlElemValue *elemValue)
{
    if (handleData == NULL || elemValue == NULL) {
        AUDIO_FUNC_LOGE("CaptureSceneSelectSBuf handleData or sBufs is NULL!");
        return HDF_FAILURE;
    }
    if (deviceIndex < 0 || deviceIndex > PATHPLAN_COUNT - 1) {
        AUDIO_FUNC_LOGE("deviceIndex is Invalid!");
        return HDF_FAILURE;
    }
    elemValue->id.cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
    elemValue->id.iface = AUDIODRV_CTL_ELEM_IFACE_MIXER;
    elemValue->id.itemName =
        handleData->captureMode.hwInfo.pathSelect.deviceInfo.deviceSwitchs[deviceIndex].deviceSwitch;
#ifdef AUDIO_HAL_P7885
    elemValue->value[0] =
        (uint32_t)atoi(handleData->captureMode.hwInfo.pathSelect.deviceInfo.deviceSwitchs[deviceIndex].value);
#else
    elemValue->value[0] = handleData->captureMode.hwInfo.pathSelect.deviceInfo.deviceSwitchs[deviceIndex].value;
#endif

    return HDF_SUCCESS;
}

static int32_t WriteCapturePathSelectControls(const struct AudioHwCaptureParam *handleData, int32_t deviceNum)
{
    int32_t index;
    int ret;
    struct AudioCtrlElemValue elemValue;

    for (index = 0; index < deviceNum; index++) {
        if (AudioCtlCaptureSceneSelectSBuf(handleData, index, &elemValue) < 0) {
            AUDIO_FUNC_LOGE("AudioCtlCaptureSceneSelectSBuf Failed!");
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

static int32_t AudioCtlCaptureSceneSelectCodec(struct AudioCard *audioCard, enum AudioCategory type)
{
    int32_t ret;

    ret = AudioCodecSceneSelect(audioCard->rtd->codec, AUDIO_CAPTURE_STREAM, type);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodecSceneSelect failed.");
        return ret;
    }
    return HDF_SUCCESS;
}

int32_t AudioCtlCaptureSceneSelect(
    const struct DevHandle *handle, int cmdId, const struct AudioHwCaptureParam *handleData)
{
    int32_t deviceNum;
    struct AudioCard *audioCard = NULL;
    enum AudioCategory type;

    if (handle == NULL || handleData == NULL) {
        AUDIO_FUNC_LOGE("CaptureSceneSelect parameter is empty!");
        return HDF_FAILURE;
    }

    if (strstr(handleData->captureMode.hwInfo.adapterName, USB) != NULL ||
        strstr(handleData->captureMode.hwInfo.adapterName, HDMI) != NULL) {
        return HDF_SUCCESS;
    }

    deviceNum = handleData->captureMode.hwInfo.pathSelect.deviceInfo.deviceNum;
    if (deviceNum < AUDIO_MIN_DEVICENUM) {
        AUDIO_FUNC_LOGE("AUDIO_MIN_ADAPTERNUM Failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(handleData->captureMode.hwInfo.cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    type = handleData->frameCaptureMode.attrs.type;
    return AudioCtlCaptureSceneSelectCodec(audioCard, type);
}

int32_t AudioCtlCaptureGetGainThreshold(
    const struct DevHandle *handle, int cmdId, struct AudioHwCaptureParam *handleData)
{
    if (handle == NULL || handleData == NULL) {
        AUDIO_FUNC_LOGE("CaptureGetGainThreshold paras is NULL!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName;
    uint32_t min;
    uint32_t max;
    int ret;

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    ret = AudioCodeGetGainThreshold(audioCard->rtd->codec, AUDIO_CAPTURE_STREAM, &min, &max);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodeGetVolumeThreshold failed.");
        return ret;
    }
    handleData->captureMode.ctlParam.audioGain.gainMax = max;
    handleData->captureMode.ctlParam.audioGain.gainMin = min;

    return ret;
}

int32_t AudioCtlCaptureGetVolThreshold(
    const struct DevHandle *handle, int cmdId, struct AudioHwCaptureParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("paras is NULL!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName;
    uint32_t min;
    uint32_t max;
    int ret;

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }
    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    ret = AudioCodeGetVolumeThreshold(audioCard->rtd->codec, AUDIO_CAPTURE_STREAM, &min, &max);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodeGetVolumeThreshold failed.");
        return ret;
    }
    handleData->captureMode.ctlParam.volThreshold.volMax = max;
    handleData->captureMode.ctlParam.volThreshold.volMin = min;
    AUDIO_FUNC_LOGD("Success");
    return ret;
}

int32_t AudioInterfaceLibCtlCapture(const struct DevHandle *handle, int cmdId, struct AudioHwCaptureParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("paras is NULL!");
        return HDF_FAILURE;
    }

    switch (cmdId) {
        /* setPara: */
        case AUDIODRV_CTL_IOCTL_ELEM_WRITE_CAPTURE:
            return AudioCtlCaptureSetVolume(handle, cmdId, handleData);
        case AUDIODRV_CTL_IOCTL_MUTE_WRITE_CAPTURE:
            return AudioCtlCaptureSetMuteStu(handle, cmdId, handleData);
        case AUDIODRV_CTL_IOCTL_MUTE_READ_CAPTURE:
            return AudioCtlCaptureGetMuteStu(handle, cmdId, handleData);
        /* getPara: */
        case AUDIODRV_CTL_IOCTL_ELEM_READ_CAPTURE:
            return AudioCtlCaptureGetVolume(handle, cmdId, handleData);
        case AUDIODRV_CTL_IOCTL_GAIN_WRITE_CAPTURE:
            return AudioCtlCaptureSetGainStu(handle, cmdId, handleData);
        case AUDIODRV_CTL_IOCTL_GAIN_READ_CAPTURE:
            return AudioCtlCaptureGetGainStu(handle, cmdId, handleData);
        case AUDIODRV_CTL_IOCTL_SCENESELECT_CAPTURE:
            return AudioCtlCaptureSceneSelect(handle, cmdId, handleData);
        case AUDIODRV_CTL_IOCTL_GAINTHRESHOLD_CAPTURE:
            return AudioCtlCaptureGetGainThreshold(handle, cmdId, handleData);
        case AUDIODRV_CTL_IOCTL_VOL_THRESHOLD_CAPTURE:
            return AudioCtlCaptureGetVolThreshold(handle, cmdId, handleData);
        default:
            AUDIO_FUNC_LOGE("Ctl Mode not support!");
            return HDF_FAILURE;
    }
}

static int32_t CaptureMatchParameters(
    struct AudioPcmHwParams *params, struct AudioDeviceDescription *deviceDesc, bool *support)
{
    uint32_t sampleFormat;
    int32_t ret;

    if (!deviceDesc->supportCapture) {
        AUDIO_FUNC_LOGE("card device does not support capture.");
        return HDF_FAILURE;
    }
    ret = AudioFormatToSampleFormat(params->format, &sampleFormat);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioFormatToBitWidth failed.");
        return HDF_FAILURE;
    }

    for (uint32_t i = 0; i < deviceDesc->captureFormatCount; i++) {
        if (deviceDesc->captureDevFormat[i].devChannls != params->channels) {
            continue;
        }
        if (deviceDesc->captureDevFormat[i].devPcmFormat != sampleFormat) {
            continue;
        }
        for (uint32_t j = 0; j < deviceDesc->captureDevFormat[i].devRateCount; j++) {
            if (deviceDesc->captureDevFormat[i].devRate[j] == params->rate) {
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

static int32_t AudioResampleInit(struct AudioCard *audioCard, struct AudioPcmHwParams *params)
{
    int32_t ret;
    enum AVSampleFormat sampleFmt;
    ret = AudioResampleContextInit(&audioCard->resample.captureSwr);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("input param is NULL.");
        return ret;
    }

    audioCard->resample.captureRspParam.inputChannel = audioCard->deviceDesc->captureDevFormat[0].devChannls;
    ret = AudioSampFmtToRsmplFmt(audioCard->deviceDesc->captureDevFormat[0].devPcmFormat, &sampleFmt);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioSampFmtToRsmplFmt failed.");
        return HDF_FAILURE;
    }
    audioCard->resample.captureRspParam.inputFmt = sampleFmt;
    audioCard->resample.captureRspParam.inputRate = audioCard->deviceDesc->captureDevFormat[0].devRate[0];

    audioCard->resample.captureRspParam.outputChannel = params->channels;
    ret = AudioPcmFmtToRsmplFmt(params->format, &sampleFmt);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioFormatToBitWidth failed.");
        return HDF_FAILURE;
    }
    audioCard->resample.captureRspParam.outputFmt = sampleFmt;
    audioCard->resample.captureRspParam.outputRate = params->rate;

    ret = AudioResampleSetParam(audioCard->resample.captureSwr, &audioCard->resample.captureRspParam);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioResampleSetParam failed.");
        return HDF_FAILURE;
    }

    if (audioCard->resample.outputCaptureBuffer == NULL) {
        audioCard->resample.outputCaptureBuffer = OsalMemCalloc(AUDIO_RESAMPLE_OUTPUT_BUFFER_SIZE);
        if (audioCard->resample.outputCaptureBuffer == NULL) {
            AUDIO_FUNC_LOGE("OsalMemAlloc failed.");
            return HDF_FAILURE;
        }
    }

    AUDIO_FUNC_LOGI("inputFmt: %{public}d inputRate: %{public}d inputChannel: %{public}d "
                    "outputFmt: %{public}d outputRate: %{public}d outputChannel: %{public}d",
        audioCard->resample.captureRspParam.inputFmt, audioCard->resample.captureRspParam.inputRate,
        audioCard->resample.captureRspParam.inputChannel, audioCard->resample.captureRspParam.outputFmt,
        audioCard->resample.captureRspParam.outputRate, audioCard->resample.captureRspParam.outputChannel);

    return HDF_SUCCESS;
}

static int32_t CaptureCheckSupportParam(
    struct AudioCard *audioCard, struct AudioPcmHwParams *params, bool *supportParam)
{
    if (audioCard->deviceDesc == NULL) {
        return HDF_SUCCESS;
    }

    if (CaptureMatchParameters(params, audioCard->deviceDesc, supportParam) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("RenderMatchParameters failed.");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static int32_t CaptureResampleInit(
    struct AudioCard *audioCard, struct AudioPcmHwParams *params, uint32_t channels, uint32_t rate)
{
    enum AudioFormat format;
    uint32_t sampleSize;
    uint32_t formatBits;
    uint32_t tempVal;
    int32_t ret;

    ret = AudioResampleInit(audioCard, params);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioResampleInit failed.");
        return HDF_FAILURE;
    }
    params->channels = audioCard->deviceDesc->captureDevFormat[0].devChannls;

    if ((channels != params->channels) && (channels > params->channels)) {
        if (channels == 0) {
            AUDIO_FUNC_LOGE("channels is 0.");
            return HDF_FAILURE;
        }
        params->silenceThreshold = params->silenceThreshold * params->channels / channels;
    }

    if (AudioSampleFormatToFormat(audioCard->deviceDesc->captureDevFormat[0].devPcmFormat, &format) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioSampleFormatToFormat failed.");
        return HDF_FAILURE;
    }
    params->format = format;
    params->rate = audioCard->deviceDesc->captureDevFormat[0].devRate[0];

    if ((rate != params->rate) && (rate > params->rate)) {
        if (rate == 0) {
            AUDIO_FUNC_LOGE("rate is 0.");
            return HDF_FAILURE;
        }
        params->silenceThreshold = params->silenceThreshold * params->rate / rate;
    }

    ret = AudioFormatToBitWidth(params->format, &formatBits);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioFormatToBitWidth failed.");
        return HDF_FAILURE;
    }
    sampleSize = formatBits / BIT_TO_BYTE;
    tempVal = params->silenceThreshold % (sampleSize * channels);
    if (tempVal != 0) {
        params->silenceThreshold = params->silenceThreshold - tempVal;
    }
    audioCard->resample.captureNeedResemple = true;

    AUDIO_FUNC_LOGI(
        "channels: %{public}d, format: %{public}d rate: %{public}d", params->channels, format, params->rate);
    return HDF_SUCCESS;
}

static int32_t HwParamsDispatchDrivers(struct AudioCard *audioCard, struct AudioPcmHwParams *params)
{
#ifndef CONFIG_DRIVERS_HDF_AUDIO_IMX8MM
    if (AudioCodeHwParams(audioCard->rtd->codec, params, AUDIO_CAPTURE_STREAM) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("codec dai hardware params failed.");
        return HDF_FAILURE;
    }
#endif
    if (AudioDaiHwParams(audioCard->rtd->cpuDai, params, AUDIO_CAPTURE_STREAM) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("cpu dai hardware params failed.");
        return HDF_FAILURE;
    }

    if (AudioHwParams(audioCard, params) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("platform dai hardware params failed.");
        return HDF_FAILURE;
    }

    if (AudioDspHwParams(audioCard->rtd->dsp, params, AUDIO_CAPTURE_STREAM) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("dsp dai hardware params failed.");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static int32_t HwParamsDispatch(struct AudioCard *audioCard, struct AudioPcmHwParams *params)
{
    bool supportParam = false;
    uint32_t channels;
    uint32_t rate;
    int32_t ret;

    if ((audioCard == NULL) || (audioCard->rtd == NULL) || (params == NULL)) {
        AUDIO_FUNC_LOGE("input param is NULL.");
        return HDF_FAILURE;
    }
    audioCard->resample.captureNeedResemple = false;

    ret = CaptureCheckSupportParam(audioCard, params, &supportParam);
    if (ret != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    if (!supportParam) {
        channels = params->channels;
        rate = params->rate;
        ret = CaptureResampleInit(audioCard, params, channels, rate);
        if (ret != HDF_SUCCESS) {
            return HDF_FAILURE;
        }
    }

    return HwParamsDispatchDrivers(audioCard, params);
}

int32_t AudioOutputCaptureHwParams(
    const struct DevHandle *handle, int cmdId, const struct AudioHwCaptureParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("Function parameter is NULL!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;
    struct AudioPcmHwParams hwParams;
    int ret;

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    ret = SetHwParamsCapture(handleData, &hwParams);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("SetHwParamsCapture Failed");
        return HDF_FAILURE;
    }

    ret = HwParamsDispatch(audioCard, &hwParams);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("hwparams dispatch failed ret=%d", ret);
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t AudioOutputCaptureOpen(const struct DevHandle *handle, int cmdId, const struct AudioHwCaptureParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("Function parameter is NULL!");
        return HDF_FAILURE;
    }

    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    if (AudioCaptureOpen(audioCard) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("platform CaptureOpen failed");
        return HDF_ERR_IO;
    }

    if (AudioDaiDeviceStartup(audioCard, AUDIO_CAPTURE_STREAM) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Dai Device Startup failed.");
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGD("success.");
    return HDF_SUCCESS;
}

int32_t AudioOutputCaptureClose(const struct DevHandle *handle, int cmdId, const struct AudioHwCaptureParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("Function parameter is NULL!");
        return HDF_FAILURE;
    }

    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    if (AudioCaptureClose(audioCard) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("platform CaptureClose failed");
        return HDF_ERR_IO;
    }

    if (AudioDaiDeviceShutdown(audioCard, AUDIO_CAPTURE_STREAM) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Dai Device Shutdown failed.");
        return HDF_FAILURE;
    }

    if (audioCard->resample.captureSwr != NULL) {
        AudioResampleContextRelease(&audioCard->resample.captureSwr);
        audioCard->resample.captureSwr = NULL;
    }
    if (audioCard->resample.outputCaptureBuffer != NULL) {
        OsalMemFree(audioCard->resample.outputCaptureBuffer);
        audioCard->resample.outputCaptureBuffer = NULL;
    }

    AUDIO_FUNC_LOGD("success.");
    return HDF_SUCCESS;
}

int32_t AudioOutputCaptureReadFrame(struct AudioCard *audioCard, struct AudioRxData *rxData)
{
    int32_t tryNumReply = 100; // try get reply count
    int ret;
    uint32_t sleepTime;

    if (audioCard == NULL || rxData == NULL) {
        AUDIO_FUNC_LOGE("paras is NULL!");
        return HDF_FAILURE;
    }

    do {
        ret = AudioPcmRead(audioCard, rxData);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("pcm read failed ret=%{public}d", ret);
            return HDF_FAILURE;
        }

        if (rxData->status != ENUM_CIR_BUFF_NORMAL) {
            sleepTime = rxData->waitTime == 0 ? AUDIO_CAPTURE_SLEEP_MIN_TIME : rxData->waitTime;
            OsalMSleep(sleepTime);
            tryNumReply--;
            continue;
        }
        break;
    } while (tryNumReply > 0);

    if (tryNumReply <= 0) {
        AUDIO_FUNC_LOGE("Out of tryNumReply!");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

#ifdef MONO_TO_STEREO
void CaptureChannelFixed(void *data, uint32_t len)
{
    int16_t *pcmLeft = (int16_t *)data;
    int16_t *pcmRight = pcmLeft + 1; // right channel offset + 1

    for (uint32_t index = 0; index < len; index += 2) { // 16bit, step = 2
        pcmRight[index] = pcmLeft[index];
    }
    return;
}
#endif

int32_t AudioInputCaptureReadInfoToHandleData(struct AudioHwCaptureParam *handleData, struct AudioRxData *rxData)
{
    if (handleData == NULL || rxData == NULL) {
        AUDIO_FUNC_LOGE("paras is NULL!");
        return HDF_FAILURE;
    }

    int32_t ret = memcpy_s(handleData->frameCaptureMode.buffer, FRAME_DATA, rxData->buf, rxData->bufSize);
    if (ret != 0) {
        return HDF_FAILURE;
    }
#ifdef MONO_TO_STEREO
    if (g_hwParams.channels == 2) {                                             // if rk3568 channel = 2, and 16bit
        CaptureChannelFixed(handleData->frameCaptureMode.buffer, dataSize / 2); // len = dataSize / 2
    }
#endif
    handleData->frameCaptureMode.bufferSize = rxData->bufSize;
    handleData->frameCaptureMode.bufferFrameSize = rxData->frames;
    return HDF_SUCCESS;
}

static int32_t AudioOutputCaptureReadWithResample(
    struct AudioCard *audioCard, struct AudioRxData *rxData, struct AudioRxData *outTransfer)
{
    struct AudioResampleData resampleData;
    int ret;

    resampleData.inputSamples = rxData->frames;
    resampleData.inputData = (uint8_t *)rxData->buf;

    if (audioCard->resample.outputCaptureBuffer == NULL) {
        AUDIO_FUNC_LOGE("resample outputCaptureBuffer is null");
        return HDF_FAILURE;
    }
    resampleData.outputData = audioCard->resample.outputCaptureBuffer;

    ret = AudioResamplePcmData(audioCard->resample.captureSwr, &resampleData);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioResamplePcmData failed ret=%d", ret);
        return HDF_FAILURE;
    }

    outTransfer->buf = (char *)resampleData.outputData;
    outTransfer->frames = resampleData.outputSamples;
    outTransfer->bufSize = outTransfer->frames * audioCard->resample.captureRspParam.outputChannel *
        av_get_bytes_per_sample(audioCard->resample.captureRspParam.outputFmt);
    return HDF_SUCCESS;
}

int32_t AudioOutputCaptureRead(const struct DevHandle *handle, int cmdId, struct AudioHwCaptureParam *handleData)
{
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;
    struct AudioRxData rxData;
    struct AudioRxData outTransfer;
    int ret;

    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("paras is NULL!");
        return HDF_FAILURE;
    }

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    ret = AudioOutputCaptureReadFrame(audioCard, &rxData);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioOutputCaptureReadFrame failed!");
        return HDF_FAILURE;
    }

    if (rxData.bufSize > FRAME_DATA || handleData->frameCaptureMode.buffer == NULL) {
        AUDIO_FUNC_LOGE("Buffer is NULL or DataSize overflow!");
        return HDF_FAILURE;
    }

    if (audioCard->resample.captureNeedResemple) {
        ret = AudioOutputCaptureReadWithResample(audioCard, &rxData, &outTransfer);
        if (ret != HDF_SUCCESS) {
            return HDF_FAILURE;
        }
    } else {
        outTransfer.frames = rxData.frames;
        outTransfer.buf = rxData.buf;
        outTransfer.bufSize = rxData.bufSize;
    }

    ret = AudioInputCaptureReadInfoToHandleData(handleData, &outTransfer);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioInputCaptureReadInfoToHandleData Failed!");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

int32_t AudioOutputCaptureStart(const struct DevHandle *handle, int cmdId, const struct AudioHwCaptureParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("CaptureStartPrepare Failed to send service call!");
        return HDF_FAILURE;
    }

    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;
    struct AudioRuntimeDevices *rtd = NULL;
    int ret;

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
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
    ret = StreamTriggerRouteImpl(audioCard, rtd, AUDIO_DRV_PCM_IOCTRL_START_CAPTURE, AUDIO_CAPTURE_STREAM);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("StreamTriggerRouteImpl failed");
        return HDF_FAILURE;
    }
    ret = AudioCaptureTrigger(audioCard, AUDIO_DRV_PCM_IOCTRL_START_CAPTURE);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("platform capture stop failed ret=%d", ret);
        return HDF_ERR_IO;
    }

    return HDF_SUCCESS;
}

int32_t AudioOutputCaptureStartPrepare(
    const struct DevHandle *handle, int cmdId, const struct AudioHwCaptureParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("CaptureStartPrepare Failed to send service call!");
        return HDF_FAILURE;
    }

    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;
    int ret;

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    if (audioCard == NULL) {
        AUDIO_FUNC_LOGE("CapturePrepare get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    ret = AudioCapturePrepare(audioCard);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("platform CapturePrepare failed ret=%d", ret);
        return HDF_ERR_IO;
    }

    return HDF_SUCCESS;
}

int32_t AudioOutputCaptureStop(const struct DevHandle *handle, int cmdId, const struct AudioHwCaptureParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("CaptureStop paras is NULL!");
        return HDF_FAILURE;
    }
    struct AudioCard *audioCard = NULL;
    const char *cardServiceName = NULL;
    struct AudioRuntimeDevices *rtd = NULL;
    int ret;

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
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
    ret = StreamTriggerRouteImpl(audioCard, rtd, AUDIO_DRV_PCM_IOCTRL_STOP_CAPTURE, AUDIO_CAPTURE_STREAM);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("StreamTriggerRouteImpl failed");
        return HDF_FAILURE;
    }
    ret = AudioCaptureTrigger(audioCard, AUDIO_DRV_PCM_IOCTRL_STOP_CAPTURE);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("platform capture stop failed ret=%d", ret);
        return HDF_ERR_IO;
    }
    return HDF_SUCCESS;
}

static int32_t StreamTransferMmapRead(const struct AudioCard *audioCard, const struct AudioMmapData *rxMmapData)
{
    int32_t ret;
    AUDIO_FUNC_LOGD("entry.");

    if (audioCard == NULL || rxMmapData == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL.");
        return HDF_FAILURE;
    }

    ret = AudioPcmMmapRead(audioCard, rxMmapData);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("platform read failed ret=%d", ret);
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGD("sucess.");
    return HDF_SUCCESS;
}

int32_t AudioOutputCaptureReqMmapBuffer(
    const struct DevHandle *handle, int cmdId, const struct AudioHwCaptureParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("handleData is null!");
        return HDF_FAILURE;
    }
    const char *cardServiceName = NULL;
    struct AudioCard *audioCard = NULL;
    struct AudioMmapData rxMmapData;

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    (void)memset_s(&rxMmapData, sizeof(struct AudioMmapData), 0, sizeof(struct AudioMmapData));
    rxMmapData.memoryAddress = handleData->frameCaptureMode.mmapBufDesc.memoryAddress;
    rxMmapData.memoryFd = handleData->frameCaptureMode.mmapBufDesc.memoryFd;
    rxMmapData.totalBufferFrames = handleData->frameCaptureMode.mmapBufDesc.totalBufferFrames;
    rxMmapData.transferFrameSize = handleData->frameCaptureMode.mmapBufDesc.transferFrameSize;
    rxMmapData.isShareable = handleData->frameCaptureMode.mmapBufDesc.isShareable;
    rxMmapData.offset = handleData->frameCaptureMode.mmapBufDesc.offset;

    if (rxMmapData.memoryAddress == NULL) {
        AUDIO_FUNC_LOGE("rxMmapData.memoryAddress is NULL.");
        return HDF_FAILURE;
    }

    if (StreamTransferMmapRead(audioCard, &rxMmapData) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("capture mmap read reg value failed!");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

int32_t AudioOutputCaptureGetMmapPosition(
    const struct DevHandle *handle, int cmdId, struct AudioHwCaptureParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("handleData is null!");
        return HDF_FAILURE;
    }

    const char *cardServiceName = NULL;
    struct AudioCard *audioCard = NULL;
    struct PlatformData *platformData = NULL;

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    platformData = PlatformDataFromCard(audioCard);
    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("platformHost is NULL.");
        return HDF_FAILURE;
    }

    handleData->frameCaptureMode.frames = platformData->captureBufInfo.framesPosition;

    return HDF_SUCCESS;
}

int32_t AudioOutputCaptureSetCaptureRoute(
    const struct DevHandle *handle, int cmdId, struct AudioHwCaptureParam *handleData)
{
    if (handle == NULL || handle->object == NULL || handleData == NULL) {
        AUDIO_FUNC_LOGE("handle or handle->object or handleData is null!");
        return HDF_FAILURE;
    }
    AUDIO_FUNC_LOGI("Enter.");

    const char *cardServiceName = NULL;
    struct AudioCard *audioCard = NULL;
    int32_t deviceNum;
    enum AudioPortPin descPins;
    int32_t ret;

    cardServiceName = handleData->captureMode.hwInfo.cardServiceName;
    if (cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("Read request cardServiceName failed!");
        return HDF_FAILURE;
    }

    audioCard = GetCardInstance(cardServiceName);
    if (audioCard == NULL || audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("RenderStart get card instance or rtd failed.");
        return HDF_FAILURE;
    }

    descPins = handleData->captureMode.hwInfo.deviceDescript.pins;
    if (descPins == PIN_IN_USB_HEADSET || descPins == PIN_IN_USB_EXT) {
        AUDIO_FUNC_LOGI("descPins is %d does not require setting up route", descPins);
        return HDF_SUCCESS;
    }

    deviceNum = handleData->captureMode.hwInfo.pathSelect.deviceInfo.deviceNum;
    if (deviceNum < AUDIO_MIN_DEVICENUM) {
        AUDIO_FUNC_LOGE("AUDIO_MIN_ADAPTERNUM Failed!");
        return HDF_FAILURE;
    }

    if (WriteCapturePathSelectControls(handleData, deviceNum) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    ret = AudioCodecUpdateRoute(audioCard->rtd->codec, AUDIO_CAPTURE_STREAM, descPins);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodecUpdateRoute is failed!");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

int32_t AudioInterfaceLibOutputCapture(
    const struct DevHandle *handle, int cmdId, struct AudioHwCaptureParam *handleData)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("handleData is null!");
        return HDF_FAILURE;
    }
    int32_t ret;

    switch (cmdId) {
        case AUDIO_DRV_PCM_IOCTL_HW_PARAMS:
            ret = AudioOutputCaptureHwParams(handle, cmdId, handleData);
            break;
        case AUDIO_DRV_PCM_IOCTL_READ:
            ret = AudioOutputCaptureRead(handle, cmdId, handleData);
            break;
        case AUDIO_DRV_PCM_IOCTRL_START_CAPTURE:
            ret = AudioOutputCaptureStart(handle, cmdId, handleData);
            break;
        case AUDIO_DRV_PCM_IOCTL_PREPARE_CAPTURE:
            ret = AudioOutputCaptureStartPrepare(handle, cmdId, handleData);
            break;
        case AUDIO_DRV_PCM_IOCTRL_CAPTURE_CLOSE:
            ret = AudioOutputCaptureClose(handle, cmdId, handleData);
            break;
        case AUDIO_DRV_PCM_IOCTRL_CAPTURE_OPEN:
            ret = AudioOutputCaptureOpen(handle, cmdId, handleData);
            break;
        case AUDIO_DRV_PCM_IOCTRL_STOP_CAPTURE:
            ret = AudioOutputCaptureStop(handle, cmdId, handleData);
            break;
        case AUDIODRV_CTL_IOCTL_PAUSE_WRITE_CAPTURE:
            ret = AudioCtlCaptureSetPauseStu(handle, cmdId, handleData);
            break;
        case AUDIO_DRV_PCM_IOCTL_MMAP_BUFFER_CAPTURE:
            ret = AudioOutputCaptureReqMmapBuffer(handle, cmdId, handleData);
            break;
        case AUDIO_DRV_PCM_IOCTL_MMAP_POSITION_CAPTURE:
            ret = AudioOutputCaptureGetMmapPosition(handle, cmdId, handleData);
            break;
        default:
            AUDIO_FUNC_LOGE("Output Mode not support!");
            ret = HDF_FAILURE;
            break;
    }
    return ret;
}

int32_t AudioInterfaceLibModeCapture(const struct DevHandle *handle, struct AudioHwCaptureParam *handleData, int cmdId)
{
    if (handleData == NULL) {
        AUDIO_FUNC_LOGE("paras is NULL!");
        return HDF_FAILURE;
    }
    switch (cmdId) {
        case AUDIODRV_CTL_IOCTL_UPDATE_ROUTER:
            return (AudioOutputCaptureSetCaptureRoute(handle, cmdId, handleData));
        case AUDIO_DRV_PCM_IOCTL_HW_PARAMS:
        case AUDIO_DRV_PCM_IOCTL_READ:
        case AUDIO_DRV_PCM_IOCTRL_START_CAPTURE:
        case AUDIO_DRV_PCM_IOCTRL_STOP_CAPTURE:
        case AUDIO_DRV_PCM_IOCTL_PREPARE_CAPTURE:
        case AUDIODRV_CTL_IOCTL_PAUSE_WRITE_CAPTURE:
        case AUDIO_DRV_PCM_IOCTL_MMAP_BUFFER_CAPTURE:
        case AUDIO_DRV_PCM_IOCTL_MMAP_POSITION_CAPTURE:
        case AUDIO_DRV_PCM_IOCTRL_CAPTURE_OPEN:
        case AUDIO_DRV_PCM_IOCTRL_CAPTURE_CLOSE:
            return (AudioInterfaceLibOutputCapture(handle, cmdId, handleData));
        case AUDIODRV_CTL_IOCTL_ELEM_WRITE_CAPTURE:
        case AUDIODRV_CTL_IOCTL_ELEM_READ_CAPTURE:
        case AUDIODRV_CTL_IOCTL_ELEM_LIST_CAPTURE:
        case AUDIODRV_CTL_IOCTL_ELEM_CARD_CAPTURE:
        case AUDIODRV_CTL_IOCTL_ELEM_HDMI_CAPTURE:
        case AUDIODRV_CTL_IOCTL_MUTE_WRITE_CAPTURE:
        case AUDIODRV_CTL_IOCTL_MUTE_READ_CAPTURE:
        case AUDIODRV_CTL_IOCTL_GAIN_WRITE_CAPTURE:
        case AUDIODRV_CTL_IOCTL_GAIN_READ_CAPTURE:
        case AUDIODRV_CTL_IOCTL_SCENESELECT_CAPTURE:
        case AUDIODRV_CTL_IOCTL_GAINTHRESHOLD_CAPTURE:
        case AUDIODRV_CTL_IOCTL_VOL_THRESHOLD_CAPTURE:
            return (AudioInterfaceLibCtlCapture(handle, cmdId, handleData));
        default:
            AUDIO_FUNC_LOGE("Mode Error!");
            break;
    }
    return HDF_ERR_NOT_SUPPORT;
}
