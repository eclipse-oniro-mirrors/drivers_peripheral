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

#ifndef AUDIO_LINUX_ADAPTER_INTERNAL_H
#define AUDIO_LINUX_ADAPTER_INTERNAL_H

#include "audio_linux_adapter.h"

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
AudioOsAdapter* CreateAudioOsAdapter();
void DestroyAudioOsAdapter(AudioOsAdapter* adapter);
namespace AudioAdapterInternal {
using LibusbSpeed = libusb_speed;

constexpr size_t VOLUME_RANGE_MIN_OFFSET = 2;
constexpr size_t VOLUME_RANGE_MAX_OFFSET = 4;
constexpr size_t VOLUME_RANGE_STEP_OFFSET = 6;
constexpr uint8_t USB_CLASS_AUDIO = 0x01;

constexpr uint8_t USB_SUBCLASS_AUDIOCONTROL = 0x01;

constexpr uint8_t USB_SUBCLASS_AUDIOSTREAMING = 0x02;

constexpr uint8_t CS_INTERFACE = 0x24;

constexpr uint8_t CS_ENDPOINT = 0x25;

constexpr uint8_t AS_GENERAL = 0x01;

constexpr uint8_t FORMAT_TYPE = 0x02;

constexpr uint8_t INPUT_TERMINAL = 0x02;

constexpr uint8_t OUTPUT_TERMINAL = 0x03;

constexpr uint8_t FEATURE_UNIT = 0x06;

constexpr uint8_t CLOCK_SOURCE = 0x0A;

constexpr uint8_t CLOCK_SELECTOR = 0x0B;

constexpr uint8_t CLOCK_MULTIPLIER = 0x0C;

constexpr uint8_t CONTROL_MUTE = 0x01;

constexpr uint8_t CONTROL_VOLUME = 0x02;

constexpr uint8_t UAC_REQUEST_CUR = 0x01;

constexpr uint8_t UAC_REQUEST_RANGE = 0x02;

constexpr uint8_t UAC_REQUEST_GET_CUR = 0x81;

constexpr uint8_t UAC_REQUEST_GET_MIN = 0x82;

constexpr uint8_t UAC_REQUEST_GET_MAX = 0x83;

constexpr uint8_t UAC_REQUEST_GET_RES = 0x84;

constexpr uint8_t CTRL_REQ_IFACE_OUT = 0x21;

constexpr uint8_t CTRL_REQ_IFACE_IN = 0xA1;

constexpr uint8_t CTRL_REQ_EP_OUT = 0x22;

constexpr uint16_t UAC_WVALUE_SAMPLING_FREQ = 0x0100;

constexpr uint16_t UAC_WVALUE_CLOCK_SELECTOR = 0x0100;

// 单次标准控制请求的超时，单位为毫秒；调整时须同时评估 Close 等待窗口。
constexpr uint32_t CONTROL_TIMEOUT_MS = 1000;

constexpr uint32_t DEFAULT_TIMEOUT_MS = 1000;

constexpr uint32_t MAX_AC_ENTITY_DEPTH = 32;

constexpr uint32_t UAC2_MAX_RANGE_COUNT = 64;

constexpr uint32_t UAC_CANDIDATE_RATES[] = {8000,  11025, 12000, 16000, 22050,  24000,  32000, 44100,
                                            48000, 64000, 88200, 96000, 128000, 176400, 192000};

// USB 音频描述符字段偏移、长度及控制位编码。
constexpr auto LE_SECOND_BYTE_SHIFT = 8;

constexpr auto LE_THIRD_BYTE_SHIFT = 16;

constexpr auto LE_FOURTH_BYTE_SHIFT = 24;

constexpr auto DEVICE_ADDRESS_MASK = 0xFFFFFFFF;

constexpr auto USB_STRING_BUFFER_SIZE = 128;

constexpr auto UAC1_RATE_MIN_LOW_OFFSET = 8;

constexpr auto UAC1_RATE_MIN_MIDDLE_OFFSET = 9;

constexpr auto UAC1_RATE_MIN_HIGH_OFFSET = 10;

constexpr auto UAC1_RATE_MAX_LOW_OFFSET = 11;

constexpr auto UAC1_RATE_MAX_MIDDLE_OFFSET = 12;

constexpr auto UAC1_RATE_MAX_HIGH_OFFSET = 13;

constexpr auto UAC1_RATE_RES_LOW_OFFSET = 14;

constexpr auto UAC1_RATE_RES_MIDDLE_OFFSET = 15;

constexpr auto UAC1_RATE_RES_HIGH_OFFSET = 16;

constexpr auto UAC1_CONTINUOUS_FORMAT_LENGTH = 14;

constexpr auto UAC1_CONTINUOUS_WITH_RES_LENGTH = 17;

constexpr auto UAC1_FORMAT_RATE_BASE = 8U;

constexpr auto UAC1_RATE_BYTE_COUNT = 3;

constexpr auto UAC1_RATE_LAST_BYTE_OFFSET = 2;

constexpr auto DESCRIPTOR_SUBTYPE_OFFSET = 2;

constexpr auto FORMAT_KIND_OFFSET = 3;

constexpr auto UAC1_FORMAT_CHANNELS_OFFSET = 4;

constexpr auto UAC1_FORMAT_SUBSLOT_OFFSET = 5;

constexpr auto UAC1_FORMAT_BITS_OFFSET = 6;

constexpr auto UAC1_FORMAT_RATE_COUNT_OFFSET = 7;

constexpr auto UAC1_FORMAT_MIN_LENGTH = 8;

constexpr auto UAC2_FORMAT_SUBSLOT_OFFSET = 4;

constexpr auto UAC2_FORMAT_BITS_OFFSET = 5;

constexpr auto UAC2_FORMAT_MIN_LENGTH = 6;

constexpr auto UAC1_FORMAT_PCM_UNSIGNED = 2;

constexpr auto UAC2_FORMAT_PCM_UNSIGNED = 0x02;

constexpr auto UAC2_FORMAT_PCM_SIGNED = 0x01;

constexpr auto PCM_BITS_EIGHT = 8;

constexpr auto PCM_BITS_SIXTEEN = 16;

constexpr auto PCM_SUBSLOT_TWO_BYTES = 2;

constexpr auto PCM_BITS_TWENTY_FOUR = 24;

constexpr auto PCM_SUBSLOT_THREE_BYTES = 3;

constexpr auto PCM_SUBSLOT_FOUR_BYTES = 4;

constexpr auto PCM_BITS_THIRTY_TWO = 32;

constexpr auto USB_FULL_SPEED_FRAME_US = 1000;

constexpr auto USB_HIGH_SPEED_MICROFRAME_US = 125U;

constexpr auto USB_INTERVAL_MAX_EXPONENT = 15;

constexpr auto USB_DESCRIPTOR_HEADER_LENGTH = 2;

constexpr auto USB_CLASS_DESCRIPTOR_HEADER_LENGTH = 3;

constexpr auto DESCRIPTOR_TYPE_OFFSET = 1;

constexpr auto SS_BYTES_PER_INTERVAL_LOW_OFFSET = 4;

constexpr auto SS_BYTES_PER_INTERVAL_HIGH_OFFSET = 5;

constexpr auto USB_SS_ENDPOINT_COMPANION = 0x30;

constexpr auto USB_SS_COMPANION_MIN_LENGTH = 6;

constexpr auto USB_PACKET_PAYLOAD_MASK = 0x07FF;

constexpr auto USB_PACKET_TRANSACTIONS_SHIFT = 11;

constexpr auto USB_TWO_BIT_MASK = 0x03;

constexpr auto USB_MAX_ADDITIONAL_TRANSACTIONS = 2;

constexpr auto USB_PACKET_CAPACITY_MAX = 0xFFFF;

constexpr auto USB_FEEDBACK_FULL_SPEED_LENGTH = 3;

constexpr auto USB_FEEDBACK_HIGH_SPEED_LENGTH = 4;

constexpr auto USB_ENDPOINT_INPUT_MASK = 0x80;

constexpr auto USB_ENDPOINT_USAGE_SHIFT = 4;

constexpr auto ENDPOINT_GENERAL_ATTRIBUTES_OFFSET = 3;

constexpr auto UAC_ENDPOINT_GENERAL = 0x01;

constexpr auto UAC_ENDPOINT_CONTROL_MIN_LENGTH = 4;

constexpr auto AC_HEADER_BCD_LOW_OFFSET = 3;

constexpr auto AC_HEADER_BCD_HIGH_OFFSET = 4;

constexpr auto UAC2_INTERFACE_PROTOCOL = 0x20;

constexpr auto UAC1_INTERFACE_PROTOCOL = 0x00;

constexpr auto INVALID_DESCRIPTOR_SUBTYPE = 0xFF;

constexpr auto AC_HEADER = 0x01;

constexpr auto AC_HEADER_VERSION_MIN_LENGTH = 5;

constexpr auto UAC1_BCD_VERSION = 0x0100;

constexpr auto UAC2_BCD_VERSION = 0x0200;

constexpr auto UAC1_AC_COLLECTION_COUNT_OFFSET = 7;

constexpr auto UAC1_FEATURE_CONTROL_SIZE_OFFSET = 5;

constexpr auto UAC1_AC_HEADER_MIN_LENGTH = 8;

constexpr auto UAC2_AC_HEADER_MIN_LENGTH = 9;

constexpr auto UAC1_INPUT_TERMINAL_MIN_LENGTH = 12;

constexpr auto UAC2_INPUT_TERMINAL_MIN_LENGTH = 17;

constexpr auto UAC2_FEATURE_MIN_LENGTH = 10;

constexpr auto UAC_CLOCK_ENTITY_MIN_LENGTH = 7;

constexpr auto UAC2_FEATURE_FIXED_LENGTH = 6;

constexpr auto UAC2_FEATURE_CONTROL_BYTES = 4;

constexpr auto ENTITY_ID_OFFSET = 3;

constexpr auto TERMINAL_ASSOCIATION_OFFSET = 6;

constexpr auto UAC2_INPUT_CLOCK_OFFSET = 7;

constexpr auto OUTPUT_SOURCE_OFFSET = 7;

constexpr auto UAC2_OUTPUT_CLOCK_OFFSET = 8;

constexpr auto OUTPUT_CLOCK_MIN_LENGTH = 9;

constexpr auto UAC2_FEATURE_CONTROL_LOW_OFFSET = 5;

constexpr auto UAC2_FEATURE_CONTROL_SECOND_OFFSET = 6;

constexpr auto UAC2_FEATURE_CONTROL_THIRD_OFFSET = 7;

constexpr auto UAC2_FEATURE_CONTROL_HIGH_OFFSET = 8;

constexpr auto UAC_CONTROL_ACCESS_MASK = 0x03;

constexpr auto UAC_VOLUME_ACCESS_SHIFT = 2;

constexpr auto UAC_CONTROL_READ_WRITE = 3;

constexpr auto UAC1_FEATURE_FIXED_LENGTH = 7;

constexpr auto UAC1_FEATURE_CONTROL_BASE = 6;

constexpr auto BITS_PER_BYTE = 8;

constexpr auto UAC1_MUTE_CONTROL_MASK = 0x01;

constexpr auto UAC1_VOLUME_CONTROL_MASK = 0x02;

constexpr auto FEATURE_SOURCE_OFFSET = 4;

constexpr auto AC_MIXER_UNIT = 0x04;

constexpr auto AC_SELECTOR_UNIT = 0x05;

constexpr auto AC_SIMPLE_UNIT_PINS_OFFSET = 4;

constexpr auto AC_COMPLEX_UNIT_PINS_OFFSET = 6;

constexpr auto AC_EFFECT_OR_PROCESSING_UNIT = 0x07;

constexpr auto UAC2_MIXER_TAIL_LENGTH = 9;

constexpr auto UAC2_SELECTOR_TAIL_LENGTH = 2;

constexpr auto UAC2_EFFECT_TAIL_LENGTH = 5;

constexpr auto AC_PROCESSING_OR_EXTENSION_UNIT = 0x08;

constexpr auto UAC2_EXTENSION_TAIL_LENGTH = 8;

constexpr auto UAC1_PROCESSING_TAIL_LENGTH = 7;

constexpr auto CLOCK_SOURCE_CONTROLS_OFFSET = 5;

constexpr auto CLOCK_SOURCE_ASSOCIATION_OFFSET = 6;

constexpr auto CLOCK_SOURCE_STRING_OFFSET = 7;

constexpr auto CLOCK_SELECTOR_PIN_COUNT_OFFSET = 4;

constexpr auto CLOCK_SELECTOR_INPUTS_OFFSET = 5;

constexpr auto CLOCK_SELECTOR_STRING_BASE_OFFSET = 6;

constexpr auto CLOCK_SELECTOR_FIXED_PREFIX = 5;

constexpr auto CLOCK_SELECTOR_FIXED_SUFFIX = 2;

constexpr auto CLOCK_MULTIPLIER_SOURCE_OFFSET = 4;

constexpr auto CLOCK_MULTIPLIER_STRING_OFFSET = 6;

constexpr auto AC_UAC2_EXTENSION_UNIT = 0x09;

constexpr auto AC_TERMINAL_PARSE_PREFIX = 8;

constexpr auto AC_FEATURE_PARSE_PREFIX = 6;

constexpr auto AC_CLOCK_SELECTOR_PARSE_PREFIX = 5;

constexpr auto AC_CLOCK_MULTIPLIER_PARSE_PREFIX = 7;

constexpr auto LE_THIRD_BYTE_OFFSET = 2;

constexpr auto LE_FOURTH_BYTE_OFFSET = 3;

constexpr auto UAC_RANGE_MAX_OFFSET = 4;

constexpr auto UAC_RANGE_MAX_SECOND_OFFSET = 5;

constexpr auto UAC_RANGE_MAX_THIRD_OFFSET = 6;

constexpr auto UAC_RANGE_MAX_FOURTH_OFFSET = 7;

constexpr auto UAC_RANGE_RES_OFFSET = 8;

constexpr auto UAC_RANGE_RES_SECOND_OFFSET = 9;

constexpr auto UAC_RANGE_RES_THIRD_OFFSET = 10;

constexpr auto UAC_RANGE_RES_FOURTH_OFFSET = 11;

constexpr auto UAC_RANGE_COUNT_BYTES = 2;

constexpr auto UAC_RANGE_SUBRANGE_BYTES = 12;

constexpr auto AS_GENERAL_TERMINAL_OFFSET = 3;

constexpr auto AS_TERMINAL_LINK_MIN_LENGTH = 4;

constexpr auto AS_GENERAL_FORMAT_KIND_OFFSET = 5;

constexpr auto UAC2_AS_FORMATS_LOW_OFFSET = 6;

constexpr auto UAC2_AS_FORMATS_SECOND_OFFSET = 7;

constexpr auto UAC2_AS_FORMATS_THIRD_OFFSET = 8;

constexpr auto UAC2_AS_FORMATS_HIGH_OFFSET = 9;

constexpr auto UAC2_AS_CHANNELS_OFFSET = 10;

constexpr auto UAC2_AS_GENERAL_MIN_LENGTH = 16;

constexpr auto UAC1_AS_GENERAL_MIN_LENGTH = 7;

constexpr auto USB_SYNC_ADAPTIVE_ENCODING = 2;

constexpr auto USB_ENDPOINT_SYNC_SHIFT = 2;

constexpr auto USB_SYNC_SYNCHRONOUS_ENCODING = 3;

constexpr auto MICROSECONDS_PER_SECOND = 1000000;

constexpr auto AUDIO_MAX_CHANNELS = 8;

constexpr auto AUDIO_CAPS_MAX_COUNT = 32;

constexpr auto MILLISECONDS_PER_SECOND = 1000;

constexpr auto UAC1_OUTPUT_TERMINAL_MIN_LENGTH = 9;

constexpr auto UAC2_OUTPUT_TERMINAL_MIN_LENGTH = 12;

constexpr auto UAC1_FEATURE_MIN_LENGTH = 8;

constexpr auto UAC1_MIXER_TAIL_LENGTH = 6;

constexpr auto AC_EFFECT_SOURCE_OFFSET = 6;

constexpr auto UAC1_AS_FORMAT_TAG_LOW_OFFSET = 5;

constexpr auto UAC1_AS_FORMAT_TAG_HIGH_OFFSET = 6;

class CallbackActiveGuard {
  public:
    CallbackActiveGuard(AudioDeviceContext* ctx, std::atomic<int>& counter) : ctx_(ctx), counter_(counter)
    {
        counter_.fetch_add(1);
    }

