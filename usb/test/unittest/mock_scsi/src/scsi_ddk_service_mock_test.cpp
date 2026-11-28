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

/*
 * First batch of tests for the SCSI mock skeleton.
 *
 * They prove that the fake SG_IO device is wired correctly: the real
 * ScsiDdkService and LinuxScsiOsAdapter run unmodified, open()/ioctl()/mmap()
 * are served by mock_scsi_ioctl.cpp, and no /dev/sg, /sys or /data access is
 * required. More scenarios are appended to this file as the suite grows.
 */

#include <cerrno>
#include <fcntl.h>
#include <memory>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <scsi/sg.h>

#include "hdf_base.h"
#include "mock_scsi_control.h"
#include "scsi_ddk_err_code.h"
#include "scsi_ddk_service.h"
#include "scsi_linux_adapter.h"

using namespace OHOS::HDI::Usb::ScsiDdk::V1_0;
using namespace testing::ext;

namespace {
constexpr uint64_t DEVICE_ID_BUS_SHIFT = 32;
constexpr uint64_t TEST_BUS_NUM = 1;
constexpr uint64_t TEST_DEVICE_NUM = 2;
constexpr uint64_t TEST_DEVICE_ID = (TEST_BUS_NUM << DEVICE_ID_BUS_SHIFT) | TEST_DEVICE_NUM;
constexpr uint8_t TEST_INTERFACE_INDEX = 0;
constexpr uint32_t TEST_MEM_MAP_SIZE = 4096;
constexpr uint32_t TEST_TIMEOUT_MS = 5000;
constexpr uint8_t SCSI_OP_READ_CAPACITY_10 = 0x25;
constexpr uint8_t SCSI_OP_READ_10 = 0x28;
constexpr uint8_t SCSI_OP_WRITE_10 = 0x2A;
constexpr uint8_t SCSI_OP_MODE_SENSE_6 = 0x1A;
constexpr uint8_t SCSI_OP_VERIFY_10 = 0x2F;
constexpr uint8_t CHECK_CONDITION = 0x02;
constexpr uint8_t SENSE_RESPONSE_CODE_CURRENT = 0x70;
constexpr uint8_t SENSE_KEY_MEDIUM_ERROR = 0x03;
constexpr uint8_t SENSE_KEY_ILLEGAL_REQUEST = 0x05;
constexpr uint8_t SENSE_ASC_INVALID_FIELD = 0x24;
constexpr uint8_t SENSE_ASC_WRITE_ERROR = 0x11;
constexpr uint8_t SENSE_KEY_MASK = 0x0F;
constexpr size_t SENSE_KEY_OFFSET = 2;
constexpr size_t SENSE_ASC_OFFSET = 12;
constexpr uint8_t MODE_SENSE_ALLOCATION_LENGTH = 0x3F;
constexpr size_t VERIFY10_CDB_LENGTH = 10;
constexpr uint32_t INQUIRY_ALLOCATION_LENGTH = 36;
constexpr uint32_t REQUEST_SENSE_ALLOCATION_LENGTH = 18;
constexpr uint32_t READ10_TRANSFER_BLOCKS = 2;
constexpr uint32_t WRITE10_TRANSFER_BLOCKS = 1;
constexpr uint32_t CUSTOM_LAST_LBA = 0x1234;
constexpr uint32_t CUSTOM_BLOCK_SIZE = 4096;

class ScsiMockTest : public testing::Test {
public:
    void SetUp() override
    {
        mock_scsi::Reset();
        adapter_ = std::make_shared<LinuxScsiOsAdapter>();
        service_ = std::make_unique<ScsiDdkService>(adapter_);
        device_ = ScsiPeripheralDevice();
        device_.devFd = -1;
        device_.memMapFd = -1;
        opened_ = false;
    }

    void TearDown() override
    {
        if (opened_) {
            (void)service_->Close(device_);
            opened_ = false;
        }
        service_.reset();
        adapter_.reset();
        mock_scsi::Reset();
    }

    int32_t OpenDevice()
    {
        int32_t memMapFd = -1;
        int32_t ret = service_->Open(TEST_DEVICE_ID, TEST_INTERFACE_INDEX, device_, memMapFd);
        if (ret == HDF_SUCCESS) {
            opened_ = true;
        }
        return ret;
    }

