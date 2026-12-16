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

#ifndef AUDIO_LINUX_ADAPTER_H
#define AUDIO_LINUX_ADAPTER_H

#include "audio_os_adapter.h"
#include "audio_ddk_err_code.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <thread>
#include <vector>

#include <libusb.h>

namespace OHOS {
namespace HDI {
namespace Usb {
namespace AudioDdk {
namespace V1_0 {

constexpr size_t RING_BUFFER_MIN_SIZE = 32768;
constexpr size_t RING_BUFFER_MAX_SIZE = 2 * 1024 * 1024;
constexpr size_t RING_BUFFER_SIZE = RING_BUFFER_MIN_SIZE;
constexpr uint32_t RING_BUFFER_TARGET_MS = 200; // 按配置换算的目标音频时长，最终容量受上下限约束。
constexpr uint32_t CLOSE_WAIT_TIME_MS = 3000; // 普通 Close 共用的资源等待窗口，超时后保留资源供后续 Close 重试。
constexpr int ISO_TRANSFER_COUNT = 8; // 每个方向分配的异步传输对象数量。
constexpr int PLAY_ISO_PACKETS_MAX = 8;
constexpr uint32_t PLAY_ISO_TARGET_US = 1000; // 单个播放传输对象覆盖的目标时长，单位为微秒。

inline int PlayIsoPacketsForInterval(uint32_t intervalUs)
{
    if (intervalUs == 0) {
        return 1;
    }
    return static_cast<int>(
        std::max(1U, std::min(static_cast<uint32_t>(PLAY_ISO_PACKETS_MAX), PLAY_ISO_TARGET_US / intervalUs)));
}
constexpr uint32_t MAX_WRITE_BYTES = 64 * 1024;
constexpr uint32_t MAX_READ_BYTES = 512 * 1024;

// 枚举顺序对应每声道样本的容器字节数和有效位深。
constexpr uint32_t PCM_SAMPLE_BYTES[] = {1, 1, 2, 3, 4, 4};
constexpr uint8_t PCM_VALID_BITS[] = {8, 8, 16, 24, 24, 32};

inline uint32_t AudioPcmFormatBytes(AudioPcmFormat format)
{
    return format >= AUDIO_PCM_S8 && format <= AUDIO_PCM_32 ? PCM_SAMPLE_BYTES[format] : 0;
}

inline uint8_t AudioPcmFormatBits(AudioPcmFormat format)
{
    return format >= AUDIO_PCM_S8 && format <= AUDIO_PCM_32 ? PCM_VALID_BITS[format] : 0;
}

inline uint8_t AudioPcmFormatSilence(AudioPcmFormat format)
{
    return (format == AUDIO_PCM_U8) ? 0x80 : 0x00;
}

inline uint32_t AudioPcmFrameBytes(uint8_t channels, AudioPcmFormat format)
{
    return static_cast<uint32_t>(channels) * AudioPcmFormatBytes(format);
}

// 单设备、单方向的字节环形队列；读写游标由内部互斥锁保护，保留一个空槽区分满与空。
class RingBuffer {
  public:
    explicit RingBuffer(size_t capacity) : capacity_(capacity), buffer_(capacity), readPos_(0), writePos_(0)
    {
    }

    ~RingBuffer() = default;

    size_t Write(const uint8_t* data, size_t len);

    size_t Read(uint8_t* data, size_t len);

    size_t Peek(uint8_t* data, size_t len);

    size_t AvailableToRead() const;

    size_t AvailableToWrite() const;

    void Clear();

    // 扩容时保留已排队的数据，调用方须保证此时没有传输或回调并发使用
    // 该缓冲区。

    void Resize(size_t newCapacity);

    size_t Capacity() const
    {
        return capacity_;
    }

    bool IsEmpty() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return AvailableToReadLocked() == 0;
    }

    bool IsFull() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return AvailableToWriteLocked() == 0;
    }

  private:
    size_t AvailableToReadLocked() const
    {
        if (writePos_ >= readPos_) {
            return writePos_ - readPos_;
        }
        return capacity_ - readPos_ + writePos_;
    }

