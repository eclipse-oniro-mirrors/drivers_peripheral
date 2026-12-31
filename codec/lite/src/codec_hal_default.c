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
 * @file codec_hal_default.c
 *
 * @brief Default no-op stub of the SoC video codec HAL (HAL_Venc*/HAL_Vdec*).
 * Used when no SoC implementation is configured; every function returns
 * HDF_ERR_NOT_SUPPORT. See lite_hal_config.gni for the selection rule.
 */

#include "venc_api.h"
#include "venc_buffer_api.h"
#include "video_api.h"
#include "video_buffer_api.h"

#include "hdf_base.h"


int32_t HAL_VencInit(void)
{
    return HDF_ERR_NOT_SUPPORT;
}


int32_t HAL_VencDeInit(void)
{
    return HDF_ERR_NOT_SUPPORT;
}


int32_t HAL_VencCreate(uint32_t *handle)
{
    (void)handle;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VencDestroy(uint32_t handle)
{
    (void)handle;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VencConfigure(uint32_t handle, const VencHalAttr *attr)
{
    (void)handle;
    (void)attr;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VencPrepare(uint32_t handle)
{
    (void)handle;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VencStart(uint32_t handle)
{
    (void)handle;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VencStop(uint32_t handle)
{
    (void)handle;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VencFlush(uint32_t handle)
{
    (void)handle;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VencReset(uint32_t handle)
{
    (void)handle;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VencSetAttr(uint32_t handle, const VencHalAttr *attr)
{
    (void)handle;
    (void)attr;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VencGetAttr(uint32_t handle, VencHalAttr *attr)
{
    (void)handle;
    (void)attr;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VencGetStatus(uint32_t handle, VencStatus *status)
{
    (void)handle;
    (void)status;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VencQueryCapability(VencHalCapability *capability)
{
    (void)capability;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VencRegisterCallback(uint32_t handle, CodecHalCallback callback)
{
    (void)handle;
    (void)callback;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VencRequestIdr(uint32_t handle, bool instant)
{
    (void)handle;
    (void)instant;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VencPushBuffer(uint32_t handle, const VencHalFrame *frame, const int32_t timeOut)
{
    (void)handle;
    (void)frame;
    (void)timeOut;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VencAcquireBuffer(uint32_t handle, VencHalStream *stream, const int32_t timeOut)
{
    (void)handle;
    (void)stream;
    (void)timeOut;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VencReleaseBuffer(uint32_t handle, const VencHalStream *stream)
{
    (void)handle;
    (void)stream;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VdecInit(void)
{
    return HDF_ERR_NOT_SUPPORT;
}


int32_t HAL_VdecDeInit(void)
{
    return HDF_ERR_NOT_SUPPORT;
}


int32_t HAL_VdecCreate(uint32_t *handle)
{
    (void)handle;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VdecPrepare(uint32_t handle)
{
    (void)handle;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VdecStart(uint32_t handle)
{
    (void)handle;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VdecFlush(uint32_t handle)
{
    (void)handle;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VdecReset(uint32_t handle)
{
    (void)handle;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VdecStop(uint32_t handle)
{
    (void)handle;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VdecDestroy(uint32_t handle)
{
    (void)handle;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VdecPause(uint32_t handle)
{
    (void)handle;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VdecResume(uint32_t handle)
{
    (void)handle;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VdecConfigure(uint32_t handle, const VdecHalAttr *attr)
{
    (void)handle;
    (void)attr;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VdecGetParam(uint32_t handle, VdecParamType paramType, VdecParamInfo *paramInfo)
{
    (void)handle;
    (void)paramType;
    (void)paramInfo;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VdecSetParam(uint32_t handle, VdecParamType paramType, VdecParamInfo *paramInfo)
{
    (void)handle;
    (void)paramType;
    (void)paramInfo;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VdecQueryCapability(VdecHalCapability *capability)
{
    (void)capability;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VdecRegisterCallback(uint32_t handle, CodecHalCallback callback)
{
    (void)handle;
    (void)callback;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VdecRequestBuffer(VdecHalBuffer *vdecBuffer, int32_t timeOut)
{
    (void)vdecBuffer;
    (void)timeOut;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VdecPushBuffer(VdecHalBuffer *vdecBuffer)
{
    (void)vdecBuffer;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VdecAcquireBuffer(VdecHalBuffer *vdecBuffer, int32_t timeOut)
{
    (void)vdecBuffer;
    (void)timeOut;
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HAL_VdecReleaseBuffer(VdecHalBuffer *vdecBuffer)
{
    (void)vdecBuffer;
    return HDF_ERR_NOT_SUPPORT;
}