    ~CallbackActiveGuard()
    {
        std::lock_guard<std::mutex> lock(ctx_->streamStopMutex);
        int remaining = counter_.fetch_sub(1);
        if (remaining <= 1) {
            ctx_->streamStopCv.notify_all();
        }
    }

  private:
    AudioDeviceContext* ctx_;
    std::atomic<int>& counter_;
};

class StreamThreadDoneGuard {
  public:
    StreamThreadDoneGuard(AudioDeviceContext* ctx, bool isPlay) : ctx_(ctx), isPlay_(isPlay)
    {
    }

    ~StreamThreadDoneGuard()
    {
        std::lock_guard<std::mutex> lock(ctx_->streamStopMutex);
        (isPlay_ ? ctx_->playbackThreadDone : ctx_->captureThreadDone) = true;
        ctx_->streamStopCv.notify_all();
    }

  private:
    AudioDeviceContext* ctx_;
    bool isPlay_;
};

struct AsFormatDesc {
    bool valid = false;
    bool rawMultipleRates = false;
    uint8_t channels = 0;
    uint8_t subslotSize = 0;
    uint8_t bitResolution = 0;
    uint8_t sampleFreqType = 0;
    std::vector<uint32_t> rates;
};

struct AsParseState {
    AsFormatDesc format;
    uint8_t terminalLink = 0;
    uint32_t bmFormats = 0;
    uint16_t formatTag = 0;
    bool hasFormatTag = false;
    bool hasAsGeneral = false;
    bool sawFormat = false;
};

struct AsEndpointState {
    uint8_t endpoint = 0;
    bool isInput = false;
    IsoSyncType syncType = IsoSyncType::SYNC_TYPE_NONE;
    uint32_t serviceIntervalUs = 0;
    uint8_t feedbackEndpoint = 0;
    uint32_t feedbackIntervalUs = 0;
    uint16_t capacity = 0;
    uint32_t framesPerSecond = 0;
    uint8_t clockId = 0;
    uint8_t clockAcInterface = 0;
    uint8_t feedbackLength = 0;
};

constexpr uint8_t AUDIO_ENDPOINT_TRANSFER_MASK = 0x03;

constexpr uint8_t AUDIO_ENDPOINT_USAGE_SHIFT = 4;

constexpr uint8_t AUDIO_ENDPOINT_USAGE_MASK = 0x03;

constexpr uint8_t AUDIO_ENDPOINT_FEEDBACK_USAGE = 1;

constexpr uint8_t AUDIO_ENDPOINT_INPUT_MASK = 0x80;

constexpr uint8_t AUDIO_CONTROL_BYTE_SHIFT = 8;

constexpr uint8_t AUDIO_VOLUME_WORD_BYTES = 2;

constexpr size_t AUDIO_VOLUME_RANGE_HEADER_BYTES = 2;

constexpr size_t AUDIO_VOLUME_SUBRANGE_BYTES = 6;

constexpr uint8_t AUDIO_CONTROL_ACCESS_MASK = 0x03;

constexpr uint8_t AUDIO_CONTROL_READ_WRITE = 3;

constexpr uint8_t AUDIO_MAX_PARAM_CHANNELS = 8;

// 播放数据链路。

constexpr uint32_t PCM_DIGEST_PRIME = 16777619;

constexpr uint32_t PCM_DIGEST_OFFSET = 2166136261U;

constexpr size_t PCM_DIGEST_PREFIX_BYTES = 64;

constexpr size_t PCM_HEX_PREFIX_BYTES = 16;

constexpr size_t PCM_HEX_BYTE_COLUMNS = 3;

constexpr size_t PCM_TRACE_SAMPLE_COUNT = 4;

constexpr size_t PCM_TRACE_THIRD_SAMPLE = 2;

constexpr size_t PCM_TRACE_FOURTH_SAMPLE = 3;

constexpr size_t PCM_HEX_SEPARATOR_COLUMN = 2;

constexpr uint64_t PCM_TRACE_BLOCK_LIMIT = 3;

constexpr uint32_t PCM_BITS_PER_BYTE = 8;

constexpr uint32_t PCM_NIBBLE_BITS = 4;

constexpr uint32_t PCM_NIBBLE_MASK = 0x0F;

constexpr int64_t PCM_UNSIGNED_MIDPOINT = 128;

constexpr uint32_t PCM_PACKED_SAMPLE_BITS = 24;

constexpr int64_t PLAY_DIAGNOSTIC_INTERVAL_MS = 1000;

constexpr uint32_t STREAM_MICROSECONDS_PER_SECOND = 1000000;

constexpr uint32_t FEEDBACK_FRACTION_BITS = 16;

constexpr uint32_t FEEDBACK_FRACTION_MASK = 0xFFFF;

constexpr uint32_t FEEDBACK_HIGH_SPEED_BYTES = 4;

constexpr uint32_t FEEDBACK_FULL_SPEED_BYTES = 3;

constexpr uint32_t FEEDBACK_HIGH_SPEED_INTERVALS = 8000;

constexpr uint32_t FEEDBACK_FULL_SPEED_Q16_SCALE = 4000;

constexpr uint32_t FEEDBACK_FULL_SPEED_SIGN_MASK = 0x800000;

constexpr uint32_t FEEDBACK_FULL_SPEED_SIGN_EXTENSION = 0xFF000000;

constexpr uint8_t STREAM_DIRECTION_PLAYBACK = 0;

constexpr uint8_t STREAM_DIRECTION_CAPTURE = 1;

constexpr long AUDIO_EVENT_POLL_US = 100000;

// 按统一算法计算各 IPC 与数据边界的 PCM 前缀摘要，用于核对数据传递。
struct AudioPcmPrefix {
    uint32_t digest = 0;
    uint32_t nonzero = 0;
    char hex[PCM_HEX_PREFIX_BYTES * PCM_HEX_BYTE_COLUMNS + 1] = {0};
};

uint32_t GetBusNum(uint64_t deviceId);

uint32_t GetDevAddr(uint64_t deviceId);

void TrackTerminate(AudioDeviceContext* ctx, bool isPlay);

bool IsSupportedRate(uint32_t rate);

uint32_t AlignFrameBytes(uint32_t value, uint32_t frameSize);

std::string ReadStringDescriptor(libusb_device_handle* handle, uint8_t index);

bool ParseUac1Rates(const uint8_t* extra, uint8_t bLength, AsFormatDesc& desc);

void ParseUac1FormatDescriptor(const uint8_t* extra, uint8_t bLength, AsFormatDesc& desc);

void ParseUac2FormatDescriptor(const uint8_t* extra, uint8_t bLength, AsFormatDesc& desc);

bool MapPcm8Format(UacVersion version, uint32_t bmFormats, uint16_t formatTag, AudioPcmFormat& format);

bool MapPcmFormat(UacVersion version, uint8_t bitResolution, uint8_t subslotSize, uint32_t bmFormats,
                  uint16_t formatTag, AudioPcmFormat& format);

uint32_t GetServiceIntervalUs(libusb_device_handle* handle, const libusb_endpoint_descriptor* ep);

bool ReadExtraDescriptor(const uint8_t* data, int length, int offset, uint8_t& bLength);

uint16_t GetSsBytesPerInterval(const libusb_endpoint_descriptor* ep);

uint16_t GetEndpointCapacity(libusb_device_handle* handle, const libusb_endpoint_descriptor* ep);

LibusbSpeed GetDeviceSpeed(libusb_device_handle* handle);

uint8_t GetFeedbackLength(AudioDeviceContext* ctx);

bool IsFeedbackEndpoint(const libusb_endpoint_descriptor* ep);

uint8_t FindFeedbackEndpoint(const libusb_interface_descriptor* desc, const libusb_endpoint_descriptor* dataEp);

const libusb_endpoint_descriptor* FindEndpointByAddress(const libusb_interface_descriptor* desc, uint8_t address);

bool HasUac1SamplingFreqControl(const libusb_endpoint_descriptor* ep);

void DiscoverAcInterface(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc);

bool ValidateAcEntity(const uint8_t* extra, uint8_t bLength, uint8_t subType, bool uac2);

bool ParseAcInputTerminal(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, const uint8_t* extra,
                          uint8_t bLength, uint8_t subType, bool uac2);

bool ParseAcOutputTerminal(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, const uint8_t* extra,
                           uint8_t bLength, uint8_t subType, bool uac2);

void ParseUac2FeatureChannels(const uint8_t* extra, uint8_t bLength, FeatureUnitInfo& fu);

void ParseUac1FeatureChannels(const uint8_t* extra, uint8_t bLength, FeatureUnitInfo& fu);

bool ParseAcFeatureUnit(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, const uint8_t* extra,
                        uint8_t bLength, uint8_t subType, bool uac2);

bool ParseAcSignalUnit(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, const uint8_t* extra,
                       uint8_t bLength, uint8_t subType, bool uac2);

bool ParseAcClockSource(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, const uint8_t* extra,
                        uint8_t bLength, uint8_t subType, bool uac2);

bool ParseAcClockSelector(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, const uint8_t* extra,
                          uint8_t bLength, uint8_t subType, bool uac2);

bool ParseAcClockMultiplier(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, const uint8_t* extra,
                            uint8_t bLength, uint8_t subType, bool uac2);

bool IsAcSignalUnit(uint8_t subType, bool uac2);

bool ParseAcEntity(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, const uint8_t* extra,
                   uint8_t bLength, uint8_t subType, bool uac2);

void ParseAcInterfaceEntities(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc);

void ParseAcEntities(AudioDeviceContext* ctx, const libusb_config_descriptor* config);

const ClockSourceInfo* FindClockSource(AudioDeviceContext* ctx, uint8_t clockId);

ClockSelectorInfo* FindClockSelector(AudioDeviceContext* ctx, uint8_t unitId);

const ClockMultiplierInfo* FindClockMultiplier(AudioDeviceContext* ctx, uint8_t unitId);

bool GetClockSelectorCurrentInput(AudioDeviceContext* ctx, ClockSelectorInfo& selector, uint8_t& inputPin);

bool ClockEntityContainsSource(AudioDeviceContext* ctx, uint8_t entity, uint8_t sourceId, uint32_t depth);

uint8_t ResolveClockEntity(AudioDeviceContext* ctx, uint8_t entity, uint8_t preferredClockId, uint32_t depth,
                           uint8_t& acInterfaceNumber);

uint8_t GetTerminalClockEntity(AudioDeviceContext* ctx, uint8_t terminalLink);

uint8_t ResolveClockForTerminal(AudioDeviceContext* ctx, uint8_t terminalLink, uint8_t preferredClockId,
                                uint8_t& acInterfaceNumber);

void AddUac2RateRange(const std::vector<uint8_t>& data, size_t offset, std::vector<uint32_t>& rates);

int32_t QueryUac2ClockRates(AudioDeviceContext* ctx, uint8_t clockId, uint8_t acInterfaceNumber,
                            std::vector<uint32_t>& rates);

uint8_t GetTerminalLinkFromAs(const libusb_interface_descriptor* desc);

bool ParseAsFormat(AudioDeviceContext* ctx, const uint8_t* extra, uint8_t bLength, AsParseState& state,
                   bool& malformed);

bool ParseAsDescriptors(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, AsParseState& state,
                        bool& malformed);

void ParseAsEndpointFormats(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, AsParseState& state,
                            bool& malformed);

bool BuildAsRateConfig(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc,
                       const libusb_endpoint_descriptor* ep, const AsParseState& state,
                       const AsEndpointState& endpointState, AudioPcmFormat pcmFormat, uint32_t rate, uint32_t required,
                       size_t rateCount, AltsettingConfig& cfg);

void AddAsRates(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, const libusb_endpoint_descriptor* ep,
                const AsParseState& state, const AsEndpointState& endpointState, AudioPcmFormat pcmFormat,
                uint32_t frameBytes, const std::vector<uint32_t>& rates);

bool PrepareAsEndpoint(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc,
                       const libusb_endpoint_descriptor* ep, AsEndpointState& endpointState);

bool ParseAsEndpoint(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc,
                     const libusb_endpoint_descriptor* ep, const AsParseState& state, AudioPcmFormat pcmFormat,
                     uint32_t frameBytes, int32_t& queryError);

bool ValidateAsFormat(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, AsParseState& state,
                      bool& malformed);

bool ParseAsInterface(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, bool& malformed,
                      int32_t& queryError);

void BuildCleanCapsTable(AudioDeviceContext* ctx);

size_t CalcRingBufferSize(uint32_t sampleRate, uint8_t channels, AudioPcmFormat format);

void RequestStreamStop(AudioDeviceContext& ctx, bool isPlay);

void SetPlayPending(AudioDeviceContext* ctx, size_t pending);

void ResetPlayPendingFromBuffer(AudioDeviceContext* ctx);

size_t CompletePlayPending(AudioDeviceContext* ctx, size_t business);

void ResetFeedbackRate(AudioDeviceContext* ctx);

void MarkStreamError(AudioDeviceContext* ctx, bool isPlay, int32_t error);

bool StopFeedback(AudioDeviceContext* ctx, const std::chrono::steady_clock::time_point& deadline);

void ReleaseClaimedInterfacesAndClose(AudioDeviceContext* ctx);

void CleanupFailedOpen(AudioDeviceContext* ctx);

bool ContainsInterface(const std::vector<int>& interfaces, int interfaceIndex);

// 记录数据端点与终端连接，并保留首个发现的流资源。
void DiscoverAudioEndpoint(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc,
                           const libusb_endpoint_descriptor* ep);

void DiscoverAudioPaths(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc);

int32_t ParseAudioAltsettings(AudioDeviceContext* ctx, const libusb_config_descriptor* config, bool discoverPaths);

void DiscoverCapabilityTerminals(AudioDeviceContext* ctx);

int32_t ClaimInitialAudioInterface(AudioDeviceContext* ctx, uint8_t interfaceIndex);

// 认领音频接口，并按原顺序将接口切换到空闲备用设置。
void PrepareAudioInterfaces(AudioDeviceContext* ctx);

// 设备功能单元与时钟控制。

void AppendReachableFeatures(AudioDeviceContext* ctx, uint8_t direction, uint8_t current,
                             std::vector<FeatureUnitInfo*>& result, std::vector<uint8_t>& pending);

void AppendReachableAudioUnits(AudioDeviceContext* ctx, uint8_t direction, uint8_t current,
                               std::vector<uint8_t>& pending);

std::vector<FeatureUnitInfo*> ReachableFeatureUnits(AudioDeviceContext* ctx, uint8_t direction, uint8_t terminalLink);

// 从所选方向的真实终端连接定位唯一功能单元，并检查控制声道是否存在。
int32_t FindControlTarget(AudioDeviceContext* ctx, uint8_t direction, uint8_t channel, FeatureUnitInfo*& unit);

size_t FindClockSelectorInput(AudioDeviceContext* ctx, ClockSelectorInfo* selector, uint8_t clockId);

bool HasAssociatedClockSource(AudioDeviceContext* ctx, uint8_t terminalLink, uint8_t clockId);

uint32_t UpdatePcmDigest(uint32_t state, const uint8_t* data, size_t length);

AudioPcmPrefix GetPcmPrefix(const uint8_t* data, size_t length);

// 读取从 Open 起累计的播放诊断计数，输出传输和供数状态。
void LogPlaybackDiagnostics(AudioDeviceContext* ctx, const char* phase, bool force = false);

void ReadPlaybackTraceSamples(AudioDeviceContext* ctx, const uint8_t* data, size_t length,
                              int64_t (&samples)[PCM_TRACE_SAMPLE_COUNT]);

void TracePlaybackBytes(AudioDeviceContext* ctx, const char* phase, const uint8_t* data, size_t length,
                        uint64_t sequence);

void LogPlaybackDigests(AudioDeviceContext* ctx, const char* phase);

void RecordPlaybackCallbackGap(AudioDeviceContext* ctx);

int FindPlaybackTransferIndex(const AudioDeviceContext* ctx, const libusb_transfer* transfer);

void RecordPlaybackCompletion(AudioDeviceContext* ctx, const libusb_transfer* transfer);

size_t TakePlayPendingPcm(AudioDeviceContext* ctx, uint8_t* buffer, size_t maxBytes);

void RequeuePlayPcm(AudioDeviceContext* ctx, const uint8_t* buffer, size_t bytes);

void ClearPlayTransferBusiness(AudioDeviceContext* ctx, int index);

// 仅在整笔传输从未成功提交时调用，以保留未发出的业务数据。
void RequeuePlayTransfer(AudioDeviceContext* ctx, int index);

uint32_t PlayPacketFramesFromFeedback(AudioDeviceContext* ctx);

void PreparePlayPacket(AudioDeviceContext* ctx, uint8_t* buffer, uint32_t bufferSize, uint32_t& sendLen,
                       size_t& businessBytes);

void WakeCaptureDelivery(AudioDeviceContext* ctx);

void WriteCaptureFrames(AudioDeviceContext* ctx, const uint8_t* data, uint32_t dataLen);

void HandlePlaybackCompletion(AudioDeviceContext* ctx, struct libusb_transfer* transfer);

uint32_t ReadFeedbackWord(const uint8_t* data, uint32_t bytes);

uint64_t ParseFeedback(const AudioDeviceContext* ctx, const uint8_t* data, uint32_t length);

// 在交付锁内等待启动、排空及数据条件。

// 在交付锁内取出一个完整帧批次并确定后续交付动作。


// 停止时将尚未交付的批次放回待取队列。
} // 结束适配层内部工具命名空间。


} // 结束 Audio DDK 命名空间。
#endif
