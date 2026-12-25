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
 * @file codec_hal_internal.h
 *
 * @brief Declares the SoC-side HAL contract of the lite video codec HDI adapter.
 *
 * The lite codec HDI adapter (drivers/peripheral/codec/lite) implements the passthrough HDI
 * interfaces IVenc/IVdec and forwards every call to the HAL hardware implementation
 * provided by device/soc through the functions declared in this file.
 *
 * INTERNAL HEADER of the lite codec HDI adapter. Do NOT include this file outside the
 * adapter; the SoC-side contract is hal/include/{venc_api.h, venc_buffer_api.h, video_api.h,
 * video_buffer_api.h, video_common.h} (the original chip-independent HAL headers).
 *
 * Why this mirror exists: the hdi-gen generated types (codec_types.h) use the SAME names as
 * the original HAL headers but different layouts (variable-length arrays instead of inline
 * fixed arrays), so a translation unit cannot include both. This header mirrors the original
 * declarations byte-for-byte at the ABI level (enum fields as uint32_t, fixed inline
 * arrays), and the adapter converts between the generated types and this mirror. The
 * device/soc implementation compiles against the original headers: the function symbols
 * and calling conventions are identical.
 */

#ifndef CODEC_LITE_HAL_API_H
#define CODEC_LITE_HAL_API_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* Codec standard of a compressed payload (GraphicFrameStandard). */
#define CODEC_HAL_STANDARD_NONE   0
#define CODEC_HAL_STANDARD_JPEG   1
#define CODEC_HAL_STANDARD_H264   2
#define CODEC_HAL_STANDARD_H265   3
#define CODEC_HAL_STANDARD_MJPEG  4
#define CODEC_HAL_STANDARD_HEIF   5
#define CODEC_HAL_STANDARD_MAX    6

/* Pixel format of a raw frame (GraphicFrameFormat). */
#define CODEC_HAL_FORMAT_NONE      0
#define CODEC_HAL_FORMAT_NV12      1
#define CODEC_HAL_FORMAT_NV21      2
#define CODEC_HAL_FORMAT_JPEG      3
#define CODEC_HAL_FORMAT_H264      4
#define CODEC_HAL_FORMAT_AYUV420SP 5
#define CODEC_HAL_FORMAT_ARGB8888  6
#define CODEC_HAL_FORMAT_MAX       7

/* Encode rate control mode (VencHalRcMode). */
#define CODEC_HAL_RC_MODE_CBR  0
#define CODEC_HAL_RC_MODE_VBR  1
#define CODEC_HAL_RC_MODE_AVBR 2
#define CODEC_HAL_RC_MODE_MAX  3

/* Decode codec profile (VdecHalProfile). */
#define CODEC_HAL_PROFILE_MAX 7

/* Maximum number of color components (data segments) in one video frame. */
#define CODEC_HAL_MAX_COLOR_COMPONENT 3
/* Maximum number of data segments in one unified frame description. */
#define CODEC_HAL_FRAME_MAX_CHUNK_NUM 5

/**
 * @brief One memory segment of a frame (mirror of GraphicFrameChunk).
 */
typedef struct {
    uint64_t virAddr; /* virtual address of the segment */
    uint64_t phyAddr; /* physical address of the segment (driver allocated) */
    uint32_t size;    /* size of the segment in bytes */
    uint32_t stride;  /* stride of the segment in bytes */
} CodecHalFrameChunk;

/**
 * @brief Complete frame description (mirror of GraphicFrame, fixed inline chunk array).
 */
typedef struct {
    uint32_t format; /* frame format (GraphicFrameFormat value) */
    uint32_t width;  /* frame width in pixels */
    uint32_t height; /* frame height in pixels */
    uint8_t chunkCount;
    uint8_t reserved1[3]; /* alignment padding, must be zero */
    uint64_t context;     /* driver context, passed back on release */
    uint32_t drvHandle;   /* driver buffer handle (pool index/ID), passed back on release */
    uint32_t reserved2[4];
    CodecHalFrameChunk chunks[CODEC_HAL_FRAME_MAX_CHUNK_NUM];
} CodecHalGraphicFrame;

