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

#ifndef ADM_AUDIO_COMMON_H
#define ADM_AUDIO_COMMON_H

#include "audio_common.h"
#include "audio_control.h"
#include "audio_host.h"

#define SERVIC_NAME_MAX_LEN           32
#define AUDIO_MIN_DEVICENUM           1
#define AUDIODRV_CTL_ELEM_IFACE_MIXER 2 /* virtual mixer control */

enum AudioCriBuffStatus {
    CIR_BUFF_NORMAL = -1,
    CIR_BUFF_FULL = -2,
    CIR_BUFF_EMPTY = -3,
};

int32_t AudioGetAllCardInfo(struct AudioAdapterDescriptor **descs, int32_t *sndCardNum);
struct DevHandle *AudioBindService(const char *name);
void AudioCloseService(const struct DevHandle *handle);

int32_t AudioDaiDeviceStartup(const struct AudioCard *audioCard, enum AudioStreamType streamType);
int32_t AudioDaiDeviceShutdown(const struct AudioCard *audioCard, enum AudioStreamType streamType);
int32_t StreamTriggerRouteImpl(struct AudioCard *audioCard, const struct AudioRuntimeDevices *rtd,
    enum AudioInterfaceLibParaCmdList methodCmd, enum AudioStreamType streamType);
int32_t ControlHostElemWrite(struct AudioCtrlElemValue *elemValue);

#endif
