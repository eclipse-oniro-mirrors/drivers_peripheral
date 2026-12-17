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

#include "audio_common.h"
#include "audio_host.h"
#include "audio_parse.h"
#include "audio_uhdf_log.h"
#include "hdf_base.h"
#include "hdf_device_desc.h"
#include "hdf_device_object.h"
#include "hdf_io_service_if.h"
#include "hdf_sbuf.h"
#include "hdf_service_status.h"
#include "osal_mem.h"
#include "securec.h"
#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>

/* local teardown: AudioReleaseCardInstance lives in audio_uadm_core whose
 * symbols are hidden by hdi.versionscript, so keep an equivalent here. */
void AudioReleaseCardInstance(struct AudioCard *audioCard)
{
    if (audioCard == NULL) {
        return;
    }
    AudioReleaseDaiLink(audioCard);
    AudioMemFree((void **)&audioCard->rtd);
    DListRemove(&audioCard->list);
    AudioMemFree((void **)&audioCard);
}



#define HDF_LOG_TAG HDF_AUDIO_UADM

#define SAMPLE_SERVICE_NAME      "hdf_audio_detect_service"
#define MAX_DEVICE_NAME_LEN      64
#define MAX_USB_CARD_NUM         10
#define MAX_DEVICE_FORMATE_COUNT 20

#define AUDIO_USB_PCM_FMTBIT_S8       (1 << 0)
#define AUDIO_USB_PCM_FMTBIT_U8       (1 << 1)
#define AUDIO_USB_PCM_FMTBIT_S16_LE   (1 << 2)
#define AUDIO_USB_PCM_FMTBIT_S16_BE   (1 << 3)
#define AUDIO_USB_PCM_FMTBIT_S24_LE   (1 << 4)
#define AUDIO_USB_PCM_FMTBIT_S32_LE   (1 << 10)
#define AUDIO_USB_PCM_FMTBIT_FLOAT_LE (1 << 14)
#define AUDIO_USB_PCM_FMTBIT_MU_LAW   (1 << 20)
#define AUDIO_USB_PCM_FMTBIT_A_LAW    (1 << 21)
#define AUDIO_USB_PCM_FMTBIT_SPECIAL  (1ULL << 31)
#define AUDIO_USB_PCM_FMTBIT_S24_3LE  (1ULL << 32)
#define AUDIO_USB_PCM_FMTBIT_S24_3BE  (1ULL << 33)

struct AudioCardInfo {
    const char *cardName;
    const char *dmaName;
    const char *daiName;
    const char *codecName;
};

struct AudioDeviceEvent {
    enum AudioEventType eventType;
    enum AudioDeviceType deviceType;
    struct AudioCardInfo *audioCardInfo;
    struct AudioDeviceDescription *deviceDescription;
};

