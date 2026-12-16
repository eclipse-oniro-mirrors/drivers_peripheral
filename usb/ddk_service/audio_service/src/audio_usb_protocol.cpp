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

#include "audio_linux_adapter.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstring>
#include <iterator>
#include <hdf_base.h>
#include <hdf_log.h>
#include <libusb.h>
#include <memory>
#include <mutex>
#include <new>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "audio_ddk_err_code.h"
#include "usbd_wrapper.h"

#define HDF_LOG_TAG audio_linux_adapter

#include "audio_linux_adapter_internal.h"

namespace OHOS::HDI::Usb::AudioDdk::V1_0 {
using namespace AudioAdapterInternal;

// 解析 UAC 描述符、音频能力和时钟拓扑。
namespace AudioAdapterInternal {
uint32_t GetBusNum(uint64_t deviceId)
{
    return static_cast<uint32_t>(deviceId >> DEVICE_ID_BUS_SHIFT);
}
}

namespace AudioAdapterInternal {
uint32_t GetDevAddr(uint64_t deviceId)
{
    return static_cast<uint32_t>(deviceId & DEVICE_ADDRESS_MASK);
}
}

namespace AudioAdapterInternal {
void TrackTerminate(AudioDeviceContext* ctx, bool isPlay)
{
    std::lock_guard<std::mutex> lock(ctx->streamStopMutex);
    int remaining = (isPlay ? ctx->playInflight : ctx->captureInflight).fetch_sub(1);
    if (remaining <= 1) {
        ctx->streamStopCv.notify_all();
    }
}
}

namespace AudioAdapterInternal {
bool IsSupportedRate(uint32_t rate)
{
    return std::find(std::begin(UAC_CANDIDATE_RATES), std::end(UAC_CANDIDATE_RATES), rate) !=
           std::end(UAC_CANDIDATE_RATES);
}
}

namespace AudioAdapterInternal {
uint32_t AlignFrameBytes(uint32_t value, uint32_t frameSize)
{
    return frameSize == 0 ? 0 : (value / frameSize) * frameSize;
}
}

namespace AudioAdapterInternal {
std::string ReadStringDescriptor(libusb_device_handle* handle, uint8_t index)
{
    if (handle == nullptr || index == 0) {
        return std::string();
    }
    char name[USB_STRING_BUFFER_SIZE] = {0};
    int ret =
        libusb_get_string_descriptor_ascii(handle, index, reinterpret_cast<unsigned char*>(name), sizeof(name) - 1);
    if (ret <= 0) {
        return std::string();
    }
    return std::string(name);
}
}

namespace AudioAdapterInternal {
bool ParseUac1Rates(const uint8_t* extra, uint8_t bLength, AsFormatDesc& desc)
{
    if (desc.sampleFreqType == 0) {
        if (bLength < UAC1_CONTINUOUS_FORMAT_LENGTH) {
            return false;
        }
        uint32_t minRate = extra[UAC1_RATE_MIN_LOW_OFFSET] |
                           (extra[UAC1_RATE_MIN_MIDDLE_OFFSET] << LE_SECOND_BYTE_SHIFT) |
                           (extra[UAC1_RATE_MIN_HIGH_OFFSET] << LE_THIRD_BYTE_SHIFT);
        uint32_t maxRate = extra[UAC1_RATE_MAX_LOW_OFFSET] |
                           (extra[UAC1_RATE_MAX_MIDDLE_OFFSET] << LE_SECOND_BYTE_SHIFT) |
                           (extra[UAC1_RATE_MAX_HIGH_OFFSET] << LE_THIRD_BYTE_SHIFT);
        desc.rawMultipleRates = maxRate > minRate;
        uint32_t res =
            (bLength >= UAC1_CONTINUOUS_WITH_RES_LENGTH)
                ? (extra[UAC1_RATE_RES_LOW_OFFSET] | (extra[UAC1_RATE_RES_MIDDLE_OFFSET] << LE_SECOND_BYTE_SHIFT) |
                   (extra[UAC1_RATE_RES_HIGH_OFFSET] << LE_THIRD_BYTE_SHIFT))
                : 1;
        if (res == 0) {
            res = 1;
        }
        for (uint32_t rate : UAC_CANDIDATE_RATES) {
            if (rate >= minRate && rate <= maxRate && (rate - minRate) % res == 0) {
                desc.rates.push_back(rate);
            }
        }
    } else {
        desc.rawMultipleRates = desc.sampleFreqType > 1;
        if (bLength < UAC1_FORMAT_RATE_BASE + static_cast<size_t>(desc.sampleFreqType) * UAC1_RATE_BYTE_COUNT) {
            return false;
        }
        int offset = UAC1_FORMAT_RATE_BASE;
        for (uint8_t i = 0; i < desc.sampleFreqType && offset + UAC1_RATE_LAST_BYTE_OFFSET < bLength; i++) {
            uint32_t rate = extra[offset] | (extra[offset + 1] << LE_SECOND_BYTE_SHIFT) |
                            (extra[offset + UAC1_RATE_LAST_BYTE_OFFSET] << LE_THIRD_BYTE_SHIFT);
            if (IsSupportedRate(rate)) {
                desc.rates.push_back(rate);
            }
            offset += UAC1_RATE_BYTE_COUNT;
        }
    }
    return true;
}
}

namespace AudioAdapterInternal {
void ParseUac1FormatDescriptor(const uint8_t* extra, uint8_t bLength, AsFormatDesc& desc)
{
    if (bLength < UAC1_FORMAT_MIN_LENGTH || extra[DESCRIPTOR_SUBTYPE_OFFSET] != FORMAT_TYPE ||
        extra[FORMAT_KIND_OFFSET] != 1) {
        return;
    }
    desc.channels = extra[UAC1_FORMAT_CHANNELS_OFFSET];
    desc.subslotSize = extra[UAC1_FORMAT_SUBSLOT_OFFSET];
    desc.bitResolution = extra[UAC1_FORMAT_BITS_OFFSET];
    desc.sampleFreqType = extra[UAC1_FORMAT_RATE_COUNT_OFFSET];
    desc.rates.clear();
    if (!ParseUac1Rates(extra, bLength, desc)) {
        return;
    }
    desc.valid = desc.channels > 0 && desc.subslotSize > 0 && desc.bitResolution > 0 && !desc.rates.empty();
}
}

namespace AudioAdapterInternal {
void ParseUac2FormatDescriptor(const uint8_t* extra, uint8_t bLength, AsFormatDesc& desc)
{
    if (bLength < UAC2_FORMAT_MIN_LENGTH || extra[DESCRIPTOR_SUBTYPE_OFFSET] != FORMAT_TYPE ||
        extra[FORMAT_KIND_OFFSET] != 1) {
        return;
    }
    desc.subslotSize = extra[UAC2_FORMAT_SUBSLOT_OFFSET];
    desc.bitResolution = extra[UAC2_FORMAT_BITS_OFFSET];
    desc.valid = desc.subslotSize > 0 && desc.bitResolution > 0;
}
}

namespace AudioAdapterInternal {
bool MapPcm8Format(UacVersion version, uint32_t bmFormats, uint16_t formatTag, AudioPcmFormat& format)
{
    if (version == UacVersion::UAC_1_0) {
        if (formatTag == 1) {
            format = AUDIO_PCM_S8;
            return true;
        }
        if (formatTag == UAC1_FORMAT_PCM_UNSIGNED) {
            format = AUDIO_PCM_U8;
            return true;
        }
        return false;
    }
    if ((bmFormats & UAC2_FORMAT_PCM_UNSIGNED) != 0) {
        format = AUDIO_PCM_U8;
        return true;
    }
    if ((bmFormats & UAC2_FORMAT_PCM_SIGNED) != 0) {
        format = AUDIO_PCM_S8;
        return true;
    }
    return false;
}
}

namespace AudioAdapterInternal {
bool MapPcmFormat(UacVersion version, uint8_t bitResolution, uint8_t subslotSize, uint32_t bmFormats,
                  uint16_t formatTag, AudioPcmFormat& format)
{
    if (bitResolution == PCM_BITS_EIGHT && subslotSize == 1) {
        return MapPcm8Format(version, bmFormats, formatTag, format);
    }
    if (version == UacVersion::UAC_1_0 ? formatTag != 1 : (bmFormats & UAC2_FORMAT_PCM_SIGNED) == 0) {
        return false;
    }
    if (bitResolution == PCM_BITS_SIXTEEN && subslotSize == PCM_SUBSLOT_TWO_BYTES) {
        format = AUDIO_PCM_16;
        return true;
    }
    if (bitResolution == PCM_BITS_TWENTY_FOUR && subslotSize == PCM_SUBSLOT_THREE_BYTES) {
        format = AUDIO_PCM_24_PACKED;
        return true;
    }
    if (bitResolution == PCM_BITS_TWENTY_FOUR && subslotSize == PCM_SUBSLOT_FOUR_BYTES) {
        format = AUDIO_PCM_24_IN32;
        return true;
    }
    if (bitResolution == PCM_BITS_THIRTY_TWO && subslotSize == PCM_SUBSLOT_FOUR_BYTES) {
        format = AUDIO_PCM_32;
        return true;
    }
    return false;
}
}

namespace AudioAdapterInternal {
uint32_t GetServiceIntervalUs(libusb_device_handle* handle, const libusb_endpoint_descriptor* ep)
{
    libusb_device* device = libusb_get_device(handle);
    if (device == nullptr) {
        return USB_FULL_SPEED_FRAME_US;
    }
    LibusbSpeed speed = static_cast<LibusbSpeed>(libusb_get_device_speed(device));
    uint8_t interval = ep->bInterval;
    if (interval == 0) {
        interval = 1;
    }
    if (speed == LIBUSB_SPEED_HIGH || speed == LIBUSB_SPEED_SUPER || speed == LIBUSB_SPEED_SUPER_PLUS) {
        const uint8_t exponent = std::min<uint8_t>(interval - 1, USB_INTERVAL_MAX_EXPONENT);
        const uint32_t microframes = 1U << exponent;
        return USB_HIGH_SPEED_MICROFRAME_US * microframes;
    }
    return USB_FULL_SPEED_FRAME_US * interval;
}
}

namespace AudioAdapterInternal {
bool ReadExtraDescriptor(const uint8_t* data, int length, int offset, uint8_t& bLength)
{
    if (data == nullptr || offset < 0 || length - offset < USB_DESCRIPTOR_HEADER_LENGTH) {
        return false;
    }
    bLength = data[offset];
    if (bLength < USB_DESCRIPTOR_HEADER_LENGTH || bLength > length - offset) {
        return false;
    }
    uint8_t type = data[offset + 1];
    return (type != CS_INTERFACE && type != CS_ENDPOINT) || bLength >= USB_CLASS_DESCRIPTOR_HEADER_LENGTH;
}
}

namespace AudioAdapterInternal {
uint16_t GetSsBytesPerInterval(const libusb_endpoint_descriptor* ep)
{
    if (ep == nullptr) {
        return 0;
    }
    for (int extraIdx = 0; extraIdx < ep->extra_length;) {
        const uint8_t* extra = ep->extra + extraIdx;
        uint8_t bLength = 0;
        if (!ReadExtraDescriptor(ep->extra, ep->extra_length, extraIdx, bLength)) {
            break;
        }
        if (extra[DESCRIPTOR_TYPE_OFFSET] == USB_SS_ENDPOINT_COMPANION && bLength >= USB_SS_COMPANION_MIN_LENGTH) {
            return static_cast<uint16_t>(extra[SS_BYTES_PER_INTERVAL_LOW_OFFSET] |
                                         (extra[SS_BYTES_PER_INTERVAL_HIGH_OFFSET] << LE_SECOND_BYTE_SHIFT));
        }
        extraIdx += bLength;
    }
    return 0;
}
}

namespace AudioAdapterInternal {
uint16_t GetEndpointCapacity(libusb_device_handle* handle, const libusb_endpoint_descriptor* ep)
{
    uint32_t bytes = ep->wMaxPacketSize & USB_PACKET_PAYLOAD_MASK;
    uint32_t transactions = (ep->wMaxPacketSize >> USB_PACKET_TRANSACTIONS_SHIFT) & USB_TWO_BIT_MASK;
    if (transactions > USB_MAX_ADDITIONAL_TRANSACTIONS) {
        transactions = USB_MAX_ADDITIONAL_TRANSACTIONS; // 编码 0、1、2 分别表示 1、2、3 次事务；编码 3 为保留值。
    }
    libusb_device* device = libusb_get_device(handle);
    LibusbSpeed speed =
        device == nullptr ? LIBUSB_SPEED_UNKNOWN : static_cast<LibusbSpeed>(libusb_get_device_speed(device));
    if (speed == LIBUSB_SPEED_SUPER || speed == LIBUSB_SPEED_SUPER_PLUS) {
        uint16_t ssBytes = GetSsBytesPerInterval(ep);
        if (ssBytes != 0) {
            return ssBytes;
        }
    }
    if (speed == LIBUSB_SPEED_HIGH || speed == LIBUSB_SPEED_SUPER || speed == LIBUSB_SPEED_SUPER_PLUS) {
        bytes *= (transactions + 1);
    }
    return static_cast<uint16_t>(std::min<uint32_t>(bytes, USB_PACKET_CAPACITY_MAX));
}
}

namespace AudioAdapterInternal {
LibusbSpeed GetDeviceSpeed(libusb_device_handle* handle)
{
    libusb_device* device = handle == nullptr ? nullptr : libusb_get_device(handle);
    return device == nullptr ? LIBUSB_SPEED_UNKNOWN : static_cast<LibusbSpeed>(libusb_get_device_speed(device));
}
}

namespace AudioAdapterInternal {
uint8_t GetFeedbackLength(AudioDeviceContext* ctx)
{
    if (ctx->uacVersion != UacVersion::UAC_2_0) {
        return USB_FEEDBACK_FULL_SPEED_LENGTH;
    }
    LibusbSpeed speed = GetDeviceSpeed(ctx->handle);
    return (speed == LIBUSB_SPEED_HIGH || speed == LIBUSB_SPEED_SUPER || speed == LIBUSB_SPEED_SUPER_PLUS)
               ? USB_FEEDBACK_HIGH_SPEED_LENGTH
               : USB_FEEDBACK_FULL_SPEED_LENGTH;
}
}

namespace AudioAdapterInternal {
bool IsFeedbackEndpoint(const libusb_endpoint_descriptor* ep)
{
    return ep != nullptr && (ep->bEndpointAddress & USB_ENDPOINT_INPUT_MASK) != 0 &&
           (ep->bmAttributes & USB_TWO_BIT_MASK) == LIBUSB_TRANSFER_TYPE_ISOCHRONOUS &&
           ((ep->bmAttributes >> USB_ENDPOINT_USAGE_SHIFT) & USB_TWO_BIT_MASK) == 1 &&
           (ep->wMaxPacketSize & USB_PACKET_PAYLOAD_MASK) > 0;
}
}

namespace AudioAdapterInternal {
uint8_t FindFeedbackEndpoint(const libusb_interface_descriptor* desc, const libusb_endpoint_descriptor* dataEp)
{
    if (dataEp->bSynchAddress != 0) {
        for (int i = 0; i < desc->bNumEndpoints; i++) {
            if (desc->endpoint[i].bEndpointAddress == dataEp->bSynchAddress && IsFeedbackEndpoint(&desc->endpoint[i])) {
                return desc->endpoint[i].bEndpointAddress;
            }
        }
        return 0;
    }
    for (int i = 0; i < desc->bNumEndpoints; i++) {
        if (IsFeedbackEndpoint(&desc->endpoint[i])) {
            return desc->endpoint[i].bEndpointAddress;
        }
    }
    return 0;
}
}

namespace AudioAdapterInternal {
const libusb_endpoint_descriptor* FindEndpointByAddress(const libusb_interface_descriptor* desc, uint8_t address)
{
    if (desc == nullptr || address == 0) {
        return nullptr;
    }
    for (int i = 0; i < desc->bNumEndpoints; i++) {
        if (desc->endpoint[i].bEndpointAddress == address) {
            return &desc->endpoint[i];
        }
    }
    return nullptr;
}
}

namespace AudioAdapterInternal {
bool HasUac1SamplingFreqControl(const libusb_endpoint_descriptor* ep)
{
    if (ep == nullptr) {
        return false;
    }
    for (int extraIdx = 0; extraIdx < ep->extra_length;) {
        const uint8_t* extra = ep->extra + extraIdx;
        uint8_t bLength = 0;
        if (!ReadExtraDescriptor(ep->extra, ep->extra_length, extraIdx, bLength)) {
            break;
        }
        if (extra[DESCRIPTOR_TYPE_OFFSET] == CS_ENDPOINT && extra[DESCRIPTOR_SUBTYPE_OFFSET] == UAC_ENDPOINT_GENERAL &&
            bLength >= UAC_ENDPOINT_CONTROL_MIN_LENGTH) {
            return (extra[ENDPOINT_GENERAL_ATTRIBUTES_OFFSET] & UAC_ENDPOINT_GENERAL) != 0;
        }
        extraIdx += bLength;
    }
    return false;
}
}

namespace AudioAdapterInternal {
void DiscoverAcInterface(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc)
{
    ctx->acInterfaceNumber = desc->bInterfaceNumber;
    ctx->acInterfaceFound = true;
    if (std::find(ctx->acInterfaceNumbers.begin(), ctx->acInterfaceNumbers.end(),
                  static_cast<int>(desc->bInterfaceNumber)) == ctx->acInterfaceNumbers.end()) {
        ctx->acInterfaceNumbers.push_back(desc->bInterfaceNumber);
    }
    if (desc->bInterfaceProtocol == UAC2_INTERFACE_PROTOCOL) {
        ctx->uacVersion = UacVersion::UAC_2_0;
    } else if (desc->bInterfaceProtocol == UAC1_INTERFACE_PROTOCOL && ctx->uacVersion == UacVersion::UAC_UNKNOWN) {
        ctx->uacVersion = UacVersion::UAC_1_0;
    }
    for (int extraIdx = 0; extraIdx < desc->extra_length;) {
        const uint8_t* extra = desc->extra + extraIdx;
        uint8_t bLength = 0;
        if (!ReadExtraDescriptor(desc->extra, desc->extra_length, extraIdx, bLength)) {
            ctx->acParseError = true;
            break;
        }
        uint8_t subType = (extra[DESCRIPTOR_TYPE_OFFSET] == CS_INTERFACE) ? extra[DESCRIPTOR_SUBTYPE_OFFSET]
                                                                          : INVALID_DESCRIPTOR_SUBTYPE;
        if (extra[DESCRIPTOR_TYPE_OFFSET] == CS_INTERFACE && subType == AC_HEADER &&
            bLength < AC_HEADER_VERSION_MIN_LENGTH) {
            ctx->acParseError = true;
        }
        if (extra[DESCRIPTOR_TYPE_OFFSET] == CS_INTERFACE && subType == AC_HEADER &&
            bLength >= AC_HEADER_VERSION_MIN_LENGTH) {
            uint16_t bcd = static_cast<uint16_t>(extra[AC_HEADER_BCD_LOW_OFFSET] |
                                                 (extra[AC_HEADER_BCD_HIGH_OFFSET] << LE_SECOND_BYTE_SHIFT));
            if (bcd == UAC1_BCD_VERSION) {
                ctx->uacVersion = UacVersion::UAC_1_0;
            } else if (bcd == UAC2_BCD_VERSION) {
                ctx->uacVersion = UacVersion::UAC_2_0;
            }
        }
        extraIdx += bLength;
    }
}
}

namespace AudioAdapterInternal {
bool ValidateAcEntity(const uint8_t* extra, uint8_t bLength, uint8_t subType, bool uac2)
{
    struct EntityLength {
        uint8_t type;
        size_t uac1;
        size_t uac2;
    };
    const EntityLength lengths[] = {
        {AC_HEADER, UAC1_AC_HEADER_MIN_LENGTH, UAC2_AC_HEADER_MIN_LENGTH},
        {INPUT_TERMINAL, UAC1_INPUT_TERMINAL_MIN_LENGTH, UAC2_INPUT_TERMINAL_MIN_LENGTH},
        {OUTPUT_TERMINAL, UAC1_OUTPUT_TERMINAL_MIN_LENGTH, UAC2_OUTPUT_TERMINAL_MIN_LENGTH},
        {FEATURE_UNIT, UAC1_FEATURE_MIN_LENGTH, UAC2_FEATURE_MIN_LENGTH},
        {CLOCK_SOURCE, USB_CLASS_DESCRIPTOR_HEADER_LENGTH, UAC1_AC_HEADER_MIN_LENGTH},
        {CLOCK_SELECTOR, USB_CLASS_DESCRIPTOR_HEADER_LENGTH, UAC_CLOCK_ENTITY_MIN_LENGTH},
        {CLOCK_MULTIPLIER, USB_CLASS_DESCRIPTOR_HEADER_LENGTH, UAC_CLOCK_ENTITY_MIN_LENGTH}};
    size_t minLength = USB_CLASS_DESCRIPTOR_HEADER_LENGTH;
    for (const auto& length : lengths) {
        if (length.type == subType) {
            minLength = uac2 ? length.uac2 : length.uac1;
            break;
        }
    }
    if (bLength < minLength) {
        return false;
    }
    if (subType == AC_HEADER && !uac2 && bLength < UAC1_AC_HEADER_MIN_LENGTH + extra[UAC1_AC_COLLECTION_COUNT_OFFSET]) {
        return false;
    }
    if (subType == FEATURE_UNIT &&
        (uac2 ? ((bLength - UAC2_FEATURE_FIXED_LENGTH) % UAC2_FEATURE_CONTROL_BYTES != 0)
              : (extra[UAC1_FEATURE_CONTROL_SIZE_OFFSET] == 0 ||
                 (bLength - UAC1_FEATURE_FIXED_LENGTH) % extra[UAC1_FEATURE_CONTROL_SIZE_OFFSET] != 0))) {
        return false;
    }
    return true;
}
}

namespace AudioAdapterInternal {
bool ParseAcInputTerminal(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, const uint8_t* extra,
                          uint8_t bLength, uint8_t subType, bool uac2)
{
    AudioUnitInfo unit;
    unit.unitId = extra[ENTITY_ID_OFFSET];
    unit.unitType = INPUT_TERMINAL;
    unit.assocTerminal = extra[TERMINAL_ASSOCIATION_OFFSET];
    unit.sourceId = 0;
    unit.acInterfaceNumber = desc->bInterfaceNumber;
    if (ctx->uacVersion == UacVersion::UAC_2_0) {
        unit.clockSourceId = extra[UAC2_INPUT_CLOCK_OFFSET];
    }
    ctx->audioUnits.push_back(unit);
    return true;
}
}

namespace AudioAdapterInternal {
bool ParseAcOutputTerminal(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, const uint8_t* extra,
                           uint8_t bLength, uint8_t subType, bool uac2)
{
    AudioUnitInfo unit;
    unit.unitId = extra[ENTITY_ID_OFFSET];
    unit.unitType = OUTPUT_TERMINAL;
    unit.assocTerminal = extra[TERMINAL_ASSOCIATION_OFFSET];
    unit.sourceId = extra[OUTPUT_SOURCE_OFFSET];
    unit.acInterfaceNumber = desc->bInterfaceNumber;
    if (ctx->uacVersion == UacVersion::UAC_2_0 && bLength >= OUTPUT_CLOCK_MIN_LENGTH) {
        unit.clockSourceId = extra[UAC2_OUTPUT_CLOCK_OFFSET];
    }
    ctx->audioUnits.push_back(unit);
    return true;
}
}

namespace AudioAdapterInternal {
void ParseUac2FeatureChannels(const uint8_t* extra, uint8_t bLength, FeatureUnitInfo& fu)
{
    size_t count =
        bLength > UAC2_FEATURE_FIXED_LENGTH ? (bLength - UAC2_FEATURE_FIXED_LENGTH) / UAC2_FEATURE_CONTROL_BYTES : 0;
    for (size_t ch = 0; ch < count; ch++) {
        uint32_t mask =
            extra[UAC2_FEATURE_CONTROL_LOW_OFFSET + ch * UAC2_FEATURE_CONTROL_BYTES] |
            (extra[UAC2_FEATURE_CONTROL_SECOND_OFFSET + ch * UAC2_FEATURE_CONTROL_BYTES] << LE_SECOND_BYTE_SHIFT) |
            (extra[UAC2_FEATURE_CONTROL_THIRD_OFFSET + ch * UAC2_FEATURE_CONTROL_BYTES] << LE_THIRD_BYTE_SHIFT) |
            (extra[UAC2_FEATURE_CONTROL_HIGH_OFFSET + ch * UAC2_FEATURE_CONTROL_BYTES] << LE_FOURTH_BYTE_SHIFT);
        AudioControlCapabilities caps;
        uint32_t muteBits = mask & UAC_CONTROL_ACCESS_MASK;
        uint32_t volumeBits = (mask >> UAC_VOLUME_ACCESS_SHIFT) & UAC_CONTROL_ACCESS_MASK;
        caps.muteReadable = (muteBits == 1 || muteBits == UAC_CONTROL_READ_WRITE);
        caps.muteWritable = (muteBits == UAC_CONTROL_READ_WRITE);
        caps.volumeReadable = (volumeBits == 1 || volumeBits == UAC_CONTROL_READ_WRITE);
        caps.volumeWritable = (volumeBits == UAC_CONTROL_READ_WRITE);
        fu.channelCaps.push_back(caps);
    }
}
}

namespace AudioAdapterInternal {
void ParseUac1FeatureChannels(const uint8_t* extra, uint8_t bLength, FeatureUnitInfo& fu)
{
    uint8_t controlSize = extra[UAC1_FEATURE_CONTROL_SIZE_OFFSET];
    if (controlSize == 0 || bLength <= UAC1_FEATURE_FIXED_LENGTH) {
        return;
    }

    size_t count = (bLength - UAC1_FEATURE_FIXED_LENGTH) / controlSize;
    for (size_t ch = 0; ch < count; ch++) {
        uint32_t mask = 0;
        for (uint8_t byte = 0; byte < controlSize; byte++) {
            size_t offset = UAC1_FEATURE_CONTROL_BASE + ch * controlSize + byte;
            if (offset < bLength && byte < sizeof(mask)) {
                mask |= static_cast<uint32_t>(extra[offset]) << (BITS_PER_BYTE * byte);
            }
        }
        AudioControlCapabilities caps;
        caps.muteReadable = (mask & UAC1_MUTE_CONTROL_MASK) != 0;
        caps.muteWritable = caps.muteReadable;
        caps.volumeReadable = (mask & UAC1_VOLUME_CONTROL_MASK) != 0;
        caps.volumeWritable = caps.volumeReadable;
        fu.channelCaps.push_back(caps);
    }
}
}

namespace AudioAdapterInternal {
bool ParseAcFeatureUnit(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, const uint8_t* extra,
                        uint8_t bLength, uint8_t subType, bool uac2)
{
    FeatureUnitInfo fu;
    fu.unitId = extra[ENTITY_ID_OFFSET];
    fu.sourceId = extra[FEATURE_SOURCE_OFFSET];
    fu.acInterfaceNumber = desc->bInterfaceNumber;
    if (ctx->uacVersion == UacVersion::UAC_2_0) {
        ParseUac2FeatureChannels(extra, bLength, fu);
    } else {
        ParseUac1FeatureChannels(extra, bLength, fu);
    }
    if (!fu.channelCaps.empty()) {
        ctx->featureUnits.push_back(fu);
        AudioUnitInfo unit;
        unit.unitId = fu.unitId;
        unit.unitType = FEATURE_UNIT;
        unit.sourceId = fu.sourceId;
        ctx->audioUnits.push_back(unit);
    }
    return true;
}
}

namespace AudioAdapterInternal {
bool ParseAcSignalUnit(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, const uint8_t* extra,
                       uint8_t bLength, uint8_t subType, bool uac2)
{
    // 仅保留定位唯一功能单元所需的标准信号连接；
    // 混音器、选择器的控制与信号处理由设备负责。
    size_t pinsOffset = (subType == AC_MIXER_UNIT || subType == AC_SELECTOR_UNIT) ? AC_SIMPLE_UNIT_PINS_OFFSET
                                                                                  : AC_COMPLEX_UNIT_PINS_OFFSET;
    bool effect = uac2 && subType == AC_EFFECT_OR_PROCESSING_UNIT;
    if (bLength <= pinsOffset) {
        ctx->acParseError = true;
        return false;
    }
    size_t pins = effect ? 1 : extra[pinsOffset];
    size_t sourcesOffset = effect ? AC_EFFECT_SOURCE_OFFSET : pinsOffset + 1;
    size_t tail = 1;
    if (subType == AC_MIXER_UNIT) {
        tail = uac2 ? UAC2_MIXER_TAIL_LENGTH : UAC1_MIXER_TAIL_LENGTH;
    } else if (subType == AC_SELECTOR_UNIT) {
        tail = uac2 ? UAC2_SELECTOR_TAIL_LENGTH : 1;
    } else if (effect) {
        tail = UAC2_EFFECT_TAIL_LENGTH;
    } else {
        tail = uac2 ? (subType == AC_PROCESSING_OR_EXTENSION_UNIT ? UAC2_MIXER_TAIL_LENGTH : UAC2_EXTENSION_TAIL_LENGTH)
                    : UAC1_PROCESSING_TAIL_LENGTH;
    }
    if (pins == 0 || bLength < sourcesOffset + pins + tail) {
        ctx->acParseError = true;
        return false;
    }
    AudioUnitInfo unit;
    unit.unitId = extra[ENTITY_ID_OFFSET];
    unit.unitType = subType;
    unit.acInterfaceNumber = desc->bInterfaceNumber;
    unit.sourceIds.assign(extra + sourcesOffset, extra + sourcesOffset + pins);
    ctx->audioUnits.push_back(unit);
    return true;
}
}

namespace AudioAdapterInternal {
bool ParseAcClockSource(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, const uint8_t* extra,
                        uint8_t bLength, uint8_t subType, bool uac2)
{
    ClockSourceInfo source;
    source.clockId = extra[ENTITY_ID_OFFSET];
    source.controls = extra[CLOCK_SOURCE_CONTROLS_OFFSET];
    source.acInterfaceNumber = desc->bInterfaceNumber;
    source.assocTerminal = extra[CLOCK_SOURCE_ASSOCIATION_OFFSET];
    source.clockName = ReadStringDescriptor(ctx->handle, extra[CLOCK_SOURCE_STRING_OFFSET]);
    if (source.clockName.empty()) {
        source.clockName = "Clock " + std::to_string(source.clockId);
    }
    ctx->clockSources.push_back(source);
    return true;
}
}

namespace AudioAdapterInternal {
bool ParseAcClockSelector(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, const uint8_t* extra,
                          uint8_t bLength, uint8_t subType, bool uac2)
{
    ClockSelectorInfo selector;
    selector.unitId = extra[ENTITY_ID_OFFSET];
    selector.nInputPins = extra[CLOCK_SELECTOR_PIN_COUNT_OFFSET];
    selector.acInterfaceNumber = desc->bInterfaceNumber;
    if (static_cast<size_t>(bLength) <
        static_cast<size_t>(CLOCK_SELECTOR_FIXED_PREFIX) + selector.nInputPins + CLOCK_SELECTOR_FIXED_SUFFIX) {
        ctx->acParseError = true;
        return true;
    }
    for (uint8_t i = 0; i < selector.nInputPins; i++) {
        selector.inputClockIds.push_back(extra[CLOCK_SELECTOR_INPUTS_OFFSET + i]);
    }
    selector.controls = extra[CLOCK_SELECTOR_INPUTS_OFFSET + selector.nInputPins];
    selector.selectorName =
        ReadStringDescriptor(ctx->handle, extra[CLOCK_SELECTOR_STRING_BASE_OFFSET + selector.nInputPins]);
    if (selector.selectorName.empty()) {
        selector.selectorName = "ClockSelector " + std::to_string(selector.unitId);
    }
    ctx->clockSelectors.push_back(selector);
    return true;
}
}

namespace AudioAdapterInternal {
bool ParseAcClockMultiplier(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, const uint8_t* extra,
                            uint8_t bLength, uint8_t subType, bool uac2)
{
    ClockMultiplierInfo multiplier;
    multiplier.unitId = extra[ENTITY_ID_OFFSET];
    multiplier.inputClock = extra[CLOCK_MULTIPLIER_SOURCE_OFFSET];
    multiplier.acInterfaceNumber = desc->bInterfaceNumber;
    multiplier.multiplierName = ReadStringDescriptor(ctx->handle, extra[CLOCK_MULTIPLIER_STRING_OFFSET]);
    if (multiplier.multiplierName.empty()) {
        multiplier.multiplierName = "ClockMultiplier " + std::to_string(multiplier.unitId);
    }
    ctx->clockMultipliers.push_back(multiplier);
    return true;
}
}

namespace AudioAdapterInternal {
bool IsAcSignalUnit(uint8_t subType, bool uac2)
{
    return subType == AC_MIXER_UNIT || subType == AC_SELECTOR_UNIT ||
           (uac2 && (subType == AC_EFFECT_OR_PROCESSING_UNIT || subType == AC_PROCESSING_OR_EXTENSION_UNIT ||
                     subType == AC_UAC2_EXTENSION_UNIT)) ||
           (!uac2 && (subType == AC_EFFECT_OR_PROCESSING_UNIT || subType == AC_PROCESSING_OR_EXTENSION_UNIT));
}
}

namespace AudioAdapterInternal {
bool ParseAcEntity(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, const uint8_t* extra,
                   uint8_t bLength, uint8_t subType, bool uac2)
{
    switch (subType) {
        case INPUT_TERMINAL:
            return bLength < AC_TERMINAL_PARSE_PREFIX || ParseAcInputTerminal(ctx, desc, extra, bLength, subType, uac2);
        case OUTPUT_TERMINAL:
            return bLength < AC_TERMINAL_PARSE_PREFIX ||
                   ParseAcOutputTerminal(ctx, desc, extra, bLength, subType, uac2);
        case FEATURE_UNIT:
            return bLength < AC_FEATURE_PARSE_PREFIX || ParseAcFeatureUnit(ctx, desc, extra, bLength, subType, uac2);
        case CLOCK_SOURCE:
            return bLength < AC_TERMINAL_PARSE_PREFIX || !uac2 ||
                   ParseAcClockSource(ctx, desc, extra, bLength, subType, uac2);
        case CLOCK_SELECTOR:
            return bLength < AC_CLOCK_SELECTOR_PARSE_PREFIX || !uac2 ||
                   ParseAcClockSelector(ctx, desc, extra, bLength, subType, uac2);
        case CLOCK_MULTIPLIER:
            return bLength < AC_CLOCK_MULTIPLIER_PARSE_PREFIX || !uac2 ||
                   ParseAcClockMultiplier(ctx, desc, extra, bLength, subType, uac2);
        default:
            break;
    }
    if (IsAcSignalUnit(subType, uac2)) {
        return ParseAcSignalUnit(ctx, desc, extra, bLength, subType, uac2);
    }
    return true;
}
}

namespace AudioAdapterInternal {
void ParseAcInterfaceEntities(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc)
{
    for (int extraIdx = 0; extraIdx < desc->extra_length;) {
        const uint8_t* extra = desc->extra + extraIdx;
        uint8_t bLength = 0;
        if (!ReadExtraDescriptor(desc->extra, desc->extra_length, extraIdx, bLength) ||
            extra[DESCRIPTOR_TYPE_OFFSET] != CS_INTERFACE) {
            ctx->acParseError = true;
            break;
        }
        uint8_t subType = extra[DESCRIPTOR_SUBTYPE_OFFSET];
        bool uac2 = ctx->uacVersion == UacVersion::UAC_2_0;
        if (!ValidateAcEntity(extra, bLength, subType, uac2)) {
            ctx->acParseError = true;
            break;
        }
        if (!ParseAcEntity(ctx, desc, extra, bLength, subType, uac2)) {
            break;
        }
        extraIdx += bLength;
    }
}
}

namespace AudioAdapterInternal {
void ParseAcEntities(AudioDeviceContext* ctx, const libusb_config_descriptor* config)
{
    if (ctx->acParsed) {
        return;
    }
    ctx->acParsed = true;
    ctx->acParseError = false;
    ctx->audioUnits.clear();
    ctx->featureUnits.clear();
    ctx->clockSources.clear();
    ctx->clockSelectors.clear();
    ctx->clockMultipliers.clear();

    for (uint8_t ifaceIdx = 0; ifaceIdx < config->bNumInterfaces; ifaceIdx++) {
        const libusb_interface* iface = &config->interface[ifaceIdx];
        for (int altIdx = 0; altIdx < iface->num_altsetting; altIdx++) {
            const libusb_interface_descriptor* desc = &iface->altsetting[altIdx];
            if (desc->bInterfaceClass != USB_CLASS_AUDIO || desc->bInterfaceSubClass != USB_SUBCLASS_AUDIOCONTROL) {
                continue;
            }
            DiscoverAcInterface(ctx, desc);
        }
    }

    if (ctx->uacVersion == UacVersion::UAC_UNKNOWN) {
        return;
    }

    for (uint8_t ifaceIdx = 0; ifaceIdx < config->bNumInterfaces; ifaceIdx++) {
        const libusb_interface* iface = &config->interface[ifaceIdx];
        for (int altIdx = 0; altIdx < iface->num_altsetting; altIdx++) {
            const libusb_interface_descriptor* desc = &iface->altsetting[altIdx];
            if (desc->bInterfaceClass != USB_CLASS_AUDIO || desc->bInterfaceSubClass != USB_SUBCLASS_AUDIOCONTROL) {
                continue;
            }
            ParseAcInterfaceEntities(ctx, desc);
        }
    }
}
}

namespace AudioAdapterInternal {
const ClockSourceInfo* FindClockSource(AudioDeviceContext* ctx, uint8_t clockId)
{
    for (const auto& source : ctx->clockSources) {
        if (source.clockId == clockId) {
            return &source;
        }
    }
    return nullptr;
}
}

namespace AudioAdapterInternal {
ClockSelectorInfo* FindClockSelector(AudioDeviceContext* ctx, uint8_t unitId)
{
    for (auto& selector : ctx->clockSelectors) {
        if (selector.unitId == unitId) {
            return &selector;
        }
    }
    return nullptr;
}
}

namespace AudioAdapterInternal {
const ClockMultiplierInfo* FindClockMultiplier(AudioDeviceContext* ctx, uint8_t unitId)
{
    for (const auto& multiplier : ctx->clockMultipliers) {
        if (multiplier.unitId == unitId) {
            return &multiplier;
        }
    }
    return nullptr;
}
}

namespace AudioAdapterInternal {
bool GetClockSelectorCurrentInput(AudioDeviceContext* ctx, ClockSelectorInfo& selector, uint8_t& inputPin)
{
    if (selector.currentInput > 0 && selector.currentInput <= selector.inputClockIds.size()) {
        inputPin = selector.currentInput;
        return true;
    }
    if (ctx->handle == nullptr || selector.inputClockIds.empty()) {
        return false;
    }
    uint8_t value = 0;
    uint16_t wIndex = (static_cast<uint16_t>(selector.unitId) << LE_SECOND_BYTE_SHIFT) | selector.acInterfaceNumber;
    int ret = libusb_control_transfer(ctx->handle, CTRL_REQ_IFACE_IN, UAC_REQUEST_CUR, UAC_WVALUE_CLOCK_SELECTOR,
                                      wIndex, &value, 1, CONTROL_TIMEOUT_MS);
    if (ret != 1 || value == 0 || value > selector.inputClockIds.size()) {
        return false;
    }
    selector.currentInput = value;
    inputPin = value;
    return true;
}
}

namespace AudioAdapterInternal {
bool ClockEntityContainsSource(AudioDeviceContext* ctx, uint8_t entity, uint8_t sourceId, uint32_t depth)
{
    if (entity == 0 || depth > MAX_AC_ENTITY_DEPTH) {
        return false;
    }
    if (entity == sourceId) {
        return true;
    }
    if (FindClockSource(ctx, entity) != nullptr) {
        return false;
    }
    ClockSelectorInfo* selector = FindClockSelector(ctx, entity);
    if (selector != nullptr) {
        for (uint8_t input : selector->inputClockIds) {
            if (ClockEntityContainsSource(ctx, input, sourceId, depth + 1)) {
                return true;
            }
        }
        return false;
    }
    const ClockMultiplierInfo* multiplier = FindClockMultiplier(ctx, entity);
    if (multiplier != nullptr) {
        return ClockEntityContainsSource(ctx, multiplier->inputClock, sourceId, depth + 1);
    }
    return false;
}
}

namespace AudioAdapterInternal {

// 查询时钟选择器当前输入，单输入设备使用其唯一输入。
uint8_t ResolveSelectorInput(AudioDeviceContext* ctx, ClockSelectorInfo& selector)
{
    uint8_t inputPin = 0;
    if (!GetClockSelectorCurrentInput(ctx, selector, inputPin)) {
        if (selector.inputClockIds.size() != 1) {
            return 0;
        }
        inputPin = 1;
    }
    return selector.inputClockIds[inputPin - 1];
}

uint8_t ResolveClockEntity(AudioDeviceContext* ctx, uint8_t entity, uint8_t preferredClockId, uint32_t depth,
                           uint8_t& acInterfaceNumber)
{
    if (entity == 0 || depth > MAX_AC_ENTITY_DEPTH) {
        return 0;
    }
    const ClockSourceInfo* source = FindClockSource(ctx, entity);
    if (source != nullptr) {
        acInterfaceNumber = source->acInterfaceNumber;
        return source->clockId;
    }
    ClockSelectorInfo* selector = FindClockSelector(ctx, entity);
    if (selector != nullptr) {
        uint8_t selected = 0;
        if (preferredClockId != 0 && ClockEntityContainsSource(ctx, entity, preferredClockId, 0)) {
            selected = preferredClockId;
        } else {
            selected = ResolveSelectorInput(ctx, *selector);
        }
        return ResolveClockEntity(ctx, selected, preferredClockId, depth + 1, acInterfaceNumber);
    }
    const ClockMultiplierInfo* multiplier = FindClockMultiplier(ctx, entity);
    if (multiplier != nullptr) {
        return ResolveClockEntity(ctx, multiplier->inputClock, preferredClockId, depth + 1, acInterfaceNumber);
    }
    return 0;
}
}

namespace AudioAdapterInternal {
uint8_t GetTerminalClockEntity(AudioDeviceContext* ctx, uint8_t terminalLink)
{
    for (const auto& unit : ctx->audioUnits) {
        if (unit.unitId == terminalLink) {
            return unit.clockSourceId;
        }
    }
    return 0;
}
}

namespace AudioAdapterInternal {
uint8_t ResolveClockForTerminal(AudioDeviceContext* ctx, uint8_t terminalLink, uint8_t preferredClockId,
                                uint8_t& acInterfaceNumber)
{
    acInterfaceNumber = 0;
    if (ctx->uacVersion != UacVersion::UAC_2_0 || terminalLink == 0) {
        return 0;
    }
    bool hadTerminalClock = false;
    for (const auto& unit : ctx->audioUnits) {
        if (unit.unitId != terminalLink || unit.clockSourceId == 0) {
            continue;
        }
        hadTerminalClock = true;
        uint8_t clockId = ResolveClockEntity(ctx, unit.clockSourceId, preferredClockId, 0, acInterfaceNumber);
        if (clockId != 0) {
            return clockId;
        }
    }
    if (hadTerminalClock) {
        return 0;
    }
    uint8_t matched = 0;
    for (const auto& source : ctx->clockSources) {
        if (source.assocTerminal == terminalLink) {
            if (matched != 0 && matched != source.clockId) {
                return 0;
            }
            matched = source.clockId;
        }
    }
    if (matched != 0) {
        const ClockSourceInfo* source = FindClockSource(ctx, matched);
        if (source != nullptr) {
            acInterfaceNumber = source->acInterfaceNumber;
            return matched;
        }
    }
    return 0;
}
}

namespace AudioAdapterInternal {
void AddUac2RateRange(const std::vector<uint8_t>& data, size_t offset, std::vector<uint32_t>& rates)
{
    uint32_t minRate = data[offset] | (data[offset + 1] << LE_SECOND_BYTE_SHIFT) |
                       (data[offset + LE_THIRD_BYTE_OFFSET] << LE_THIRD_BYTE_SHIFT) |
                       (data[offset + LE_FOURTH_BYTE_OFFSET] << LE_FOURTH_BYTE_SHIFT);
    uint32_t maxRate = data[offset + UAC_RANGE_MAX_OFFSET] |
                       (data[offset + UAC_RANGE_MAX_SECOND_OFFSET] << LE_SECOND_BYTE_SHIFT) |
                       (data[offset + UAC_RANGE_MAX_THIRD_OFFSET] << LE_THIRD_BYTE_SHIFT) |
                       (data[offset + UAC_RANGE_MAX_FOURTH_OFFSET] << LE_FOURTH_BYTE_SHIFT);
    uint32_t res = data[offset + UAC_RANGE_RES_OFFSET] |
                   (data[offset + UAC_RANGE_RES_SECOND_OFFSET] << LE_SECOND_BYTE_SHIFT) |
                   (data[offset + UAC_RANGE_RES_THIRD_OFFSET] << LE_THIRD_BYTE_SHIFT) |
                   (data[offset + UAC_RANGE_RES_FOURTH_OFFSET] << LE_FOURTH_BYTE_SHIFT);
    if (minRate == 0 || minRate > maxRate) {
        return;
    }
    if (minRate == maxRate) {
        if (std::find(std::begin(UAC_CANDIDATE_RATES), std::end(UAC_CANDIDATE_RATES), minRate) !=
                std::end(UAC_CANDIDATE_RATES) &&
            std::find(rates.begin(), rates.end(), minRate) == rates.end()) {
            rates.push_back(minRate);
        }
        return;
    }
    if (res == 0) {
        return;
    }
    for (uint32_t rate : UAC_CANDIDATE_RATES) {
        if (rate >= minRate && rate <= maxRate && (rate - minRate) % res == 0 &&
            std::find(rates.begin(), rates.end(), rate) == rates.end()) {
            rates.push_back(rate);
        }
    }
}
}

namespace AudioAdapterInternal {
int32_t QueryUac2ClockRates(AudioDeviceContext* ctx, uint8_t clockId, uint8_t acInterfaceNumber,
                            std::vector<uint32_t>& rates)
{
    rates.clear();
    if (ctx->handle == nullptr || clockId == 0 || ctx->uacVersion != UacVersion::UAC_2_0) {
        return ctx->handle == nullptr ? AUDIO_DDK_DEVICE_NOT_FOUND : AUDIO_DDK_NOT_SUPPORTED;
    }
    uint16_t wIndex = (static_cast<uint16_t>(clockId) << LE_SECOND_BYTE_SHIFT) | acInterfaceNumber;
    std::vector<uint8_t> data(UAC_RANGE_COUNT_BYTES +
                              static_cast<size_t>(UAC2_MAX_RANGE_COUNT) * UAC_RANGE_SUBRANGE_BYTES);
    int ret = libusb_control_transfer(ctx->handle, CTRL_REQ_IFACE_IN, UAC_REQUEST_RANGE, UAC_WVALUE_SAMPLING_FREQ,
                                      wIndex, data.data(), static_cast<uint16_t>(data.size()), CONTROL_TIMEOUT_MS);
    if (ret < 0) {
        if (ret == LIBUSB_ERROR_TIMEOUT) {
            return AUDIO_DDK_TIMEOUT;
        }
        if (ret == LIBUSB_ERROR_NO_DEVICE) {
            return AUDIO_DDK_DEVICE_NOT_FOUND;
        }
        return ret == LIBUSB_ERROR_PIPE ? AUDIO_DDK_NOT_SUPPORTED : AUDIO_DDK_IO_ERROR;
    }
    if (ret < static_cast<int>(sizeof(uint16_t))) {
        return AUDIO_DDK_IO_ERROR;
    }
    uint16_t count = static_cast<uint16_t>(data[0] | (data[1] << LE_SECOND_BYTE_SHIFT));
    if (count == 0 || count > UAC2_MAX_RANGE_COUNT ||
        ret < static_cast<int>(UAC_RANGE_COUNT_BYTES + static_cast<size_t>(count) * UAC_RANGE_SUBRANGE_BYTES)) {
        return AUDIO_DDK_IO_ERROR;
    }
    for (uint16_t i = 0; i < count; i++) {
        AddUac2RateRange(data, UAC_RANGE_COUNT_BYTES + static_cast<size_t>(i) * UAC_RANGE_SUBRANGE_BYTES, rates);
    }

    return AUDIO_DDK_SUCCESS;
}
}

namespace AudioAdapterInternal {
uint8_t GetTerminalLinkFromAs(const libusb_interface_descriptor* desc)
{
    for (int extraIdx = 0; extraIdx < desc->extra_length;) {
        const uint8_t* extra = desc->extra + extraIdx;
        uint8_t bLength = 0;
        if (!ReadExtraDescriptor(desc->extra, desc->extra_length, extraIdx, bLength) ||
            extra[DESCRIPTOR_TYPE_OFFSET] != CS_INTERFACE) {
            break;
        }
        if (extra[DESCRIPTOR_SUBTYPE_OFFSET] == AS_GENERAL && bLength >= AS_TERMINAL_LINK_MIN_LENGTH) {
            return extra[AS_GENERAL_TERMINAL_OFFSET];
        }
        extraIdx += bLength;
    }
    return 0;
}
}

namespace AudioAdapterInternal {
bool ParseAsFormat(AudioDeviceContext* ctx, const uint8_t* extra, uint8_t bLength, AsParseState& state, bool& malformed)
{
    state.sawFormat = true;
    if (bLength < UAC2_FORMAT_MIN_LENGTH ||
        (ctx->uacVersion == UacVersion::UAC_1_0 && bLength < UAC1_FORMAT_MIN_LENGTH)) {
        malformed = true;
        return false;
    }
    if (ctx->uacVersion == UacVersion::UAC_1_0 && extra[FORMAT_KIND_OFFSET] == 1) {
        const uint8_t rateCount = extra[UAC1_FORMAT_RATE_COUNT_OFFSET];
        const size_t requiredLength =
            rateCount == 0 ? UAC1_CONTINUOUS_FORMAT_LENGTH
                           : UAC1_FORMAT_MIN_LENGTH + static_cast<size_t>(rateCount) * UAC1_RATE_BYTE_COUNT;
        if (bLength < requiredLength) {
            malformed = true;
            return false;
        }
    }
    if (ctx->uacVersion == UacVersion::UAC_2_0) {
        ParseUac2FormatDescriptor(extra, bLength, state.format);
    } else {
        ParseUac1FormatDescriptor(extra, bLength, state.format);
    }
    return true;
}
}

namespace AudioAdapterInternal {

// 解析流接口通用描述符中的终端、格式和声道信息。
bool ParseAsGeneral(AudioDeviceContext* ctx, const uint8_t* extra, uint8_t bLength, AsParseState& state,
                    bool& malformed)
{
    state.hasAsGeneral = true;
    if (bLength < (ctx->uacVersion == UacVersion::UAC_2_0 ? UAC2_AS_GENERAL_MIN_LENGTH : UAC1_AS_GENERAL_MIN_LENGTH)) {
        malformed = true;
        return false;
    }
    state.terminalLink = extra[AS_GENERAL_TERMINAL_OFFSET];
    if (ctx->uacVersion == UacVersion::UAC_2_0) {
        if (extra[AS_GENERAL_FORMAT_KIND_OFFSET] != 1) {
            return false;
        }
        state.bmFormats = extra[UAC2_AS_FORMATS_LOW_OFFSET] |
                          (extra[UAC2_AS_FORMATS_SECOND_OFFSET] << LE_SECOND_BYTE_SHIFT) |
                          (extra[UAC2_AS_FORMATS_THIRD_OFFSET] << LE_THIRD_BYTE_SHIFT) |
                          (extra[UAC2_AS_FORMATS_HIGH_OFFSET] << LE_FOURTH_BYTE_SHIFT);
        state.format.channels = extra[UAC2_AS_CHANNELS_OFFSET];
    } else {
        state.formatTag = static_cast<uint16_t>(extra[UAC1_AS_FORMAT_TAG_LOW_OFFSET] |
                                                (extra[UAC1_AS_FORMAT_TAG_HIGH_OFFSET] << LE_SECOND_BYTE_SHIFT));
        state.hasFormatTag = true;
    }

    return true;
}

bool ParseAsDescriptors(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, AsParseState& state,
                        bool& malformed)
{
    for (int extraIdx = 0; extraIdx < desc->extra_length;) {
        const uint8_t* extra = desc->extra + extraIdx;
        uint8_t bLength = 0;
        if (!ReadExtraDescriptor(desc->extra, desc->extra_length, extraIdx, bLength) ||
            extra[DESCRIPTOR_TYPE_OFFSET] != CS_INTERFACE) {
            malformed = true;
            break;
        }
        if (extra[DESCRIPTOR_SUBTYPE_OFFSET] == AS_GENERAL) {
            if (!ParseAsGeneral(ctx, extra, bLength, state, malformed)) {
                return malformed;
            }
        } else if (extra[DESCRIPTOR_SUBTYPE_OFFSET] == FORMAT_TYPE) {
            if (!ParseAsFormat(ctx, extra, bLength, state, malformed)) {
                break;
            }
        }
        extraIdx += bLength;
    }
    return true;
}
}

namespace AudioAdapterInternal {

// 从一个端点的附加描述符中读取音频格式。
void ParseEndpointFormat(AudioDeviceContext* ctx, const libusb_endpoint_descriptor* ep, AsParseState& state,
                         bool& malformed)
{
    for (int extraIdx = 0; extraIdx < ep->extra_length;) {
        const uint8_t* extra = ep->extra + extraIdx;
        uint8_t bLength = 0;
        if (!ReadExtraDescriptor(ep->extra, ep->extra_length, extraIdx, bLength)) {
            malformed = true;
            break;
        }
        if (extra[DESCRIPTOR_TYPE_OFFSET] == CS_ENDPOINT) {
            extraIdx += bLength;
            continue;
        }
        if (extra[DESCRIPTOR_TYPE_OFFSET] != CS_INTERFACE) {
            malformed = true;
            break;
        }
        if (extra[DESCRIPTOR_SUBTYPE_OFFSET] == FORMAT_TYPE && !ParseAsFormat(ctx, extra, bLength, state, malformed)) {
            break;
        }
        extraIdx += bLength;
    }
}

void ParseAsEndpointFormats(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, AsParseState& state,
                            bool& malformed)
{
    // 部分设备将格式描述符放在端点附加描述符中。
    for (int epIdx = 0; epIdx < desc->bNumEndpoints && !state.format.valid; epIdx++) {
        const libusb_endpoint_descriptor* ep = &desc->endpoint[epIdx];
        ParseEndpointFormat(ctx, ep, state, malformed);
        if (malformed) {
            break;
        }
    }
}
}

namespace AudioAdapterInternal {
bool BuildAsRateConfig(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc,
                       const libusb_endpoint_descriptor* ep, const AsParseState& state,
                       const AsEndpointState& endpointState, AudioPcmFormat pcmFormat, uint32_t rate, uint32_t required,
                       size_t rateCount, AltsettingConfig& cfg)
{
    cfg.altSetting = desc->bAlternateSetting;
    cfg.channels = state.format.channels;
    cfg.sampleRate = rate;
    cfg.format = pcmFormat;
    cfg.endpoint = endpointState.endpoint;
    cfg.maxPacketSize = endpointState.capacity;
    cfg.requiredPacketSize = static_cast<uint16_t>(required);
    cfg.isInput = endpointState.isInput;
    cfg.interfaceNumber = desc->bInterfaceNumber;
    cfg.formatType = AudioFormatType::FORMAT_TYPE_I;
    cfg.syncType = endpointState.syncType;
    cfg.feedbackEndpoint = endpointState.feedbackEndpoint;
    cfg.usesFeedback = endpointState.feedbackEndpoint != 0;
    cfg.feedbackLength = endpointState.feedbackLength;
    cfg.feedbackIntervalUs = endpointState.feedbackIntervalUs;
    cfg.isExplicitFeedback = cfg.usesFeedback;
    cfg.terminalLink = state.terminalLink;
    cfg.clockId = endpointState.clockId;
    cfg.clockAcInterface = endpointState.clockAcInterface;
    cfg.serviceIntervalUs = endpointState.serviceIntervalUs;
    cfg.framesPerSecond = endpointState.framesPerSecond;
    cfg.needsRateControl = (ctx->uacVersion == UacVersion::UAC_1_0)
                               ? (state.format.rawMultipleRates && HasUac1SamplingFreqControl(ep))
                               : true;
    if (ctx->uacVersion == UacVersion::UAC_2_0) {
        const ClockSourceInfo* clock = nullptr;
        for (const auto& source : ctx->clockSources) {
            if (source.clockId == cfg.clockId) {
                clock = &source;
                break;
            }
        }
        if (clock == nullptr || (clock->controls & UAC_CONTROL_ACCESS_MASK) != UAC_CONTROL_READ_WRITE) {
            cfg.needsRateControl = false;
        }
        if (rateCount > 1 && !cfg.needsRateControl) {
            return false;
        }
    }
    return true;
}
}

namespace AudioAdapterInternal {
void AddAsRates(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, const libusb_endpoint_descriptor* ep,
                const AsParseState& state, const AsEndpointState& endpointState, AudioPcmFormat pcmFormat,
                uint32_t frameBytes, const std::vector<uint32_t>& rates)
{
    size_t firstAdded = ctx->altsettings.size();
    for (uint32_t rate : rates) {
        uint32_t frames = (rate + endpointState.framesPerSecond - 1) / endpointState.framesPerSecond;
        uint32_t required = frames * frameBytes;
        if (required > endpointState.capacity) {
            continue;
        }
        AltsettingConfig cfg;
        if (!BuildAsRateConfig(ctx, desc, ep, state, endpointState, pcmFormat, rate, required, rates.size(), cfg)) {
            continue;
        }
        ctx->altsettings.push_back(cfg);
    }

    if (ctx->uacVersion == UacVersion::UAC_2_0 && pcmFormat == AUDIO_PCM_U8 &&
        state.format.bitResolution == PCM_BITS_EIGHT && state.format.subslotSize == 1 &&
        (state.bmFormats & UAC2_FORMAT_PCM_SIGNED) != 0) {
        size_t lastAdded = ctx->altsettings.size();
        for (size_t i = firstAdded; i < lastAdded; i++) {
            AltsettingConfig s8 = ctx->altsettings[i];
            s8.format = AUDIO_PCM_S8;
            ctx->altsettings.push_back(s8);
        }
    }
}
}

namespace AudioAdapterInternal {
bool PrepareAsEndpoint(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc,
                       const libusb_endpoint_descriptor* ep, AsEndpointState& endpointState)
{
    if ((ep->bmAttributes & USB_TWO_BIT_MASK) != LIBUSB_TRANSFER_TYPE_ISOCHRONOUS) {
        return false;
    }
    if (((ep->bmAttributes >> USB_ENDPOINT_USAGE_SHIFT) & USB_TWO_BIT_MASK) == 1) {
        return false;
    }
    endpointState.endpoint = ep->bEndpointAddress;
    endpointState.isInput = (endpointState.endpoint & USB_ENDPOINT_INPUT_MASK) != 0;
    uint8_t syncBits = (ep->bmAttributes >> USB_ENDPOINT_SYNC_SHIFT) & USB_TWO_BIT_MASK;
    endpointState.syncType = IsoSyncType::SYNC_TYPE_NONE;
    if (syncBits == 1) {
        endpointState.syncType = IsoSyncType::SYNC_TYPE_ASYNC;
    } else if (syncBits == USB_SYNC_ADAPTIVE_ENCODING) {
        endpointState.syncType = IsoSyncType::SYNC_TYPE_ADAPTIVE;
    } else if (syncBits == USB_SYNC_SYNCHRONOUS_ENCODING) {
        endpointState.syncType = IsoSyncType::SYNC_TYPE_SYNC;
    }
    endpointState.serviceIntervalUs = GetServiceIntervalUs(ctx->handle, ep);
    endpointState.feedbackEndpoint = 0;
    endpointState.feedbackIntervalUs = endpointState.serviceIntervalUs;
    if (!endpointState.isInput && endpointState.syncType == IsoSyncType::SYNC_TYPE_ASYNC) {
        endpointState.feedbackEndpoint = FindFeedbackEndpoint(desc, ep);
        if (endpointState.feedbackEndpoint == 0) {
            // 跳过依赖隐式反馈的配置。
            return false;
        }
        const libusb_endpoint_descriptor* feedbackEp = FindEndpointByAddress(desc, endpointState.feedbackEndpoint);
        if (feedbackEp == nullptr) {
            return false;
        }
        endpointState.feedbackIntervalUs = GetServiceIntervalUs(ctx->handle, feedbackEp);
    }

    return true;
}
}

namespace AudioAdapterInternal {
bool ParseAsEndpoint(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc,
                     const libusb_endpoint_descriptor* ep, const AsParseState& state, AudioPcmFormat pcmFormat,
                     uint32_t frameBytes, int32_t& queryError)
{
    AsEndpointState endpointState;
    if (!PrepareAsEndpoint(ctx, desc, ep, endpointState)) {
        return true;
    }
    endpointState.capacity = GetEndpointCapacity(ctx->handle, ep);
    if (endpointState.capacity == 0 || endpointState.serviceIntervalUs == 0) {
        return true;
    }
    endpointState.framesPerSecond = MICROSECONDS_PER_SECOND / endpointState.serviceIntervalUs;
    std::vector<uint32_t> rates = state.format.rates;
    endpointState.clockId = 0;
    endpointState.clockAcInterface = 0;
    endpointState.feedbackLength = GetFeedbackLength(ctx);
    if (ctx->uacVersion == UacVersion::UAC_2_0) {
        endpointState.clockId = ResolveClockForTerminal(ctx, state.terminalLink, 0, endpointState.clockAcInterface);
        if (endpointState.clockId == 0) {
            return true;
        }
        queryError = QueryUac2ClockRates(ctx, endpointState.clockId, endpointState.clockAcInterface, rates);
        if (queryError != AUDIO_DDK_SUCCESS) {
            return false;
        }
        if (rates.empty()) {
            return true;
        }
        const ClockSourceInfo* clock = FindClockSource(ctx, endpointState.clockId);
        bool rateWritable = clock != nullptr && ((clock->controls & UAC_CONTROL_ACCESS_MASK) == UAC_CONTROL_READ_WRITE);
        if (!rateWritable && rates.size() > 1) {
            return true;
        }
    }
    if (rates.empty()) {
        return true;
    }
    AddAsRates(ctx, desc, ep, state, endpointState, pcmFormat, frameBytes, rates);
    return true;
}
}

namespace AudioAdapterInternal {
bool ValidateAsFormat(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, AsParseState& state,
                      bool& malformed)
{
    if (ctx->uacVersion == UacVersion::UAC_1_0) {
        if (!state.hasFormatTag) {
            malformed = true;
            return false;
        }
        if (state.formatTag != 1 && state.formatTag != UAC1_FORMAT_PCM_UNSIGNED) {
            return false;
        }
    } else if (!state.hasAsGeneral) {
        malformed = true;
        return false;
    }
    if (!state.format.valid) {
        ParseAsEndpointFormats(ctx, desc, state, malformed);
    }
    if (!state.sawFormat) {
        malformed = true;
        return false;
    }
    if (!state.format.valid) {
        return false;
    }
    if (state.format.channels == 0) {
        malformed = true;
        return false;
    }
    if (state.format.channels > AUDIO_MAX_CHANNELS) {
        return false;
    }
    return true;
}
}

namespace AudioAdapterInternal {
bool ParseAsInterface(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc, bool& malformed,
                      int32_t& queryError)
{
    malformed = false;
    queryError = AUDIO_DDK_SUCCESS;
    AsParseState state;
    if (desc->bNumEndpoints == 0) {
        return false;
    }
    if (!ParseAsDescriptors(ctx, desc, state, malformed)) {
        return false;
    }
    if (!ValidateAsFormat(ctx, desc, state, malformed)) {
        return false;
    }
    AudioPcmFormat pcmFormat = AUDIO_PCM_16;
    if (!MapPcmFormat(ctx->uacVersion, state.format.bitResolution, state.format.subslotSize, state.bmFormats,
                      state.formatTag, pcmFormat)) {
        return false;
    }
    uint32_t frameBytes = AudioPcmFrameBytes(state.format.channels, pcmFormat);
    if (frameBytes == 0) {
        return false;
    }
    for (int epIdx = 0; epIdx < desc->bNumEndpoints; epIdx++) {
        if (!ParseAsEndpoint(ctx, desc, &desc->endpoint[epIdx], state, pcmFormat, frameBytes, queryError)) {
            return false;
        }
    }

    return true;
}
}

namespace AudioAdapterInternal {
void BuildCleanCapsTable(AudioDeviceContext* ctx)
{
    ctx->capsTable.clear();
    for (const auto& cfg : ctx->altsettings) {
        bool duplicate = false;
        for (const auto& existing : ctx->capsTable) {
            if (existing.sampleRate == cfg.sampleRate && existing.channels == cfg.channels &&
                existing.format == cfg.format && existing.isInput == cfg.isInput && existing.endpoint == cfg.endpoint) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) {
            ctx->capsTable.push_back(cfg);
            if (ctx->capsTable.size() >= AUDIO_CAPS_MAX_COUNT) {
                break;
            }
        }
    }
}
}
} // 结束 Audio DDK 命名空间。
