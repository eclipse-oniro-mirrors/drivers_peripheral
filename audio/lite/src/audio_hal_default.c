/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

/**
 * @file audio_hal_default.c
 *
 * @brief Default no-op stub of the SoC audio HAL (AUDIO_* contract). Used when no SoC implementation
 * is configured (lite_audio_hal_impl_dir == ""); every function returns
 * HDF_ERR_NOT_SUPPORT so the module library always builds and loads,
 * and the upper layer gets a clean "not supported" error instead of a
 * dlopen crash. Replace by configuring the real SoC implementation
 * directory through the product configuration "features".
 */

#include "hdf_base.h"
#include "audio_hal_api.h"


int32_t AUDIO_PlayStart(uint32_t format, uint32_t sampleRate, uint32_t channelCount, uint32_t bitDepth,
    uint32_t actualTime, uint32_t extraSize, const uint32_t *extraData)
{
    (void)format;
    (void)sampleRate;
    (void)channelCount;
    (void)bitDepth;
    (void)actualTime;
    (void)extraSize;
    (void)extraData;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_PlayStop(void)
{
    return HDF_ERR_NOT_SUPPORT;
}


int32_t AUDIO_PlayStatusQuery(void)
{
    return HDF_ERR_NOT_SUPPORT;
}


int32_t AUDIO_PlayWriteData(const uint8_t *data, uint32_t size, uint32_t serialNum, bool lastBlock)
{
    (void)data;
    (void)size;
    (void)serialNum;
    (void)lastBlock;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_PlaySubmitBitmap(uint32_t bitmap)
{
    (void)bitmap;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_PlaySetVolume(uint8_t level)
{
    (void)level;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_PlayGetVolume(uint8_t *level)
{
    (void)level;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_RegisterMusicReplyCallback(AudioHalReplyCallback callback, void *user)
{
    (void)callback;
    (void)user;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_UnregisterMusicReplyCallback(void)
{
    return HDF_ERR_NOT_SUPPORT;
}


int32_t AUDIO_NotifyStart(uint32_t format, uint32_t sampleRate, uint32_t channelCount, uint32_t bitDepth,
    uint32_t actualTime, uint32_t extraSize, const uint32_t *extraData)
{
    (void)format;
    (void)sampleRate;
    (void)channelCount;
    (void)bitDepth;
    (void)actualTime;
    (void)extraSize;
    (void)extraData;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_NotifyStop(void)
{
    return HDF_ERR_NOT_SUPPORT;
}


int32_t AUDIO_NotifyStatusQuery(void)
{
    return HDF_ERR_NOT_SUPPORT;
}


int32_t AUDIO_NotifyWriteData(const uint8_t *data, uint32_t size, uint32_t serialNum, bool lastBlock)
{
    (void)data;
    (void)size;
    (void)serialNum;
    (void)lastBlock;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_NotifySubmitBitmap(uint32_t bitmap)
{
    (void)bitmap;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_NotifySetVolume(uint8_t level)
{
    (void)level;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_NotifyGetVolume(uint8_t *level)
{
    (void)level;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_RegisterNotifyReplyCallback(AudioHalReplyCallback callback, void *user)
{
    (void)callback;
    (void)user;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_UnregisterNotifyReplyCallback(void)
{
    return HDF_ERR_NOT_SUPPORT;
}


int32_t AUDIO_CommonRecordStart(uint32_t format, uint32_t sampleRate, uint32_t channelCount, uint32_t bitDepth,
    uint32_t actualTime, uint32_t extraSize, const uint32_t *extraData)
{
    (void)format;
    (void)sampleRate;
    (void)channelCount;
    (void)bitDepth;
    (void)actualTime;
    (void)extraSize;
    (void)extraData;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_CommonRecordStop(void)
{
    return HDF_ERR_NOT_SUPPORT;
}


int32_t AUDIO_RegisterCommonRecordReplyCallback(AudioHalReplyCallback callback, void *user)
{
    (void)callback;
    (void)user;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_UnregisterCommonRecordReplyCallback(void)
{
    return HDF_ERR_NOT_SUPPORT;
}


int32_t AUDIO_AssistStart(uint32_t format, uint32_t sampleRate, uint32_t channelCount, uint32_t bitDepth,
    uint32_t actualTime, uint32_t extraSize, const uint32_t *extraData)
{
    (void)format;
    (void)sampleRate;
    (void)channelCount;
    (void)bitDepth;
    (void)actualTime;
    (void)extraSize;
    (void)extraData;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_AssistStop(void)
{
    return HDF_ERR_NOT_SUPPORT;
}


int32_t AUDIO_RegisterAssistReplyCallback(AudioHalReplyCallback callback, void *user)
{
    (void)callback;
    (void)user;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_UnregisterAssistReplyCallback(void)
{
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_ModemPhoneStart(uint32_t format, uint32_t sampleRate, uint32_t channelCount, uint32_t bitDepth,
    uint32_t actualTime, uint32_t extraSize, const uint32_t *extraData)
{
    (void)format;
    (void)sampleRate;
    (void)channelCount;
    (void)bitDepth;
    (void)actualTime;
    (void)extraSize;
    (void)extraData;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_ModemPhoneStop(void)
{
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_ModemPhoneSetVolume(uint8_t level)
{
    (void)level;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_ModemPhoneSetMute(bool mute)
{
    (void)mute;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_VoipStart(uint32_t format, uint32_t sampleRate, uint32_t channelCount, uint32_t bitDepth,
    uint32_t actualTime, uint32_t extraSize, const uint32_t *extraData)
{
    (void)format;
    (void)sampleRate;
    (void)channelCount;
    (void)bitDepth;
    (void)actualTime;
    (void)extraSize;
    (void)extraData;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_VoipStop(void)
{
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_TranscodeQuerySupport(uint32_t inputFormat, uint32_t outputFormat)
{
    (void)inputFormat;
    (void)outputFormat;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_TranscodeOpen(uint32_t inputFormat, uint32_t outputFormat, uint32_t sampleRate,
    uint32_t channelCount, uint32_t bitRate)
{
    (void)inputFormat;
    (void)outputFormat;
    (void)sampleRate;
    (void)channelCount;
    (void)bitRate;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_TranscodeClose(void)
{
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_TranscodeStart(void)
{
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_TranscodeStop(void)
{
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_TranscodeWriteDownstream(const uint8_t *data, uint32_t size)
{
    (void)data;
    (void)size;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_RegisterTranscodeReplyCallback(AudioHalReplyCallback callback, void *user)
{
    (void)callback;
    (void)user;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t AUDIO_UnregisterTranscodeReplyCallback(void)
{
    return HDF_ERR_NOT_SUPPORT;
}