    size_t AvailableToWriteLocked() const
    {
        if (writePos_ >= readPos_) {
            return capacity_ - writePos_ + readPos_ - 1;
        }
        return readPos_ - writePos_ - 1;
    }

    size_t capacity_;
    std::vector<uint8_t> buffer_;
    size_t readPos_;
    size_t writePos_;
    mutable std::mutex mutex_;
};

enum class UacVersion : uint8_t {
    UAC_UNKNOWN = 0,
    UAC_1_0 = 1,
    UAC_2_0 = 2,
};

struct AudioUnitInfo {
    uint8_t unitId = 0;
    std::vector<uint8_t> sourceIds;
    uint8_t unitType = 0;
    uint8_t sourceId = 0;
    uint8_t assocTerminal = 0;
    uint8_t clockSourceId = 0;
    uint8_t acInterfaceNumber = 0;
};

struct FeatureUnitInfo {
    uint8_t unitId = 0;
    uint8_t sourceId = 0;
    uint8_t acInterfaceNumber = 0;
    std::vector<AudioControlCapabilities> channelCaps;
};

// 一次成功 Open 的设备资源集合；两方向分别维护数据与状态，USB 句柄和硬件控制仍归同一设备。
struct AudioDeviceContext {
    uint64_t deviceId = 0;
    libusb_device_handle* handle = nullptr; // Close 完成全部传输与回调收尾后才能关闭。
    int playInterfaceIndex = -1;
    int captureInterfaceIndex = -1;
    DeviceInfo deviceInfo;
    std::vector<AltsettingConfig> altsettings;
    std::vector<AltsettingConfig> capsTable; // 设备能力与当前实现支持范围的交集。
    std::vector<ClockSourceInfo> clockSources;
    std::vector<ClockSelectorInfo> clockSelectors;
    std::vector<ClockMultiplierInfo> clockMultipliers;
    std::vector<AudioUnitInfo> audioUnits;
    std::vector<FeatureUnitInfo> featureUnits;
    uint8_t currentClockId = 0;
    UacVersion uacVersion = UacVersion::UAC_UNKNOWN;
    uint8_t acInterfaceNumber = 0;
    bool acInterfaceFound = false;
    bool acParsed = false;
    bool acParseError = false;
    bool asParseError = false;
    std::vector<int> acInterfaceNumbers;
    uint8_t playTerminalLink = 0;
    uint8_t captureTerminalLink = 0;
    bool playPathAmbiguous = false;
    bool capturePathAmbiguous = false;
    uint8_t playClockId = 0;
    uint8_t captureClockId = 0;
    uint8_t playClockAcInterface = 0;
    uint8_t captureClockAcInterface = 0;
    std::map<uint8_t, uint8_t> interfaceAltSettings; // 记录实际设置成功的接口备用设置。

    uint8_t playAltsetting = 0;
    uint8_t captureAltsetting = 0;
    uint32_t playMaxPacketSize = 0;
    uint32_t captureMaxPacketSize = 0;
    uint32_t playSampleRate = 0;
    uint32_t captureSampleRate = 0;
    uint8_t playChannels = 0;
    uint8_t captureChannels = 0;
    AudioPcmFormat playFormat = AUDIO_PCM_16;
    AudioPcmFormat captureFormat = AUDIO_PCM_16;
    // 以下帧大小按“声道数 × 样本存储字节数”计算；服务间隔计数与音频采样帧分开维护。
    uint32_t playFrameSize = 0;
    uint32_t captureFrameSize = 0;
    uint32_t playFramesPerSecond = 1000;
    uint32_t captureFramesPerSecond = 1000;
    uint32_t playFramesBase = 0;
    uint32_t playFramesCeil = 0;
    uint32_t playSampleRem = 0;
    std::atomic<uint32_t> playSampleAccum{0};
    uint32_t playMaxPktBytes = 0;
    bool playConfigured = false;
    bool captureConfigured = false;
    uint32_t playServiceIntervalUs = 1000;
    uint32_t captureServiceIntervalUs = 1000;

