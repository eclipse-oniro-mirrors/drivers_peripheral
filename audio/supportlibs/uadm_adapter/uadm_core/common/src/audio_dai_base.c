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
#include "audio_uhdf_log.h"

#define HDF_LOG_TAG HDF_AUDIO_UADM

int32_t AudioDaiStartup(struct DaiDevice *dai, enum AudioStreamType streamType)
{
    if (dai != NULL && dai->devData != NULL && dai->devData->ops != NULL && dai->devData->ops->Startup != NULL) {
        return dai->devData->ops->Startup(dai->devData, streamType);
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioDaiHwParams(struct DaiDevice *dai, const struct AudioPcmHwParams *param, enum AudioStreamType streamType)
{
    if (dai != NULL && dai->devData != NULL && dai->devData->ops != NULL && dai->devData->ops->HwParams != NULL) {
        return dai->devData->ops->HwParams(dai->devData, param, streamType);
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioDaiStart(struct DaiDevice *dai, enum AudioStreamType streamType)
{
    if (dai != NULL && dai->devData != NULL && dai->devData->ops != NULL && dai->devData->ops->Start != NULL) {
        return dai->devData->ops->Start(dai->devData, streamType);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioDaiStop(struct DaiDevice *dai, enum AudioStreamType streamType)
{
    if (dai != NULL && dai->devData != NULL && dai->devData->ops != NULL && dai->devData->ops->Stop != NULL) {
        return dai->devData->ops->Stop(dai->devData, streamType);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioDaiPause(struct DaiDevice *dai, enum AudioStreamType streamType)
{
    if (dai != NULL && dai->devData != NULL && dai->devData->ops != NULL && dai->devData->ops->Pause != NULL) {
        return dai->devData->ops->Pause(dai->devData, streamType);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioDaiResume(struct DaiDevice *dai, enum AudioStreamType streamType)
{
    if (dai != NULL && dai->devData != NULL && dai->devData->ops != NULL && dai->devData->ops->Resume != NULL) {
        return dai->devData->ops->Resume(dai->devData, streamType);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioDaiShutdown(struct DaiDevice *dai, enum AudioStreamType streamType)
{
    if (dai != NULL && dai->devData != NULL && dai->devData->ops != NULL && dai->devData->ops->Shutdown != NULL) {
        return dai->devData->ops->Shutdown(dai->devData, streamType);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

struct DaiData *DaiDataFromCard(const struct AudioCard *card)
{
    if (card == NULL || card->rtd == NULL || card->rtd->cpuDai == NULL) {
        AUDIO_FUNC_LOGE("param is null.");
        return NULL;
    }
    return card->rtd->cpuDai->devData;
}

int32_t DaiCheckSampleRate(uint32_t sampleRates)
{
    bool check = (sampleRates == AUDIO_SAMPLE_RATE_MASK_8000 || sampleRates == AUDIO_SAMPLE_RATE_MASK_12000 ||
        sampleRates == AUDIO_SAMPLE_RATE_MASK_11025 || sampleRates == AUDIO_SAMPLE_RATE_MASK_16000 ||
        sampleRates == AUDIO_SAMPLE_RATE_MASK_22050 || sampleRates == AUDIO_SAMPLE_RATE_MASK_24000 ||
        sampleRates == AUDIO_SAMPLE_RATE_MASK_32000 || sampleRates == AUDIO_SAMPLE_RATE_MASK_44100 ||
        sampleRates == AUDIO_SAMPLE_RATE_MASK_48000 || sampleRates == AUDIO_SAMPLE_RATE_MASK_64000 ||
        sampleRates == AUDIO_SAMPLE_RATE_MASK_96000);
    if (check) {
        return HDF_SUCCESS;
    } else {
        AUDIO_FUNC_LOGE("FramatToSampleRate fail: Invalid sampling rate: %u.", sampleRates);
        return HDF_ERR_NOT_SUPPORT;
    }
}
