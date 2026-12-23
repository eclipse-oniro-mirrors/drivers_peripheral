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

#ifndef DMA_DRIVER_H
#define DMA_DRIVER_H

#include "audio_core.h"
#include "audio_host.h"

int32_t DmaInit(struct PlatformData *platformData, const char *devDmaServiceName);
int32_t DmaBufAlloc(struct PlatformData *platformData, const enum AudioStreamType streamType);
int32_t DmaBufFree(struct PlatformData *platformData, const enum AudioStreamType streamType);
int32_t DmaPrep(const struct PlatformData *platformData, const enum AudioStreamType streamType);
int32_t DmaConfigHwParams(struct PlatformData *platformData, enum AudioStreamType streamType);
int32_t DmaStart(struct PlatformData *platformData, enum AudioStreamType streamType);
int32_t DmaWrite(struct PlatformData *platformData, uint32_t offset, uint32_t buffSize, char *buffer,
    enum AudioStreamType streamType);
int32_t DmaRead(struct PlatformData *platformData, uint32_t offset, uint32_t buffSize, char *buffer,
    enum AudioStreamType streamType);
int32_t DmaPause(struct PlatformData *platformData, enum AudioStreamType streamType);
int32_t DmaResume(struct PlatformData *platformData, enum AudioStreamType streamType);
int32_t DmaStop(struct PlatformData *platformData, enum AudioStreamType streamType);
int32_t DmaPointer(struct PlatformData *platformData, enum AudioStreamType streamType, uint32_t *pointer);
int32_t DmaRelease(const struct PlatformData *platformData);

#endif
