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

// Linux 适配层主体：设备生命周期、接口申请、参数配置和资源回收。

size_t RingBuffer::Write(const uint8_t* data, size_t len)
{
    std::lock_guard<std::mutex> lock(mutex_);
    size_t available = AvailableToWriteLocked();
    size_t toWrite = std::min(len, available);
    for (size_t i = 0; i < toWrite; i++) {
        buffer_[(writePos_ + i) % capacity_] = data[i];
    }
    writePos_ = (writePos_ + toWrite) % capacity_;
    return toWrite;
}

size_t RingBuffer::Read(uint8_t* data, size_t len)
{
    std::lock_guard<std::mutex> lock(mutex_);
    size_t available = AvailableToReadLocked();
    size_t toRead = std::min(len, available);
    for (size_t i = 0; i < toRead; i++) {
        data[i] = buffer_[(readPos_ + i) % capacity_];
    }
    readPos_ = (readPos_ + toRead) % capacity_;
    return toRead;
}

size_t RingBuffer::Peek(uint8_t* data, size_t len)
{
    std::lock_guard<std::mutex> lock(mutex_);
    size_t available = AvailableToReadLocked();
    size_t toPeek = std::min(len, available);
    for (size_t i = 0; i < toPeek; i++) {
        data[i] = buffer_[(readPos_ + i) % capacity_];
    }
    return toPeek;
}

size_t RingBuffer::AvailableToRead() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return AvailableToReadLocked();
}

size_t RingBuffer::AvailableToWrite() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return AvailableToWriteLocked();
}

void RingBuffer::Clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
    readPos_ = 0;
    writePos_ = 0;
}

void RingBuffer::Resize(size_t newCapacity)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (newCapacity <= capacity_) {
        return;
    }
    size_t available = AvailableToReadLocked();
    std::vector<uint8_t> newBuffer(newCapacity, 0);
    for (size_t i = 0; i < available; i++) {
        newBuffer[i] = buffer_[(readPos_ + i) % capacity_];
    }
    buffer_.swap(newBuffer);
    capacity_ = newCapacity;
    readPos_ = 0;
    writePos_ = available;
}

namespace AudioAdapterInternal {
size_t CalcRingBufferSize(uint32_t sampleRate, uint8_t channels, AudioPcmFormat format)
{
    uint32_t frameBytes = AudioPcmFrameBytes(channels, format);
    if (sampleRate == 0 || frameBytes == 0) {
        return RING_BUFFER_MIN_SIZE;
    }
    uint64_t bytesPerSec = static_cast<uint64_t>(sampleRate) * frameBytes;
    uint64_t want = bytesPerSec * RING_BUFFER_TARGET_MS / MILLISECONDS_PER_SECOND;
    want = std::max<uint64_t>(want, RING_BUFFER_MIN_SIZE);
    want = std::min<uint64_t>(want, RING_BUFFER_MAX_SIZE);
    return AlignFrameBytes(static_cast<uint32_t>(want), frameBytes);
}
}

namespace AudioAdapterInternal {
void RequestStreamStop(AudioDeviceContext& ctx, bool isPlay)
{
    std::lock_guard<std::mutex> lock(ctx.streamSubmitMutex);
    if (isPlay) {
        ctx.isPlaying = false;
        ctx.playbackDone = true;
    } else {
        std::lock_guard<std::mutex> captureLock(ctx.captureDeliveryMutex);
        ctx.isCapturing = false;
        ctx.captureDone = true;
    }
    ctx.streamStopCv.notify_all();
    ctx.captureDeliveryCv.notify_all();
}
}

namespace AudioAdapterInternal {
void SetPlayPending(AudioDeviceContext* ctx, size_t pending)
{
    std::lock_guard<std::mutex> lock(ctx->playPendingMutex);
    ctx->playBusinessPending = pending;
}
}

namespace AudioAdapterInternal {
void ResetPlayPendingFromBuffer(AudioDeviceContext* ctx)
{
    size_t retryBytes = 0;
    {
        std::lock_guard<std::mutex> retryLock(ctx->playRetryMutex);
        retryBytes = ctx->playPendingPcm.size();
    }
    std::lock_guard<std::mutex> lock(ctx->playPendingMutex);
    ctx->playBusinessPending = retryBytes + ctx->playBuffer->AvailableToRead();
}
}

namespace AudioAdapterInternal {
size_t CompletePlayPending(AudioDeviceContext* ctx, size_t business)
{
    std::lock_guard<std::mutex> lock(ctx->playPendingMutex);
    size_t pending = ctx->playBusinessPending.load();
    if (business > pending) {
        pending = 0;
    } else {
        pending -= business;
    }
    ctx->playBusinessPending = pending;
    return pending;
}
}

namespace AudioAdapterInternal {
void ResetFeedbackRate(AudioDeviceContext* ctx)
{
    ctx->playFeedbackValid = false;
    ctx->playFeedbackRateQ16 = 0;
    std::lock_guard<std::mutex> lock(ctx->playRateMutex);
    ctx->playFeedbackAccumQ16 = 0;
}
}

namespace AudioAdapterInternal {
void MarkStreamError(AudioDeviceContext* ctx, bool isPlay, int32_t error)
{
    if (ctx == nullptr) {
        return;
    }
    if (isPlay) {
        ctx->playError.store(error);
        ctx->isPlaying = false;
        ctx->playDraining = false;
        {
            std::lock_guard<std::recursive_mutex> feedbackLock(ctx->feedbackSubmitMutex);
            ctx->playFeedbackActive = false;
            if (ctx->playFeedbackTransfer != nullptr) {
                (void)libusb_cancel_transfer(ctx->playFeedbackTransfer);
            }
            ResetFeedbackRate(ctx);
        }
    } else {
        std::lock_guard<std::mutex> lock(ctx->captureDeliveryMutex);
        ctx->captureError.store(error);
        ctx->isCapturing = false;
    }
    ctx->streamStopCv.notify_all();
    ctx->captureDeliveryCv.notify_all();
}
}

namespace AudioAdapterInternal {
bool StopFeedback(AudioDeviceContext* ctx, const std::chrono::steady_clock::time_point& deadline)
{
    if (ctx == nullptr) {
        return true;
    }
    {
        std::lock_guard<std::recursive_mutex> lock(ctx->feedbackSubmitMutex);
        ctx->playFeedbackActive = false;
        if (ctx->playFeedbackTransfer != nullptr) {
            (void)libusb_cancel_transfer(ctx->playFeedbackTransfer);
        }
    }
    std::unique_lock<std::mutex> lock(ctx->streamStopMutex);
    bool done = ctx->streamStopCv.wait_until(
        lock, deadline, [ctx]() { return ctx->feedbackCbActive.load() == 0 && ctx->feedbackInflight.load() == 0; });
    if (done) {
        ResetFeedbackRate(ctx);
    }
    return done;
}
}

