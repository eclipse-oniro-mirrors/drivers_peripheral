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
#include "audio_sapm.h"
#include "audio_uhdf_log.h"

#define HDF_LOG_TAG HDF_AUDIO_UADM

#define CHANNEL_MAX_NUM           2
#define CHANNEL_MIN_NUM           1
#define AUDIO_DAI_LINK_COMPLETE   1
#define AUDIO_DAI_LINK_UNCOMPLETE 0

typedef enum {
    AUDIO_CTL_ELEM_TYPE_NONE = 0, /**< Invalid type */
    AUDIO_CTL_ELEM_TYPE_BOOLEAN,
    AUDIO_CTL_ELEM_TYPE_INTEGER,
    AUDIO_CTL_ELEM_TYPE_ENUMERATED,
    AUDIO_CTL_ELEM_TYPE_BYTES,
    AUDIO_CTL_ELEM_TYPE_LAST = AUDIO_CTL_ELEM_TYPE_BYTES
} AudioCtlElemValueType;

/* Recycle the request and reply SBufs of one service call; either of them may be NULL */
void AudioFreeHdfSBufs(struct HdfSBuf *sBuf, struct HdfSBuf *reply)
{
    if (sBuf != NULL) {
        HdfSbufRecycle(sBuf);
        sBuf = NULL;
    }

    if (reply != NULL) {
        HdfSbufRecycle(reply);
        reply = NULL;
    }
}

/* Obtain the request and reply SBufs of one service call; on failure nothing is left allocated */
bool AudioSbufObtainPair(struct HdfSBuf **data, struct HdfSBuf **reply)
{
    if (data == NULL || reply == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return false;
    }

    *data = HdfSbufObtainDefaultSize();
    if (*data == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain data sbuf");
        return false;
    }

    *reply = HdfSbufObtainDefaultSize();
    if (*reply == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain reply sbuf");
        AudioFreeHdfSBufs(*data, NULL);
        *data = NULL;
        return false;
    }
    return true;
}

void AudioMemFree(void **ppMem)
{
    if ((ppMem != NULL) && ((*ppMem) != NULL)) {
        OsalMemFree(*ppMem);
        *ppMem = NULL;
    }
    return;
}

int32_t AudioServiceDispatch(void *obj, int cmdId, struct HdfSBuf *sBuf, struct HdfSBuf *reply)
{
    struct HdfIoService *service = obj;

    if (service == NULL || service->dispatcher == NULL || service->dispatcher->Dispatch == NULL) {
        AUDIO_FUNC_LOGE("param is null!");
        return HDF_FAILURE;
    }

    return service->dispatcher->Dispatch(&(service->object), cmdId, sBuf, reply);
}

