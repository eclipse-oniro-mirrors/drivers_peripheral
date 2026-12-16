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

// 执行设备音量、静音及采样时钟控制请求。
namespace AudioAdapterInternal {
// 设备功能单元与时钟控制。

void AppendReachableFeatures(AudioDeviceContext* ctx, uint8_t direction, uint8_t current,
                             std::vector<FeatureUnitInfo*>& result, std::vector<uint8_t>& pending)
{
    for (auto& fu : ctx->featureUnits) {
        bool matches = (direction == 0) ? (fu.sourceId == current) : (fu.unitId == current);
        if (matches && std::find(result.begin(), result.end(), &fu) == result.end()) {
            result.push_back(&fu);
            if (direction == 0) {
                pending.push_back(fu.unitId);
            } else {
                pending.push_back(fu.sourceId);
            }
        }
    }
}
}

namespace AudioAdapterInternal {
void AppendReachableAudioUnits(AudioDeviceContext* ctx, uint8_t direction, uint8_t current,
                               std::vector<uint8_t>& pending)
{
    for (const auto& unit : ctx->audioUnits) {
        if (direction == 0) {
            if (unit.sourceId == current ||
                std::find(unit.sourceIds.begin(), unit.sourceIds.end(), current) != unit.sourceIds.end()) {
                pending.push_back(unit.unitId);
            }
            continue;
        }
        if (unit.unitId != current) {
            continue;
        }
        if (unit.sourceId != 0) {
            pending.push_back(unit.sourceId);
        }
        pending.insert(pending.end(), unit.sourceIds.begin(), unit.sourceIds.end());
        break;
    }
}
}

namespace AudioAdapterInternal {
std::vector<FeatureUnitInfo*> ReachableFeatureUnits(AudioDeviceContext* ctx, uint8_t direction, uint8_t terminalLink)
{
    std::vector<FeatureUnitInfo*> result;
    if (terminalLink == 0) {
        return result;
    }
    std::vector<uint8_t> pending;
    std::vector<uint8_t> visited;
    pending.push_back(terminalLink);
    for (uint32_t depth = 0; depth < MAX_AC_ENTITY_DEPTH && !pending.empty(); depth++) {
        uint8_t current = pending.front();
        pending.erase(pending.begin());
        if (std::find(visited.begin(), visited.end(), current) != visited.end()) {
            continue;
        }
        visited.push_back(current);
        AppendReachableFeatures(ctx, direction, current, result, pending);
        AppendReachableAudioUnits(ctx, direction, current, pending);
    }
    return result;
}
}

namespace AudioAdapterInternal {
// 从所选方向的真实终端连接定位唯一功能单元，并检查控制声道是否存在。
int32_t FindControlTarget(AudioDeviceContext* ctx, uint8_t direction, uint8_t channel, FeatureUnitInfo*& unit)
{
    unit = nullptr;
    if (ctx == nullptr || direction > 1) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    uint8_t terminalLink = direction == 0 ? ctx->playTerminalLink : ctx->captureTerminalLink;
    if (terminalLink == 0) {
        for (const auto& cfg : ctx->capsTable) {
            if (cfg.isInput == (direction == 1)) {
                terminalLink = cfg.terminalLink;
                break;
            }
        }
    }
    bool ambiguous = direction == 0 ? ctx->playPathAmbiguous : ctx->capturePathAmbiguous;
    bool configured = direction == 0 ? ctx->playConfigured : ctx->captureConfigured;
    if (terminalLink == 0 || (ambiguous && !configured)) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    auto units = ReachableFeatureUnits(ctx, direction, terminalLink);
    if (units.size() != 1) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    FeatureUnitInfo* candidate = units[0];
    if (channel >= candidate->channelCaps.size()) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    unit = candidate;
    return AUDIO_DDK_SUCCESS;
}
}

FeatureUnitInfo* LinuxAudioOsAdapter::FindFeatureUnit(AudioDeviceContext* ctx, uint8_t direction, uint8_t channel)
{
    FeatureUnitInfo* unit = nullptr;
    if (FindControlTarget(ctx, direction, channel, unit) != AUDIO_DDK_SUCCESS) {
        return nullptr;
    }
    return unit;
}

