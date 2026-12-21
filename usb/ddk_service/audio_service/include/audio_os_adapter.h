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

#ifndef AUDIO_OS_ADAPTER_H
#define AUDIO_OS_ADAPTER_H

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "v1_0/audio_ddk_types.h"
#include "audio_ddk_err_code.h"

namespace OHOS {
namespace HDI {
namespace Usb {
namespace AudioDdk {
namespace V1_0 {

constexpr uint8_t DEVICE_ID_BUS_SHIFT = 32;

struct DeviceInfo {
    uint8_t interfaceClass = 0;
    uint8_t interfaceSubClass = 0;
    uint8_t interfaceNumber = 0;
    uint8_t playEndpoint = 0;
    uint8_t captureEndpoint = 0;
    uint32_t maxPacketSize = 0;
};

// 设备真实时钟源及其频率能力，名称和缓存均属于本次设备上下文。
struct ClockSourceInfo {
    uint8_t clockId = 0;
    uint8_t controls = 0;
    uint8_t acInterfaceNumber = 0;
    std::string clockName;
    uint32_t minSampleRate = 0;
    uint32_t maxSampleRate = 0;
    uint32_t sampleRateRes = 0;
    bool hasRangeSupport = false;
    bool hasDiscreteSupport = false;
    uint8_t assocTerminal = 0;
};

// 保存时钟选择器的输入序号和对应时钟源 ID，供切换请求映射。
struct ClockSelectorInfo {
    uint8_t unitId = 0;
    uint8_t nInputPins = 0;
    uint8_t controls = 0;
    uint8_t acInterfaceNumber = 0;
    uint8_t currentInput = 0;
    std::string selectorName;
    std::vector<uint8_t> inputClockIds; // 按描述符输入顺序排列；协议中的输入序号从 1 开始。
};

struct ClockMultiplierInfo {
    uint8_t unitId = 0;
    uint8_t inputClock = 0;
    uint8_t acInterfaceNumber = 0;
    std::string multiplierName;
};

enum class IsoSyncType : uint8_t {
    SYNC_TYPE_NONE = 0,
    SYNC_TYPE_ASYNC = 1,
    SYNC_TYPE_ADAPTIVE = 2,
    SYNC_TYPE_SYNC = 3,
};

enum class AudioFormatType : uint8_t {
    FORMAT_TYPE_UNDEFINED = 0,
    FORMAT_TYPE_I = 1,
    FORMAT_TYPE_II = 2,
    FORMAT_TYPE_III = 3,
    FORMAT_TYPE_IV = 4,
};

// 由设备声明解析的一条真实配置路径，保存格式、接口、端点与时钟的对应关系。
struct AltsettingConfig {
    uint8_t altSetting = 0;
    uint8_t channels = 0;
    uint32_t sampleRate = 0;
    AudioPcmFormat format = AUDIO_PCM_16;
    uint8_t endpoint = 0;
    uint16_t maxPacketSize = 0;          // 解码后的每服务间隔端点容量，单位为字节。
    bool isInput = false; // 以 USB 主机为视角，true 为 IN 采集，false 为 OUT 播放。
    uint8_t interfaceNumber = 0;
    AudioFormatType formatType = AudioFormatType::FORMAT_TYPE_I;
    uint16_t requiredPacketSize = 0;     // 该 PCM 配置每服务间隔需要的字节数。
    IsoSyncType syncType = IsoSyncType::SYNC_TYPE_NONE;
    uint8_t feedbackEndpoint = 0;
    bool usesFeedback = false;
    uint8_t feedbackLength = 3;
    uint32_t feedbackIntervalUs = 1000;
    uint8_t clockId = 0;
    uint8_t clockAcInterface = 0;
    uint8_t terminalLink = 0; // 流接口关联的音频终端 ID，用于定位控制与时钟路径。
    uint32_t serviceIntervalUs = 1000; // 相邻两次端点服务之间的时间，单位为微秒。
    uint32_t framesPerSecond = 1000; // 每秒端点服务次数，用于分配每次传输的音频帧数量。
    bool isExplicitFeedback = false;
    bool needsRateControl = false;
};

struct AudioDeviceContext;

class AudioOsAdapter {
public:

    virtual ~AudioOsAdapter() = default;
    // 初始化与释放服务实例共享的 USB 环境，生命周期对应 HDF 服务实例。
    virtual int32_t Init() = 0;
    virtual int32_t Release() = 0;
    // 按真实调用方 PID 管理设备归属；同一设备在资源完全回收前持续占用。
    virtual int32_t OpenDevice(uint64_t deviceId, uint8_t interfaceIndex, int32_t pid,
        AudioDdkDevice& dev) = 0;
    virtual int32_t CloseDevice(const AudioDdkDevice& dev, int32_t pid) = 0;

    // 设备归属校验成功后，为本次服务操作提供同一设备上下文。
    class DeviceRequest {
    public:
        DeviceRequest(AudioOsAdapter &adapter, const AudioDdkDevice &dev, int32_t pid)
            : result_(adapter.AcquireDevice(dev, pid, context_))
        {
        }

        ~DeviceRequest() = default;
        DeviceRequest(const DeviceRequest &) = delete;
        DeviceRequest &operator=(const DeviceRequest &) = delete;

