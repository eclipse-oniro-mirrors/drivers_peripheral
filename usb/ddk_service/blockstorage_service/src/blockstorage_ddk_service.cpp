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

#include "blockstorage_ddk_service.h"

#include <cinttypes>
#include <cstdlib>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <hdf_base.h>
#include <scsi/sg.h>
#include <securec.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "blockstorage_ddk_err_code.h"
#include "hdf_log.h"
#include "ipc_skeleton.h"
#include "usbd_wrapper.h"
#include "usb_ddk_permission.h"

#ifdef __LITEOS__
#include "blockstorage_liteos_adapter.h"
#else
#include "blockstorage_linux_adapter.h"
#endif

#define HDF_LOG_TAG blockstorage_ddk_service

namespace OHOS {
namespace HDI {
namespace Usb {
namespace BlockstorageDdk {
namespace V1_0 {

static constexpr uint8_t  kInquiryAllocLen    = 36;
static constexpr uint8_t  kReadCap10DataLen   = 8;
static constexpr uint8_t  kReadCap16DataLen   = 32;

static const std::string PERMISSION_NAME = "ohos.permission.ACCESS_DDK_BLOCKSTORAGE";

static bool VerifyPermission(const std::string &permissionName)
{
    return Ddk::DdkPermissionManager::VerifyPermission(permissionName);
}

// 在本次同步业务退出时解除服务端临时映射。
class MemMapGuard {
public:
    MemMapGuard(uint8_t *buffer, uint32_t size) : buffer_(buffer), size_(size) {}
    ~MemMapGuard()
    {
        if (buffer_ != nullptr && buffer_ != MAP_FAILED) {
            (void)munmap(buffer_, size_);
        }
    }
    MemMapGuard(const MemMapGuard &) = delete;
    MemMapGuard &operator=(const MemMapGuard &) = delete;

private:
    uint8_t *buffer_;
    uint32_t size_;
};


// 只读取已经由调用方确认存在的设备字段，复用 SCSI 的大端解码规则。
static uint64_t ReadBigEndian(const uint8_t *bytes, uint32_t width)
{
    uint64_t value = 0;
    for (uint32_t index = 0; index < width; ++index) {
        value = (value << 8) | bytes[index];
    }
    return value;
}

static void CopyDeviceResponse(const ScsiResponse &source, BlockStorageResponse &result)
{
    result.status = source.status;
    result.maskedStatus = source.maskedStatus;
    result.msgStatus = source.msgStatus;
    result.hostStatus = source.hostStatus;
    result.driverStatus = source.driverStatus;
    result.resId = source.resId;
    result.duration = source.duration;
    result.transferredLength = source.transferredLength;
    result.sbLenWr = static_cast<uint8_t>(std::min<size_t>(source.sbLenWr, source.senseData.size()));
    result.senseData.assign(source.senseData.begin(), source.senseData.begin() + result.sbLenWr);
}

int32_t BlockStorageDdkService::GetDeviceMemMapFd(int32_t &memMapFd)
{
    char path[] = "/data/chipset/el1/public/usb/blockstorage_XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) {
        HDF_LOGE("%{public}s: mkstemp failed, errno=%{public}d", __func__, errno);
        return BLOCKSTORAGE_DDK_IO_ERROR;
    }
    if (unlink(path) < 0) {
        HDF_LOGE("%{public}s: unlink failed, errno=%{public}d", __func__, errno);
        close(fd);
        return BLOCKSTORAGE_DDK_IO_ERROR;
    }
    memMapFd = fd;
    return HDF_SUCCESS;
}

void BlockStorageDdkService::CloseMemMapFd(int32_t &memMapFd)
{
    if (memMapFd >= 0) {
        if (close(memMapFd) != 0) {
            HDF_LOGW("CloseMemMapFd: close failed, fd=%{public}d errno=%{public}d", memMapFd, errno);
        }
        memMapFd = -1;
    }
}

const char *BlockStorageDdkService::SenseKeyToString(uint8_t senseKey)
{
    switch (senseKey & 0x0F) {
        case 0x0: return "NO SENSE";
        case 0x1: return "RECOVERED ERROR";
        case 0x2: return "NOT READY";
        case 0x3: return "MEDIUM ERROR";
        case 0x4: return "HARDWARE ERROR";
        case 0x5: return "ILLEGAL REQUEST";
        case 0x6: return "UNIT ATTENTION";
        case 0x7: return "DATA PROTECT";
        case 0x8: return "BLANK CHECK";
        case 0x9: return "VENDOR SPECIFIC";
        case 0xA: return "COPY ABORTED";
        case 0xB: return "ABORTED COMMAND";
        case 0xC: return "EQUAL";
        case 0xD: return "VOLUME OVERFLOW";
        case 0xE: return "MISCOMPARE";
        default:  return "RESERVED";
    }
}

void BlockStorageDdkService::RecordError(BlockStorageServiceImpl *impl, int32_t errorCode,
 const ScsiResponse& resp)
{
    impl->lastError.errorCode = errorCode;
    impl->lastError.scsiStatus = resp.status;
    impl->lastError.senseKey  = 0;
    impl->lastError.asc       = 0;
    impl->lastError.ascq      = 0;
    impl->lastError.senseKeyStr = "";

    if (resp.senseData.size() > 2) {
        impl->lastError.senseKey = static_cast<uint8_t>(resp.senseData[2] & 0x0F);
    }
    if (resp.senseData.size() >= 14) {
        impl->lastError.asc  = resp.senseData[12];
        impl->lastError.ascq = resp.senseData[13];
        impl->lastError.senseKeyStr = SenseKeyToString(impl->lastError.senseKey);
    }
}

// 无 SCSI 响应时（早期返回 / 软件层拒绝），仅记录 errorCode，清零硬件状态字段
void BlockStorageDdkService::RecordError(BlockStorageServiceImpl *impl, int32_t errorCode)
{
    impl->lastError.errorCode  = errorCode;
    impl->lastError.scsiStatus = 0;
    impl->lastError.senseKey   = 0;
    impl->lastError.asc        = 0;
    impl->lastError.ascq       = 0;
    impl->lastError.senseKeyStr = "";
}

extern "C" IBlockStoragePeripheralDdk *BlockStorageDdkImplGetInstance(void)
{
    std::shared_ptr<BlockStorageOsAdapter> osAdapter;
#ifdef __LITEOS__
    osAdapter = std::make_shared<LiteOsBlockStorageiOsAdapter>();
#else
    osAdapter = std::make_shared<LinuxBlockStorageOsAdapter>();
#endif
    return new (std::nothrow) BlockStorageDdkService(osAdapter);
}

namespace {
thread_local BlockStorageDdkReplyFd *g_replyFdScope = nullptr;
}

BlockStorageDdkReplyFd::BlockStorageDdkReplyFd() : previous_(g_replyFdScope)
{
    g_replyFdScope = this;
}

BlockStorageDdkReplyFd::~BlockStorageDdkReplyFd()
{
    g_replyFdScope = previous_;
    if (fd_ >= 0) {
        close(fd_);
    }
}

int BlockStorageDdkReplyFd::Keep(int fd)
{
    if (fd >= 0 && g_replyFdScope != nullptr) {
        g_replyFdScope->fd_ = fd;
    }
    return fd;
}

BlockStorageDdkService::BlockStorageDdkService(std::shared_ptr<BlockStorageOsAdapter> osAdapter)
    : osAdapter_(osAdapter)
{
}

BlockStorageDdkService::~BlockStorageDdkService()
{
    for (const auto &entry : devMap_) {
        ReleaseDeviceFds(*entry.second);
    }
}

int32_t BlockStorageDdkService::Init()
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return BLOCKSTORAGE_DDK_NO_PERM;
    }
    return osAdapter_ != nullptr ? HDF_SUCCESS : BLOCKSTORAGE_DDK_INIT_ERROR;
}

int32_t BlockStorageDdkService::Release()
{
    return VerifyPermission(PERMISSION_NAME) ? HDF_SUCCESS : BLOCKSTORAGE_DDK_NO_PERM;
}

void BlockStorageDdkService::ReleaseDeviceFds(BlockStorageServiceImpl &device)
{
    if (device.sgFd >= 0) {
        // Linux releases the descriptor even when close reports an I/O error.
        osAdapter_->CloseDevice(device.sgFd);
        device.sgFd = -1;
    }
    CloseMemMapFd(device.memMapFd);
}

BlockStorageServiceImpl *BlockStorageDdkService::GetImpl(uint64_t deviceId)
{
    // The caller holds a shared lock on devMapMutex_ through its request.
    auto it = devMap_.find(deviceId);
    if (it == devMap_.end() || !it->second->isOpen || it->second->pid != IPCSkeleton::GetCallingPid()) {
        return nullptr;
    }
    return it->second.get();
}

BlockStorageDdkService::CdbDecision BlockStorageDdkService::DecideCdbType(
    BlockStorageServiceImpl *dev, uint64_t lba, uint32_t blockCount, bool isRead)
{
    CdbDecision decision;

    if (dev->use16Byte || (lba > kMaxLba10Byte) || (blockCount > 0xFFFF)) {
        decision.opcode = isRead ? ScsiOpcode::READ_16 : ScsiOpcode::WRITE_16;
        decision.cdbLen = kCdb16Len;
    } else {
        decision.opcode = isRead ? ScsiOpcode::READ_10 : ScsiOpcode::WRITE_10;
        decision.cdbLen = kCdb10Len;
    }
    return decision;
}

uint32_t BlockStorageDdkService::ProbeCapabilities(BlockStorageServiceImpl *impl)
{
    uint8_t cdb[kCdb6Len] = {0x1A, 0, 0x08, 0, 64, 0};
    uint8_t page[64] = {};
    ScsiResponse result{};
    int32_t ret = osAdapter_->SendScsiCommand(impl->sgFd, cdb, sizeof(cdb), SG_DXFER_FROM_DEV,
        page, sizeof(page), 500, result);
    if (ret != HDF_SUCCESS || result.status != 0 || result.transferredLength < 3 ||
        result.transferredLength > sizeof(page)) {
        return 0;
    }
    uint32_t available = std::min<uint32_t>(result.transferredLength, static_cast<uint32_t>(page[0]) + 1);
    if (available < 3) {
        return 0;
    }
    uint32_t caps = (page[2] & 0x80) != 0 ? (1U << 2) : 0;
    if (available < 4) {
        return caps;
    }
    const uint32_t position = 4U + page[3];
    if (position <= available && available - position >= 3 && (page[position] & 0x7F) == 0x08 &&
        page[position + 1] >= 1 &&
        (page[position + 2] & 0x04) != 0) {
        caps |= 1U << 4;
    }
    return caps;
}

int32_t BlockStorageDdkService::Open(uint64_t deviceId, int& memMapFd)
{
    HDF_LOGI("Open: deviceId=0x%{public}016" PRIX64, deviceId);
    memMapFd = -1;

    if (!VerifyPermission(PERMISSION_NAME)) {
        HDF_LOGE("Open: no permission");
        return BLOCKSTORAGE_DDK_NO_PERM;
    }

    if (osAdapter_ == nullptr) {
        HDF_LOGE("Open: osAdapter_ is null");
        return BLOCKSTORAGE_DDK_BUSY;
    }

    uint32_t busNum = static_cast<uint32_t>(deviceId >> 32);
    uint32_t devAddr = static_cast<uint32_t>(deviceId & 0xFFFFFFFF);

    auto device = std::shared_ptr<BlockStorageServiceImpl>(new (std::nothrow) BlockStorageServiceImpl());
    if (device == nullptr) {
        return BLOCKSTORAGE_DDK_MEMORY_ERROR;
    }
    auto *impl = device.get();
    impl->deviceId = deviceId;
    impl->pid = IPCSkeleton::GetCallingPid();

    std::lock_guard<std::mutex> lifecycleLock(impl->lifecycleMutex);
    {
        std::unique_lock<std::shared_mutex> mapLock(devMapMutex_);
        if (!devMap_.emplace(deviceId, device).second) {
            return BLOCKSTORAGE_DDK_BUSY;
        }
    }
    auto rollback = [&]() {
        ReleaseDeviceFds(*impl);
        std::unique_lock<std::shared_mutex> mapLock(devMapMutex_);
        devMap_.erase(deviceId);
    };

    // Open /dev/sg* node via adapter
    int32_t sgFd = -1;
    int32_t ret = osAdapter_->OpenDevice(busNum, devAddr, impl->interfaceIndex, sgFd, nullptr);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("Open: OpenDevice failed, ret=%{public}d", ret);
        rollback();
        return ret;
    }
    impl->sgFd = sgFd;

