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

#ifndef AUDIO_DDK_SERVICE_H
#define AUDIO_DDK_SERVICE_H

#include <memory>
#include <mutex>

#include "audio_os_adapter.h"
#include "audio_ddk_err_code.h"
#include "v1_0/iaudio_ddk.h"
#include "iproxy_broker.h"

namespace OHOS {
namespace HDI {
namespace Usb {
namespace AudioDdk {
namespace V1_0 {

class LinuxAudioOsAdapter;
class AudioDdkService;

// USB 控制传输的 wLength 为 16 位，因此长度上限为 65535 字节。
static constexpr uint32_t kMaxControlTransferSize = 65535;

extern "C" __attribute__((visibility("default"))) AudioDdkService *AudioDdkImplGetInstance();

// Audio 自有服务实现：校验实际调用方权限和设备归属，再交由平台适配层执行。
class __attribute__((visibility("default"))) AudioDdkService : public IAudioDdk {
public:
    explicit AudioDdkService(const std::shared_ptr<AudioOsAdapter> &osAdapter);
    ~AudioDdkService() = default;

    int32_t Init() override;
    int32_t Release() override;

    // 创建和释放本服务实例共享的 libusb 上下文与事件线程。
    // 调用方为 HDF 驱动入口。
    int32_t InitSharedEnvironment();
    int32_t ReleaseSharedEnvironment();

    int32_t Open(uint64_t deviceId, uint8_t interfaceIndex, AudioDdkDevice& dev) override;
    int32_t Close(const AudioDdkDevice& dev) override;
    int32_t GetParams(const AudioDdkDevice& dev, std::vector<AudioParamsInfo>& list) override;
    int32_t SetParams(const AudioDdkDevice& dev, const AudioParamsInfo& params) override;
    int32_t SetVolume(const AudioDdkDevice& dev, uint8_t direction, uint8_t channel, int16_t volume) override;
    int32_t GetVolume(const AudioDdkDevice& dev, uint8_t direction, uint8_t channel,
        int16_t &volume) override;
    int32_t SetMute(const AudioDdkDevice& dev, uint8_t direction, uint8_t channel, bool mute) override;
    int32_t GetMute(const AudioDdkDevice& dev, uint8_t direction, uint8_t channel, bool &mute) override;
    int32_t GetVolumeRange(const AudioDdkDevice& dev, uint8_t direction, uint8_t channel,
        AudioVolumeRange &range) override;
    int32_t GetControlCapabilities(const AudioDdkDevice& dev, uint8_t direction, uint8_t channel,
        AudioControlCapabilities &capabilities) override;
    int32_t StartPlay(const AudioDdkDevice& dev) override;
    int32_t StopPlay(const AudioDdkDevice& dev) override;
    int32_t Drain(const AudioDdkDevice& dev, uint8_t direction) override;
    int32_t Flush(const AudioDdkDevice& dev, uint8_t direction) override;
    // 主动读取的内部 IPC 入口，按设备参数启动采集接收路径。
    int32_t StartCaptureRead(const AudioDdkDevice& dev) override;
    // 等待数据或控制状态，通过同步 IPC 回复交付客户端。
    int32_t ReadCaptureWait(const AudioDdkDevice& dev, uint32_t len, bool drain, uint64_t generation,
        std::vector<uint8_t>& data, bool& overflow, uint32_t& state, uint64_t& nextGeneration) override;
    int32_t StopCapture(const AudioDdkDevice& dev) override;
    int32_t Write(const AudioDdkDevice& dev, const std::vector<uint8_t>& data, uint32_t len,
        int32_t& writtenLen) override;
    int32_t Read(const AudioDdkDevice& dev, std::vector<uint8_t>& data, uint32_t len,
        int32_t& readLen, bool& overflow) override;
    int32_t SendVendorRequest(const AudioDdkDevice& dev, uint8_t requestType, uint8_t request,
        uint16_t value, uint16_t index, const std::vector<uint8_t>& data, uint32_t dataLen,
        std::vector<uint8_t>& rxData, uint32_t& transferred) override;
    int32_t GetClockSources(const AudioDdkDevice& dev, std::vector<AudioClockSourceInfo> &clockSources) override;
    int32_t SetClockSource(const AudioDdkDevice& dev, uint8_t clockId) override;

private:
    std::shared_ptr<AudioOsAdapter> osAdapter_; // 共享 USB 环境由 HDF 驱动入口初始化与释放。
};

} // 结束 V1_0 命名空间。
} // 结束 AudioDdk 命名空间。
} // 结束 Usb 命名空间。
} // 结束 HDI 命名空间。
} // 结束 OHOS 命名空间。

#endif // 结束头文件保护：AUDIO_DDK_SERVICE_H