/**
 * @brief Closed value range (mirror of VideoHalRange).
 */
typedef struct {
    uint32_t minVal;
    uint32_t maxVal;
} CodecHalRange;

/**
 * @brief Encode rate control attributes (mirror of the VencHalAttr anonymous union).
 */
typedef union {
    struct {
        uint32_t bitRate;
        uint32_t statsTime;
    } cbrAttr;
    struct {
        uint32_t maxBitRate;
        uint32_t statsTime;
    } vbrAttr;
    struct {
        uint32_t maxBitRate;
        uint32_t statsTime;
    } avbrAttr;
} CodecHalRcAttr;

/**
 * @brief One-shot encode channel configuration (mirror of VencHalAttr).
 */
typedef struct {
    uint32_t standard; /* codec standard (GraphicFrameStandard value) */
    uint32_t pixelFormat;
    uint32_t picWidth;
    uint32_t picHeight;
    uint32_t srcFrameRate;
    uint32_t dstFrameRate;
    uint32_t gop;
    uint32_t rcMode; /* rate control mode (VencHalRcMode value) */
    CodecHalRcAttr rcAttr;
} CodecHalVencAttr;

/**
 * @brief Encode scene information (mirror of VencHalSceneInfo).
 */
typedef struct {
    uint32_t standard;
    uint32_t picWidth;
    uint32_t picHeight;
    uint32_t srcFrameRate;
    uint32_t dstFrameRate;
} CodecHalVencSceneInfo;

/**
 * @brief Encode capability of the current chip (mirror of VencHalCapability).
 */
typedef struct {
    bool standardSupport[CODEC_HAL_STANDARD_MAX]; /* per-standard support (codec type) */
    bool rcModeSupport[CODEC_HAL_RC_MODE_MAX];     /* per-rate-control-mode support */
    bool pixelFormatSupport[CODEC_HAL_FORMAT_MAX]; /* per-pixel-format support */
    CodecHalRange picWidthRange;
    CodecHalRange picHeightRange;
    CodecHalRange bitRateRange;  /* kbps */
    CodecHalRange frameRateRange; /* fps */
    uint8_t maxChannels;
} CodecHalVencCapability;

/**
 * @brief Running status of one encode channel (mirror of VencStatus).
 */
typedef struct {
    uint32_t standard;
    uint32_t curPicWidth;
    uint32_t curPicHeight;
    uint32_t statusSendFrameCnt;
    uint32_t statusFreeSendFrameCnt;
    uint32_t statusGetFrameCnt;
} CodecHalVencStatus;

/**
 * @brief Encoder input raw frame (mirror of VencHalFrame).
 */
typedef struct {
    CodecHalGraphicFrame frame; /* common raw frame description */
    uint32_t offset;            /* second-plane offset in bytes */
    uint64_t pts;               /* presentation timestamp in microseconds */
} CodecHalVencFrame;

/**
 * @brief Encoder output stream (mirror of VencHalStream).
 */
typedef struct {
    CodecHalGraphicFrame buffer; /* shared frame/stream description */
    uint32_t standard;           /* codec standard of the stream */
    uint64_t frameId;            /* frame identity from the driver */
    uint64_t pts;                /* presentation timestamp in microseconds */
    uint8_t isFrameEnd;          /* whether the pack is the last one of a picture */
    uint32_t naluType;           /* NALU type of the stream pack */
    uint64_t privData;           /* encoder stream private data */
} CodecHalVencStream;

/**
 * @brief One-shot decode channel configuration (mirror of VdecHalAttr).
 */
typedef struct {
    uint32_t standard; /* codec standard: H264/JPEG/MJPEG/H265 */
    uint32_t picWidth;
    uint32_t picHeight;
    uint32_t pixelFormat; /* expected output format: NV12/ARGB8888/... */
    uint32_t frameRate;
    uint32_t expectStreamSize; /* expected single stream pack size */
    bool streamSingle;         /* single buffer stream mode */
} CodecHalVdecAttr;

