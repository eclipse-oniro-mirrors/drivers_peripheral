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

#ifndef AUDIO_PLATFORM_IF_H
#define AUDIO_PLATFORM_IF_H

#include "audio_host.h"
#include "audio_platform_base.h"
#include "hdf_io_service_if.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif
#endif /* __cplusplus */

/**
 * @brief Defines paltform private data.
 *
 * @since 1.0
 * @version 1.0
 */
struct PlatformData {
    const char *drvPlatformName;               /**< Platform module name */
    struct AudioDmaOps *ops;                   /**< Platform module private data */
    struct CircleBufInfo renderBufInfo;        /**< Render pcm stream transfer */
    struct CircleBufInfo captureBufInfo;       /**< Capture pcm stream transfer */
    struct PcmInfo renderPcmInfo;              /**< Render pcm stream info */
    struct PcmInfo capturePcmInfo;             /**< Capture pcm stream info */
    bool platformInitFlag;                     /**< Platform init flag */
    struct AudioMmapData mmapData;             /**< Mmap mode transfer data */
    uint32_t mmapLoopCount;                    /**< Loop count for mmap mode pcm stream */
    void *dmaPrv;                              /**< Platform dma private data */
    struct AudioRegCfgData *regConfig;         /**< Codec registers configured in HCS */
    struct AudioRegCfgGroupNode **regCfgGroup; /**< Codec register group configured in HCS */
    struct HdfIoService *dmaService;
};

/**
 * @brief Defines Dma operation function set.
 *
 * @since 1.0
 * @version 1.0
 */
struct AudioDmaOps {
    int32_t (*DmaBufAlloc)(struct PlatformData *platformData, const enum AudioStreamType streamType);
    int32_t (*DmaBufFree)(struct PlatformData *platformData, const enum AudioStreamType streamType);
    int32_t (*DmaPrep)(const struct PlatformData *platformData, const enum AudioStreamType streamType);
    int32_t (*DmaPointer)(struct PlatformData *platformData, const enum AudioStreamType streamType, uint32_t *pointer);
    int32_t (*DmaConfigHwParams)(struct PlatformData *data, enum AudioStreamType streamType);
    int32_t (*DmaStart)(struct PlatformData *data, enum AudioStreamType streamType);
    int32_t (*DmaWrite)(
        struct PlatformData *data, uint32_t offset, uint32_t buffSize, char *buffer, enum AudioStreamType streamType);
    int32_t (*DmaRead)(
        struct PlatformData *data, uint32_t offset, uint32_t buffSize, char *buffer, enum AudioStreamType streamType);
    int32_t (*DmaPause)(struct PlatformData *data, enum AudioStreamType streamType);
    int32_t (*DmaResume)(struct PlatformData *data, enum AudioStreamType streamType);
    int32_t (*DmaStop)(struct PlatformData *data, enum AudioStreamType streamType);
};

/**
 * @brief Defines Dai device name and data.
 *
 * @since 1.0
 * @version 1.0
 */
struct PlatformDevice {
    const char *devPlatformName;  /**< Platform device name */
    struct PlatformData *devData; /**< Platform module private data */
    struct DListHead list;        /**< Platform list */
};

/**
 * @brief Defines platform device init.
 *
 * @param audioCard Indicates an audio card device.
 * @param platform Indicates a platform device.
 *
 * @return Returns <b>0</b> if Platform device init success; returns a non-zero value otherwise.
 *
 * @since 1.0
 * @version 1.0
 */
int32_t AudioPlatformInit(const struct AudioCard *audioCard, struct PlatformDevice *platform);
int32_t PlatformRelease(struct AudioCard *audioCard, struct PlatformDevice *platform);

#ifdef __cplusplus
#if __cplusplus
}
#endif
#endif /* __cplusplus */

#endif
