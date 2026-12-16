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

#ifndef BLOCKSTORAGE_LINUX_ADAPTER_H
#define BLOCKSTORAGE_LINUX_ADAPTER_H

#include "blockstorage_os_adapter.h"

namespace OHOS {
namespace HDI {
namespace Usb {
namespace BlockstorageDdk {
namespace V1_0 {

class LinuxBlockStorageOsAdapter : public BlockStorageOsAdapter {
public:
    LinuxBlockStorageOsAdapter();
    ~LinuxBlockStorageOsAdapter() override;

    int32_t OpenDevice(uint32_t busNum, uint32_t devAddr, uint8_t interfaceIndex, int32_t &devFd, AdapterDeviceInfo *info) override;
    void CloseDevice(int32_t devFd) override;
    int32_t SendScsiCommand(int32_t devFd, const uint8_t *cdb, uint8_t cdbLen,
        int32_t dataTransferDirection, uint8_t *buffer, uint32_t bufferSize, uint32_t timeout, ScsiResponse &response) override;
    void BuildCdb6(uint8_t *cdb, ScsiOpcode op, uint32_t lba, uint8_t transferLen, uint8_t lun = 0) override;
    void BuildCdb10(uint8_t *cdb, ScsiOpcode op, uint32_t lba, uint16_t transferLen) override;
    void BuildCdb16(uint8_t *cdb, ScsiOpcode op, uint64_t lba, uint32_t transferLen) override;
    void BuildCdb12(uint8_t *cdb, ScsiOpcode op, uint8_t securityProtocol, uint16_t spSpecific, bool inc512, uint32_t allocationLength) override;
    uint32_t BuildUnmapParameters(uint8_t *params, uint64_t lba, uint32_t blockCount) override;

};

} // namespace V1_0
} // namespace BlockstorageDdk
} // namespace Usb
} // namespace HDI
} // namespace OHOS

#endif // BLOCKSTORAGE_LINUX_ADAPTER_H
