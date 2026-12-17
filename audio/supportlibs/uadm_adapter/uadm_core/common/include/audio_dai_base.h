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

#ifndef AUDIO_DAI_BASE_H
#define AUDIO_DAI_BASE_H

#include "audio_codec_if.h"
#include "audio_core.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif
#endif /* __cplusplus */

int32_t AudioDaiStartup(struct DaiDevice *dai, enum AudioStreamType streamType);
int32_t AudioDaiHwParams(struct DaiDevice *dai, const struct AudioPcmHwParams *param, enum AudioStreamType streamType);
int32_t AudioDaiStart(struct DaiDevice *dai, enum AudioStreamType streamType);
int32_t AudioDaiStop(struct DaiDevice *dai, enum AudioStreamType streamType);
int32_t AudioDaiPause(struct DaiDevice *dai, enum AudioStreamType streamType);
int32_t AudioDaiResume(struct DaiDevice *dai, enum AudioStreamType streamType);
int32_t AudioDaiShutdown(struct DaiDevice *dai, enum AudioStreamType streamType);

struct DaiData *DaiDataFromCard(const struct AudioCard *card);
int32_t DaiCheckSampleRate(unsigned int sampleRates);
int32_t DaiDeviceReadReg(const struct DaiDevice *dai, uint32_t reg, uint32_t *val);
int32_t DaiDeviceWriteReg(const struct DaiDevice *dai, uint32_t reg, uint32_t value);

#ifdef __cplusplus
#if __cplusplus
}
#endif
#endif /* __cplusplus */

#endif
