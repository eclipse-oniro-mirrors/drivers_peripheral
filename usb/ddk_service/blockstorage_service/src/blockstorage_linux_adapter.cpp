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
 * @file blockstorage_linux_adapter.cpp
 *
 * @brief Linux OS adapter — uses /dev/sg* nodes + SG_IO ioctl.
 *
 * Responsibilities (Protocol Implementation):
 *   - sg node open / close via SysfsDevNode
 *   - CDB byte encoding: ScsiOpcode → CDB bytes (pure mapping, zero business logic)
 *   - SCSI command execution via SG_IO ioctl
 *
 * No libusb, no BOT protocol (CBW/CSW), no mount.
 */

#include "blockstorage_linux_adapter.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <fcntl.h>
#include <hdf_base.h>
#include <hdf_log.h>
#include <scsi/sg.h>
#include <securec.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "blockstorage_ddk_err_code.h"
#include "ddk_sysfs_dev_node.h"
#include "usbd_wrapper.h"

#define HDF_LOG_TAG blockstorage_linux_adapter

static constexpr uint8_t kCdb6Len  = 6;
static constexpr uint8_t kCdb10Len = 10;
static constexpr uint8_t kCdb12Len = 12;
static constexpr uint8_t kCdb16Len = 16;
static constexpr uint8_t kSenseBufLen = 252;
static constexpr uint8_t kUnmapParamListLen = 24;

namespace OHOS {
namespace HDI {
namespace Usb {
namespace BlockstorageDdk {
namespace V1_0 {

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

LinuxBlockStorageOsAdapter::LinuxBlockStorageOsAdapter()
{
}

LinuxBlockStorageOsAdapter::~LinuxBlockStorageOsAdapter()
{
}

int32_t LinuxBlockStorageOsAdapter::OpenDevice(uint32_t busNum, uint32_t devAddr,
    uint8_t interfaceIndex, int32_t &devFd, AdapterDeviceInfo *info)
{
    devFd = -1;
    if (info != nullptr) {
        info->Clear();
    }

    // Use SysfsDevNode to find the sg device path (same as SCSI DDK)
    SysfsDevNode devNode(busNum, devAddr, interfaceIndex, "sg");
    std::string path;
    int32_t ret = devNode.FindPath(path);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("OpenDevice: FindPath failed, bus=%{public}u addr=%{public}u iface=%{public}u, ret=%{public}d",
            busNum, devAddr, interfaceIndex, ret);
        return BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND;
    }

    int32_t fd = open(path.c_str(), O_RDWR);
    if (fd < 0) {
        HDF_LOGE("OpenDevice: open(%{public}s) failed, errno=%{public}d", path.c_str(), errno);
        return BLOCKSTORAGE_DDK_IO_ERROR;
    }