    // 为本次普通读写及安全命令准备后备文件，各端分别持有自己的 fd。
    ret = GetDeviceMemMapFd(impl->memMapFd);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("Open: GetDeviceMemMapFd failed, ret=%{public}d", ret);
        rollback();
        return ret;
    }


    uint8_t inquiry[kInquiryAllocLen] = {};
    uint8_t inquiryCdb[kCdb6Len] = {0x12, 0, 0, 0, kInquiryAllocLen, 0};
    ScsiResponse identity{};
    ret = osAdapter_->SendScsiCommand(sgFd, inquiryCdb, sizeof(inquiryCdb), SG_DXFER_FROM_DEV,
        inquiry, sizeof(inquiry), kDefaultTimeoutMs, identity);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("Open: Inquiry transfer failed, ret=%{public}d", ret);
        rollback();
        return ret;
    }
    const uint32_t received = identity.status == 0 && identity.transferredLength <= sizeof(inquiry)
        ? identity.transferredLength : 0;
    auto identityText = [&](uint32_t offset, uint32_t length) -> std::string {
        if (offset >= received) {
            return {};
        }
        return std::string(reinterpret_cast<char *>(inquiry + offset), std::min(length, received - offset));
    };
    impl->cachedInfo.vendorId = identityText(8, kVendorIdLen);
    impl->cachedInfo.productId = identityText(16, kProductIdLen);
    impl->cachedInfo.firmwareRev = identityText(32, kProductRevisionLen);
    if (received >= 1) {
        impl->cachedInfo.deviceType = inquiry[0] & 0x1F;
    }
    if (received >= 3) {
        const uint8_t version = inquiry[2];
        impl->cachedInfo.scsiVersion = version == 0 ? "Unknown" :
            (version <= 2 ? "SCSI-" + std::to_string(version) : "SPC-" + std::to_string(version - 2));
    }

    // 有效 RMB 仅选择本次默认动作，设备响应本身不作为打开准入条件。
    uint8_t startCdb[kCdb6Len] = {0x1B, 0, 0, 0, 1, 0};
    if (received >= 2 && (inquiry[1] & 0x80) != 0) {
        startCdb[4] = 3;
    }
    ScsiResponse preparation{};
    ret = osAdapter_->SendScsiCommand(sgFd, startCdb, sizeof(startCdb), SG_DXFER_NONE,
        nullptr, 0, kDefaultTimeoutMs, preparation);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("Open: StartStopUnit transfer failed, ret=%{public}d", ret);
        rollback();
        return ret;
    }
    impl->capabilities = ProbeCapabilities(impl);
    impl->cachedInfo.capabilities = impl->capabilities;

    int replyFd = fcntl(impl->memMapFd, F_DUPFD_CLOEXEC, 0);
    if (replyFd < 0) {
        HDF_LOGE("Open: failed to duplicate mapping fd, errno=%{public}d", errno);
        rollback();
        return BLOCKSTORAGE_DDK_IO_ERROR;
    }
    memMapFd = BlockStorageDdkReplyFd::Keep(replyFd);
    {
        std::unique_lock<std::shared_mutex> mapLock(devMapMutex_);
        impl->isOpen = true;
    }
    return HDF_SUCCESS;
}

