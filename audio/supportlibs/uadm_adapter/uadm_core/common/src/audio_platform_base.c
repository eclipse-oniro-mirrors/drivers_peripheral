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

#include "audio_platform_base.h"
#include "audio_dma_base.h"
#include "audio_host.h"
#include "audio_sapm.h"
#include "audio_uhdf_log.h"
#include "hdf_base.h"
#include "inttypes.h"
#include "osal_time.h"

#define HDF_LOG_TAG HDF_AUDIO_UADM

#define MAX_PERIOD_SIZE        (16 * 1024)
#define MIN_PERIOD_SIZE        (2 * 1024)
#define SECOND_TO_MILLISECOND  1000
#define MAX_TRANSFER_BUFF_SIZE (16 * 1024)
#define CAPTURE_BUFFER_SIZE    (64 * 1024)

const int32_t PCM_PERIOD_COUNT = 4;
const int32_t RENDER_TRAF_BUF_SIZE = 1024;
const int32_t TIME_OUT_CONST = 50;
const int32_t SLEEP_TIME = 5;
#define AUDIO_PNP_MSG_LEN 256
#define INTERLEAVED       1
const int32_t MIN_PERIOD_SILENCE_THRESHOLD = (1 * 1024);
const int32_t MAX_PERIOD_SILENCE_THRESHOLD = (16 * 1024);
const uint32_t DATA_OFFSET_2 = 2;
const uint32_t DATA_OFFSET_8 = 8;
const uint32_t DATA_OFFSET_24 = 24;
const uint32_t SAMPLE_SIZE_2 = 2;
const uint32_t SAMPLE_SIZE_3 = 3;
const uint32_t SAMPLE_SIZE_4 = 4;

uint32_t SysReadl(unsigned long addr)
{
    return *(volatile uint32_t *)(uintptr_t)(addr);
}

void SysWritel(unsigned long addr, uint32_t value)
{
    *(volatile uint32_t *)(uintptr_t)(addr) = value;
}

struct PlatformData *PlatformDataFromCard(const struct AudioCard *card)
{
    if (card == NULL || card->rtd == NULL || card->rtd->platform == NULL) {
        AUDIO_FUNC_LOGE("param is null.");
        return NULL;
    }
    return card->rtd->platform->devData;
}

uint32_t AudioBytesToFrames(uint32_t frameBits, uint32_t size)
{
    if (size == 0) {
        AUDIO_FUNC_LOGE("size is null.");
        return 0;
    } else {
        return (frameBits / size);
    }
}

