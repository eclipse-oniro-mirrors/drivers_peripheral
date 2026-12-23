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

#include "audio_codec_if.h"
#include "audio_core.h"
#include "audio_host.h"
#include "audio_parse.h"
#include "audio_sapm.h"
#include "audio_uhdf_log.h"
#include "device_common.h"
#include "dma_driver.h"

static void AudioFreeHdfSBuf(struct HdfSBuf *sBuf, struct HdfSBuf *reply)
{
    if (sBuf != NULL) {
        HdfSbufRecycle(sBuf);
    }
    if (reply != NULL) {
        HdfSbufRecycle(reply);
    }
}


#define HDF_LOG_TAG HDF_AUDIO_DMA_DRIVER

#define AUDIO_REPLY_EXTEND   64
#define AUDIO_SIZE_FRAME_16K (16 * 1024)
#define BIT_TO_BYTE          8

int32_t DmaInit(struct PlatformData *platformData, const char *devDmaServiceName)
{
    int ret;
    struct HdfIoService *serv = NULL;

    if (platformData == NULL || devDmaServiceName == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    serv = HdfIoServiceBind(devDmaServiceName);
    if (serv == NULL) {
        AUDIO_FUNC_LOGE("fail to get service %{public}s", devDmaServiceName);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&serv->object, AUDIODRV_CTL_IOCTL_INIT, NULL, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        HdfIoServiceRecycle(serv);
        return ret;
    }
    platformData->dmaService = serv;

    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t DmaBufAlloc(struct PlatformData *platformData, const enum AudioStreamType streamType)
{
    uint32_t cirBufMax;
    int ret;

    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = NULL;
    struct HdfSBuf *reply = NULL;
    if (!AudioSbufObtainPair(&data, &reply)) {
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    if (streamType == AUDIO_CAPTURE_STREAM) {
        cirBufMax = platformData->captureBufInfo.cirBufMax;
    } else {
        cirBufMax = platformData->renderBufInfo.cirBufMax;
    }

    if (!HdfSbufWriteUint32(data, cirBufMax)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }
    if (platformData->dmaService == NULL) {
        AUDIO_FUNC_LOGE("dmaService is null");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI("AUDIODRV_CTL_IOCTL_BUFFER_ALLOC: %{public}d", AUDIODRV_CTL_IOCTL_BUFFER_ALLOC);

    ret = AudioServiceDispatch(&platformData->dmaService->object, AUDIODRV_CTL_IOCTL_BUFFER_ALLOC, data, reply);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, reply);
        return ret;
    }

    AudioFreeHdfSBufs(data, reply);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t DmaBufFree(struct PlatformData *platformData, const enum AudioStreamType streamType)
{
    int ret;
    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = HdfSbufObtainDefaultSize();
    if (data == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain data reply");
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    if (platformData->dmaService == NULL) {
        AUDIO_FUNC_LOGE("dmaService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&platformData->dmaService->object, AUDIODRV_CTL_IOCTL_BUFFER_FREE, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t DmaPrep(const struct PlatformData *platformData, const enum AudioStreamType streamType)
{
    int ret;
    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = HdfSbufObtainDefaultSize();
    if (data == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain data reply");
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    if (platformData->dmaService == NULL) {
        AUDIO_FUNC_LOGE("dmaService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&platformData->dmaService->object, AUDIODRV_CTL_IOCTL_PREPARE, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

static void CalcFrameSizeAndCirBufSize(
    enum AudioStreamType streamType, struct PlatformData *platformData, uint32_t *frameSize, uint32_t *cirBufSize)
{
    if (streamType == AUDIO_RENDER_STREAM) {
        AUDIO_FUNC_LOGI("channels: %{public}d bitWidth: %{public}d rate: %{public}d ",
            platformData->renderPcmInfo.channels, platformData->renderPcmInfo.bitWidth,
            platformData->renderPcmInfo.rate);
        *frameSize = platformData->renderPcmInfo.channels * platformData->renderPcmInfo.bitWidth / BIT_TO_BYTE;
        *cirBufSize = platformData->renderBufInfo.cirBufSize;
    } else {
        AUDIO_FUNC_LOGI("channels: %{public}d bitWidth: %{public}d rate: %{public}d ",
            platformData->capturePcmInfo.channels, platformData->capturePcmInfo.bitWidth,
            platformData->capturePcmInfo.rate);
        *frameSize = platformData->capturePcmInfo.channels * platformData->capturePcmInfo.bitWidth / BIT_TO_BYTE;
        *cirBufSize = platformData->captureBufInfo.cirBufSize;
    }
}

static int32_t WriteHwParamsToSBuf(
    struct HdfSBuf *data, enum AudioStreamType streamType, uint32_t frameSize, uint32_t cirBufSize)
{
    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        return HDF_FAILURE;
    }

    if (!HdfSbufWriteUint32(data, frameSize)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        return HDF_FAILURE;
    }

    if (!HdfSbufWriteUint32(data, cirBufSize)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

int32_t DmaConfigHwParams(struct PlatformData *platformData, enum AudioStreamType streamType)
{
    int32_t ret;
    uint32_t frameSize;
    uint32_t cirBufSize;
    struct HdfSBuf *data = NULL;

    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    data = HdfSbufObtainDefaultSize();
    if (data == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain data reply");
        return HDF_DEV_ERR_NO_MEMORY;
    }

    CalcFrameSizeAndCirBufSize(streamType, platformData, &frameSize, &cirBufSize);

    ret = WriteHwParamsToSBuf(data, streamType, frameSize, cirBufSize);
    if (ret != HDF_SUCCESS) {
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    if (platformData->dmaService == NULL) {
        AUDIO_FUNC_LOGE("dmaService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&platformData->dmaService->object, AUDIODRV_CTL_IOCTL_HARDWARE_PARAMS, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t DmaStart(struct PlatformData *platformData, enum AudioStreamType streamType)
{
    int ret;
    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = HdfSbufObtainDefaultSize();
    if (data == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain data reply");
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    if (platformData->dmaService == NULL) {
        AUDIO_FUNC_LOGE("dmaService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&platformData->dmaService->object, AUDIODRV_CTL_IOCTL_START, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t DmaWrite(struct PlatformData *platformData, uint32_t offset, uint32_t buffSize, char *buffer,
    enum AudioStreamType streamType)
{
    int ret;
    if (platformData == NULL || buffer == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    size_t sbufSize = buffSize + 64;
    struct HdfSBuf *data = HdfSbufTypedObtainCapacity(SBUF_RAW, sbufSize);
    if (data == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain data reply");
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBuf(NULL, data);
        return HDF_FAILURE;
    }
    if (!HdfSbufWriteUint32(data, offset)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBuf(NULL, data);
        return HDF_FAILURE;
    }
    if (!HdfSbufWriteUint32(data, buffSize)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBuf(NULL, data);
        return HDF_FAILURE;
    }
    if (!HdfSbufWriteBuffer(data, buffer, (uint32_t)buffSize)) {
        AUDIO_FUNC_LOGE("[HdfSbufWriteBuffer]-[buffer] failed!");
        return HDF_FAILURE;
    }
    if (platformData->dmaService == NULL) {
        AUDIO_FUNC_LOGE("dmaService is null");
        AudioFreeHdfSBuf(NULL, data);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&platformData->dmaService->object, AUDIODRV_CTL_IOCTL_WRITE, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBuf(NULL, data);
        return ret;
    }

    AudioFreeHdfSBuf(data, NULL);
    return HDF_SUCCESS;
}

static int32_t DmaReadWriteRequestParams(
    struct HdfSBuf *data, enum AudioStreamType streamType, uint32_t offset, uint32_t buffSize)
{
    if (data == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }
    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 streamType failed!");
        return HDF_FAILURE;
    }
    if (!HdfSbufWriteUint32(data, offset)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 offset failed!");
        return HDF_FAILURE;
    }
    if (!HdfSbufWriteUint32(data, buffSize)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 buffSize failed!");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static int32_t DmaReadProcessResponse(struct HdfSBuf *reply, char *buffer)
{
    int ret;
    uint32_t dataSize = 0;
    char *frame = NULL;
    if (reply == NULL || buffer == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    if (!HdfSbufReadBuffer(reply, (const void **)&frame, &dataSize)) {
        AUDIO_FUNC_LOGE("[HdfSbufReadBuffer]-[frame] failed!");
        return HDF_FAILURE;
    }

    if (dataSize > FRAME_DATA) {
        AUDIO_FUNC_LOGE("DataSize overflow!");
        return HDF_FAILURE;
    }

    ret = memcpy_s(buffer, FRAME_DATA, frame, dataSize);
    if (ret != 0) {
        AUDIO_FUNC_LOGE("memcpy_s failed!");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

int32_t DmaRead(struct PlatformData *platformData, uint32_t offset, uint32_t buffSize, char *buffer,
    enum AudioStreamType streamType)
{
    int ret;
    struct HdfSBuf *data = NULL;
    struct HdfSBuf *reply = NULL;

    if (platformData == NULL || buffer == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    data = HdfSbufObtainDefaultSize();
    if (data == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain data reply");
        return HDF_DEV_ERR_NO_MEMORY;
    }

    reply = HdfSbufTypedObtainCapacity(SBUF_RAW, (AUDIO_SIZE_FRAME_16K + AUDIO_REPLY_EXTEND));
    if (reply == NULL) {
        AUDIO_FUNC_LOGE("HdfSbufTypedObtainCapacity replySize failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_DEV_ERR_NO_MEMORY;
    }

    ret = DmaReadWriteRequestParams(data, streamType, offset, buffSize);
    if (ret != HDF_SUCCESS) {
        AudioFreeHdfSBufs(data, reply);
        return ret;
    }

    if (platformData->dmaService == NULL) {
        AUDIO_FUNC_LOGE("dmaService is null");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&platformData->dmaService->object, AUDIODRV_CTL_IOCTL_READ, data, reply);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, reply);
        return ret;
    }

    ret = DmaReadProcessResponse(reply, buffer);
    if (ret != HDF_SUCCESS) {
        AudioFreeHdfSBufs(data, reply);
        return ret;
    }

    AudioFreeHdfSBufs(data, reply);
    return HDF_SUCCESS;
}

int32_t DmaStop(struct PlatformData *platformData, enum AudioStreamType streamType)
{
    int ret;
    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = HdfSbufObtainDefaultSize();
    if (data == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain data reply");
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    if (platformData->dmaService == NULL) {
        AUDIO_FUNC_LOGE("dmaService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&platformData->dmaService->object, AUDIODRV_CTL_IOCTL_STOP, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t DmaPause(struct PlatformData *platformData, enum AudioStreamType streamType)
{
    int ret;
    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = HdfSbufObtainDefaultSize();
    if (data == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain data reply");
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    if (platformData->dmaService == NULL) {
        AUDIO_FUNC_LOGE("dmaService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&platformData->dmaService->object, AUDIODRV_CTL_IOCTL_PAUSE, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t DmaResume(struct PlatformData *platformData, enum AudioStreamType streamType)
{
    int ret;
    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = HdfSbufObtainDefaultSize();
    if (data == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain data reply");
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    if (platformData->dmaService == NULL) {
        AUDIO_FUNC_LOGE("dmaService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&platformData->dmaService->object, AUDIODRV_CTL_IOCTL_RESUME, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t DmaPointer(struct PlatformData *platformData, enum AudioStreamType streamType, uint32_t *pointer)
{
    int ret;
    if (platformData == NULL || pointer == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }
    struct HdfSBuf *data = NULL;
    struct HdfSBuf *reply = NULL;
    if (!AudioSbufObtainPair(&data, &reply)) {
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }
    if (platformData->dmaService == NULL) {
        AUDIO_FUNC_LOGE("dmaService is null");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&platformData->dmaService->object, AUDIODRV_CTL_IOCTL_POINTER, data, reply);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, reply);
        return ret;
    }

    if (!HdfSbufReadUint32(reply, pointer)) {
        AUDIO_FUNC_LOGE("failed to get mmap position sBuf!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    AudioFreeHdfSBufs(data, reply);
    return HDF_SUCCESS;
}

int32_t DmaRelease(const struct PlatformData *platformData)
{
    int ret;
    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }
    if (platformData->dmaService == NULL) {
        AUDIO_FUNC_LOGE("daiService is null");
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&platformData->dmaService->object, AUDIODRV_CTL_IOCTL_RELEASE, NULL, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send dma release");
        return ret;
    }
    HdfIoServiceRecycle(platformData->dmaService);
    return HDF_SUCCESS;
}
