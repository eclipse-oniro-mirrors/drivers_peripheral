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
 * @file audio_common.c
 *
 * @brief Global state and reply wrappers of the lite audio HDI adapter.
 *
 * The reply wrappers convert the HAL replies into AudioCallbackCmd events
 * and forward them to the registered IAudioCallback objects (IDL
 * generated callback interface form).
 */

#include <string.h>

#include "hdf_log.h"

#include "audio_service.h"
#include "audio_hal_api.h"

#define HDF_LOG_TAG audio_hdi

static struct AudioHdiState g_audioHdiState;

struct AudioHdiState *AudioHdiGetState(void)
{
    return &g_audioHdiState;
}

/* Forwards one event to the upper callback of an instance. The payload is
 * owned by the driver and released after the callback returns, so the
 * receiver must copy it (AudioTypes.idl contract). */
static void ForwardEvent(struct IAudioCallback *callback, uint16_t cmdId,
    const uint8_t *payload, uint32_t payloadLen)
{
    if (callback == NULL || callback->OnEventNotify == NULL) {
        return;
    }
    (void)callback->OnEventNotify(callback, cmdId, payload, payloadLen);
}

static void HandleStartReply(struct RenderHdiContext *ctx, uint16_t cmdOk, uint16_t cmdFail,
    const uint8_t *payload, uint32_t payloadLen)
{
    uint16_t result = 0;
    if (payloadLen >= sizeof(uint16_t)) {
        result = (uint16_t)(payload[0] | ((uint16_t)payload[1] << 8)); /* little endian */
    }
    if (result == 0) {
        ctx->state = RENDER_HDI_STATE_STARTED;
        ForwardEvent(ctx->callback, cmdOk, NULL, 0);
    } else {
        ctx->state = RENDER_HDI_STATE_IDLE;
        ForwardEvent(ctx->callback, cmdFail, NULL, 0);
    }
}

static void HandleCaptureStartReply(struct CaptureHdiContext *ctx, uint16_t cmdOk,
    const uint8_t *payload, uint32_t payloadLen)
{
    uint16_t result = 0;
    if (payloadLen >= sizeof(uint16_t)) {
        result = (uint16_t)(payload[0] | ((uint16_t)payload[1] << 8)); /* little endian */
    }
    if (result == 0) {
        ctx->state = CAPTURE_HDI_STATE_STARTED;
    }
    ForwardEvent(ctx->callback, cmdOk, NULL, 0);
}

void AudioHdiMusicReply(void *user, uint32_t msgId, const uint8_t *payload, uint32_t payloadLen)
{
    struct RenderHdiContext *ctx = (struct RenderHdiContext *)user;
    if (ctx == NULL) {
        return;
    }
    switch (msgId) {
        case AUDIO_HAL_REPLY_START:
            HandleStartReply(ctx, HDI_CMD_MUSIC_START, 0, payload, payloadLen);
            break;
        case AUDIO_HAL_REPLY_STOP:
            ctx->state = RENDER_HDI_STATE_STOPPED;
            ForwardEvent(ctx->callback, HDI_CMD_MUSIC_STOP, NULL, 0);
            break;
        case AUDIO_HAL_REPLY_DATA_REQUEST:
            ForwardEvent(ctx->callback, HDI_CMD_MUSIC_DATA_REQUEST, NULL, 0);
            break;
        case AUDIO_HAL_REPLY_BITMAP:
            if (payloadLen >= sizeof(uint32_t)) {
                uint32_t bitmap = (uint32_t)payload[0] | ((uint32_t)payload[1] << 8) |
                    ((uint32_t)payload[2] << 16) | ((uint32_t)payload[3] << 24);
                struct AudioHdiBitmapReply reply = { .bitmap = bitmap };
                ForwardEvent(ctx->callback, HDI_CMD_MUSIC_BITMAP, (const uint8_t *)&reply, sizeof(reply));
            }
            break;
        case AUDIO_HAL_REPLY_PROGRESS:
            if (payloadLen >= sizeof(uint64_t)) {
                uint64_t playedBytes = 0;
                for (uint32_t i = 0; i < sizeof(uint64_t); i++) {
                    playedBytes |= ((uint64_t)payload[i]) << (8 * i); /* little endian */
                }
                /* P1 fix: zero division guard when the context is being
                 * cleaned up concurrently (attrs zeroed by Destroy). */
                uint32_t bytesPerSample = ctx->attrs.sampleRate * ctx->attrs.channelCount *
                    (ctx->attrs.bitDepth / 8);
                if (bytesPerSample == 0) {
                    break;
                }
                struct AudioTimeStamp stamp = {
                    .tvSec = (uint32_t)(playedBytes / bytesPerSample),
                    .tvNsec = 0,
                };
                ForwardEvent(ctx->callback, HDI_CMD_MUSIC_PROGRESS, (const uint8_t *)&stamp, sizeof(stamp));
            }
            break;
        case AUDIO_HAL_REPLY_PLAY_DONE:
            ctx->state = RENDER_HDI_STATE_PLAY_DONE;
            ForwardEvent(ctx->callback, HDI_CMD_MUSIC_PLAY_DONE, NULL, 0);
            break;
        case AUDIO_HAL_REPLY_PLAY_ABNORMAL:
            ctx->state = RENDER_HDI_STATE_PLAY_ABNORMAL;
            ForwardEvent(ctx->callback, HDI_CMD_MUSIC_PLAY_ABNORMAL, NULL, 0);
            break;
        default:
            break;
    }
}

