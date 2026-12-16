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

/**
 * @file blockstorage_liteos_adapter.cpp
 *
 * @brief LiteOS stub adapter — returns errors for all operations.
 *
 * LiteOS does not have /dev/sg* nodes or SG_IO ioctl. CDB encoding helpers
 * are implemented for portability, but OpenDevice / SendScsiCommand always
 * return NOT_SUPPORTED.
 */

#include "blockstorage_liteos_adapter.h"

#include <cstring>

#include "blockstorage_ddk_err_code.h"
#include "usbd_wrapper.h"

#define HDF_LOG_TAG blockstorage_liteos_adapter

namespace OHOS {
namespace HDI {
namespace Usb {
namespace BlockstorageDdk {
namespace V1_0 {

static constexpr uint8_t kCdb6Len  = 6;
static constexpr uint8_t kCdb10Len = 10;
static constexpr uint8_t kCdb16Len = 16;

static inline void SetBe16(uint8_t *buf, uint32_t offset, uint16_t val)
{
    buf[offset]     = static_cast<uint8_t>((val >> 8) & 0xFF);
    buf[offset + 1] = static_cast<uint8_t>(val & 0xFF);
}

static inline void SetBe32(uint8_t *buf, uint32_t offset, uint32_t val)
{
    buf[offset]     = static_cast<uint8_t>((val >> 24) & 0xFF);
    buf[offset + 1] = static_cast<uint8_t>((val >> 16) & 0xFF);
    buf[offset + 2] = static_cast<uint8_t>((val >> 8)  & 0xFF);
    buf[offset + 3] = static_cast<uint8_t>(val & 0xFF);
}

static inline void SetBe64(uint8_t *buf, uint32_t offset, uint64_t val)
{
    buf[offset]     = static_cast<uint8_t>((val >> 56) & 0xFF);
    buf[offset + 1] = static_cast<uint8_t>((val >> 48) & 0xFF);
    buf[offset + 2] = static_cast<uint8_t>((val >> 40) & 0xFF);
    buf[offset + 3] = static_cast<uint8_t>((val >> 32) & 0xFF);
    buf[offset + 4] = static_cast<uint8_t>((val >> 24) & 0xFF);
    buf[offset + 5] = static_cast<uint8_t>((val >> 16) & 0xFF);
    buf[offset + 6] = static_cast<uint8_t>((val >> 8)  & 0xFF);
    buf[offset + 7] = static_cast<uint8_t>(val & 0xFF);
}

int32_t LiteOsBlockStorageiOsAdapter::OpenDevice(uint32_t busNum, uint32_t devAddr,
    uint8_t interfaceIndex, int32_t &devFd, AdapterDeviceInfo *info)
{
    (void)busNum; (void)devAddr; (void)interfaceIndex;
    devFd = -1;
    if (info != nullptr) {
        info->Clear();
    }
    return BLOCKSTORAGE_DDK_NOT_SUPPORTED;
}

void LiteOsBlockStorageiOsAdapter::CloseDevice(int32_t devFd)
{
    (void)devFd;
}

int32_t LiteOsBlockStorageiOsAdapter::SendScsiCommand(int32_t devFd,
    const uint8_t *cdb, uint8_t cdbLen,
    int32_t dataTransferDirection,
    uint8_t *buffer, uint32_t bufferSize,
    uint32_t timeout,
    ScsiResponse &response)
{
    (void)devFd; (void)cdb; (void)cdbLen;
    (void)dataTransferDirection; (void)buffer; (void)bufferSize; (void)timeout;
    (void)response;
    return BLOCKSTORAGE_DDK_NOT_SUPPORTED;
}

void LiteOsBlockStorageiOsAdapter::BuildCdb6(uint8_t *cdb, ScsiOpcode op,
    uint32_t lba, uint8_t transferLen, uint8_t lun)
{
    (void)memset(cdb, 0, kCdb6Len);
    cdb[0] = static_cast<uint8_t>(op);
    cdb[1] = static_cast<uint8_t>(((lba >> 16) & 0x1F) | ((lun & 0x07) << 5));
    SetBe16(cdb, 2, static_cast<uint16_t>(lba & 0xFFFF));
    cdb[4] = transferLen;
}

void LiteOsBlockStorageiOsAdapter::BuildCdb10(uint8_t *cdb, ScsiOpcode op,
    uint32_t lba, uint16_t transferLen)
{
    (void)memset(cdb, 0, kCdb10Len);
    cdb[0] = static_cast<uint8_t>(op);
    SetBe32(cdb, 2, lba);
    SetBe16(cdb, 7, transferLen);
}

void LiteOsBlockStorageiOsAdapter::BuildCdb16(uint8_t *cdb, ScsiOpcode op,
    uint64_t lba, uint32_t transferLen)
{
    (void)memset(cdb, 0, kCdb16Len);
    cdb[0] = static_cast<uint8_t>(op);
    SetBe64(cdb, 2, lba);
    SetBe32(cdb, 10, transferLen);
}

uint32_t LiteOsBlockStorageiOsAdapter::BuildUnmapParameters(uint8_t *params,
    uint64_t lba, uint32_t blockCount)
{
    static constexpr uint8_t kUnmapParamListLen = 24;
    (void)memset(params, 0, kUnmapParamListLen);
    params[0] = 0x00; params[1] = 0x16;
    params[2] = 0x00; params[3] = 0x10;
    SetBe64(params, 8, lba);
    SetBe32(params, 16, blockCount);
    return kUnmapParamListLen;
}

} // namespace V1_0
} // namespace BlockstorageDdk
} // namespace Usb
} // namespace HDI
} // namespace OHOS
