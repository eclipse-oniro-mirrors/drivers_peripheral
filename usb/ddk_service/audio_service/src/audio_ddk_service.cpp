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

#include "audio_ddk_service.h"

#include <algorithm>
#include <cstring>
#include <new>
#include <string>
#include <vector>

#include <hdf_base.h>
#include <hdf_log.h>
#include <ipc_skeleton.h>
#include "usb_ddk_permission.h"

#ifdef __LITEOS__
#include "audio_liteos_adapter.h"
#else
#include "audio_linux_adapter.h"
#endif

#define HDF_LOG_TAG audio_ddk_service
using namespace OHOS::HDI::Usb::Ddk;
namespace OHOS {
namespace HDI {
namespace Usb {
namespace AudioDdk {
namespace V1_0 {

static const std::string PERMISSION_NAME = "ohos.permission.ACCESS_DDK_AUDIO";
static constexpr uint32_t K_MAX_WRITE_BYTES = 64 * 1024;
static constexpr uint32_t K_MAX_READ_BYTES = 512 * 1024;
static constexpr uint32_t CONTROL_REQUEST_TIMEOUT_MS = 1000;
static constexpr uint8_t MAX_AUDIO_CHANNELS = 8;
static constexpr uint8_t USB_DIRECTION_IN_MASK = 0x80;
static constexpr uint8_t USB_REQUEST_TYPE_MASK = 0x60;
static constexpr uint8_t USB_REQUEST_TYPE_VENDOR = 0x40;
#ifdef AUDIO_DDK_PCM_TRACE
static constexpr size_t PCM_DIGEST_PREFIX_BYTES = 64;
static constexpr size_t PCM_HEX_PREFIX_BYTES = 16;
static constexpr size_t PCM_HEX_SAMPLE_COLUMNS = 3;
static constexpr size_t PCM_HEX_SEPARATOR_OFFSET = 2;
static constexpr uint8_t PCM_HEX_NIBBLE_BITS = 4;
static constexpr uint8_t PCM_HEX_NIBBLE_MASK = 0x0F;
static constexpr uint32_t PCM_DIGEST_PRIME = 16777619;
static constexpr uint32_t PCM_DIGEST_INITIAL = 2166136261U;
static constexpr uint64_t PCM_DIGEST_MASK = 0xFFFFFFFFULL;
static constexpr uint32_t PCM_TRACE_INITIAL_REQUESTS = 3;

// 按统一算法计算各 IPC 与数据边界的 PCM 前缀摘要，用于核对数据传递。
struct AudioPcmPrefix {
    uint32_t digest = 0;
    uint32_t nonzero = 0;
    char hex[49] = {0};
};

static uint32_t UpdatePcmDigest(uint32_t state, const uint8_t* data, size_t length)
{
    for (size_t i = 0; i < length; i++) {
        state = static_cast<uint32_t>(((static_cast<uint64_t>(state) * PCM_DIGEST_PRIME) ^ data[i]) & PCM_DIGEST_MASK);
    }
    return state;
}

static AudioPcmPrefix GetPcmPrefix(const uint8_t* data, size_t length)
{
    AudioPcmPrefix result;
    if (data == nullptr) {
        return result;
    }
    const size_t count = std::min<size_t>(length, PCM_DIGEST_PREFIX_BYTES);
    result.digest = UpdatePcmDigest(PCM_DIGEST_INITIAL, data, count);
    for (size_t i = 0; i < count; i++) {
        if (data[i] != 0) {
            ++result.nonzero;
        }
        if (i < PCM_HEX_PREFIX_BYTES) {
            static const char digits[] = "0123456789ABCDEF";
            result.hex[i * PCM_HEX_SAMPLE_COLUMNS] = digits[data[i] >> PCM_HEX_NIBBLE_BITS];
            result.hex[i * PCM_HEX_SAMPLE_COLUMNS + 1] = digits[data[i] & PCM_HEX_NIBBLE_MASK];
            result.hex[i * PCM_HEX_SAMPLE_COLUMNS + PCM_HEX_SEPARATOR_OFFSET] = ' ';
        }
    }
    return result;
}
#endif

static bool VerifyPermission(const std::string& permissionName)
{
    return Ddk::DdkPermissionManager::VerifyPermission(permissionName);
}

// 读取 IPC 提供的真实调用方 PID，用于后续设备归属校验。
static int32_t GetCallingPid()
{
    int32_t pid = IPCSkeleton::GetCallingPid();
    if (pid <= 0) {
        HDF_LOGE("%{public}s: invalid calling pid=%{public}d", __func__, pid);
        return -1;
    }
    return pid;
}

static bool IsValidDirection(uint8_t direction)
{
    return direction == 0 || direction == 1;
}

static bool IsValidPcmFormat(AudioPcmFormat format)
{
    return format >= AUDIO_PCM_S8 && format <= AUDIO_PCM_32;
}

extern "C" AudioDdkService* AudioDdkImplGetInstance(void)
{
    std::shared_ptr<AudioOsAdapter> osAdapter;
#ifdef __LITEOS__
    osAdapter = std::make_shared<LiteOsAudioAdapter>();
#else
    osAdapter = std::make_shared<LinuxAudioOsAdapter>();
#endif
    return new (std::nothrow) AudioDdkService(osAdapter);
}

AudioDdkService::AudioDdkService(const std::shared_ptr<AudioOsAdapter>& osAdapter) : osAdapter_(osAdapter)
{
}

// HDF 初始化入口负责建立共享 USB 环境，与客户端 Init 请求分开。
int32_t AudioDdkService::InitSharedEnvironment()
{
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    int32_t ret = osAdapter_->Init();
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: osAdapter Init failed, ret=%{public}d", __func__, ret);
        return ret;
    }
    return HDF_SUCCESS;
}

// HDF 卸载入口负责回收设备与共享环境，随后才解除服务宿主关联。
int32_t AudioDdkService::ReleaseSharedEnvironment()
{
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    int32_t ret = osAdapter_->Release();
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: osAdapter Release failed, ret=%{public}d", __func__, ret);
        return ret;
    }
    return HDF_SUCCESS;
}

int32_t AudioDdkService::Init()
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        HDF_LOGE("%{public}s: no permission", __func__);
        return AUDIO_DDK_NO_PERM;
    }
    return HDF_SUCCESS;
}

int32_t AudioDdkService::Release()
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        HDF_LOGE("%{public}s: no permission", __func__);
        return AUDIO_DDK_NO_PERM;
    }
    return HDF_SUCCESS;
}

