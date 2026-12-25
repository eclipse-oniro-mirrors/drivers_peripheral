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
 * @brief video decode HAL buffer interfaces.
 *
 * The caller exchanges data with the decoder through the unified
 * GraphicFrame type (video_hal_common.h):
 *
 *   input compressed stream : RequestBuffer -> fill chunks[0] -> PushBuffer
 *   output raw frame        : AcquireBuffer -> consume chunks[0] -> ReleaseBuffer
 *
 * The same GraphicFrame structure is used by the upper video service, so
 * the frame can be rotated without copying or reinterpreting its fields.
 */

/**
 * @file video_hal_buffer_api.h
 *
 * @brief video decode HAL stream/frame buffer interfaces
 */

#ifndef VIDEO_HAL_BUFFER_API_H
#define VIDEO_HAL_BUFFER_API_H

#include <stdint.h>
#include <stdbool.h>
#include "video_common.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* __cplusplus */
#endif /* __cplusplus */

/*
 * Decoder buffer: the common GraphicFrame (graphic_frame.h) plus the
 * decode-private fields. It is the single rotation type of the decoder
 * input stream and output frame.
 */
typedef struct VdecHalBuffer {
    GraphicFrame frame;      /* common frame/stream description (graphic_frame.h) */
    uint64_t frameId;        /* frame identity from the hardware */
    uint32_t offset;         /* second-plane offset in bytes */
    bool isEos;              /* end-of-stream flag of the input stream */
    uint64_t pts;
    uint8_t reserved[3];    /* alignment padding, must be zero */
} VdecHalBuffer;

/**
 * @brief request an input stream buffer from the decoder.
 *
 * On success the decoder fills in the buffer address/size (chunks[0]) to
 * be used by the following HAL_VdecPushBuffer call.
 *
 * @param vdecBuffer [in,out] stream buffer, drvHandle must be set.
 * @param timeOut timeout in milliseconds.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecRequestBuffer(VdecHalBuffer *vdecBuffer, int32_t timeOut);

/**
 * @brief push the filled input stream buffer to the decoder.
 *
 * @param vdecBuffer [in] stream buffer returned by HAL_VdecRequestBuffer.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecPushBuffer(VdecHalBuffer *vdecBuffer);

/**
 * @brief acquire one decoded output frame from the decoder.
 *
 * On success the decoder fills in format, width/height, chunks[0] and
 * frameId of the frame.
 *
 * @param vdecBuffer [in,out] frame buffer, drvHandle must be set.
 * @param timeOut timeout in milliseconds.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecAcquireBuffer(VdecHalBuffer *vdecBuffer, int32_t timeOut);

/**
 * @brief release a decoded output frame back to the decoder.
 *
 * @param vdecBuffer [in] frame buffer returned by HAL_VdecAcquireBuffer.
 * @return return <b>EC_SUCCESS</b> on success; otherwise, an error code.
 */
int32_t HAL_VdecReleaseBuffer(VdecHalBuffer *vdecBuffer);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* __cplusplus */
#endif /* __cplusplus */

#endif /* VIDEO_HAL_BUFFER_API_H */

/** @} */