    std::shared_ptr<ScsiOsAdapter> adapter_;
    std::unique_ptr<ScsiDdkService> service_;
    ScsiPeripheralDevice device_;
    bool opened_ = false;
};

HWTEST_F(ScsiMockTest, OpenSucceedsWithFakeDevice, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    EXPECT_GE(device_.devFd, 0);
    EXPECT_GE(device_.memMapFd, 0);
    EXPECT_EQ(device_.lbLength, mock_scsi::MOCK_SCSI_DEFAULT_BLOCK_SIZE);
    ASSERT_EQ(mock_scsi::GetRequestCount(), 1U); /* Open issues ReadCapacity10 */
    EXPECT_EQ(mock_scsi::GetLastRequest().opcode, SCSI_OP_READ_CAPACITY_10);
}

HWTEST_F(ScsiMockTest, OpenDeniedWithoutPermission, TestSize.Level1)
{
    mock_scsi::SetPermissionGranted(false);
    EXPECT_EQ(OpenDevice(), SCSIPERIPHERAL_DDK_NO_PERM);
}

HWTEST_F(ScsiMockTest, OpenFailsWhenDeviceNodeMissing, TestSize.Level1)
{
    mock_scsi::SetSysfsFound(false);
    EXPECT_EQ(OpenDevice(), SCSIPERIPHERAL_DDK_DEVICE_NOT_FOUND);
}

HWTEST_F(ScsiMockTest, OpenFailsWhenSgNodeCannotBeOpened, TestSize.Level1)
{
    mock_scsi::FailNextSgOpen(EIO);
    EXPECT_EQ(OpenDevice(), SCSIPERIPHERAL_DDK_IO_ERROR);
}

HWTEST_F(ScsiMockTest, OpenFailsWhenMemMapCannotBeOpened, TestSize.Level1)
{
    mock_scsi::FailNextMemMapOpen(EIO);
    EXPECT_EQ(OpenDevice(), SCSIPERIPHERAL_DDK_IO_ERROR);
}

HWTEST_F(ScsiMockTest, ReadCapacityReportsConfiguredGeometry, TestSize.Level1)
{
    mock_scsi::SetCapacity(CUSTOM_LAST_LBA, CUSTOM_BLOCK_SIZE);
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    EXPECT_EQ(device_.lbLength, CUSTOM_BLOCK_SIZE);

    ScsiPeripheralReadCapacityRequest request {};
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralCapacityInfo info {};
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->ReadCapacity10(device_, request, info, response), HDF_SUCCESS);
    EXPECT_EQ(info.lbAddress, CUSTOM_LAST_LBA);
    EXPECT_EQ(info.lbLength, CUSTOM_BLOCK_SIZE);
}

HWTEST_F(ScsiMockTest, Read10ReturnsRequestedPayload, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);

    ScsiPeripheralIORequest request {};
    request.transferLength = READ10_TRANSFER_BLOCKS;
    request.memMapSize = TEST_MEM_MAP_SIZE;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->Read10(device_, request, response), HDF_SUCCESS);

    EXPECT_EQ(
        response.transferredLength, static_cast<int>(READ10_TRANSFER_BLOCKS * mock_scsi::MOCK_SCSI_DEFAULT_BLOCK_SIZE));
    mock_scsi::RecordedRequest recorded = mock_scsi::GetLastRequest();
    EXPECT_EQ(recorded.opcode, SCSI_OP_READ_10);
    EXPECT_EQ(recorded.lba, 0U);
    EXPECT_EQ(recorded.transferLength, READ10_TRANSFER_BLOCKS);
}

HWTEST_F(ScsiMockTest, Read10ReportsTimeout, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::FailNextIoctl(ETIME);

    ScsiPeripheralIORequest request {};
    request.transferLength = READ10_TRANSFER_BLOCKS;
    request.memMapSize = TEST_MEM_MAP_SIZE;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->Read10(device_, request, response), SCSIPERIPHERAL_DDK_TIMEOUT);
}

HWTEST_F(ScsiMockTest, Write10CapturesPayload, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);

    ScsiPeripheralIORequest request {};
    request.transferLength = WRITE10_TRANSFER_BLOCKS;
    request.memMapSize = TEST_MEM_MAP_SIZE;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->Write10(device_, request, response), HDF_SUCCESS);

    mock_scsi::RecordedRequest recorded = mock_scsi::GetLastRequest();
    EXPECT_EQ(recorded.opcode, SCSI_OP_WRITE_10);
    EXPECT_EQ(recorded.direction, SG_DXFER_TO_DEV);
    EXPECT_TRUE(recorded.hasBuffer);
    EXPECT_EQ(recorded.outData.size(), mock_scsi::MOCK_SCSI_DEFAULT_BLOCK_SIZE);
}

HWTEST_F(ScsiMockTest, InquiryReportsConfiguredIdentity, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);

    ScsiPeripheralInquiryRequest request {};
    request.allocationLength = INQUIRY_ALLOCATION_LENGTH;
    request.memMapSize = TEST_MEM_MAP_SIZE;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralInquiryInfo info {};
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->Inquiry(device_, request, info, response), HDF_SUCCESS);

    EXPECT_EQ(info.deviceType, mock_scsi::MOCK_SCSI_DEFAULT_DEVICE_TYPE);
    EXPECT_EQ(std::string(info.idVendor.begin(), info.idVendor.end()), mock_scsi::MOCK_SCSI_DEFAULT_VENDOR);
    EXPECT_EQ(std::string(info.idProduct.begin(), info.idProduct.end()), mock_scsi::MOCK_SCSI_DEFAULT_PRODUCT);
    EXPECT_EQ(std::string(info.revProduct.begin(), info.revProduct.end()), mock_scsi::MOCK_SCSI_DEFAULT_REVISION);
}

