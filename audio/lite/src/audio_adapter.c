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
 * @file audio_adapter.c
 *
 * @brief Implements the IAudioAdapter interface of the lite audio HDI
 *        (IDL generated contract).
 *
 * The adapter creates and destroys the render/capture instances (four
 * render paths MUSIC / NOTIFY / MODEM / VOIP and four capture paths COMMON /
 * ASSIST / MODEM / VOIP, the MODEM / VOIP paths carrying the call scenarios),
 * records the global adapter settings (microphone mute, audio mode) and
 * reports the capability bitmaps. The call path routing
 * follows the AudioTypes.idl RenderInstanceId / CaptureInstanceId contract:
 * a music class stream selects MUSIC, a prompt class stream selects NOTIFY
 * (PCM / WAV / SBC only), VOICE_CALL + IN_CALL selects MODEM,
 * VOICE_COMMUNICATION + IN_COMMUNICATION selects VOIP, and a call type
 * with a mismatched mode is rejected. MUSIC / MODEM / VOIP are mutually
 * exclusive while NOTIFY plays concurrently; the four capture instances
 * are fully mutually exclusive. The format support is guaranteed by the
 * caller through the capability queries; unknown formats fall back to PCM.
 */

#include <string.h>
#include <securec.h>

#include "hdf_log.h"

#include "audio_service.h"
#include "audio_hal_api.h"

#define HDF_LOG_TAG audio_hdi_adapter

/* Encode capability bitmap: PCM, MP3, AAC, OPUS, WAV. */
#define ENCODE_CAPABILITY_BITMAP 0x8F
/* Decode capability bitmap: PCM, MP3, AAC, OPUS, SBC, FLAC, WAV, ALAC. */
#define DECODE_CAPABILITY_BITMAP 0x3DF

static struct AudioHdiState *GetState(void)
{
    return AudioHdiGetState();
}

/* NOTIFY path format restriction: PCM / WAV / SBC only. */
static bool IsNotifyFormat(enum AudioFormat format)
{
    return format == AUDIO_FORMAT_TYPE_PCM || format == AUDIO_FORMAT_TYPE_WAV ||
        format == AUDIO_FORMAT_TYPE_SBC;
}

/* Sampling attribute bounds (P2 fix: named instead of inline magic numbers). */
#define AUDIO_ATTR_SAMPLE_RATE_MAX 48000
#define AUDIO_ATTR_CHANNEL_COUNT_MAX 2

/* The attrs fields validated at creation: the type / source selects the
 * path, the sampling fields must be non zero and in a sane range. */
static bool IsValidAttrs(const struct AudioSampleAttributes *attrs)
{
    if (attrs->sampleRate == 0 || attrs->sampleRate > AUDIO_ATTR_SAMPLE_RATE_MAX ||
        attrs->channelCount == 0 || attrs->channelCount > AUDIO_ATTR_CHANNEL_COUNT_MAX) {
        return false;
    }
    if (attrs->bitDepth != 8 && attrs->bitDepth != 16 && attrs->bitDepth != 24 && attrs->bitDepth != 32) {
        return false;
    }
    return true;
}

uint32_t AudioHdiMapFormatToHal(enum AudioFormat format)
{
    switch (format) {
        case AUDIO_FORMAT_TYPE_PCM:
            return AUDIO_HAL_FORMAT_PCM;
        case AUDIO_FORMAT_TYPE_MP3:
            return AUDIO_HAL_FORMAT_MP3;
        case AUDIO_FORMAT_TYPE_AAC:
            return AUDIO_HAL_FORMAT_AAC;
        case AUDIO_FORMAT_TYPE_OPUS:
            return AUDIO_HAL_FORMAT_OPUS;
        case AUDIO_FORMAT_TYPE_SBC:
            return AUDIO_HAL_FORMAT_SBC;
        case AUDIO_FORMAT_TYPE_MSBC:
            return AUDIO_HAL_FORMAT_MSBC;
        case AUDIO_FORMAT_TYPE_FLAC:
            return AUDIO_HAL_FORMAT_FLAC;
        case AUDIO_FORMAT_TYPE_WAV:
            return AUDIO_HAL_FORMAT_WAV;
        case AUDIO_FORMAT_TYPE_AMRWB:
            return AUDIO_HAL_FORMAT_AMRWB;
        case AUDIO_FORMAT_TYPE_ALAC:
            return AUDIO_HAL_FORMAT_ALAC;
        default:
            HDF_LOGE("%{public}s: unsupported format %{public}d, fallback to PCM", __func__, (int)format);
            return AUDIO_HAL_FORMAT_PCM;
    }
}

