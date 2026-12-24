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
 * @file vdec_hdi_service.c
 *
 * @brief Implements the decode interface of the lite video codec HDI.
 *
 * Every IVdec call is forwarded to the SoC decode HAL (codec_hal_api.h). The upper
 * ICodecHalCallback is tracked per channel and invoked from the HAL callback bridge.
 * The passthrough loader obtains the object through VdecImplGetInstance().
 */

#include <securec.h>

#include "hdf_log.h"
#include "osal_mem.h"

#include "codec_types.h"

#define HDF_LOG_TAG vdec_hdi

struct VdecHdiService {
    struct IVdec interface;
};

static struct VdecHdiService g_vdecService; /* singleton, stateless besides the table */

/* ============================ HAL callback bridge ============================ */

static void VdecHalOnEvent(void *user, const CodecHalEvent *event)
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

static void VdecHalOnEncodedPacket(void *user, const CodecHalVencStream *pkt)
{
    (void)user;
    (void)pkt;
    /* Decode channels never receive encoded packets. */
}

static void VdecHalOnDecodedFrame(void *user, const CodecHalVdecBuffer *frame)
{
    struct CodecHdiChannel *channel = (struct CodecHdiChannel *)user;
    if (channel == NULL || channel->callback == NULL || channel->callback->OnDecodedFrame == NULL) {
        return;
    }
    struct VdecHalBuffer idlBuffer;
    if (CodecHdiHalToVdecBuffer(frame, &idlBuffer) != CODEC_HDI_SUCCESS) {
        return;
    }
    (void)channel->callback->OnDecodedFrame(channel->callback, &idlBuffer);
    if (idlBuffer.frame.chunks != NULL) {
        OsalMemFree(idlBuffer.frame.chunks);
    }
}

static void VdecHalOnStreamInfo(void *user, const CodecHalVdecAttr *info)
{
    struct CodecHdiChannel *channel = (struct CodecHdiChannel *)user;
    if (channel == NULL || channel->callback == NULL || channel->callback->OnStreamInfo == NULL) {
        return;
    }
    struct VdecHalAttr idlAttr;
    CodecHdiHalToVdecAttr(info, &idlAttr);
    (void)channel->callback->OnStreamInfo(channel->callback, &idlAttr);
}

/* ============================ lifecycle methods ============================ */

static int32_t VdecHdiInit(struct IVdec *self)
{
    (void)self;
    int32_t ret = CodecHdiInit();
    if (ret != CODEC_HDI_SUCCESS) {
        return ret;
    }
    return HAL_VdecInit();
}

static int32_t VdecHdiDeInit(struct IVdec *self)
{
    (void)self;
    CodecHdiFreeAllChannels(false);
    return HAL_VdecDeInit();
}