LinuxAudioOsAdapter::LinuxAudioOsAdapter() : ctx_(nullptr), eventDone_(false)
{
}

LinuxAudioOsAdapter::~LinuxAudioOsAdapter()
{
    Release();
}

uint64_t LinuxAudioOsAdapter::GetDeviceId(const AudioDdkDevice& dev)
{
    return (static_cast<uint64_t>(dev.busNum) << DEVICE_ID_BUS_SHIFT) | dev.devAddr;
}

int32_t LinuxAudioOsAdapter::Init()
{
    {
        std::lock_guard<std::recursive_mutex> lock(ctxMutex_);
        if (ctx_ != nullptr && eventThread_.joinable() && !eventDone_.load()) {
            return AUDIO_DDK_SUCCESS;
        }
    }
    if (ctx_ != nullptr) {
        int32_t ret = Release();
        if (ret != AUDIO_DDK_SUCCESS) {
            return ret;
        }
    }
    std::lock_guard<std::recursive_mutex> lock(ctxMutex_);
    int ret = libusb_init(&ctx_);
    if (ret < 0) {
        HDF_LOGE("%{public}s: libusb_init failed: %{public}s", __func__, libusb_error_name(ret));
        return AUDIO_DDK_IO_ERROR;
    }
    eventDone_ = false;
    try {
        eventThread_ = std::thread(&LinuxAudioOsAdapter::EventThread, this);
    } catch (const std::system_error& e) {
        HDF_LOGE("%{public}s: create event thread failed: %{public}s", __func__, e.what());
        libusb_exit(ctx_);
        ctx_ = nullptr;
        return AUDIO_DDK_IO_ERROR;
    }
    libusb_set_option(ctx_, LIBUSB_OPTION_LOG_LEVEL, LIBUSB_LOG_LEVEL_INFO);
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::Release()
{
    std::vector<std::shared_ptr<AudioDeviceEntry>> entries;
    {
        std::lock_guard<std::mutex> lock(deviceTableMutex_);
        for (auto& pair : deviceTable_) {
            if (pair.second != nullptr) {
                entries.push_back(pair.second);
            }
        }
    }
    for (auto& entry : entries) {
        AudioDeviceContext* ctx = entry != nullptr ? entry->ctx : nullptr;
        if (ctx != nullptr) {
            RequestStreamStop(*ctx, true);
            RequestStreamStop(*ctx, false);
        }
    }
    bool closeFailed = false;
    for (auto& entry : entries) {
        int32_t ret = CloseDeviceInternal(entry, true);
        if (ret != AUDIO_DDK_SUCCESS) {
            closeFailed = true;
            HDF_LOGE("Release close deviceId=%{public}016" PRIX64 " failed, ret=%{public}d", entry->deviceId, ret);
        }
    }
    if (closeFailed) {
        // 保留设备表、事件线程和 libusb 上下文，供后续 Release 重试；
        // 设备上下文仍存活时拆除共享环境，会导致回调访问已释放状态。
        return AUDIO_DDK_IO_ERROR;
    }
    {
        std::lock_guard<std::mutex> lock(deviceTableMutex_);
        deviceTable_.clear();
    }
    eventDone_ = true;
    if (eventThread_.joinable()) {
        eventThread_.join();
    }
    std::lock_guard<std::recursive_mutex> lock(ctxMutex_);
    if (ctx_ != nullptr) {
        libusb_exit(ctx_);
        ctx_ = nullptr;
    }
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::FindUsbDevice(uint64_t deviceId, libusb_device** usbDev)
{
    if (usbDev == nullptr) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    *usbDev = nullptr;
    uint32_t busNum = GetBusNum(deviceId);
    uint32_t devAddr = GetDevAddr(deviceId);
    std::lock_guard<std::recursive_mutex> lock(ctxMutex_);
    if (ctx_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    libusb_device** list = nullptr;
    ssize_t count = libusb_get_device_list(ctx_, &list);
    if (count < 0) {
        return AUDIO_DDK_IO_ERROR;
    }
    for (ssize_t i = 0; i < count; i++) {
        libusb_device* dev = list[i];
        if (libusb_get_bus_number(dev) == busNum && libusb_get_device_address(dev) == devAddr) {
            *usbDev = dev;
            libusb_ref_device(*usbDev);
            break;
        }
    }
    libusb_free_device_list(list, 1);
    return *usbDev == nullptr ? AUDIO_DDK_DEVICE_NOT_FOUND : AUDIO_DDK_SUCCESS;
}

namespace AudioAdapterInternal {
void ReleaseClaimedInterfacesAndClose(AudioDeviceContext* ctx)
{
    if (ctx == nullptr) {
        return;
    }
    if (ctx->handle == nullptr) {
        ctx->claimedInterfaces.clear();
        ctx->detachedInterfaces.clear();
        return;
    }
    for (int ifaceIdx : ctx->claimedInterfaces) {
        int ret = libusb_release_interface(ctx->handle, ifaceIdx);
        if (ret < 0) {
            HDF_LOGW("%{public}s: release interface %{public}d failed: %{public}s", __func__, ifaceIdx,
                     libusb_error_name(ret));
        }
    }
    ctx->claimedInterfaces.clear();
    for (int ifaceIdx : ctx->detachedInterfaces) {
        int ret = libusb_attach_kernel_driver(ctx->handle, ifaceIdx);
        if (ret < 0 && ret != LIBUSB_ERROR_NOT_FOUND) {
            HDF_LOGW("%{public}s: attach interface %{public}d failed: %{public}s", __func__, ifaceIdx,
                     libusb_error_name(ret));
        }
    }
    ctx->detachedInterfaces.clear();
    libusb_close(ctx->handle);
    ctx->handle = nullptr;
}
}

namespace AudioAdapterInternal {
void CleanupFailedOpen(AudioDeviceContext* ctx)
{
    if (ctx == nullptr) {
        return;
    }
    ReleaseClaimedInterfacesAndClose(ctx);
    delete ctx;
}
}

namespace AudioAdapterInternal {
bool ContainsInterface(const std::vector<int>& interfaces, int interfaceIndex)
{
    return std::find(interfaces.begin(), interfaces.end(), interfaceIndex) != interfaces.end();
}
}

namespace AudioAdapterInternal {
// 记录数据端点与终端连接，并保留首个发现的流资源。
void DiscoverAudioEndpoint(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc,
                           const libusb_endpoint_descriptor* ep)
{
    uint8_t link = GetTerminalLinkFromAs(desc);
    bool isInput = (ep->bEndpointAddress & AUDIO_ENDPOINT_INPUT_MASK) != 0;
    uint8_t& terminal = isInput ? ctx->captureTerminalLink : ctx->playTerminalLink;
    bool& ambiguous = isInput ? ctx->capturePathAmbiguous : ctx->playPathAmbiguous;
    if (terminal == 0) {
        terminal = link;
    } else if (link != 0 && terminal != link) {
        ambiguous = true;
    }
    uint8_t& endpoint = isInput ? ctx->deviceInfo.captureEndpoint : ctx->deviceInfo.playEndpoint;
    if (endpoint != 0) {
        return;
    }
    endpoint = ep->bEndpointAddress;
    if (isInput) {
        ctx->captureInterfaceIndex = desc->bInterfaceNumber;
        ctx->captureAltsetting = desc->bAlternateSetting;
    } else {
        ctx->playInterfaceIndex = desc->bInterfaceNumber;
        ctx->playAltsetting = desc->bAlternateSetting;
    }
}
}

namespace AudioAdapterInternal {
void DiscoverAudioPaths(AudioDeviceContext* ctx, const libusb_interface_descriptor* desc)
{
    for (int epIdx = 0; epIdx < desc->bNumEndpoints; epIdx++) {
        const libusb_endpoint_descriptor* ep = &desc->endpoint[epIdx];
        if ((ep->bmAttributes & AUDIO_ENDPOINT_TRANSFER_MASK) != LIBUSB_TRANSFER_TYPE_ISOCHRONOUS) {
            continue;
        }
        if (((ep->bmAttributes >> AUDIO_ENDPOINT_USAGE_SHIFT) & AUDIO_ENDPOINT_USAGE_MASK) ==
            AUDIO_ENDPOINT_FEEDBACK_USAGE) {
            continue;
        }
        DiscoverAudioEndpoint(ctx, desc, ep);
    }
}
}

namespace AudioAdapterInternal {
int32_t ParseAudioAltsettings(AudioDeviceContext* ctx, const libusb_config_descriptor* config, bool discoverPaths)
{
    for (uint8_t ifaceIdx = 0; ifaceIdx < config->bNumInterfaces; ifaceIdx++) {
        const libusb_interface* iface = &config->interface[ifaceIdx];
        for (int altIdx = 0; altIdx < iface->num_altsetting; altIdx++) {
            const libusb_interface_descriptor* desc = &iface->altsetting[altIdx];
            if (desc->bInterfaceClass != USB_CLASS_AUDIO || desc->bInterfaceSubClass != USB_SUBCLASS_AUDIOSTREAMING) {
                continue;
            }
            if (!ContainsInterface(ctx->audioInterfaceNumbers, desc->bInterfaceNumber)) {
                ctx->audioInterfaceNumbers.push_back(desc->bInterfaceNumber);
            }
            if (discoverPaths) {
                DiscoverAudioPaths(ctx, desc);
            }
            bool malformed = false;
            int32_t queryError = AUDIO_DDK_SUCCESS;
            ParseAsInterface(ctx, desc, malformed, queryError);
            if (queryError != AUDIO_DDK_SUCCESS) {
                return queryError;
            }
            if (malformed) {
                ctx->asParseError = true;
            }
        }
    }
    return AUDIO_DDK_SUCCESS;
}
}

namespace AudioAdapterInternal {
void DiscoverCapabilityTerminals(AudioDeviceContext* ctx)
{
    for (const auto& cfg : ctx->capsTable) {
        if (!cfg.isInput) {
            if (ctx->playTerminalLink == 0) {
                ctx->playTerminalLink = cfg.terminalLink;
                ctx->playClockId = cfg.clockId;
            }
        } else if (ctx->captureTerminalLink == 0) {
            ctx->captureTerminalLink = cfg.terminalLink;
            ctx->captureClockId = cfg.clockId;
        }
    }
}
}

int32_t LinuxAudioOsAdapter::EnumerateAltsettings(AudioDeviceContext* ctx, bool discoverPaths)
{
    libusb_device* dev = libusb_get_device(ctx->handle);
    if (dev == nullptr) {
        return AUDIO_DDK_IO_ERROR;
    }
    libusb_config_descriptor* config = nullptr;
    int ret = libusb_get_config_descriptor(dev, 0, &config);
    if (ret < 0 || config == nullptr) {
        return AUDIO_DDK_IO_ERROR;
    }
    ParseAcEntities(ctx, config);
    if (ctx->acParseError) {
        libusb_free_config_descriptor(config);
        return AUDIO_DDK_IO_ERROR;
    }
    if (ctx->uacVersion == UacVersion::UAC_UNKNOWN) {
        libusb_free_config_descriptor(config);
        BuildCleanCapsTable(ctx);
        return AUDIO_DDK_SUCCESS;
    }
    ctx->altsettings.clear();
    ctx->capsTable.clear();
    ctx->audioInterfaceNumbers.clear();
    ctx->asParseError = false;
    if (discoverPaths) {
        ctx->deviceInfo.playEndpoint = 0;
        ctx->deviceInfo.captureEndpoint = 0;
    }
    int32_t parseRet = ParseAudioAltsettings(ctx, config, discoverPaths);
    libusb_free_config_descriptor(config);
    if (parseRet != AUDIO_DDK_SUCCESS) {
        return parseRet;
    }
    if (ctx->asParseError) {
        return AUDIO_DDK_IO_ERROR;
    }
    BuildCleanCapsTable(ctx);
    if (discoverPaths) {
        DiscoverCapabilityTerminals(ctx);
    }
    return AUDIO_DDK_SUCCESS;
}

namespace AudioAdapterInternal {
int32_t ClaimInitialAudioInterface(AudioDeviceContext* ctx, uint8_t interfaceIndex)
{
    int ret = libusb_detach_kernel_driver(ctx->handle, interfaceIndex);
    if (ret == 0) {
        ctx->detachedInterfaces.push_back(interfaceIndex);
    } else if (ret != LIBUSB_ERROR_NOT_FOUND) {
        HDF_LOGW("%{public}s: detach kernel driver failed: %{public}s", "FindAndOpenDevice", libusb_error_name(ret));
    }
    ret = libusb_claim_interface(ctx->handle, interfaceIndex);
    if (ret < 0) {
        CleanupFailedOpen(ctx);
        return AUDIO_DDK_IO_ERROR;
    }
    ctx->claimedInterfaces.push_back(interfaceIndex);
    return AUDIO_DDK_SUCCESS;
}
}

int32_t LinuxAudioOsAdapter::FindAndOpenDevice(uint64_t deviceId, uint8_t interfaceIndex, AudioDeviceContext*& ctx)
{
    ctx = nullptr;
    if (ctx_ == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    libusb_device* usbDev = nullptr;
    int32_t ret = FindUsbDevice(deviceId, &usbDev);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    try {
        ctx = new (std::nothrow) AudioDeviceContext();
    } catch (const std::bad_alloc&) {
        ctx = nullptr;
    }
    if (ctx == nullptr || ctx->playBuffer == nullptr || ctx->captureBuffer == nullptr) {
        libusb_unref_device(usbDev);
        delete ctx;
        return AUDIO_DDK_MEMORY_ERROR;
    }
    ctx->deviceId = deviceId;
    int openRet = libusb_open(usbDev, &ctx->handle);
    libusb_unref_device(usbDev);
    if (openRet < 0) {
        int32_t result = openRet == LIBUSB_ERROR_NO_DEVICE ? AUDIO_DDK_DEVICE_NOT_FOUND : AUDIO_DDK_IO_ERROR;
        delete ctx;
        return result;
    }
    ret = ClaimInitialAudioInterface(ctx, interfaceIndex);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    try {
        ret = EnumerateAltsettings(ctx);
    } catch (const std::bad_alloc&) {
        CleanupFailedOpen(ctx);
        return AUDIO_DDK_MEMORY_ERROR;
    }
    if (ret != AUDIO_DDK_SUCCESS) {
        CleanupFailedOpen(ctx);
        return ret;
    }
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::AcquireDevice(const AudioDdkDevice& dev, int32_t pid, AudioDeviceContext*& ctx)
{
    std::lock_guard<std::mutex> lock(deviceTableMutex_);
    auto it = deviceTable_.find(GetDeviceId(dev));
    if (it == deviceTable_.end() || it->second->pid != pid) {
        return AUDIO_DDK_DEVICE_NOT_FOUND;
    }
    if (it->second->state != AudioDeviceState::OPENED || it->second->ctx == nullptr) {
        return AUDIO_DDK_INVALID_OPERATION;
    }
    ctx = it->second->ctx;
    return AUDIO_DDK_SUCCESS;
}

void LinuxAudioOsAdapter::FailOpenEntry(const std::shared_ptr<AudioDeviceEntry>& entry)
{
    if (entry == nullptr) {
        return;
    }
    std::lock_guard<std::mutex> lock(deviceTableMutex_);
    entry->state = AudioDeviceState::FAILED;
    entry->stateCv.notify_all();
    auto it = deviceTable_.find(entry->deviceId);
    if (it != deviceTable_.end() && it->second == entry) {
        deviceTable_.erase(it);
    }
}

namespace AudioAdapterInternal {
// 认领音频接口，并按原顺序将接口切换到空闲备用设置。
void PrepareAudioInterfaces(AudioDeviceContext* ctx)
{
    std::vector<int> interfaces = ctx->audioInterfaceNumbers;
    for (int acInterface : ctx->acInterfaceNumbers) {
        if (!ContainsInterface(interfaces, acInterface)) {
            interfaces.push_back(acInterface);
        }
    }
    for (int ifaceIdx : interfaces) {
        if (!ContainsInterface(ctx->claimedInterfaces, ifaceIdx)) {
            int detachRet = libusb_detach_kernel_driver(ctx->handle, ifaceIdx);
            if (detachRet == 0) {
                ctx->detachedInterfaces.push_back(ifaceIdx);
            }
            int claimRet = libusb_claim_interface(ctx->handle, ifaceIdx);
            if (claimRet != 0) {
                continue;
            }
            ctx->claimedInterfaces.push_back(ifaceIdx);
        }
        int altRet = libusb_set_interface_alt_setting(ctx->handle, ifaceIdx, 0);
        if (altRet == 0) {
            ctx->interfaceAltSettings[ifaceIdx] = 0;
            if (ctx->playInterfaceIndex == ifaceIdx) {
                ctx->playAltsetting = 0;
            }
            if (ctx->captureInterfaceIndex == ifaceIdx) {
                ctx->captureAltsetting = 0;
            }
        } else {
            ctx->interfaceAltSettings.erase(ifaceIdx);
        }
    }
}
}

int32_t LinuxAudioOsAdapter::OpenDevice(uint64_t deviceId, uint8_t interfaceIndex, int32_t pid, AudioDdkDevice& dev)
{
    (void)dev;
    std::shared_ptr<AudioDeviceEntry> entry;
    try {
        entry = std::make_shared<AudioDeviceEntry>();
    } catch (const std::bad_alloc&) {
        return AUDIO_DDK_MEMORY_ERROR;
    }
    entry->deviceId = deviceId;
    entry->pid = pid;
    entry->interfaceIndex = interfaceIndex;
    {
        std::lock_guard<std::mutex> lock(deviceTableMutex_);
        if (deviceTable_.find(deviceId) != deviceTable_.end()) {
            return AUDIO_DDK_INVALID_OPERATION;
        }
        deviceTable_[deviceId] = entry;
    }
    std::lock_guard<std::recursive_mutex> lock(ctxMutex_);
    AudioDeviceContext* ctx = nullptr;
    int32_t ret = FindAndOpenDevice(deviceId, interfaceIndex, ctx);
    if (ret != AUDIO_DDK_SUCCESS) {
        FailOpenEntry(entry);
        return ret;
    }
    if (ctx->deviceInfo.playEndpoint == 0 && ctx->deviceInfo.captureEndpoint == 0) {
        CleanupFailedOpen(ctx);
        FailOpenEntry(entry);
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    PrepareAudioInterfaces(ctx);
    {
        std::lock_guard<std::mutex> tableLock(deviceTableMutex_);
        entry->ctx = ctx;
        entry->state = entry->closeRequested ? AudioDeviceState::CLOSING : AudioDeviceState::OPENED;
        entry->stateCv.notify_all();
    }
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::SetInterfaceAltSetting(AudioDeviceContext* ctx, uint8_t interfaceNumber,
                                                    uint8_t alternateSetting)
{
    if (ctx == nullptr || ctx->handle == nullptr) {
        return AUDIO_DDK_DEVICE_NOT_FOUND;
    }
    std::lock_guard<std::recursive_mutex> lock(ctxMutex_);
    int ret = libusb_set_interface_alt_setting(ctx->handle, interfaceNumber, alternateSetting);
    if (ret < 0) {
        return AUDIO_DDK_IO_ERROR;
    }
    ctx->interfaceAltSettings[interfaceNumber] = alternateSetting;
    if (ctx->playInterfaceIndex == interfaceNumber) {
        ctx->playAltsetting = alternateSetting;
    }
    if (ctx->captureInterfaceIndex == interfaceNumber) {
        ctx->captureAltsetting = alternateSetting;
    }
    return AUDIO_DDK_SUCCESS;
}

// 执行 USB 控制传输，将 libusb 结果转换为 DDK 错误码并返回实际长度。
int32_t LinuxAudioOsAdapter::SendControlRequest(AudioDeviceContext* ctx, uint8_t requestType, uint8_t request,
                                                uint16_t value, uint16_t index, uint8_t* data, uint16_t length,
                                                uint32_t timeout, uint32_t& transferred)
{
    transferred = 0;
    if (ctx == nullptr || ctx->handle == nullptr) {
        return AUDIO_DDK_DEVICE_NOT_FOUND;
    }
    std::lock_guard<std::recursive_mutex> lock(ctxMutex_);
    int ret = libusb_control_transfer(ctx->handle, requestType, request, value, index, data, length, timeout);
    if ((requestType == CTRL_REQ_IFACE_IN || requestType == CTRL_REQ_IFACE_OUT) &&
        (value >> AUDIO_CONTROL_BYTE_SHIFT) == CONTROL_VOLUME && data != nullptr && length == sizeof(int16_t)) {
        HDF_LOGI("AudioVolumeDiag usb device=%{public}llu type=0x%{public}02X req=0x%{public}02X "
                 "value=0x%{public}04X index=0x%{public}04X length=%{public}u usbRet=%{public}d "
                 "validBytes=%{public}u buffer=%{public}02X %{public}02X",
                 static_cast<unsigned long long>(ctx->deviceId), static_cast<unsigned int>(requestType),
                 static_cast<unsigned int>(request), static_cast<unsigned int>(value), static_cast<unsigned int>(index),
                 static_cast<unsigned int>(length), ret, ret > 0 ? static_cast<unsigned int>(ret) : 0U,
                 static_cast<unsigned int>(data[0]), static_cast<unsigned int>(data[1]));
    }
    if (ret < 0) {
        if (ret == LIBUSB_ERROR_PIPE) {
            return AUDIO_DDK_NOT_SUPPORTED;
        }
        if (ret == LIBUSB_ERROR_TIMEOUT) {
            return AUDIO_DDK_TIMEOUT;
        }
        if (ret == LIBUSB_ERROR_NO_DEVICE) {
            return AUDIO_DDK_DEVICE_NOT_FOUND;
        }
        return AUDIO_DDK_IO_ERROR;
    }
    transferred = static_cast<uint32_t>(ret);
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::GetCurrentDeviceInfo(AudioDeviceContext* ctx, DeviceInfo& info)
{
    if (ctx == nullptr) {
        return AUDIO_DDK_DEVICE_NOT_FOUND;
    }
    info = ctx->deviceInfo;
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::GetParamsList(AudioDeviceContext* ctx, std::vector<AltsettingConfig>& configs)
{
    if (ctx == nullptr) {
        return AUDIO_DDK_DEVICE_NOT_FOUND;
    }
    configs = ctx->capsTable;
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::ResolveAudioParamSetup(AudioDeviceContext* ctx, const AudioParamsInfo& params,
                                                    AudioParamSetup& setup)
{
    setup.isInput = params.direction == 1;
    setup.match = nullptr;
    for (const auto& cfg : ctx->capsTable) {
        if (cfg.isInput == setup.isInput && cfg.sampleRate == params.sampleRate && cfg.channels == params.channels &&
            cfg.format == params.format && cfg.endpoint == params.endpoint) {
            setup.match = &cfg;
            break;
        }
    }
    if (setup.match == nullptr) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    setup.resolvedClockId = setup.match->clockId;
    setup.resolvedClockAc = setup.match->clockAcInterface;
    if (ctx->uacVersion == UacVersion::UAC_2_0) {
        setup.resolvedClockId =
            ResolveClockForTerminal(ctx, setup.match->terminalLink, ctx->currentClockId, setup.resolvedClockAc);
        if (setup.resolvedClockId == 0) {
            return AUDIO_DDK_NOT_SUPPORTED;
        }
    }
    return AUDIO_DDK_SUCCESS;
}

void LinuxAudioOsAdapter::BeginAudioParamSetup(AudioDeviceContext* ctx, const AudioParamsInfo& params,
                                               AudioParamSetup& setup)
{
    HDF_LOGI("AudioPlayDiag config-request ctx=%{public}p direction=%{public}u if=%{public}d "
             "alt=%{public}u ep=0x%{public}02X rate=%{public}u channels=%{public}u format=%{public}d "
             "clock=%{public}u rateControl=%{public}d",
             ctx, static_cast<unsigned int>(params.direction), static_cast<int>(setup.match->interfaceNumber),
             static_cast<unsigned int>(setup.match->altSetting), static_cast<unsigned int>(setup.match->endpoint),
             params.sampleRate, static_cast<unsigned int>(params.channels), static_cast<int>(params.format),
             static_cast<unsigned int>(setup.resolvedClockId), static_cast<int>(setup.match->needsRateControl));
    if (setup.isInput) {
        ctx->captureConfigured = false;
    } else {
        ctx->playConfigured = false;
    }
    setup.iface = setup.match->interfaceNumber;
    setup.isUac2 = ctx->uacVersion == UacVersion::UAC_2_0;
    setup.sharedConfigured = nullptr;
    setup.sharedAltsetting = 0;
    if (setup.isInput && ctx->playInterfaceIndex == setup.iface) {
        setup.sharedConfigured = &ctx->playConfigured;
        setup.sharedAltsetting = ctx->playAltsetting;
    } else if (!setup.isInput && ctx->captureInterfaceIndex == setup.iface) {
        setup.sharedConfigured = &ctx->captureConfigured;
        setup.sharedAltsetting = ctx->captureAltsetting;
    }
    setup.sharedWasConfigured = setup.sharedConfigured != nullptr && *setup.sharedConfigured;
    if (setup.isInput) {
        ctx->captureInterfaceIndex = setup.iface;
    } else {
        ctx->playInterfaceIndex = setup.iface;
    }
}

int32_t LinuxAudioOsAdapter::SetAudioParamAltsetting(AudioDeviceContext* ctx, AudioParamSetup& setup,
                                                     uint8_t alternateSetting)
{
    int32_t ret = SetInterfaceAltSetting(ctx, static_cast<uint8_t>(setup.iface), alternateSetting);
    HDF_LOGI("AudioPlayDiag set-alt ctx=%{public}p if=%{public}d alt=%{public}u ret=%{public}d", ctx, setup.iface,
             static_cast<unsigned int>(alternateSetting), ret);
    if (ret == AUDIO_DDK_SUCCESS) {
        setup.altChanged = true;
        if (setup.sharedConfigured != nullptr) {
            *setup.sharedConfigured = false;
        }
    }
    return ret;
}

int32_t LinuxAudioOsAdapter::PrepareAudioParamInterface(AudioDeviceContext* ctx, const AudioParamsInfo&,
                                                        AudioParamSetup& setup)
{
    // 调用方先停止受影响的传输；设置备用接口 0 同时使接口进入空闲状态。
    auto altIt = ctx->interfaceAltSettings.find(static_cast<uint8_t>(setup.iface));
    if (altIt == ctx->interfaceAltSettings.end() || altIt->second != 0) {
        int32_t ret = SetAudioParamAltsetting(ctx, setup, 0);
        if (ret != AUDIO_DDK_SUCCESS) {
            return ret;
        }
    }
    // UAC1 访问活动端点；UAC2 先设置时钟，再启用流接口。
    if (!setup.isUac2) {
        int32_t ret = SetAudioParamAltsetting(ctx, setup, setup.match->altSetting);
        if (ret != AUDIO_DDK_SUCCESS) {
            return ret;
        }
    }
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::ApplyAudioParamClock(AudioDeviceContext* ctx, const AudioParamsInfo& params,
                                                  AudioParamSetup& setup)
{
    if (setup.isInput) {
        ctx->deviceInfo.captureEndpoint = setup.match->endpoint;
        ctx->captureClockId = setup.resolvedClockId;
        ctx->captureClockAcInterface = setup.resolvedClockAc;
        ctx->captureTerminalLink = setup.match->terminalLink;
    } else {
        ctx->deviceInfo.playEndpoint = setup.match->endpoint;
        ctx->playClockId = setup.resolvedClockId;
        ctx->playClockAcInterface = setup.resolvedClockAc;
        ctx->playTerminalLink = setup.match->terminalLink;
        ctx->playFeedbackEndpoint = setup.match->feedbackEndpoint;
        ctx->playFeedbackLength = setup.match->feedbackLength;
        ctx->playFeedbackIntervalUs = setup.match->feedbackIntervalUs;
    }
    {
        std::lock_guard<std::mutex> lock(ctx->volumeRangeCacheMutex);
        ctx->volumeRangeCache.clear();
    }
    if (setup.match->needsRateControl) {
        int32_t ret = SetSampleRate(ctx, params.sampleRate, params.direction);
        if (ret != AUDIO_DDK_SUCCESS) {
            return ret;
        }
    }
    if (setup.isUac2) {
        int32_t ret = SetAudioParamAltsetting(ctx, setup, setup.match->altSetting);
        if (ret != AUDIO_DDK_SUCCESS) {
            return ret;
        }
    }
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::PrepareAudioParamBuffer(AudioDeviceContext* ctx, const AudioParamsInfo&,
                                                     AudioParamSetup& setup)
{
    setup.frameBytes = AudioPcmFrameBytes(setup.match->channels, setup.match->format);
    if (setup.frameBytes == 0) {
        return AUDIO_DDK_NOT_SUPPORTED;
    }
    size_t target = CalcRingBufferSize(setup.match->sampleRate, setup.match->channels, setup.match->format);
    RingBuffer* buffer = setup.isInput ? ctx->captureBuffer : ctx->playBuffer;
    if (buffer != nullptr && buffer->Capacity() < target) {
        try {
            buffer->Resize(target);
        } catch (const std::bad_alloc&) {
            return AUDIO_DDK_MEMORY_ERROR;
        }
    }
    return AUDIO_DDK_SUCCESS;
}

void LinuxAudioOsAdapter::CommitCaptureAudioParams(AudioDeviceContext* ctx, const AudioParamsInfo&,
                                                   AudioParamSetup& setup)
{
    ctx->captureSampleRate = setup.match->sampleRate;
    ctx->captureChannels = setup.match->channels;
    ctx->captureFormat = setup.match->format;
    ctx->captureFrameSize = setup.frameBytes;
    ctx->captureFramesPerSecond = setup.match->framesPerSecond;
    ctx->captureServiceIntervalUs = setup.match->serviceIntervalUs;
    ctx->captureMaxPacketSize = setup.match->maxPacketSize;
    ctx->captureClockId = setup.resolvedClockId;
    ctx->captureClockAcInterface = setup.resolvedClockAc;
    ctx->captureTerminalLink = setup.match->terminalLink;
    ctx->deviceInfo.captureEndpoint = setup.match->endpoint;
    ctx->captureConfigured = true;
    if (ctx->playConfigured && ctx->playInterfaceIndex == setup.iface &&
        ctx->playAltsetting != setup.match->altSetting) {
        ctx->playConfigured = false;
    }
}

void LinuxAudioOsAdapter::CommitPlayAudioParams(AudioDeviceContext* ctx, const AudioParamsInfo&, AudioParamSetup& setup)
{
    ctx->playSampleRate = setup.match->sampleRate;
    ctx->playChannels = setup.match->channels;
    ctx->playFormat = setup.match->format;
    ctx->playFrameSize = setup.frameBytes;
    ctx->playFramesPerSecond = setup.match->framesPerSecond;
    ctx->playServiceIntervalUs = setup.match->serviceIntervalUs;
    ctx->playMaxPacketSize = setup.match->maxPacketSize;
    ctx->playClockId = setup.resolvedClockId;
    ctx->playClockAcInterface = setup.resolvedClockAc;
    ctx->playTerminalLink = setup.match->terminalLink;
    ctx->deviceInfo.playEndpoint = setup.match->endpoint;
    ctx->playFramesBase = setup.match->sampleRate / setup.match->framesPerSecond;
    ctx->playFramesCeil = (setup.match->sampleRate + setup.match->framesPerSecond - 1) / setup.match->framesPerSecond;
    ctx->playSampleRem = setup.match->sampleRate % setup.match->framesPerSecond;
    ctx->playSampleAccum = 0;
    ctx->playMaxPktBytes = setup.match->maxPacketSize;
    ctx->playFeedbackEndpoint = setup.match->feedbackEndpoint;
    ctx->playFeedbackLength = setup.match->feedbackLength;
    ctx->playFeedbackIntervalUs = setup.match->feedbackIntervalUs;
    ctx->playConfigured = true;
    if (ctx->captureConfigured && ctx->captureInterfaceIndex == setup.iface &&
        ctx->captureAltsetting != setup.match->altSetting) {
        ctx->captureConfigured = false;
    }
}

void LinuxAudioOsAdapter::FinishAudioParamSetup(AudioDeviceContext* ctx, const AudioParamsInfo& params,
                                                AudioParamSetup& setup)
{
    if (setup.sharedWasConfigured && setup.sharedAltsetting == setup.match->altSetting) {
        *setup.sharedConfigured = true;
    }
    HDF_LOGI("AudioPlayDiag config-ready ctx=%{public}p direction=%{public}u if=%{public}d "
             "alt=%{public}u ep=0x%{public}02X clock=%{public}u rate=%{public}u format=%{public}d "
             "frameBytes=%{public}u capacity=%{public}u intervalUs=%{public}u altChanged=%{public}d",
             ctx, static_cast<unsigned int>(params.direction), setup.iface,
             static_cast<unsigned int>(setup.match->altSetting), static_cast<unsigned int>(setup.match->endpoint),
             static_cast<unsigned int>(setup.resolvedClockId), params.sampleRate, static_cast<int>(params.format),
             setup.frameBytes, static_cast<unsigned int>(setup.match->maxPacketSize), setup.match->serviceIntervalUs,
             static_cast<int>(setup.altChanged));
}

int32_t LinuxAudioOsAdapter::SetAudioParams(AudioDeviceContext* ctx, const AudioParamsInfo& params)
{
    if (ctx == nullptr || ctx->handle == nullptr) {
        return AUDIO_DDK_DEVICE_NOT_FOUND;
    }
    if (params.direction > 1 || params.channels == 0 || params.channels > AUDIO_MAX_PARAM_CHANNELS ||
        params.sampleRate == 0 || params.endpoint == 0) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    AudioParamSetup setup;
    int32_t ret = ResolveAudioParamSetup(ctx, params, setup);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    BeginAudioParamSetup(ctx, params, setup);
    ret = PrepareAudioParamInterface(ctx, params, setup);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    ret = ApplyAudioParamClock(ctx, params, setup);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    ret = PrepareAudioParamBuffer(ctx, params, setup);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    if (setup.isInput) {
        CommitCaptureAudioParams(ctx, params, setup);
    } else {
        CommitPlayAudioParams(ctx, params, setup);
    }
    FinishAudioParamSetup(ctx, params, setup);
    return AUDIO_DDK_SUCCESS;
}

// 音频流停止与设备关闭。

int32_t LinuxAudioOsAdapter::PauseStream(AudioDeviceContext* ctx, bool isPlay)
{
    return PauseStream(ctx, isPlay, std::chrono::steady_clock::time_point::max());
}

int32_t LinuxAudioOsAdapter::PauseStream(AudioDeviceContext* ctx, bool isPlay,
                                         const std::chrono::steady_clock::time_point& deadline)
{
    if (ctx == nullptr) {
        return AUDIO_DDK_SUCCESS;
    }
    RequestStreamStop(*ctx, isPlay);
    if (!WaitStreamThreadDone(ctx, isPlay, deadline)) {
        return AUDIO_DDK_TIMEOUT;
    }
    JoinStreamThread(ctx, isPlay);
    struct libusb_transfer** transfers = isPlay ? ctx->playTransfer : ctx->captureTransfer;
    for (int i = 0; i < ISO_TRANSFER_COUNT; i++) {
        if (transfers[i] != nullptr) {
            int ret = libusb_cancel_transfer(transfers[i]);
            if (ret < 0 && ret != LIBUSB_ERROR_NOT_FOUND) {
                HDF_LOGW("%{public}s: cancel failed: %{public}s", __func__, libusb_error_name(ret));
            }
        }
    }
    return DrainStreamTransfers(ctx, isPlay, deadline) ? AUDIO_DDK_SUCCESS : AUDIO_DDK_TIMEOUT;
}

bool LinuxAudioOsAdapter::WaitStreamThreadDone(AudioDeviceContext* ctx, bool isPlay,
                                               const std::chrono::steady_clock::time_point& deadline)
{
    std::atomic<bool>& done = isPlay ? ctx->playbackThreadDone : ctx->captureThreadDone;
    std::unique_lock<std::mutex> lock(ctx->streamStopMutex);
    return ctx->streamStopCv.wait_until(lock, deadline, [&done]() { return done.load(); });
}

void LinuxAudioOsAdapter::JoinStreamThread(AudioDeviceContext* ctx, bool isPlay)
{
    if (isPlay) {
        if (ctx->playbackThread.joinable()) {
            ctx->playbackThread.join();
        }
    } else {
        if (ctx->captureThread.joinable()) {
            ctx->captureThread.join();
        }
    }
}

bool LinuxAudioOsAdapter::DrainStreamTransfers(AudioDeviceContext* ctx, bool isPlay,
                                               const std::chrono::steady_clock::time_point& deadline)
{
    std::unique_lock<std::mutex> lock(ctx->streamStopMutex);
    const std::atomic<int>& inflight = isPlay ? ctx->playInflight : ctx->captureInflight;
    const std::atomic<int>& cbActive = isPlay ? ctx->playCbActive : ctx->captureCbActive;
    return ctx->streamStopCv.wait_until(
        lock, deadline, [&inflight, &cbActive]() { return inflight.load() == 0 && cbActive.load() == 0; });
}

void LinuxAudioOsAdapter::FreeFeedbackTransfer(AudioDeviceContext* ctx)
{
    std::lock_guard<std::recursive_mutex> lock(ctx->feedbackSubmitMutex);
    if (ctx->playFeedbackTransfer != nullptr) {
        libusb_free_transfer(ctx->playFeedbackTransfer);
        ctx->playFeedbackTransfer = nullptr;
    }
    ctx->playFeedbackBuf.clear();
    ctx->playFeedbackActive = false;
    ctx->playFeedbackValid = false;
    ctx->playFeedbackRateQ16 = 0;
    ctx->feedbackInflight = 0;
    std::lock_guard<std::mutex> rateLock(ctx->playRateMutex);
    ctx->playFeedbackAccumQ16 = 0;
}

void LinuxAudioOsAdapter::FreeStreamTransfers(AudioDeviceContext* ctx, bool isPlay)
{
    if (ctx == nullptr) {
        return;
    }
    struct libusb_transfer** transfers = isPlay ? ctx->playTransfer : ctx->captureTransfer;
    for (int i = 0; i < ISO_TRANSFER_COUNT; i++) {
        if (transfers[i] != nullptr) {
            libusb_free_transfer(transfers[i]);
            transfers[i] = nullptr;
        }
    }
    if (isPlay) {
        for (int index = 0; index < ISO_TRANSFER_COUNT; index++) {
            ClearPlayTransferBusiness(ctx, index);
        }
        ctx->playTransferBuf.clear();
        ctx->playTransferBuf.shrink_to_fit();
    } else {
        ctx->captureTransferBuf.clear();
        ctx->captureTransferBuf.shrink_to_fit();
    }
}

int32_t LinuxAudioOsAdapter::PrepareDeviceClose(const std::shared_ptr<AudioDeviceEntry>& entry,
                                                const std::chrono::steady_clock::time_point& deadline, bool& closeReady)
{
    {
        std::unique_lock<std::mutex> lock(deviceTableMutex_);
        auto it = deviceTable_.find(entry->deviceId);
        if (it == deviceTable_.end() || it->second != entry) {
            return AUDIO_DDK_SUCCESS;
        }
        if (entry->state == AudioDeviceState::FAILED) {
            return AUDIO_DDK_SUCCESS;
        }
        if (entry->state == AudioDeviceState::OPENING) {
            entry->closeRequested = true;
            bool opened = entry->stateCv.wait_until(lock, deadline,
                                                    [&entry]() { return entry->state != AudioDeviceState::OPENING; });
            if (!opened) {
                return AUDIO_DDK_TIMEOUT;
            }
            it = deviceTable_.find(entry->deviceId);
            if (it == deviceTable_.end() || it->second != entry || entry->state == AudioDeviceState::FAILED) {
                return AUDIO_DDK_SUCCESS;
            }
        }
        entry->state = AudioDeviceState::CLOSING;
    }
    closeReady = true;
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::ClosePlaybackResources(AudioDeviceContext* ctx,
                                                    const std::chrono::steady_clock::time_point& deadline)
{
    int32_t result = AUDIO_DDK_SUCCESS;
    int32_t ret = PauseStream(ctx, true, deadline);
    if (ret == AUDIO_DDK_SUCCESS) {
        if (!StopFeedback(ctx, deadline)) {
            result = AUDIO_DDK_TIMEOUT;
        } else {
            FreeFeedbackTransfer(ctx);
            FreeStreamTransfers(ctx, true);
            ctx->playBuffer->Clear();
        }
    } else {
        result = ret;
    }
    return result;
}

int32_t LinuxAudioOsAdapter::CloseCaptureResources(AudioDeviceContext* ctx,
    const std::chrono::steady_clock::time_point& deadline)
{
    {
        std::lock_guard<std::mutex> lock(ctx->captureDeliveryMutex);
        ctx->captureReadClosing = true;
        ctx->captureReadStopped = true;
    }
    ctx->captureDeliveryCv.notify_all();
    int32_t ret = PauseStream(ctx, false, deadline);
    if (ret != AUDIO_DDK_SUCCESS) {
        return ret;
    }
    std::unique_lock<std::mutex> lock(ctx->captureDeliveryMutex);
    if (!ctx->captureDeliveryCv.wait_until(lock, deadline, [ctx]() { return ctx->captureReaders == 0; })) {
        return AUDIO_DDK_TIMEOUT;
    }
    FreeStreamTransfers(ctx, false);
    ctx->captureBuffer->Clear();
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::CloseDeviceInternal(const std::shared_ptr<AudioDeviceEntry>& entry, bool fromRelease)
{
    if (entry == nullptr) {
        return AUDIO_DDK_SUCCESS;
    }
    std::lock_guard<std::mutex> closeLock(entry->closeMutex);
    const auto deadline = fromRelease
                              ? std::chrono::steady_clock::time_point::max()
                              : (std::chrono::steady_clock::now() + std::chrono::milliseconds(CLOSE_WAIT_TIME_MS));
    bool closeReady = false;
    int32_t prepareRet = PrepareDeviceClose(entry, deadline, closeReady);
    if (prepareRet != AUDIO_DDK_SUCCESS || !closeReady) {
        return prepareRet;
    }
    AudioDeviceContext* ctx = entry->ctx;
    if (ctx != nullptr) {
        int32_t result = ClosePlaybackResources(ctx, deadline);
        int32_t captureRet = CloseCaptureResources(ctx, deadline);
        if (captureRet != AUDIO_DDK_SUCCESS) {
            result = captureRet;
        }
        if (result != AUDIO_DDK_SUCCESS) {
            return result;
        }
        ReleaseClaimedInterfacesAndClose(ctx);
        entry->ctx = nullptr;
        delete ctx;
    }
    {
        std::lock_guard<std::mutex> lock(deviceTableMutex_);
        auto it = deviceTable_.find(entry->deviceId);
        if (it != deviceTable_.end() && it->second == entry) {
            deviceTable_.erase(it);
        }
    }
    return AUDIO_DDK_SUCCESS;
}

int32_t LinuxAudioOsAdapter::CloseDevice(const AudioDdkDevice& dev, int32_t pid)
{
    std::shared_ptr<AudioDeviceEntry> entry;
    {
        std::lock_guard<std::mutex> lock(deviceTableMutex_);
        auto it = deviceTable_.find(GetDeviceId(dev));
        if (it == deviceTable_.end()) {
            return AUDIO_DDK_SUCCESS;
        }
        if (it->second->pid != pid) {
            return AUDIO_DDK_SUCCESS;
        }
        entry = it->second;
    }
    return CloseDeviceInternal(entry, false);
}

int32_t LinuxAudioOsAdapter::Write(AudioDeviceContext* ctx, const uint8_t* buffer, uint32_t bufferLen,
                                   uint32_t requestedLen, uint32_t* actualLen)
{
    *actualLen = 0;
    if (ctx == nullptr) {
        return AUDIO_DDK_DEVICE_NOT_FOUND;
    }
    if (!ctx->playConfigured || ctx->playFrameSize == 0) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    if (ctx->playError.load() != 0) {
        return ctx->playError.load();
    }
    if (requestedLen == 0 || requestedLen % ctx->playFrameSize != 0 || bufferLen == 0) {
        return AUDIO_DDK_INVALID_PARAMETER;
    }
    if (ctx->playBuffer == nullptr) {
        return AUDIO_DDK_MEMORY_ERROR;
    }
#ifdef AUDIO_DDK_PCM_TRACE
    const uint64_t traceSeq = ctx->playDiagnostics.queueWrites.fetch_add(1);
    if (traceSeq < PCM_TRACE_BLOCK_LIMIT) {
        TracePlaybackBytes(ctx, "adapter-input", buffer, bufferLen, traceSeq);
    }
#endif
    size_t available = ctx->playBuffer->AvailableToWrite();
    size_t amount = std::min<size_t>(bufferLen, available);
    amount = AlignFrameBytes(static_cast<uint32_t>(amount), ctx->playFrameSize);
    if (amount > 0) {
        std::lock_guard<std::mutex> pendingLock(ctx->playPendingMutex);
        amount = ctx->playBuffer->Write(buffer, amount);
        ctx->playBusinessPending.fetch_add(amount);
    }
#ifdef AUDIO_DDK_PCM_TRACE
    if (amount > 0) {
        auto& diag = ctx->playDiagnostics;
        diag.acceptedDigest = UpdatePcmDigest(diag.acceptedDigest.load(), buffer, amount);
        diag.tracedAcceptedBytes.fetch_add(amount);
    }
    if (traceSeq < PCM_TRACE_BLOCK_LIMIT) {
        TracePlaybackBytes(ctx, "adapter-accepted", buffer, amount, traceSeq);
        HDF_LOGI("AudioPcmTrace enqueue ctx=%{public}p seq=%{public}llu requested=%{public}u "
                 "buffer=%{public}u availableBefore=%{public}llu accepted=%{public}llu frameBytes=%{public}u",
                 ctx, static_cast<unsigned long long>(traceSeq), requestedLen, bufferLen,
                 static_cast<unsigned long long>(available), static_cast<unsigned long long>(amount),
                 ctx->playFrameSize);
    }
#endif
    ctx->playDiagnostics.accepted.fetch_add(amount);
    LogPlaybackDiagnostics(ctx, "write");
    *actualLen = static_cast<uint32_t>(amount);
    return AUDIO_DDK_SUCCESS;
}

void LinuxAudioOsAdapter::EventThread()
{
    while (!eventDone_) {
        struct timeval tv = {0, AUDIO_EVENT_POLL_US};
        int ret = libusb_handle_events_timeout(ctx_, &tv);
        if (ret < 0 && ret != LIBUSB_ERROR_TIMEOUT && ret != LIBUSB_ERROR_INTERRUPTED) {
            HDF_LOGE("%{public}s: handle_events failed: %{public}s", __func__, libusb_error_name(ret));
        }
    }
}

// 即使产品没有反馈端点，也保留对命名空间辅助函数的引用。
AudioOsAdapter* CreateAudioOsAdapter()
{
    return new (std::nothrow) LinuxAudioOsAdapter();
}

void DestroyAudioOsAdapter(AudioOsAdapter* adapter)
{
    delete adapter;
}
} // 结束 Audio DDK 命名空间。
