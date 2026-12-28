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
 * @file audio_render.c
 *
 * @brief Implements the IAudioRender interface of the lite audio HDI
 *        (IDL generated contract).
 *
 * MUSIC and NOTIFY carry the media playback paths; MODEM and VOIP carry
 * the call paths (started / stopped with the call, the modem volume applied
 * through the modem call volume). GetRenderPosition reports not supported
 * on the call paths.
 */

#include "hdf_log.h"

#include "audio_service.h"
#include "audio_hal_api.h"

#define HDF_LOG_TAG audio_hdi_render

static struct RenderHdiContext *GetRender(uint32_t renderId)
{
    struct AudioHdiState *state = AudioHdiGetState();
    if (renderId >= RENDER_ID_MAX || !state->renders[renderId].used) {
        return NULL;
    }
    return &state->renders[renderId];
}

static bool IsCallPath(uint32_t renderId)
{
    return renderId == RENDER_ID_MODEM || renderId == RENDER_ID_VOIP;
}

static float ClampVolume(float volume)
{
    if (volume < 0.0) {
        return 0.0;
    }
    if (volume > 1.0) {
        return 1.0;
    }
    return volume;
}

static uint8_t VolumeToLevel(float volume)
{
    return (uint8_t)((ClampVolume(volume) * AUDIO_HDI_VOLUME_MAX) + 0.5);
}

