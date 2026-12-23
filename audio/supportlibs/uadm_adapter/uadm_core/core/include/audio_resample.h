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

#ifndef AUDIO_RESAMPLE_H
#define AUDIO_RESAMPLE_H

#include "hdf_base.h"
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswresample/swresample.h>

#define AUDIO_RESAMPLE_OUTPUT_BUFFER_SIZE 18000

struct AudioResampleParam {
    uint32_t inputRate;
    enum AVSampleFormat inputFmt;
    uint32_t inputChannel;
    uint32_t outputRate;
    enum AVSampleFormat outputFmt;
    uint32_t outputChannel;
};

struct AudioResampleData {
    const uint8_t *inputData;
    uint32_t inputSamples;
    uint8_t *outputData;
    uint32_t outputSamples;
};

struct AudioResampleContext {
    bool renderNeedResemple;
    bool captureNeedResemple;
    uint8_t *outputRenderBuffer;
    uint8_t *outputCaptureBuffer;
    struct SwrContext *renderSwr;
    struct SwrContext *captureSwr;
    struct AudioResampleParam renderRspParam;
    struct AudioResampleParam captureRspParam;
};

int32_t AudioResampleContextInit(struct SwrContext **swr);
int32_t AudioSampFmtToRsmplFmt(uint32_t sampFmt, enum AVSampleFormat *format);
int32_t AudioResampleSetParam(struct SwrContext *swr, struct AudioResampleParam *param);
int32_t AudioResamplePcmData(struct SwrContext *swr, struct AudioResampleData *resampleData);
int32_t AudioResampleContextRelease(struct SwrContext **swr);

#endif