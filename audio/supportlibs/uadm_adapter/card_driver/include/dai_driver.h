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

#ifndef CODEC_DRIVER_H
#define CODEC_DRIVER_H

#include "audio_core.h"
#include "audio_host.h"

int32_t DaiInit(struct DaiData *dai, const char *devDaiServiceName);
int32_t DaiRead(const struct DaiData *dai, uint32_t reg, uint32_t *value);
int32_t DaiWrite(const struct DaiData *dai, uint32_t reg, uint32_t value);
int32_t DaiStartup(const struct DaiData *dai, enum AudioStreamType streamType);
int32_t DaiHwParams(const struct DaiData *dai, const struct AudioPcmHwParams *param, enum AudioStreamType streamType);
int32_t DaiStart(const struct DaiData *dai, enum AudioStreamType streamType);
int32_t DaiStop(const struct DaiData *dai, enum AudioStreamType streamType);
int32_t DaiPause(const struct DaiData *dai, enum AudioStreamType streamType);
int32_t DaiResume(const struct DaiData *dai, enum AudioStreamType streamType);
int32_t DaiShutdown(const struct DaiData *dai, enum AudioStreamType streamType);
int32_t DaiRelease(const struct DaiData *dai);

#endif
