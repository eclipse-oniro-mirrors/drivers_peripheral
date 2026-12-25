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
 * @file codec_hdi_common.c
 *
 * @brief Channel tracking and IDL <-> HAL type conversion of the lite codec HDI adapter.
 */

#include <securec.h>
#include <string.h>

#include "hdf_log.h"
#include "osal_mem.h"

#include "codec_types.h"

#define HDF_LOG_TAG codec_hdi

static struct CodecHdiChannel g_channels[CODEC_HDI_MAX_CHANNEL];

/* P1 fix: the HAL callbacks run in a HAL internal thread while the service
 * thread allocates / frees channels and writes the callback pointers. The
 * lock below protects the channel table against this cross thread access.
 * The implementation is selected per system form: the small system links
 * libhdf_utils (posix osal_mutex), the mini system (liteos_m) has no
 * libhdf_utils so the CMSIS osMutex is used instead. */

#ifdef __LITEOS_M__
#include "cmsis_os2.h"
static osMutexId_t g_channelLock;
#define CHANNEL_LOCK() do { if (g_channelLock != NULL) (void)osMutexAcquire(g_channelLock, osWaitForever); } while (0)
#define CHANNEL_UNLOCK() do { if (g_channelLock != NULL) (void)osMutexRelease(g_channelLock); } while (0)
#else
#include "osal_mutex.h"
static struct OsalMutex g_channelLock;
#define CHANNEL_LOCK() (void)OsalMutexLock(&g_channelLock)
#define CHANNEL_UNLOCK() (void)OsalMutexUnlock(&g_channelLock)
#endif

int32_t CodecHdiInit(void)
{
#ifdef __LITEOS_M__
    g_channelLock = osMutexNew(NULL);
    return (g_channelLock != NULL) ? CODEC_HDI_SUCCESS : -1;
#else
    return (OsalMutexInit(&g_channelLock) == HDF_SUCCESS) ? CODEC_HDI_SUCCESS : -1;
#endif
}

struct CodecHdiChannel *CodecHdiGetChannel(uint32_t handle, bool isVenc)
{
    CHANNEL_LOCK();
    for (uint32_t i = 0; i < CODEC_HDI_MAX_CHANNEL; i++) {
        if (g_channels[i].used && g_channels[i].isVenc == isVenc && g_channels[i].handle == handle) {
            CHANNEL_UNLOCK();
            return &g_channels[i];
        }
    }
    CHANNEL_UNLOCK();
    HDF_LOGE("%{public}s: invalid channel handle %{public}u", __func__, handle);
    return NULL;
}

int32_t CodecHdiAllocChannel(uint32_t handle, bool isVenc)
{
    CHANNEL_LOCK();
    for (uint32_t i = 0; i < CODEC_HDI_MAX_CHANNEL; i++) {
        if (!g_channels[i].used) {
            g_channels[i].used = true;
            g_channels[i].isVenc = isVenc;
            g_channels[i].handle = handle;
            g_channels[i].callback = NULL;
            CHANNEL_UNLOCK();
            return CODEC_HDI_SUCCESS;
        }
    }
    CHANNEL_UNLOCK();
    HDF_LOGE("%{public}s: channel table full", __func__);
    return CODEC_HDI_FAILURE;
}

void CodecHdiFreeChannel(uint32_t handle, bool isVenc)
{
    CHANNEL_LOCK();
    for (uint32_t i = 0; i < CODEC_HDI_MAX_CHANNEL; i++) {
        if (g_channels[i].used && g_channels[i].isVenc == isVenc && g_channels[i].handle == handle) {
            g_channels[i].used = false;
            g_channels[i].callback = NULL;
        }
    }
    CHANNEL_UNLOCK();
}

void CodecHdiFreeAllChannels(bool isVenc)
{
    CHANNEL_LOCK();
    for (uint32_t i = 0; i < CODEC_HDI_MAX_CHANNEL; i++) {
        if (g_channels[i].used && g_channels[i].isVenc == isVenc) {
            g_channels[i].used = false;
            g_channels[i].callback = NULL;
        }
    }
    CHANNEL_UNLOCK();
}

static void CopyChunksToHal(const struct GraphicFrameChunk *chunks, uint32_t chunksLen,
    CodecHalGraphicFrame *hal)
{
    hal->chunkCount = 0;
    if (chunks == NULL) {
        /* Defensive: a NULL chunk array with a non zero length is treated as
         * empty (P1 fix, the callers do not all validate this pair). */
        return;
    }
    for (uint32_t i = 0; i < chunksLen && i < CODEC_HAL_FRAME_MAX_CHUNK_NUM; i++) {
        hal->chunks[i].virAddr = chunks[i].virAddr;
        hal->chunks[i].phyAddr = chunks[i].phyAddr;
        hal->chunks[i].size = chunks[i].size;
        hal->chunks[i].stride = chunks[i].stride;
        hal->chunkCount++;
    }
}