int32_t AudioDdkService::Open(uint64_t deviceId, uint8_t interfaceIndex, AudioDdkDevice& dev)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        HDF_LOGE("%{public}s: no permission", __func__);
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0) {
        return AUDIO_DDK_NO_PERM;
    }
    if (osAdapter_ == nullptr) {
        HDF_LOGE("Open: osAdapter_ is null!");
        return AUDIO_DDK_INVALID_OPERATION;
    }
    dev.busNum = static_cast<uint32_t>(deviceId >> DEVICE_ID_BUS_SHIFT);
    dev.devAddr = static_cast<uint32_t>(deviceId & 0xFFFFFFFF);
    int32_t ret = osAdapter_->OpenDevice(deviceId, interfaceIndex, pid, dev);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("Open: open device failed, ret=%{public}d", ret);
        return ret;
    }
    HDF_LOGI("Open: success.");
    return HDF_SUCCESS;
}

int32_t AudioDdkService::Close(const AudioDdkDevice& dev)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        HDF_LOGE("%{public}s: no permission", __func__);
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0) {
        return AUDIO_DDK_NO_PERM;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    int32_t ret = osAdapter_->CloseDevice(dev, pid);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("Close: close device failed, ret=%{public}d", ret);
    }
    return ret;
}

int32_t AudioDdkService::GetParams(const AudioDdkDevice& dev, std::vector<AudioParamsInfo>& list)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0) {
        return AUDIO_DDK_NO_PERM;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    AudioOsAdapter::DeviceRequest deviceRequest(*osAdapter_, dev, pid);
    int32_t ret = deviceRequest.GetResult();
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    auto linuxAdapter = osAdapter_.get();
    std::vector<AltsettingConfig> configs;
    try {
        ret = linuxAdapter->GetParamsList(deviceRequest.GetContext(), configs);
    } catch (const std::bad_alloc&) {
        return AUDIO_DDK_MEMORY_ERROR;
    }
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    if (configs.empty()) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    list.clear();
    try {
        for (const auto& cfg : configs) {
            AudioParamsInfo info;
            info.sampleRate = cfg.sampleRate;
            info.channels = cfg.channels;
            info.format = cfg.format;
            info.direction = cfg.isInput ? 1 : 0;
            info.endpoint = cfg.endpoint;
            info.maxPacketSize = cfg.maxPacketSize;
            list.push_back(info);
        }
    } catch (const std::bad_alloc&) {
        list.clear();
        return AUDIO_DDK_MEMORY_ERROR;
    }
    return HDF_SUCCESS;
}