HWTEST_F(ScsiMockTest, RequestSenseReturnsInjectedSense, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::SetSense(SENSE_RESPONSE_CODE_CURRENT, SENSE_KEY_MEDIUM_ERROR, SENSE_ASC_WRITE_ERROR, 0);

    ScsiPeripheralRequestSenseRequest request {};
    request.allocationLength = REQUEST_SENSE_ALLOCATION_LENGTH;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->RequestSense(device_, request, response), HDF_SUCCESS);

    ASSERT_EQ(response.senseData.size(), REQUEST_SENSE_ALLOCATION_LENGTH);
    EXPECT_EQ(response.senseData[SENSE_KEY_OFFSET] & SENSE_KEY_MASK, SENSE_KEY_MEDIUM_ERROR);
    EXPECT_EQ(response.senseData[SENSE_ASC_OFFSET], SENSE_ASC_WRITE_ERROR);
}

HWTEST_F(ScsiMockTest, TestUnitReadyPropagatesCheckCondition, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::SetStatus(CHECK_CONDITION, 0x01);
    mock_scsi::SetSense(SENSE_RESPONSE_CODE_CURRENT, SENSE_KEY_ILLEGAL_REQUEST, SENSE_ASC_INVALID_FIELD, 0);

    ScsiPeripheralTestUnitReadyRequest request {};
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->TestUnitReady(device_, request, response), HDF_SUCCESS);

    EXPECT_EQ(response.status, CHECK_CONDITION);
    ASSERT_GE(response.senseData.size(), SENSE_ASC_OFFSET + 1);
    EXPECT_EQ(response.senseData[SENSE_KEY_OFFSET] & SENSE_KEY_MASK, SENSE_KEY_ILLEGAL_REQUEST);
    EXPECT_EQ(response.senseData[SENSE_ASC_OFFSET], SENSE_ASC_INVALID_FIELD);
}

HWTEST_F(ScsiMockTest, Verify10Succeeds, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);

    ScsiPeripheralVerifyRequest request {};
    request.verificationLength = 1;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->Verify10(device_, request, response), HDF_SUCCESS);

    /* Production must build a 10-byte CDB with opcode 0x2F and a NONE-direction transfer. */
    mock_scsi::RecordedRequest recorded = mock_scsi::GetLastRequest();
    EXPECT_EQ(recorded.opcode, SCSI_OP_VERIFY_10);
    EXPECT_EQ(recorded.cdb.size(), VERIFY10_CDB_LENGTH);
    EXPECT_EQ(recorded.direction, SG_DXFER_NONE);
}

HWTEST_F(ScsiMockTest, SendRequestByCdbPassesThrough, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);

    ScsiPeripheralRequest request {};
    request.commandDescriptorBlock = {SCSI_OP_MODE_SENSE_6, 0, MODE_SENSE_ALLOCATION_LENGTH, 0, 0, 0};
    request.dataTransferDirection = SG_DXFER_FROM_DEV;
    request.memMapSize = TEST_MEM_MAP_SIZE;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->SendRequestByCDB(device_, request, response), HDF_SUCCESS);

    mock_scsi::RecordedRequest recorded = mock_scsi::GetLastRequest();
    EXPECT_EQ(recorded.opcode, SCSI_OP_MODE_SENSE_6);
    EXPECT_EQ(recorded.cdb.size(), request.commandDescriptorBlock.size());
}

HWTEST_F(ScsiMockTest, CloseReleasesFakeDevice, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    int32_t devFd = device_.devFd;
    int32_t memMapFd = device_.memMapFd;
    ASSERT_GE(devFd, 0);
    ASSERT_GE(memMapFd, 0);

    EXPECT_EQ(service_->Close(device_), HDF_SUCCESS);
    opened_ = false;

    /* Close must actually release both descriptors: fcntl on the old fd fails with EBADF. */
    errno = 0;
    int32_t devFdRet = fcntl(devFd, F_GETFD);
    int32_t devFdErrno = errno;
    EXPECT_EQ(devFdRet, -1);
    EXPECT_EQ(devFdErrno, EBADF);

    errno = 0;
    int32_t memMapFdRet = fcntl(memMapFd, F_GETFD);
    int32_t memMapFdErrno = errno;
    EXPECT_EQ(memMapFdRet, -1);
    EXPECT_EQ(memMapFdErrno, EBADF);
}
} // namespace
