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

#ifndef AUDIO_LITEOS_ADAPTER_H
#define AUDIO_LITEOS_ADAPTER_H

#include "audio_os_adapter.h"

namespace OHOS {
namespace HDI {
namespace Usb {
namespace AudioDdk {
namespace V1_0 {

// LiteOS 平台适配占位实现，各操作返回 AUDIO_DDK_NOT_SUPPORTED。
class LiteOsAudioAdapter : public AudioOsAdapter {
public:
    int32_t Init() override;
    int32_t Release() override;
    int32_t OpenDevice(uint64_t deviceId, uint8_t interfaceIndex, int32_t pid,
        AudioDdkDevice& dev) override;
    int32_t CloseDevice(const AudioDdkDevice& dev, int32_t pid) override;
    int32_t SetInterfaceAltSetting(AudioDeviceContext *ctx, uint8_t interfaceNumber,
        uint8_t alternateSetting) override;
    int32_t Read(AudioDeviceContext *ctx, uint8_t *buffer, uint32_t bufferLen,
        uint32_t *actualLen, bool &overflow) override;
    int32_t Write(AudioDeviceContext *ctx, const uint8_t *buffer, uint32_t bufferLen,
        uint32_t requestedLen, uint32_t *actualLen) override;
    int32_t SendControlRequest(AudioDeviceContext *ctx, uint8_t requestType, uint8_t request,
        uint16_t value, uint16_t index, uint8_t *data, uint16_t length, uint32_t timeout,
        uint32_t &transferred) override;
    int32_t GetCurrentDeviceInfo(AudioDeviceContext *ctx, DeviceInfo &info) override;
    int32_t GetClockSources(AudioDeviceContext *ctx, std::vector<ClockSourceInfo> &clockSources) override;
    int32_t SetClockSource(AudioDeviceContext *ctx, uint8_t clockId) override;
    int32_t GetParamsList(AudioDeviceContext *ctx, std::vector<AltsettingConfig> &configs) override;
    int32_t SetAudioParams(AudioDeviceContext *ctx, const AudioParamsInfo &params) override;
    int32_t StartPlayStream(AudioDeviceContext *ctx) override;
    int32_t StartCaptureStream(AudioDeviceContext *ctx) override;
    int32_t StopPlayStream(AudioDeviceContext *ctx) override;
    int32_t StopCaptureStream(AudioDeviceContext *ctx) override;
    int32_t DrainStream(AudioDeviceContext *ctx, uint8_t direction) override;
    int32_t FlushStream(AudioDeviceContext *ctx, uint8_t direction) override;
    int32_t SetVolume(AudioDeviceContext *ctx, uint8_t direction, uint8_t channel,
        int16_t volume) override;
    int32_t GetVolume(AudioDeviceContext *ctx, uint8_t direction, uint8_t channel, int16_t &volume) override;
    int32_t SetMute(AudioDeviceContext *ctx, uint8_t direction, uint8_t channel, bool mute) override;
    int32_t GetMute(AudioDeviceContext *ctx, uint8_t direction, uint8_t channel, bool &mute) override;
    int32_t GetVolumeRange(AudioDeviceContext *ctx, uint8_t direction, uint8_t channel,
        AudioVolumeRange &range) override;
    int32_t GetControlCapabilities(AudioDeviceContext *ctx, uint8_t direction, uint8_t channel,
        AudioControlCapabilities &capabilities) override;

private:
    int32_t AcquireDevice(const AudioDdkDevice &dev, int32_t pid, AudioDeviceContext *&ctx) override;
};

} // 结束 V1_0 命名空间。
} // 结束 AudioDdk 命名空间。
} // 结束 Usb 命名空间。
} // 结束 HDI 命名空间。
} // 结束 OHOS 命名空间。

#endif // 结束头文件保护：AUDIO_LITEOS_ADAPTER_H
