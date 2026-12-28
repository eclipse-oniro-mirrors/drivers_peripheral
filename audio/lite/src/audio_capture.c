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
 * @file audio_capture.c
 *
 * @brief Implements the IAudioCapture interface of the lite audio HDI
 *        (IDL generated contract).
 *
 * Capture is a push model: the HAL pushes the captured bytes through the
 * registered reply callback. COMMON and ASSIST carry the record paths;
 * the MODEM mute is applied through the modem call mute, and the VOIP
 * upper callback is saved for the render side wrapper to forward the DATA
 * events.
 */

#include <string.h>
#include <securec.h>

#include "hdf_log.h"

#include "audio_service.h"
#include "audio_hal_api.h"

#define HDF_LOG_TAG audio_hdi_capture

static struct CaptureHdiContext *GetCapture(uint32_t captureId)
{
    struct AudioHdiState *state = AudioHdiGetState();
    if (captureId >= CAPTURE_ID_MAX || !state->captures[captureId].used) {
        return NULL;
    }
    return &state->captures[captureId];
}

static bool IsCallPath(uint32_t captureId)
{
    return captureId == CAPTURE_ID_MODEM || captureId == CAPTURE_ID_VOIP;
}

static int32_t CaptureStart(struct IAudioCapture *self, uint32_t captureId)
{
    (void)self;
    struct CaptureHdiContext *ctx = GetCapture(captureId);
    if (ctx == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (IsCallPath(captureId)) {
        /* MODEM / VOIP are triggered by the render side of the call: only
         * the instance usability is verified and the call succeeds. */
        return HDI_SUCCESS;
    }
    if (!ctx->callbackRegistered) {
        HDF_LOGE("%{public}s: callback not registered before start", __func__);
        return HDI_ERR_INVALID_PARAM;
    }
    uint32_t format = AudioHdiMapFormatToHal(ctx->attrs.format);
    int32_t ret;
    if (captureId == CAPTURE_ID_COMMON) {
        ret = AUDIO_CommonRecordStart(format, ctx->attrs.sampleRate, ctx->attrs.channelCount,
            ctx->attrs.bitDepth, ctx->attrs.actualTime, ctx->attrs.extraSize, ctx->attrs.extraData);
    } else {
        ret = AUDIO_AssistStart(format, ctx->attrs.sampleRate, ctx->attrs.channelCount,
            ctx->attrs.bitDepth, ctx->attrs.actualTime, ctx->attrs.extraSize, ctx->attrs.extraData);
    }
    if (ret == HDI_SUCCESS) {
        ctx->state = CAPTURE_HDI_STATE_STARTING;
    }
    return ret;
}

static int32_t CaptureStop(struct IAudioCapture *self, uint32_t captureId)
{
    (void)self;
    struct CaptureHdiContext *ctx = GetCapture(captureId);
    if (ctx == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (IsCallPath(captureId)) {
        return HDI_SUCCESS;
    }
    int32_t ret;
    if (captureId == CAPTURE_ID_COMMON) {
        ret = AUDIO_CommonRecordStop();
    } else {
        ret = AUDIO_AssistStop();
    }
    if (ret == HDI_SUCCESS) {
        ctx->state = CAPTURE_HDI_STATE_STOPPING;
    }
    return ret;
}

static int32_t CaptureGetCapturePosition(struct IAudioCapture *self, struct AudioTimeStamp *time,
    uint32_t captureId)
{
    (void)self;
    (void)captureId;
    if (time == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    /* Not implemented yet: the timestamp is zeroed. */
    (void)memset_s(time, sizeof(struct AudioTimeStamp), 0, sizeof(struct AudioTimeStamp));
    return HDI_SUCCESS;
}

static int32_t CaptureSetMute(struct IAudioCapture *self, bool mute, uint32_t captureId)
{
    (void)self;
    struct CaptureHdiContext *ctx = GetCapture(captureId);
    if (ctx == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    /* Every instance records the state so GetMute can query it. */
    ctx->mute = mute;
    if (captureId == CAPTURE_ID_MODEM) {
        /* The MODEM mute is applied through the modem call mute. */
        return AUDIO_ModemPhoneSetMute(mute);
    }
    /* COMMON / ASSIST / VOIP: the state is recorded only. */
    return HDI_SUCCESS;
}

static int32_t CaptureGetMute(struct IAudioCapture *self, bool *mute, uint32_t captureId)
{
    (void)self;
    struct CaptureHdiContext *ctx = GetCapture(captureId);
    if (ctx == NULL || mute == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    *mute = ctx->mute;
    return HDI_SUCCESS;
}

static int32_t CaptureGetSampleAttributes(struct IAudioCapture *self, struct AudioSampleAttributes *attrs,
    uint32_t captureId)
{
    (void)self;
    struct CaptureHdiContext *ctx = GetCapture(captureId);
    if (ctx == NULL || attrs == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    *attrs = ctx->attrs;
    return HDI_SUCCESS;
}

static int32_t CaptureRegCallback(struct IAudioCapture *self, struct IAudioCallback *callbackObj,
    uint32_t captureId)
{
    (void)self;
    struct CaptureHdiContext *ctx = GetCapture(captureId);
    if (ctx == NULL || callbackObj == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (captureId == CAPTURE_ID_MODEM) {
        /* MODEM does not save the callback. */
        return HDI_ERR_NOT_SUPPORTED;
    }
    if (ctx->callbackRegistered) {
        return HDI_ERR_BUSY;
    }
    if (captureId == CAPTURE_ID_VOIP) {
        /* VOIP only saves the upper callback so the render side wrapper can
         * forward the DATA events (no HAL registration). */
        ctx->callback = callbackObj;
        ctx->callbackRegistered = true;
        return HDI_SUCCESS;
    }
    /* The callback object is saved first and cleared again when the HAL
     * rejects the registration. */
    ctx->callback = callbackObj;
    if (captureId == CAPTURE_ID_COMMON) {
        if (AUDIO_RegisterCommonRecordReplyCallback(AudioHdiCommonRecordReply, ctx) != HDI_SUCCESS) {
            ctx->callback = NULL;
            return HDI_FAILURE;
        }
    } else {
        if (AUDIO_RegisterAssistReplyCallback(AudioHdiAssistReply, ctx) != HDI_SUCCESS) {
            ctx->callback = NULL;
            return HDI_FAILURE;
        }
    }
    ctx->callbackRegistered = true;
    return HDI_SUCCESS;
}

static int32_t CaptureGetVersion(struct IAudioCapture *self, uint32_t *majorVer, uint32_t *minorVer)
{
    (void)self;
    if (majorVer == NULL || minorVer == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    *majorVer = IAUDIO_CAPTURE_MAJOR_VERSION;
    *minorVer = IAUDIO_CAPTURE_MINOR_VERSION;
    return HDI_SUCCESS;
}

struct IAudioCapture *AudioHdiGetCapture(void)
{
    static struct IAudioCapture capture;
    static bool inited = false;
    if (!inited) {
        capture.Start = CaptureStart;
        capture.Stop = CaptureStop;
        capture.GetCapturePosition = CaptureGetCapturePosition;
        capture.SetMute = CaptureSetMute;
        capture.GetMute = CaptureGetMute;
        capture.GetSampleAttributes = CaptureGetSampleAttributes;
        capture.RegCallback = CaptureRegCallback;
        capture.GetVersion = CaptureGetVersion;
        inited = true;
    }
    return &capture;
}

struct IAudioCapture *AudioCaptureImplGetInstance(void)
{
    return AudioHdiGetCapture();
}

void AudioCaptureImplRelease(struct IAudioCapture *instance)
{
    (void)instance;
}
