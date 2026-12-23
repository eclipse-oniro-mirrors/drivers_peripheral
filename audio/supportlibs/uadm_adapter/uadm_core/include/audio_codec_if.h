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

#ifndef AUDIO_CODEC_IF_H
#define AUDIO_CODEC_IF_H

#include "audio_control.h"
#include "audio_host.h"
#include "hdf_io_service_if.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif
#endif /* __cplusplus */

/**
 * @brief Defines Codec device name and data.
 *
 * @since 1.0
 * @version 1.0
 */
struct CodecDevice {
    const char *devCodecName;  /**< Codec device name */
    struct CodecData *devData; /**< Codec module private data */
    struct DListHead list;     /**< Codec list */
};

struct AudioCodecOps {
    int32_t (*Init)(const struct CodecData *codec);
    int32_t (*Read)(const struct CodecData *codec, uint32_t reg, uint32_t *value);
    int32_t (*Write)(const struct CodecData *codec, uint32_t reg, uint32_t value);
    int32_t (*Startup)(struct CodecData *codec, enum AudioStreamType streamType);
    int32_t (*SceneSelect)(struct CodecData *codec, enum AudioStreamType streamType, enum AudioCategory type);
    int32_t (*UpdateRoute)(struct CodecData *codec, enum AudioStreamType streamType, enum AudioPortPin descPins);
    int32_t (*HwParams)(struct CodecData *codec, const struct AudioPcmHwParams *param, enum AudioStreamType streamType);
    int32_t (*Start)(struct CodecData *codec, enum AudioStreamType streamType);
    int32_t (*Stop)(struct CodecData *codec, enum AudioStreamType streamType);
    int32_t (*Pause)(struct CodecData *codec, enum AudioStreamType streamType);
    int32_t (*Resume)(struct CodecData *codec, enum AudioStreamType streamType);
    int32_t (*SetVolume)(struct CodecData *codec, enum AudioStreamType streamType, uint32_t value);
    int32_t (*GetVolume)(struct CodecData *codec, enum AudioStreamType streamType, uint32_t *value);
    int32_t (*SetMute)(struct CodecData *codec, enum AudioStreamType streamType, bool value);
    int32_t (*GetMute)(struct CodecData *codec, enum AudioStreamType streamType, bool *value);
    int32_t (*SetGain)(struct CodecData *codec, enum AudioStreamType streamType, uint32_t value);
    int32_t (*GetGain)(struct CodecData *codec, enum AudioStreamType streamType, uint32_t *value);
    int32_t (*SetChannelMode)(struct CodecData *codec, enum AudioStreamType streamType, enum AudioChannelMode value);
    int32_t (*GetChannelMode)(struct CodecData *codec, enum AudioStreamType streamType, enum AudioChannelMode *value);
    int32_t (*GetVolumeThreshold)(
        struct CodecData *codec, enum AudioStreamType streamType, uint32_t *min, uint32_t *max);
    int32_t (*GetGainThreshold)(struct CodecData *codec, enum AudioStreamType streamType, uint32_t *min, uint32_t *max);
    int32_t (*ShutDown)(struct CodecData *codec, enum AudioStreamType streamType);
    int32_t (*Release)(struct CodecData *device);
};

struct CodecData {
    const char *drvCodecName;      /**< Codec driver name */
    struct AudioPortInfo portInfo; /**< Codec port info */
    struct AudioCodecOps *ops;
    struct AudioKcontrol *controls;            /**< Codec control structure array pointer */
    int numControls;                           /**< Number of array elements of Codec controls */
    struct AudioSapmComponent *sapmComponents; /**< Codec power management component array pointer */
    int numSapmComponent;                      /**< Number of array elements of codec power management component */
    struct AudioSapmRoute *sapmRoutes;         /**< Codec power management route array pointer */
    uint32_t numSapmRoutes;                    /**< Number of power management route array elements */
    unsigned long virtualAddress;              /**< Codec base reg IoRemap address */
    struct AudioRegCfgData *regConfig;         /**< Codec registers configured in HCS */
    struct AudioRegCfgGroupNode **regCfgGroup; /**< Codec register group configured in HCS */
    struct OsalMutex mutex;                    /**< Codec mutex */
    void *privateParam;                        /**< Codec private parameter */
    struct HdfIoService *codecService;
    bool renderRunning;
    bool captureRunning;
};

int32_t AudioCodecInit(struct AudioCard *audioCard, struct CodecDevice *codec);
int32_t AudioCodecRelease(struct AudioCard *audioCard, struct CodecDevice *device);

#ifdef __cplusplus
#if __cplusplus
}
#endif
#endif /* __cplusplus */

#endif /* CODEC_CORE_H */
