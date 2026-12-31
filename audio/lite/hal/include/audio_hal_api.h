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
 * @file audio_hal_api.h
 *
 * @brief Declares the SoC-side HAL contract of the lite audio HDI adapter.
 *
 * The lite audio HDI adapter (drivers/peripheral/audio/lite) implements the passthrough HDI
 * interfaces IAudioManager/IAudioAdapter/IAudioRender/IAudioCapture (ohos.hdi.audio.lite.v1_0)
 * on top of these functions. The HAL hardware implementation is provided by device/soc.
 *
 * Model: the render paths are pull models. Start/Write submit requests, and the HAL reports
 * results asynchronously through the registered reply callbacks (window bitmap, data request,
 * play done, progress). The capture paths are push models: the HAL pushes captured audio
 * bytes through the record data reply. All reply callbacks run in a HAL-internal thread:
 * the payload is valid only during the callback.
 */

#ifndef AUDIO_LITE_HAL_API_H
#define AUDIO_LITE_HAL_API_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* HAL volume level range of the render paths. */
#define AUDIO_HAL_VOLUME_MAX 15

/* Audio formats carried by the render paths (same order as the HDI AudioFormat). */
enum AudioHalFormat {
    AUDIO_HAL_FORMAT_PCM = 0,
    AUDIO_HAL_FORMAT_MP3 = 1,
    AUDIO_HAL_FORMAT_AAC = 2,
    AUDIO_HAL_FORMAT_OPUS = 3,
    AUDIO_HAL_FORMAT_SBC = 4,
    AUDIO_HAL_FORMAT_MSBC = 5,
    AUDIO_HAL_FORMAT_FLAC = 6,
    AUDIO_HAL_FORMAT_WAV = 7,
    AUDIO_HAL_FORMAT_AMRWB = 8,
    AUDIO_HAL_FORMAT_ALAC = 9,
};

/* Reply message ids reported through the reply callbacks. */
enum AudioHalReplyMsgId {
    AUDIO_HAL_REPLY_INVALID = 0,
    AUDIO_HAL_REPLY_START = 1,       /* payload: uint16 result, 0 = success */
    AUDIO_HAL_REPLY_STOP = 2,         /* payload: uint16 result, 0 = success */
    AUDIO_HAL_REPLY_DATA_REQUEST = 3, /* no payload: the renderer may push the next window */
    AUDIO_HAL_REPLY_BITMAP = 4,       /* payload: uint32 bitmap of the current window */
    AUDIO_HAL_REPLY_PROGRESS = 5,     /* payload: uint64 played bytes */
    AUDIO_HAL_REPLY_PLAY_DONE = 6,    /* payload: uint16 playDone flag */
    AUDIO_HAL_REPLY_PLAY_ABNORMAL = 7, /* payload: none, playback failed */
    AUDIO_HAL_REPLY_RECORD_DATA = 8,  /* payload: captured audio bytes */
    AUDIO_HAL_REPLY_TRANSCODE_DATA = 9, /* payload: transcoded upstream bytes */
    AUDIO_HAL_REPLY_TRANSCODE_ERROR = 10, /* payload: int32 error code of the accelerator */
};

/**
 * @brief Reply callback of one render/capture path.
 *
 * @param user indicates the private data registered with the callback.
 * @param msgId indicates the reply message id (enum AudioHalReplyMsgId).
 * @param payload indicates the reply payload bytes, valid only during the callback.
 * @param payloadLen indicates the payload size in bytes, 0 means no payload.
 */
typedef void (*AudioHalReplyCallback)(void *user, uint32_t msgId, const uint8_t *payload,
    uint32_t payloadLen);

/* ======================= render: music path ======================= */

int32_t AUDIO_PlayStart(uint32_t format, uint32_t sampleRate, uint32_t channelCount, uint32_t bitDepth,
    uint32_t actualTime, uint32_t extraSize, const uint32_t *extraData);
int32_t AUDIO_PlayStop(void);
int32_t AUDIO_PlayStatusQuery(void);
/* Writes one packet (at most 2940 bytes) of the current data window. */
int32_t AUDIO_PlayWriteData(const uint8_t *data, uint32_t size, uint32_t serialNum, bool lastBlock);
/* Submits the accumulated window bitmap; bit n marks the packet with serialNum % 32 == n. */
int32_t AUDIO_PlaySubmitBitmap(uint32_t bitmap);
int32_t AUDIO_PlaySetVolume(uint8_t level);
int32_t AUDIO_PlayGetVolume(uint8_t *level);
int32_t AUDIO_RegisterMusicReplyCallback(AudioHalReplyCallback callback, void *user);
int32_t AUDIO_UnregisterMusicReplyCallback(void);

