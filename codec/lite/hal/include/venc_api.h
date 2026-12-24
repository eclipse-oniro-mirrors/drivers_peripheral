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
 * @addtogroup VencHal
 * @{
 *
 * @brief chip-independent video encode HAL interfaces.
 *
 * A caller drives one encode channel through the lifecycle below, then
 * exchanges data with the buffer interfaces in venc_hal_buffer_api.h:
 *
 *   HAL_VencInit
 *     -> HAL_VencCreate
 *     -> HAL_VencConfigure        (one-shot: standard/resolution/RC)
 *     -> HAL_VencPrepare
 *     -> HAL_VencStart
 *     -> HAL_VencPushBuffer       (input raw frame, venc_hal_buffer_api.h)
 *     -> HAL_VencAcquireBuffer / HAL_VencReleaseBuffer (output stream, venc_hal_buffer_api.h)
 *     -> HAL_VencStop / HAL_VencDestroy
 *   HAL_VencDeInit
 *
 * The input raw frame uses the unified GraphicFrame type
 * (graphic_frame.h), the same type rotated by the upper video service:
 * format is a pixel format and chunks[0] holds the Y plane.
 *
 * The encoded output stream uses the encoder-specific VencHalStream
 * (venc_hal_buffer_api.h): it wraps the shared buffer (which carries
 * standard and the stream packs in chunks[0..chunkCount-1]) and adds the
 * encoder-only NALU type and stream private data, so no encoder-only
 * field is added to GraphicFrame.
 */

/**
 * @file venc_hal_api.h
 *
 * @brief video encode HAL lifecycle, attribute and callback interfaces
 */

#ifndef VENC_HAL_API_H
#define VENC_HAL_API_H

#include <stdint.h>
#include <stdbool.h>
/* codec standard / pixel format / unified buffer type shared with the decoder */
#include "video_common.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

typedef enum {
    VENC_HAL_RC_MODE_CBR = 0,
    VENC_HAL_RC_MODE_VBR,
    VENC_HAL_RC_MODE_AVBR,
    VENC_HAL_RC_MODE_MAX
} VencHalRcMode;

typedef struct {
    enum GraphicFrameStandard standard;
    uint32_t picWidth;
    uint32_t picHeight;
    uint32_t srcFrameRate;
    uint32_t dstFrameRate;
} VencHalSceneInfo;

typedef struct {
    uint32_t bitRate;
    uint32_t statsTime;
} VencHalCbrAttr;

typedef struct {
    uint32_t maxBitRate;
    uint32_t statsTime;
} VencHalVbrAttr;

typedef struct {
    uint32_t maxBitRate;
    uint32_t statsTime;
} VencHalAvbrAttr;

/* one-shot channel + rate-control configuration (single-level struct) */
typedef struct {
    enum GraphicFrameStandard standard;
    enum GraphicFrameFormat pixelFormat;
    uint32_t picWidth;
    uint32_t picHeight;
    uint32_t srcFrameRate;
    uint32_t dstFrameRate;
    uint32_t gop;
    VencHalRcMode rcMode;
    union {
        VencHalCbrAttr cbrAttr;
        VencHalVbrAttr vbrAttr;
        VencHalAvbrAttr avbrAttr;
    };
} VencHalAttr;

/* ======================= capability query ======================= */
typedef struct {
    bool standardSupport[GRAPHIC_FRAME_STANDARD_MAX];  /* per-standard support (codec type) */
    bool rcModeSupport[VENC_HAL_RC_MODE_MAX];          /* per-RC-mode support */
    bool pixelFormatSupport[GRAPHIC_FRAME_FORMAT_MAX]; /* per-pixel-format support */
    VideoHalRange picWidthRange;                       /* supported picture width range */
    VideoHalRange picHeightRange;                      /* supported picture height range */
    VideoHalRange bitRateRange;                        /* supported bit rate range (kbps) */
    VideoHalRange frameRateRange;                      /* supported frame rate range (fps) */
    uint8_t maxChannels;                               /* supported max channels range */
} VencHalCapability;

/*
 * Lifecycle/control callback of one encode channel. Replaced by the shared
 * CodecHalCallback (video_hal_common.h): lifecycle state changes are
 * reported through onEvent with CodecHalEvent, where
 *   - id    = CODEC_HAL_EVENT_STATE_CHANGED
 *   - data1 = HalCbStateType (which lifecycle step)
 *   - data2 = the return value of that step
 */

typedef struct {
    enum GraphicFrameStandard standard;
    uint32_t curPicWidth;
    uint32_t curPicHeight;
    uint32_t statusSendFrameCnt;
    uint32_t statusFreeSendFrameCnt;
    uint32_t statusGetFrameCnt;
} VencStatus;

typedef enum {
    VENC_ERR_UNKNOWN = -100,
    VENC_ERR_NO_MEMORY,
    VENC_ERR_SERVICE_DIED,
    VENC_ERR_HANDEL_ERROR,
    VENC_ERR_INPUT_DATA_ERROR,
    VENC_ERR_PTR_NULL,
    VENC_ERR_DATA_FIND_FAIL,
    VENC_ERR_STATUS_ERROR,
    VENC_ERR_PARAMETER_ERROR,
    VENC_HAL_ERROR_MAX
} VencHalErrType;

/*
 * Control flow callback. Invoked after a control interface completes.
 * Replaced by CodecHalCallback.onEvent + CodecHalEvent (video_hal_common.h).
 */

/* ===== lifecycle interfaces ===== */

/**
 * @brief initialize the video encode HAL.
 *
 * Must be called once before any other encode interface.
 *
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencInit(void);

/**
 * @brief de-initialize the video encode HAL.
 *
 * All channels must be destroyed before this call.
 *
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencDeInit(void);

/**
 * @brief create one encode channel.
 *
 * @param handle [out] output channel handle, valid only on success.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencCreate(uint32_t *handle);

/**
 * @brief destroy the channel and release all of its resources.
 *
 * @param handle encode channel handle returned by HAL_VencCreate.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencDestroy(uint32_t handle);

/**
 * @brief one-shot channel configuration.
 *
 * Applies codec standard, picture size, pixel format, frame rate, GOP and
 * rate-control parameters together with a single call.
 *
 * @param handle encode channel handle.
 * @param attr encode configuration, see VencHalAttr.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencConfigure(uint32_t handle, const VencHalAttr *attr);

/**
 * @brief prepare the channel with the chip default configuration.
 *
 * Must be called after HAL_VencConfigure and before HAL_VencStart.
 *
 * @param handle encode channel handle.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencPrepare(uint32_t handle);

/**
 * @brief start the channel, making it ready to receive frames.
 *
 * @param handle encode channel handle.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencStart(uint32_t handle);

/**
 * @brief stop the channel.
 *
 * @param handle encode channel handle.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencStop(uint32_t handle);

/**
 * @brief flush all pending frames and streams of the channel.
 *
 * @param handle encode channel handle.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencFlush(uint32_t handle);

/**
 * @brief reset the channel to the prepared state.
 *
 * @param handle encode channel handle.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencReset(uint32_t handle);

/* ===== attribute interfaces ===== */

/**
 * @brief set the channel attributes at runtime.
 *
 * @param handle encode channel handle.
 * @param attr new channel attributes.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencSetAttr(uint32_t handle, const VencHalAttr *attr);

/**
 * @brief get the current channel attributes.
 *
 * @param handle encode channel handle.
 * @param attr [out] current channel attributes.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencGetAttr(uint32_t handle, VencHalAttr *attr);

/**
 * @brief get the running status of the channel.
 *
 * @param handle encode channel handle.
 * @param status [out] status counters and current parameters.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencGetStatus(uint32_t handle, VencStatus *status);

/* ===== capability query interfaces ===== */

/**
 * @brief query the encode capabilities of the current chip.
 *
 * @param capability [out] supported standards, RC modes, pixel formats and ranges.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencQueryCapability(VencHalCapability *capability);

/* ===== control flow callback interfaces ===== */

/**
 * @brief register the callbacks of the channel.
 *
 * Registers the shared CodecHalCallback set (video_hal_common.h). Lifecycle
 * state changes are reported through onEvent with a CodecHalEvent
 * (id = CODEC_HAL_EVENT_STATE_CHANGED, data1 = HalCbStateType, data2 =
 * return value); the reusable input frame is reported through onEvent with
 * CODEC_HAL_EVENT_BUFFER_AVAILABLE. Any callback may be NULL.
 *
 * @param handle encode channel handle.
 * @param callback callback set, all members NULL to unregister.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencRegisterCallback(uint32_t handle, CodecHalCallback callback);

/* ===== extension interfaces ===== */

/**
 * @brief request an IDR frame from the encoder.
 *
 * @param handle encode channel handle.
 * @param instant true to request an instant IDR frame at the next input.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencRequestIdr(uint32_t handle, bool instant);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* VENC_HAL_API_H */

/** @} */