int32_t AudioDdkService::SetParams(const AudioDdkDevice& dev, const AudioParamsInfo& params)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0) {
        return AUDIO_DDK_NO_PERM;
    }
    if (params.sampleRate == 0 || params.channels == 0 || params.channels > MAX_AUDIO_CHANNELS ||
        !IsValidDirection(params.direction) || !IsValidPcmFormat(params.format) || params.endpoint == 0) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    AudioOsAdapter::DeviceRequest deviceRequest(*osAdapter_, dev, pid);
    int32_t ret = deviceRequest.GetResult();
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    auto linuxAdapter = osAdapter_.get();
    return linuxAdapter->SetAudioParams(deviceRequest.GetContext(), params);
}

int32_t AudioDdkService::SetVolume(const AudioDdkDevice& dev, uint8_t direction, uint8_t channel, int16_t volume)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0 || !IsValidDirection(direction)) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    AudioOsAdapter::DeviceRequest deviceRequest(*osAdapter_, dev, pid);
    int32_t ret = deviceRequest.GetResult();
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    auto linuxAdapter = osAdapter_.get();
    return linuxAdapter->SetVolume(deviceRequest.GetContext(), direction, channel, volume);
}

int32_t AudioDdkService::GetVolume(const AudioDdkDevice& dev, uint8_t direction, uint8_t channel, int16_t& volume)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0 || !IsValidDirection(direction)) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    AudioOsAdapter::DeviceRequest deviceRequest(*osAdapter_, dev, pid);
    int32_t ret = deviceRequest.GetResult();
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    auto linuxAdapter = osAdapter_.get();
    return linuxAdapter->GetVolume(deviceRequest.GetContext(), direction, channel, volume);
}

int32_t AudioDdkService::SetMute(const AudioDdkDevice& dev, uint8_t direction, uint8_t channel, bool mute)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0 || !IsValidDirection(direction)) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    AudioOsAdapter::DeviceRequest deviceRequest(*osAdapter_, dev, pid);
    int32_t ret = deviceRequest.GetResult();
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    auto linuxAdapter = osAdapter_.get();
    return linuxAdapter->SetMute(deviceRequest.GetContext(), direction, channel, mute);
}

int32_t AudioDdkService::GetMute(const AudioDdkDevice& dev, uint8_t direction, uint8_t channel, bool& mute)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0 || !IsValidDirection(direction)) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    AudioOsAdapter::DeviceRequest deviceRequest(*osAdapter_, dev, pid);
    int32_t ret = deviceRequest.GetResult();
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    auto linuxAdapter = osAdapter_.get();
    return linuxAdapter->GetMute(deviceRequest.GetContext(), direction, channel, mute);
}

int32_t AudioDdkService::GetVolumeRange(const AudioDdkDevice& dev, uint8_t direction, uint8_t channel,
                                        AudioVolumeRange& range)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0 || !IsValidDirection(direction)) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    AudioOsAdapter::DeviceRequest deviceRequest(*osAdapter_, dev, pid);
    int32_t ret = deviceRequest.GetResult();
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    auto linuxAdapter = osAdapter_.get();
    return linuxAdapter->GetVolumeRange(deviceRequest.GetContext(), direction, channel, range);
}

int32_t AudioDdkService::GetControlCapabilities(const AudioDdkDevice& dev, uint8_t direction, uint8_t channel,
                                                AudioControlCapabilities& capabilities)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0 || !IsValidDirection(direction)) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    AudioOsAdapter::DeviceRequest deviceRequest(*osAdapter_, dev, pid);
    int32_t ret = deviceRequest.GetResult();
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    auto linuxAdapter = osAdapter_.get();
    return linuxAdapter->GetControlCapabilities(deviceRequest.GetContext(), direction, channel, capabilities);
}