static int32_t CopyChunksToIdl(const CodecHalGraphicFrame *hal, struct GraphicFrame *idl)
{
    uint32_t count = hal->chunkCount;
    if (count > CODEC_HAL_FRAME_MAX_CHUNK_NUM) {
        count = CODEC_HAL_FRAME_MAX_CHUNK_NUM;
    }
    idl->chunks = NULL;
    idl->chunksLen = 0;
    if (count == 0) {
        return CODEC_HDI_SUCCESS;
    }
    idl->chunks = (struct GraphicFrameChunk *)OsalMemAlloc(sizeof(struct GraphicFrameChunk) * count);
    if (idl->chunks == NULL) {
        HDF_LOGE("%{public}s: alloc chunks failed", __func__);
        return CODEC_HDI_FAILURE;
    }
    for (uint32_t i = 0; i < count; i++) {
        idl->chunks[i].virAddr = hal->chunks[i].virAddr;
        idl->chunks[i].phyAddr = hal->chunks[i].phyAddr;
        idl->chunks[i].size = hal->chunks[i].size;
        idl->chunks[i].stride = hal->chunks[i].stride;
    }
    idl->chunksLen = count;
    return CODEC_HDI_SUCCESS;
}

void CodecHdiFrameToHal(const struct GraphicFrame *idl, CodecHalGraphicFrame *hal)
{
    hal->format = (uint32_t)idl->format;
    hal->width = idl->width;
    hal->height = idl->height;
    hal->context = idl->context;
    hal->drvHandle = idl->drvHandle;
    (void)memset_s(hal->reserved1, sizeof(hal->reserved1), 0, sizeof(hal->reserved1));
    (void)memset_s(hal->reserved2, sizeof(hal->reserved2), 0, sizeof(hal->reserved2));
    CopyChunksToHal(idl->chunks, idl->chunksLen, hal);
}

int32_t CodecHdiHalToFrame(const CodecHalGraphicFrame *hal, struct GraphicFrame *idl)
{
    idl->format = (enum GraphicFrameFormat)hal->format;
    idl->width = hal->width;
    idl->height = hal->height;
    idl->context = hal->context;
    idl->drvHandle = hal->drvHandle;
    return CopyChunksToIdl(hal, idl);
}

void CodecHdiAttrToHal(const struct VencHalAttr *idl, CodecHalVencAttr *hal)
{
    hal->standard = (uint32_t)idl->standard;
    hal->pixelFormat = (uint32_t)idl->pixelFormat;
    hal->picWidth = idl->picWidth;
    hal->picHeight = idl->picHeight;
    hal->srcFrameRate = idl->srcFrameRate;
    hal->dstFrameRate = idl->dstFrameRate;
    hal->gop = idl->gop;
    hal->rcMode = (uint32_t)idl->rcMode;
    (void)memset_s(&hal->rcAttr, sizeof(CodecHalRcAttr), 0, sizeof(CodecHalRcAttr));
    switch (idl->rcMode) {
        case VENC_HAL_RC_MODE_CBR:
            hal->rcAttr.cbrAttr.bitRate = idl->rcAttr.cbrAttr.bitRate;
            hal->rcAttr.cbrAttr.statsTime = idl->rcAttr.cbrAttr.statsTime;
            break;
        case VENC_HAL_RC_MODE_VBR:
            hal->rcAttr.vbrAttr.maxBitRate = idl->rcAttr.vbrAttr.maxBitRate;
            hal->rcAttr.vbrAttr.statsTime = idl->rcAttr.vbrAttr.statsTime;
            break;
        case VENC_HAL_RC_MODE_AVBR:
            hal->rcAttr.avbrAttr.maxBitRate = idl->rcAttr.avbrAttr.maxBitRate;
            hal->rcAttr.avbrAttr.statsTime = idl->rcAttr.avbrAttr.statsTime;
            break;
        default:
            break;
    }
}