int32_t BlockStorageDdkService::Close(uint64_t deviceId)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return BLOCKSTORAGE_DDK_NO_PERM;
    }
    std::shared_ptr<BlockStorageServiceImpl> device;
    {
        std::shared_lock<std::shared_mutex> mapLock(devMapMutex_);
        auto it = devMap_.find(deviceId);
        if (it == devMap_.end() || it->second->pid != IPCSkeleton::GetCallingPid()) {
            return BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND;
        }
        device = it->second;
    }
    auto *impl = device.get();
    std::lock_guard<std::mutex> lifecycleLock(impl->lifecycleMutex);
    {
        std::unique_lock<std::shared_mutex> mapLock(devMapMutex_);
        auto it = devMap_.find(deviceId);
        if (it == devMap_.end() || it->second != device) {
            return BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND;
        }
        impl->isClosing = true;
        impl->isOpen = false;
    }

    ReleaseDeviceFds(*impl);
    std::unique_lock<std::shared_mutex> mapLock(devMapMutex_);
    devMap_.erase(deviceId);
    return HDF_SUCCESS;
}

int32_t BlockStorageDdkService::GetDeviceInfo(uint64_t deviceId, BlockStorageDeviceInfo &info)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return BLOCKSTORAGE_DDK_NO_PERM;
    }
    std::shared_lock<std::shared_mutex> mapLock(devMapMutex_);
    auto *device = GetImpl(deviceId);
    if (device == nullptr) {
        return BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND;
    }
    std::lock_guard<std::mutex> ioLock(device->ioMutex);
    info = device->cachedInfo;
    return HDF_SUCCESS;
}