    // 运行标志控制后续提交；资源释放条件为在途传输、活动回调和相关线程全部结束。
    std::atomic<bool> isPlaying{false};
    std::atomic<bool> isCapturing{false};
    std::atomic<bool> playbackDone{true};
    std::atomic<bool> captureDone{true};
    std::atomic<int32_t> playError{0};
    std::atomic<int32_t> captureError{0};
    bool captureReadAvailable = false; // 本次打开是否已建立可读取的采集数据状态。

    struct libusb_transfer* playTransfer[ISO_TRANSFER_COUNT] = {nullptr};
    struct libusb_transfer* captureTransfer[ISO_TRANSFER_COUNT] = {nullptr};
    size_t playTransferBusiness[ISO_TRANSFER_COUNT] = {0}; // 每个传输对象携带的应用 PCM 字节数，不含补静音。
    // 逐包业务量，用于完成与取消时结算。
    size_t playTransferPacketBusiness[ISO_TRANSFER_COUNT][PLAY_ISO_PACKETS_MAX] = {};
    int playIsoPackets = 1;
    RingBuffer* playBuffer = nullptr;
    RingBuffer* captureBuffer = nullptr;
    std::atomic<size_t> playBusinessPending{0}; // 已接受但尚未结算的业务字节数，供播放 Drain 判定。
    std::mutex playPendingMutex;
    std::atomic<bool> playDraining{false};
    std::atomic<bool> playDrainFailure{false};
    std::deque<uint8_t> playPendingPcm; // 整笔提交未成功时保留的 PCM，后续按原顺序使用。
    std::mutex playRetryMutex;
    std::mutex playRateMutex;
    std::atomic<uint64_t> playFeedbackRateQ16{0}; // 显式反馈换算后的每秒音频帧数，采用 Q16 定点格式。
    uint64_t playFeedbackAccumQ16 = 0;


    // 只记录本次成功执行的接口操作，关闭时据此释放占用并恢复内核驱动。
    std::vector<int> claimedInterfaces;
    std::vector<int> detachedInterfaces;
    std::vector<int> audioInterfaceNumbers;

    // 播放方向的显式反馈资源。
    std::vector<uint8_t> playFeedbackBuf;
    struct libusb_transfer* playFeedbackTransfer = nullptr;
    std::atomic<bool> playFeedbackActive{false};
    std::atomic<bool> playFeedbackValid{false};
    std::atomic<int> feedbackCbActive{0};
    std::atomic<int> feedbackInflight{0};
    std::recursive_mutex feedbackSubmitMutex;
    uint8_t playFeedbackEndpoint = 0;
    uint32_t playFeedbackIntervalUs = 1000;
    uint8_t playFeedbackLength = 3;

    // 分别记录在途传输和活动 USB 回调数量，作为传输资源收尾的完成条件。
    std::atomic<int> playInflight{0};
    std::atomic<int> captureInflight{0};
    std::atomic<int> playCbActive{0};
    std::atomic<int> captureCbActive{0};
    // 独立在途存储保存已提交的音频数据，保持有效直至 USB 传输完成。
    std::vector<uint8_t> playTransferBuf;
    std::vector<uint8_t> captureTransferBuf;

    std::mutex streamStopMutex;
    std::condition_variable streamStopCv;
    std::mutex streamSubmitMutex;
    std::mutex streamStartMutex;
    std::condition_variable streamStartCv;
    int32_t playStartResult = AUDIO_DDK_SUCCESS;
    int32_t captureStartResult = AUDIO_DDK_SUCCESS;
    bool playStartComplete = false;
    bool captureStartComplete = false;

    // 服务端采集队列及内部读取等待状态，由 captureDeliveryMutex 保护。
    std::mutex captureDeliveryMutex;
    std::condition_variable captureDeliveryCv;
    bool captureReadStopped = true;
    bool captureReadClosing = false;
    uint64_t captureReadGeneration = 0; // Flush 更新序号，使旧读取跨界时返回中断。
    size_t captureReaders = 0; // Close 等待所有同步读取释放上下文后再销毁资源。
    bool captureOverflowPending = false;

