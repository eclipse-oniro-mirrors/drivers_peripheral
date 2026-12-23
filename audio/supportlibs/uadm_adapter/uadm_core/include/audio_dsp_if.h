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

#ifndef AUDIO_DSP_IF_H
#define AUDIO_DSP_IF_H

#include "audio_host.h"
#include "hdf_io_service_if.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif
#endif /* __cplusplus */

/**
 * @brief Defines Dsp device name and data.
 *
 * @since 1.0
 * @version 1.0
 */
struct DspDevice {
    const char *devDspName;  /**< Dsp device name */
    struct DspData *devData; /**< Dsp module private data */
    struct DListHead list;   /**< Dsp list */
};

/**
 * @brief Defines Dsp operation function set.
 *
 * @since 1.0
 * @version 1.0
 */
struct AudioDspOps {
    int32_t (*Init)(const struct DspData *dsp);
    int32_t (*Startup)(const struct DspData *dsp, enum AudioStreamType streamType);
    int32_t (*HwParams)(
        const struct DspData *dsp, const struct AudioPcmHwParams *param, enum AudioStreamType streamType);
    int32_t (*Start)(const struct DspData *dsp, enum AudioStreamType streamType);
    int32_t (*Stop)(const struct DspData *dsp, enum AudioStreamType streamType);
    int32_t (*Pause)(const struct DspData *dsp, enum AudioStreamType streamType);
    int32_t (*Resume)(const struct DspData *dsp, enum AudioStreamType streamType);
    int32_t (*Shutdown)(const struct DspData *dsp, enum AudioStreamType streamType);
    int32_t (*Read)(const struct DspDevice *dsp, const void *msgs, const uint32_t len);
    int32_t (*Write)(const struct DspDevice *dsp, const void *msgs, const uint32_t len);
    int32_t (*Decode)(const struct AudioCard *audioCard, const uint8_t *buf, const struct DspDevice *dsp);
    int32_t (*Encode)(const struct AudioCard *audioCard, const uint8_t *buf, const struct DspDevice *dsp);
    int32_t (*Equalizer)(const struct AudioCard *audioCard, const uint8_t *buf, const struct DspDevice *dsp);
    int32_t (*Release)(const struct DspData *dsp);
};

/**
 * @brief Defines dsp private data.
 *
 * @since 1.0
 * @version 1.0
 */
struct DspData {
    const char *drvDspName; /**< Dsp driver name */
    struct HdfIoService *dspService;
    struct AudioDspOps *ops;
};

int32_t AudioDspInit(const struct AudioCard *audioCard, struct DspDevice *device);
int32_t AudioDspRelease(struct AudioCard *audioCard, struct DspDevice *device);

#ifdef __cplusplus
#if __cplusplus
}
#endif
#endif /* __cplusplus */
#endif