int32_t BlockStorageDdkService::ReadCapacity(uint64_t deviceId, uint64_t &blockCount,
    uint32_t &blockSize, BlockStorageResponse &response)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return BLOCKSTORAGE_DDK_NO_PERM;
    }
    std::shared_lock<std::shared_mutex> mapLock(devMapMutex_);
    auto *device = GetImpl(deviceId);
    if (device == nullptr) {
        return BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND;
    }
    std::lock_guard<std::mutex> ioLock(device->ioMutex);

    uint64_t count = 0;
    uint32_t size = 0;
    int32_t result = QueryCapacity(device, count, size, response);
    if (result == HDF_SUCCESS && count != 0 && size != 0) {
        device->blockCount = count;
        device->blockSize = size;
        device->use16Byte = count >= (uint64_t{1} << 32);
        device->cachedInfo.blockCount = count;
        device->cachedInfo.blockSize = size;
        device->cachedInfo.maxTransferBlocks = UINT32_MAX / size;
        blockCount = count;
        blockSize = size;
    }
    return result;
}

int32_t BlockStorageDdkService::QueryCapacity(BlockStorageServiceImpl *impl,
    uint64_t &blockCount, uint32_t &blockSize, BlockStorageResponse &response)
{
    uint8_t cdb[kCdb10Len] = {};
    osAdapter_->BuildCdb10(cdb, ScsiOpcode::READ_CAPACITY_10, 0, 0);
    uint8_t bytes[kReadCap16DataLen] = {};
    ScsiResponse completion{};
    int32_t result = osAdapter_->SendScsiCommand(impl->sgFd, cdb, sizeof(cdb), SG_DXFER_FROM_DEV,
        bytes, kReadCap10DataLen, kDefaultTimeoutMs, completion);
    auto deliver = [&]() {
        CopyDeviceResponse(completion, response);
    };
    if (result != HDF_SUCCESS) {
        RecordError(impl, result, completion);
        return result;
    }
    deliver();
    if (completion.status != 0 || completion.transferredLength < 8 || completion.transferredLength > 8) {
        return HDF_SUCCESS;
    }
    uint64_t lastLba = ReadBigEndian(bytes, 4);
    uint32_t size = static_cast<uint32_t>(ReadBigEndian(bytes + 4, 4));
    if (lastLba == kMaxLba10Byte) {
        uint8_t extended[kCdb16Len] = {0x9E, 0x10};
        extended[13] = kReadCap16DataLen;
        completion = {};
        result = osAdapter_->SendScsiCommand(impl->sgFd, extended, sizeof(extended), SG_DXFER_FROM_DEV,
            bytes, sizeof(bytes), kDefaultTimeoutMs, completion);
        if (result != HDF_SUCCESS) {
            RecordError(impl, result, completion);
            return result;
        }
        deliver();
        if (completion.status != 0 || completion.transferredLength < 12 || completion.transferredLength > sizeof(bytes)) {
            return HDF_SUCCESS;
        }
        lastLba = ReadBigEndian(bytes, 8);
        size = static_cast<uint32_t>(ReadBigEndian(bytes + 8, 4));
    }
    // 仅将可表示且可用于后续字节长度计算的几何信息写入输出。
    if (size != 0 && lastLba != UINT64_MAX) {
        blockCount = lastLba + 1;
        blockSize = size;
    }
    return HDF_SUCCESS;
}