/**
 * @brief Decode parameter value (mirror of the HAL-side VdecParamInfo of
 *        vdec_service_api.h; the HDI-side struct is converted field by
 *        parameter type, see vdec_service.c).
 */
typedef union {
    int32_t intValue;
    uint32_t uintValue;
    bool boolValue;
} CodecHalVdecParamInfo;

/**
 * @brief Per-standard decode capability (mirror of VdecHalStandardCapability).
 */
typedef struct {
    CodecHalRange width;
    CodecHalRange height;
    CodecHalRange frameRate;
    CodecHalRange bitrateRange; /* input bitrate range (kbps) */
    uint32_t maxLevelIdc;       /* max supported level_idc per codec spec */
    bool bitDepth8;             /* 8-bit source decode support */
    bool bitDepth10;            /* 10-bit source decode support */
} CodecHalVdecStandardCapability;

/**
 * @brief Decode capability of the current chip (mirror of VdecHalCapability).
 */
typedef struct {
    bool standardSupport[CODEC_HAL_STANDARD_MAX];
    bool profileSupport[CODEC_HAL_PROFILE_MAX];
    bool pixelFormatSupport[CODEC_HAL_FORMAT_MAX];
    CodecHalVdecStandardCapability stdCapability[CODEC_HAL_STANDARD_MAX];
    uint32_t maxConcurrentChannels;
    uint32_t maxRefFrameNum;
} CodecHalVdecCapability;

/**
 * @brief Decoder buffer: input stream and output frame rotation type
 * (mirror of VdecHalBuffer).
 */
typedef struct {
    CodecHalGraphicFrame frame;
    uint64_t frameId;  /* frame identity from the hardware */
    uint32_t offset;   /* second-plane offset in bytes */
    bool isEos;        /* end-of-stream flag of the input stream */
    uint64_t pts;      /* presentation timestamp in microseconds */
} CodecHalVdecBuffer;

/* Lifecycle step reported through the state-changed event (HalCbStateType). */
#define CODEC_HAL_CB_CONFIGURE 0
#define CODEC_HAL_CB_PREPARE   1
#define CODEC_HAL_CB_START     2
#define CODEC_HAL_CB_STOP      3
#define CODEC_HAL_CB_FLUSH     4
#define CODEC_HAL_CB_RESET     5
#define CODEC_HAL_CB_DESTROY   6
#define CODEC_HAL_CB_PAUSE     7
#define CODEC_HAL_CB_RESUME    8

/* Codec event type (CodecHalEventId). */
#define CODEC_HAL_EVENT_ERROR            0
#define CODEC_HAL_EVENT_WARNING          1
#define CODEC_HAL_EVENT_EOS              2
#define CODEC_HAL_EVENT_STREAM_INFO      3
#define CODEC_HAL_EVENT_BUFFER_AVAILABLE 4
#define CODEC_HAL_EVENT_KEY_FRAME        5
#define CODEC_HAL_EVENT_DROPPED_FRAME    6
#define CODEC_HAL_EVENT_STATE_CHANGED    7

/**
 * @brief One codec event (mirror of CodecHalEvent).
 */
typedef struct {
    uint32_t id;         /* CodecHalEventId value */
    int32_t errorCode;   /* valid when id is ERROR */
    uint32_t data1;      /* event data 1 */
    uint32_t data2;      /* event data 2 */
    const void *data;    /* event payload pointer, valid only during the callback */
    uint32_t dataSize;
} CodecHalEvent;

/**
 * @brief Shared codec callback set (mirror of CodecHalCallback).
 *
 * All callbacks are invoked in a driver-internal thread. Do not call Stop/Destroy/Flush
 * and do not perform time-consuming operations inside them. The buffer pointers are
 * invalid after the callback returns.
 */
typedef struct {
    void (*onEvent)(void *user, const CodecHalEvent *event);
    void (*onEncodedPacket)(void *user, const CodecHalVencStream *pkt);
    void (*onDecodedFrame)(void *user, const CodecHalVdecBuffer *frame);
    void (*onStreamInfo)(void *user, const CodecHalVdecAttr *info);
    void *user;
} CodecHalCallback;