int32_t LinuxAudioOsAdapter::SendFeatureUnitRequest(AudioDeviceContext* ctx, const FeatureUnitInfo& unit,
                                                    uint8_t direction, uint8_t channel, uint8_t control,
                                                    const uint8_t* data, uint16_t length, bool read,
                                                    uint32_t& transferred)
{
    if (control == CONTROL_VOLUME) {
        HDF_LOGI("AudioVolumeDiag target device=%{public}llu op=%{public}s dir=%{public}u ch=%{public}u "
                 "uac=%{public}u fu=%{public}u source=%{public}u acIf=%{public}u "
                 "terminal=%{public}u configured=%{public}u",
                 static_cast<unsigned long long>(ctx->deviceId), read ? "GET" : "SET",
                 static_cast<unsigned int>(direction), static_cast<unsigned int>(channel),
                 static_cast<unsigned int>(ctx->uacVersion), static_cast<unsigned int>(unit.unitId),
                 static_cast<unsigned int>(unit.sourceId), static_cast<unsigned int>(unit.acInterfaceNumber),
                 static_cast<unsigned int>(direction == 0 ? ctx->playTerminalLink : ctx->captureTerminalLink),
                 static_cast<unsigned int>(direction == 0 ? ctx->playConfigured : ctx->captureConfigured));
    }
    uint16_t wIndex = (static_cast<uint16_t>(unit.unitId) << AUDIO_CONTROL_BYTE_SHIFT) | unit.acInterfaceNumber;
    uint16_t wValue = (static_cast<uint16_t>(control) << AUDIO_CONTROL_BYTE_SHIFT) | channel;
    uint8_t request =
        read ? ((ctx->uacVersion == UacVersion::UAC_1_0) ? UAC_REQUEST_GET_CUR : UAC_REQUEST_CUR) : UAC_REQUEST_CUR;
    uint8_t requestType = read ? CTRL_REQ_IFACE_IN : CTRL_REQ_IFACE_OUT;
    return SendControlRequest(ctx, requestType, request, wValue, wIndex, const_cast<uint8_t*>(data), length,
                              CONTROL_TIMEOUT_MS, transferred);
}

int32_t LinuxAudioOsAdapter::GetControlCapabilities(AudioDeviceContext* ctx, uint8_t direction, uint8_t channel,
                                                    AudioControlCapabilities& capabilities)
{
    FeatureUnitInfo* unit = nullptr;
    int32_t ret = FindControlTarget(ctx, direction, channel, unit);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    capabilities = unit->channelCaps[channel];
    return AUDIO_DDK_SUCCESS;
}

// 将调用方提供的定点音量编码为 UAC 小端格式并发送到功能单元。
int32_t LinuxAudioOsAdapter::SetVolume(AudioDeviceContext* ctx, uint8_t direction, uint8_t channel, int16_t volume)
{
    FeatureUnitInfo* unit = nullptr;
    int32_t ret = FindControlTarget(ctx, direction, channel, unit);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    if (!unit->channelCaps[channel].volumeWritable) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    uint8_t payload[AUDIO_VOLUME_WORD_BYTES] = {
        static_cast<uint8_t>(static_cast<uint16_t>(volume) & 0xFF),
        static_cast<uint8_t>((static_cast<uint16_t>(volume) >> AUDIO_CONTROL_BYTE_SHIFT) & 0xFF)};
    uint32_t transferred = 0;
    ret = SendFeatureUnitRequest(ctx, *unit, direction, channel, CONTROL_VOLUME, payload, sizeof(payload), false,
                                 transferred);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    return transferred == sizeof(payload) ? AUDIO_DDK_SUCCESS : AUDIO_DDK_IO_ERROR;
}

