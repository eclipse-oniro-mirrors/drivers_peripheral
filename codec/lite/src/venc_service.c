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
 * @file venc_hdi_service.c
 *
 * @brief Implements the encode interface of the lite video codec HDI.
 *
 * Every IVenc call is forwarded to the SoC encode HAL (codec_hal_api.h). The upper
 * ICodecHalCallback is tracked per channel and invoked from the HAL callback bridge.
 * The passthrough loader obtains the object through VencImplGetInstance().
 */

#include <securec.h>

#include "hdf_log.h"
#include "osal_mem.h"

#include "codec_types.h"

#define HDF_LOG_TAG venc_hdi

struct VencHdiService {
    struct IVenc interface;
};

static struct VencHdiService g_vencService; /* singleton, stateless besides the table */

/* ============================ HAL callback bridge ============================ */

static void VencHalOnEvent(void *user, const CodecHalEvent *event)
{
    struct CodecHdiChannel *channel = (struct CodecHdiChannel *)user;
    if (channel == NULL || channel->callback == NULL || channel->callback->OnEvent == NULL) {
        return;
    }
    struct CodecHalEvent idlEvent;
    CodecHdiHalToEvent(event, &idlEvent);
    (void)channel->callback->OnEvent(channel->callback, &idlEvent);
    if (idlEvent.data != NULL) {
        OsalMemFree(idlEvent.data);
    }
}

static void VencHalOnEncodedPacket(void *user, const CodecHalVencStream *pkt)
{
    struct CodecHdiChannel *channel = (struct CodecHdiChannel *)user;
    if (channel == NULL || channel->callback == NULL || channel->callback->OnEncodedPacket == NULL) {
        return;
    }
    struct VencHalStream idlStream;
    if (CodecHdiHalToVencStream(pkt, &idlStream) != CODEC_HDI_SUCCESS) {
        return;
    }
    (void)channel->callback->OnEncodedPacket(channel->callback, &idlStream);
    if (idlStream.buffer.chunks != NULL) {
        OsalMemFree(idlStream.buffer.chunks);
    }
}

static void VencHalOnDecodedFrame(void *user, const CodecHalVdecBuffer *frame)
{
    (void)user;
    (void)frame;
    /* Encode channels never receive decoded frames. */
}

static void VencHalOnStreamInfo(void *user, const CodecHalVdecAttr *info)
{
    (void)user;
    (void)info;
    /* Encode channels never receive stream info change. */
}

/* ============================ lifecycle methods ============================ */

static int32_t VencHdiInit(struct IVenc *self)
{
    (void)self;
    int32_t ret = CodecHdiInit();
    if (ret != CODEC_HDI_SUCCESS) {
        return ret;
    }
    return HAL_VencInit();
}

static int32_t VencHdiDeInit(struct IVenc *self)
{
    (void)self;
    CodecHdiFreeAllChannels(true);
    return HAL_VencDeInit();
}

