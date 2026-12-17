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

#include "audio_codec_base.h"
#include "audio_codec_if.h"
#include "audio_core.h"
#include "audio_host.h"

int32_t Init(struct CodecData *codec, const char *devCodecServiceName);
int32_t Read(const struct CodecData *codec, uint32_t reg, uint32_t *value);
int32_t Write(const struct CodecData *codec, uint32_t reg, uint32_t value);
int32_t Startup(struct CodecData *codec, enum AudioStreamType streamType);
int32_t SceneSelect(struct CodecData *codec, enum AudioStreamType streamType, enum AudioCategory type);
int32_t UpdateRoute(struct CodecData *codec, enum AudioStreamType streamType, enum AudioPortPin descPins);
int32_t HwParams(struct CodecData *codec, const struct AudioPcmHwParams *param, enum AudioStreamType streamType);
int32_t Start(struct CodecData *codec, enum AudioStreamType streamType);
int32_t Stop(struct CodecData *codec, enum AudioStreamType streamType);
int32_t Pause(struct CodecData *codec, enum AudioStreamType streamType);
int32_t Resume(struct CodecData *codec, enum AudioStreamType streamType);
int32_t SetVolume(struct CodecData *codec, enum AudioStreamType streamType, uint32_t value);
int32_t GetVolume(struct CodecData *codec, enum AudioStreamType streamType, uint32_t *value);
int32_t SetMute(struct CodecData *codec, enum AudioStreamType streamType, bool value);
int32_t GetMute(struct CodecData *codec, enum AudioStreamType streamType, bool *value);
int32_t SetGain(struct CodecData *codec, enum AudioStreamType streamType, uint32_t value);
int32_t GetGain(struct CodecData *codec, enum AudioStreamType streamType, uint32_t *value);
int32_t SetChannelMode(struct CodecData *codec, enum AudioStreamType streamType, enum AudioChannelMode value);
int32_t GetChannelMode(struct CodecData *codec, enum AudioStreamType streamType, enum AudioChannelMode *value);
int32_t GetVolumeThreshold(struct CodecData *codec, enum AudioStreamType streamType, uint32_t *min, uint32_t *max);
int32_t GetGainThreshold(struct CodecData *codec, enum AudioStreamType streamType, uint32_t *min, uint32_t *max);
int32_t ShutDown(struct CodecData *codec, enum AudioStreamType streamType);
int32_t Release(struct CodecData *device);

#endif