int32_t AudioBindDaiLink(struct AudioCard *audioCard, const struct AudioConfigData *configData)
{
    if (audioCard == NULL) {
        AUDIO_FUNC_LOGE("Input params check error: audioCard is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }
    if (configData == NULL) {
        AUDIO_FUNC_LOGE("Input params check error: configData is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }

    audioCard->rtd = (struct AudioRuntimeDevices *)OsalMemCalloc(sizeof(struct AudioRuntimeDevices));
    if (audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("Malloc audioCard->rtd fail!");
        return HDF_ERR_MALLOC_FAIL;
    }

    audioCard->rtd->complete = AUDIO_DAI_LINK_COMPLETE;
    AUDIO_FUNC_LOGD("All devices register complete!");

    return HDF_SUCCESS;
}

int32_t AudioDaiReadReg(const struct DaiDevice *dai, uint32_t reg, uint32_t *val)
{
    int32_t ret;

    if (dai == NULL || dai->devData == NULL || dai->devData->ops == NULL || dai->devData->ops->Read == NULL ||
        val == NULL) {
        AUDIO_FUNC_LOGE("Input param is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }

    ret = dai->devData->ops->Read(dai->devData, reg, val);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("dai device read fail.");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

int32_t AudioDaiWriteReg(const struct DaiDevice *dai, uint32_t reg, uint32_t val)
{
    int32_t ret;
    if (dai == NULL || dai->devData == NULL || dai->devData->ops == NULL || dai->devData->ops->Write == NULL) {
        AUDIO_FUNC_LOGE("Input param codec is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }

    ret = dai->devData->ops->Write(dai->devData, reg, val);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("dai device write fail.");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

int32_t AudioCodecReadReg(const struct CodecDevice *codec, uint32_t reg, uint32_t *val)
{
    int32_t ret;

    if (codec == NULL || codec->devData == NULL || codec->devData->ops == NULL || codec->devData->ops->Read == NULL ||
        val == NULL) {
        AUDIO_FUNC_LOGE("Input param is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }

    ret = codec->devData->ops->Read(codec->devData, reg, val);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Codec device read fail.");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

int32_t AudioCodecWriteReg(const struct CodecDevice *codec, uint32_t reg, uint32_t val)
{
    int32_t ret;

    if (codec == NULL || codec->devData == NULL || codec->devData->ops == NULL || codec->devData->ops->Write == NULL) {
        AUDIO_FUNC_LOGE("Input param codec is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }

    ret = codec->devData->ops->Write(codec->devData, reg, val);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Codec device write fail.");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

int32_t AudioUpdateCodecRegBits(
    struct CodecDevice *codec, uint32_t reg, const uint32_t mask, const uint32_t shift, uint32_t value)
{
    int32_t ret;
    uint32_t curValue = 0;
    uint32_t controlMask;
    uint32_t tempVal;
    if (codec == NULL || codec->devData == NULL) {
        AUDIO_FUNC_LOGE("Invalid input param.");
        return HDF_ERR_INVALID_OBJECT;
    }

    value = value << shift;
    controlMask = mask << shift;

    OsalMutexLock(&codec->devData->mutex);
    ret = AudioCodecReadReg(codec, reg, &curValue);
    if (ret != HDF_SUCCESS) {
        OsalMutexUnlock(&codec->devData->mutex);
        AUDIO_FUNC_LOGE("Read reg fail ret=%d.", ret);
        return HDF_FAILURE;
    }

    tempVal = curValue & controlMask;
    if (tempVal == value) {
        OsalMutexUnlock(&codec->devData->mutex);
        AUDIO_FUNC_LOGD("Success.");
        return HDF_SUCCESS;
    }
    curValue = (curValue & ~controlMask) | (value & controlMask);
    ret = AudioCodecWriteReg(codec, reg, curValue);
    if (ret != HDF_SUCCESS) {
        OsalMutexUnlock(&codec->devData->mutex);
        AUDIO_FUNC_LOGE("Write reg fail ret=%d", ret);
        return HDF_FAILURE;
    }
    OsalMutexUnlock(&codec->devData->mutex);

    AUDIO_FUNC_LOGD("Success.");
    return HDF_SUCCESS;
}

int32_t AudioUpdateDaiRegBits(
    const struct DaiDevice *dai, uint32_t reg, const uint32_t mask, const uint32_t shift, uint32_t value)
{
    int32_t ret;
    uint32_t curValue = 0;
    uint32_t mixerControlMask;
    uint32_t tempVal;
    struct DaiData *data = NULL;

    if (dai == NULL || dai->devData == NULL) {
        AUDIO_FUNC_LOGE("Invalid input param.");
        return HDF_ERR_INVALID_OBJECT;
    }
    data = dai->devData;
    value = value << shift;
    mixerControlMask = mask << shift;

    OsalMutexLock(&data->mutex);
    ret = AudioDaiReadReg(dai, reg, &curValue);
    if (ret != HDF_SUCCESS) {
        OsalMutexUnlock(&data->mutex);
        AUDIO_FUNC_LOGE("Read reg fail ret=%d.", ret);
        return HDF_FAILURE;
    }

    tempVal = curValue & mixerControlMask;
    if (tempVal == value) {
        OsalMutexUnlock(&data->mutex);
        AUDIO_FUNC_LOGD("Success.");
        return HDF_SUCCESS;
    }
    curValue = (curValue & ~mixerControlMask) | (value & mixerControlMask);
    ret = AudioDaiWriteReg(dai, reg, curValue);
    if (ret != HDF_SUCCESS) {
        OsalMutexUnlock(&data->mutex);
        AUDIO_FUNC_LOGE("Write reg fail ret=%d", ret);
        return HDF_FAILURE;
    }
    OsalMutexUnlock(&data->mutex);

    AUDIO_FUNC_LOGD("Success.");
    return HDF_SUCCESS;
}

int32_t AudioCodecRegUpdate(struct CodecDevice *codec, struct AudioMixerControl *mixerCtrl)
{
    uint32_t mixerValue;
    if (codec == NULL || mixerCtrl == NULL) {
        AUDIO_FUNC_LOGE("AudioKcontrolGetCodec is fail.");
        return HDF_ERR_INVALID_OBJECT;
    }

    mixerValue = mixerCtrl->value;
    if (mixerValue < mixerCtrl->min || mixerValue > mixerCtrl->max) {
        AUDIO_FUNC_LOGE("Audio codec invalid value=%u", mixerValue);
        return HDF_ERR_INVALID_OBJECT;
    }

    if (mixerCtrl->invert) {
        mixerValue = mixerCtrl->max - mixerCtrl->value + mixerCtrl->min;
    }
    if (AudioUpdateCodecRegBits(codec, mixerCtrl->reg, mixerCtrl->mask, mixerCtrl->shift, mixerValue) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Audio codec stereo update reg bits fail.");
        return HDF_FAILURE;
    }

    if (mixerCtrl->reg != mixerCtrl->rreg || mixerCtrl->shift != mixerCtrl->rshift) {
        if (AudioUpdateCodecRegBits(codec, mixerCtrl->rreg, mixerCtrl->mask, mixerCtrl->rshift, mixerValue) !=
            HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("Audio codec stereo update reg bits fail.");
            return HDF_FAILURE;
        }
    }

    return HDF_SUCCESS;
}

int32_t AudioCodecMuxRegUpdate(struct CodecDevice *codec, struct AudioEnumKcontrol *enumCtrl, const uint32_t *value)
{
    uint32_t val[2];
    int32_t ret;

    if (codec == NULL || enumCtrl == NULL || value == NULL) {
        AUDIO_FUNC_LOGE("input para is null.");
        return HDF_ERR_INVALID_OBJECT;
    }

    if (enumCtrl->values != NULL) {
        val[0] = enumCtrl->values[value[0]];
        val[1] = enumCtrl->values[value[1]];
    } else {
        val[0] = value[0];
        val[1] = value[1];
    }

    if (val[0] > enumCtrl->max) {
        AUDIO_FUNC_LOGE("Audio invalid value=%u", val[0]);
        return HDF_ERR_INVALID_OBJECT;
    }
    ret = AudioUpdateCodecRegBits(codec, enumCtrl->reg, enumCtrl->mask, enumCtrl->shiftLeft, val[0]);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("update left reg bits fail!");
        return ret;
    }

    if (enumCtrl->reg != enumCtrl->reg2 || enumCtrl->shiftLeft != enumCtrl->shiftRight) {
        if (val[1] > enumCtrl->max) {
            AUDIO_FUNC_LOGE("Audio invalid value=%u", val[1]);
            return HDF_ERR_INVALID_OBJECT;
        }
        ret = AudioUpdateCodecRegBits(codec, enumCtrl->reg2, enumCtrl->mask, enumCtrl->shiftRight, val[1]);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("update right reg bits fail!");
            return ret;
        }
    }
    return HDF_SUCCESS;
}

int32_t AudioDaiRegUpdate(const struct DaiDevice *dai, struct AudioMixerControl *mixerCtrl)
{
    uint32_t value;

    if (dai == NULL || mixerCtrl == NULL) {
        AUDIO_FUNC_LOGE("AudioKcontrolGetCodec is fail.");
        return HDF_ERR_INVALID_OBJECT;
    }

    value = mixerCtrl->value;
    if (value < mixerCtrl->min || value > mixerCtrl->max) {
        AUDIO_FUNC_LOGE("Audio dai invalid value=%u", value);
        return HDF_ERR_INVALID_OBJECT;
    }

    if (mixerCtrl->invert) {
        value = mixerCtrl->max - mixerCtrl->value;
    }

    if (AudioUpdateDaiRegBits(dai, mixerCtrl->reg, mixerCtrl->mask, mixerCtrl->shift, value) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Audio codec stereo update reg bits fail.");
        return HDF_FAILURE;
    }

    if (mixerCtrl->reg != mixerCtrl->rreg || mixerCtrl->shift != mixerCtrl->rshift) {
        if (AudioUpdateDaiRegBits(dai, mixerCtrl->rreg, mixerCtrl->mask, mixerCtrl->rshift, value) != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("Audio codec stereo update reg bits fail.");
            return HDF_FAILURE;
        }
    }

    return HDF_SUCCESS;
}

struct CodecDevice *AudioKcontrolGetCodec(const struct AudioKcontrol *kcontrol)
{
    struct AudioCard *audioCard = NULL;
    if (kcontrol == NULL || kcontrol->pri == NULL) {
        AUDIO_FUNC_LOGE("Get Codec input param kcontrol is NULL.");
        return NULL;
    }

    audioCard = (struct AudioCard *)((volatile uintptr_t)(kcontrol->pri));
    if (audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("Get audio card or rtd fail.");
        return NULL;
    }

    return audioCard->rtd->codec;
}

struct DaiDevice *AudioKcontrolGetCpuDai(const struct AudioKcontrol *kcontrol)
{
    struct AudioCard *audioCard = NULL;
    if (kcontrol == NULL || kcontrol->pri == NULL) {
        AUDIO_FUNC_LOGE("Get CpuDai input param kcontrol is NULL.");
        return NULL;
    }

    audioCard = (struct AudioCard *)((volatile uintptr_t)(kcontrol->pri));
    if (audioCard->rtd == NULL) {
        AUDIO_FUNC_LOGE("Get audio card or rtd fail.");
        return NULL;
    }

    return audioCard->rtd->cpuDai;
}

struct AudioKcontrol *AudioAddControl(const struct AudioCard *audioCard, const struct AudioKcontrol *ctrl)
{
    struct AudioKcontrol *control = NULL;

    if ((audioCard == NULL) || (ctrl == NULL)) {
        AUDIO_FUNC_LOGE("Input params check error");
        return NULL;
    }

    control = (struct AudioKcontrol *)OsalMemCalloc(sizeof(*control));
    if (control == NULL) {
        AUDIO_FUNC_LOGE("Malloc control fail!");
        return NULL;
    }
    DListHeadInit(&control->list);
    control->name = strdup(ctrl->name);
    control->iface = ctrl->iface;
    control->Info = ctrl->Info;
    control->Get = ctrl->Get;
    control->Set = ctrl->Set;
    control->pri = (void *)audioCard;
    control->privateValue = ctrl->privateValue;

    return control;
}

int32_t AudioAddControls(struct AudioCard *audioCard, const struct AudioKcontrol *controls, int32_t controlMaxNum)
{
    struct AudioKcontrol *control = NULL;
    int32_t i;
    AUDIO_FUNC_LOGD("Entry.");

    if (audioCard == NULL) {
        AUDIO_FUNC_LOGE("Input params check error: audioCard is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }
    if (controls == NULL) {
        AUDIO_FUNC_LOGE("Input params check error: controls is NULL.");
        return HDF_FAILURE;
    }
    if (controlMaxNum <= 0) {
        AUDIO_FUNC_LOGE("Input params check error: controlMaxNum=%d.", controlMaxNum);
        return HDF_FAILURE;
    }

    for (i = 0; i < controlMaxNum; i++) {
        control = AudioAddControl(audioCard, &controls[i]);
        if (control == NULL) {
            AUDIO_FUNC_LOGE("Add control fail!");
            return HDF_FAILURE;
        }
        DListInsertHead(&control->list, &audioCard->controls);
    }
    AUDIO_FUNC_LOGD("Success.");
    return HDF_SUCCESS;
}

int32_t AudioInfoCtrlOps(const struct AudioKcontrol *kcontrol, struct AudioCtrlElemInfo *elemInfo)
{
    struct AudioMixerControl *mixerCtrl = NULL;

    if (kcontrol == NULL || kcontrol->privateValue <= 0 || elemInfo == NULL) {
        AUDIO_FUNC_LOGE("Input param kcontrol is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }

    mixerCtrl = (struct AudioMixerControl *)((volatile uintptr_t)(kcontrol->privateValue));
    if (mixerCtrl->reg != mixerCtrl->rreg || mixerCtrl->shift != mixerCtrl->rshift) {
        /* stereo */
        elemInfo->count = CHANNEL_MAX_NUM;
    } else {
        elemInfo->count = CHANNEL_MIN_NUM;
    }
    elemInfo->type = AUDIO_CTL_ELEM_TYPE_INTEGER;
    elemInfo->min = mixerCtrl->min;
    elemInfo->max = mixerCtrl->max;

    return HDF_SUCCESS;
}

int32_t AudioInfoEnumCtrlOps(const struct AudioKcontrol *kcontrol, struct AudioCtrlElemInfo *elemInfo)
{
    struct AudioEnumKcontrol *enumCtrl = NULL;

    if (kcontrol == NULL || kcontrol->privateValue <= 0 || elemInfo == NULL) {
        AUDIO_FUNC_LOGE("Input param kcontrol is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }

    enumCtrl = (struct AudioEnumKcontrol *)((volatile uintptr_t)(kcontrol->privateValue));
    if (enumCtrl->reg != enumCtrl->reg2 || enumCtrl->shiftLeft != enumCtrl->shiftRight) {
        /* stereo */
        elemInfo->count = CHANNEL_MAX_NUM;
    } else {
        elemInfo->count = CHANNEL_MIN_NUM;
    }
    elemInfo->type = AUDIO_CTL_ELEM_TYPE_ENUMERATED;
    elemInfo->min = 0;
    elemInfo->max = enumCtrl->max;

    return HDF_SUCCESS;
}

int32_t AudioGetCtrlOpsRReg(
    struct AudioCtrlElemValue *elemValue, const struct AudioMixerControl *mixerCtrl, uint32_t rcurValue)
{
    if (elemValue == NULL || mixerCtrl == NULL) {
        AUDIO_FUNC_LOGE("Audio input param is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }

    if (mixerCtrl->reg != mixerCtrl->rreg || mixerCtrl->shift != mixerCtrl->rshift) {
        if (mixerCtrl->reg == mixerCtrl->rreg) {
            rcurValue = (rcurValue >> mixerCtrl->rshift) & mixerCtrl->mask;
        } else {
            rcurValue = (rcurValue >> mixerCtrl->shift) & mixerCtrl->mask;
        }
        if (rcurValue > mixerCtrl->max || rcurValue < mixerCtrl->min) {
            AUDIO_FUNC_LOGE("Audio invalid rcurValue=%u", rcurValue);
            return HDF_FAILURE;
        }
        if (mixerCtrl->invert) {
            rcurValue = mixerCtrl->max - rcurValue + mixerCtrl->min;
        }
        elemValue->value[1] = rcurValue;
    }

    return HDF_SUCCESS;
}

int32_t AudioGetCtrlOpsReg(
    struct AudioCtrlElemValue *elemValue, const struct AudioMixerControl *mixerCtrl, uint32_t curValue)
{
    if (elemValue == NULL || mixerCtrl == NULL) {
        AUDIO_FUNC_LOGE("Audio input param is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }

    curValue = (curValue >> mixerCtrl->shift) & mixerCtrl->mask;
    if (curValue > mixerCtrl->max || curValue < mixerCtrl->min) {
        AUDIO_FUNC_LOGE("Audio invalid curValue=%u", curValue);
        return HDF_FAILURE;
    }
    if (mixerCtrl->invert) {
        curValue = mixerCtrl->max - curValue + mixerCtrl->min;
    }
    elemValue->value[0] = curValue;

    return HDF_SUCCESS;
}

static int32_t AudioGetEnumCtrlOpsReg(
    struct AudioCtrlElemValue *elemValue, const struct AudioEnumKcontrol *enumCtrl, uint32_t curValue)
{
    if (elemValue == NULL || enumCtrl == NULL) {
        AUDIO_FUNC_LOGE("Audio input param is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }

    curValue = (curValue >> enumCtrl->shiftLeft) & enumCtrl->mask;
    if (curValue > enumCtrl->max) {
        AUDIO_FUNC_LOGE("Audio invalid curValue=%u", curValue);
        return HDF_FAILURE;
    }

    elemValue->value[0] = curValue;

    return HDF_SUCCESS;
}

static int32_t AudioGetEnumCtrlOpsRReg(
    struct AudioCtrlElemValue *elemValue, const struct AudioEnumKcontrol *enumCtrl, uint32_t rcurValue)
{
    if (elemValue == NULL || enumCtrl == NULL) {
        AUDIO_FUNC_LOGE("Audio input param is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }

    if (enumCtrl->reg != enumCtrl->reg2 || enumCtrl->shiftLeft != enumCtrl->shiftRight) {
        rcurValue = (rcurValue >> enumCtrl->shiftLeft) & enumCtrl->mask;

        if (rcurValue > enumCtrl->max) {
            AUDIO_FUNC_LOGE("Audio invalid rcurValue=%u", rcurValue);
            return HDF_FAILURE;
        }

        elemValue->value[1] = rcurValue;
    }

    return HDF_SUCCESS;
}

int32_t AudioCodecGetCtrlOps(const struct AudioKcontrol *kcontrol, struct AudioCtrlElemValue *elemValue)
{
    uint32_t curValue = 0;
    uint32_t rcurValue = 0;
    struct AudioMixerControl *mixerCtrl = NULL;
    struct CodecDevice *codec = NULL;
    if (kcontrol == NULL || kcontrol->privateValue <= 0 || elemValue == NULL) {
        AUDIO_FUNC_LOGE("Audio input param is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }
    mixerCtrl = (struct AudioMixerControl *)((volatile uintptr_t)kcontrol->privateValue);
    codec = AudioKcontrolGetCodec(kcontrol);
    if (codec == NULL) {
        AUDIO_FUNC_LOGE("mixerCtrl and codec is NULL.");
        return HDF_FAILURE;
    }
    if (AudioCodecReadReg(codec, mixerCtrl->reg, &curValue) != HDF_SUCCESS ||
        AudioCodecReadReg(codec, mixerCtrl->rreg, &rcurValue) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Read Codec Reg fail.");
        return HDF_FAILURE;
    }
    if (AudioGetCtrlOpsReg(elemValue, mixerCtrl, curValue) != HDF_SUCCESS ||
        AudioGetCtrlOpsRReg(elemValue, mixerCtrl, rcurValue) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Audio codec get kcontrol reg and rreg fail.");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

int32_t AudioCodecGetEnumCtrlOps(const struct AudioKcontrol *kcontrol, struct AudioCtrlElemValue *elemValue)
{
    uint32_t curValue = 0;
    uint32_t rcurValue = 0;
    struct AudioEnumKcontrol *enumCtrl = NULL;
    struct CodecDevice *codec = NULL;
    if (kcontrol == NULL || kcontrol->privateValue <= 0 || elemValue == NULL) {
        AUDIO_FUNC_LOGE("Audio input param is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }
    enumCtrl = (struct AudioEnumKcontrol *)((volatile uintptr_t)kcontrol->privateValue);
    codec = AudioKcontrolGetCodec(kcontrol);
    if (codec == NULL) {
        AUDIO_FUNC_LOGE("mixerCtrl and codec is NULL.");
        return HDF_FAILURE;
    }
    if (AudioCodecReadReg(codec, enumCtrl->reg, &curValue) != HDF_SUCCESS ||
        AudioCodecReadReg(codec, enumCtrl->reg2, &rcurValue) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Read Reg fail.");
        return HDF_FAILURE;
    }

    if (AudioGetEnumCtrlOpsReg(elemValue, enumCtrl, curValue) != HDF_SUCCESS ||
        AudioGetEnumCtrlOpsRReg(elemValue, enumCtrl, rcurValue) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Audio codec get kcontrol reg and rreg fail.");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

int32_t AudioSetCtrlOpsReg(const struct AudioKcontrol *kcontrol, const struct AudioCtrlElemValue *elemValue,
    const struct AudioMixerControl *mixerCtrl, uint32_t *value)
{
    uint32_t val;

    if (kcontrol == NULL || (kcontrol->privateValue <= 0) || elemValue == NULL || mixerCtrl == NULL || value == NULL) {
        AUDIO_FUNC_LOGE("Audio input param is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }

    val = elemValue->value[0];
    if (val < mixerCtrl->min || val > mixerCtrl->max) {
        AUDIO_FUNC_LOGE("Audio invalid value=%u", val);
        return HDF_ERR_INVALID_OBJECT;
    }
    *value = mixerCtrl->invert == 0 ? val : mixerCtrl->max - val + mixerCtrl->min;

    return HDF_SUCCESS;
}

int32_t AudioSetCtrlOpsRReg(
    const struct AudioCtrlElemValue *elemValue, struct AudioMixerControl *mixerCtrl, uint32_t *rvalue, bool *updateRReg)
{
    uint32_t val;

    if (elemValue == NULL || mixerCtrl == NULL || rvalue == NULL || updateRReg == NULL) {
        AUDIO_FUNC_LOGE("Audio input param is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }

    if (mixerCtrl->reg != mixerCtrl->rreg || mixerCtrl->shift != mixerCtrl->rshift) {
        val = elemValue->value[1];
        if (val < mixerCtrl->min || val > mixerCtrl->max) {
            AUDIO_FUNC_LOGE("Audio invalid fail.");
            return HDF_FAILURE;
        }

        if (mixerCtrl->reg == mixerCtrl->rreg) {
            mixerCtrl->shift = mixerCtrl->rshift;
        }
        *rvalue = mixerCtrl->invert == 0 ? val : mixerCtrl->max - val + mixerCtrl->min;
        *updateRReg = true;
    }

    return HDF_SUCCESS;
}

int32_t AudioCodecSetCtrlOps(const struct AudioKcontrol *kcontrol, const struct AudioCtrlElemValue *elemValue)
{
    uint32_t value = 0;
    uint32_t rvalue = 0;
    bool updateRReg = false;
    struct CodecDevice *codec = NULL;
    struct AudioMixerControl *mixerCtrl = NULL;

    if (kcontrol == NULL || (kcontrol->privateValue <= 0) || elemValue == NULL) {
        AUDIO_FUNC_LOGE("Audio codec set control register input param is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }

    codec = AudioKcontrolGetCodec(kcontrol);
    if (codec == NULL) {
        AUDIO_FUNC_LOGE("AudioKcontrolGetCodec is fail.");
        return HDF_ERR_INVALID_OBJECT;
    }

    mixerCtrl = (struct AudioMixerControl *)((volatile uintptr_t)kcontrol->privateValue);
    if (AudioSetCtrlOpsReg(kcontrol, elemValue, mixerCtrl, &value) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioSetCtrlOpsReg is fail.");
        return HDF_ERR_INVALID_OBJECT;
    }

    if (AudioUpdateCodecRegBits(codec, mixerCtrl->reg, mixerCtrl->mask, mixerCtrl->shift, value) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Audio codec stereo update reg bits fail.");
        return HDF_FAILURE;
    }

    if (AudioSetCtrlOpsRReg(elemValue, mixerCtrl, &rvalue, &updateRReg) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioSetCtrlOpsRReg is fail.");
        return HDF_ERR_INVALID_OBJECT;
    }

    if (updateRReg) {
        if (AudioUpdateCodecRegBits(codec, mixerCtrl->rreg, mixerCtrl->mask, mixerCtrl->rshift, rvalue) !=
            HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("Audio codec stereo update reg bits fail.");
            return HDF_FAILURE;
        }
    }

    return HDF_SUCCESS;
}

static int32_t AudioCodecSetEnumRegUpdate(
    struct CodecDevice *codec, const struct AudioEnumKcontrol *enumCtrl, const uint32_t *value)
{
    uint32_t setVal[2];
    int32_t ret;

    if (codec == NULL || enumCtrl == NULL || value == NULL) {
        AUDIO_FUNC_LOGE("Audio input param is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }

    if (enumCtrl->values != NULL) {
        setVal[0] = enumCtrl->values[value[0]];
        setVal[1] = enumCtrl->values[value[1]];
    } else {
        setVal[0] = value[0];
        setVal[1] = value[1];
    }

    if (setVal[0] > enumCtrl->max) {
        AUDIO_FUNC_LOGE("Audio invalid value=%u", setVal[0]);
        return HDF_ERR_INVALID_OBJECT;
    }
    ret = AudioUpdateCodecRegBits(codec, enumCtrl->reg, enumCtrl->mask, enumCtrl->shiftLeft, setVal[0]);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Audio codec stereo update reg bits fail.");
        return HDF_FAILURE;
    }

    if (enumCtrl->reg != enumCtrl->reg2 || enumCtrl->shiftLeft != enumCtrl->shiftRight) {
        if (setVal[1] > enumCtrl->max) {
            AUDIO_FUNC_LOGE("Audio invalid value=%u", setVal[1]);
            return HDF_ERR_INVALID_OBJECT;
        }
        ret = AudioUpdateCodecRegBits(codec, enumCtrl->reg2, enumCtrl->mask, enumCtrl->shiftRight, setVal[1]);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("Audio codec stereo update reg bits fail.");
            return HDF_FAILURE;
        }
    }

    return HDF_SUCCESS;
}

int32_t AudioCodecSetEnumCtrlOps(const struct AudioKcontrol *kcontrol, const struct AudioCtrlElemValue *elemValue)
{
    struct CodecDevice *codec = NULL;
    struct AudioEnumKcontrol *enumCtrl = NULL;
    int32_t ret;
    if (kcontrol == NULL || (kcontrol->privateValue <= 0) || elemValue == NULL) {
        AUDIO_FUNC_LOGE("Audio input param is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }
    codec = AudioKcontrolGetCodec(kcontrol);
    if (codec == NULL) {
        AUDIO_FUNC_LOGE("AudioKcontrolGetCodec is fail.");
        return HDF_ERR_INVALID_OBJECT;
    }
    enumCtrl = (struct AudioEnumKcontrol *)((volatile uintptr_t)kcontrol->privateValue);
    ret = AudioCodecSetEnumRegUpdate(codec, enumCtrl, (uint32_t *)elemValue->value);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCodecSetEnumRegUpdate fail.");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

int32_t AudioCpuDaiSetCtrlOps(const struct AudioKcontrol *kcontrol, const struct AudioCtrlElemValue *elemValue)
{
    uint32_t value;
    uint32_t rvalue;
    bool updateRReg = false;
    struct DaiDevice *dai = NULL;
    struct AudioMixerControl *mixerCtrl = NULL;
    if (kcontrol == NULL || (kcontrol->privateValue <= 0) || elemValue == NULL) {
        AUDIO_FUNC_LOGE("Audio cpu dai set control register input param is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }

    mixerCtrl = (struct AudioMixerControl *)((volatile uintptr_t)kcontrol->privateValue);
    if (AudioSetCtrlOpsReg(kcontrol, elemValue, mixerCtrl, &value) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioSetCtrlOpsReg is fail.");
        return HDF_ERR_INVALID_OBJECT;
    }
    dai = AudioKcontrolGetCpuDai(kcontrol);
    if (dai == NULL) {
        AUDIO_FUNC_LOGE("AudioKcontrolGetCodec is fail.");
        return HDF_ERR_INVALID_OBJECT;
    }
    if (AudioUpdateDaiRegBits(dai, mixerCtrl->reg, mixerCtrl->mask, mixerCtrl->shift, value) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Audio codec stereo update reg bits fail.");
        return HDF_FAILURE;
    }

    if (AudioSetCtrlOpsRReg(elemValue, mixerCtrl, &rvalue, &updateRReg) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioSetCtrlOpsRReg is fail.");
        return HDF_ERR_INVALID_OBJECT;
    }

    if (updateRReg) {
        if (AudioUpdateDaiRegBits(dai, mixerCtrl->rreg, mixerCtrl->mask, mixerCtrl->rshift, rvalue) != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("Audio codec stereo update reg bits fail.");
            return HDF_FAILURE;
        }
    }
    return HDF_SUCCESS;
}

int32_t AudioCpuDaiGetCtrlOps(const struct AudioKcontrol *kcontrol, struct AudioCtrlElemValue *elemValue)
{
    uint32_t curValue = 0;
    uint32_t rcurValue = 0;
    struct AudioMixerControl *mixerCtrl = NULL;
    struct DaiDevice *dai = NULL;
    if (kcontrol == NULL || kcontrol->privateValue <= 0 || elemValue == NULL) {
        AUDIO_FUNC_LOGE("Audio input param is NULL.");
        return HDF_ERR_INVALID_OBJECT;
    }
    mixerCtrl = (struct AudioMixerControl *)((volatile uintptr_t)kcontrol->privateValue);
    dai = AudioKcontrolGetCpuDai(kcontrol);
    if (dai == NULL) {
        AUDIO_FUNC_LOGE("mixerCtrl and codec is NULL.");
        return HDF_FAILURE;
    }
    if (AudioDaiReadReg(dai, mixerCtrl->reg, &curValue) != HDF_SUCCESS ||
        AudioDaiReadReg(dai, mixerCtrl->rreg, &rcurValue) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Read dai Reg fail.");
        return HDF_FAILURE;
    }
    if (AudioGetCtrlOpsReg(elemValue, mixerCtrl, curValue) != HDF_SUCCESS ||
        AudioGetCtrlOpsRReg(elemValue, mixerCtrl, rcurValue) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Audio dai get kcontrol reg and rreg fail.");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}