/* ======================= render: notify path ======================= */

int32_t AUDIO_NotifyStart(uint32_t format, uint32_t sampleRate, uint32_t channelCount, uint32_t bitDepth,
    uint32_t actualTime, uint32_t extraSize, const uint32_t *extraData);
int32_t AUDIO_NotifyStop(void);
int32_t AUDIO_NotifyStatusQuery(void);
int32_t AUDIO_NotifyWriteData(const uint8_t *data, uint32_t size, uint32_t serialNum, bool lastBlock);
int32_t AUDIO_NotifySubmitBitmap(uint32_t bitmap);
int32_t AUDIO_NotifySetVolume(uint8_t level);
int32_t AUDIO_NotifyGetVolume(uint8_t *level);
int32_t AUDIO_RegisterNotifyReplyCallback(AudioHalReplyCallback callback, void *user);
int32_t AUDIO_UnregisterNotifyReplyCallback(void);

/* ======================= capture: common record path ======================= */

int32_t AUDIO_CommonRecordStart(uint32_t format, uint32_t sampleRate, uint32_t channelCount, uint32_t bitDepth,
    uint32_t actualTime, uint32_t extraSize, const uint32_t *extraData);
int32_t AUDIO_CommonRecordStop(void);
int32_t AUDIO_RegisterCommonRecordReplyCallback(AudioHalReplyCallback callback, void *user);
int32_t AUDIO_UnregisterCommonRecordReplyCallback(void);

/* ======================= capture: assist path ======================= */

int32_t AUDIO_AssistStart(uint32_t format, uint32_t sampleRate, uint32_t channelCount, uint32_t bitDepth,
    uint32_t actualTime, uint32_t extraSize, const uint32_t *extraData);
int32_t AUDIO_AssistStop(void);
int32_t AUDIO_RegisterAssistReplyCallback(AudioHalReplyCallback callback, void *user);
int32_t AUDIO_UnregisterAssistReplyCallback(void);

/* ======================= render: modem call path ======================= */

int32_t AUDIO_ModemPhoneStart(uint32_t format, uint32_t sampleRate, uint32_t channelCount, uint32_t bitDepth,
    uint32_t actualTime, uint32_t extraSize, const uint32_t *extraData);
int32_t AUDIO_ModemPhoneStop(void);
int32_t AUDIO_ModemPhoneSetVolume(uint8_t level);

/* ======================= capture: modem call path ======================= */

int32_t AUDIO_ModemPhoneSetMute(bool mute);

/* ======================= render: voip call path ======================= */

int32_t AUDIO_VoipStart(uint32_t format, uint32_t sampleRate, uint32_t channelCount, uint32_t bitDepth,
    uint32_t actualTime, uint32_t extraSize, const uint32_t *extraData);
int32_t AUDIO_VoipStop(void);

/* ======================= transcode: MCU/DSP accelerator path ======================= */

/*
 * Single instance accelerator path (SDD 20261029539472): downstream carries
 * the AP input bytes, upstream transcoded bytes are pushed through the
 * registered reply callback (AUDIO_HAL_REPLY_TRANSCODE_DATA, payload valid
 * only during the callback) and accelerator failures are reported through
 * AUDIO_HAL_REPLY_TRANSCODE_ERROR. The formats use the AudioHalFormat values.
 */

/* Returns 1 when the pair is supported, 0 when not, negative on error. */
int32_t AUDIO_TranscodeQuerySupport(uint32_t inputFormat, uint32_t outputFormat);
int32_t AUDIO_TranscodeOpen(uint32_t inputFormat, uint32_t outputFormat, uint32_t sampleRate,
    uint32_t channelCount, uint32_t bitRate);
int32_t AUDIO_TranscodeClose(void);
int32_t AUDIO_TranscodeStart(void);
int32_t AUDIO_TranscodeStop(void);
int32_t AUDIO_TranscodeWriteDownstream(const uint8_t *data, uint32_t size);
int32_t AUDIO_RegisterTranscodeReplyCallback(AudioHalReplyCallback callback, void *user);
int32_t AUDIO_UnregisterTranscodeReplyCallback(void);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* AUDIO_LITE_HAL_API_H */