    std::thread playbackThread;
    std::thread captureThread;
    std::atomic<bool> playbackThreadDone{true};
    std::atomic<bool> captureThreadDone{true};

    // 累计播放传输、业务字节和回调状态，供诊断日志读取。
    struct PlaybackDiagnostics {
        std::atomic<uint64_t> accepted{0};
        std::atomic<uint64_t> submitted{0};
        std::atomic<uint64_t> completed{0};
        std::atomic<uint64_t> packetOk{0};
        std::atomic<uint64_t> packetError{0};
        std::atomic<uint64_t> cancelled{0};
        std::atomic<uint64_t> actualBytes{0};
        std::atomic<uint64_t> businessBytes{0};
        std::atomic<int> lastTransferStatus{-1};
        std::atomic<int> lastPacketStatus{-1};
        std::atomic<uint32_t> lastRequested{0};
        std::atomic<uint32_t> lastActual{0};
        std::atomic<int64_t> nextLogMs{0};
        std::atomic<uint64_t> paddingPackets{0};
        std::atomic<uint64_t> paddingBytes{0};
        std::atomic<uint64_t> shortagePackets{0};
        std::atomic<bool> seenBusiness{false};
        std::atomic<int64_t> lastCallbackUs{0};
        std::atomic<int64_t> maxCallbackGapUs{0};
        std::atomic<uint64_t> traceRound{0};
        std::atomic<uint64_t> serviceWrites{0};
        std::atomic<uint64_t> queueWrites{0};
        std::atomic<uint64_t> preparedBlocks{0};
        std::atomic<uint64_t> completedBlocks{0};
        std::atomic<uint32_t> acceptedDigest{2166136261U};
        std::atomic<uint32_t> preparedDigest{2166136261U};
        std::atomic<uint64_t> tracedAcceptedBytes{0};
        std::atomic<uint64_t> tracedPreparedBytes{0};
    } playDiagnostics;

    std::chrono::steady_clock::time_point playDiagStartTime = std::chrono::steady_clock::now();
    uint64_t playTotalBytesSent = 0;
    uint32_t playLastCalculatedRate = 0;
    uint32_t playPacketSize = 0;
    std::chrono::steady_clock::time_point playLastDiagLogTime = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point captureDiagStartTime = std::chrono::steady_clock::now();
    uint64_t captureTotalBytesReceived = 0;
    uint32_t captureLastCalculatedRate = 0;
    uint32_t captureLastIsoPacketLen = 0;
    uint32_t captureExpectedPacketLen = 0;
    bool captureRateMismatchDetected = false;
    std::chrono::steady_clock::time_point capLastEmptyLogTime = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point capLastPrintTime = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point capLastLogTime = std::chrono::steady_clock::now();
    uint32_t capEmptyPacketCount = 0;

    std::mutex volumeRangeCacheMutex;
    std::map<uint16_t, AudioVolumeRange> volumeRangeCache; // 按方向、控制声道缓存设备属性，配置变更时失效。

    AudioDeviceContext()
    {
        playBuffer = new (std::nothrow) RingBuffer(RING_BUFFER_MIN_SIZE);
        captureBuffer = new (std::nothrow) RingBuffer(RING_BUFFER_MIN_SIZE);
    }

    // 这里只释放队列存储；所属线程、传输对象和 USB 句柄须在删除上下文前完成收尾。
    ~AudioDeviceContext()
    {
        delete playBuffer;
        delete captureBuffer;
    }
};

enum class AudioDeviceState {
    OPENING,
    OPENED,
    CLOSING,
    FAILED,
};

// 打开前登记设备占用，全部资源回收后再删表；ctx 的有效期由正常调用顺序与关闭流程保证。
struct AudioDeviceEntry {
    uint64_t deviceId = 0;
    int32_t pid = -1; // 保存服务从 IPC 获取的真实调用方 PID，用于校验设备归属。
    uint8_t interfaceIndex = 0;
    AudioDeviceState state = AudioDeviceState::OPENING;
    bool closeRequested = false;
    AudioDeviceContext* ctx = nullptr;
    std::mutex closeMutex; // 串行协调同一设备表项的关闭和资源回收步骤。
    std::condition_variable stateCv;
};

class LinuxAudioOsAdapter : public AudioOsAdapter {
  public:
    LinuxAudioOsAdapter();
    ~LinuxAudioOsAdapter() override;

