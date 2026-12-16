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

#ifndef BLOCKSTORAGE_DDK_SERVICE_H
#define BLOCKSTORAGE_DDK_SERVICE_H

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <vector>

#include "v1_0/iblock_storage_peripheral_ddk.h"
#include "blockstorage_ddk_err_code.h"
#include "blockstorage_os_adapter.h"

namespace OHOS {
namespace HDI {
namespace Usb {
namespace BlockstorageDdk {
namespace V1_0 {

static constexpr uint64_t kMaxLba10Byte  = 0xFFFFFFFFULL;
static constexpr uint32_t kDefaultTimeoutMs = 2000;
static constexpr uint32_t kDefaultBlockSize  = 0;
static constexpr uint8_t  kSenseDataLen      = 18;
static constexpr uint8_t  kCdb6Len   = 6;
static constexpr uint8_t  kCdb10Len  = 10;
static constexpr uint8_t  kCdb12Len  = 12;
static constexpr uint8_t  kCdb16Len  = 16;
static constexpr uint8_t  kInquiryDataLen    = 36;
static constexpr uint8_t  kVendorIdLen       = 8;
static constexpr uint8_t  kProductIdLen      = 16;
static constexpr uint8_t  kProductRevisionLen = 4;
static constexpr uint8_t  kMaxSerialLen      = 32;
static constexpr uint32_t kUnmapParamListLen = 24;

static constexpr uint32_t kSecurityTimeoutMultiplier = 2;

// 普通读写和安全命令共享范围的表示上限。
static constexpr uint32_t kMaxMemMapSize = 0xFFFFFFFFU;

struct BlockStorageServiceImpl {
    int32_t sgFd;                // /dev/sg* file descriptor
    int32_t memMapFd;            // 本次业务共享映射的服务端后备 fd
    uint64_t deviceId;        // device identifier (upper 32 = busNum, lower 32 = devAddr)
    uint8_t interfaceIndex;
    uint32_t blockSize;
    uint64_t blockCount;
    bool use16Byte;
    int32_t pid = 0;
    std::mutex lifecycleMutex;
    bool isOpen;
    bool isClosing;
    uint32_t capabilities;       // CAP_* bitmap
    std::mutex ioMutex;
    BlockStorageDeviceInfo cachedInfo{};
    uint8_t cachedPeripheralType;
    uint8_t cachedPeripheralQualifier;
    uint8_t cachedScsiVersion;
    char cachedInquiryVendorId[9];
    char cachedInquiryProductId[17];
    char cachedInquiryProductRevision[5];

    BlockStorageErrorDetail lastError{};

    BlockStorageServiceImpl()
        : sgFd(-1), memMapFd(-1), interfaceIndex(0),
          blockSize(kDefaultBlockSize),
          blockCount(0), use16Byte(false),
          isOpen(false), isClosing(false), capabilities(0),
          cachedPeripheralType(0xFF), cachedPeripheralQualifier(0), cachedScsiVersion(0)
    {
        cachedInfo.deviceType = 0xFF;
        cachedInquiryVendorId[0] = '\0';
        cachedInquiryProductId[0] = '\0';
        cachedInquiryProductRevision[0] = '\0';
    }
};

class __attribute__((visibility("default"))) BlockStorageDdkReplyFd {
public:
    /** Starts a reply scope on the current dispatch thread. */
    BlockStorageDdkReplyFd();
    ~BlockStorageDdkReplyFd();
    BlockStorageDdkReplyFd(const BlockStorageDdkReplyFd &) = delete;
    BlockStorageDdkReplyFd &operator=(const BlockStorageDdkReplyFd &) = delete;

    /** Gives the reply scope ownership of a descriptor duplicated for the caller. */
    static int Keep(int fd);

private:
    BlockStorageDdkReplyFd *previous_ = nullptr;
    int fd_ = -1;
};

class BlockStorageDdkService : public IBlockStoragePeripheralDdk {
public:
    explicit BlockStorageDdkService(std::shared_ptr<BlockStorageOsAdapter> osAdapter);
    ~BlockStorageDdkService();