int32_t AudioDataBigEndianChange(char *data, uint32_t dataLen, enum DataBitWidth bitWidth)
{
    if (data == NULL || dataLen == 0) {
        AUDIO_FUNC_LOGE("param is null.");
        return HDF_ERR_INVALID_PARAM;
    }

    if (bitWidth == DATA_BIT_WIDTH8) {
        return HDF_SUCCESS;
    }

    uint32_t i;
    switch (bitWidth) {
        case DATA_BIT_WIDTH16: {
            uint16_t *pData16 = (uint16_t *)data;
            uint32_t sampleCount = dataLen / SAMPLE_SIZE_2;

            for (i = 0; i < sampleCount; i++) {
                uint16_t value = pData16[i];
                pData16[i] = ((value & 0x00FF) << DATA_OFFSET_8) | ((value & 0xFF00) >> DATA_OFFSET_8);
            }
            break;
        }
        case DATA_BIT_WIDTH24: {
            uint32_t sampleCount = dataLen / SAMPLE_SIZE_3;

            for (i = 0; i < sampleCount; i++) {
                uint32_t offset = i * SAMPLE_SIZE_3;
                uint8_t temp = data[offset];
                data[offset] = data[offset + DATA_OFFSET_2];
                data[offset + DATA_OFFSET_2] = temp;
            }
            break;
        }
        case DATA_BIT_WIDTH32: {
            uint32_t *pData32 = (uint32_t *)data;
            uint32_t sampleCount = dataLen / SAMPLE_SIZE_4;

            for (i = 0; i < sampleCount; i++) {
                uint32_t value = pData32[i];
                pData32[i] = ((value & 0x000000FF) << DATA_OFFSET_24) | ((value & 0x0000FF00) << DATA_OFFSET_8) |
                    ((value & 0x00FF0000) >> DATA_OFFSET_8) | ((value & 0xFF000000) >> DATA_OFFSET_24);
            }
            break;
        }
        default:
            AUDIO_FUNC_LOGE("bitWidth: %d is not define.", bitWidth);
            return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

int32_t AudioFormatToBitWidth(enum AudioFormat format, uint32_t *bitWidth)
{
    if (bitWidth == NULL) {
        AUDIO_FUNC_LOGE("bitWidth is null.");
        return HDF_ERR_INVALID_PARAM;
    }
    switch (format) {
        case AUDIO_FORMAT_TYPE_PCM_8_BIT:
            *bitWidth = DATA_BIT_WIDTH8;
            break;

        case AUDIO_FORMAT_TYPE_PCM_16_BIT:
            *bitWidth = DATA_BIT_WIDTH16;
            break;

        case AUDIO_FORMAT_TYPE_PCM_24_BIT:
            *bitWidth = DATA_BIT_WIDTH24;
            break;

        case AUDIO_FORMAT_TYPE_PCM_32_BIT:
            *bitWidth = DATA_BIT_WIDTH32;
            break;

        default:
            AUDIO_FUNC_LOGE("format: %d is not define.", format);
            return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

int32_t AudioFormatToSampleFormat(enum AudioFormat format, uint32_t *sampleFormat)
{
    if (sampleFormat == NULL) {
        AUDIO_FUNC_LOGE("bitWidth is null.");
        return HDF_ERR_INVALID_PARAM;
    }
    switch (format) {
        case AUDIO_FORMAT_TYPE_PCM_8_BIT:
            *sampleFormat = AUDIO_SAMPLE_FORMAT_U8;
            break;

        case AUDIO_FORMAT_TYPE_PCM_16_BIT:
            *sampleFormat = AUDIO_SAMPLE_FORMAT_S16;
            break;

        case AUDIO_FORMAT_TYPE_PCM_24_BIT:
            *sampleFormat = AUDIO_SAMPLE_FORMAT_S24;
            break;

        case AUDIO_FORMAT_TYPE_PCM_32_BIT:
            *sampleFormat = AUDIO_SAMPLE_FORMAT_U32;
            break;

        default:
            AUDIO_FUNC_LOGE("format: %d is not define.", format);
            return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

int32_t AudioSampleFormatToFormat(uint32_t sampleFormat, enum AudioFormat *format)
{
    if (format == NULL) {
        AUDIO_FUNC_LOGE("format is null.");
        return HDF_ERR_INVALID_PARAM;
    }
    switch (sampleFormat) {
        case AUDIO_SAMPLE_FORMAT_U8:
            *format = AUDIO_FORMAT_TYPE_PCM_8_BIT;
            break;

        case AUDIO_SAMPLE_FORMAT_S16:
            *format = AUDIO_FORMAT_TYPE_PCM_16_BIT;
            break;

        case AUDIO_SAMPLE_FORMAT_S24:
            *format = AUDIO_FORMAT_TYPE_PCM_24_BIT;
            break;

        case AUDIO_SAMPLE_FORMAT_U32:
            *format = AUDIO_FORMAT_TYPE_PCM_32_BIT;
            break;

        default:
            AUDIO_FUNC_LOGE("sampleFormat: %d is not define.", sampleFormat);
            return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

int32_t AudioSetPcmInfo(struct PlatformData *platformData, const struct AudioPcmHwParams *param)
{
    if (platformData == NULL || param == NULL) {
        AUDIO_FUNC_LOGE("platform is NULL.");
        return HDF_ERR_INVALID_PARAM;
    }
    platformData->renderBufInfo.chnId = 0;
    platformData->captureBufInfo.chnId = 0;

    if (param->streamType == AUDIO_RENDER_STREAM) {
        if (AudioFormatToBitWidth(param->format, &platformData->renderPcmInfo.bitWidth) != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("renderPcmInfo is failure");
            return HDF_FAILURE;
        }
        platformData->renderPcmInfo.rate = param->rate;
        platformData->renderPcmInfo.frameSize = param->channels * platformData->renderPcmInfo.bitWidth / BITSTOBYTE;
        platformData->renderPcmInfo.channels = param->channels;

        platformData->renderPcmInfo.isBigEndian = param->isBigEndian;
        platformData->renderPcmInfo.isSignedData = param->isSignedData;

        platformData->renderPcmInfo.startThreshold = param->startThreshold;
        platformData->renderPcmInfo.stopThreshold = param->stopThreshold;
        platformData->renderPcmInfo.silenceThreshold = param->silenceThreshold;

        platformData->renderPcmInfo.interleaved = INTERLEAVED;
        platformData->renderPcmInfo.streamType = param->streamType;
    } else if (param->streamType == AUDIO_CAPTURE_STREAM) {
        if (AudioFormatToBitWidth(param->format, &platformData->capturePcmInfo.bitWidth) != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("capturePcmInfo is failure");
            return HDF_FAILURE;
        }
        platformData->capturePcmInfo.rate = param->rate;
        platformData->capturePcmInfo.frameSize = param->channels * platformData->capturePcmInfo.bitWidth / BITSTOBYTE;
        platformData->capturePcmInfo.channels = param->channels;

        platformData->capturePcmInfo.isBigEndian = param->isBigEndian;
        platformData->capturePcmInfo.isSignedData = param->isSignedData;

        platformData->capturePcmInfo.startThreshold = param->startThreshold;
        platformData->capturePcmInfo.stopThreshold = param->stopThreshold;
        platformData->capturePcmInfo.silenceThreshold = param->silenceThreshold;

        platformData->capturePcmInfo.interleaved = INTERLEAVED;
        platformData->capturePcmInfo.streamType = param->streamType;
    } else {
        AUDIO_FUNC_LOGE("streamType is invalid.");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

int32_t AudioSetRenderBufInfo(struct PlatformData *data, const struct AudioPcmHwParams *param)
{
    uint32_t size;

    if (data == NULL || param == NULL) {
        AUDIO_FUNC_LOGE("platform is NULL.");
        return HDF_ERR_INVALID_PARAM;
    }

    if (param->period < MIN_PERIOD_SIZE || param->period > MAX_PERIOD_SIZE) {
        AUDIO_FUNC_LOGE("periodSize is invalid %{public}d.", param->period);
        return HDF_FAILURE;
    }
    data->renderBufInfo.periodSize =
        param->period * data->renderPcmInfo.bitWidth * data->renderPcmInfo.channels / BITSTOBYTE;
    data->renderBufInfo.periodCount = PCM_PERIOD_COUNT;
    data->renderBufInfo.trafBufSize = RENDER_TRAF_BUF_SIZE;

    size = data->renderBufInfo.periodCount * data->renderBufInfo.periodSize;
    if (size < MIN_BUFF_SIZE || size > MAX_BUFF_SIZE) {
        AUDIO_FUNC_LOGE("buffSize is invalid.");
        return HDF_FAILURE;
    }

    data->renderBufInfo.cirBufSize = size;
    AUDIO_FUNC_LOGI("cirBufSize: %{public}d", size);
    return HDF_SUCCESS;
}

int32_t AudioSetCaptureBufInfo(struct PlatformData *data, const struct AudioPcmHwParams *param)
{
    uint32_t trafBufSize;
    if (data == NULL || param == NULL) {
        AUDIO_FUNC_LOGE("platform is NULL.");
        return HDF_ERR_INVALID_PARAM;
    }

    if (param->period < MIN_PERIOD_SIZE || param->period > MAX_PERIOD_SIZE) {
        AUDIO_FUNC_LOGE("periodSize is invalid %d.", param->period);
        return HDF_FAILURE;
    }
    data->captureBufInfo.periodSize =
        param->period * data->capturePcmInfo.bitWidth * data->capturePcmInfo.channels / BITSTOBYTE;
    data->captureBufInfo.periodCount = PCM_PERIOD_COUNT;

    trafBufSize = param->silenceThreshold;
    if (trafBufSize < (uint32_t)MIN_PERIOD_SILENCE_THRESHOLD) {
        /* Audio framework assigns sample rate x 4B x 20ms, below 1KB at 8k rate. */
        AUDIO_FUNC_LOGW("silenceThreshold %{public}u below min, clamp to %{public}d",
            trafBufSize, MIN_PERIOD_SILENCE_THRESHOLD);
        trafBufSize = (uint32_t)MIN_PERIOD_SILENCE_THRESHOLD;
    } else if (trafBufSize > (uint32_t)MAX_PERIOD_SILENCE_THRESHOLD) {
        trafBufSize = (uint32_t)MAX_PERIOD_SILENCE_THRESHOLD;
    }
    data->captureBufInfo.trafBufSize = trafBufSize;
    AUDIO_FUNC_LOGI("silenceThreshold: %{public}d", trafBufSize);

    data->captureBufInfo.cirBufSize = data->captureBufInfo.periodSize * data->captureBufInfo.periodCount;
    if (data->captureBufInfo.cirBufSize > data->captureBufInfo.cirBufMax) {
        AUDIO_FUNC_LOGE("cirBufSize is invalid %d.", data->captureBufInfo.cirBufSize);
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static int32_t AudioRenderBuffStatus(
    const struct AudioCard *card, const struct PlatformData *data, uint32_t pointer, uint32_t *waitTime)
{
    uint32_t rptr;
    uint32_t remainData;
    uint32_t dataAvailable;
    uint32_t residual;

    (void)card;
    rptr = data->renderBufInfo.pointer * data->renderPcmInfo.frameSize;
    remainData = data->renderBufInfo.wbufOffSet - rptr;
    dataAvailable = remainData % data->renderBufInfo.cirBufSize;
    if (dataAvailable == 0 && remainData > 0) {
        dataAvailable = data->renderBufInfo.cirBufSize;
    }
    residual = data->renderBufInfo.cirBufSize - dataAvailable;
    if (residual >= data->renderBufInfo.trafBufSize) {
        return ENUM_CIR_BUFF_NORMAL;
    } else {
        *waitTime = (data->renderBufInfo.trafBufSize - residual) / data->renderBufInfo.oneMsBytes;
        return ENUM_CIR_BUFF_FULL;
    }
}

static int32_t AudioCaptureBuffStatus(
    const struct AudioCard *card, struct PlatformData *data, uint32_t pointer, uint32_t *waitTime)
{
    uint32_t rptr;
    uint32_t wptr;
    uint32_t dataAvailable;

    (void)card;
    rptr = data->captureBufInfo.rptrOffSet;
    wptr = pointer * data->capturePcmInfo.frameSize;
    data->captureBufInfo.pointer = pointer;
    if (wptr >= rptr) {
        dataAvailable = wptr - rptr;
        if (dataAvailable < data->captureBufInfo.trafBufSize) {
            *waitTime = (data->captureBufInfo.trafBufSize - dataAvailable) / data->captureBufInfo.oneMsBytes;
            return ENUM_CIR_BUFF_EMPTY;
        }
    }
    return ENUM_CIR_BUFF_NORMAL;
}

static int32_t AudioDmaBuffStatus(const struct AudioCard *card, enum AudioStreamType streamType, uint32_t *waitTime)
{
    uint32_t pointer = 0;
    struct PlatformData *data;

    data = PlatformDataFromCard(card);
    if (data == NULL || data->ops == NULL || waitTime == NULL) {
        AUDIO_FUNC_LOGE("param is invalid.");
        return HDF_FAILURE;
    }

    if (AudioPcmPointer(card, &pointer, streamType) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("get Pointer failed.");
        *waitTime = SLEEP_TIME;
        return ENUM_CIR_BUFF_FULL;
    }

    if (streamType == AUDIO_RENDER_STREAM) {
        data->renderBufInfo.pointer = pointer;
        return AudioRenderBuffStatus(card, data, pointer, waitTime);
    } else if (streamType == AUDIO_CAPTURE_STREAM) {
        return AudioCaptureBuffStatus(card, data, pointer, waitTime);
    } else {
        AUDIO_FUNC_LOGE("streamType is invalid.");
        return HDF_FAILURE;
    }
}

static int32_t AudioPcmStart(struct AudioCard *card, enum AudioStreamType streamType)
{
    struct PlatformData *data = PlatformDataFromCard(card);
    if (data == NULL) {
        AUDIO_FUNC_LOGE("PlatformDataFromCard failed.");
        return HDF_FAILURE;
    }

    if (AudioDmaStart(data, streamType) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("DmaPending fail.");
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

static int32_t AudioWriteData(
    struct PlatformData *data, uint32_t offset, uint32_t buffSize, char *buf, enum AudioStreamType streamType)
{
    int32_t ret;

    ret = AudioDmaWrite(data, offset, buffSize, buf, streamType);
    if (ret != HDF_SUCCESS) {
        if (ret == HDF_ERR_TIMEOUT) {
            AUDIO_FUNC_LOGI("HDF_ERR_TIMEOUT entry.");
            if (AudioDmaResume(data, streamType) != HDF_SUCCESS) {
                AUDIO_FUNC_LOGE("AudioDmaStart failed.");
                return HDF_FAILURE;
            }
        }
        AUDIO_FUNC_LOGE("AudioDmaWrite failed.");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static int32_t WriteDataToCircularBuffer(struct PlatformData *data, uint32_t wPtr, uint32_t trafBufSize, char *buf)
{
    uint32_t idleBuffSize;
    uint32_t writeBuffSize;
    int32_t ret;

    idleBuffSize = data->renderBufInfo.cirBufSize - wPtr;
    if (idleBuffSize >= trafBufSize) {
        ret = AudioWriteData(data, wPtr, trafBufSize, buf, AUDIO_RENDER_STREAM);
        if (ret != 0) {
            AUDIO_FUNC_LOGE("AudioWriteData failed.");
            return HDF_FAILURE;
        }
    } else {
        ret = AudioWriteData(data, wPtr, idleBuffSize, buf, AUDIO_RENDER_STREAM);
        if (ret != 0) {
            AUDIO_FUNC_LOGE("AudioWriteData failed.");
            return HDF_FAILURE;
        }
        writeBuffSize = trafBufSize - idleBuffSize;
        ret = AudioWriteData(data, 0, writeBuffSize, buf + idleBuffSize, AUDIO_RENDER_STREAM);
        if (ret != 0) {
            AUDIO_FUNC_LOGE("AudioWriteData failed.");
            return HDF_FAILURE;
        }
    }
    return HDF_SUCCESS;
}

static int32_t AudioPcmWritePrepare(struct AudioCard *card, struct AudioTxData *txData, struct PlatformData *data)
{
    int32_t status;
    uint32_t waitTime = 0;

    if (data->renderBufInfo.runStatus == PCM_START &&
        data->renderBufInfo.wptrOffSet > data->renderPcmInfo.startThreshold &&
        data->renderBufInfo.trafStarting == false) {
        if (AudioPcmStart(card, AUDIO_RENDER_STREAM) != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("AudioPcmPending fail.");
            return HDF_FAILURE;
        }
        data->renderBufInfo.trafStarting = true;
        AUDIO_FUNC_LOGI("wptrOffSet = %{public}d startThreshold = %{public}d", data->renderBufInfo.wptrOffSet,
            data->renderPcmInfo.startThreshold);
    }

    data->renderBufInfo.trafBufSize = txData->frames * data->renderPcmInfo.frameSize;

    status = AudioDmaBuffStatus(card, AUDIO_RENDER_STREAM, &waitTime);
    if (status != ENUM_CIR_BUFF_NORMAL) {
        txData->status = status;
        txData->waitTime = waitTime;
        return HDF_FAILURE;
    }

    if (data->renderBufInfo.trafBufSize > data->renderBufInfo.cirBufSize) {
        AUDIO_FUNC_LOGE("transferFrameSize is tool big.");
        return HDF_FAILURE;
    }

    if (data->renderPcmInfo.isBigEndian) {
        if (AudioDataBigEndianChange(txData->buf, data->renderBufInfo.trafBufSize, data->renderPcmInfo.bitWidth) !=
            HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("AudioDataBigEndianChange: failed.");
            return HDF_FAILURE;
        }
    }
    return HDF_SUCCESS;
}

int32_t AudioPcmWrite(struct AudioCard *card, struct AudioTxData *txData)
{
    struct PlatformData *data = NULL;
    uint32_t wPtr;

    if (card == NULL || txData == NULL || txData->buf == NULL) {
        AUDIO_FUNC_LOGE("input param is null.");
        return HDF_FAILURE;
    }

    data = PlatformDataFromCard(card);
    if (data == NULL) {
        AUDIO_FUNC_LOGE("from PlatformDataFromCard get platformData is NULL.");
        return HDF_FAILURE;
    }

    if (AudioPcmWritePrepare(card, txData, data) != HDF_SUCCESS) {
        if (txData->status != ENUM_CIR_BUFF_NORMAL) {
            return HDF_SUCCESS;
        }
        return HDF_FAILURE;
    }

    wPtr = data->renderBufInfo.wbufOffSet % data->renderBufInfo.cirBufSize;
    if (WriteDataToCircularBuffer(data, wPtr, data->renderBufInfo.trafBufSize, txData->buf) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    txData->status = ENUM_CIR_BUFF_NORMAL;
    txData->waitTime = 0;
    data->renderBufInfo.wptrOffSet = wPtr + data->renderBufInfo.trafBufSize;
    data->renderBufInfo.wbufOffSet += data->renderBufInfo.trafBufSize;

    return HDF_SUCCESS;
}

static int32_t AudioReadData(
    struct PlatformData *data, uint32_t offset, uint32_t buffSize, char *buf, enum AudioStreamType streamType)
{
    int32_t ret;
    if (data == NULL || buf == NULL) {
        AUDIO_FUNC_LOGE("input param is null.");
        return HDF_FAILURE;
    }

    ret = AudioDmaRead(data, offset, buffSize, buf, streamType);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioDmaRead failed.");
        if (ret == HDF_ERR_TIMEOUT) {
            AUDIO_FUNC_LOGI("HDF_ERR_TIMEOUT entry.");
            if (AudioDmaResume(data, streamType) != HDF_SUCCESS) {
                AUDIO_FUNC_LOGE("AudioDmaStart failed.");
                return HDF_FAILURE;
            }
        }
        return ret;
    }
    return HDF_SUCCESS;
}

static int32_t PcmReadData(struct PlatformData *data, struct AudioRxData *rxData)
{
    uint32_t wptr;
    uint32_t rptr;
    uint32_t validDataSize;
    int ret;

    if (data == NULL || rxData == NULL) {
        AUDIO_FUNC_LOGE("input param is null.");
        return HDF_FAILURE;
    }

    rxData->buf = (char *)(data->captureBufInfo.virtAddr);
    wptr = data->captureBufInfo.pointer * data->capturePcmInfo.frameSize;
    rptr = data->captureBufInfo.rptrOffSet;
    data->captureBufInfo.curTrafSize = data->captureBufInfo.trafBufSize;
    // [S ... W ... R ... E]
    if (rptr > wptr) {
        validDataSize = data->captureBufInfo.cirBufSize - rptr;
        if (validDataSize < data->captureBufInfo.trafBufSize) {
            data->captureBufInfo.curTrafSize = validDataSize;
        }
    }

    ret = AudioReadData(data, rptr, data->captureBufInfo.curTrafSize, rxData->buf, AUDIO_CAPTURE_STREAM);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioReadData failed.");
        return ret;
    }

    if (data->capturePcmInfo.isBigEndian) {
        if (rxData->buf == NULL ||
            AudioDataBigEndianChange(rxData->buf, data->captureBufInfo.curTrafSize,
                data->capturePcmInfo.bitWidth) != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("AudioDataBigEndianChange: failed.");
            return HDF_FAILURE;
        }
    }

    rxData->frames = data->captureBufInfo.curTrafSize / data->capturePcmInfo.frameSize;
    rxData->bufSize = data->captureBufInfo.curTrafSize;
    rxData->status = ENUM_CIR_BUFF_NORMAL;

    return HDF_SUCCESS;
}

int32_t AudioPcmRead(const struct AudioCard *card, struct AudioRxData *rxData)
{
    struct PlatformData *data = NULL;
    int32_t status;
    uint32_t waitTime = 0;

    if (card == NULL || rxData == NULL) {
        AUDIO_FUNC_LOGE("input param is null.");
        return HDF_FAILURE;
    }

    data = PlatformDataFromCard(card);
    if (data == NULL) {
        AUDIO_FUNC_LOGE("from PlatformDataFromCard get platformData is NULL.");
        return HDF_FAILURE;
    }
    if (data->captureBufInfo.virtAddr == NULL) {
        AUDIO_FUNC_LOGE("capture buffer is null.");
        return HDF_FAILURE;
    }

    status = AudioDmaBuffStatus(card, AUDIO_CAPTURE_STREAM, &waitTime);
    if (status != ENUM_CIR_BUFF_NORMAL) {
        rxData->status = status;
        rxData->waitTime = waitTime;
        rxData->buf = (char *)(data->captureBufInfo.virtAddr);
        rxData->frames = 0;
        rxData->bufSize = 0;
        return HDF_SUCCESS;
    }

    if (PcmReadData(data, rxData) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Pcm Read Data fail.");
        return HDF_FAILURE;
    }

    data->captureBufInfo.rptrOffSet += data->captureBufInfo.curTrafSize;
    if (data->captureBufInfo.rptrOffSet >= data->captureBufInfo.cirBufSize) {
        data->captureBufInfo.rptrOffSet = 0;
    }
    data->captureBufInfo.rbufOffSet += data->captureBufInfo.curTrafSize;
    return HDF_SUCCESS;
}

static int32_t MmapWriteData(struct PlatformData *data, char *tmpBuf)
{
    uint32_t wPtr;
    int32_t ret;

    if (data->renderBufInfo.trafBufSize > data->renderBufInfo.cirBufSize) {
        AUDIO_FUNC_LOGE("transferFrameSize is tool big.");
        return HDF_FAILURE;
    }

    wPtr = data->renderBufInfo.wbufOffSet % data->renderBufInfo.cirBufSize;

    ret = AudioWriteData(data, wPtr, data->renderBufInfo.trafBufSize,
        (char *)data->mmapData.memoryAddress + data->mmapData.offset, AUDIO_RENDER_STREAM);
    if (ret != 0) {
        AUDIO_FUNC_LOGE("AudioWriteData failed.");
        return HDF_FAILURE;
    }

    data->renderBufInfo.wptrOffSet = wPtr + data->renderBufInfo.trafBufSize;
    data->renderBufInfo.wbufOffSet += data->renderBufInfo.trafBufSize;
    data->renderBufInfo.framesPosition += data->renderBufInfo.trafBufSize / data->renderPcmInfo.frameSize;
    data->mmapData.offset += data->renderBufInfo.trafBufSize;
    data->mmapLoopCount++;
    return HDF_SUCCESS;
}

static int32_t AudioRenderPlatformDataInit(
    struct PlatformData *data, uint32_t *totalSize, uint32_t *lastBuffSize, uint32_t *loopTimes)
{
    if (data == NULL) {
        AUDIO_FUNC_LOGE("PlatformDataFromCard failed.");
        return HDF_FAILURE;
    }
    if (data->renderBufInfo.virtAddr == NULL) {
        AUDIO_FUNC_LOGE("render buffer is null.");
        return HDF_FAILURE;
    }
    if (data->renderBufInfo.runStatus != PCM_START) {
        AUDIO_FUNC_LOGI("render did not start.");
        return HDF_FAILURE;
    }

    *totalSize = (uint32_t)data->mmapData.totalBufferFrames * data->renderPcmInfo.frameSize;
    *lastBuffSize = ((*totalSize % MIN_PERIOD_SIZE) == 0) ? MIN_PERIOD_SIZE : (*totalSize % MIN_PERIOD_SIZE);
    *loopTimes =
        (*lastBuffSize == MIN_PERIOD_SIZE) ? (*totalSize / MIN_PERIOD_SIZE) : (*totalSize / MIN_PERIOD_SIZE + 1);
    data->mmapLoopCount = 0;
    return HDF_SUCCESS;
}

static int32_t AudioMmapWriteTransfer(const struct AudioCard *card)
{
    uint32_t timeout = 0;
    uint32_t totalSize;
    uint32_t lastBuffSize;
    uint32_t loopTimes;
    uint32_t waitTime = 0;
    char *tmpBuf = NULL;

    struct PlatformData *data = PlatformDataFromCard(card);
    if (AudioRenderPlatformDataInit(data, &totalSize, &lastBuffSize, &loopTimes) == HDF_FAILURE) {
        return HDF_FAILURE;
    }
    tmpBuf = OsalMemCalloc(MIN_PERIOD_SIZE);
    if (tmpBuf == NULL) {
        AUDIO_FUNC_LOGE("tmpBuf is null.");
        return HDF_FAILURE;
    }
    while (data->mmapLoopCount < loopTimes && data->renderBufInfo.runStatus != PCM_STOP) {
        if (data->renderBufInfo.runStatus == PCM_PAUSE) {
            OsalMSleep(SLEEP_TIME);
            continue;
        }

        if (AudioDmaBuffStatus(card, AUDIO_RENDER_STREAM, &waitTime) != ENUM_CIR_BUFF_NORMAL) {
            OsalMSleep(waitTime);
            timeout++;
            if (timeout >= TIME_OUT_CONST) {
                OsalMemFree(tmpBuf);
                AUDIO_FUNC_LOGE("timeout failed.");
                return HDF_FAILURE;
            }
            continue;
        }
        timeout = 0;
        data->renderBufInfo.trafBufSize = (data->mmapLoopCount < (loopTimes - 1)) ? MIN_PERIOD_SIZE : lastBuffSize;

        if (MmapWriteData(data, tmpBuf) != HDF_SUCCESS) {
            OsalMemFree(tmpBuf);
            return HDF_FAILURE;
        }
    }

    if (data->mmapLoopCount > loopTimes) {
        data->renderBufInfo.runStatus = PCM_STOP;
    }

    OsalMemFree(tmpBuf);
    return HDF_SUCCESS;
}

int32_t AudioPcmMmapWrite(const struct AudioCard *card, const struct AudioMmapData *txMmapData)
{
    int32_t ret;
    struct PlatformData *data = NULL;
    AUDIO_FUNC_LOGD("entry.");

    data = PlatformDataFromCard(card);
    if (data == NULL) {
        AUDIO_FUNC_LOGE("PlatformDataFromCard failed.");
        return HDF_FAILURE;
    }

    if (txMmapData == NULL || txMmapData->memoryAddress == NULL || txMmapData->transferFrameSize <= 0 ||
        txMmapData->totalBufferFrames <= 0) {
        AUDIO_FUNC_LOGE("param is invalid.");
        return HDF_ERR_INVALID_PARAM;
    }

    data->mmapData.offset = txMmapData->offset;
    data->mmapData.memoryAddress = txMmapData->memoryAddress;
    data->mmapData.totalBufferFrames = txMmapData->totalBufferFrames;
    data->mmapData.transferFrameSize = txMmapData->transferFrameSize;
    data->mmapLoopCount = 0;

    AUDIO_FUNC_LOGD("*******offset=0x%x memoryAddress=0x%p totalBufferFrames=0x%x transferFrameSize=0x%x ",
        data->mmapData.offset, data->mmapData.memoryAddress, data->mmapData.totalBufferFrames,
        data->mmapData.transferFrameSize);

    ret = AudioMmapWriteTransfer(card);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioMmapTransfer fail.");
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGD("render mmap write success.");
    return HDF_SUCCESS;
}

static int32_t MmapReadData(
    struct PlatformData *data, const struct AudioMmapData *rxMmapData, char *tmpBuf, uint32_t offset)
{
    uint32_t wPtr;
    uint32_t rPtr;
    uint32_t validDataSize;
    int ret;

    if (data == NULL || rxMmapData == NULL) {
        AUDIO_FUNC_LOGE("data is null.");
        return HDF_FAILURE;
    }

    rPtr = data->captureBufInfo.rptrOffSet;
    wPtr = data->captureBufInfo.pointer * data->capturePcmInfo.frameSize;
    if (rPtr > wPtr) {
        validDataSize = data->captureBufInfo.cirBufSize - rPtr;
        if (validDataSize < data->captureBufInfo.trafBufSize) {
            data->captureBufInfo.curTrafSize = validDataSize;
        }
    }

    ret = AudioDmaRead(data, rPtr, data->captureBufInfo.curTrafSize, tmpBuf, AUDIO_CAPTURE_STREAM);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioDmaRead failed.");
        return HDF_FAILURE;
    }

    if (data->capturePcmInfo.isBigEndian) {
        if (AudioDataBigEndianChange(tmpBuf, data->captureBufInfo.curTrafSize, data->capturePcmInfo.bitWidth) !=
            HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("AudioDataBigEndianChange: failed.");
            return HDF_FAILURE;
        }
    }
    ret = memcpy_s((char *)rxMmapData->memoryAddress + offset, data->captureBufInfo.curTrafSize, tmpBuf,
        data->captureBufInfo.curTrafSize);
    if (ret != 0) {
        AUDIO_FUNC_LOGE("memcpy_s failed.");
        return HDF_FAILURE;
    }

    data->captureBufInfo.rptrOffSet += data->captureBufInfo.curTrafSize;
    if (data->captureBufInfo.rptrOffSet >= data->captureBufInfo.cirBufSize) {
        data->captureBufInfo.rptrOffSet = 0;
    }
    data->captureBufInfo.framesPosition += data->captureBufInfo.curTrafSize / data->capturePcmInfo.frameSize;
    data->captureBufInfo.rbufOffSet += data->captureBufInfo.curTrafSize;
    return HDF_SUCCESS;
}

static int32_t AudioCapturePlatformDataInit(
    struct PlatformData *data, const struct AudioMmapData *rxMmapData, uint32_t *totalSize)
{
    data->captureBufInfo.pointer = 0;
    data->captureBufInfo.curTrafSize = data->captureBufInfo.trafBufSize;
    if (data->captureBufInfo.virtAddr == NULL) {
        AUDIO_FUNC_LOGE("capture buffer is null.");
        return HDF_FAILURE;
    }

    if (data->captureBufInfo.runStatus != PCM_START) {
        AUDIO_FUNC_LOGI("capture did not start.");
        return HDF_FAILURE;
    }

    *totalSize = (uint32_t)rxMmapData->totalBufferFrames * data->capturePcmInfo.frameSize;
    return HDF_SUCCESS;
}

static int32_t AudioMmapReadTransferInit(const struct AudioCard *card, const struct AudioMmapData *rxMmapData,
    struct PlatformData **data, uint32_t *totalSize)
{
    if (card == NULL || rxMmapData == NULL || rxMmapData->memoryAddress == NULL || rxMmapData->totalBufferFrames <= 0) {
        AUDIO_FUNC_LOGE("param is invalid.");
        return HDF_ERR_INVALID_PARAM;
    }

    *data = PlatformDataFromCard(card);
    if (*data == NULL) {
        AUDIO_FUNC_LOGE("PlatformDataFromCard failed.");
        return HDF_FAILURE;
    }

    if (AudioCapturePlatformDataInit(*data, rxMmapData, totalSize) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCapturePlatformDataInit failed.");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

static int32_t AudioMmapReadTransferLoop(const struct AudioCard *card, struct PlatformData *data,
    const struct AudioMmapData *rxMmapData, char *tmpBuf, uint32_t totalSize)
{
    uint32_t offset = 0;
    int32_t status;
    uint32_t timeout = 0;
    uint32_t waitTime = 0;

    do {
        if (data->captureBufInfo.runStatus == PCM_PAUSE) {
            OsalMSleep(SLEEP_TIME);
            continue;
        }

        status = AudioDmaBuffStatus(card, AUDIO_CAPTURE_STREAM, &waitTime);
        if (status != ENUM_CIR_BUFF_NORMAL) {
            OsalMSleep(waitTime);
            timeout++;
            if (timeout >= TIME_OUT_CONST) {
                AUDIO_FUNC_LOGE("timeout failed.");
                return HDF_FAILURE;
            }
            continue;
        }
        timeout = 0;

        if (MmapReadData(data, rxMmapData, tmpBuf, offset) != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("MmapReadData fail.");
            return HDF_FAILURE;
        }
        offset += data->captureBufInfo.curTrafSize;
    } while (offset < totalSize && data->captureBufInfo.runStatus != 0);

    return HDF_SUCCESS;
}

int32_t AudioMmapReadTransfer(const struct AudioCard *card, const struct AudioMmapData *rxMmapData)
{
    struct PlatformData *data = NULL;
    uint32_t totalSize;
    char *tmpBuf = NULL;
    int32_t ret;

    if (AudioMmapReadTransferInit(card, rxMmapData, &data, &totalSize) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    tmpBuf = OsalMemCalloc(data->captureBufInfo.trafBufSize);
    if (tmpBuf == NULL) {
        AUDIO_FUNC_LOGE("tmpBuf is null.");
        return HDF_FAILURE;
    }

    ret = AudioMmapReadTransferLoop(card, data, rxMmapData, tmpBuf, totalSize);
    OsalMemFree(tmpBuf);

    if (ret != HDF_SUCCESS) {
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

int32_t AudioPcmMmapRead(const struct AudioCard *card, const struct AudioMmapData *rxMmapData)
{
    int32_t ret;
    struct PlatformData *data = NULL;
    AUDIO_FUNC_LOGD("entry.");

    ret =
        (card == NULL || rxMmapData == NULL || rxMmapData->memoryAddress == NULL || rxMmapData->totalBufferFrames <= 0);
    if (ret) {
        AUDIO_FUNC_LOGE("param is invalid.");
        return HDF_ERR_INVALID_PARAM;
    }

    data = PlatformDataFromCard(card);
    if (data == NULL) {
        AUDIO_FUNC_LOGE("PlatformDataFromCard failed.");
        return HDF_FAILURE;
    }

    ret = AudioMmapReadTransfer(card, rxMmapData);
    if (ret) {
        AUDIO_FUNC_LOGE("AudioMmapReadTransfer fail.");
        return HDF_ERR_INVALID_PARAM;
    }

    AUDIO_FUNC_LOGD("success.");
    return HDF_SUCCESS;
}

static int32_t AudioRenderBuffInit(struct PlatformData *platformData)
{
    int32_t ret;

    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("input para is NULL.");
        return HDF_FAILURE;
    }

    platformData->renderBufInfo.cirBufMax = MAX_BUFF_SIZE;
    platformData->renderBufInfo.phyAddr = 0;

    ret = AudioDmaBufAlloc(platformData, AUDIO_RENDER_STREAM);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Dma Buf Alloc fail.");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

static int32_t AudioRenderBuffFree(struct PlatformData *platformData)
{
    int32_t ret;

    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL.");
        return HDF_FAILURE;
    }

    ret = AudioDmaBufFree(platformData, AUDIO_RENDER_STREAM);
    if (ret) {
        AUDIO_FUNC_LOGE("Dma Buf Alloc fail.");
        return HDF_FAILURE;
    }

    platformData->renderBufInfo.virtAddr = NULL;
    platformData->renderBufInfo.phyAddr = 0;
    return HDF_SUCCESS;
}

static int32_t AudioCaptureBuffInit(struct PlatformData *platformData)
{
    int32_t ret;

    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL.");
        return HDF_FAILURE;
    }
    if (platformData->captureBufInfo.virtAddr != NULL) {
        return HDF_SUCCESS;
    }

    platformData->captureBufInfo.cirBufMax = MAX_BUFF_SIZE;
    platformData->captureBufInfo.phyAddr = 0;

    ret = AudioDmaBufAlloc(platformData, AUDIO_CAPTURE_STREAM);
    if (ret) {
        AUDIO_FUNC_LOGE("Dma Buf Alloc fail.");
        return HDF_FAILURE;
    }

    platformData->captureBufInfo.virtAddr = OsalMemCalloc(MAX_TRANSFER_BUFF_SIZE);

    if (platformData->captureBufInfo.virtAddr == NULL) {
        AUDIO_FUNC_LOGE("mem alloc failed.");
        return HDF_FAILURE;
    }

    (void)memset_s(platformData->captureBufInfo.virtAddr, MAX_TRANSFER_BUFF_SIZE, 0, MAX_TRANSFER_BUFF_SIZE);

    return HDF_SUCCESS;
}

static int32_t AudioCaptureBuffFree(struct PlatformData *platformData)
{
    int32_t ret;

    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL.");
        return HDF_FAILURE;
    }

    ret = AudioDmaBufFree(platformData, AUDIO_CAPTURE_STREAM);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Dma Buf Alloc fail.");
        return HDF_FAILURE;
    }

    OsalMemFree((void *)platformData->captureBufInfo.virtAddr);
    platformData->captureBufInfo.virtAddr = NULL;
    platformData->captureBufInfo.phyAddr = 0;
    return HDF_SUCCESS;
}

int32_t AudioRenderOpen(const struct AudioCard *card)
{
    struct PlatformData *data = PlatformDataFromCard(card);
    if (data == NULL) {
        AUDIO_FUNC_LOGE("PlatformDataFromCard failed.");
        return HDF_FAILURE;
    }

    if (AudioRenderBuffInit(data) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }
    data->renderBufInfo.runStatus = PCM_STOP;

    return HDF_SUCCESS;
}

int32_t AudioRenderClose(const struct AudioCard *card)
{
    struct PlatformData *data = PlatformDataFromCard(card);
    if (data == NULL) {
        AUDIO_FUNC_LOGE("PlatformDataFromCard failed.");
        return HDF_FAILURE;
    }

    return AudioRenderBuffFree(data);
}

int32_t AudioCaptureOpen(const struct AudioCard *card)
{
    struct PlatformData *platformData = NULL;
    if (card == NULL) {
        AUDIO_FUNC_LOGE("capture open param card is NULL.");
        return HDF_FAILURE;
    }

    platformData = PlatformDataFromCard(card);
    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("PlatformDataFromCard failed.");
        return HDF_FAILURE;
    }

    if (AudioCaptureBuffInit(platformData) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("AudioCaptureBuffInit: fail.");
        return HDF_FAILURE;
    }

    platformData->captureBufInfo.runStatus = PCM_STOP;
    AUDIO_FUNC_LOGD("success.");
    return HDF_SUCCESS;
}

int32_t AudioCaptureClose(const struct AudioCard *card)
{
    struct PlatformData *platformData = NULL;
    if (card == NULL) {
        AUDIO_FUNC_LOGE("capture close param card is NULL.");
        return HDF_FAILURE;
    }

    platformData = PlatformDataFromCard(card);
    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("PlatformDataFromCard failed.");
        return HDF_FAILURE;
    }
    return AudioCaptureBuffFree(platformData);
}

static int32_t AudioPcmStop(struct AudioCard *card, enum AudioStreamType streamType)
{
    struct PlatformData *data = PlatformDataFromCard(card);
    if (data == NULL) {
        AUDIO_FUNC_LOGE("PlatformDataFromCard failed.");
        return HDF_FAILURE;
    }

    if (AudioDmaStop(data, streamType) != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("DmaPause fail.");
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioRenderTrigger(struct AudioCard *card, int32_t cmd)
{
    struct PlatformData *data = PlatformDataFromCard(card);
    if (data == NULL) {
        AUDIO_FUNC_LOGE("PlatformDataFromCard failed.");
        return HDF_FAILURE;
    }
    switch (cmd) {
        case AUDIO_DRV_PCM_IOCTRL_START:
            data->renderBufInfo.runStatus = PCM_START;
            break;
        case AUDIO_DRV_PCM_IOCTRL_STOP:
            data->renderBufInfo.runStatus = PCM_STOP;
            if (AudioPcmStop(card, AUDIO_RENDER_STREAM) != HDF_SUCCESS) {
                AUDIO_FUNC_LOGE("AudioPcmStop fail.");
                return HDF_FAILURE;
            }
            break;
        case AUDIO_DRV_PCM_IOCTRL_PAUSE:
            data->renderBufInfo.runStatus = PCM_PAUSE;
            if (AudioPcmStop(card, AUDIO_RENDER_STREAM) != HDF_SUCCESS) {
                AUDIO_FUNC_LOGE("AudioPcmStop fail.");
                return HDF_FAILURE;
            }
            break;
        case AUDIO_DRV_PCM_IOCTRL_RESUME:
            if (AudioPcmStart(card, AUDIO_RENDER_STREAM) != HDF_SUCCESS) {
                AUDIO_FUNC_LOGE("AudioPcmStart fail.");
                return HDF_FAILURE;
            }

            data->renderBufInfo.runStatus = PCM_START;
            break;
        default:
            AUDIO_FUNC_LOGE("invalude cmd id: %d.", cmd);
            return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI("cmd: %{public}d Success", cmd);
    return HDF_SUCCESS;
}

int32_t AudioCaptureTrigger(struct AudioCard *card, int32_t cmd)
{
    struct PlatformData *data = PlatformDataFromCard(card);
    if (data == NULL) {
        AUDIO_FUNC_LOGE("PlatformDataFromCard failed.");
        return HDF_FAILURE;
    }

    switch (cmd) {
        case AUDIO_DRV_PCM_IOCTRL_START_CAPTURE:
            if (AudioPcmStart(card, AUDIO_CAPTURE_STREAM) != HDF_SUCCESS) {
                AUDIO_FUNC_LOGE("AudioPcmStart fail.");
                return HDF_FAILURE;
            }

            data->captureBufInfo.runStatus = PCM_START;
            break;
        case AUDIO_DRV_PCM_IOCTRL_STOP_CAPTURE:
            data->captureBufInfo.runStatus = PCM_STOP;
            if (AudioPcmStop(card, AUDIO_CAPTURE_STREAM) != HDF_SUCCESS) {
                AUDIO_FUNC_LOGE("AudioPcmStop fail.");
                return HDF_FAILURE;
            }
            break;
        case AUDIO_DRV_PCM_IOCTRL_PAUSE_CAPTURE:
            data->captureBufInfo.runStatus = PCM_PAUSE;
            if (AudioPcmStop(card, AUDIO_CAPTURE_STREAM) != HDF_SUCCESS) {
                AUDIO_FUNC_LOGE("AudioPcmStop fail.");
                return HDF_FAILURE;
            }

            break;
        case AUDIO_DRV_PCM_IOCTRL_RESUME_CAPTURE:
            if (AudioPcmStart(card, AUDIO_CAPTURE_STREAM) != HDF_SUCCESS) {
                AUDIO_FUNC_LOGE("AudioPcmStart fail.");
                return HDF_FAILURE;
            }

            data->captureBufInfo.runStatus = PCM_START;
            break;
        default:
            AUDIO_FUNC_LOGE("invalude cmd id: %d.", cmd);
            return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static int32_t AudioSetDmaHwParams(struct PlatformData *data, enum AudioStreamType streamType)
{
    int32_t ret;
    if (data == NULL) {
        AUDIO_FUNC_LOGE("platform is invalid.");
        return HDF_ERR_INVALID_PARAM;
    }

    ret = AudioDmaConfigHwParams(data, streamType);
    if (ret) {
        AUDIO_FUNC_LOGE("Dma Config Channel fail.");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static int32_t AudioPcmTransferBytes(struct PlatformData *data, enum AudioStreamType streamType)
{
    if (data == NULL) {
        AUDIO_FUNC_LOGE("param is NULL.");
        return HDF_ERR_INVALID_PARAM;
    }

    if (streamType == AUDIO_RENDER_STREAM) {
        data->renderBufInfo.oneMsBytes =
            data->renderPcmInfo.rate * data->renderPcmInfo.frameSize / SECOND_TO_MILLISECOND;
        if (data->renderBufInfo.oneMsBytes == 0) {
            AUDIO_FUNC_LOGE("render pcm info is error.");
            return HDF_FAILURE;
        }
        AUDIO_FUNC_LOGI("render pcm one ms transfer bytes is %{public}d .", data->renderBufInfo.oneMsBytes);
    } else if (streamType == AUDIO_CAPTURE_STREAM) {
        data->captureBufInfo.oneMsBytes =
            data->capturePcmInfo.rate * data->capturePcmInfo.frameSize / SECOND_TO_MILLISECOND;
        if (data->captureBufInfo.oneMsBytes == 0) {
            AUDIO_FUNC_LOGE("capture pcm info is error.");
            return HDF_FAILURE;
        }
        AUDIO_FUNC_LOGI("capture pcm one ms transfer bytes is %d .", data->captureBufInfo.oneMsBytes);
    } else {
        AUDIO_FUNC_LOGE("streamType(%d) is invalid.", streamType);
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

static int32_t AudioSetRenderHwParams(const struct AudioPcmHwParams *param, struct PlatformData *data)
{
    if (param == NULL || data == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL.");
        return HDF_ERR_INVALID_PARAM;
    }

    if (AudioSetRenderBufInfo(data, param) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    if (AudioSetDmaHwParams(data, AUDIO_RENDER_STREAM) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    if (AudioPcmTransferBytes(data, AUDIO_RENDER_STREAM) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

static int32_t AudioSetCaptureHwParams(const struct AudioPcmHwParams *param, struct PlatformData *data)
{
    if (param == NULL || data == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL.");
        return HDF_ERR_INVALID_PARAM;
    }

    if (AudioSetCaptureBufInfo(data, param) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    if (AudioSetDmaHwParams(data, AUDIO_CAPTURE_STREAM) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    if (AudioPcmTransferBytes(data, AUDIO_CAPTURE_STREAM) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

int32_t AudioHwParams(const struct AudioCard *card, const struct AudioPcmHwParams *param)
{
    const int32_t chnlCntMin = 1;
    const int32_t chnlCntMax = 2;
    struct PlatformData *platformData = NULL;
    if (card == NULL || param == NULL || param->cardServiceName == NULL) {
        AUDIO_FUNC_LOGE("input param is NULL.");
        return HDF_ERR_INVALID_PARAM;
    }

    if (param->channels < chnlCntMin || param->channels > chnlCntMax) {
        AUDIO_FUNC_LOGE("channels param is invalid.");
        return HDF_FAILURE;
    }

    platformData = PlatformDataFromCard(card);
    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("platformData is null.");
        return HDF_FAILURE;
    }

    if (AudioSetPcmInfo(platformData, param) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI(
        "channel: %{public}d rate: %{public}d format: %{public}d", param->channels, param->rate, param->format);
    if (param->streamType == AUDIO_RENDER_STREAM) {
        if (AudioSetRenderHwParams(param, platformData) != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("set render hardware params is failed.");
            return HDF_FAILURE;
        }
    } else if (param->streamType == AUDIO_CAPTURE_STREAM) {
        if (AudioSetCaptureHwParams(param, platformData) != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("set capture hardware params is failed.");
            return HDF_FAILURE;
        }
    } else {
        AUDIO_FUNC_LOGE("param streamType is invalid.");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

int32_t AudioRenderPrepare(const struct AudioCard *card)
{
    int32_t ret;
    struct PlatformData *platformData = NULL;
    if (card == NULL) {
        AUDIO_FUNC_LOGE("audio render param card is NULL.");
        return HDF_ERR_INVALID_PARAM;
    }

    platformData = PlatformDataFromCard(card);
    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("audio render PlatformDataFromCard failed.");
        return HDF_FAILURE;
    }

    platformData->renderBufInfo.wbufOffSet = 0;
    platformData->renderBufInfo.wptrOffSet = 0;
    platformData->renderBufInfo.framesPosition = 0;
    platformData->renderBufInfo.pointer = 0;
    platformData->renderPcmInfo.totalStreamSize = 0;
    platformData->renderBufInfo.rbufOffSet = 0;
    platformData->renderBufInfo.trafCompCount = 0;
    platformData->renderBufInfo.trafStarting = false;

    ret = AudioDmaPrep(platformData, AUDIO_RENDER_STREAM);
    if (ret) {
        AUDIO_FUNC_LOGE("Dma prepare fail.");
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioCapturePrepare(const struct AudioCard *card)
{
    int32_t ret;
    struct PlatformData *platformData = NULL;
    if (card == NULL) {
        AUDIO_FUNC_LOGE("audio capture param card is NULL.");
        return HDF_ERR_INVALID_PARAM;
    }

    platformData = PlatformDataFromCard(card);
    if (platformData == NULL) {
        AUDIO_FUNC_LOGE("audio capture PlatformDataFromCard failed.");
        return HDF_ERR_INVALID_PARAM;
    }

    if (platformData->captureBufInfo.virtAddr == NULL) {
        AUDIO_FUNC_LOGE("capture buff is NULL.");
        return HDF_ERR_INVALID_PARAM;
    }
    (void)memset_s(platformData->captureBufInfo.virtAddr, MAX_TRANSFER_BUFF_SIZE, 0, MAX_TRANSFER_BUFF_SIZE);
    platformData->captureBufInfo.rbufOffSet = 0;
    platformData->captureBufInfo.rptrOffSet = 0;
    platformData->captureBufInfo.chnId = 0;
    platformData->captureBufInfo.framesPosition = 0;
    platformData->captureBufInfo.pointer = 0;
    platformData->capturePcmInfo.totalStreamSize = 0;
    platformData->captureBufInfo.wbufOffSet = 0;
    platformData->captureBufInfo.trafCompCount = 0;

    ret = AudioDmaPrep(platformData, AUDIO_CAPTURE_STREAM);
    if (ret) {
        AUDIO_FUNC_LOGE("Dma prepare fail.");
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioPcmPointer(const struct AudioCard *card, uint32_t *pointer, enum AudioStreamType streamType)
{
    int32_t ret;
    struct PlatformData *data = NULL;
    if (card == NULL || pointer == NULL) {
        AUDIO_FUNC_LOGE("param card is NULL.");
        return HDF_ERR_INVALID_PARAM;
    }

    data = PlatformDataFromCard(card);
    if (data == NULL) {
        AUDIO_FUNC_LOGE("PlatformDataFromCard failed.");
        return HDF_FAILURE;
    }

    ret = AudioDmaPointer(data, streamType, pointer);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("Dma Pointer fail.");
        if (ret == HDF_ERR_TIMEOUT && streamType == AUDIO_CAPTURE_STREAM) {
            AUDIO_FUNC_LOGE("dma timeout");
            if (AudioDmaResume(data, streamType) != HDF_SUCCESS) {
                AUDIO_FUNC_LOGE("AudioDmaStart failed.");
                return HDF_FAILURE;
            }
        }
        return ret;
    }

    return HDF_SUCCESS;
}