static int32_t AdapterInitAllPorts(struct IAudioAdapter *self)
{
    (void)self;
    /* The ports are fixed; this HDI layer does no capability enumeration. */
    return HDI_SUCCESS;
}

static int32_t AdapterGetEncodeCapability(struct IAudioAdapter *self, uint32_t *capability)
{
    (void)self;
    if (capability == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    *capability = ENCODE_CAPABILITY_BITMAP;
    return HDI_SUCCESS;
}

static int32_t AdapterGetDecodeCapability(struct IAudioAdapter *self, uint32_t *capability)
{
    (void)self;
    if (capability == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    *capability = DECODE_CAPABILITY_BITMAP;
    return HDI_SUCCESS;
}

/* Render path selection (RenderInstanceId contract):
 *   VOICE_CALL + IN_CALL -> MODEM; VOICE_COMMUNICATION + IN_COMMUNICATION ->
 *   VOIP; a call type with a mismatched mode is rejected; MUSIC -> MUSIC;
 *   every other type -> NOTIFY (PCM / WAV / SBC only). */
static int32_t SelectRenderPath(const struct AudioSampleAttributes *attrs, enum AudioMode mode, uint32_t *id)
{
    switch (attrs->type) {
        case HDI_STREAM_VOICE_CALL:
            if (mode != HDI_AUDIO_MODE_IN_CALL) {
                return HDI_ERR_INVALID_PARAM;
            }
            *id = RENDER_ID_MODEM;
            return HDI_SUCCESS;
        case HDI_STREAM_VOICE_COMMUNICATION:
            if (mode != HDI_AUDIO_MODE_IN_COMMUNICATION) {
                return HDI_ERR_INVALID_PARAM;
            }
            *id = RENDER_ID_VOIP;
            return HDI_SUCCESS;
        case HDI_STREAM_MUSIC:
            *id = RENDER_ID_MUSIC;
            return HDI_SUCCESS;
        default:
            if (!IsNotifyFormat(attrs->format)) {
                return HDI_ERR_INVALID_PARAM;
            }
            *id = RENDER_ID_NOTIFY;
            return HDI_SUCCESS;
    }
}

static int32_t AdapterCreateRender(struct IAudioAdapter *self, const struct AudioDeviceDescriptor *desc,
    const struct AudioSampleAttributes *attrs, struct IAudioRender **render, uint32_t *renderId)
{
    (void)self;
    if (attrs == NULL || render == NULL || renderId == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    struct AudioHdiState *state = GetState();
    if (!state->loaded) {
        return HDI_FAILURE;
    }
    if (!IsValidAttrs(attrs)) {
        return HDI_ERR_INVALID_PARAM;
    }
    uint32_t id;
    int32_t ret = SelectRenderPath(attrs, state->mode, &id);
    if (ret != HDI_SUCCESS) {
        HDF_LOGE("%{public}s: render path selection failed, type=%d mode=%d ret=%d",
            __func__, (int)attrs->type, (int)state->mode, ret);
        return ret;
    }
    if (id == RENDER_ID_NOTIFY) {
        /* NOTIFY plays concurrently with any other path. */
        if (state->renders[RENDER_ID_NOTIFY].used) {
            return HDI_ERR_BUSY;
        }
    } else {
        /* MUSIC / MODEM / VOIP are mutually exclusive and single instance. */
        if (state->renders[RENDER_ID_MUSIC].used || state->renders[RENDER_ID_MODEM].used ||
            state->renders[RENDER_ID_VOIP].used) {
            return HDI_ERR_BUSY;
        }
    }
    struct RenderHdiContext *ctx = &state->renders[id];
    (void)memset_s(ctx, sizeof(struct RenderHdiContext), 0, sizeof(struct RenderHdiContext));
    ctx->used = true;
    ctx->state = RENDER_HDI_STATE_IDLE;
    ctx->attrs = *attrs;
    if ((int)ctx->attrs.format > (int)AUDIO_FORMAT_TYPE_ALAC || (int)ctx->attrs.format < 0) {
        /* Unknown format falls back to PCM (NOTIFY is rejected above). */
        ctx->attrs.format = AUDIO_FORMAT_TYPE_PCM;
    }
    if (desc != NULL) {
        ctx->desc = *desc;
        ctx->hasDesc = true;
    }
    ctx->volume = 1.0;
    ctx->volumeLevel = AUDIO_HDI_VOLUME_MAX;
    ctx->savedVolumeLevel = AUDIO_HDI_VOLUME_MAX;
    ctx->mute = false;
    *render = AudioRenderImplGetInstance();
    *renderId = id;
    return HDI_SUCCESS;
}

static int32_t AdapterDestroyRender(struct IAudioAdapter *self, uint32_t renderId)
{
    (void)self;
    if (renderId >= RENDER_ID_MAX) {
        return HDI_ERR_INVALID_PARAM;
    }
    struct AudioHdiState *state = GetState();
    struct RenderHdiContext *ctx = &state->renders[renderId];
    if (!ctx->used) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (ctx->callbackRegistered) {
        if (renderId == RENDER_ID_MUSIC) {
            (void)AUDIO_UnregisterMusicReplyCallback();
        } else if (renderId == RENDER_ID_NOTIFY) {
            (void)AUDIO_UnregisterNotifyReplyCallback();
        }
        /* MODEM / VOIP never register a HAL callback. */
    }
    (void)memset_s(ctx, sizeof(struct RenderHdiContext), 0, sizeof(struct RenderHdiContext));
    return HDI_SUCCESS;
}

/* Capture path selection (CaptureInstanceId contract): VOICE_RECOGNITION
 * -> ASSIST; VOICE_CALL + IN_CALL -> MODEM; VOICE_COMMUNICATION +
 * IN_COMMUNICATION -> VOIP; every other source -> COMMON. A call type with
 * a mismatched mode is rejected. */
static int32_t SelectCapturePath(const struct AudioSampleAttributes *attrs, enum AudioMode mode, uint32_t *id)
{
    switch (attrs->source) {
        case HDI_SOURCE_VOICE_RECOGNITION:
            *id = CAPTURE_ID_ASSIST;
            return HDI_SUCCESS;
        case HDI_SOURCE_VOICE_CALL:
            if (mode != HDI_AUDIO_MODE_IN_CALL) {
                return HDI_ERR_INVALID_PARAM;
            }
            *id = CAPTURE_ID_MODEM;
            return HDI_SUCCESS;
        case HDI_SOURCE_VOICE_COMMUNICATION:
            if (mode != HDI_AUDIO_MODE_IN_COMMUNICATION) {
                return HDI_ERR_INVALID_PARAM;
            }
            *id = CAPTURE_ID_VOIP;
            return HDI_SUCCESS;
        default:
            *id = CAPTURE_ID_COMMON;
            return HDI_SUCCESS;
    }
}

static int32_t AdapterCreateCapture(struct IAudioAdapter *self, const struct AudioDeviceDescriptor *desc,
    const struct AudioSampleAttributes *attrs, struct IAudioCapture **capture, uint32_t *captureId)
{
    (void)self;
    if (attrs == NULL || capture == NULL || captureId == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    struct AudioHdiState *state = GetState();
    if (!state->loaded) {
        return HDI_FAILURE;
    }
    if (!IsValidAttrs(attrs)) {
        return HDI_ERR_INVALID_PARAM;
    }
    uint32_t id;
    int32_t ret = SelectCapturePath(attrs, state->mode, &id);
    if (ret != HDI_SUCCESS) {
        HDF_LOGE("%{public}s: capture path selection failed, source=%d mode=%d ret=%d",
            __func__, (int)attrs->source, (int)state->mode, ret);
        return ret;
    }
    /* The four capture instances are fully mutually exclusive. */
    for (uint32_t i = 0; i < CAPTURE_ID_MAX; i++) {
        if (state->captures[i].used) {
            return HDI_ERR_BUSY;
        }
    }
    struct CaptureHdiContext *ctx = &state->captures[id];
    (void)memset_s(ctx, sizeof(struct CaptureHdiContext), 0, sizeof(struct CaptureHdiContext));
    ctx->used = true;
    ctx->state = CAPTURE_HDI_STATE_IDLE;
    ctx->attrs = *attrs;
    if ((int)ctx->attrs.format > (int)AUDIO_FORMAT_TYPE_ALAC || (int)ctx->attrs.format < 0) {
        ctx->attrs.format = AUDIO_FORMAT_TYPE_PCM;
    }
    if (desc != NULL) {
        ctx->desc = *desc;
        ctx->hasDesc = true;
    }
    *capture = AudioCaptureImplGetInstance();
    *captureId = id;
    return HDI_SUCCESS;
}

static int32_t AdapterDestroyCapture(struct IAudioAdapter *self, uint32_t captureId)
{
    (void)self;
    if (captureId >= CAPTURE_ID_MAX) {
        return HDI_ERR_INVALID_PARAM;
    }
    struct AudioHdiState *state = GetState();
    struct CaptureHdiContext *ctx = &state->captures[captureId];
    if (!ctx->used) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (ctx->callbackRegistered) {
        if (captureId == CAPTURE_ID_COMMON) {
            (void)AUDIO_UnregisterCommonRecordReplyCallback();
        } else if (captureId == CAPTURE_ID_ASSIST) {
            (void)AUDIO_UnregisterAssistReplyCallback();
        }
        /* MODEM / VOIP never register a HAL callback. */
    }
    (void)memset_s(ctx, sizeof(struct CaptureHdiContext), 0, sizeof(struct CaptureHdiContext));
    return HDI_SUCCESS;
}

static int32_t AdapterSetMicMute(struct IAudioAdapter *self, bool mute)
{
    (void)self;
    GetState()->micMute = mute;
    return HDI_SUCCESS;
}

static int32_t AdapterGetMicMute(struct IAudioAdapter *self, bool *mute)
{
    (void)self;
    if (mute == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    *mute = GetState()->micMute;
    return HDI_SUCCESS;
}

static int32_t AdapterSetMode(struct IAudioAdapter *self, enum AudioMode mode)
{
    (void)self;
    if (mode < HDI_AUDIO_MODE_NORMAL || mode >= HDI_AUDIO_MODE_MAX) {
        return HDI_ERR_INVALID_PARAM;
    }
    GetState()->mode = mode;
    return HDI_SUCCESS;
}

static int32_t AdapterUpdateAudioRoute(struct IAudioAdapter *self)
{
    (void)self;
    /* Placeholder: the parameter model and the routing scope are pending,
     * no route is changed for now. */
    return HDI_SUCCESS;
}

static int32_t AdapterGetVersion(struct IAudioAdapter *self, uint32_t *majorVer, uint32_t *minorVer)
{
    (void)self;
    if (majorVer == NULL || minorVer == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    *majorVer = IAUDIO_ADAPTER_MAJOR_VERSION;
    *minorVer = IAUDIO_ADAPTER_MINOR_VERSION;
    return HDI_SUCCESS;
}

struct IAudioAdapter *AudioHdiGetAdapter(void)
{
    static struct IAudioAdapter adapter;
    static bool inited = false;
    if (!inited) {
        adapter.InitAllPorts = AdapterInitAllPorts;
        adapter.GetEncodeCapability = AdapterGetEncodeCapability;
        adapter.GetDecodeCapability = AdapterGetDecodeCapability;
        adapter.CreateRender = AdapterCreateRender;
        adapter.DestroyRender = AdapterDestroyRender;
        adapter.CreateCapture = AdapterCreateCapture;
        adapter.DestroyCapture = AdapterDestroyCapture;
        adapter.SetMicMute = AdapterSetMicMute;
        adapter.GetMicMute = AdapterGetMicMute;
        adapter.SetMode = AdapterSetMode;
        adapter.UpdateAudioRoute = AdapterUpdateAudioRoute;
        adapter.GetVersion = AdapterGetVersion;
        inited = true;
    }
    return &adapter;
}

struct IAudioAdapter *AudioAdapterImplGetInstance(void)
{
    return AudioHdiGetAdapter();
}

void AudioAdapterImplRelease(struct IAudioAdapter *instance)
{
    (void)instance;
}