        int32_t GetResult() const { return result_; }
        AudioDeviceContext *GetContext() const { return context_; }

    private:
        AudioDeviceContext *context_ = nullptr;
        int32_t result_;
    };

    virtual int32_t SetInterfaceAltSetting(AudioDeviceContext *ctx, uint8_t interfaceNumber,
        uint8_t alternateSetting) = 0;
    // 非阻塞读取完整 PCM 帧，actualLen 为实际交付量，overflow 为待报告溢出事件。
    virtual int32_t Read(AudioDeviceContext *ctx, uint8_t *buffer, uint32_t bufferLen,
        uint32_t *actualLen, bool &overflow) = 0;
    /**
     * Synchronously waits for complete capture frames with ownership and context-lifetime protection.
     * generation is a service-owned Flush boundary, not a per-request sequence number.
     * Start with zero for a newly opened device, then pass back nextGeneration from successful calls.
     * Reuse the same value until Flush advances it. During active delivery, an older value returns
     * CAPTURE_READ_INTERRUPTED without consuming frames, allowing the caller to discard an old batch and adopt
     * nextGeneration. A value ahead of the service counter returns AUDIO_DDK_INVALID_PARAMETER without waiting,
     * consuming frames, or clearing pending overflow. It must not be used to choose a future boundary.
     * Stop/Close termination takes precedence over resynchronizing an older generation.
     * The caller must serialize waits for the same capture consumer and coordinate Close/Flush with
     * its delivery thread. A Flush wakes pending waits; no batch is read across a generation mismatch.
     */
    virtual int32_t ReadCaptureWait(const AudioDdkDevice&, int32_t, uint8_t*, uint32_t,
        uint32_t&, bool&, bool, uint64_t, uint32_t&, uint64_t&)
    {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    // bufferLen 为本次实际载荷，requestedLen 保留原始请求长度用于帧对齐校验。
    virtual int32_t Write(AudioDeviceContext *ctx, const uint8_t *buffer, uint32_t bufferLen,
        uint32_t requestedLen, uint32_t *actualLen) = 0;
    // 发送调用方提供的 USB 控制字段与数据，返回传输状态和实际长度。
    virtual int32_t SendControlRequest(AudioDeviceContext *ctx, uint8_t requestType, uint8_t request,
        uint16_t value, uint16_t index, uint8_t *data, uint16_t length, uint32_t timeout,
        uint32_t &transferred) = 0;
    virtual int32_t GetCurrentDeviceInfo(AudioDeviceContext *ctx, DeviceInfo &info) = 0;
    virtual int32_t GetClockSources(AudioDeviceContext *ctx, std::vector<ClockSourceInfo> &clockSources) = 0;
    virtual int32_t SetClockSource(AudioDeviceContext *ctx, uint8_t clockId) = 0;
    virtual int32_t GetParamsList(AudioDeviceContext *ctx, std::vector<AltsettingConfig> &configs) = 0;

    // 选择真实配置并准备该方向资源，数据传输由对应 Start 接口启动。
    virtual int32_t SetAudioParams(AudioDeviceContext *ctx, const AudioParamsInfo &params) = 0;
    virtual int32_t StartPlayStream(AudioDeviceContext *ctx) = 0;
    virtual int32_t StartCaptureStream(AudioDeviceContext *ctx) = 0;
    // Stop 等待收尾并保留数据；Drain 排空适用数据后停止，Flush 显式丢弃余量。
    virtual int32_t StopPlayStream(AudioDeviceContext *ctx) = 0;
    virtual int32_t StopCaptureStream(AudioDeviceContext *ctx) = 0;
    virtual int32_t DrainStream(AudioDeviceContext *ctx, uint8_t direction) = 0;
    virtual int32_t FlushStream(AudioDeviceContext *ctx, uint8_t direction) = 0;
    // 音量使用 1/256 dB 定点值；方向 0/1 为播放/采集，声道 0 为主控。
    virtual int32_t SetVolume(AudioDeviceContext *ctx, uint8_t direction, uint8_t channel,
        int16_t volume) = 0;
    virtual int32_t GetVolume(AudioDeviceContext *ctx, uint8_t direction, uint8_t channel,
        int16_t &volume) = 0;
    virtual int32_t SetMute(AudioDeviceContext *ctx, uint8_t direction, uint8_t channel, bool mute) = 0;
    virtual int32_t GetMute(AudioDeviceContext *ctx, uint8_t direction, uint8_t channel, bool &mute) = 0;
    virtual int32_t GetVolumeRange(AudioDeviceContext *ctx, uint8_t direction, uint8_t channel,
        AudioVolumeRange &range) = 0;
    virtual int32_t GetControlCapabilities(AudioDeviceContext *ctx, uint8_t direction, uint8_t channel,
        AudioControlCapabilities &capabilities) = 0;

private:
    virtual int32_t AcquireDevice(const AudioDdkDevice &dev, int32_t pid, AudioDeviceContext *&ctx) = 0;
};

} // 结束 V1_0 命名空间。
} // 结束 AudioDdk 命名空间。
} // 结束 Usb 命名空间。
} // 结束 HDI 命名空间。
} // 结束 OHOS 命名空间。

#endif // 结束头文件保护：AUDIO_OS_ADAPTER_H
