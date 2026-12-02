/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef MOCK_SCSI_CONTROL_H
#define MOCK_SCSI_CONTROL_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

/*
 * Programming interface of the fake SCSI device used by the SCSI DDK service
 * tests. The mock replaces the kernel SG_IO device: production code
 * (ScsiDdkService + LinuxScsiOsAdapter) is compiled from source and linked
 * against mock_scsi_ioctl.cpp, which intercepts open()/ioctl(SG_IO)/mmap()/
 * close()/fdsan_close_with_tag(). No real /dev/sg node, no sysfs and no disk
 * are required, so the same binary runs on a PC and on RK3568/RK7885.
 */

namespace mock_scsi {

/* Defaults of the fake device. Named so the tests stay free of magic values. */
constexpr uint32_t MOCK_SCSI_DEFAULT_BLOCK_SIZE = 512;
constexpr uint32_t MOCK_SCSI_DEFAULT_LAST_LBA = 0xFFFF;
constexpr uint32_t MOCK_SCSI_DEFAULT_DURATION_MS = 1;
constexpr int32_t MOCK_SCSI_AUTO_RESID = -1;
constexpr uint8_t MOCK_SCSI_DEFAULT_DEVICE_TYPE = 0x00;
constexpr const char *MOCK_SCSI_DEFAULT_SG_PATH = "/dev/mock_sg0";
constexpr const char *MOCK_SCSI_MEMMAP_PATH_PREFIX = "/data/chipset/el1/public/usb/scsi";
constexpr const char *MOCK_SCSI_DEFAULT_VENDOR = "MOCKVEN ";
constexpr const char *MOCK_SCSI_DEFAULT_PRODUCT = "MOCK SCSI DISK  ";
constexpr const char *MOCK_SCSI_DEFAULT_REVISION = "1.0 ";

/* How a READ10 command produces its payload. */
enum class DataMode {
    PATTERN, /* data[i] = (i % 512) % 63, a deterministic non-zero pattern */
    FIXED,   /* replay the payload configured with SetReadFixedPayload */
    ZERO,    /* always return zero filled data */
};

/* One SG_IO request observed by the fake device. */
struct RecordedRequest {
    uint8_t opcode = 0;
    std::vector<uint8_t> cdb;
    int32_t direction = 0;
    uint32_t dxferLen = 0;
    uint32_t timeout = 0;
    uint32_t lba = 0;
    uint16_t transferLength = 0;
    bool hasBuffer = false;
    std::vector<uint8_t> outData; /* payload of a TO_DEV (WRITE10) transfer */
};

/* Restores every knob to its default and clears the recorded requests. */
void Reset();

/* Fake device identity. */
void SetCapacity(uint32_t lastLba, uint32_t blockSize);
void SetInquiry(uint8_t deviceType, const std::string &vendor, const std::string &product, const std::string &revision);
void SetReadDataMode(DataMode mode);
void SetReadFixedPayload(const std::vector<uint8_t> &payload);

/* Response shaping (mirrors the fields of struct sg_io_hdr). */
void SetStatus(uint8_t status, uint8_t maskedStatus);
void SetHostStatus(uint16_t hostStatus);
void SetDriverStatus(uint16_t driverStatus);
void SetSense(uint8_t responseCode, uint8_t senseKey, uint8_t asc, uint8_t ascq);
void SetResid(int32_t resid); /* negative keeps the automatically computed value */
void SetDuration(uint32_t duration);

/* Fault injection. "times" defaults to one shot. */
void FailNextIoctl(int32_t errorCode, int times = 1);
void FailNextSgOpen(int32_t errorCode, int times = 1);
void FailNextMemMapOpen(int32_t errorCode, int times = 1);

/* Device node discovery (SysfsDevNode::FindPath test double). */
void SetSysfsFound(bool found);
void SetSysfsPath(const std::string &path);
bool IsSysfsFound();
std::string GetSysfsPath();

/* AccessToken permission test double (DdkPermissionManager). */
void SetPermissionGranted(bool granted);
bool IsPermissionGranted();

/* Observation of what production code sent to the fake device. */
void ClearRequests();
size_t GetRequestCount();
RecordedRequest GetLastRequest();
std::vector<RecordedRequest> GetRequests();

} // namespace mock_scsi

#endif // MOCK_SCSI_CONTROL_H