static int32_t VdecHdiCreate(struct IVdec *self, uint32_t *handle)
{
    (void)self;
    if (handle == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    int32_t ret = HAL_VdecCreate(handle);
    if (ret != CODEC_HDI_SUCCESS) {
        return ret;
    }
    ret = CodecHdiAllocChannel(*handle, false);
    if (ret != CODEC_HDI_SUCCESS) {
        (void)HAL_VdecDestroy(*handle);
        return ret;
    }
    return CODEC_HDI_SUCCESS;
}

static int32_t VdecHdiDestroy(struct IVdec *self, uint32_t handle)
{
    (void)self;
    CodecHdiFreeChannel(handle, false);
    return HAL_VdecDestroy(handle);
}

static int32_t VdecHdiPrepare(struct IVdec *self, uint32_t handle)
{
    (void)self;
    return HAL_VdecPrepare(handle);
}

static int32_t VdecHdiStart(struct IVdec *self, uint32_t handle)
{
    (void)self;
    return HAL_VdecStart(handle);
}

static int32_t VdecHdiFlush(struct IVdec *self, uint32_t handle)
{
    (void)self;
    return HAL_VdecFlush(handle);
}

static int32_t VdecHdiReset(struct IVdec *self, uint32_t handle)
{
    (void)self;
    return HAL_VdecReset(handle);
}

static int32_t VdecHdiStop(struct IVdec *self, uint32_t handle)
{
    (void)self;
    return HAL_VdecStop(handle);
}

static int32_t VdecHdiPause(struct IVdec *self, uint32_t handle)
{
    (void)self;
    return HAL_VdecPause(handle);
}

static int32_t VdecHdiResume(struct IVdec *self, uint32_t handle)
{
    (void)self;
    return HAL_VdecResume(handle);
}

static int32_t VdecHdiConfigure(struct IVdec *self, uint32_t handle, const struct VdecHalAttr *attr)
{
    (void)self;
    if (attr == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    CodecHalVdecAttr halAttr;
    CodecHdiVdecAttrToHal(attr, &halAttr);
    return HAL_VdecConfigure(handle, &halAttr);
}

/* ============================ parameter methods ============================ */

/*
 * The HAL side stores the parameter value in a union, so exactly one member
 * is active per parameter type. The HDI side uses a struct: only the member
 * selected by the parameter type is copied, so the other members never
 * overwrite the active value (VdecParamInfo contract, CodecTypes.idl).
 */
static int32_t VdecParamFieldToHal(enum VdecParamType paramType,
    const struct VdecParamInfo *paramInfo, CodecHalVdecParamInfo *halInfo)
{
    switch (paramType) {
        case VDEC_PARAM_TYPE_STANDARD:
        case VDEC_PARAM_TYPE_PIC_SIZE:
        case VDEC_PARAM_TYPE_PIXEL_FORMAT:
        case VDEC_PARAM_TYPE_FRAME_RATE:
            halInfo->uintValue = paramInfo->uintValue;
            return CODEC_HDI_SUCCESS;
        case VDEC_PARAM_TYPE_STREAM_SINGLE:
            halInfo->boolValue = paramInfo->boolValue;
            return CODEC_HDI_SUCCESS;
        default:
            return CODEC_HDI_ERR_INVALID_PARAM; /* HDI_ERR_INVALID_PARAM */
    }
}

static int32_t VdecParamFieldFromHal(enum VdecParamType paramType,
    const CodecHalVdecParamInfo *halInfo, struct VdecParamInfo *paramInfo)
{
    switch (paramType) {
        case VDEC_PARAM_TYPE_STANDARD:
        case VDEC_PARAM_TYPE_PIC_SIZE:
        case VDEC_PARAM_TYPE_PIXEL_FORMAT:
        case VDEC_PARAM_TYPE_FRAME_RATE:
            paramInfo->uintValue = halInfo->uintValue;
            return CODEC_HDI_SUCCESS;
        case VDEC_PARAM_TYPE_STREAM_SINGLE:
            paramInfo->boolValue = halInfo->boolValue;
            return CODEC_HDI_SUCCESS;
        default:
            return CODEC_HDI_ERR_INVALID_PARAM; /* HDI_ERR_INVALID_PARAM */
    }
}

static int32_t VdecHdiGetParam(struct IVdec *self, uint32_t handle, enum VdecParamType paramType,
    struct VdecParamInfo *paramInfo)
{
    (void)self;
    if (paramInfo == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    CodecHalVdecParamInfo halInfo;
    int32_t ret = HAL_VdecGetParam(handle, (uint32_t)paramType, &halInfo);
    if (ret != CODEC_HDI_SUCCESS) {
        return ret;
    }
    return VdecParamFieldFromHal(paramType, &halInfo, paramInfo);
}

static int32_t VdecHdiSetParam(struct IVdec *self, uint32_t handle, enum VdecParamType paramType,
    const struct VdecParamInfo *paramInfo)
{
    (void)self;
    if (paramInfo == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    CodecHalVdecParamInfo halInfo;
    int32_t ret = VdecParamFieldToHal(paramType, paramInfo, &halInfo);
    if (ret != CODEC_HDI_SUCCESS) {
        return ret;
    }
    return HAL_VdecSetParam(handle, (uint32_t)paramType, &halInfo);
}

/* ============================ capability query ============================ */

static int32_t VdecHdiQueryCapability(struct IVdec *self, struct VdecHalCapability *capability)
{
    (void)self;
    if (capability == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    CodecHalVdecCapability halCap;
    int32_t ret = HAL_VdecQueryCapability(&halCap);
    if (ret != CODEC_HDI_SUCCESS) {
        return ret;
    }
    capability->standardSupport = NULL;
    capability->profileSupport = NULL;
    capability->pixelFormatSupport = NULL;
    capability->stdCapability = NULL;
    capability->standardSupportLen = 0;
    capability->profileSupportLen = 0;
    capability->pixelFormatSupportLen = 0;
    capability->stdCapabilityLen = 0;

    capability->standardSupport = (bool *)OsalMemAlloc(sizeof(bool) * CODEC_HAL_STANDARD_MAX);
    capability->profileSupport = (bool *)OsalMemAlloc(sizeof(bool) * CODEC_HAL_PROFILE_MAX);
    capability->pixelFormatSupport = (bool *)OsalMemAlloc(sizeof(bool) * CODEC_HAL_FORMAT_MAX);
    capability->stdCapability = (struct VdecHalStandardCapability *)OsalMemAlloc(
        sizeof(struct VdecHalStandardCapability) * CODEC_HAL_STANDARD_MAX);
    if (capability->standardSupport == NULL || capability->profileSupport == NULL ||
        capability->pixelFormatSupport == NULL || capability->stdCapability == NULL) {
        OsalMemFree(capability->standardSupport);
        OsalMemFree(capability->profileSupport);
        OsalMemFree(capability->pixelFormatSupport);
        OsalMemFree(capability->stdCapability);
        capability->standardSupport = NULL;
        capability->profileSupport = NULL;
        capability->pixelFormatSupport = NULL;
        capability->stdCapability = NULL;
        return CODEC_HDI_ERR_NO_MEMORY;
    }
    for (uint32_t i = 0; i < CODEC_HAL_STANDARD_MAX; i++) {
        capability->standardSupport[i] = halCap.standardSupport[i];
        capability->stdCapability[i].width.minVal = halCap.stdCapability[i].width.minVal;
        capability->stdCapability[i].width.maxVal = halCap.stdCapability[i].width.maxVal;
        capability->stdCapability[i].height.minVal = halCap.stdCapability[i].height.minVal;
        capability->stdCapability[i].height.maxVal = halCap.stdCapability[i].height.maxVal;
        capability->stdCapability[i].frameRate.minVal = halCap.stdCapability[i].frameRate.minVal;
        capability->stdCapability[i].frameRate.maxVal = halCap.stdCapability[i].frameRate.maxVal;
        capability->stdCapability[i].bitrateRange.minVal = halCap.stdCapability[i].bitrateRange.minVal;
        capability->stdCapability[i].bitrateRange.maxVal = halCap.stdCapability[i].bitrateRange.maxVal;
        capability->stdCapability[i].maxLevelIdc = halCap.stdCapability[i].maxLevelIdc;
        capability->stdCapability[i].bitDepth8 = halCap.stdCapability[i].bitDepth8;
        capability->stdCapability[i].bitDepth10 = halCap.stdCapability[i].bitDepth10;
    }
    capability->standardSupportLen = CODEC_HAL_STANDARD_MAX;
    capability->stdCapabilityLen = CODEC_HAL_STANDARD_MAX;
    for (uint32_t i = 0; i < CODEC_HAL_PROFILE_MAX; i++) {
        capability->profileSupport[i] = halCap.profileSupport[i];
    }
    capability->profileSupportLen = CODEC_HAL_PROFILE_MAX;
    for (uint32_t i = 0; i < CODEC_HAL_FORMAT_MAX; i++) {
        capability->pixelFormatSupport[i] = halCap.pixelFormatSupport[i];
    }
    capability->pixelFormatSupportLen = CODEC_HAL_FORMAT_MAX;
    capability->maxConcurrentChannels = halCap.maxConcurrentChannels;
    capability->maxRefFrameNum = halCap.maxRefFrameNum;
    return CODEC_HDI_SUCCESS;
}

/* ============================ callback ============================ */

static int32_t VdecHdiRegisterCallback(struct IVdec *self, uint32_t handle,
    struct ICodecHalCallback *callbackObj)
{
    (void)self;
    struct CodecHdiChannel *channel = CodecHdiGetChannel(handle, false);
    if (channel == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    if (callbackObj == NULL) {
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
        .onEvent = VdecHalOnEvent,
        .onEncodedPacket = VdecHalOnEncodedPacket,
        .onDecodedFrame = VdecHalOnDecodedFrame,
        .onStreamInfo = VdecHalOnStreamInfo,
        .user = channel,
    };
    return HAL_VdecRegisterCallback(handle, halCb);
}

/* ============================ buffer methods ============================ */

static int32_t VdecHdiRequestBuffer(struct IVdec *self, struct VdecHalBuffer *vdecBuffer, int32_t timeOut)
{
    (void)self;
    if (vdecBuffer == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    /*
     * The caller fills in the driver handle before the request, so the buffer is
     * converted in both directions: the handle fields go in, the address fields
     * come back.
     */
    CodecHalVdecBuffer halBuffer;
    if (vdecBuffer->frame.chunks != NULL && vdecBuffer->frame.chunksLen > 0) {
        if (CodecHdiVdecBufferToHal(vdecBuffer, &halBuffer) != CODEC_HDI_SUCCESS) {
            return CODEC_HDI_FAILURE;
        }
    } else {
        (void)memset_s(&halBuffer, sizeof(CodecHalVdecBuffer), 0, sizeof(CodecHalVdecBuffer));
        halBuffer.frame.drvHandle = vdecBuffer->frame.drvHandle;
        halBuffer.frameId = vdecBuffer->frameId;
        halBuffer.isEos = vdecBuffer->isEos;
        halBuffer.pts = vdecBuffer->pts;
    }
    int32_t ret = HAL_VdecRequestBuffer(&halBuffer, timeOut);
    if (ret != CODEC_HDI_SUCCESS) {
        return ret;
    }
    vdecBuffer->frame.format = (enum GraphicFrameFormat)halBuffer.frame.format;
    vdecBuffer->frame.width = halBuffer.frame.width;
    vdecBuffer->frame.height = halBuffer.frame.height;
    vdecBuffer->frame.context = halBuffer.frame.context;
    vdecBuffer->frame.drvHandle = halBuffer.frame.drvHandle;
    vdecBuffer->frameId = halBuffer.frameId;
    vdecBuffer->offset = halBuffer.offset;
    vdecBuffer->isEos = halBuffer.isEos;
    vdecBuffer->pts = halBuffer.pts;
    /* Keep the caller-owned chunks array; fill at most its capacity.
     * P2 fix: also cap at the HAL fixed array bound so a malformed
     * chunkCount cannot make the loop read past halBuffer.frame.chunks. */
    if (vdecBuffer->frame.chunks != NULL && vdecBuffer->frame.chunksLen > 0) {
        uint32_t count = halBuffer.frame.chunkCount;
        if (count > vdecBuffer->frame.chunksLen) {
            count = vdecBuffer->frame.chunksLen;
        }
        if (count > CODEC_HAL_FRAME_MAX_CHUNK_NUM) {
            count = CODEC_HAL_FRAME_MAX_CHUNK_NUM;
        }
        for (uint32_t i = 0; i < count; i++) {
            vdecBuffer->frame.chunks[i].virAddr = halBuffer.frame.chunks[i].virAddr;
            vdecBuffer->frame.chunks[i].phyAddr = halBuffer.frame.chunks[i].phyAddr;
            vdecBuffer->frame.chunks[i].size = halBuffer.frame.chunks[i].size;
            vdecBuffer->frame.chunks[i].stride = halBuffer.frame.chunks[i].stride;
        }
    }
    return CODEC_HDI_SUCCESS;
}

static int32_t VdecHdiPushBuffer(struct IVdec *self, const struct VdecHalBuffer *vdecBuffer)
{
    (void)self;
    if (vdecBuffer == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    CodecHalVdecBuffer halBuffer;
    int32_t ret = CodecHdiVdecBufferToHal(vdecBuffer, &halBuffer);
    if (ret != CODEC_HDI_SUCCESS) {
        return ret;
    }
    return HAL_VdecPushBuffer(&halBuffer);
}

static int32_t VdecHdiAcquireBuffer(struct IVdec *self, struct VdecHalBuffer *vdecBuffer, int32_t timeOut)
{
    (void)self;
    if (vdecBuffer == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    CodecHalVdecBuffer halBuffer;
    (void)memset_s(&halBuffer, sizeof(CodecHalVdecBuffer), 0, sizeof(CodecHalVdecBuffer));
    halBuffer.frame.drvHandle = vdecBuffer->frame.drvHandle;
    int32_t ret = HAL_VdecAcquireBuffer(&halBuffer, timeOut);
    if (ret != CODEC_HDI_SUCCESS) {
        return ret;
    }
    return CodecHdiHalToVdecBuffer(&halBuffer, vdecBuffer);
}

static int32_t VdecHdiReleaseBuffer(struct IVdec *self, const struct VdecHalBuffer *vdecBuffer)
{
    (void)self;
    if (vdecBuffer == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    CodecHalVdecBuffer halBuffer;
    int32_t ret = CodecHdiVdecBufferToHal(vdecBuffer, &halBuffer);
    if (ret != CODEC_HDI_SUCCESS) {
        return ret;
    }
    return HAL_VdecReleaseBuffer(&halBuffer);
}

static int32_t VdecHdiGetVersion(struct IVdec *self, uint32_t *majorVer, uint32_t *minorVer)
{
    (void)self;
    if (majorVer == NULL || minorVer == NULL) {
        return CODEC_HDI_ERR_INVALID_PARAM;
    }
    *majorVer = IVDEC_MAJOR_VERSION;
    *minorVer = IVDEC_MINOR_VERSION;
    return CODEC_HDI_SUCCESS;
}

struct IVdec *VdecImplGetInstance(void)
{
    static bool inited = false;
    if (!inited) {
        g_vdecService.interface.Init = VdecHdiInit;
        g_vdecService.interface.DeInit = VdecHdiDeInit;
        g_vdecService.interface.Create = VdecHdiCreate;
        g_vdecService.interface.Prepare = VdecHdiPrepare;
        g_vdecService.interface.Start = VdecHdiStart;
        g_vdecService.interface.Flush = VdecHdiFlush;
        g_vdecService.interface.Reset = VdecHdiReset;
        g_vdecService.interface.Stop = VdecHdiStop;
        g_vdecService.interface.Destroy = VdecHdiDestroy;
        g_vdecService.interface.Pause = VdecHdiPause;
        g_vdecService.interface.Resume = VdecHdiResume;
        g_vdecService.interface.Configure = VdecHdiConfigure;
        g_vdecService.interface.GetParam = VdecHdiGetParam;
        g_vdecService.interface.SetParam = VdecHdiSetParam;
        g_vdecService.interface.QueryCapability = VdecHdiQueryCapability;
        g_vdecService.interface.RegisterCallback = VdecHdiRegisterCallback;
        g_vdecService.interface.RequestBuffer = VdecHdiRequestBuffer;
        g_vdecService.interface.PushBuffer = VdecHdiPushBuffer;
        g_vdecService.interface.AcquireBuffer = VdecHdiAcquireBuffer;
        g_vdecService.interface.ReleaseBuffer = VdecHdiReleaseBuffer;
        g_vdecService.interface.GetVersion = VdecHdiGetVersion;
        inited = true;
    }
    return &g_vdecService.interface;
}

void VdecImplRelease(struct IVdec *instance)
{
    (void)instance;
}