int32_t AudioDdkService::StartPlay(const AudioDdkDevice& dev)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0) {
        return AUDIO_DDK_NO_PERM;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    AudioOsAdapter::DeviceRequest deviceRequest(*osAdapter_, dev, pid);
    int32_t ret = deviceRequest.GetResult();
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    auto linuxAdapter = osAdapter_.get();
    return linuxAdapter->StartPlayStream(deviceRequest.GetContext());
}

int32_t AudioDdkService::StopPlay(const AudioDdkDevice& dev)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0) {
        return AUDIO_DDK_NO_PERM;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    AudioOsAdapter::DeviceRequest deviceRequest(*osAdapter_, dev, pid);
    int32_t ret = deviceRequest.GetResult();
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    auto linuxAdapter = osAdapter_.get();
    return linuxAdapter->StopPlayStream(deviceRequest.GetContext());
}

int32_t AudioDdkService::Drain(const AudioDdkDevice& dev, uint8_t direction)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0 || !IsValidDirection(direction)) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    AudioOsAdapter::DeviceRequest deviceRequest(*osAdapter_, dev, pid);
    int32_t ret = deviceRequest.GetResult();
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    auto linuxAdapter = osAdapter_.get();
    return linuxAdapter->DrainStream(deviceRequest.GetContext(), direction);
}

int32_t AudioDdkService::Flush(const AudioDdkDevice& dev, uint8_t direction)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0 || !IsValidDirection(direction)) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    AudioOsAdapter::DeviceRequest deviceRequest(*osAdapter_, dev, pid);
    int32_t ret = deviceRequest.GetResult();
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    auto linuxAdapter = osAdapter_.get();
    return linuxAdapter->FlushStream(deviceRequest.GetContext(), direction);
}

int32_t AudioDdkService::StartCaptureRead(const AudioDdkDevice& dev)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0 || osAdapter_ == nullptr) {
        return pid <= 0 ? AUDIO_DDK_NO_PERM : AUDIO_DDK_INVALID_OPERATION;
    }
    AudioOsAdapter::DeviceRequest request(*osAdapter_, dev, pid);
    if (request.GetResult() != AUDIO_DDK_SUCCESS) {
        return request.GetResult();
    }
    return osAdapter_->StartCaptureStream(request.GetContext());
}

int32_t AudioDdkService::ReadCaptureWait(const AudioDdkDevice& dev, uint32_t len, bool drain,
    uint64_t generation, std::vector<uint8_t>& data, bool& overflow, uint32_t& state,
    uint64_t& nextGeneration)
{
    data.clear();
    overflow = false;
    state = CAPTURE_READ_STOPPED;
    nextGeneration = generation;
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0 || osAdapter_ == nullptr) {
        return pid <= 0 ? AUDIO_DDK_NO_PERM : AUDIO_DDK_INVALID_OPERATION;
    }
    if (len == 0) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    try {
        data.resize(std::min(len, K_MAX_READ_BYTES));
    } catch (const std::bad_alloc&) {
        return AUDIO_DDK_MEMORY_ERROR;
    }
    uint32_t actual = 0;
    int32_t ret = osAdapter_->ReadCaptureWait(dev, pid, data.data(), static_cast<uint32_t>(data.size()),
        actual, overflow, drain, generation, state, nextGeneration);
    if (actual > data.size()) {
        data.clear();
        return AUDIO_DDK_SERVICE_ERROR;
    }
    data.resize(ret == AUDIO_DDK_SUCCESS ? actual : 0);
    return ret;
}

int32_t AudioDdkService::StopCapture(const AudioDdkDevice& dev)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0) {
        return AUDIO_DDK_NO_PERM;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    AudioOsAdapter::DeviceRequest deviceRequest(*osAdapter_, dev, pid);
    int32_t ret = deviceRequest.GetResult();
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    auto linuxAdapter = osAdapter_.get();
    return linuxAdapter->StopCaptureStream(deviceRequest.GetContext());
}