    devFd = fd;
    HDF_LOGI("OpenDevice: opened %{public}s, fd=%{public}d", path.c_str(), fd);
    return HDF_SUCCESS;
}

void LinuxBlockStorageOsAdapter::CloseDevice(int32_t devFd)
{
    if (devFd >= 0) {
        if (close(devFd) != 0) {
            HDF_LOGW("CloseDevice: close failed, fd=%{public}d errno=%{public}d", devFd, errno);
        }
    }
}

int32_t LinuxBlockStorageOsAdapter::SendScsiCommand(int32_t devFd, const uint8_t *cdb, uint8_t cdbLen,
    int32_t dataTransferDirection, uint8_t *buffer, uint32_t bufferSize, uint32_t timeout, ScsiResponse &response)
{
    if (cdb == nullptr || cdbLen == 0 || (bufferSize != 0 && buffer == nullptr)) {
        return BLOCKSTORAGE_DDK_INVALID_PARAMETER;
    }
    uint8_t sense[kSenseBufLen] = {};
    sg_io_hdr completion{};
    completion.interface_id = 'S';
    completion.cmdp = const_cast<uint8_t *>(cdb);
    completion.cmd_len = cdbLen;
    completion.dxfer_direction = dataTransferDirection;
    completion.dxferp = buffer;
    completion.dxfer_len = bufferSize;
    completion.sbp = sense;
    completion.mx_sb_len = sizeof(sense);
    completion.timeout = timeout;

    HDF_LOGD("%{public}s: SG_IO fd=%{public}d opcode=0x%{public}02x length=%{public}u timeout=%{public}u",
        __func__, devFd, cdb[0], bufferSize, timeout);
    if (ioctl(devFd, SG_IO, &completion) < 0) {
        const int error = errno;
        const bool timedOut = error == ETIME || error == ETIMEDOUT;
        HDF_LOGE("%{public}s: SG_IO ioctl %{public}s, opcode=0x%{public}02x errno=%{public}d (%{public}s)",
            __func__, timedOut ? "timeout" : "failed", cdb[0], error, strerror(error));
        return timedOut ? BLOCKSTORAGE_DDK_TIMEOUT : BLOCKSTORAGE_DDK_IO_ERROR;
    }
    // Linux 根据设备 Sense 形成的 TARGET/MEDIUM 标记仍属于设备响应。
    const uint16_t driver = completion.driver_status & 0x0F;
    const bool timedOut = completion.host_status == 0x03 || driver == 0x06;
    const bool deviceResult = completion.host_status >= 0x10 && completion.host_status <= 0x13;
    const bool hostFailed = completion.host_status != 0 && completion.host_status != 0x0A && !deviceResult;
    const bool driverFailed = driver != 0 && driver != 0x08 && driver != 0x03;
    if (timedOut || hostFailed || driverFailed) {
        const int32_t ret = timedOut ? BLOCKSTORAGE_DDK_TIMEOUT : BLOCKSTORAGE_DDK_IO_ERROR;
        constexpr char hex[] = "0123456789ABCDEF";
        char senseHex[kSenseBufLen * 3] = {};
        const size_t length = std::min<size_t>(completion.sb_len_wr, sizeof(sense));
        for (size_t i = 0; i < length; ++i) {
            senseHex[3 * i] = hex[sense[i] >> 4];
            senseHex[3 * i + 1] = hex[sense[i] & 0x0F];
            if (i + 1 < length) {
                senseHex[3 * i + 2] = ' ';
            }
        }
        HDF_LOGE("%{public}s: SG_IO transfer failed, opcode=0x%{public}02x status=0x%{public}02x "
            "host=0x%{public}04x driver=0x%{public}04x ret=%{public}d length=%{public}u resid=%{public}d "
            "info=0x%{public}08x sb_len_wr=%{public}u sense=[%{public}s]", __func__, cdb[0], completion.status,
            completion.host_status, completion.driver_status, ret, completion.dxfer_len, completion.resid,
            completion.info, static_cast<unsigned int>(completion.sb_len_wr), senseHex);
        return ret;
    }

    ScsiResponse result{};
    result.status = completion.status;
    result.maskedStatus = completion.masked_status;
    result.msgStatus = completion.msg_status;
    result.hostStatus = completion.host_status;
    result.driverStatus = completion.driver_status;
    result.resId = completion.resid;
    result.duration = completion.duration;
    result.sbLenWr = static_cast<uint8_t>(std::min<size_t>(completion.sb_len_wr, sizeof(sense)));
    result.senseData.assign(sense, sense + result.sbLenWr);
    if (completion.resid >= 0 && static_cast<uint32_t>(completion.resid) <= bufferSize) {
        result.transferredLength = bufferSize - static_cast<uint32_t>(completion.resid);
    }
    response = std::move(result);
    return HDF_SUCCESS;
}

void LinuxBlockStorageOsAdapter::BuildCdb6(uint8_t *cdb, ScsiOpcode op, uint32_t lba, uint8_t transferLen, uint8_t lun)
{
    (void)memset_s(cdb, kCdb6Len, 0, kCdb6Len);
    cdb[0] = static_cast<uint8_t>(op);
    // Byte 1: bits [7:5] = LUN, bits [4:0] = upper 5 bits of LBA
    cdb[1] = static_cast<uint8_t>(((lba >> 16) & 0x1F) | ((lun & 0x07) << 5));
    SetBe16(cdb, 2, static_cast<uint16_t>(lba & 0xFFFF));
    cdb[4] = transferLen;
}

void LinuxBlockStorageOsAdapter::BuildCdb10(uint8_t *cdb, ScsiOpcode op, uint32_t lba, uint16_t transferLen)
{
    (void)memset_s(cdb, kCdb10Len, 0, kCdb10Len);
    cdb[0] = static_cast<uint8_t>(op);
    SetBe32(cdb, 2, lba);
    SetBe16(cdb, 7, transferLen);
}

void LinuxBlockStorageOsAdapter::BuildCdb16(uint8_t *cdb, ScsiOpcode op, uint64_t lba, uint32_t transferLen)
{
    (void)memset_s(cdb, kCdb16Len, 0, kCdb16Len);
    cdb[0] = static_cast<uint8_t>(op);
    SetBe64(cdb, 2, lba);
    SetBe32(cdb, 10, transferLen);
}

void LinuxBlockStorageOsAdapter::BuildCdb12(uint8_t *cdb, ScsiOpcode op, uint8_t securityProtocol, uint16_t spSpecific, bool inc512, uint32_t allocationLength)
{
    (void)memset_s(cdb, kCdb12Len, 0, kCdb12Len);
    cdb[0] = static_cast<uint8_t>(op);
    cdb[1] = securityProtocol;
    // Bytes 2-3: SECURITY PROTOCOL SPECIFIC (big-endian)
    SetBe16(cdb, 2, spSpecific);
    // Byte 4: bit 7 = INC_512, bits 6-0 = reserved
    if (inc512) {
        cdb[4] = 0x80;
    }
    // Byte 5: reserved (already zero)
    // Bytes 6-9: Allocation/Transfer Length (big-endian)
    SetBe32(cdb, 6, allocationLength);
    // Bytes 10-11: reserved (already zero)
}

uint32_t LinuxBlockStorageOsAdapter::BuildUnmapParameters(uint8_t *params, uint64_t lba, uint32_t blockCount)
{
    (void)memset_s(params, kUnmapParamListLen, 0, kUnmapParamListLen);

    // Bytes 0-1: Unmap Data Length = 22 (total - 2, big-endian)
    params[0] = 0x00; params[1] = 0x16;
    // Bytes 2-3: Unmap Block Descriptor Data Length = 16 (big-endian)
    params[2] = 0x00; params[3] = 0x10;
    // Bytes 8-15: UNMAP LBA (8 bytes, big-endian)
    SetBe64(params, 8, lba);
    // Bytes 16-19: Number of Logical Blocks (4 bytes, big-endian)
    SetBe32(params, 16, blockCount);

    return kUnmapParamListLen;
}

} // namespace V1_0
} // namespace BlockstorageDdk
} // namespace Usb
} // namespace HDI
} // namespace OHOS
