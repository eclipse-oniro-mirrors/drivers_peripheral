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

/*
 * The common part of the vdec/venc buffer rotation is the GraphicFrame
 * defined in graphic_frame.h (graphic_utils_lite); it is included here,
 * NOT redefined. Both the encoder and the decoder embed it by value in
 * their own buffer structures (vdec: VdecHalBuffer, venc: VencHalFrame /
 * VencHalStream), so codec-private fields live in those codec-specific
 * structures instead of the common GraphicFrame.
 *
 * The codec standard is video-driver specific: enum GraphicFrameStandard
 * is defined here because graphic_frame.h carries no codec standard. The
 * pixel format is NOT redefined here: callers use enum GraphicFrameFormat
 * from graphic_frame.h directly.
 *
 * This header depends on no chip SDK header and no OS header.
 */

/**
 * @addtogroup VideoHal
 * @{
 *
 * @brief common types shared by the video decode and encode HALs.
 */

/**
 * @file video_hal_common.h
 *
 * @brief shared GraphicFrame reference and video-HAL-only common types
 */

#ifndef VIDEO_HAL_COMMON_H
#define VIDEO_HAL_COMMON_H

#include <stdint.h>
#include <stdbool.h>
#include "gfx_utils/graphic_frame.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ======================= codec standard ======================= */

/*
 * Codec standard of a compressed frame payload. Used by compressed streams
 * (decoder input, encoder output); raw frames carry
 * GRAPHIC_FRAME_STANDARD_NONE.
 */
enum GraphicFrameStandard {
    GRAPHIC_FRAME_STANDARD_NONE = 0,
    GRAPHIC_FRAME_STANDARD_JPEG,
    GRAPHIC_FRAME_STANDARD_H264,
    GRAPHIC_FRAME_STANDARD_H265,
    GRAPHIC_FRAME_STANDARD_MJPEG,
    GRAPHIC_FRAME_STANDARD_HEIF,
    GRAPHIC_FRAME_STANDARD_MAX,
};

/* ======================= common constants ======================= */

/* max number of color components in one video frame */
#define VIDEO_HAL_MAX_COLOR_COMPONENT   3

/* ======================= range ======================= */

typedef struct {
    uint32_t minVal;             /* minimum value */
    uint32_t maxVal;             /* maximum value */
} VideoHalRange;

/* ======================= codec profile ======================= */

/* codec profiles, prefixed by standard name; a profile entry is only
 * meaningful when the corresponding standard is supported */
typedef enum {
    VDEC_HAL_PROFILE_UNKNOWN = 0,
    /* H.264 profiles */
    VDEC_HAL_PROFILE_H264_BASELINE,
    VDEC_HAL_PROFILE_H264_MAIN,
    VDEC_HAL_PROFILE_H264_HIGH,
    /* H.265 profiles */
    VDEC_HAL_PROFILE_H265_MAIN,
    VDEC_HAL_PROFILE_H265_MAIN10,
    VDEC_HAL_PROFILE_H265_MAIN_STILL,
    VDEC_HAL_PROFILE_MAX
} VdecHalProfile;

/* ======================= decode one-shot configuration ======================= */

/*
 * One-shot decode channel configuration, mirroring the encoder
 * VencHalAttr Configure interface: multiple parameters are applied
 * with a single call, instead of one SetParam per parameter.
 * A zero/false field means "keep the driver default".
 */
typedef struct {
    enum GraphicFrameStandard standard;   /* codec standard: H264/JPEG/MJPEG/H265 */
    uint32_t picWidth;              /* picture width */
    uint32_t picHeight;             /* picture height */
    enum GraphicFrameFormat pixelFormat; /* expected output format: NV12/ARGB8888/... */
    uint32_t frameRate;             /* frame rate (fps) */
    uint32_t expectStreamSize;      /* expected single stream pack size */
    bool streamSingle;              /* single buffer stream mode */
} VdecHalAttr;

typedef enum {
    HAL_CB_CONFIGURE = 0,
    HAL_CB_PREPARE,
    HAL_CB_START,
    HAL_CB_STOP,
    HAL_CB_FLUSH,
    HAL_CB_RESET,
    HAL_CB_DESTROY,
    HAL_CB_PAUSE,
    HAL_CB_RESUME,
    HAL_CB_MAX
} HalCbStateType;

typedef enum {
    CODEC_HAL_EVENT_ERROR = 0, /**< 硬件/驱动错误，errorCode 有效 */
    CODEC_HAL_EVENT_WARNING, /**< 非致命异常（单帧失败等） */
    CODEC_HAL_EVENT_EOS, /**< 流结束 */
    CODEC_HAL_EVENT_STREAM_INFO, /**< info change，data 指向 CodecHalStreamInfo */
    CODEC_HAL_EVENT_BUFFER_AVAILABLE, /**< 输入缓冲可复用 */
    CODEC_HAL_EVENT_KEY_FRAME, /**< 产出/收到关键帧，data1 = pts */
    CODEC_HAL_EVENT_DROPPED_FRAME, /**< 帧被丢弃 */
    CODEC_HAL_EVENT_STATE_CHANGED, /**< 状态迁移，data1 = 新状态 */
    CODEC_HAL_EVENT_BUTT
} CodecHalEventId;

typedef struct {
    CodecHalEventId id;
    int32_t errorCode; /**< id == ERROR 时有效 */
    uint32_t data1;
    uint32_t data2;
    void *data; /**< id == STREAM_INFO 时指向 CodecHalStreamInfo */
    uint32_t dataSize;
} CodecHalEvent;

/*
* 回调结构。全部回调在 HAL 内部线程执行，必须遵守：
* 1. 禁止调用 Stop / Destroy / Flush（会死锁）
* 2. 禁止耗时操作，应投递到业务线程
* 3. pkt / frame 指针在回调返回后失效，需要保留必须自行拷贝
*
* 生命周期状态变化通过 onEvent 上报：event->id = CODEC_HAL_EVENT_STATE_CHANGED，
* event->data1 为 HalCbStateType（哪一步生命周期），event->data2 为该步返回值。
*/
struct VencHalStream;
struct VdecHalBuffer;

typedef struct {
    void (*onEvent)(void *user, const CodecHalEvent *event); //告知编解码器事件
    void (*onEncodedPacket)(void *user, const struct VencHalStream *pkt); //告知编码Sample可提取
    void (*onDecodedFrame)(void *user, const struct VdecHalBuffer *frame); //告知解码帧可提取
    void (*onStreamInfo)(void *user, const VdecHalAttr *info); //告知帧参数变化
    void *user;
} CodecHalCallback;

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* VIDEO_HAL_COMMON_H */

/** @} */
