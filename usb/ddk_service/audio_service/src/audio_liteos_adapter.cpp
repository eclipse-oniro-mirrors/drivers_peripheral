/*
 * Copyright (C) 2026 HiHope Open Source Organization .
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "audio_liteos_adapter.h"
#include "audio_ddk_err_code.h"

namespace OHOS {
namespace HDI {
namespace Usb {
namespace AudioDdk {
namespace V1_0 {

int32_t LiteOsAudioAdapter::Init()
{
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::Release()
{
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::OpenDevice(uint64_t deviceId, uint8_t interfaceIndex, int32_t pid,
    AudioDdkDevice& dev)
{
    (void)deviceId;
    (void)interfaceIndex;
    (void)pid;
    (void)dev;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::CloseDevice(const AudioDdkDevice& dev, int32_t pid)
{
    (void)dev;
    (void)pid;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::AcquireDevice(const AudioDdkDevice &dev, int32_t pid,
    AudioDeviceContext *&ctx)
{
    (void)dev;
    (void)pid;
    ctx = nullptr;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::SetInterfaceAltSetting(AudioDeviceContext *ctx, uint8_t interfaceNumber,
    uint8_t alternateSetting)
{
    (void)ctx;
    (void)interfaceNumber;
    (void)alternateSetting;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::Read(AudioDeviceContext *ctx, uint8_t *buffer, uint32_t bufferLen,
    uint32_t *actualLen, bool &overflow)
{
    (void)ctx;
    (void)buffer;
    (void)bufferLen;
    if (actualLen != nullptr) {
        *actualLen = 0;
    }
    overflow = false;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::Write(AudioDeviceContext *ctx, const uint8_t *buffer, uint32_t bufferLen,
    uint32_t requestedLen, uint32_t *actualLen)
{
    (void)ctx;
    (void)buffer;
    (void)bufferLen;
    (void)requestedLen;
    if (actualLen != nullptr) {
        *actualLen = 0;
    }
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::SendControlRequest(AudioDeviceContext *ctx, uint8_t requestType,
    uint8_t request, uint16_t value, uint16_t index, uint8_t *data, uint16_t length,
    uint32_t timeout, uint32_t &transferred)
{
    (void)ctx;
    (void)requestType;
    (void)request;
    (void)value;
    (void)index;
    (void)data;
    (void)length;
    (void)timeout;
    transferred = 0;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::GetCurrentDeviceInfo(AudioDeviceContext *ctx, DeviceInfo &info)
{
    (void)ctx;
    (void)info;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::GetClockSources(AudioDeviceContext *ctx,
    std::vector<ClockSourceInfo> &clockSources)
{
    (void)ctx;
    (void)clockSources;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::SetClockSource(AudioDeviceContext *ctx, uint8_t clockId)
{
    (void)ctx;
    (void)clockId;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::GetParamsList(AudioDeviceContext *ctx,
    std::vector<AltsettingConfig> &configs)
{
    (void)ctx;
    (void)configs;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::SetAudioParams(AudioDeviceContext *ctx, const AudioParamsInfo &params)
{
    (void)ctx;
    (void)params;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::StartPlayStream(AudioDeviceContext *ctx)
{
    (void)ctx;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::StartCaptureStream(AudioDeviceContext *ctx)
{
    (void)ctx;
    (void)dataCallback;
    (void)errorCallback;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::StopPlayStream(AudioDeviceContext *ctx)
{
    (void)ctx;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::StopCaptureStream(AudioDeviceContext *ctx)
{
    (void)ctx;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::DrainStream(AudioDeviceContext *ctx, uint8_t direction)
{
    (void)ctx;
    (void)direction;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::FlushStream(AudioDeviceContext *ctx, uint8_t direction)
{
    (void)ctx;
    (void)direction;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::SetVolume(AudioDeviceContext *ctx, uint8_t direction, uint8_t channel,
    int16_t volume)
{
    (void)ctx;
    (void)direction;
    (void)channel;
    (void)volume;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::GetVolume(AudioDeviceContext *ctx, uint8_t direction, uint8_t channel,
    int16_t &volume)
{
    (void)ctx;
    (void)direction;
    (void)channel;
    volume = 0;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::SetMute(AudioDeviceContext *ctx, uint8_t direction, uint8_t channel,
    bool mute)
{
    (void)ctx;
    (void)direction;
    (void)channel;
    (void)mute;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::GetMute(AudioDeviceContext *ctx, uint8_t direction, uint8_t channel,
    bool &mute)
{
    (void)ctx;
    (void)direction;
    (void)channel;
    mute = false;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::GetVolumeRange(AudioDeviceContext *ctx, uint8_t direction,
    uint8_t channel, AudioVolumeRange &range)
{
    (void)ctx;
    (void)direction;
    (void)channel;
    range.min = 0;
    range.max = 0;
    range.step = 0;
    return AUDIO_DDK_NOT_SUPPORTED;
}

int32_t LiteOsAudioAdapter::GetControlCapabilities(AudioDeviceContext *ctx, uint8_t direction,
    uint8_t channel, AudioControlCapabilities &capabilities)
{
    (void)ctx;
    (void)direction;
    (void)channel;
    capabilities.volumeReadable = false;
    capabilities.volumeWritable = false;
    capabilities.muteReadable = false;
    capabilities.muteWritable = false;
    return AUDIO_DDK_NOT_SUPPORTED;
}

} // 结束 V1_0 命名空间。
} // 结束 AudioDdk 命名空间。
} // 结束 Usb 命名空间。
} // 结束 HDI 命名空间。
} // 结束 OHOS 命名空间。