#ifdef AUDIO_DDK_PCM_TRACE
#ifndef __LITEOS__
// 记录服务端写入返回值和实际接收长度。
static void LogServiceWriteResult(AudioDeviceContext* traceContext, uint64_t traceSeq, int32_t ret, uint32_t actualLen)
{
    if (traceSeq < PCM_TRACE_INITIAL_REQUESTS || ret != AUDIO_DDK_SUCCESS) {
        HDF_LOGI("AudioPcmTrace service-result ctx=%{public}p seq=%{public}llu ret=%{public}d "
                 "accepted=%{public}u",
                 traceContext, static_cast<unsigned long long>(traceSeq), ret, actualLen);
    }
}
#endif
#endif
int32_t AudioDdkService::Write(const AudioDdkDevice& dev, const std::vector<uint8_t>& data, uint32_t len,
                               int32_t& writtenLen)
{
    writtenLen = 0;
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0) {
        return AUDIO_DDK_NO_PERM;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    if (len == 0 || data.empty() || data.size() > K_MAX_WRITE_BYTES) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    AudioOsAdapter::DeviceRequest deviceRequest(*osAdapter_, dev, pid);
    int32_t ret = deviceRequest.GetResult();
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
#ifdef AUDIO_DDK_PCM_TRACE
#ifndef __LITEOS__
    auto* traceContext = deviceRequest.GetContext();
    const uint64_t traceSeq = traceContext->playDiagnostics.serviceWrites.fetch_add(1);
    if (traceSeq < PCM_TRACE_INITIAL_REQUESTS) {
        const auto prefix = GetPcmPrefix(data.data(), data.size());
        HDF_LOGI("AudioPcmTrace service-recv bus=%{public}u addr=%{public}u ctx=%{public}p "
                 "round=%{public}llu seq=%{public}llu requested=%{public}u buffer=%{public}llu "
                 "digest64=0x%{public}08X nonzero64=%{public}u head16=%{public}s",
                 dev.busNum, dev.devAddr, traceContext,
                 static_cast<unsigned long long>(traceContext->playDiagnostics.traceRound.load()),
                 static_cast<unsigned long long>(traceSeq), len, static_cast<unsigned long long>(data.size()),
                 prefix.digest, prefix.nonzero, prefix.hex);
    }
#endif
#endif
    auto linuxAdapter = osAdapter_.get();
    uint32_t actualLen = 0;
    ret = linuxAdapter->Write(deviceRequest.GetContext(), data.data(), static_cast<uint32_t>(data.size()), len,
                              &actualLen);
#ifdef AUDIO_DDK_PCM_TRACE
#ifndef __LITEOS__
    LogServiceWriteResult(traceContext, traceSeq, ret, actualLen);
#endif
#endif
    if (ret == AUDIO_DDK_SUCCESS && actualLen > data.size()) {
        return AUDIO_DDK_SERVICE_ERROR;
    }
    writtenLen = static_cast<int32_t>(actualLen);
    return ret;
}

int32_t AudioDdkService::Read(const AudioDdkDevice& dev, std::vector<uint8_t>& data, uint32_t len, int32_t& readLen,
                              bool& overflow)
{
    readLen = 0;
    overflow = false;
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0) {
        return AUDIO_DDK_NO_PERM;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    if (len == 0) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    uint32_t readSize = std::min(len, K_MAX_READ_BYTES);
    std::vector<uint8_t> buffer;
    try {
        buffer.resize(readSize);
    } catch (const std::bad_alloc&) {
        return AUDIO_DDK_MEMORY_ERROR;
    }
    AudioOsAdapter::DeviceRequest deviceRequest(*osAdapter_, dev, pid);
    int32_t ret = deviceRequest.GetResult();
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    auto linuxAdapter = osAdapter_.get();
    uint32_t actualLen = 0;
    ret = linuxAdapter->Read(deviceRequest.GetContext(), buffer.data(), readSize, &actualLen, overflow);
    if (ret == AUDIO_DDK_SUCCESS && actualLen > buffer.size()) {
        return AUDIO_DDK_SERVICE_ERROR;
    }
    readLen = static_cast<int32_t>(actualLen);
    if (ret == AUDIO_DDK_SUCCESS && actualLen > 0) {
        try {
            data.assign(buffer.begin(), buffer.begin() + actualLen);
        } catch (const std::bad_alloc&) {
            return AUDIO_DDK_MEMORY_ERROR;
        }
    } else {
        data.clear();
    }
    return ret;
}

