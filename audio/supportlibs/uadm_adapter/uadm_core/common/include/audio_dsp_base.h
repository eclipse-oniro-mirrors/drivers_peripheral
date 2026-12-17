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

#ifndef AUDIO_DSP_BASE_H
#define AUDIO_DSP_BASE_H

#include "audio_host.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif
#endif /* __cplusplus */

int32_t AudioDspStartup(struct DspDevice *dsp, enum AudioStreamType streamType);
int32_t AudioDspHwParams(struct DspDevice *dsp, const struct AudioPcmHwParams *param, enum AudioStreamType streamType);
int32_t AudioDspStart(struct DspDevice *dsp, enum AudioStreamType streamType);
int32_t AudioDspStop(struct DspDevice *dsp, enum AudioStreamType streamType);
int32_t AudioDspPause(struct DspDevice *dsp, enum AudioStreamType streamType);
int32_t AudioDspResume(struct DspDevice *dsp, enum AudioStreamType streamType);
int32_t AudioDspShutDown(struct DspDevice *dsp, enum AudioStreamType streamType);

#ifdef __cplusplus
#if __cplusplus
}
#endif
#endif /* __cplusplus */

#endif /* AUDIO_DSP_BASE_H */