int32_t BlockStorageDdkService::Read(uint64_t deviceId, const BlockStorageIORequest &request,
    BlockStorageResponse &response)
{
    return TransferBlocks(deviceId, request, true, response);
}

int32_t BlockStorageDdkService::Write(uint64_t deviceId, const BlockStorageIORequest &request,
    BlockStorageResponse &response)
{
    return TransferBlocks(deviceId, request, false, response);
}

int32_t BlockStorageDdkService::Sync(uint64_t deviceId, BlockStorageResponse &response)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return BLOCKSTORAGE_DDK_NO_PERM;
    }
    std::shared_lock<std::shared_mutex> mapLock(devMapMutex_);
    auto *device = GetImpl(deviceId);
    if (device == nullptr) {
        return BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND;
    }
    std::lock_guard<std::mutex> ioLock(device->ioMutex);

    uint8_t cdb[kCdb10Len] = {0x35};
    return SubmitCommand(*device, cdb, sizeof(cdb), SG_DXFER_NONE, nullptr, 0, kDefaultTimeoutMs, response);
}

int32_t BlockStorageDdkService::Discard(uint64_t deviceId, uint64_t lba, uint32_t count,
    BlockStorageResponse &response)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return BLOCKSTORAGE_DDK_NO_PERM;
    }
    std::shared_lock<std::shared_mutex> mapLock(devMapMutex_);
    auto *device = GetImpl(deviceId);
    if (device == nullptr) {
        return BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND;
    }
    std::lock_guard<std::mutex> ioLock(device->ioMutex);

    if (count == 0) {
        RecordError(device, BLOCKSTORAGE_DDK_INVALID_PARAMETER);
        return BLOCKSTORAGE_DDK_INVALID_PARAMETER;
    }
    uint8_t parameters[kUnmapParamListLen] = {};
    osAdapter_->BuildUnmapParameters(parameters, lba, count);
    uint8_t cdb[kCdb10Len] = {0x42};
    cdb[8] = sizeof(parameters);
    return SubmitCommand(*device, cdb, sizeof(cdb), SG_DXFER_TO_DEV,
        parameters, sizeof(parameters), kDefaultTimeoutMs, response);
}

