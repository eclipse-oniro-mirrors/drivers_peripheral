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

#ifndef AUDIO_DMA_BASE_H
#define AUDIO_DMA_BASE_H

#include "audio_host.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif
#endif /* __cplusplus */

int32_t AudioDmaBufAlloc(struct PlatformData *data, enum AudioStreamType streamType);
int32_t AudioDmaBufFree(struct PlatformData *data, enum AudioStreamType streamType);
int32_t AudioDmaConfigHwParams(struct PlatformData *data, enum AudioStreamType streamType);
int32_t AudioDmaPrep(struct PlatformData *data, enum AudioStreamType streamType);
int32_t AudioDmaStart(struct PlatformData *data, enum AudioStreamType streamType);
int32_t AudioDmaWrite(
    struct PlatformData *data, uint32_t offset, uint32_t buffSize, char *buffer, enum AudioStreamType streamType);
int32_t AudioDmaRead(
    struct PlatformData *data, uint32_t offset, uint32_t buffSize, char *buf, enum AudioStreamType streamType);
int32_t AudioDmaStop(struct PlatformData *data, enum AudioStreamType streamType);
int32_t AudioDmaPause(struct PlatformData *data, enum AudioStreamType streamType);
int32_t AudioDmaResume(struct PlatformData *data, enum AudioStreamType streamType);
int32_t AudioDmaPointer(struct PlatformData *data, enum AudioStreamType streamType, uint32_t *pointer);

#ifdef __cplusplus
#if __cplusplus
}
#endif
#endif /* __cplusplus */

#endif