// 读取功能单元返回的两字节数据，解码为有符号 UAC 定点音量。
int32_t LinuxAudioOsAdapter::GetVolume(AudioDeviceContext* ctx, uint8_t direction, uint8_t channel, int16_t& volume)
{
    FeatureUnitInfo* unit = nullptr;
    int32_t ret = FindControlTarget(ctx, direction, channel, unit);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    if (!unit->channelCaps[channel].volumeReadable) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    uint8_t payload[AUDIO_VOLUME_WORD_BYTES] = {0, 0};
    uint32_t transferred = 0;
    ret = SendFeatureUnitRequest(ctx, *unit, direction, channel, CONTROL_VOLUME, payload, sizeof(payload), true,
                                 transferred);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    if (transferred != sizeof(payload)) {
        return AUDIO_DDK_IO_ERROR;
    }
    volume = static_cast<int16_t>(static_cast<uint16_t>(payload[0]) | (payload[1] << AUDIO_CONTROL_BYTE_SHIFT));
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::SetMute(AudioDeviceContext* ctx, uint8_t direction, uint8_t channel, bool mute)
{
    FeatureUnitInfo* unit = nullptr;
    int32_t ret = FindControlTarget(ctx, direction, channel, unit);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    if (!unit->channelCaps[channel].muteWritable) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    uint8_t payload[1] = {static_cast<uint8_t>(mute ? 1 : 0)};
    uint32_t transferred = 0;
    ret = SendFeatureUnitRequest(ctx, *unit, direction, channel, CONTROL_MUTE, payload, sizeof(payload), false,
                                 transferred);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    return transferred == sizeof(payload) ? AUDIO_DDK_SUCCESS : AUDIO_DDK_IO_ERROR;
}

int32_t LinuxAudioOsAdapter::GetMute(AudioDeviceContext* ctx, uint8_t direction, uint8_t channel, bool& mute)
{
    FeatureUnitInfo* unit = nullptr;
    int32_t ret = FindControlTarget(ctx, direction, channel, unit);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    if (!unit->channelCaps[channel].muteReadable) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    uint8_t payload[1] = {0};
    uint32_t transferred = 0;
    ret = SendFeatureUnitRequest(ctx, *unit, direction, channel, CONTROL_MUTE, payload, sizeof(payload), true,
                                 transferred);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    if (transferred != sizeof(payload)) {
        return AUDIO_DDK_IO_ERROR;
    }
    mute = payload[0] != 0;
    return AUDIO_DDK_SUCCESS;
}

// UAC1 分别读取 MIN/MAX/RES；UAC2 读取 RANGE，本版只公开单段量程。
int32_t LinuxAudioOsAdapter::ReadUac2VolumeRange(AudioDeviceContext* ctx, uint16_t wValue, uint16_t wIndex,
                                                 AudioVolumeRange& result)
{
    std::vector<uint8_t> data(AUDIO_VOLUME_RANGE_HEADER_BYTES +
                              static_cast<size_t>(UAC2_MAX_RANGE_COUNT) * AUDIO_VOLUME_SUBRANGE_BYTES);
    uint32_t transferred = 0;
    int32_t ret = SendControlRequest(ctx, CTRL_REQ_IFACE_IN, UAC_REQUEST_RANGE, wValue, wIndex, data.data(),
                                     static_cast<uint16_t>(data.size()), CONTROL_TIMEOUT_MS, transferred);
    if (ret != AUDIO_DDK_SUCCESS || transferred < AUDIO_VOLUME_RANGE_HEADER_BYTES) {
        return ret == AUDIO_DDK_SUCCESS ? AUDIO_DDK_IO_ERROR : ret;
    }
    uint16_t count = static_cast<uint16_t>(data[0] | (data[1] << AUDIO_CONTROL_BYTE_SHIFT));
    if (count != 1) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    if (transferred < AUDIO_VOLUME_RANGE_HEADER_BYTES + AUDIO_VOLUME_SUBRANGE_BYTES) {
        return AUDIO_DDK_IO_ERROR;
    }
    result.min = static_cast<int16_t>(static_cast<uint16_t>(data[VOLUME_RANGE_MIN_OFFSET]) |
                                      (data[VOLUME_RANGE_MIN_OFFSET + 1] << AUDIO_CONTROL_BYTE_SHIFT));
    result.max = static_cast<int16_t>(static_cast<uint16_t>(data[VOLUME_RANGE_MAX_OFFSET]) |
                                      (data[VOLUME_RANGE_MAX_OFFSET + 1] << AUDIO_CONTROL_BYTE_SHIFT));
    result.step = static_cast<uint16_t>(data[VOLUME_RANGE_STEP_OFFSET] |
                                        (data[VOLUME_RANGE_STEP_OFFSET + 1] << AUDIO_CONTROL_BYTE_SHIFT));
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::ReadUac1VolumeRange(AudioDeviceContext* ctx, uint16_t wValue, uint16_t wIndex,
                                                 AudioVolumeRange& result)
{
    uint8_t minData[AUDIO_VOLUME_WORD_BYTES] = {0, 0};
    uint8_t maxData[AUDIO_VOLUME_WORD_BYTES] = {0, 0};
    uint8_t resData[AUDIO_VOLUME_WORD_BYTES] = {0, 0};
    uint32_t transferred = 0;
    int32_t ret = SendControlRequest(ctx, CTRL_REQ_IFACE_IN, UAC_REQUEST_GET_MIN, wValue, wIndex, minData,
                                     sizeof(minData), CONTROL_TIMEOUT_MS, transferred);
    if (ret != AUDIO_DDK_SUCCESS || transferred != sizeof(minData)) {
        return ret == AUDIO_DDK_SUCCESS ? AUDIO_DDK_IO_ERROR : ret;
    }
    ret = SendControlRequest(ctx, CTRL_REQ_IFACE_IN, UAC_REQUEST_GET_MAX, wValue, wIndex, maxData, sizeof(maxData),
                             CONTROL_TIMEOUT_MS, transferred);
    if (ret != AUDIO_DDK_SUCCESS || transferred != sizeof(maxData)) {
        return ret == AUDIO_DDK_SUCCESS ? AUDIO_DDK_IO_ERROR : ret;
    }
    ret = SendControlRequest(ctx, CTRL_REQ_IFACE_IN, UAC_REQUEST_GET_RES, wValue, wIndex, resData, sizeof(resData),
                             CONTROL_TIMEOUT_MS, transferred);
    if (ret != AUDIO_DDK_SUCCESS || transferred != sizeof(resData)) {
        return ret == AUDIO_DDK_SUCCESS ? AUDIO_DDK_IO_ERROR : ret;
    }
    result.min = static_cast<int16_t>(static_cast<uint16_t>(minData[0]) | (minData[1] << AUDIO_CONTROL_BYTE_SHIFT));
    result.max = static_cast<int16_t>(static_cast<uint16_t>(maxData[0]) | (maxData[1] << AUDIO_CONTROL_BYTE_SHIFT));
    result.step = static_cast<uint16_t>(resData[0] | (resData[1] << AUDIO_CONTROL_BYTE_SHIFT));
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::GetVolumeRange(AudioDeviceContext* ctx, uint8_t direction, uint8_t channel,
                                            AudioVolumeRange& range)
{
    FeatureUnitInfo* unit = nullptr;
    int32_t ret = FindControlTarget(ctx, direction, channel, unit);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    if (!unit->channelCaps[channel].volumeReadable) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    uint16_t key = static_cast<uint16_t>((direction << AUDIO_CONTROL_BYTE_SHIFT) | channel);
    {
        std::lock_guard<std::mutex> lock(ctx->volumeRangeCacheMutex);
        auto it = ctx->volumeRangeCache.find(key);
        if (it != ctx->volumeRangeCache.end()) {
            range = it->second;
            return AUDIO_DDK_SUCCESS;
        }
    }
    uint16_t wIndex = (static_cast<uint16_t>(unit->unitId) << AUDIO_CONTROL_BYTE_SHIFT) | unit->acInterfaceNumber;
    uint16_t wValue = (static_cast<uint16_t>(CONTROL_VOLUME) << AUDIO_CONTROL_BYTE_SHIFT) | channel;
    AudioVolumeRange result;
    ret = ctx->uacVersion == UacVersion::UAC_2_0 ? ReadUac2VolumeRange(ctx, wValue, wIndex, result)
                                                 : ReadUac1VolumeRange(ctx, wValue, wIndex, result);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    if (result.step == 0 || result.max < result.min) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    {
        std::lock_guard<std::mutex> lock(ctx->volumeRangeCacheMutex);
        ctx->volumeRangeCache[key] = result;
    }
    range = result;
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::EnumerateClockSources(AudioDeviceContext* ctx)
{
    if (ctx == nullptr || ctx->handle == nullptr) {
        return AUDIO_DDK_DEVICE_NOT_FOUND;
    }
    if (ctx->acParsed) {
        return ctx->acParseError ? AUDIO_DDK_IO_ERROR : AUDIO_DDK_SUCCESS;
    }
    libusb_config_descriptor* config = nullptr;
    int ret = libusb_get_config_descriptor(libusb_get_device(ctx->handle), 0, &config);
    if (ret < 0 || config == nullptr) {
        return AUDIO_DDK_IO_ERROR;
    }
    try {
        ParseAcEntities(ctx, config);
    } catch (const std::bad_alloc&) {
        libusb_free_config_descriptor(config);
        return AUDIO_DDK_MEMORY_ERROR;
    }
    libusb_free_config_descriptor(config);
    return ctx->acParseError ? AUDIO_DDK_IO_ERROR : AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::GetClockSources(AudioDeviceContext* ctx, std::vector<ClockSourceInfo>& clockSources)
{
    int32_t ret = EnumerateClockSources(ctx);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    clockSources = ctx->clockSources;
    return AUDIO_DDK_SUCCESS;
}

namespace AudioAdapterInternal {
size_t FindClockSelectorInput(AudioDeviceContext* ctx, ClockSelectorInfo* selector, uint8_t clockId)
{
    for (size_t i = 0; i < selector->inputClockIds.size(); i++) {
        if (ClockEntityContainsSource(ctx, selector->inputClockIds[i], clockId, 0)) {
            return i + 1;
        }
    }
    return 0;
}
}

int32_t LinuxAudioOsAdapter::ConfigureClockSelector(AudioDeviceContext* ctx, ClockSelectorInfo* selector,
                                                    uint8_t clockId, uint32_t depth)
{
    if (!ClockEntityContainsSource(ctx, selector->unitId, clockId, 0)) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    size_t inputPin = FindClockSelectorInput(ctx, selector, clockId);
    if (inputPin == 0) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    if (selector->currentInput != inputPin &&
        (selector->controls & AUDIO_CONTROL_ACCESS_MASK) != AUDIO_CONTROL_READ_WRITE) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    if (selector->currentInput != inputPin) {
        uint8_t data = static_cast<uint8_t>(inputPin);
        uint16_t wIndex =
            (static_cast<uint16_t>(selector->unitId) << AUDIO_CONTROL_BYTE_SHIFT) | selector->acInterfaceNumber;
        uint32_t transferred = 0;
        int32_t ret = SendControlRequest(ctx, CTRL_REQ_IFACE_OUT, UAC_REQUEST_CUR, UAC_WVALUE_CLOCK_SELECTOR, wIndex,
                                         &data, sizeof(data), CONTROL_TIMEOUT_MS, transferred);
        if (ret != AUDIO_DDK_SUCCESS) {
            return ret;
        }
        if (transferred != sizeof(data)) {
            return AUDIO_DDK_IO_ERROR;
        }
        selector->currentInput = static_cast<uint8_t>(inputPin);
    }
    return ConfigureClockPath(ctx, clockId, selector->inputClockIds[inputPin - 1], depth + 1);
}

int32_t LinuxAudioOsAdapter::ConfigureClockPath(AudioDeviceContext* ctx, uint8_t clockId, uint8_t entity,
                                                uint32_t depth)
{
    if (depth > MAX_AC_ENTITY_DEPTH) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    if (entity == clockId) {
        return AUDIO_DDK_SUCCESS;
    }
    ClockSelectorInfo* selector = FindClockSelector(ctx, entity);
    if (selector != nullptr) {
        return ConfigureClockSelector(ctx, selector, clockId, depth);
    }
    const ClockMultiplierInfo* multiplier = FindClockMultiplier(ctx, entity);
    if (multiplier == nullptr || !ClockEntityContainsSource(ctx, entity, clockId, 0)) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    return ConfigureClockPath(ctx, clockId, multiplier->inputClock, depth + 1);
}

namespace AudioAdapterInternal {
bool HasAssociatedClockSource(AudioDeviceContext* ctx, uint8_t terminalLink, uint8_t clockId)
{
    for (const auto& source : ctx->clockSources) {
        if (source.assocTerminal == terminalLink && source.clockId == clockId) {
            return true;
        }
    }
    return false;
}
}

int32_t LinuxAudioOsAdapter::SetClockSource(AudioDeviceContext* ctx, uint8_t clockId)
{
    int32_t ret = EnumerateClockSources(ctx);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    if (clockId == 0 || FindClockSource(ctx, clockId) == nullptr) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    if (ctx->uacVersion != UacVersion::UAC_2_0) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }

    bool configured = false;
    const uint8_t terminals[] = {ctx->playTerminalLink, ctx->captureTerminalLink};
    for (uint8_t terminalLink : terminals) {
        if (terminalLink == 0) {
            continue;
        }
        uint8_t entity = GetTerminalClockEntity(ctx, terminalLink);
        if (entity == 0) {
            if (HasAssociatedClockSource(ctx, terminalLink, clockId)) {
                configured = true;
            }
            continue;
        }
        if (!ClockEntityContainsSource(ctx, entity, clockId, 0)) {
            continue;
        }
        int32_t routeRet = ConfigureClockPath(ctx, clockId, entity, 0);
        if (routeRet != AUDIO_DDK_SUCCESS) {
            return routeRet;
        }
        configured = true;
    }
    if (!configured) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    ctx->currentClockId = clockId;
    try {
        // 重新查询设备能力，并保留当前已选择的流资源。
        return EnumerateAltsettings(ctx, false);
    } catch (const std::bad_alloc&) {
        return AUDIO_DDK_MEMORY_ERROR;
    }
}

// 音频格式与配置。

int32_t LinuxAudioOsAdapter::SetSampleRate(AudioDeviceContext* ctx, uint32_t sampleRate, uint8_t direction)
{
    if (ctx == nullptr || ctx->handle == nullptr) {
        return AUDIO_DDK_DEVICE_NOT_FOUND;
    }
    bool isInput = direction == 1;
    uint8_t clockId = isInput ? ctx->captureClockId : ctx->playClockId;
    uint8_t clockAcInterface = isInput ? ctx->captureClockAcInterface : ctx->playClockAcInterface;
    uint16_t endpoint = isInput ? ctx->deviceInfo.captureEndpoint : ctx->deviceInfo.playEndpoint;
    uint8_t requestType = 0;
    uint16_t wIndex = 0;
    uint8_t payload[4] = {0};
    uint16_t length = 0;
    if (ctx->uacVersion == UacVersion::UAC_2_0) {
        if (clockId == 0) {
            return AUDIO_DDK_NOT_SUPPORTED;
        }
        requestType = CTRL_REQ_IFACE_OUT;
        wIndex = (static_cast<uint16_t>(clockId) << AUDIO_CONTROL_BYTE_SHIFT) | clockAcInterface;
        length = sizeof(uint32_t);
    } else {
        if (endpoint == 0) {
            return AUDIO_DDK_NOT_SUPPORTED;
        }
        requestType = CTRL_REQ_EP_OUT;
        wIndex = endpoint;
        length = UAC1_RATE_BYTE_COUNT;
    }
    for (uint16_t byte = 0; byte < length; byte++) {
        payload[byte] = static_cast<uint8_t>(sampleRate >> (AUDIO_CONTROL_BYTE_SHIFT * byte));
    }
    uint32_t transferred = 0;
    int32_t ret = SendControlRequest(ctx, requestType, UAC_REQUEST_CUR, UAC_WVALUE_SAMPLING_FREQ, wIndex, payload,
                                     length, CONTROL_TIMEOUT_MS, transferred);
    HDF_LOGI("AudioPlayDiag rate ctx=%{public}p direction=%{public}u clock=%{public}u "
             "acIf=%{public}u ep=0x%{public}02X requestedHz=%{public}u wIndex=0x%{public}04X "
             "ret=%{public}d transferred=%{public}u expected=%{public}u",
             ctx, static_cast<unsigned int>(direction), static_cast<unsigned int>(clockId),
             static_cast<unsigned int>(clockAcInterface), static_cast<unsigned int>(endpoint), sampleRate,
             static_cast<unsigned int>(wIndex), ret, transferred, static_cast<unsigned int>(length));
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    if (transferred != length) {
        return AUDIO_DDK_IO_ERROR;
    }
    return AUDIO_DDK_SUCCESS;
}
} // 结束 Audio DDK 命名空间。
