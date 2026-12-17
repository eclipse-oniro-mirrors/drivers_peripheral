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

#ifndef AUDIO_DAI_IF_H
#define AUDIO_DAI_IF_H

#include "audio_control.h"
#include "audio_host.h"
#include "audio_parse.h"
#include "hdf_io_service_if.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif
#endif /* __cplusplus */

/**
 * @brief Defines Dai device name and data.
 *
 * @since 1.0
 * @version 1.0
 */
struct DaiDevice {
    const char *devDaiName;  /**< Dai device name */
    struct DaiData *devData; /**< Dai module private data */
    struct DListHead list;   /**< Dai list */
};

/**
 * @brief Defines Dai operation function set.
 *
 * @since 1.0
 * @version 1.0
 */
struct AudioDaiOps {
    int32_t (*Init)(const struct DaiData *dai);
    int32_t (*Read)(const struct DaiData *dai, uint32_t reg, uint32_t *value);
    int32_t (*Write)(const struct DaiData *dai, uint32_t reg, uint32_t value);
    int32_t (*Startup)(const struct DaiData *dai, enum AudioStreamType streamType);
    int32_t (*HwParams)(
        const struct DaiData *dai, const struct AudioPcmHwParams *param, enum AudioStreamType streamType);
    int32_t (*Start)(const struct DaiData *dai, enum AudioStreamType streamType);
    int32_t (*Stop)(const struct DaiData *dai, enum AudioStreamType streamType);
    int32_t (*Pause)(const struct DaiData *dai, enum AudioStreamType streamType);
    int32_t (*Resume)(const struct DaiData *dai, enum AudioStreamType streamType);
    int32_t (*Shutdown)(const struct DaiData *dai, enum AudioStreamType streamType);
    int32_t (*Release)(const struct DaiData *dai);
};

/**
 * @brief Defines dai private data.
 *
 * @since 1.0
 * @version 1.0
 */
struct DaiData {
    const char *drvDaiName;                    /**< dai driver name */
    const struct AudioDaiOps *ops;             /**< dai set of operation functions */
    struct AudioPortInfo portInfo;             /**< dai port info */
    struct PcmInfo pcmInfo;                    /**< dai pcm info */
    struct AudioKcontrol *controls;            /**< dai control structure array pointer */
    int numControls;                           /**< dai controls the number of structure array elements */
    bool daiInitFlag;                          /**< dai init flag */
    unsigned long regVirtualAddr;              /**< dai base reg IoRemap address */
    struct AudioRegCfgData *regConfig;         /**< dai registers configured in HCS */
    struct AudioRegCfgGroupNode **regCfgGroup; /**< dai register group configured in HCS */
    struct OsalMutex mutex;                    /**< dai mutex */
    void *privateParam;                        /**< dai private parameter */
    struct HdfIoService *daiService;
};

int32_t AudioDaiInit(struct AudioCard *audioCard, struct DaiDevice *dai);
int32_t AudioDaiRelease(struct AudioCard *audioCard, struct DaiDevice *dai);

#ifdef __cplusplus
#if __cplusplus
}
#endif
#endif /* __cplusplus */

#endif