void CodecHdiHalToAttr(const CodecHalVencAttr *hal, struct VencHalAttr *idl)
{
    idl->standard = (enum GraphicFrameStandard)hal->standard;
    idl->pixelFormat = (enum GraphicFrameFormat)hal->pixelFormat;
    idl->picWidth = hal->picWidth;
    idl->picHeight = hal->picHeight;
    idl->srcFrameRate = hal->srcFrameRate;
    idl->dstFrameRate = hal->dstFrameRate;
    idl->gop = hal->gop;
    idl->rcMode = (enum VencHalRcMode)hal->rcMode;
    (void)memset_s(&idl->rcAttr, sizeof(union VencHalRcAttr), 0, sizeof(union VencHalRcAttr));
    switch (idl->rcMode) {
        case VENC_HAL_RC_MODE_CBR:
            idl->rcAttr.cbrAttr.bitRate = hal->rcAttr.cbrAttr.bitRate;
            idl->rcAttr.cbrAttr.statsTime = hal->rcAttr.cbrAttr.statsTime;
            break;
        case VENC_HAL_RC_MODE_VBR:
            idl->rcAttr.vbrAttr.maxBitRate = hal->rcAttr.vbrAttr.maxBitRate;
            idl->rcAttr.vbrAttr.statsTime = hal->rcAttr.vbrAttr.statsTime;
            break;
        case VENC_HAL_RC_MODE_AVBR:
            idl->rcAttr.avbrAttr.maxBitRate = hal->rcAttr.avbrAttr.maxBitRate;
            idl->rcAttr.avbrAttr.statsTime = hal->rcAttr.avbrAttr.statsTime;
            break;
        default:
            break;
    }
}

void CodecHdiVdecAttrToHal(const struct VdecHalAttr *idl, CodecHalVdecAttr *hal)
{
    hal->standard = (uint32_t)idl->standard;
    hal->picWidth = idl->picWidth;
    hal->picHeight = idl->picHeight;
    hal->pixelFormat = (uint32_t)idl->pixelFormat;
    hal->frameRate = idl->frameRate;
    hal->expectStreamSize = idl->expectStreamSize;
    hal->streamSingle = idl->streamSingle;
}

void CodecHdiHalToVdecAttr(const CodecHalVdecAttr *hal, struct VdecHalAttr *idl)
{
    idl->standard = (enum GraphicFrameStandard)hal->standard;
    idl->picWidth = hal->picWidth;
    idl->picHeight = hal->picHeight;
    idl->pixelFormat = (enum GraphicFrameFormat)hal->pixelFormat;
    idl->frameRate = hal->frameRate;
    idl->expectStreamSize = hal->expectStreamSize;
    idl->streamSingle = hal->streamSingle;
}

int32_t CodecHdiVencFrameToHal(const struct VencHalFrame *idl, CodecHalVencFrame *hal)
{
    if (idl == NULL || hal == NULL) {
        return CODEC_HDI_FAILURE;
    }
    CodecHdiFrameToHal(&idl->frame, &hal->frame);
    hal->offset = idl->offset;
    hal->pts = idl->pts;
    return CODEC_HDI_SUCCESS;
}

int32_t CodecHdiHalToVencStream(const CodecHalVencStream *hal, struct VencHalStream *idl)
{
    int32_t ret = CodecHdiHalToFrame(&hal->buffer, &idl->buffer);
    if (ret != CODEC_HDI_SUCCESS) {
        return ret;
    }
    idl->standard = (enum GraphicFrameStandard)hal->standard;
    idl->frameId = hal->frameId;
    idl->pts = hal->pts;
    idl->isFrameEnd = hal->isFrameEnd;
    idl->naluType = hal->naluType;
    idl->privData = hal->privData;
    return CODEC_HDI_SUCCESS;
}

int32_t CodecHdiVdecBufferToHal(const struct VdecHalBuffer *idl, CodecHalVdecBuffer *hal)
{
    if (idl == NULL || hal == NULL) {
        return CODEC_HDI_FAILURE;
    }
    CodecHdiFrameToHal(&idl->frame, &hal->frame);
    hal->frameId = idl->frameId;
    hal->offset = idl->offset;
    hal->isEos = idl->isEos;
    hal->pts = idl->pts;
    return CODEC_HDI_SUCCESS;
}

int32_t CodecHdiHalToVdecBuffer(const CodecHalVdecBuffer *hal, struct VdecHalBuffer *idl)
{
    int32_t ret = CodecHdiHalToFrame(&hal->frame, &idl->frame);
    if (ret != CODEC_HDI_SUCCESS) {
        return ret;
    }
    idl->frameId = hal->frameId;
    idl->offset = hal->offset;
    idl->isEos = hal->isEos;
    idl->pts = hal->pts;
    return CODEC_HDI_SUCCESS;
}

void CodecHdiHalToEvent(const CodecHalEvent *hal, struct CodecHalEvent *idl)
{
    idl->id = (enum CodecHalEventId)hal->id;
    idl->errorCode = hal->errorCode;
    idl->data1 = hal->data1;
    idl->data2 = hal->data2;
    idl->data = NULL;
    idl->dataLen = 0;
    if (hal->data != NULL && hal->dataSize > 0) {
        /* Copy the payload so it stays valid after the HAL callback returns. */
        idl->data = (uint8_t *)OsalMemAlloc(hal->dataSize);
        if (idl->data != NULL && memcpy_s(idl->data, hal->dataSize, hal->data, hal->dataSize) == EOK) {
            idl->dataLen = hal->dataSize;
        } else {
            OsalMemFree(idl->data);
            idl->data = NULL;
        }
    }
}