static int32_t VencHdiCreate(struct IVenc *self, uint32_t *handle)
{
    (void)self;
    if (handle == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    int32_t ret = HAL_VencCreate(handle);
    if (ret != CODEC_HDI_SUCCESS) {
        return ret;
    }
    ret = CodecHdiAllocChannel(*handle, true);
    if (ret != CODEC_HDI_SUCCESS) {
        (void)HAL_VencDestroy(*handle);
        return ret;
    }
    return CODEC_HDI_SUCCESS;
}

static int32_t VencHdiDestroy(struct IVenc *self, uint32_t handle)
{
    (void)self;
    CodecHdiFreeChannel(handle, true);
    return HAL_VencDestroy(handle);
}

static int32_t VencHdiConfigure(struct IVenc *self, uint32_t handle, const struct VencHalAttr *attr)
{
    (void)self;
    if (attr == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    CodecHalVencAttr halAttr;
    CodecHdiAttrToHal(attr, &halAttr);
    return HAL_VencConfigure(handle, &halAttr);
}

static int32_t VencHdiPrepare(struct IVenc *self, uint32_t handle)
{
    (void)self;
    return HAL_VencPrepare(handle);
}

static int32_t VencHdiStart(struct IVenc *self, uint32_t handle)
{
    (void)self;
    return HAL_VencStart(handle);
}

static int32_t VencHdiStop(struct IVenc *self, uint32_t handle)
{
    (void)self;
    return HAL_VencStop(handle);
}

static int32_t VencHdiFlush(struct IVenc *self, uint32_t handle)
{
    (void)self;
    return HAL_VencFlush(handle);
}

static int32_t VencHdiReset(struct IVenc *self, uint32_t handle)
{
    (void)self;
    return HAL_VencReset(handle);
}

/* ============================ attribute methods ============================ */

static int32_t VencHdiSetAttr(struct IVenc *self, uint32_t handle, const struct VencHalAttr *attr)
{
    (void)self;
    if (attr == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    CodecHalVencAttr halAttr;
    CodecHdiAttrToHal(attr, &halAttr);
    return HAL_VencSetAttr(handle, &halAttr);
}

static int32_t VencHdiGetAttr(struct IVenc *self, uint32_t handle, struct VencHalAttr *attr)
{
    (void)self;
    if (attr == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    CodecHalVencAttr halAttr;
    int32_t ret = HAL_VencGetAttr(handle, &halAttr);
    if (ret != CODEC_HDI_SUCCESS) {
        return ret;
    }
    CodecHdiHalToAttr(&halAttr, attr);
    return CODEC_HDI_SUCCESS;
}

static int32_t VencHdiGetStatus(struct IVenc *self, uint32_t handle, struct VencStatus *status)
{
    (void)self;
    if (status == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    CodecHalVencStatus halStatus;
    int32_t ret = HAL_VencGetStatus(handle, &halStatus);
    if (ret != CODEC_HDI_SUCCESS) {
        return ret;
    }
    status->standard = (enum GraphicFrameStandard)halStatus.standard;
    status->curPicWidth = halStatus.curPicWidth;
    status->curPicHeight = halStatus.curPicHeight;
    status->statusSendFrameCnt = halStatus.statusSendFrameCnt;
    status->statusFreeSendFrameCnt = halStatus.statusFreeSendFrameCnt;
    status->statusGetFrameCnt = halStatus.statusGetFrameCnt;
    return CODEC_HDI_SUCCESS;
}

/* ============================ capability query ============================ */

static int32_t VencHdiQueryCapability(struct IVenc *self, struct VencHalCapability *capability)
{
    (void)self;
    if (capability == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    CodecHalVencCapability halCap;
    int32_t ret = HAL_VencQueryCapability(&halCap);
    if (ret != CODEC_HDI_SUCCESS) {
        return ret;
    }
    capability->standardSupport = NULL;
    capability->rcModeSupport = NULL;
    capability->pixelFormatSupport = NULL;
    capability->standardSupportLen = 0;
    capability->rcModeSupportLen = 0;
    capability->pixelFormatSupportLen = 0;

    capability->standardSupport = (bool *)OsalMemAlloc(sizeof(bool) * CODEC_HAL_STANDARD_MAX);
    capability->rcModeSupport = (bool *)OsalMemAlloc(sizeof(bool) * CODEC_HAL_RC_MODE_MAX);
    capability->pixelFormatSupport = (bool *)OsalMemAlloc(sizeof(bool) * CODEC_HAL_FORMAT_MAX);
    if (capability->standardSupport == NULL || capability->rcModeSupport == NULL ||
        capability->pixelFormatSupport == NULL) {
        OsalMemFree(capability->standardSupport);
        OsalMemFree(capability->rcModeSupport);
        OsalMemFree(capability->pixelFormatSupport);
        capability->standardSupport = NULL;
        capability->rcModeSupport = NULL;
        capability->pixelFormatSupport = NULL;
        return CODEC_HDI_ERR_NO_MEMORY;
    }
    for (uint32_t i = 0; i < CODEC_HAL_STANDARD_MAX; i++) {
        capability->standardSupport[i] = halCap.standardSupport[i];
    }
    for (uint32_t i = 0; i < CODEC_HAL_RC_MODE_MAX; i++) {
        capability->rcModeSupport[i] = halCap.rcModeSupport[i];
    }
    for (uint32_t i = 0; i < CODEC_HAL_FORMAT_MAX; i++) {
        capability->pixelFormatSupport[i] = halCap.pixelFormatSupport[i];
    }
    capability->standardSupportLen = CODEC_HAL_STANDARD_MAX;
    capability->rcModeSupportLen = CODEC_HAL_RC_MODE_MAX;
    capability->pixelFormatSupportLen = CODEC_HAL_FORMAT_MAX;
    capability->picWidthRange.minVal = halCap.picWidthRange.minVal;
    capability->picWidthRange.maxVal = halCap.picWidthRange.maxVal;
    capability->picHeightRange.minVal = halCap.picHeightRange.minVal;
    capability->picHeightRange.maxVal = halCap.picHeightRange.maxVal;
    capability->bitRateRange.minVal = halCap.bitRateRange.minVal;
    capability->bitRateRange.maxVal = halCap.bitRateRange.maxVal;
    capability->frameRateRange.minVal = halCap.frameRateRange.minVal;
    capability->frameRateRange.maxVal = halCap.frameRateRange.maxVal;
    capability->maxChannels = halCap.maxChannels;
    return CODEC_HDI_SUCCESS;
}

/* ============================ callback and extension ============================ */

static int32_t VencHdiRegisterCallback(struct IVenc *self, uint32_t handle,
    struct ICodecHalCallback *callbackObj)
{
    (void)self;
    struct CodecHdiChannel *channel = CodecHdiGetChannel(handle, true);
    if (channel == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    if (callbackObj == NULL) {
        /* An empty object unregisters the callbacks. */
        channel->callback = NULL;
        return CODEC_HDI_SUCCESS;
    }
    if (callbackObj->OnEvent == NULL && callbackObj->OnEncodedPacket == NULL &&
        callbackObj->OnDecodedFrame == NULL && callbackObj->OnStreamInfo == NULL) {
        channel->callback = NULL;
        return CODEC_HDI_SUCCESS;
    }
    channel->callback = callbackObj;
    CodecHalCallback halCb = {
        .onEvent = VencHalOnEvent,
        .onEncodedPacket = VencHalOnEncodedPacket,
        .onDecodedFrame = VencHalOnDecodedFrame,
        .onStreamInfo = VencHalOnStreamInfo,
        .user = channel,
    };
    return HAL_VencRegisterCallback(handle, halCb);
}

static int32_t VencHdiRequestIdr(struct IVenc *self, uint32_t handle, bool instant)
{
    (void)self;
    return HAL_VencRequestIdr(handle, instant);
}

/* ============================ buffer methods ============================ */

static int32_t VencHdiPushBuffer(struct IVenc *self, uint32_t handle, const struct VencHalFrame *frame,
    int32_t timeOut)
{
    (void)self;
    if (frame == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    CodecHalVencFrame halFrame;
    int32_t ret = CodecHdiVencFrameToHal(frame, &halFrame);
    if (ret != CODEC_HDI_SUCCESS) {
        return ret;
    }
    return HAL_VencPushBuffer(handle, &halFrame, timeOut);
}

static int32_t VencHdiAcquireBuffer(struct IVenc *self, uint32_t handle, struct VencHalStream *stream,
    int32_t timeOut)
{
    (void)self;
    if (stream == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    /* P2 fix: zero the stack buffer so a partially initialized HAL result
     * cannot propagate garbage chunk data into the IDL output. */
    CodecHalVencStream halStream = {0};
    int32_t ret = HAL_VencAcquireBuffer(handle, &halStream, timeOut);
    if (ret != CODEC_HDI_SUCCESS) {
        return ret;
    }
    return CodecHdiHalToVencStream(&halStream, stream);
}

static int32_t VencHdiReleaseBuffer(struct IVenc *self, uint32_t handle, const struct VencHalStream *stream)
{
    (void)self;
    if (stream == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    CodecHalGraphicFrame halFrame;
    CodecHdiFrameToHal(&stream->buffer, &halFrame);
    CodecHalVencStream halStream;
    halStream.buffer = halFrame;
    halStream.standard = (uint32_t)stream->standard;
    halStream.frameId = stream->frameId;
    halStream.pts = stream->pts;
    halStream.isFrameEnd = stream->isFrameEnd;
    halStream.naluType = stream->naluType;
    halStream.privData = stream->privData;
    return HAL_VencReleaseBuffer(handle, &halStream);
}

static int32_t VencHdiGetVersion(struct IVenc *self, uint32_t *majorVer, uint32_t *minorVer)
{
    (void)self;
    if (majorVer == NULL || minorVer == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    *majorVer = IVENC_MAJOR_VERSION;
    *minorVer = IVENC_MINOR_VERSION;
    return CODEC_HDI_SUCCESS;
}

struct IVenc *VencImplGetInstance(void)
{
    static bool inited = false;
    if (!inited) {
        g_vencService.interface.Init = VencHdiInit;
        g_vencService.interface.DeInit = VencHdiDeInit;
        g_vencService.interface.Create = VencHdiCreate;
        g_vencService.interface.Destroy = VencHdiDestroy;
        g_vencService.interface.Configure = VencHdiConfigure;
        g_vencService.interface.Prepare = VencHdiPrepare;
        g_vencService.interface.Start = VencHdiStart;
        g_vencService.interface.Stop = VencHdiStop;
        g_vencService.interface.Flush = VencHdiFlush;
        g_vencService.interface.Reset = VencHdiReset;
        g_vencService.interface.SetAttr = VencHdiSetAttr;
        g_vencService.interface.GetAttr = VencHdiGetAttr;
        g_vencService.interface.GetStatus = VencHdiGetStatus;
        g_vencService.interface.QueryCapability = VencHdiQueryCapability;
        g_vencService.interface.RegisterCallback = VencHdiRegisterCallback;
        g_vencService.interface.RequestIdr = VencHdiRequestIdr;
        g_vencService.interface.PushBuffer = VencHdiPushBuffer;
        g_vencService.interface.AcquireBuffer = VencHdiAcquireBuffer;
        g_vencService.interface.ReleaseBuffer = VencHdiReleaseBuffer;
        g_vencService.interface.GetVersion = VencHdiGetVersion;
        inited = true;
    }
    return &g_vencService.interface;
}

void VencImplRelease(struct IVenc *instance)
{
    (void)instance;
}
