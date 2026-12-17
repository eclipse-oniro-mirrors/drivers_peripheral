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

#ifndef AUDIO_CODEC_BASE_H
#define AUDIO_CODEC_BASE_H

#include "audio_codec_if.h"
#include "audio_core.h"
#include "audio_host.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif
#endif /* __cplusplus */

enum I2sFrequency {
    I2S_SAMPLE_FREQUENCY_8000 = 8000,   /* 8kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_11025 = 11025, /* 11.025kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_12000 = 12000, /* 12kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_16000 = 16000, /* 16kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_22050 = 22050, /* 22.050kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_24000 = 24000, /* 24kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_32000 = 32000, /* 32kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_44100 = 44100, /* 44.1kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_48000 = 48000, /* 48kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_64000 = 64000, /* 64kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_88200 = 88200, /* 88.2kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_96000 = 96000  /* 96kHz sample_rate */
};

enum I2sFrequencyRegVal {
    I2S_SAMPLE_FREQUENCY_REG_VAL_8000 = 0x0,  /* 8kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_REG_VAL_11025 = 0x1, /* 11.025kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_REG_VAL_12000 = 0x2, /* 12kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_REG_VAL_16000 = 0x3, /* 16kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_REG_VAL_22050 = 0x4, /* 22.050kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_REG_VAL_24000 = 0x5, /* 24kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_REG_VAL_32000 = 0x6, /* 32kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_REG_VAL_44100 = 0x7, /* 44.1kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_REG_VAL_48000 = 0x8, /* 48kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_REG_VAL_64000 = 0x9, /* 64kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_REG_VAL_88200 = 0xA, /* 88.2kHz sample_rate */
    I2S_SAMPLE_FREQUENCY_REG_VAL_96000 = 0xB  /* 96kHz sample_rate */
};

struct I2cTransferParam {
    uint16_t i2cDevAddr;
    uint16_t i2cBusNumber;
    uint16_t i2cRegDataLen; // default 16 bit
};

struct DaiParamsVal {
    uint32_t frequencyVal;
    uint32_t formatVal;
    uint32_t channelVal;
};

int32_t AudioCodecStartup(struct CodecDevice *codec, enum AudioStreamType streamType);
int32_t AudioCodecSceneSelect(struct CodecDevice *codec, enum AudioStreamType streamType, enum AudioCategory type);
int32_t AudioCodecUpdateRoute(struct CodecDevice *codec, enum AudioStreamType streamType, enum AudioPortPin descPins);
int32_t AudioCodeHwParams(
    struct CodecDevice *codec, const struct AudioPcmHwParams *param, enum AudioStreamType streamType);
int32_t AudioCodeStart(struct AudioCard *card, struct CodecDevice *codec, enum AudioStreamType streamType);
int32_t AudioCodeStop(struct AudioCard *card, struct CodecDevice *codec, enum AudioStreamType streamType);
int32_t AudioCodePause(struct AudioCard *card, struct CodecDevice *codec, enum AudioStreamType streamType);
int32_t AudioCodeResume(struct AudioCard *card, struct CodecDevice *codec, enum AudioStreamType streamType);
int32_t AudioCodeSetVolume(struct CodecDevice *codec, enum AudioStreamType streamType, uint32_t value);
int32_t AudioCodeGetVolume(struct CodecDevice *codec, enum AudioStreamType streamType, uint32_t *value);
int32_t AudioCodeSetMute(struct CodecDevice *codec, enum AudioStreamType streamType, bool value);
int32_t AudioCodeGetMute(struct CodecDevice *codec, enum AudioStreamType streamType, bool *value);
int32_t AudioCodeSetGain(struct CodecDevice *codec, enum AudioStreamType streamType, uint32_t value);
int32_t AudioCodeGetGain(struct CodecDevice *codec, enum AudioStreamType streamType, uint32_t *value);
int32_t AudioCodeSetChannelMode(
    struct CodecDevice *codec, enum AudioStreamType streamType, enum AudioChannelMode value);
int32_t AudioCodeGetChannelMode(
    struct CodecDevice *codec, enum AudioStreamType streamType, enum AudioChannelMode *value);
int32_t AudioCodeGetVolumeThreshold(
    struct CodecDevice *codec, enum AudioStreamType streamType, uint32_t *min, uint32_t *max);
int32_t AudioCodeGetGainThreshold(
    struct CodecDevice *codec, enum AudioStreamType streamType, uint32_t *min, uint32_t *max);
int32_t AudioCodecShutDown(struct CodecDevice *codec, enum AudioStreamType streamType);
int32_t CodecSetConfigInfoOfControls(struct CodecData *codeData);
int32_t CodecDeviceReadReg(const struct CodecDevice *codec, uint32_t reg, uint32_t *value);
int32_t CodecDeviceWriteReg(const struct CodecDevice *codec, uint32_t reg, uint32_t value);
int32_t CodecDaiRegI2cRead(const struct DaiDevice *dai, uint32_t reg, uint32_t *value);
int32_t CodecDaiRegI2cWrite(const struct DaiDevice *dai, uint32_t reg, uint32_t value);
int32_t CodecDeviceRegI2cRead(const struct CodecDevice *codec, uint32_t reg, uint32_t *value);
int32_t CodecDeviceRegI2cWrite(const struct CodecDevice *codec, uint32_t reg, uint32_t value);
int32_t CodecDeviceInitRegConfig(const struct CodecDevice *device);

#ifdef __cplusplus
#if __cplusplus
}
#endif
#endif /* __cplusplus */

#endif