    int32_t Init() override;
    int32_t Release() override;
    int32_t OpenDevice(uint64_t deviceId, uint8_t interfaceIndex, int32_t pid, AudioDdkDevice& dev) override;
    int32_t CloseDevice(const AudioDdkDevice& dev, int32_t pid) override;
    int32_t SetInterfaceAltSetting(AudioDeviceContext* ctx, uint8_t interfaceNumber, uint8_t alternateSetting) override;
    int32_t Read(AudioDeviceContext* ctx, uint8_t* buffer, uint32_t bufferLen, uint32_t* actualLen,
                 bool& overflow) override;
    int32_t Write(AudioDeviceContext* ctx, const uint8_t* buffer, uint32_t bufferLen, uint32_t requestedLen,
                  uint32_t* actualLen) override;
    int32_t SendControlRequest(AudioDeviceContext* ctx, uint8_t requestType, uint8_t request, uint16_t value,
                               uint16_t index, uint8_t* data, uint16_t length, uint32_t timeout,
                               uint32_t& transferred) override;
    int32_t GetCurrentDeviceInfo(AudioDeviceContext* ctx, DeviceInfo& info) override;
    int32_t GetClockSources(AudioDeviceContext* ctx, std::vector<ClockSourceInfo>& clockSources) override;
    int32_t SetClockSource(AudioDeviceContext* ctx, uint8_t clockId) override;
    int32_t SetAudioParams(AudioDeviceContext* ctx, const AudioParamsInfo& params) override;
    int32_t StartPlayStream(AudioDeviceContext* ctx) override;
    int32_t StartCaptureStream(AudioDeviceContext* ctx) override;
    int32_t ReadCaptureWait(const AudioDdkDevice& dev, int32_t pid, uint8_t* buffer, uint32_t length,
        uint32_t& actual, bool& overflow, bool drain, uint64_t generation, uint32_t& state,
        uint64_t& nextGeneration) override;
    int32_t StopPlayStream(AudioDeviceContext* ctx) override;
    int32_t StopCaptureStream(AudioDeviceContext* ctx) override;
    int32_t DrainStream(AudioDeviceContext* ctx, uint8_t direction) override;
    int32_t FlushStream(AudioDeviceContext* ctx, uint8_t direction) override;
    int32_t SetVolume(AudioDeviceContext* ctx, uint8_t direction, uint8_t channel, int16_t volume) override;
    int32_t GetVolume(AudioDeviceContext* ctx, uint8_t direction, uint8_t channel, int16_t& volume) override;
    int32_t SetMute(AudioDeviceContext* ctx, uint8_t direction, uint8_t channel, bool mute) override;
    int32_t GetMute(AudioDeviceContext* ctx, uint8_t direction, uint8_t channel, bool& mute) override;
    int32_t GetVolumeRange(AudioDeviceContext* ctx, uint8_t direction, uint8_t channel,
                           AudioVolumeRange& range) override;
    int32_t GetControlCapabilities(AudioDeviceContext* ctx, uint8_t direction, uint8_t channel,
                                   AudioControlCapabilities& capabilities) override;

    int32_t GetParamsList(AudioDeviceContext* ctx, std::vector<AltsettingConfig>& configs) override;