int32_t HdiServiceDispatch(struct HdfDeviceIoClient *client, int cmdId, struct HdfSBuf *data, struct HdfSBuf *reply)
{
    AUDIO_FUNC_LOGD("cmdId = %{public}d", cmdId);

    if (client == NULL) {
        AUDIO_FUNC_LOGE("ControlDispatch: input para is NULL.");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

static int32_t HdfAudioCardDetectBind(struct HdfDeviceObject *deviceObject)
{
    AUDIO_FUNC_LOGI("enter!");
    if (deviceObject == NULL) {
        AUDIO_FUNC_LOGE("deviceObject is null!");
        return HDF_FAILURE;
    }
    static struct IDeviceIoService hdiUsbService = {
        .Dispatch = HdiServiceDispatch,
        .Open = NULL,
        .Release = NULL,
    };

    deviceObject->service = &hdiUsbService;
    AUDIO_FUNC_LOGI("end.");

    return HDF_SUCCESS;
}

int32_t ExtractLastNumber(const char *str, uint32_t *number)
{
    int32_t len;
    int32_t end;
    int32_t start;
    int32_t numLength;
    char *numStr = NULL;

    if (str == NULL || number == NULL) {
        AUDIO_FUNC_LOGE("input param is null!");
        return HDF_FAILURE;
    }

    len = strlen(str);
    if (len == 0) {
        AUDIO_FUNC_LOGE("strlen return 0!");
        return HDF_FAILURE;
    }

    end = len - 1;
    while (end >= 0 && isdigit(str[end])) {
        end--;
    }

    if (end == len - 1) {
        AUDIO_FUNC_LOGE("No numbers included!");
        return HDF_FAILURE;
    }

    start = end + 1;
    numLength = len - start;
    if (numLength <= 0) {
        AUDIO_FUNC_LOGE("numLength is failed!");
        return HDF_FAILURE;
    }
    numStr = (char *)OsalMemCalloc(numLength + 1);
    if (numStr == NULL) {
        AUDIO_FUNC_LOGE("OsalMemCalloc failed");
        return HDF_FAILURE;
    }

    if (memcpy_s(numStr, numLength, str + start, numLength) != EOK) {
        AUDIO_FUNC_LOGE("memcpy_s failed");
        return HDF_FAILURE;
    }

    numStr[numLength] = '\0';
    *number = atoi(numStr);
    OsalMemFree(numStr);

    return HDF_SUCCESS;
}

int32_t AudioUsbSampFmtToSampleFmt(uint32_t sampFmt)
{
    switch (sampFmt) {
        case AUDIO_USB_PCM_FMTBIT_U8:
            return AUDIO_SAMPLE_FORMAT_U8;

        case AUDIO_USB_PCM_FMTBIT_S16_LE:
            return AUDIO_SAMPLE_FORMAT_S16;

        case AUDIO_USB_PCM_FMTBIT_S24_LE:
            return AUDIO_SAMPLE_FORMAT_S24;

        case AUDIO_USB_PCM_FMTBIT_S32_LE:
            return AUDIO_SAMPLE_FORMAT_S32;

        default:
            return AUDIO_SAMPLE_FORMAT_S16;
    }
}

static int32_t HdfReadDevFormat(struct HdfSBuf *data, struct AudioDevFormat *devFormat)
{
    uint32_t usbPcmFmt;
    if (data == NULL || devFormat == NULL) {
        AUDIO_FUNC_LOGE("input param is null!");
        return HDF_FAILURE;
    }

    if (!HdfSbufReadUint32(data, &usbPcmFmt)) {
        AUDIO_FUNC_LOGE("read deviceType failed!");
        return HDF_FAILURE;
    }
    devFormat->devPcmFormat = AudioUsbSampFmtToSampleFmt(usbPcmFmt);

    if (!HdfSbufReadUint32(data, &devFormat->devChannls)) {
        AUDIO_FUNC_LOGE("read deviceType failed!");
        return HDF_FAILURE;
    }
    if (!HdfSbufReadUint32(data, &devFormat->devRateCount)) {
        AUDIO_FUNC_LOGE("read deviceType failed!");
        return HDF_FAILURE;
    }
    if (devFormat->devRateCount > MAX_RATE_COUNT) {
        AUDIO_FUNC_LOGE("devRateCount %{public}u exceeds max %{public}d!", devFormat->devRateCount, MAX_RATE_COUNT);
        return HDF_FAILURE;
    }
    for (uint32_t i = 0; i < devFormat->devRateCount; i++) {
        if (!HdfSbufReadUint32(data, &devFormat->devRate[i])) {
            AUDIO_FUNC_LOGE("read deviceType failed!");
            return HDF_FAILURE;
        }
    }

    return HDF_SUCCESS;
}

static int32_t HdfReadCardDescription(struct HdfSBuf *data, struct AudioDeviceDescription *deviceDescription)
{
    uint32_t supportRender;
    uint32_t supportCapture;
    int32_t ret;

    if (data == NULL || deviceDescription == NULL || deviceDescription->renderDevFormat == NULL ||
        deviceDescription->captureDevFormat == NULL) {
        AUDIO_FUNC_LOGE("input param is null!");
        return HDF_FAILURE;
    }

    if (!HdfSbufReadUint32(data, &supportRender)) {
        AUDIO_FUNC_LOGE("read deviceType failed!");
        return HDF_FAILURE;
    }
    deviceDescription->supportRender = supportRender;
    if (!HdfSbufReadUint32(data, &supportCapture)) {
        AUDIO_FUNC_LOGE("read deviceType failed!");
        return HDF_FAILURE;
    }
    deviceDescription->supportCapture = supportCapture;

    if (!HdfSbufReadUint32(data, &deviceDescription->renderFormatCount)) {
        AUDIO_FUNC_LOGE("read deviceType failed!");
        return HDF_FAILURE;
    }
    if (!HdfSbufReadUint32(data, &deviceDescription->captureFormatCount)) {
        AUDIO_FUNC_LOGE("read deviceType failed!");
        return HDF_FAILURE;
    }
    if (deviceDescription->renderFormatCount > MAX_FORMAT_COUNT ||
        deviceDescription->captureFormatCount > MAX_FORMAT_COUNT) {
        AUDIO_FUNC_LOGE("format count exceeds max %{public}d!", MAX_FORMAT_COUNT);
        return HDF_FAILURE;
    }

    if (deviceDescription->supportRender) {
        for (uint32_t i = 0; i < deviceDescription->renderFormatCount; i++) {
            ret = HdfReadDevFormat(data, &deviceDescription->renderDevFormat[i]);
            if (ret != HDF_SUCCESS) {
                AUDIO_FUNC_LOGE("HdfReadDevFormat failed!");
                return HDF_FAILURE;
            }
        }
    }

    if (deviceDescription->supportCapture) {
        for (uint32_t i = 0; i < deviceDescription->captureFormatCount; i++) {
            ret = HdfReadDevFormat(data, &deviceDescription->captureDevFormat[i]);
            if (ret != HDF_SUCCESS) {
                AUDIO_FUNC_LOGE("HdfReadDevFormat failed!");
                return HDF_FAILURE;
            }
        }
    }
    return HDF_SUCCESS;
}

static int32_t HdfReadDevEvent(struct HdfSBuf *data, struct AudioDeviceEvent *deviceEvent)
{
    if (data == NULL || deviceEvent == NULL || deviceEvent->audioCardInfo == NULL) {
        AUDIO_FUNC_LOGE("input param is null!");
        return HDF_FAILURE;
    }

    if (!HdfSbufReadUint32(data, &deviceEvent->eventType)) {
        AUDIO_FUNC_LOGE("read eventType failed!");
        return HDF_FAILURE;
    }
    if (!HdfSbufReadUint32(data, &deviceEvent->deviceType)) {
        AUDIO_FUNC_LOGE("read deviceType failed!");
        return HDF_FAILURE;
    }

    deviceEvent->audioCardInfo->cardName = HdfSbufReadString(data);
    if (deviceEvent->audioCardInfo->cardName == NULL) {
        AUDIO_FUNC_LOGE("fail to read cardName in event data");
        return HDF_FAILURE;
    }
    deviceEvent->audioCardInfo->dmaName = HdfSbufReadString(data);
    if (deviceEvent->audioCardInfo->dmaName == NULL) {
        AUDIO_FUNC_LOGE("fail to read dmaName in event data");
        return HDF_FAILURE;
    }
    deviceEvent->audioCardInfo->daiName = HdfSbufReadString(data);
    if (deviceEvent->audioCardInfo->daiName == NULL) {
        AUDIO_FUNC_LOGE("fail to read daiName in event data");
        return HDF_FAILURE;
    }
    deviceEvent->audioCardInfo->codecName = HdfSbufReadString(data);
    if (deviceEvent->audioCardInfo->codecName == NULL) {
        AUDIO_FUNC_LOGE("fail to read codecName in event data");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

static void FreeDeviceDescription(struct AudioDeviceDescription *deviceDescription);

static int32_t AudioCardDevLoad(
    struct AudioCardInfo audioCardInfo, struct AudioDeviceDescription *deviceDes, enum AudioDeviceType deviceType)
{
    struct AudioCard *audioCard = NULL;
    struct AudioConfigInfo configData = { 0 };
    uint32_t number;
    int32_t ret;

    audioCard = GetCardInstanceFromCodec(audioCardInfo.codecName);
    if (audioCard != NULL) {
        /* The card is already present, this description would never be owned by the list */
        FreeDeviceDescription(deviceDes);
        AUDIO_FUNC_LOGI("card already exists.");
        return HDF_SUCCESS;
    }
    ret = ExtractLastNumber(audioCardInfo.dmaName, &number);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("ExtractLastNumber failed");
        FreeDeviceDescription(deviceDes);
        return HDF_FAILURE;
    }
    AUDIO_FUNC_LOGD("number = %{public}d", number);

    if (deviceType == AUDIO_USB_HEADSET) {
        sprintf_s(configData.cardServiceName, AUDIO_NAME_LENTH, "hdf_audio_codec_usb_dev%d", number);
        strcpy_s(configData.adapterName, AUDIO_NAME_LENTH, "usb");
    } else if (deviceType == AUDIO_HDMI_DEVICE) {
        sprintf_s(configData.cardServiceName, AUDIO_NAME_LENTH, "hdf_audio_codec_hdmi_dev%d", number);
        strcpy_s(configData.adapterName, AUDIO_NAME_LENTH, "hdmi");
    } else {
        AUDIO_FUNC_LOGE("deviceType is invalid");
        FreeDeviceDescription(deviceDes);
        return HDF_FAILURE;
    }
    if (strcpy_s(configData.codecName, AUDIO_NAME_LENTH, audioCardInfo.codecName) != EOK ||
        strcpy_s(configData.cpuDaiName, AUDIO_NAME_LENTH, audioCardInfo.daiName) != EOK ||
        strcpy_s(configData.platformName, AUDIO_NAME_LENTH, audioCardInfo.dmaName) != EOK) {
        AUDIO_FUNC_LOGE("copy card names failed");
        FreeDeviceDescription(deviceDes);
        return HDF_FAILURE;
    }
    ret = AudioCardsInitByConfigData(&configData);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCardsInitByConfigData failed");
        FreeDeviceDescription(deviceDes);
        return HDF_FAILURE;
    }

    audioCard = GetCardInstanceFromCodec(audioCardInfo.codecName);
    if (audioCard == NULL) {
        AUDIO_FUNC_LOGI("GetCardInstanceFromCodec failed.");
        return HDF_FAILURE;
    }

    audioCard->deviceDesc = deviceDes;
    return HDF_SUCCESS;
}

static int32_t LoadDeviceDescription(struct HdfSBuf *data, struct AudioDeviceDescription *deviceDescription)
{
    int ret;

    if (data == NULL || deviceDescription == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    deviceDescription->renderDevFormat = OsalMemCalloc(sizeof(struct AudioDevFormat) * MAX_FORMAT_COUNT);
    if (deviceDescription->renderDevFormat == NULL) {
        AUDIO_FUNC_LOGE("OsalMemCalloc failed");
        return HDF_FAILURE;
    }
    deviceDescription->captureDevFormat = OsalMemCalloc(sizeof(struct AudioDevFormat) * MAX_FORMAT_COUNT);
    if (deviceDescription->captureDevFormat == NULL) {
        AudioMemFree((void **)&deviceDescription->renderDevFormat);
        AUDIO_FUNC_LOGE("OsalMemCalloc failed");
        return HDF_FAILURE;
    }

    ret = HdfReadCardDescription(data, deviceDescription);
    if (ret != HDF_SUCCESS) {
        AudioMemFree((void **)&deviceDescription->renderDevFormat);
        AudioMemFree((void **)&deviceDescription->captureDevFormat);
        AUDIO_FUNC_LOGE("HdfReadCardDescription failed");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

static int32_t HandleAudioDeviceAdd(struct AudioCardInfo *audioCardInfo,
    struct AudioDeviceDescription *deviceDescription, uint32_t deviceType)
{
    int32_t ret;

    ret = AudioCardDevLoad(*audioCardInfo, deviceDescription, deviceType);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCardDevLoad failed");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static int32_t HandleAudioDeviceRemove(struct AudioCardInfo *audioCardInfo)
{
    struct AudioCard *audioCard = NULL;

    audioCard = GetCardInstanceFromCodec(audioCardInfo->codecName);
    if (audioCard == NULL) {
        AUDIO_FUNC_LOGE("audioCard is null");
        return HDF_FAILURE;
    }

    /* Full teardown: dai link, SAPM components/controls, mutex, device description and the list node itself */
    AudioReleaseCardInstance(audioCard);
    AUDIO_FUNC_LOGI("card %{public}s removed.", audioCardInfo->codecName);
    return HDF_SUCCESS;
}

static void FreeDeviceDescription(struct AudioDeviceDescription *deviceDescription)
{
    if (deviceDescription == NULL) {
        return;
    }
    AudioMemFree((void **)&deviceDescription->renderDevFormat);
    AudioMemFree((void **)&deviceDescription->captureDevFormat);
    OsalMemFree(deviceDescription);
}

static int OnDevEventReceived(void *priv, uint32_t id, struct HdfSBuf *data)
{
    int32_t ret;
    struct AudioDeviceEvent deviceEvent;
    struct AudioCardInfo audioCardInfo;
    struct AudioDeviceDescription *deviceDescription = NULL;

    AUDIO_FUNC_LOGI("enter.");

    if (data == NULL) {
        AUDIO_FUNC_LOGE("input param is null!");
        return HDF_FAILURE;
    }

    deviceEvent.audioCardInfo = &audioCardInfo;
    ret = HdfReadDevEvent(data, &deviceEvent);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("HdfReadDevEvent failed");
        return HDF_FAILURE;
    }

    if (deviceEvent.eventType == AUDIO_DEVICE_ADD) {
        deviceDescription = OsalMemCalloc(sizeof(struct AudioDeviceDescription));
        if (deviceDescription == NULL) {
            AUDIO_FUNC_LOGE("OsalMemCalloc failed");
            return HDF_FAILURE;
        }

        ret = LoadDeviceDescription(data, deviceDescription);
        if (ret != HDF_SUCCESS) {
            FreeDeviceDescription(deviceDescription);
            AUDIO_FUNC_LOGE("LoadDeviceDescription failed");
            return HDF_FAILURE;
        }

        ret = HandleAudioDeviceAdd(&audioCardInfo, deviceDescription, deviceEvent.deviceType);
        if (ret != HDF_SUCCESS) {
            FreeDeviceDescription(deviceDescription);
            return HDF_FAILURE;
        }
        deviceDescription = NULL;
    } else if (deviceEvent.eventType == AUDIO_DEVICE_REMOVE) {
        ret = HandleAudioDeviceRemove(&audioCardInfo);
        if (ret != HDF_SUCCESS) {
            return HDF_FAILURE;
        }
    } else {
        AUDIO_FUNC_LOGE("eventType is invalid");
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI("Success.");
    return HDF_SUCCESS;
}

static int32_t HdfAudioCardDetectInit(struct HdfDeviceObject *device)
{
    AUDIO_FUNC_LOGI("enter.");
    if (device == NULL) {
        AUDIO_FUNC_LOGE("device is null!");
        return HDF_ERR_INVALID_PARAM;
    }
    struct HdfIoService *serv = HdfIoServiceBind(SAMPLE_SERVICE_NAME);
    if (serv == NULL) {
        AUDIO_FUNC_LOGE("fail to get service %{public}s", SAMPLE_SERVICE_NAME);
        return HDF_FAILURE;
    }

    static struct HdfDevEventlistener listener = {.callBack = OnDevEventReceived, .priv = "Service0"};

    if (HdfDeviceRegisterEventListener(serv, &listener) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to register event listener");
        return HDF_FAILURE;
    }

    if (!HdfDeviceSetClass(device, DEVICE_CLASS_AUDIO)) {
        AUDIO_FUNC_LOGE("set audio class failed!");
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI("end.");
    return HDF_SUCCESS;
}

static void HdfAudioCardDetectRelease(struct HdfDeviceObject *device)
{
    AUDIO_FUNC_LOGI("enter.");
    if (device == NULL) {
        AUDIO_FUNC_LOGE("device is null!");
        return;
    }

    device->service = NULL;
    AUDIO_FUNC_LOGI("end.");
    return;
}

struct HdfDriverEntry g_audioCardDetectEntry = {
    .moduleVersion = 1,
    .moduleName = "audio_card_detect_server",
    .Bind = HdfAudioCardDetectBind,
    .Init = HdfAudioCardDetectInit,
    .Release = HdfAudioCardDetectRelease,
};

HDF_INIT(g_audioCardDetectEntry);
