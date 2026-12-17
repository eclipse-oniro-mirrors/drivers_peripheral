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

#ifndef DEVICE_COMMON_H
#define DEVICE_COMMON_H

enum AudioHdiCtlEnum {
    AUDIODRV_CTL_IOCTL_INIT,
    AUDIODRV_CTL_IOCTL_STARTUP,
    AUDIODRV_CTL_IOCTL_SCENESELECT,
    AUDIODRV_CTL_IOCTL_UPDATE_ROUTE,
    AUDIODRV_CTL_IOCTL_HARDWARE_PARAMS,
    AUDIODRV_CTL_IOCTL_PREPARE,
    AUDIODRV_CTL_IOCTL_START,
    AUDIODRV_CTL_IOCTL_STOP,
    AUDIODRV_CTL_IOCTL_PAUSE,
    AUDIODRV_CTL_IOCTL_RESUME,
    AUDIODRV_CTL_IOCTL_POINTER,
    AUDIODRV_CTL_IOCTL_READ,
    AUDIODRV_CTL_IOCTL_WRITE,
    AUDIODRV_CTL_IOCTL_BUFFER_ALLOC,
    AUDIODRV_CTL_IOCTL_BUFFER_FREE,
    AUDIODRV_CTL_IOCTL_GET_VOLUME_THRESHOLD,
    AUDIODRV_CTL_IOCTL_SET_VOLUME,
    AUDIODRV_CTL_IOCTL_GET_VOLUME,
    AUDIODRV_CTL_IOCTL_SET_MUTE,
    AUDIODRV_CTL_IOCTL_GET_MUTE,
    AUDIODRV_CTL_IOCTL_GET_GAIN_THRESHOLD,
    AUDIODRV_CTL_IOCTL_SET_GAIN,
    AUDIODRV_CTL_IOCTL_GET_GAIN,
    AUDIODRV_CTL_IOCTL_SET_CHANNELMODE,
    AUDIODRV_CTL_IOCTL_GET_CHANNELMODE,
    AUDIODRV_CTL_IOCTL_SHOUTDOWN,
    AUDIODRV_CTL_IOCTL_RELEASE,
    AUDIODRV_CTL_IOCTL_DSP_DECODE,
    AUDIODRV_CTL_IOCTL_DSP_ENCODE,
    AUDIODRV_CTL_IOCTL_DSP_EQUALIZER
};

#endif