  private:
    static uint64_t GetDeviceId(const AudioDdkDevice& dev);
    int32_t FindUsbDevice(uint64_t deviceId, libusb_device** usbDev);
    int32_t FindAndOpenDevice(uint64_t deviceId, uint8_t interfaceIndex, AudioDeviceContext*& ctx);
    int32_t EnumerateAltsettings(AudioDeviceContext* ctx, bool discoverPaths = true);
    int32_t EnumerateClockSources(AudioDeviceContext* ctx);
    int32_t SetSampleRate(AudioDeviceContext* ctx, uint32_t sampleRate, uint8_t direction);
    // 共享 USB 事件线程驱动完成回调；同步停止和收尾等待由控制调用线程执行。
    void EventThread();
    void PlaybackThread(AudioDeviceContext* ctx);
    int32_t SubmitPlayTransfer(AudioDeviceContext* ctx, int index, uint8_t* buffer, int length);
    static void LIBUSB_CALL PlaybackCallback(struct libusb_transfer* transfer);
    void CaptureThread(AudioDeviceContext* ctx);
    int32_t SubmitCaptureTransfer(AudioDeviceContext* ctx, int index, uint8_t* buffer, int length);
    static void LIBUSB_CALL CaptureCallback(struct libusb_transfer* transfer);
    static void LIBUSB_CALL FeedbackCallback(struct libusb_transfer* transfer);

    int32_t AcquireDevice(const AudioDdkDevice& dev, int32_t pid, AudioDeviceContext*& ctx) override;
    // 按实际完成阶段回收，普通 Close 超时保留表项；卸载路径等待资源真正退出。
    int32_t CloseDeviceInternal(const std::shared_ptr<AudioDeviceEntry>& entry, bool fromRelease);
    void FailOpenEntry(const std::shared_ptr<AudioDeviceEntry>& entry);

    // 停止所选方向的传输并等待线程和回调收尾，保留已排队的 PCM。
    int32_t PauseStream(AudioDeviceContext* ctx, bool isPlay);
    int32_t PauseStream(AudioDeviceContext* ctx, bool isPlay, const std::chrono::steady_clock::time_point& deadline);
    bool WaitStreamThreadDone(AudioDeviceContext* ctx, bool isPlay,
                              const std::chrono::steady_clock::time_point& deadline);
    void JoinStreamThread(AudioDeviceContext* ctx, bool isPlay);
    // 等待在途传输和活动回调归零，确认后才能释放传输对象及其缓冲区。
    bool DrainStreamTransfers(AudioDeviceContext* ctx, bool isPlay,
                              const std::chrono::steady_clock::time_point& deadline);
    void FreeStreamTransfers(AudioDeviceContext* ctx, bool isPlay);
    void FreeFeedbackTransfer(AudioDeviceContext* ctx);
    int32_t SubmitPlayBatch(AudioDeviceContext* ctx);
    int32_t SubmitCaptureBatch(AudioDeviceContext* ctx);
    int32_t SubmitFeedback(AudioDeviceContext* ctx);
    static void PreparePlayTransfer(AudioDeviceContext* ctx, int index);
    std::vector<uint8_t> ReadCaptureFrames(AudioDeviceContext* ctx, uint32_t maxBytes, bool& overflow);
    FeatureUnitInfo* FindFeatureUnit(AudioDeviceContext* ctx, uint8_t direction, uint8_t channel);
    // 按真实功能单元组织请求；UAC1 读取当前值用 GET_CUR，UAC2 用 CUR。
    int32_t SendFeatureUnitRequest(AudioDeviceContext* ctx, const FeatureUnitInfo& unit, uint8_t direction,
                                   uint8_t channel, uint8_t control, const uint8_t* data, uint16_t length, bool read,
                                   uint32_t& transferred);

