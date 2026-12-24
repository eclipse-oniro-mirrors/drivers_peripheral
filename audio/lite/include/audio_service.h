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
 * @file audio_service.h
 *
 * @brief Internal context and service objects of the lite audio HDI adapter.
 *
 * The adapter implements the IDL generated lite HDI interfaces
 * (ohos.hdi.audio.v6_2.lite.v1_0, headers produced by hdi-gen into the gen
 * directory) on top of the SoC audio HAL (audio_hal_api.h). The layout
 * follows the HAL-side design: one global state shared by the manager /
 * adapter / render / capture objects, four render instances (MUSIC, NOTIFY
 * and the MODEM / VOIP call paths) and four capture
 * instances (COMMON, ASSIST, MODEM, VOIP). The error codes, the instance
 * ids and the buffer limits come from the generated audio_types.h (enum
 * AudioHdiRetCode / RenderInstanceId / CaptureInstanceId / AudioHdiLimit).
 */

#ifndef AUDIO_HDI_SERVICE_H
#define AUDIO_HDI_SERVICE_H

#include <stdbool.h>
#include <stdint.h>

#include "v1_0/iaudio_adapter.h"
#include "v1_0/iaudio_callback.h"
#include "v1_0/iaudio_capture.h"
#include "v1_0/iaudio_manager.h"
#include "v1_0/iaudio_render.h"

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* ---- IAudioTranscoder: single-instance accelerator path ----
 * Not defined in the IDL; the adapter declares it here directly (the
 * v1 legacy headers included by the upper layers define the same type
 * names as the IDL generated ones, so a separate IDL interface cannot
 * coexist with them in one translation unit). The pattern mirrors the
 * other IAudio* interfaces: a function pointer table returned by
 * AudioTranscoderImplGetInstance. */
#define IAUDIO_TRANSCODER_MAJOR_VERSION 1
#define IAUDIO_TRANSCODER_MINOR_VERSION 0

/** Callback command codes of the transcoder path (SDD 20261029539472). */
enum AudioTranscoderCallbackCmd {
    HDI_CMD_TRANSCODE_DATA = 24,  /**< Transcoded upstream bytes pushed */
    HDI_CMD_TRANSCODE_ERROR = 25, /**< Accelerator failure (int32 payload) */
};

struct IAudioTranscoder {
    int32_t (*QuerySupport)(struct IAudioTranscoder *self,
        uint32_t inputFormat, uint32_t outputFormat, int32_t *supported);
    int32_t (*Open)(struct IAudioTranscoder *self,
        uint32_t inputFormat, uint32_t outputFormat, uint32_t sampleRate,
        uint32_t channelCount, uint32_t bitRate);
    int32_t (*Close)(struct IAudioTranscoder *self);
    int32_t (*Start)(struct IAudioTranscoder *self);
    int32_t (*Stop)(struct IAudioTranscoder *self);
    int32_t (*WriteDownstream)(struct IAudioTranscoder *self,
        const uint8_t *data, uint32_t size);
    int32_t (*RegCallback)(struct IAudioTranscoder *self,
        struct IAudioCallback *callbackObj);
    int32_t (*GetVersion)(struct IAudioTranscoder *self,
        uint32_t *majorVer, uint32_t *minorVer);
};

/* Context of the transcoder instance (single-instance accelerator path). */
typedef struct TranscoderHdiContext {
    bool opened;
    bool running;
    struct IAudioCallback *callback;
    bool callbackRegistered;
} TranscoderHdiContext;

/* Render data stream state, updated by the reply wrappers. */
enum RenderHdiState {
    RENDER_HDI_STATE_IDLE = 0,
    RENDER_HDI_STATE_STARTING,
    RENDER_HDI_STATE_STARTED,
    RENDER_HDI_STATE_STOPPING,
    RENDER_HDI_STATE_STOPPED,
    RENDER_HDI_STATE_PLAY_DONE,
    RENDER_HDI_STATE_PLAY_ABNORMAL,
};