static int32_t RenderStart(struct IAudioRender *self, uint32_t renderId)
{
    (void)self;
    struct RenderHdiContext *ctx = GetRender(renderId);
    if (ctx == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    uint32_t format = AudioHdiMapFormatToHal(ctx->attrs.format);
    int32_t ret;
    if (renderId == RENDER_ID_MUSIC) {
        ret = AUDIO_PlayStart(format, ctx->attrs.sampleRate, ctx->attrs.channelCount, ctx->attrs.bitDepth,
            ctx->attrs.actualTime, ctx->attrs.extraSize, ctx->attrs.extraData);
    } else if (renderId == RENDER_ID_NOTIFY) {
        ret = AUDIO_NotifyStart(format, ctx->attrs.sampleRate, ctx->attrs.channelCount, ctx->attrs.bitDepth,
            ctx->attrs.actualTime, ctx->attrs.extraSize, ctx->attrs.extraData);
    } else if (renderId == RENDER_ID_MODEM) {
        ret = AUDIO_ModemPhoneStart(format, ctx->attrs.sampleRate, ctx->attrs.channelCount,
            ctx->attrs.bitDepth, ctx->attrs.actualTime, ctx->attrs.extraSize, ctx->attrs.extraData);
    } else {
        ret = AUDIO_VoipStart(format, ctx->attrs.sampleRate, ctx->attrs.channelCount, ctx->attrs.bitDepth,
            ctx->attrs.actualTime, ctx->attrs.extraSize, ctx->attrs.extraData);
    }
    if (ret == HDI_SUCCESS) {
        ctx->state = RENDER_HDI_STATE_STARTING;
        ctx->pendingBitmap = 0;
        ctx->serialNum = 0;
    }
    return ret;
}

static int32_t RenderStop(struct IAudioRender *self, uint32_t renderId)
{
    (void)self;
    struct RenderHdiContext *ctx = GetRender(renderId);
    if (ctx == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    int32_t ret;
    if (renderId == RENDER_ID_MUSIC) {
        ret = AUDIO_PlayStop();
    } else if (renderId == RENDER_ID_NOTIFY) {
        ret = AUDIO_NotifyStop();
    } else if (renderId == RENDER_ID_MODEM) {
        ret = AUDIO_ModemPhoneStop();
    } else {
        ret = AUDIO_VoipStop();
    }
    if (ret == HDI_SUCCESS) {
        ctx->state = RENDER_HDI_STATE_STOPPING;
        ctx->pendingBitmap = 0;
        ctx->serialNum = 0;
    }
    return ret;
}

static int32_t RenderPause(struct IAudioRender *self, uint32_t renderId)
{
    /* The HAL has no pause command: pause behaves exactly like stop. */
    return RenderStop(self, renderId);
}

static int32_t RenderResume(struct IAudioRender *self, uint32_t renderId)
{
    /* The HAL has no resume command: resume restarts from position 0. */
    return RenderStart(self, renderId);
}

static int32_t RenderFlush(struct IAudioRender *self, uint32_t renderId)
{
    (void)self;
    struct RenderHdiContext *ctx = GetRender(renderId);
    if (ctx == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    ctx->pendingBitmap = 0;
    ctx->serialNum = 0;
    return HDI_SUCCESS;
}

static int32_t RenderFrameInternal(struct RenderHdiContext *ctx, uint32_t renderId,
    const uint8_t *frame, uint32_t frameLen, bool readyStatus, bool isLastBlock)
{
    uint32_t offset = 0;
    bool lastBlock = false;
    while (offset < frameLen) {
        uint32_t packetLen = frameLen - offset;
        if (packetLen > AUDIO_HDI_PACKET_MAX_SIZE) {
            packetLen = AUDIO_HDI_PACKET_MAX_SIZE;
        }
        lastBlock = isLastBlock && (offset + packetLen >= frameLen);
        int32_t ret;
        if (renderId == RENDER_ID_MUSIC) {
            ret = AUDIO_PlayWriteData(frame + offset, packetLen, ctx->serialNum, lastBlock);
        } else {
            /* The current HAL contract carries the notify isLast flag
             * through the WriteData parameter; the SoC internal window
             * submission encodes it in the 5th byte of the bitmap structure
             * (chip side contract note). */
            ret = AUDIO_NotifyWriteData(frame + offset, packetLen, ctx->serialNum, lastBlock);
        }
        if (ret != HDI_SUCCESS) {
            return ret;
        }
        ctx->pendingBitmap |= (uint32_t)(1U << (ctx->serialNum % 32)); /* 32 bits per window */
        ctx->serialNum++;
        offset += packetLen;
    }
    if ((readyStatus || isLastBlock) && ctx->pendingBitmap != 0) {
        int32_t ret;
        if (renderId == RENDER_ID_MUSIC) {
            ret = AUDIO_PlaySubmitBitmap(ctx->pendingBitmap);
        } else {
            ret = AUDIO_NotifySubmitBitmap(ctx->pendingBitmap);
        }
        if (ret != HDI_SUCCESS) {
            return ret;
        }
        ctx->pendingBitmap = 0;
        ctx->serialNum = 0;
    }
    return HDI_SUCCESS;
}

static int32_t RenderRenderFrame(struct IAudioRender *self, const uint8_t *frame, uint32_t frameLen,
    bool readyStatus, bool isLastBlock, uint32_t renderId)
{
    (void)self;
    struct RenderHdiContext *ctx = GetRender(renderId);
    if (ctx == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (frame == NULL && frameLen != 0) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (frameLen == 0) {
        /* Nothing to push: accepted as a no-op. */
        return HDI_SUCCESS;
    }
    uint32_t bufferLimit;
    if (renderId == RENDER_ID_MUSIC) {
        bufferLimit = AUDIO_HDI_MUSIC_BUFFER_SIZE;
    } else if (renderId == RENDER_ID_NOTIFY) {
        bufferLimit = AUDIO_HDI_NOTIFY_BUFFER_SIZE;
    } else {
        bufferLimit = AUDIO_HDI_CALL_BUFFER_SIZE;
    }
    if (frameLen > bufferLimit) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (IsCallPath(renderId)) {
        /* MODEM receives no data from the upper layer; the VOIP downlink
         * write contract of the SoC is pending, so the payload is validated
         * and accepted until the HAL provides the write path. */
        return HDI_SUCCESS;
    }
    return RenderFrameInternal(ctx, renderId, frame, frameLen, readyStatus, isLastBlock);
}

static int32_t RenderGetRenderPosition(struct IAudioRender *self, uint32_t renderId)
{
    (void)self;
    struct RenderHdiContext *ctx = GetRender(renderId);
    if (ctx == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (IsCallPath(renderId)) {
        return HDI_ERR_NOT_SUPPORTED;
    }
    /* The progress is reported asynchronously through the reply wrapper. */
    if (renderId == RENDER_ID_MUSIC) {
        return AUDIO_PlayStatusQuery();
    }
    return AUDIO_NotifyStatusQuery();
}

static int32_t RenderGetLatency(struct IAudioRender *self, uint32_t *ms)
{
    (void)self;
    if (ms == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    *ms = 0;
    return HDI_SUCCESS;
}

static int32_t RenderDrainBuffer(struct IAudioRender *self, enum AudioDrainNotifyType type)
{
    (void)self;
    (void)type;
    /* No drain action is required by the HAL currently. */
    return HDI_SUCCESS;
}

static int32_t RenderSetVolume(struct IAudioRender *self, float volume, uint32_t renderId)
{
    (void)self;
    struct RenderHdiContext *ctx = GetRender(renderId);
    if (ctx == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    ctx->volume = ClampVolume(volume);
    if (!ctx->mute) {
        ctx->volumeLevel = VolumeToLevel(ctx->volume);
        /* P2 fix: keep the saved level in sync so unmuting restores the
         * user's last setting instead of jumping back to the maximum. */
        ctx->savedVolumeLevel = ctx->volumeLevel;
    }
    if (renderId == RENDER_ID_VOIP) {
        /* VOIP has no separate volume interface: the value is recorded only. */
        return HDI_SUCCESS;
    }
    /* The level is only sent to the HAL while the stream is starting or
     * started; otherwise it stays recorded. */
    if (ctx->state != RENDER_HDI_STATE_STARTING && ctx->state != RENDER_HDI_STATE_STARTED) {
        return HDI_SUCCESS;
    }
    uint8_t level = ctx->mute ? 0 : ctx->volumeLevel;
    if (renderId == RENDER_ID_MUSIC) {
        return AUDIO_PlaySetVolume(level);
    }
    if (renderId == RENDER_ID_NOTIFY) {
        return AUDIO_NotifySetVolume(level);
    }
    return AUDIO_ModemPhoneSetVolume(level);
}

static int32_t RenderGetVolume(struct IAudioRender *self, float *volume, uint32_t renderId)
{
    (void)self;
    struct RenderHdiContext *ctx = GetRender(renderId);
    if (ctx == NULL || volume == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    *volume = ctx->volume;
    return HDI_SUCCESS;
}

static int32_t RenderSetMute(struct IAudioRender *self, bool mute, uint32_t renderId)
{
    (void)self;
    struct RenderHdiContext *ctx = GetRender(renderId);
    if (ctx == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (mute == ctx->mute) {
        return HDI_SUCCESS;
    }
    ctx->mute = mute;
    if (IsCallPath(renderId)) {
        /* The MODEM mute is applied through the capture SetMute; MODEM and
         * VOIP only update the HDI side state here. */
        return HDI_SUCCESS;
    }
    uint8_t level;
    if (mute) {
        level = 0;
    } else {
        level = ctx->savedVolumeLevel;
    }
    if (renderId == RENDER_ID_MUSIC) {
        return AUDIO_PlaySetVolume(level);
    }
    return AUDIO_NotifySetVolume(level);
}

static int32_t RenderGetMute(struct IAudioRender *self, bool *mute, uint32_t renderId)
{
    (void)self;
    struct RenderHdiContext *ctx = GetRender(renderId);
    if (ctx == NULL || mute == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    *mute = ctx->mute;
    return HDI_SUCCESS;
}

static int32_t RenderGetSampleAttributes(struct IAudioRender *self, struct AudioSampleAttributes *attrs,
    uint32_t renderId)
{
    (void)self;
    struct RenderHdiContext *ctx = GetRender(renderId);
    if (ctx == NULL || attrs == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    *attrs = ctx->attrs;
    return HDI_SUCCESS;
}

static int32_t RenderGetFrameSize(struct IAudioRender *self, uint32_t *size, uint32_t renderId)
{
    (void)self;
    if (size == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (renderId >= RENDER_ID_MAX) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (renderId == RENDER_ID_MUSIC || renderId == RENDER_ID_NOTIFY) {
        *size = AUDIO_HDI_PACKET_MAX_SIZE;
    } else {
        *size = AUDIO_HDI_CALL_PACKET_SIZE;
    }
    return HDI_SUCCESS;
}

static int32_t RenderGetFrameBufferSize(struct IAudioRender *self, uint32_t *bufferSize,
    uint32_t renderId)
{
    (void)self;
    if (bufferSize == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    /* P2 fix: validate the render id upper bound (aligned with GetFrameSize). */
    if (renderId >= RENDER_ID_MAX) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (renderId == RENDER_ID_MUSIC) {
        *bufferSize = AUDIO_HDI_MUSIC_BUFFER_SIZE;
    } else if (renderId == RENDER_ID_NOTIFY) {
        *bufferSize = AUDIO_HDI_NOTIFY_BUFFER_SIZE;
    } else {
        *bufferSize = AUDIO_HDI_CALL_BUFFER_SIZE;
    }
    return HDI_SUCCESS;
}

static int32_t RenderRegCallback(struct IAudioRender *self, struct IAudioCallback *callbackObj,
    uint32_t renderId)
{
    (void)self;
    struct RenderHdiContext *ctx = GetRender(renderId);
    if (ctx == NULL || callbackObj == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (ctx->callbackRegistered) {
        return HDI_ERR_BUSY;
    }
    /* The callback object is saved first and cleared again when the HAL
     * rejects the registration. */
    ctx->callback = callbackObj;
    if (renderId == RENDER_ID_MUSIC) {
        if (AUDIO_RegisterMusicReplyCallback(AudioHdiMusicReply, ctx) != HDI_SUCCESS) {
            ctx->callback = NULL;
            return HDI_FAILURE;
        }
    } else if (renderId == RENDER_ID_NOTIFY) {
        if (AUDIO_RegisterNotifyReplyCallback(AudioHdiNotifyReply, ctx) != HDI_SUCCESS) {
            ctx->callback = NULL;
            return HDI_FAILURE;
        }
    }
    /* MODEM / VOIP: the upper callback is saved (the HAL reply registration
     * of the call paths is wired once the SoC provides the reply channel). */
    ctx->callbackRegistered = true;
    return HDI_SUCCESS;
}

static int32_t RenderGetVersion(struct IAudioRender *self, uint32_t *majorVer, uint32_t *minorVer)
{
    (void)self;
    if (majorVer == NULL || minorVer == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    *majorVer = IAUDIO_RENDER_MAJOR_VERSION;
    *minorVer = IAUDIO_RENDER_MINOR_VERSION;
    return HDI_SUCCESS;
}

struct IAudioRender *AudioHdiGetRender(void)
{
    static struct IAudioRender render;
    static bool inited = false;
    if (!inited) {
        render.Start = RenderStart;
        render.Stop = RenderStop;
        render.Pause = RenderPause;
        render.Resume = RenderResume;
        render.Flush = RenderFlush;
        render.RenderFrame = RenderRenderFrame;
        render.GetRenderPosition = RenderGetRenderPosition;
        render.GetLatency = RenderGetLatency;
        render.DrainBuffer = RenderDrainBuffer;
        render.SetVolume = RenderSetVolume;
        render.GetVolume = RenderGetVolume;
        render.SetMute = RenderSetMute;
        render.GetMute = RenderGetMute;
        render.GetSampleAttributes = RenderGetSampleAttributes;
        render.GetFrameSize = RenderGetFrameSize;
        render.GetFrameBufferSize = RenderGetFrameBufferSize;
        render.RegCallback = RenderRegCallback;
        render.GetVersion = RenderGetVersion;
        inited = true;
    }
    return &render;
}

struct IAudioRender *AudioRenderImplGetInstance(void)
{
    return AudioHdiGetRender();
}

void AudioRenderImplRelease(struct IAudioRender *instance)
{
    (void)instance;
}