    struct AudioParamSetup {
        const AltsettingConfig* match = nullptr;
        bool isInput = false;
        uint8_t resolvedClockId = 0;
        uint8_t resolvedClockAc = 0;
        int iface = 0;
        bool isUac2 = false;
        bool* sharedConfigured = nullptr;
        uint8_t sharedAltsetting = 0;
        bool sharedWasConfigured = false;
        bool altChanged = false;
        uint32_t frameBytes = 0;
    };
    int32_t ReadUac2VolumeRange(AudioDeviceContext* ctx, uint16_t wValue, uint16_t wIndex, AudioVolumeRange& result);
    int32_t ReadUac1VolumeRange(AudioDeviceContext* ctx, uint16_t wValue, uint16_t wIndex, AudioVolumeRange& result);
    int32_t ConfigureClockSelector(AudioDeviceContext* ctx, ClockSelectorInfo* selector, uint8_t clockId,
                                   uint32_t depth);
    int32_t ConfigureClockPath(AudioDeviceContext* ctx, uint8_t clockId, uint8_t entity, uint32_t depth);
    int32_t ResolveAudioParamSetup(AudioDeviceContext* ctx, const AudioParamsInfo& params, AudioParamSetup& setup);
    void BeginAudioParamSetup(AudioDeviceContext* ctx, const AudioParamsInfo& params, AudioParamSetup& setup);
    int32_t SetAudioParamAltsetting(AudioDeviceContext* ctx, AudioParamSetup& setup, uint8_t alternateSetting);
    int32_t PrepareAudioParamInterface(AudioDeviceContext* ctx, const AudioParamsInfo& params, AudioParamSetup& setup);
    int32_t ApplyAudioParamClock(AudioDeviceContext* ctx, const AudioParamsInfo& params, AudioParamSetup& setup);
    int32_t PrepareAudioParamBuffer(AudioDeviceContext* ctx, const AudioParamsInfo& params, AudioParamSetup& setup);
    void CommitCaptureAudioParams(AudioDeviceContext* ctx, const AudioParamsInfo& params, AudioParamSetup& setup);
    void CommitPlayAudioParams(AudioDeviceContext* ctx, const AudioParamsInfo& params, AudioParamSetup& setup);
    void FinishAudioParamSetup(AudioDeviceContext* ctx, const AudioParamsInfo& params, AudioParamSetup& setup);

    void ResetPlaybackStartState(AudioDeviceContext* ctx);
    int32_t AllocatePlaybackTransfers(AudioDeviceContext* ctx);
    int32_t PreparePlaybackFeedback(AudioDeviceContext* ctx);
    void LogPlaybackStart(AudioDeviceContext* ctx);
    int32_t LaunchPlaybackThread(AudioDeviceContext* ctx);
    int32_t FinishPlaybackStart(AudioDeviceContext* ctx);
    int32_t DrainPlayback(AudioDeviceContext* ctx);
    int32_t DrainCapture(AudioDeviceContext* ctx);
    int32_t DrainEmptyPlayback(AudioDeviceContext* ctx);
    int32_t FlushPlayback(AudioDeviceContext* ctx);
    int32_t FlushCapture(AudioDeviceContext* ctx);
    int32_t PausePreviousCapture(AudioDeviceContext* ctx);
    void ResetCaptureStartState(AudioDeviceContext* ctx);
    int32_t AllocateCaptureTransfers(AudioDeviceContext* ctx);
    int32_t LaunchCaptureThread(AudioDeviceContext* ctx);
    int32_t PublishCaptureStart(AudioDeviceContext* ctx);
    int32_t FinishCaptureStart(AudioDeviceContext* ctx, int32_t startResult);
    static void ResubmitPlayback(AudioDeviceContext* ctx, struct libusb_transfer* transfer);
    static void ResubmitCapture(AudioDeviceContext* ctx, struct libusb_transfer* transfer);
    int32_t PrepareDeviceClose(const std::shared_ptr<AudioDeviceEntry>& entry,
                               const std::chrono::steady_clock::time_point& deadline, bool& closeReady);
    int32_t ClosePlaybackResources(AudioDeviceContext* ctx, const std::chrono::steady_clock::time_point& deadline);
    int32_t CloseCaptureResources(AudioDeviceContext* ctx, const std::chrono::steady_clock::time_point& deadline);

  private:
    // 本适配层实例共享的 USB 环境；设备表锁用于查询和更新设备占用记录。
    libusb_context* ctx_;
    mutable std::recursive_mutex ctxMutex_;
    std::atomic<bool> eventDone_{false};
    std::thread eventThread_;
    std::mutex deviceTableMutex_;
    std::map<uint64_t, std::shared_ptr<AudioDeviceEntry>> deviceTable_;
};

} // 结束 V1_0 命名空间。
} // 结束 AudioDdk 命名空间。
} // 结束 Usb 命名空间。
} // 结束 HDI 命名空间。
} // 结束 OHOS 命名空间。

#endif // 结束头文件保护：AUDIO_LINUX_ADAPTER_H