/* ======================= encode HAL interfaces (venc_api.h) ======================= */

int32_t HAL_VencInit(void);
int32_t HAL_VencDeInit(void);
int32_t HAL_VencCreate(uint32_t *handle);
int32_t HAL_VencDestroy(uint32_t handle);
int32_t HAL_VencConfigure(uint32_t handle, const CodecHalVencAttr *attr);
int32_t HAL_VencPrepare(uint32_t handle);
int32_t HAL_VencStart(uint32_t handle);
int32_t HAL_VencStop(uint32_t handle);
int32_t HAL_VencFlush(uint32_t handle);
int32_t HAL_VencReset(uint32_t handle);
int32_t HAL_VencSetAttr(uint32_t handle, const CodecHalVencAttr *attr);
int32_t HAL_VencGetAttr(uint32_t handle, CodecHalVencAttr *attr);
int32_t HAL_VencGetStatus(uint32_t handle, CodecHalVencStatus *status);
int32_t HAL_VencQueryCapability(CodecHalVencCapability *capability);
int32_t HAL_VencRegisterCallback(uint32_t handle, CodecHalCallback callback);
int32_t HAL_VencRequestIdr(uint32_t handle, bool instant);

/* ================= encode HAL buffer interfaces (venc_buffer_api.h) ================= */

int32_t HAL_VencPushBuffer(uint32_t handle, const CodecHalVencFrame *frame, int32_t timeOut);
int32_t HAL_VencAcquireBuffer(uint32_t handle, CodecHalVencStream *stream, int32_t timeOut);
int32_t HAL_VencReleaseBuffer(uint32_t handle, const CodecHalVencStream *stream);

/* ======================= decode HAL interfaces (video_api.h) ======================= */

int32_t HAL_VdecInit(void);
int32_t HAL_VdecDeInit(void);
int32_t HAL_VdecCreate(uint32_t *handle);
int32_t HAL_VdecPrepare(uint32_t handle);
int32_t HAL_VdecStart(uint32_t handle);
int32_t HAL_VdecFlush(uint32_t handle);
int32_t HAL_VdecReset(uint32_t handle);
int32_t HAL_VdecStop(uint32_t handle);
int32_t HAL_VdecDestroy(uint32_t handle);
int32_t HAL_VdecPause(uint32_t handle);
int32_t HAL_VdecResume(uint32_t handle);
int32_t HAL_VdecConfigure(uint32_t handle, const CodecHalVdecAttr *attr);
int32_t HAL_VdecGetParam(uint32_t handle, uint32_t paramType, CodecHalVdecParamInfo *paramInfo);
int32_t HAL_VdecSetParam(uint32_t handle, uint32_t paramType, const CodecHalVdecParamInfo *paramInfo);
int32_t HAL_VdecQueryCapability(CodecHalVdecCapability *capability);
int32_t HAL_VdecRegisterCallback(uint32_t handle, CodecHalCallback callback);

/* ================= decode HAL buffer interfaces (video_buffer_api.h) ================= */

int32_t HAL_VdecRequestBuffer(CodecHalVdecBuffer *vdecBuffer, int32_t timeOut);
int32_t HAL_VdecPushBuffer(const CodecHalVdecBuffer *vdecBuffer);
int32_t HAL_VdecAcquireBuffer(CodecHalVdecBuffer *vdecBuffer, int32_t timeOut);
int32_t HAL_VdecReleaseBuffer(const CodecHalVdecBuffer *vdecBuffer);

/* ---- passthrough entry points (consumed by the upper service layers) ----
 * The passthrough loader links the library directly and obtains the
 * interface objects through these exports. They mirror the
 * camera_service.h pattern (a single header declaring all entry points).
 * Previously these were only defined in venc_service.c / vdec_service.c
 * with no shared declaration. */
struct IVenc *VencImplGetInstance(void);
void VencImplRelease(struct IVenc *instance);
struct IVdec *VdecImplGetInstance(void);
void VdecImplRelease(struct IVdec *instance);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* CODEC_LITE_HAL_API_H */
