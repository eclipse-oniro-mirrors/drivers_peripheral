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

#ifndef AUDIO_HOST_H
#define AUDIO_HOST_H

#include "audio_resample.h"
#include "device_resource_if.h"
#include "hdf_base.h"
#include "hdf_dlist.h"
#include "hdf_log.h"
#include "osal_mem.h"
#include "osal_mutex.h"
#include "securec.h"

#include "audio_if_lib_common.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif
#endif /* __cplusplus */

#define MAX_CARD_NUMBER       32
#define AUDIO_NAME_LENTH      32
#define MAX_RATE_COUNT        20
#define MAX_FORMAT_COUNT      10

struct AudioDevFormat {
    uint32_t devPcmFormat;
    uint32_t devChannls;
    uint32_t devRateCount;
    uint32_t devRate[MAX_RATE_COUNT];
};

struct AudioDeviceDescription {
    bool supportRender;
    bool supportCapture;
    uint32_t renderFormatCount;
    uint32_t captureFormatCount;
    struct AudioDevFormat *renderDevFormat;
    struct AudioDevFormat *captureDevFormat;
};

enum AuidoBitWidth {
    BIT_WIDTH8 = 8,   /* 8 bit witdth */
    BIT_WIDTH16 = 16, /* 16 bit witdth */
    BIT_WIDTH18 = 18, /* 18 bit witdth */
    BIT_WIDTH20 = 20, /* 20 bit witdth */
    BIT_WIDTH24 = 24, /* 24 bit witdth */
    BIT_WIDTH32 = 32, /* 32 bit witdth */
};

struct AudioConfigInfo {
    char cardServiceName[AUDIO_NAME_LENTH];
    char adapterName[AUDIO_NAME_LENTH];   /* adapter classification reported to the HAL: primary/hdmi/usb */
    char codecName[AUDIO_NAME_LENTH];
    char platformName[AUDIO_NAME_LENTH];
    char cpuDaiName[AUDIO_NAME_LENTH];
    char codecDaiName[AUDIO_NAME_LENTH];
    char dspName[AUDIO_NAME_LENTH];
    char dspDaiName[AUDIO_NAME_LENTH];
    struct AudioDeviceDescription *deviceDescription;
};

struct AudioConfigData {
    char cardServiceName[AUDIO_NAME_LENTH];
    char adapterName[AUDIO_NAME_LENTH];
    char codecName[AUDIO_NAME_LENTH];
    char platformName[AUDIO_NAME_LENTH];
    char cpuDaiName[AUDIO_NAME_LENTH];
    char codecDaiName[AUDIO_NAME_LENTH];
    char dspName[AUDIO_NAME_LENTH];
    char dspDaiName[AUDIO_NAME_LENTH];
};

struct AudioCard {
    struct AudioConfigData configData;
    struct AudioRuntimeDevices *rtd;
    struct AudioDeviceDescription *deviceDesc;
    struct AudioResampleContext resample;

    /* Card-specific routes and components. */
    const struct AudioSapmComponent *sapmComponents;
    int32_t sapmComponentsNum;
    const struct AudioSapmRoute *sapmRoutes;
    int32_t sapmRoutesNum;

    struct DListHead list;
    struct DListHead controls;   /* all controls for this card */
    struct DListHead components; /* all components for this card */
    struct DListHead paths;      /* all paths for this card */
    struct DListHead sapmDirty;  /* all dirty for this card */
    enum AudioTurnStandbyMode standbyMode;
    uint64_t time;
    bool sapmSleepState;
    bool sapmStandbyState;
    bool sapmMonitorState;
    bool sapmStandbyStartTimeFlag;
    bool sapmSleepStartTimeFlag;
    bool sapmThreadExit;       /* SAPM thread exit flag */
};

enum CriBuffStatus {
    ENUM_CIR_BUFF_NORMAL = -1,
    ENUM_CIR_BUFF_FULL = -2,
    ENUM_CIR_BUFF_EMPTY = -3,
};

enum AudioStreamDirection {
    AUDIO_RENDER_STREAM_OUT = 0,
    AUDIO_CAPTURE_STREAM_IN,
};

/* SoC PCM stream information */
struct AudioPcmStream {
    uint64_t portDirection;
    /* SNDRV_PCM_FMTBIT_* */
    uint64_t formats;
    /* SNDRV_PCM_RATE_* */
    uint64_t rates;
    /* min rate */
    uint64_t rateMin;
    /* max rate */
    uint64_t rateMax;
    /* min channels */
    uint64_t channelsMin;
    /* max channels */
    uint64_t channelsMax;
    /* max buffer size */
    uint64_t bufferBytesMax;
    /* min period size */
    uint64_t periodBytesMin;
    /* max period size */
    uint64_t periodBytesMax;
    /* min # of periods */
    uint64_t periodsMin;
    /* max # of periods */
    uint64_t periodsMax;
};

struct AudioPortInfo {
    struct AudioPcmStream render;
    struct AudioPcmStream capture;
};

struct PcmInfo {
    enum AudioStreamType streamType;
    /* The number of channels in a frame */
    uint32_t channels;
    /* The number of frames per second */
    uint32_t rate;
    uint32_t bitWidth;
    uint32_t frameSize;
    bool isBigEndian;
    bool isSignedData;
    uint32_t startThreshold;
    uint32_t stopThreshold;
    uint32_t silenceThreshold;
    uint32_t totalStreamSize;
    uint32_t interleaved;
};

struct AudioTxData {
    int32_t status;
    uint32_t waitTime;
    char *buf;            /* buf address */
    unsigned long frames; /* frames number */
};

struct AudioRxData {
    int32_t status;
    uint32_t waitTime;
    char *buf;
    unsigned long bufSize;
    unsigned long frames; /* frames number */
};

struct AudioMmapData {
    void *memoryAddress;       /**< Pointer to the mmap buffer */
    int32_t memoryFd;          /**< File descriptor of the mmap buffer */
    int32_t totalBufferFrames; /**< Total size of the mmap buffer (unit: frame )*/
    int32_t transferFrameSize; /**< Transfer size (unit: frame) */
    int32_t isShareable;       /**< Whether the mmap buffer can be shared among processes */
    uint32_t offset;
};

struct AudioRuntimeDevices {
    /* runtime devices */
    struct CodecDevice *codec;
    struct PlatformDevice *platform;
    struct DaiDevice *codecDai;
    struct DaiDevice *cpuDai;
    struct DspDevice *dsp;
    struct DaiDevice *dspDai;
    uint8_t complete;
    uint32_t frameBits;
    uint8_t *dmaArea;
    unsigned long bufferSize;
};

/* Get a sound card instance */
struct AudioCard *GetCardInstance(const char *serviceName);
/* Same lookup for callers that already hold the card list read lock, so the lock is not taken twice */
struct AudioCard *GetCardInstanceLocked(const char *serviceName);
struct AudioCard *GetCardInstanceFromCodec(const char *codecServiceName);
int32_t AudioCardsInitByConfigData(struct AudioConfigInfo *configData);
int32_t AudioReleaseDaiLink(struct AudioCard *audioCard);
void AudioCardRelease(void);
/* Release a single card that has been unplugged */
void AudioReleaseCardInstance(struct AudioCard *audioCard);
/* Get all sound card instance */
const struct DListHead *GetAllCardInstance(void);
/* Read side of the card list lock, for callers walking the list returned by GetAllCardInstance */
void AudioCardListReadLock(void);
void AudioCardListReadUnlock(void);

#ifdef __cplusplus
#if __cplusplus
}
#endif
#endif /* __cplusplus */

#endif /* AUDIO_HOST_H */
