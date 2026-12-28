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
 * @addtogroup VideoHal
 * @{
 *
 * @brief chip-independent video decode HAL interfaces.
 *
 * The video decode HAL hides the chip-specific decoder driver behind a
 * stable set of C interfaces. A caller drives one decode channel through
 * the lifecycle below, then exchanges data with the buffer interfaces in
 * video_hal_buffer_api.h:
 *
 *   HAL_VdecInit
 *     -> HAL_VdecCreate          (allocates a channel handle)
 *     -> HAL_VdecConfigure       (one-shot: standard/resolution/format/fps)
 *     -> HAL_VdecPrepare
 *     -> HAL_VdecStart
 *     -> HAL_VdecRequestBuffer / HAL_VdecPushBuffer    (input stream)
 *     -> HAL_VdecAcquireBuffer / HAL_VdecReleaseBuffer (output frame)
 *     -> HAL_VdecStop / HAL_VdecDestroy
 *   HAL_VdecDeInit
 *
 * All buffer interfaces use the unified GraphicFrame type (video_hal_common.h),
 * which is also the frame type rotated by the upper video service.
 */

/**
 * @file video_hal_api.h
 *
 * @brief video decode HAL lifecycle and parameter interfaces
 */

#ifndef VIDEO_HAL_API_H
#define VIDEO_HAL_API_H

#include <stdint.h>
#include <stdbool.h>
#include "vdec_service_api.h"
#include "video_common.h"
#include "video_buffer_api.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* max poll retries when waiting for a decoded frame */
#define VENC_SERVICE_MAX_POLL_RETRY 50

/*
 * The codec standard is enum GraphicFrameStandard, defined in
 * video_hal_common.h and shared with the encoder and the upper layer
 * (no conversion).
 */

/*
 * VdecHalProfile is defined in video_hal_common.h (codec profile enum shared
 * with the encoder side).
 */

/* decoder output pixel formats are enum GraphicFrameFormat (graphic_frame.h) */

/* per-standard decode capability, indexed by enum GraphicFrameStandard */
typedef struct {
    VideoHalRange width;
    VideoHalRange height;
    VideoHalRange frameRate;
    VideoHalRange bitrateRange;       /* input bitrate range (kbps) */
    uint32_t maxLevelIdc;            /* max supported level_idc per codec spec:
                                        H.264: 10~52 (e.g. 31 = Level 3.1),
                                        H.265: 30~186 (e.g. 93 = Level 3.1) */
    bool bitDepth8;                  /* 8-bit source decode support */
    bool bitDepth10;                 /* 10-bit source decode support */
} VdecHalStandardCapability;

/*
 * Callback set of one decode channel: the shared CodecHalCallback
 * (video_hal_common.h). Lifecycle state changes are reported through
 * onEvent with a CodecHalEvent (id = CODEC_HAL_EVENT_STATE_CHANGED,
 * data1 = HalCbStateType, data2 = return value); decoded frames are
 * reported through onDecodedFrame.
 */

/*
 * Decoder capability descriptor, populated from the per-product
 * capability table statically configured in video_config.c.
 *
 * per-standard capabilities are indexed by enum GraphicFrameStandard, so adding a
 * new standard only requires extending the enum — the capability struct
 * itself does not change.
 */
typedef struct {
    bool standardSupport[GRAPHIC_FRAME_STANDARD_MAX];          /* per-standard support bitmap */
    bool profileSupport[VDEC_HAL_PROFILE_MAX];                 /* per-profile support bitmap */
    bool pixelFormatSupport[GRAPHIC_FRAME_FORMAT_MAX];         /* output pixel format support */
    VdecHalStandardCapability stdCapability[GRAPHIC_FRAME_STANDARD_MAX]; /* per-standard capability */
    uint32_t maxConcurrentChannels;                          /* max concurrent decoder channels */
    uint32_t maxRefFrameNum;                                 /* max reference frame count */
} VdecHalCapability;

/**
 * @brief initialize the video decode HAL.
 *
 * Must be called once before any other decode interface. It loads the
 * chip decoder driver selected by the product configuration.
 *
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecInit(void);

/**
 * @brief create one decode channel.
 *
 * @param handle [out] output channel handle, valid only on success.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecCreate(uint32_t *handle);

/**
 * @brief prepare the channel with the current configuration.
 *
 * Must be called after HAL_VdecConfigure and before HAL_VdecStart.
 *
 * @param handle decode channel handle returned by HAL_VdecCreate.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecPrepare(uint32_t handle);

/**
 * @brief start the channel, making it ready to receive streams.
 *
 * @param handle decode channel handle.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecStart(uint32_t handle);

/**
 * @brief flush all pending streams and frames of the channel.
 *
 * @param handle decode channel handle.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecFlush(uint32_t handle);

/**
 * @brief reset the channel to the prepared state.
 *
 * @param handle decode channel handle.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecReset(uint32_t handle);

/**
 * @brief stop the channel.
 *
 * @param handle decode channel handle.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecStop(uint32_t handle);

/**
 * @brief destroy the channel and release all of its resources.
 *
 * @param handle decode channel handle returned by HAL_VdecCreate.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecDestroy(uint32_t handle);

/**
 * @brief pause the running channel.
 *
 * @param handle decode channel handle.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecPause(uint32_t handle);

/**
 * @brief resume a paused channel.
 *
 * @param handle decode channel handle.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecResume(uint32_t handle);

/**
 * @brief de-initialize the video decode HAL.
 *
 * All channels must be destroyed before this call.
 *
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecDeInit(void);

/**
 * @brief one-shot decode configuration.
 *
 * Several parameters (codec standard, picture size, output pixel format,
 * frame rate, expected stream size) are applied together with a single
 * call, like the encoder HAL_VencConfigure, instead of one
 * HAL_VdecSetParam call per parameter. A zero/false field keeps the
 * driver default.
 *
 * @param handle decode channel handle.
 * @param attr decode configuration, see VdecHalAttr in video_hal_common.h.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecConfigure(uint32_t handle, const VdecHalAttr *attr);

/**
 * @brief get one decode parameter of the channel.
 *
 * @param handle decode channel handle.
 * @param paramType parameter type, see VdecParamType.
 * @param paramInfo [out] parameter value.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecGetParam(uint32_t handle, VdecParamType paramType, VdecParamInfo *paramInfo);

/**
 * @brief set one decode parameter of the channel.
 *
 * Prefer HAL_VdecConfigure for the initial setup; this interface is meant
 * for changing a single parameter at runtime.
 *
 * @param handle decode channel handle.
 * @param paramType parameter type, see VdecParamType.
 * @param paramInfo [in] parameter value.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecSetParam(uint32_t handle, VdecParamType paramType, VdecParamInfo *paramInfo);

/* ===== capability query ===== */
int32_t HAL_VdecQueryCapability(VdecHalCapability *capability);

/**
 * @brief register the callbacks of one decode channel.
 *
 * Registers the shared CodecHalCallback set (video_hal_common.h). Lifecycle
 * state changes are reported through onEvent with a CodecHalEvent
 * (id = CODEC_HAL_EVENT_STATE_CHANGED, data1 = HalCbStateType, data2 =
 * return value). The callback set is cleared when the channel is destroyed.
 *
 * @param handle decode channel handle returned by HAL_VdecCreate.
 * @param func callback set, see CodecHalCallback (video_hal_common.h).
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecRegisterCallback(uint32_t handle, CodecHalCallback func);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* VIDEO_HAL_API_H */

/** @} */