int32_t BlockStorageDdkService::SendSecurityCommand(uint64_t deviceId, bool isIn,
    uint8_t securityProtocol, uint16_t spSpecific, bool inc512, uint32_t memMapSize,
    uint32_t offset, uint32_t bufferLength, BlockStorageResponse &response)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return BLOCKSTORAGE_DDK_NO_PERM;
    }
    std::shared_lock<std::shared_mutex> mapLock(devMapMutex_);
    auto *device = GetImpl(deviceId);
    if (device == nullptr) {
        return BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND;
    }
    std::lock_guard<std::mutex> ioLock(device->ioMutex);

    if (inc512 && bufferLength % 512 != 0) {
        RecordError(device, BLOCKSTORAGE_DDK_INVALID_PARAMETER);
        return BLOCKSTORAGE_DDK_INVALID_PARAMETER;
    }
    uint8_t cdb[kCdb12Len] = {};
    osAdapter_->BuildCdb12(cdb, isIn ? ScsiOpcode::SECURITY_PROTOCOL_IN : ScsiOpcode::SECURITY_PROTOCOL_OUT,
        securityProtocol, spSpecific, inc512, inc512 ? bufferLength / 512 : bufferLength);
    return SubmitMappedCommand(*device, cdb, sizeof(cdb), isIn ? SG_DXFER_FROM_DEV : SG_DXFER_TO_DEV,
        memMapSize, offset, bufferLength, kDefaultTimeoutMs * kSecurityTimeoutMultiplier, response);
}