    BlockStorageDdkService(const BlockStorageDdkService &) = delete;
    BlockStorageDdkService &operator=(const BlockStorageDdkService &) = delete;
    int32_t Init() override;
    int32_t Release() override;
    int32_t Open(uint64_t deviceId, int& memMapFd) override;
    int32_t Close(uint64_t deviceId) override;
    int32_t GetDeviceInfo(uint64_t deviceId, BlockStorageDeviceInfo& info) override;
    int32_t ReadCapacity(uint64_t deviceId, uint64_t &blockCount, uint32_t &blockSize,
        BlockStorageResponse &response) override;
    int32_t Read(uint64_t deviceId, const BlockStorageIORequest &request, BlockStorageResponse &response) override;
    int32_t Write(uint64_t deviceId, const BlockStorageIORequest &request, BlockStorageResponse &response) override;
    int32_t Sync(uint64_t deviceId, BlockStorageResponse &response) override;
    int32_t Discard(uint64_t deviceId, uint64_t lba, uint32_t count, BlockStorageResponse &response) override;
    int32_t SendSecurityCommand(uint64_t deviceId, bool isIn, uint8_t securityProtocol, uint16_t spSpecific,
        bool inc512, uint32_t memMapSize, uint32_t offset, uint32_t bufferLength,
        BlockStorageResponse &response) override;
    int32_t GetLastError(uint64_t deviceId, BlockStorageErrorDetail &errorDetail) override;
    int32_t Eject(uint64_t deviceId, BlockStorageResponse &response) override;
    int32_t StartStopUnit(uint64_t deviceId, const BlockStorageStartStopRequest &request,
        BlockStorageResponse &response) override;

private:
    struct CdbDecision {
        ScsiOpcode opcode;
        uint8_t cdbLen;   // 10 or 16
    };
    static CdbDecision DecideCdbType(BlockStorageServiceImpl *dev, uint64_t lba, uint32_t blockCount, bool isRead);
    uint32_t ProbeCapabilities(BlockStorageServiceImpl *impl);
    int32_t QueryCapacity(BlockStorageServiceImpl *impl, uint64_t &blockCount, uint32_t &blockSize,
        BlockStorageResponse &response);
    int32_t TransferBlocks(uint64_t deviceId, const BlockStorageIORequest &request,
        bool isRead, BlockStorageResponse &response);
    int32_t SubmitCommand(BlockStorageServiceImpl &device, const uint8_t *cdb, uint8_t cdbLen, int32_t direction,
        uint8_t *buffer, uint32_t length, uint32_t timeout, BlockStorageResponse &response);
    int32_t SubmitMappedCommand(BlockStorageServiceImpl &device, const uint8_t *cdb, uint8_t cdbLen,
        int32_t direction, uint32_t memMapSize, uint32_t offset, uint32_t length, uint32_t timeout,
        BlockStorageResponse &response);
    static const char *SenseKeyToString(uint8_t senseKey);
    static void RecordError(BlockStorageServiceImpl *impl, int32_t errorCode, const ScsiResponse& resp);
    static void RecordError(BlockStorageServiceImpl *impl, int32_t errorCode);
    BlockStorageServiceImpl *GetImpl(uint64_t deviceId);
    void ReleaseDeviceFds(BlockStorageServiceImpl &device);
    static int32_t GetDeviceMemMapFd(int32_t &memMapFd);
    static void CloseMemMapFd(int32_t &memMapFd);

private:
    std::shared_ptr<BlockStorageOsAdapter> osAdapter_;
    std::shared_mutex devMapMutex_;
    std::map<uint64_t, std::shared_ptr<BlockStorageServiceImpl>> devMap_;
};

// Forward declaration
class LinuxBlockStorageOsAdapter;

extern "C" IBlockStoragePeripheralDdk *BlockStorageDdkImplGetInstance(void);

} // namespace V1_0
} // namespace BlockstorageDdk
} // namespace Usb
} // namespace HDI
} // namespace OHOS

#endif // BLOCKSTORAGE_DDK_SERVICE_H
