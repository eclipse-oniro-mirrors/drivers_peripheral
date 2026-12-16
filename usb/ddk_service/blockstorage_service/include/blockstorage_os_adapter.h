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

#ifndef BLOCKSTORAGE_OS_ADAPTER_H
#define BLOCKSTORAGE_OS_ADAPTER_H

#include <cstdint>
#include <string>
#include <vector>

namespace OHOS {
namespace HDI {
namespace Usb {
namespace BlockstorageDdk {
namespace V1_0 {

enum class ScsiOpcode : uint8_t {
    TEST_UNIT_READY       = 0x00,
    REQUEST_SENSE         = 0x03,
    MODE_SENSE_6          = 0x1A,
    START_STOP_UNIT       = 0x1B,
    INQUIRY               = 0x12,
    READ_CAPACITY_10      = 0x25,
    READ_10               = 0x28,
    WRITE_10              = 0x2A,
    UNMAP                 = 0x42,
    READ_16               = 0x88,
    WRITE_16              = 0x8A,
    SYNC_CACHE            = 0x35,
    SECURITY_PROTOCOL_IN  = 0xA2,
    SECURITY_PROTOCOL_OUT = 0xB5,
};

struct AdapterDeviceInfo {
    uint16_t vendorId;
    uint16_t productId;
    char productName[64];
    char vendorName[64];

    void Clear()
    {
        vendorId = 0;
        productId = 0;
        productName[0] = '\0';
        vendorName[0]  = '\0';
    }
};

/** 适配器交付的本次完成记录，保留设备状态并安全计算实传长度。 */
struct ScsiResponse {
    std::vector<uint8_t> senseData;
    uint8_t status = 0;
    uint8_t maskedStatus = 0;
    uint8_t msgStatus = 0;
    uint8_t sbLenWr = 0;
    uint16_t hostStatus = 0;
    uint16_t driverStatus = 0;
    int32_t resId = 0;
    uint32_t duration = 0;
    uint32_t transferredLength = 0;
};

class BlockStorageOsAdapter {
public:
    BlockStorageOsAdapter() = default;
    virtual ~BlockStorageOsAdapter() = default;
    virtual int32_t OpenDevice(uint32_t busNum, uint32_t devAddr, uint8_t interfaceIndex, int32_t &devFd, AdapterDeviceInfo *info) = 0;
    virtual void CloseDevice(int32_t devFd) = 0;
    virtual int32_t SendScsiCommand(int32_t devFd, const uint8_t *cdb, uint8_t cdbLen, int32_t dataTransferDirection,
        uint8_t *buffer, uint32_t bufferSize, uint32_t timeout, ScsiResponse &response) = 0;
    virtual void BuildCdb6(uint8_t *cdb, ScsiOpcode op, uint32_t lba, uint8_t transferLen, uint8_t lun = 0) = 0;
    virtual void BuildCdb10(uint8_t *cdb, ScsiOpcode op, uint32_t lba, uint16_t transferLen) = 0;
    virtual void BuildCdb16(uint8_t *cdb, ScsiOpcode op, uint64_t lba, uint32_t transferLen) = 0;
    virtual void BuildCdb12(uint8_t *cdb, ScsiOpcode op, uint8_t securityProtocol, uint16_t spSpecific, bool inc512, uint32_t allocationLength) = 0;
    virtual uint32_t BuildUnmapParameters(uint8_t *params, uint64_t lba, uint32_t blockCount) = 0;
};

} // namespace V1_0
} // namespace BlockstorageDdk
} // namespace Usb
} // namespace HDI
} // namespace OHOS

#endif // BLOCKSTORAGE_OS_ADAPTER_H