int32_t BlockStorageDdkService::GetLastError(uint64_t deviceId,  BlockStorageErrorDetail& errorDetail)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        HDF_LOGE("Close: no permission");
        return BLOCKSTORAGE_DDK_NO_PERM;
    }
    std::shared_lock<std::shared_mutex> mapLock(devMapMutex_);
    BlockStorageServiceImpl *impl = GetImpl(deviceId);
    if (impl == nullptr) {
        errorDetail = {};
        return HDF_SUCCESS;
    }
    std::lock_guard<std::mutex> ioLock(impl->ioMutex);
    errorDetail = impl->lastError;
    return HDF_SUCCESS;
}

int32_t BlockStorageDdkService::Eject(uint64_t deviceId, BlockStorageResponse &response)
{
    BlockStorageStartStopRequest request{};
    request.byte4 = 2;
    request.timeout = kDefaultTimeoutMs;
    return StartStopUnit(deviceId, request, response);
}


int32_t BlockStorageDdkService::StartStopUnit(uint64_t deviceId, const BlockStorageStartStopRequest &request,
    BlockStorageResponse &response)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return BLOCKSTORAGE_DDK_NO_PERM;
    }
    std::shared_lock<std::shared_mutex> mapLock(devMapMutex_);
    auto *device = GetImpl(deviceId);
    if (device == nullptr) {
        return BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND;
    }
    std::lock_guard<std::mutex> ioLock(device->ioMutex);

    uint8_t cdb[kCdb6Len] = {0x1B, request.byte1, 0, 0, request.byte4, request.control};
    return SubmitCommand(*device, cdb, sizeof(cdb), SG_DXFER_NONE, nullptr, 0, request.timeout, response);
}

int32_t BlockStorageDdkService::TransferBlocks(uint64_t deviceId, const BlockStorageIORequest &request,
    bool isRead, BlockStorageResponse &response)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return BLOCKSTORAGE_DDK_NO_PERM;
    }
    std::shared_lock<std::shared_mutex> mapLock(devMapMutex_);
    auto *device = GetImpl(deviceId);
    if (device == nullptr) {
        return BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND;
    }
    std::lock_guard<std::mutex> ioLock(device->ioMutex);

    uint64_t bytes = static_cast<uint64_t>(request.count) * device->blockSize;
    if (request.count == 0 || device->blockSize == 0 || bytes > UINT32_MAX || request.bufferLength != bytes) {
        RecordError(device, BLOCKSTORAGE_DDK_INVALID_PARAMETER);
        return BLOCKSTORAGE_DDK_INVALID_PARAMETER;
    }
    CdbDecision command = DecideCdbType(device, request.lba, request.count, isRead);
    uint8_t cdb[kCdb16Len] = {};
    if (command.cdbLen == kCdb16Len) {
        osAdapter_->BuildCdb16(cdb, command.opcode, request.lba, request.count);
    } else {
        osAdapter_->BuildCdb10(cdb, command.opcode, static_cast<uint32_t>(request.lba),
            static_cast<uint16_t>(request.count));
    }
    return SubmitMappedCommand(*device, cdb, command.cdbLen, isRead ? SG_DXFER_FROM_DEV : SG_DXFER_TO_DEV,
        request.memMapSize, request.offset, request.bufferLength, kDefaultTimeoutMs, response);
}

