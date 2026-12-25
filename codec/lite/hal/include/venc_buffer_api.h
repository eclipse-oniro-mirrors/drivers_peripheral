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
 * @brief video encode HAL buffer interfaces.
 *
 * The caller exchanges data with the encoder through the unified
 * GraphicFrame type (video_hal_common.h):
 *
 *   input raw frame     : PushBuffer (frame.chunks[0] holds the Y plane)
 *   output stream       : AcquireBuffer -> consume chunks[0..chunkCount-1] -> ReleaseBuffer
 *
 * The same GraphicFrame structure is used by the upper video service, so
 * the frame can be rotated without copying or reinterpreting its fields.
 */

/**
 * @file venc_hal_buffer_api.h
 *
 * @brief video encode HAL frame/stream buffer interfaces
 */

#ifndef VENC_HAL_BUFFER_API_H
#define VENC_HAL_BUFFER_API_H

#include <stdint.h>
#include <stdbool.h>
#include "video_common.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/* ======================= frame/stream types ======================= */
/* max number of color components in one video frame */
#define VENC_HAL_MAX_COLOR_COMPONENT  VIDEO_HAL_MAX_COLOR_COMPONENT

typedef enum {
    VENC_HAL_H264_NALU_B_SLICE = 0,
    VENC_HAL_H264_NALU_P_SLICE = 1,
    VENC_HAL_H264_NALU_I_SLICE = 2,
    VENC_HAL_H264_NALU_IDR_SLICE = 5,
    VENC_HAL_H264_NALU_SEI = 6,
    VENC_HAL_H264_NALU_SPS = 7,
    VENC_HAL_H264_NALU_PPS = 8,
    VENC_HAL_H264_NALU_MAX
} VencHalH264NaluType;

typedef enum {
    VENC_HAL_H265_NALU_B_SLICE = 0,
    VENC_HAL_H265_NALU_P_SLICE = 1,
    VENC_HAL_H265_NALU_I_SLICE = 2,
    VENC_HAL_H265_NALU_IDR_SLICE = 19,
    VENC_HAL_H265_NALU_VPS = 32,
    VENC_HAL_H265_NALU_SPS = 33,
    VENC_HAL_H265_NALU_PPS = 34,
    VENC_HAL_H265_NALU_SEI = 39,
    VENC_HAL_H265_NALU_MAX
} VencHalH265NaluType;

typedef union {
    VencHalH264NaluType h264Type;
    VencHalH265NaluType h265Type;
} VencHalDataType;

/*
 * Encoder input frame: the common GraphicFrame (graphic_frame.h) plus the
 * encoder-private frame fields.
 *   - input YUV/RGB frame  : format/chunks[0] (GraphicFrame),
 *                            offset/pts (encoder private)
 */
typedef struct {
    GraphicFrame frame;    /* common raw frame description (graphic_frame.h) */
    uint32_t offset;       /* second-plane offset in bytes */
    uint64_t pts;          /* presentation timestamp in microseconds */
} VencHalFrame;

/*
 * Encoder output stream: the common GraphicFrame plus the encoder-private
 * stream fields. The NALU type and the stream private data are
 * encoder-only, so they live here instead of being added to GraphicFrame.
 *   - output encoded stream: buffer.chunks[0..chunkCount-1] (GraphicFrame),
 *                            standard/frameId/pts/naluType/privData (encoder private)
 */
typedef struct VencHalStream {
    GraphicFrame buffer;   /* shared frame/stream description (graphic_frame.h) */
    enum GraphicFrameStandard standard; /* codec standard of the stream */
    uint64_t frameId;      /* frame identity from the driver */
    uint64_t pts;          /* presentation timestamp in microseconds */
    uint8_t isFrameEnd;
    uint32_t naluType;     /* NALU type of the stream pack */
    uint64_t privData;     /* encoder stream private data */
} VencHalStream;

/* ===== frame/stream interfaces ===== */

/**
 * @brief push one raw input frame to the encoder.
 *
 * The frame carries format (pixel format), width/height, chunks[0] and
 * offset of the second plane.
 *
 * @param handle encode channel handle.
 * @param frame input raw frame.
 * @param timeOut timeout in milliseconds.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencPushBuffer(uint32_t handle, const VencHalFrame *frame, const int32_t timeOut);

/**
 * @brief acquire one encoded output stream from the encoder.
 *
 * On success stream.buffer carries standard (codec standard), chunkCount
 * and one pack per chunk; naluType/privData carry the encoder-only data.
 *
 * @param handle encode channel handle.
 * @param stream [out] encoded stream.
 * @param timeOut timeout in milliseconds.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencAcquireBuffer(uint32_t handle, VencHalStream *stream, const int32_t timeOut);

/**
 * @brief release an encoded output stream back to the encoder.
 *
 * @param handle encode channel handle.
 * @param stream stream returned by HAL_VencAcquireBuffer.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VencReleaseBuffer(uint32_t handle, const VencHalStream *stream);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* VENC_HAL_BUFFER_API_H */

/** @} */