// 按设备实际响应长度交付控制请求的输入数据。
static int32_t CopyControlResponse(std::vector<uint8_t>& buffer, uint32_t transferred, std::vector<uint8_t>& output)
{
    if (transferred > buffer.size()) {
        return AUDIO_DDK_SERVICE_ERROR;
    }
    buffer.resize(transferred);
    try {
        output.assign(buffer.begin(), buffer.end());
    } catch (const std::bad_alloc&) {
        return AUDIO_DDK_MEMORY_ERROR;
    }
    return HDF_SUCCESS;
}

int32_t AudioDdkService::SendVendorRequest(const AudioDdkDevice& dev, uint8_t requestType, uint8_t request,
                                           uint16_t value, uint16_t index, const std::vector<uint8_t>& data,
                                           uint32_t dataLen, std::vector<uint8_t>& rxData, uint32_t& transferred)
{
    transferred = 0;
    rxData.clear();
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0) {
        return AUDIO_DDK_NO_PERM;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    if ((requestType & USB_REQUEST_TYPE_MASK) != USB_REQUEST_TYPE_VENDOR) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    if (dataLen > kMaxControlTransferSize) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    bool isIn = (requestType & USB_DIRECTION_IN_MASK) != 0;
    if (!isIn && data.size() < dataLen) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    std::vector<uint8_t> rxBuffer;
    if (isIn && dataLen > 0) {
        try {
            rxBuffer.resize(dataLen);
        } catch (const std::bad_alloc&) {
            return AUDIO_DDK_MEMORY_ERROR;
        }
    }
    uint8_t* dataPtr = isIn ? (rxBuffer.empty() ? nullptr : rxBuffer.data())
                            : (dataLen > 0 ? const_cast<uint8_t*>(data.data()) : nullptr);
    AudioOsAdapter::DeviceRequest deviceRequest(*osAdapter_, dev, pid);
    int32_t ret = deviceRequest.GetResult();
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    auto linuxAdapter = osAdapter_.get();
    ret = linuxAdapter->SendControlRequest(deviceRequest.GetContext(), requestType, request, value, index, dataPtr,
                                           static_cast<uint16_t>(dataLen), CONTROL_REQUEST_TIMEOUT_MS, transferred);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    if (isIn) {
        return CopyControlResponse(rxBuffer, transferred, rxData);
    }
    return HDF_SUCCESS;
}

int32_t AudioDdkService::GetClockSources(const AudioDdkDevice& dev, std::vector<AudioClockSourceInfo>& clockSources)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0) {
        return AUDIO_DDK_NO_PERM;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    AudioOsAdapter::DeviceRequest deviceRequest(*osAdapter_, dev, pid);
    int32_t ret = deviceRequest.GetResult();
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    auto linuxAdapter = osAdapter_.get();
    std::vector<ClockSourceInfo> sources;
    try {
        ret = linuxAdapter->GetClockSources(deviceRequest.GetContext(), sources);
    } catch (const std::bad_alloc&) {
        return AUDIO_DDK_MEMORY_ERROR;
    }
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    clockSources.clear();
    try {
        for (const auto& source : sources) {
            AudioClockSourceInfo info;
            info.clockId = source.clockId;
            info.controls = source.controls;
            std::vector<uint8_t> name(source.clockName.begin(), source.clockName.end());
            info.clockName = name;
            clockSources.push_back(info);
        }
    } catch (const std::bad_alloc&) {
        clockSources.clear();
        return AUDIO_DDK_MEMORY_ERROR;
    }
    return HDF_SUCCESS;
}

int32_t AudioDdkService::SetClockSource(const AudioDdkDevice& dev, uint8_t clockId)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return AUDIO_DDK_NO_PERM;
    }
    int32_t pid = GetCallingPid();
    if (pid <= 0) {
        return AUDIO_DDK_NO_PERM;
    }
    if (osAdapter_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    AudioOsAdapter::DeviceRequest deviceRequest(*osAdapter_, dev, pid);
    int32_t ret = deviceRequest.GetResult();
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    auto linuxAdapter = osAdapter_.get();
    return linuxAdapter->SetClockSource(deviceRequest.GetContext(), clockId);
}

} // 结束 V1_0 命名空间。
} // 结束 AudioDdk 命名空间。
} // 结束 Usb 命名空间。
} // 结束 HDI 命名空间。
} // 结束 OHOS 命名空间。
