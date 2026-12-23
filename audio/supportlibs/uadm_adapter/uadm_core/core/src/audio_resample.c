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

#include "audio_resample.h"
#include "audio_uhdf_log.h"
#include "hdf_base.h"
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <time.h>

#define HDF_LOG_TAG HDF_AUDIO_HAL_LIB

enum DataChannelCount {
    DATA_CHANNEL_MONO = 1,
    DATA_CHANNEL_STEREO = 2,
};

enum DataBitWidth {
    DATA_BIT_WIDTH8 = 8,   /* 8 bit witdth */
    DATA_BIT_WIDTH16 = 16, /* 16 bit witdth */
    DATA_BIT_WIDTH18 = 18, /* 18 bit witdth */
    DATA_BIT_WIDTH20 = 20, /* 20 bit witdth */
    DATA_BIT_WIDTH24 = 24, /* 24 bit witdth */
    DATA_BIT_WIDTH32 = 32, /* 32 bit witdth */
};

enum AudioSampleFormat {
    AUDIO_SAMPLE_FORMAT_S8 = 0,
    AUDIO_SAMPLE_FORMAT_S8P = 1,
    AUDIO_SAMPLE_FORMAT_U8 = 2,
    AUDIO_SAMPLE_FORMAT_U8P = 3,
    AUDIO_SAMPLE_FORMAT_S16 = 4,
    AUDIO_SAMPLE_FORMAT_S16P = 5,
    AUDIO_SAMPLE_FORMAT_U16 = 6,
    AUDIO_SAMPLE_FORMAT_U16P = 7,
    AUDIO_SAMPLE_FORMAT_S24 = 8,
    AUDIO_SAMPLE_FORMAT_S24P = 9,
    AUDIO_SAMPLE_FORMAT_U24 = 10,
    AUDIO_SAMPLE_FORMAT_U24P = 11,
    AUDIO_SAMPLE_FORMAT_S32 = 12,
    AUDIO_SAMPLE_FORMAT_S32P = 13,
    AUDIO_SAMPLE_FORMAT_U32 = 14,
    AUDIO_SAMPLE_FORMAT_U32P = 15,
    AUDIO_SAMPLE_FORMAT_S64 = 16,
    AUDIO_SAMPLE_FORMAT_S64P = 17,
    AUDIO_SAMPLE_FORMAT_U64 = 18,
    AUDIO_SAMPLE_FORMAT_U64P = 19,
    AUDIO_SAMPLE_FORMAT_F32 = 20,
    AUDIO_SAMPLE_FORMAT_F32P = 21,
    AUDIO_SAMPLE_FORMAT_F64 = 22,
    AUDIO_SAMPLE_FORMAT_F64P = 23,
};

int32_t AudioResampleContextInit(struct SwrContext **swr)
{
    if (swr == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    if (*swr == NULL) {
        *swr = swr_alloc();
        if (*swr == NULL) {
            AUDIO_FUNC_LOGE("swr_alloc failed");
            return HDF_FAILURE;
        }
    }

    return HDF_SUCCESS;
}

int32_t AudioSampFmtToRsmplFmt(uint32_t sampFmt, enum AVSampleFormat *format)
{
    if (format == NULL) {
        AUDIO_FUNC_LOGE("format is null.");
        return HDF_ERR_INVALID_PARAM;
    }
    switch (sampFmt) {
        case AUDIO_SAMPLE_FORMAT_U8:
            *format = AV_SAMPLE_FMT_U8;
            break;

        case AUDIO_SAMPLE_FORMAT_S16:
            *format = AV_SAMPLE_FMT_S16;
            break;

        case AUDIO_SAMPLE_FORMAT_S32:
            *format = AV_SAMPLE_FMT_S32;
            break;

        default:
            AUDIO_FUNC_LOGE("bitWidth: %{public}d is not define.", sampFmt);
            return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static uint64_t GetChannelLayout(uint32_t channel)
{
    if (channel == DATA_CHANNEL_STEREO) {
        return AV_CH_LAYOUT_STEREO;
    }
    return AV_CH_LAYOUT_MONO;
}

static int32_t SetSwrInputParam(struct SwrContext *swr, struct AudioResampleParam *param)
{
    uint64_t channel;

    channel = GetChannelLayout(param->inputChannel);

#if LIBAVUTIL_VERSION_MAJOR >= 57 // FFmpeg 5.0 and later
    AVChannelLayout chLayout;
    av_channel_layout_from_mask(&chLayout, channel);
    if (av_opt_set_chlayout(swr, "in_chlayout", &chLayout, 0) < 0) {
        AUDIO_FUNC_LOGE("set input channel failed");
        return HDF_FAILURE;
    }
#else
    if (av_opt_set_int(swr, "in_channel_layout", channel, 0) < 0) {
        AUDIO_FUNC_LOGE("set input channel failed");
        return HDF_FAILURE;
    }
#endif

    if (av_opt_set_int(swr, "in_sample_rate", param->inputRate, 0) < 0) {
        AUDIO_FUNC_LOGE("set input rate failed");
        return HDF_FAILURE;
    }

    if (av_opt_set_sample_fmt(swr, "in_sample_fmt", param->inputFmt, 0) < 0) {
        AUDIO_FUNC_LOGE("set input format failed");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static int32_t SetSwrOutputParam(struct SwrContext *swr, struct AudioResampleParam *param)
{
    uint64_t channel;

    channel = GetChannelLayout(param->outputChannel);

#if LIBAVUTIL_VERSION_MAJOR >= 57
    AVChannelLayout chLayout;
    av_channel_layout_from_mask(&chLayout, channel);
    if (av_opt_set_chlayout(swr, "out_chlayout", &chLayout, 0) < 0) {
        AUDIO_FUNC_LOGE("set out channel failed");
        return HDF_FAILURE;
    }
#else
    if (av_opt_set_int(swr, "out_channel_layout", channel, 0) < 0) {
        AUDIO_FUNC_LOGE("set out channel failed");
        return HDF_FAILURE;
    }
#endif

    if (av_opt_set_int(swr, "out_sample_rate", param->outputRate, 0) < 0) {
        AUDIO_FUNC_LOGE("set out rate failed");
        return HDF_FAILURE;
    }

    if (av_opt_set_sample_fmt(swr, "out_sample_fmt", param->outputFmt, 0) < 0) {
        AUDIO_FUNC_LOGE("set out format failed");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

int32_t AudioResampleSetParam(struct SwrContext *swr, struct AudioResampleParam *param)
{
    int32_t ret;

    if (swr == NULL || param == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    ret = SetSwrInputParam(swr, param);
    if (ret != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    ret = SetSwrOutputParam(swr, param);
    if (ret != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    if (swr_init(swr) < 0) {
        AUDIO_FUNC_LOGE("swr_init failed");
        return HDF_FAILURE;
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioResamplePcmData(struct SwrContext *swr, struct AudioResampleData *resampleData)
{
    if (swr == NULL || resampleData == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    resampleData->outputSamples = swr_convert(swr, &resampleData->outputData, AUDIO_RESAMPLE_OUTPUT_BUFFER_SIZE,
        &resampleData->inputData, resampleData->inputSamples);
    if (resampleData->outputSamples < 0) {
        AUDIO_FUNC_LOGE("swr_convert failed");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

int32_t AudioResampleContextRelease(struct SwrContext **swr)
{
    if (swr != NULL && *swr != NULL) {
        /* swr_free() sets *swr to NULL so the caller cannot reuse or double-free it */
        swr_free(swr);
    }
    return HDF_SUCCESS;
}