void AudioHdiNotifyReply(void *user, uint32_t msgId, const uint8_t *payload, uint32_t payloadLen)
{
    struct RenderHdiContext *ctx = (struct RenderHdiContext *)user;
    if (ctx == NULL) {
        return;
    }
    switch (msgId) {
        case AUDIO_HAL_REPLY_START:
            HandleStartReply(ctx, HDI_CMD_NOTIFY_START, 0, payload, payloadLen);
            break;
        case AUDIO_HAL_REPLY_STOP:
            ctx->state = RENDER_HDI_STATE_STOPPED;
            ForwardEvent(ctx->callback, HDI_CMD_NOTIFY_STOP, NULL, 0);
            break;
        case AUDIO_HAL_REPLY_DATA_REQUEST:
            ForwardEvent(ctx->callback, HDI_CMD_NOTIFY_DATA_REQUEST, NULL, 0);
            break;
        case AUDIO_HAL_REPLY_BITMAP:
            if (payloadLen >= sizeof(uint32_t)) {
                uint32_t bitmap = (uint32_t)payload[0] | ((uint32_t)payload[1] << 8) |
                    ((uint32_t)payload[2] << 16) | ((uint32_t)payload[3] << 24);
                struct AudioHdiBitmapReply reply = { .bitmap = bitmap };
                ForwardEvent(ctx->callback, HDI_CMD_NOTIFY_BITMAP, (const uint8_t *)&reply, sizeof(reply));
            }
            break;
        case AUDIO_HAL_REPLY_PLAY_DONE:
            ctx->state = RENDER_HDI_STATE_PLAY_DONE;
            ForwardEvent(ctx->callback, HDI_CMD_NOTIFY_PLAY_DONE, NULL, 0);
            break;
        default:
            break;
    }
}

void AudioHdiCommonRecordReply(void *user, uint32_t msgId, const uint8_t *payload, uint32_t payloadLen)
{
    struct CaptureHdiContext *ctx = (struct CaptureHdiContext *)user;
    if (ctx == NULL) {
        return;
    }
    switch (msgId) {
        case AUDIO_HAL_REPLY_START:
            HandleCaptureStartReply(ctx, HDI_CMD_COMMON_RECORD_START, payload, payloadLen);
            break;
        case AUDIO_HAL_REPLY_STOP:
            ctx->state = CAPTURE_HDI_STATE_STOPPED;
            ForwardEvent(ctx->callback, HDI_CMD_COMMON_RECORD_STOP, NULL, 0);
            break;
        case AUDIO_HAL_REPLY_RECORD_DATA:
            ForwardEvent(ctx->callback, HDI_CMD_COMMON_RECORD_DATA, payload, payloadLen);
            break;
        default:
            break;
    }
}

void AudioHdiAssistReply(void *user, uint32_t msgId, const uint8_t *payload, uint32_t payloadLen)
{
    struct CaptureHdiContext *ctx = (struct CaptureHdiContext *)user;
    if (ctx == NULL) {
        return;
    }
    switch (msgId) {
        case AUDIO_HAL_REPLY_START:
            HandleCaptureStartReply(ctx, HDI_CMD_ASSIST_START, payload, payloadLen);
            break;
        case AUDIO_HAL_REPLY_STOP:
            ctx->state = CAPTURE_HDI_STATE_STOPPED;
            ForwardEvent(ctx->callback, HDI_CMD_ASSIST_STOP, NULL, 0);
            break;
        case AUDIO_HAL_REPLY_RECORD_DATA:
            ForwardEvent(ctx->callback, HDI_CMD_ASSIST_DATA, payload, payloadLen);
            break;
        default:
            break;
    }
}

void AudioHdiCleanupAll(void)
{
    /* P1 fix: unregister the HAL callbacks FIRST so no in flight reply can
     * observe a half cleaned context. The callbacks read attrs for the
     * PROGRESS computation; a torn read (zeroed sampleRate) previously
     * caused an integer division by zero crash. */
    (void)AUDIO_UnregisterMusicReplyCallback();
    (void)AUDIO_UnregisterNotifyReplyCallback();
    (void)AUDIO_UnregisterCommonRecordReplyCallback();
    (void)AUDIO_UnregisterAssistReplyCallback();
    for (uint32_t i = 0; i < RENDER_ID_MAX; i++) {
        g_audioHdiState.renders[i].callback = NULL;
        g_audioHdiState.renders[i].callbackRegistered = false;
        g_audioHdiState.renders[i].state = RENDER_HDI_STATE_IDLE;
        g_audioHdiState.renders[i].used = false;
    }
    for (uint32_t i = 0; i < CAPTURE_ID_MAX; i++) {
        g_audioHdiState.captures[i].callback = NULL;
        g_audioHdiState.captures[i].callbackRegistered = false;
        g_audioHdiState.captures[i].state = CAPTURE_HDI_STATE_IDLE;
        g_audioHdiState.captures[i].used = false;
    }
}
