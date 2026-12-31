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
 * @file audio_transcoder.c
 *
 * @brief Implements the IAudioTranscoder interface of the lite audio HDI.
 *
 * The transcoder is a single-instance accelerator path (SDD 20261029539472):
 * this adapter wraps the AUDIO_Transcode* HAL contract functions and
 * converts the HAL reply callbacks into IAudioCallback OnEventNotify
 * events (HDI_CMD_TRANSCODE_DATA / HDI_CMD_TRANSCODE_ERROR).
 */

#include "audio_service.h"
#include "audio_hal_api.h"

#include "hdf_log.h"

#define HDF_LOG_TAG audio_hdi_transcoder

/* (file scope) */
/* Single-instance state of the transcoder path (context defined in
 * audio_service.h). */
static TranscoderHdiContext g_transcoder;

/* HAL reply bridge: converts the HAL reply into the HDI callback event. */
void AudioHdiTranscoderReply(void *user, uint32_t msgId, const uint8_t *payload,
    uint32_t payloadLen)
{
    (void)user;
    if (g_transcoder.callback == NULL || g_transcoder.callback->OnEventNotify == NULL) {
        return;
    }
    switch (msgId) {
        case AUDIO_HAL_REPLY_TRANSCODE_DATA:
            g_transcoder.callback->OnEventNotify(g_transcoder.callback,
                HDI_CMD_TRANSCODE_DATA, payload, payloadLen);
            break;
        case AUDIO_HAL_REPLY_TRANSCODE_ERROR:
            g_transcoder.running = false;
            g_transcoder.callback->OnEventNotify(g_transcoder.callback,
                HDI_CMD_TRANSCODE_ERROR, payload, payloadLen);
            break;
        default:
            break;
    }
}

static int32_t TranscoderQuerySupport(struct IAudioTranscoder *self,
    uint32_t inputFormat, uint32_t outputFormat, int32_t *supported)
{
    (void)self;
    if (supported == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    *supported = 0;
    int32_t ret = AUDIO_TranscodeQuerySupport(inputFormat, outputFormat);
    *supported = (ret > 0) ? 1 : 0;
    return HDI_SUCCESS;
}

static int32_t TranscoderOpen(struct IAudioTranscoder *self,
    uint32_t inputFormat, uint32_t outputFormat, uint32_t sampleRate,
    uint32_t channelCount, uint32_t bitRate)
{
    (void)self;
    if (g_transcoder.opened) {
        HDF_LOGE("%{public}s: transcoder already opened", __func__);
        return HDI_ERR_BUSY;
    }
    int32_t ret = AUDIO_TranscodeOpen(inputFormat, outputFormat, sampleRate,
        channelCount, bitRate);
    if (ret != HDI_SUCCESS) {
        HDF_LOGE("%{public}s: open failed, ret %d", __func__, ret);
        return ret;
    }
    g_transcoder.opened = true;
    g_transcoder.running = false;
    return HDI_SUCCESS;
}

static int32_t TranscoderClose(struct IAudioTranscoder *self)
{
    (void)self;
    if (!g_transcoder.opened) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (g_transcoder.running) {
        (void)AUDIO_TranscodeStop();
        g_transcoder.running = false;
    }
    if (g_transcoder.callbackRegistered) {
        (void)AUDIO_UnregisterTranscodeReplyCallback();
        g_transcoder.callbackRegistered = false;
    }
    (void)AUDIO_TranscodeClose();
    g_transcoder.opened = false;
    g_transcoder.callback = NULL;
    return HDI_SUCCESS;
}

static int32_t TranscoderStart(struct IAudioTranscoder *self)
{
    (void)self;
    if (!g_transcoder.opened) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (g_transcoder.running) {
        return HDI_ERR_BUSY;
    }
    if (!g_transcoder.callbackRegistered) {
        HDF_LOGE("%{public}s: callback not registered before start", __func__);
        return HDI_ERR_INVALID_PARAM;
    }
    int32_t ret = AUDIO_TranscodeStart();
    if (ret != HDI_SUCCESS) {
        HDF_LOGE("%{public}s: start failed, ret %d", __func__, ret);
        return ret;
    }
    g_transcoder.running = true;
    return HDI_SUCCESS;
}

static int32_t TranscoderStop(struct IAudioTranscoder *self)
{
    (void)self;
    if (!g_transcoder.running) {
        return HDI_ERR_INVALID_PARAM;
    }
    int32_t ret = AUDIO_TranscodeStop();
    if (ret != HDI_SUCCESS) {
        HDF_LOGE("%{public}s: stop failed, ret %d", __func__, ret);
        return ret;
    }
    g_transcoder.running = false;
    return HDI_SUCCESS;
}

static int32_t TranscoderWriteDownstream(struct IAudioTranscoder *self,
    const uint8_t *data, uint32_t size)
{
    (void)self;
    if (data == NULL && size != 0) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (!g_transcoder.running) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (size == 0) {
        return HDI_SUCCESS;
    }
    return AUDIO_TranscodeWriteDownstream(data, size);
}

static int32_t TranscoderRegCallback(struct IAudioTranscoder *self,
    struct IAudioCallback *callbackObj)
{
    (void)self;
    if (callbackObj == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (g_transcoder.callbackRegistered) {
        return HDI_ERR_BUSY;
    }
    /* Save first, register to the HAL; clear again on a rejection. */
    g_transcoder.callback = callbackObj;
    if (AUDIO_RegisterTranscodeReplyCallback(AudioHdiTranscoderReply, NULL)
        != HDI_SUCCESS) {
        g_transcoder.callback = NULL;
        HDF_LOGE("%{public}s: register reply callback failed", __func__);
        return HDI_FAILURE;
    }
    g_transcoder.callbackRegistered = true;
    return HDI_SUCCESS;
}

static int32_t TranscoderGetVersion(struct IAudioTranscoder *self,
    uint32_t *majorVer, uint32_t *minorVer)
{
    (void)self;
    if (majorVer == NULL || minorVer == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    *majorVer = IAUDIO_TRANSCODER_MAJOR_VERSION;
    *minorVer = IAUDIO_TRANSCODER_MINOR_VERSION;
    return HDI_SUCCESS;
}

struct IAudioTranscoder *AudioHdiGetTranscoder(void)
{
    static struct IAudioTranscoder transcoder;
    static bool inited = false;
    if (!inited) {
        transcoder.QuerySupport = TranscoderQuerySupport;
        transcoder.Open = TranscoderOpen;
        transcoder.Close = TranscoderClose;
        transcoder.Start = TranscoderStart;
        transcoder.Stop = TranscoderStop;
        transcoder.WriteDownstream = TranscoderWriteDownstream;
        transcoder.RegCallback = TranscoderRegCallback;
        transcoder.GetVersion = TranscoderGetVersion;
        inited = true;
    }
    return &transcoder;
}

struct IAudioTranscoder *AudioTranscoderImplGetInstance(void)
{
    return AudioHdiGetTranscoder();
}

void AudioTranscoderImplRelease(struct IAudioTranscoder *instance)
{
    (void)instance;
}