/* Capture data stream state, updated by the reply wrappers. */
enum CaptureHdiState {
    CAPTURE_HDI_STATE_IDLE = 0,
    CAPTURE_HDI_STATE_STARTING,
    CAPTURE_HDI_STATE_STARTED,
    CAPTURE_HDI_STATE_STOPPING,
    CAPTURE_HDI_STATE_STOPPED,
};

/* Context of one render instance (MUSIC / NOTIFY carry the media paths,
 * MODEM and VOIP carry the call paths). */
struct RenderHdiContext {
    bool used;
    enum RenderHdiState state;
    struct AudioSampleAttributes attrs;
    struct AudioDeviceDescriptor desc;
    bool hasDesc;
    struct IAudioCallback *callback;
    bool callbackRegistered;

    uint8_t volumeLevel;      /* current level sent to the HAL (0..15) */
    uint8_t savedVolumeLevel; /* level restored on unmute (0..15) */
    float volume;             /* upper-layer volume (0.0..1.0) */
    bool mute;

    uint32_t pendingBitmap; /* accumulated bitmap of the current data window */
    uint32_t serialNum;     /* serial of the next packet in the current window */
};

/* Context of one capture instance (COMMON / ASSIST carry the record paths;
 * the MODEM mute is applied through the modem call mute, and the VOIP
 * callback is saved for the render side wrapper to forward the DATA
 * events). */
struct CaptureHdiContext {
    bool used;
    enum CaptureHdiState state;
    struct AudioSampleAttributes attrs;
    struct AudioDeviceDescriptor desc;
    bool hasDesc;
    struct IAudioCallback *callback;
    bool callbackRegistered;
    bool mute;
};

/* Global adapter state shared by every interface object. */
struct AudioHdiState {
    bool loaded;
    enum AudioMode mode;
    bool micMute;
    struct RenderHdiContext renders[RENDER_ID_MAX];
    struct CaptureHdiContext captures[CAPTURE_ID_MAX];
};

/* Returns the global adapter state singleton. */
struct AudioHdiState *AudioHdiGetState(void);

/* Maps the HDI audio format to the HAL format value (audio_hal_api.h). */
uint32_t AudioHdiMapFormatToHal(enum AudioFormat format);

/*
 * Reply wrappers registered to the HAL. They convert the HAL replies into
 * AudioCallbackCmd events and forward them to the registered upper callback.
 */
void AudioHdiMusicReply(void *user, uint32_t msgId, const uint8_t *payload, uint32_t payloadLen);
void AudioHdiNotifyReply(void *user, uint32_t msgId, const uint8_t *payload, uint32_t payloadLen);
void AudioHdiCommonRecordReply(void *user, uint32_t msgId, const uint8_t *payload, uint32_t payloadLen);
void AudioHdiAssistReply(void *user, uint32_t msgId, const uint8_t *payload, uint32_t payloadLen);

/* Clears all render/capture contexts and unregisters every HAL reply callback. */
void AudioHdiCleanupAll(void);

/* ---- passthrough entry points (consumed by the upper service layers) ----
 * The audio_lite engine and the future passthrough consumers link the
 * library directly and obtain the interface objects through these exports.
 * They mirror the camera_service.h pattern (a single header declaring all
 * entry points). Previously these were only defined in the four service
 * .c files with no shared declaration, forcing consumers to write manual
 * extern declarations (see audio_renderer_engine.cpp:49).
 * The interface singletons are reached through these exports only; the
 * internal AudioHdiGet* getters stay private to the adapter sources. */
struct IAudioManager *AudioManagerImplGetInstance(void);
void AudioManagerImplRelease(struct IAudioManager *instance);
struct IAudioAdapter *AudioAdapterImplGetInstance(void);
void AudioAdapterImplRelease(struct IAudioAdapter *instance);
struct IAudioRender *AudioRenderImplGetInstance(void);
void AudioRenderImplRelease(struct IAudioRender *instance);
struct IAudioCapture *AudioCaptureImplGetInstance(void);
void AudioCaptureImplRelease(struct IAudioCapture *instance);
struct IAudioTranscoder *AudioTranscoderImplGetInstance(void);
void AudioTranscoderImplRelease(struct IAudioTranscoder *instance);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* AUDIO_HDI_SERVICE_H */
