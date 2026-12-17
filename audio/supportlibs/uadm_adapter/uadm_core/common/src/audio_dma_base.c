/*
 * Copyright (c) 2026 SwanLink (Jiangsu) Technology Development Co., LTD.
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

#include "audio_parse.h"
#include "audio_platform_if.h"
#include "audio_uhdf_log.h"

#define HDF_LOG_TAG            HDF_AUDIO_UADM
#define DMA_TRANSFER_MAX_COUNT 12 // Support 96000 ~ 8000 sampling rate

int32_t AudioDmaBufAlloc(struct PlatformData *data, enum AudioStreamType streamType)
{
    if (data != NULL && data->ops != NULL && data->ops->DmaBufAlloc != NULL) {
        return data->ops->DmaBufAlloc(data, streamType);
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_FAILURE;
}

int32_t AudioDmaBufFree(struct PlatformData *data, enum AudioStreamType streamType)
{
    if (data != NULL && data->ops != NULL && data->ops->DmaBufFree != NULL) {
        return data->ops->DmaBufFree(data, streamType);
    }

    AUDIO_FUNC_LOGE("dma ops interface is null");
    return HDF_FAILURE;
}

int32_t AudioDmaConfigHwParams(struct PlatformData *data, enum AudioStreamType streamType)
{
    if (data != NULL && data->ops != NULL && data->ops->DmaConfigHwParams != NULL) {
        return data->ops->DmaConfigHwParams(data, streamType);
    }

    AUDIO_FUNC_LOGE("dma ops interface is null");
    return HDF_FAILURE;
}

int32_t AudioDmaPrep(struct PlatformData *data, enum AudioStreamType streamType)
{
    if (data != NULL && data->ops != NULL && data->ops->DmaPrep != NULL) {
        return data->ops->DmaPrep(data, streamType);
    }

    AUDIO_FUNC_LOGE("dma ops interface is null");
    return HDF_FAILURE;
}

int32_t AudioDmaStart(struct PlatformData *data, enum AudioStreamType streamType)
{
    if (data != NULL && data->ops != NULL && data->ops->DmaStart != NULL) {
        return data->ops->DmaStart(data, streamType);
    }

    AUDIO_FUNC_LOGE("dma ops interface is null");
    return HDF_FAILURE;
}

int32_t AudioDmaPause(struct PlatformData *data, enum AudioStreamType streamType)
{
    if (data != NULL && data->ops != NULL && data->ops->DmaPause != NULL) {
        return data->ops->DmaPause(data, streamType);
    }

    AUDIO_FUNC_LOGE("dma ops interface is null");
    return HDF_FAILURE;
}

int32_t AudioDmaResume(struct PlatformData *data, enum AudioStreamType streamType)
{
    if (data != NULL && data->ops != NULL && data->ops->DmaResume != NULL) {
        return data->ops->DmaResume(data, streamType);
    }

    AUDIO_FUNC_LOGE("dma ops interface is null");
    return HDF_FAILURE;
}

int32_t AudioDmaWrite(
    struct PlatformData *data, uint32_t offset, uint32_t buffSize, char *buf, enum AudioStreamType streamType)
{
    if (data != NULL && data->ops != NULL && data->ops->DmaWrite != NULL) {
        return data->ops->DmaWrite(data, offset, buffSize, buf, streamType);
    }

    AUDIO_FUNC_LOGE("dma ops interface is null");
    return HDF_FAILURE;
}

int32_t AudioDmaRead(
    struct PlatformData *data, uint32_t offset, uint32_t buffSize, char *buf, enum AudioStreamType streamType)
{
    if (data != NULL && data->ops != NULL && data->ops->DmaRead != NULL) {
        return data->ops->DmaRead(data, offset, buffSize, buf, streamType);
    }

    AUDIO_FUNC_LOGE("dma ops interface is null");
    return HDF_FAILURE;
}

int32_t AudioDmaStop(struct PlatformData *data, enum AudioStreamType streamType)
{
    if (data != NULL && data->ops != NULL && data->ops->DmaStop != NULL) {
        return data->ops->DmaStop(data, streamType);
    }

    AUDIO_FUNC_LOGE("dma ops interface is null");
    return HDF_FAILURE;
}

int32_t AudioDmaPointer(struct PlatformData *data, enum AudioStreamType streamType, uint32_t *pointer)
{
    if (pointer == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }
    if (data != NULL && data->ops != NULL && data->ops->DmaPointer != NULL) {
        return data->ops->DmaPointer(data, streamType, pointer);
    }

    AUDIO_FUNC_LOGE("dma ops interface is null");
    return HDF_FAILURE;
}