int32_t BlockStorageDdkService::SubmitMappedCommand(BlockStorageServiceImpl &device, const uint8_t *cdb,
    uint8_t cdbLen, int32_t direction, uint32_t memMapSize, uint32_t offset, uint32_t length,
    uint32_t timeout, BlockStorageResponse &response)
{
    if (memMapSize == 0 || length == 0 || offset > memMapSize || length > memMapSize - offset) {
        HDF_LOGE("%{public}s: invalid mapped range, size=%{public}u offset=%{public}u length=%{public}u",
            __func__, memMapSize, offset, length);
        RecordError(&device, BLOCKSTORAGE_DDK_INVALID_PARAMETER);
        return BLOCKSTORAGE_DDK_INVALID_PARAMETER;
    }
    struct stat backing{};
    if (fstat(device.memMapFd, &backing) != 0) {
        HDF_LOGE("%{public}s: fstat failed, errno=%{public}d", __func__, errno);
        RecordError(&device, BLOCKSTORAGE_DDK_IO_ERROR);
        return BLOCKSTORAGE_DDK_IO_ERROR;
    }
    if (backing.st_size < 0 || static_cast<uint64_t>(backing.st_size) < memMapSize) {
        HDF_LOGE("%{public}s: backing file too small, requested=%{public}u", __func__, memMapSize);
        RecordError(&device, BLOCKSTORAGE_DDK_INVALID_PARAMETER);
        return BLOCKSTORAGE_DDK_INVALID_PARAMETER;
    }
    const uint32_t mapLength = offset + length;
    auto *base = static_cast<uint8_t *>(mmap(nullptr, mapLength, PROT_READ | PROT_WRITE,
        MAP_SHARED, device.memMapFd, 0));
    if (base == MAP_FAILED) {
        HDF_LOGE("%{public}s: mmap failed, errno=%{public}d", __func__, errno);
        RecordError(&device, BLOCKSTORAGE_DDK_MEMORY_ERROR);
        return BLOCKSTORAGE_DDK_MEMORY_ERROR;
    }
    MemMapGuard mapping(base, mapLength);
    if (direction == SG_DXFER_FROM_DEV && memset_s(base + offset, length, 0, length) != EOK) {
        HDF_LOGE("%{public}s: failed to initialize receive range", __func__);
        RecordError(&device, BLOCKSTORAGE_DDK_MEMORY_ERROR);
        return BLOCKSTORAGE_DDK_MEMORY_ERROR;
    }
    return SubmitCommand(device, cdb, cdbLen, direction, base + offset, length, timeout, response);
}

int32_t BlockStorageDdkService::SubmitCommand(BlockStorageServiceImpl &device, const uint8_t *cdb,
    uint8_t cdbLen, int32_t direction, uint8_t *buffer, uint32_t length, uint32_t timeout,
    BlockStorageResponse &response)
{
    ScsiResponse completion{};
    int32_t result = osAdapter_->SendScsiCommand(device.sgFd, cdb, cdbLen, direction,
        buffer, length, timeout, completion);
    if (result != HDF_SUCCESS) {
        RecordError(&device, result, completion);
        return result;
    }
    CopyDeviceResponse(completion, response);
    return HDF_SUCCESS;
}

} // namespace V1_0
} // namespace BlockstorageDdk
} // namespace Usb
} // namespace HDI
} // namespace OHOS
