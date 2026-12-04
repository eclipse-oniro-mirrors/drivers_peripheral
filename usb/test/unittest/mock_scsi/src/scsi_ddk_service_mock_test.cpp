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

/* HDI framework entry point exported by scsi_ddk_service.cpp. */
extern "C" IScsiPeripheralDdk *ScsiPeripheralDdkImplGetInstance(void);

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

constexpr uint8_t SCSI_OP_TEST_UNIT_READY = 0x00;
constexpr uint8_t SCSI_OP_REQUEST_SENSE = 0x03;
constexpr uint8_t SCSI_OP_INQUIRY = 0x12;
constexpr uint32_t CAPACITY_CDB_LENGTH = 10;
constexpr uint32_t READ_WRITE_CDB_LENGTH = 10;
constexpr uint32_t SIX_BYTE_CDB_LENGTH = 6;

constexpr uint32_t CUSTOM_LBA = 0x12345678;
constexpr uint16_t CUSTOM_TRANSFER_LENGTH = 0x0102;
constexpr uint8_t CUSTOM_BYTE1 = 0x08;
constexpr uint8_t CUSTOM_BYTE6 = 0x40;
constexpr uint8_t CUSTOM_CONTROL = 0x1D;
constexpr uint32_t CUSTOM_IO_MEM_MAP_SIZE =
    static_cast<uint32_t>(CUSTOM_TRANSFER_LENGTH) * mock_scsi::MOCK_SCSI_DEFAULT_BLOCK_SIZE;

constexpr uint32_t LARGE_BLOCK_SIZE = 0x100000;
constexpr uint16_t OVERSIZED_TRANSFER_BLOCKS = 4096;
constexpr uint32_t SMALL_MEM_MAP_SIZE = 64;
constexpr uint16_t SHORT_INQUIRY_ALLOCATION = 8;
constexpr size_t MAX_SENSE_DATA_LEN = 252;
constexpr uint8_t MAX_SENSE_ALLOCATION = 255;
constexpr int32_t RESIDUAL_LENGTH = 100;
constexpr int32_t TRUNCATED_CAPACITY_RESID = 4;
constexpr int32_t INVALID_FD = -1;

constexpr uint16_t CUSTOM_HOST_STATUS = 0x0002;
constexpr uint16_t CUSTOM_DRIVER_STATUS = 0x0004;
constexpr uint32_t CUSTOM_DURATION = 9;
constexpr uint8_t CUSTOM_DEVICE_TYPE = 0x05;
constexpr const char *CUSTOM_VENDOR = "ACME    ";
constexpr const char *CUSTOM_PRODUCT = "MOCK DISK       ";
constexpr const char *CUSTOM_REVISION = "2.0 ";
constexpr const char *CUSTOM_SYSFS_PATH = "/dev/sg7";
constexpr uint8_t SENSE_ASCQ_NONE = 0;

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

    ScsiPeripheralIORequest MakeIoRequest(uint16_t transferLength, uint32_t memMapSize)
    {
        ScsiPeripheralIORequest request {};
        request.transferLength = transferLength;
        request.memMapSize = memMapSize;
        request.timeout = TEST_TIMEOUT_MS;
        return request;
    }

    ScsiPeripheralVerifyRequest MakeVerifyRequest(uint16_t verificationLength)
    {
        ScsiPeripheralVerifyRequest request {};
        request.verificationLength = verificationLength;
        request.timeout = TEST_TIMEOUT_MS;
        return request;
    }

    std::shared_ptr<ScsiOsAdapter> adapter_;
    std::unique_ptr<ScsiDdkService> service_;
    ScsiPeripheralDevice device_;
    bool opened_ = false;
};

void ExpectCdbEquals(const std::vector<uint8_t> &actual, const std::vector<uint8_t> &expected)
{
    ASSERT_EQ(actual.size(), expected.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(actual[i], expected[i]) << "CDB byte " << i;
    }
}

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

HWTEST_F(ScsiMockTest, InitAndReleaseFollowPermission, TestSize.Level1)
{
    EXPECT_EQ(service_->Init(), HDF_SUCCESS);
    EXPECT_EQ(service_->Release(), HDF_SUCCESS);
    EXPECT_TRUE(mock_scsi::IsPermissionGranted());

    mock_scsi::SetPermissionGranted(false);
    EXPECT_EQ(service_->Init(), SCSIPERIPHERAL_DDK_NO_PERM);
    EXPECT_EQ(service_->Release(), SCSIPERIPHERAL_DDK_NO_PERM);
}

HWTEST_F(ScsiMockTest, AllOperationsDeniedWithoutPermission, TestSize.Level1)
{
    mock_scsi::SetPermissionGranted(false);

    ScsiPeripheralDevice dev {};
    ScsiPeripheralResponse response {};
    ScsiPeripheralCapacityInfo capacityInfo {};
    ScsiPeripheralInquiryInfo inquiryInfo {};
    ScsiPeripheralReadCapacityRequest capacityRequest {};
    ScsiPeripheralTestUnitReadyRequest readyRequest {};
    ScsiPeripheralInquiryRequest inquiryRequest {};
    ScsiPeripheralRequestSenseRequest senseRequest {};
    ScsiPeripheralIORequest ioRequest {};
    ScsiPeripheralVerifyRequest verifyRequest {};
    ScsiPeripheralRequest rawRequest {};
    int32_t memMapFd = INVALID_FD;

    EXPECT_EQ(service_->Init(), SCSIPERIPHERAL_DDK_NO_PERM);
    EXPECT_EQ(service_->Release(), SCSIPERIPHERAL_DDK_NO_PERM);
    EXPECT_EQ(service_->Open(TEST_DEVICE_ID, TEST_INTERFACE_INDEX, dev, memMapFd), SCSIPERIPHERAL_DDK_NO_PERM);
    EXPECT_EQ(service_->Close(dev), SCSIPERIPHERAL_DDK_NO_PERM);
    EXPECT_EQ(service_->ReadCapacity10(dev, capacityRequest, capacityInfo, response), SCSIPERIPHERAL_DDK_NO_PERM);
    EXPECT_EQ(service_->TestUnitReady(dev, readyRequest, response), SCSIPERIPHERAL_DDK_NO_PERM);
    EXPECT_EQ(service_->Inquiry(dev, inquiryRequest, inquiryInfo, response), SCSIPERIPHERAL_DDK_NO_PERM);
    EXPECT_EQ(service_->RequestSense(dev, senseRequest, response), SCSIPERIPHERAL_DDK_NO_PERM);
    EXPECT_EQ(service_->Read10(dev, ioRequest, response), SCSIPERIPHERAL_DDK_NO_PERM);
    EXPECT_EQ(service_->Write10(dev, ioRequest, response), SCSIPERIPHERAL_DDK_NO_PERM);
    EXPECT_EQ(service_->Verify10(dev, verifyRequest, response), SCSIPERIPHERAL_DDK_NO_PERM);
    EXPECT_EQ(service_->SendRequestByCDB(dev, rawRequest, response), SCSIPERIPHERAL_DDK_NO_PERM);
}

HWTEST_F(ScsiMockTest, NullAdapterReturnsInvalidOperation, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);

    std::shared_ptr<ScsiOsAdapter> nullAdapter;
    ScsiDdkService nullService(nullAdapter);

    ScsiPeripheralResponse response {};
    ScsiPeripheralCapacityInfo capacityInfo {};
    ScsiPeripheralInquiryInfo inquiryInfo {};
    ScsiPeripheralReadCapacityRequest capacityRequest {};
    ScsiPeripheralTestUnitReadyRequest readyRequest {};
    ScsiPeripheralInquiryRequest inquiryRequest {};
    inquiryRequest.allocationLength = INQUIRY_ALLOCATION_LENGTH;
    inquiryRequest.memMapSize = TEST_MEM_MAP_SIZE;
    ScsiPeripheralRequestSenseRequest senseRequest {};
    senseRequest.allocationLength = REQUEST_SENSE_ALLOCATION_LENGTH;
    ScsiPeripheralIORequest ioRequest = MakeIoRequest(1, TEST_MEM_MAP_SIZE);
    ScsiPeripheralVerifyRequest verifyRequest = MakeVerifyRequest(1);
    ScsiPeripheralRequest rawRequest {};
    rawRequest.commandDescriptorBlock = {SCSI_OP_MODE_SENSE_6, 0, MODE_SENSE_ALLOCATION_LENGTH, 0, 0, 0};
    rawRequest.dataTransferDirection = SG_DXFER_FROM_DEV;
    rawRequest.memMapSize = TEST_MEM_MAP_SIZE;

    EXPECT_EQ(nullService.ReadCapacity10(device_, capacityRequest, capacityInfo, response),
        SCSIPERIPHERAL_DDK_INVALID_OPERATION);
    EXPECT_EQ(nullService.TestUnitReady(device_, readyRequest, response), SCSIPERIPHERAL_DDK_INVALID_OPERATION);
    EXPECT_EQ(
        nullService.Inquiry(device_, inquiryRequest, inquiryInfo, response), SCSIPERIPHERAL_DDK_INVALID_OPERATION);
    EXPECT_EQ(nullService.RequestSense(device_, senseRequest, response), SCSIPERIPHERAL_DDK_INVALID_OPERATION);
    EXPECT_EQ(nullService.Read10(device_, ioRequest, response), SCSIPERIPHERAL_DDK_INVALID_OPERATION);
    EXPECT_EQ(nullService.Write10(device_, ioRequest, response), SCSIPERIPHERAL_DDK_INVALID_OPERATION);
    EXPECT_EQ(nullService.Verify10(device_, verifyRequest, response), SCSIPERIPHERAL_DDK_INVALID_OPERATION);
    EXPECT_EQ(nullService.SendRequestByCDB(device_, rawRequest, response), SCSIPERIPHERAL_DDK_INVALID_OPERATION);
}

HWTEST_F(ScsiMockTest, OpenFailsWhenReadCapacityFails, TestSize.Level1)
{
    mock_scsi::FailNextIoctl(EIO);
    EXPECT_EQ(OpenDevice(), SCSIPERIPHERAL_DDK_IO_ERROR);
    EXPECT_EQ(mock_scsi::GetRequestCount(), 1U);
    EXPECT_EQ(mock_scsi::GetLastRequest().opcode, SCSI_OP_READ_CAPACITY_10);
}

HWTEST_F(ScsiMockTest, OpenPropagatesReadCapacityTimeout, TestSize.Level1)
{
    mock_scsi::FailNextIoctl(ETIME);
    EXPECT_EQ(OpenDevice(), SCSIPERIPHERAL_DDK_TIMEOUT);
}

HWTEST_F(ScsiMockTest, OpenSucceedsWithConfiguredSysfsPath, TestSize.Level1)
{
    mock_scsi::SetSysfsPath(CUSTOM_SYSFS_PATH);
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    EXPECT_GE(device_.devFd, 0);
    EXPECT_GE(device_.memMapFd, 0);
}

HWTEST_F(ScsiMockTest, CloseWithoutOpenReturnsIoError, TestSize.Level1)
{
    ScsiPeripheralDevice dev {};
    dev.devFd = INVALID_FD;
    dev.memMapFd = INVALID_FD;
    EXPECT_EQ(service_->Close(dev), SCSIPERIPHERAL_DDK_IO_ERROR);
}

HWTEST_F(ScsiMockTest, CloseTwiceReturnsIoError, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    ASSERT_EQ(service_->Close(device_), HDF_SUCCESS);
    opened_ = false;
    EXPECT_EQ(service_->Close(device_), SCSIPERIPHERAL_DDK_IO_ERROR);
}

HWTEST_F(ScsiMockTest, CloseFailsWhenMemMapFdIsInvalid, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    device_.memMapFd = INVALID_FD;
    EXPECT_EQ(service_->Close(device_), SCSIPERIPHERAL_DDK_IO_ERROR);
    opened_ = false;
}

HWTEST_F(ScsiMockTest, ReadCapacityBuildsCdbFromRequest, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::ClearRequests();

    ScsiPeripheralReadCapacityRequest request {};
    request.lbAddress = CUSTOM_LBA;
    request.byte8 = 0x01;
    request.control = CUSTOM_CONTROL;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralCapacityInfo info {};
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->ReadCapacity10(device_, request, info, response), HDF_SUCCESS);

    mock_scsi::RecordedRequest recorded = mock_scsi::GetLastRequest();
    ExpectCdbEquals(
        recorded.cdb, {SCSI_OP_READ_CAPACITY_10, 0x00, 0x12, 0x34, 0x56, 0x78, 0x00, 0x00, 0x01, CUSTOM_CONTROL});
    EXPECT_EQ(recorded.cdb.size(), CAPACITY_CDB_LENGTH);
    EXPECT_EQ(recorded.direction, SG_DXFER_FROM_DEV);
    EXPECT_EQ(recorded.timeout, TEST_TIMEOUT_MS);
}

HWTEST_F(ScsiMockTest, ReadCapacityPropagatesResponseFields, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::SetStatus(CHECK_CONDITION, 0x01);
    mock_scsi::SetHostStatus(CUSTOM_HOST_STATUS);
    mock_scsi::SetDriverStatus(CUSTOM_DRIVER_STATUS);
    mock_scsi::SetDuration(CUSTOM_DURATION);
    mock_scsi::SetSense(SENSE_RESPONSE_CODE_CURRENT, SENSE_KEY_MEDIUM_ERROR, SENSE_ASC_WRITE_ERROR, SENSE_ASCQ_NONE);

    ScsiPeripheralReadCapacityRequest request {};
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralCapacityInfo info {};
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->ReadCapacity10(device_, request, info, response), HDF_SUCCESS);

    EXPECT_EQ(response.status, CHECK_CONDITION);
    EXPECT_EQ(response.maskedStatus, 0x01);
    EXPECT_EQ(response.hostStatus, CUSTOM_HOST_STATUS);
    EXPECT_EQ(response.driverStatus, CUSTOM_DRIVER_STATUS);
    EXPECT_EQ(response.duration, CUSTOM_DURATION);
    EXPECT_EQ(response.sbLenWr, 18U);
    EXPECT_EQ(response.resId, 0);
    EXPECT_EQ(response.transferredLength, 8);
    ASSERT_GE(response.senseData.size(), SENSE_ASC_OFFSET + 1);
    EXPECT_EQ(response.senseData[SENSE_KEY_OFFSET] & SENSE_KEY_MASK, SENSE_KEY_MEDIUM_ERROR);
    EXPECT_EQ(response.senseData[SENSE_ASC_OFFSET], SENSE_ASC_WRITE_ERROR);
}

HWTEST_F(ScsiMockTest, ReadCapacityReportsIoError, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::FailNextIoctl(EIO);

    ScsiPeripheralReadCapacityRequest request {};
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralCapacityInfo info {};
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->ReadCapacity10(device_, request, info, response), SCSIPERIPHERAL_DDK_IO_ERROR);
}

HWTEST_F(ScsiMockTest, ReadCapacityReportsTimeout, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::FailNextIoctl(ETIME);

    ScsiPeripheralReadCapacityRequest request {};
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralCapacityInfo info {};
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->ReadCapacity10(device_, request, info, response), SCSIPERIPHERAL_DDK_TIMEOUT);
}

HWTEST_F(ScsiMockTest, ReadCapacityTruncatedTransferReportsZeroTransferred, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::SetResid(TRUNCATED_CAPACITY_RESID);

    ScsiPeripheralReadCapacityRequest request {};
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralCapacityInfo info {};
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->ReadCapacity10(device_, request, info, response), HDF_SUCCESS);

    /* A short transfer cannot carry the 8-byte capacity payload, so nothing is transferred. */
    EXPECT_EQ(response.transferredLength, 0);
    EXPECT_EQ(response.resId, 8);
}

HWTEST_F(ScsiMockTest, TestUnitReadyBuildsCdbFromRequest, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::ClearRequests();

    ScsiPeripheralTestUnitReadyRequest request {};
    request.control = CUSTOM_CONTROL;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->TestUnitReady(device_, request, response), HDF_SUCCESS);

    mock_scsi::RecordedRequest recorded = mock_scsi::GetLastRequest();
    ExpectCdbEquals(recorded.cdb, {SCSI_OP_TEST_UNIT_READY, 0x00, 0x00, 0x00, 0x00, CUSTOM_CONTROL});
    EXPECT_EQ(recorded.cdb.size(), SIX_BYTE_CDB_LENGTH);
    EXPECT_EQ(recorded.direction, SG_DXFER_NONE);
}

HWTEST_F(ScsiMockTest, TestUnitReadyReportsIoError, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::FailNextIoctl(EIO);

    ScsiPeripheralTestUnitReadyRequest request {};
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->TestUnitReady(device_, request, response), SCSIPERIPHERAL_DDK_IO_ERROR);
}

HWTEST_F(ScsiMockTest, InquiryBuildsCdbFromRequest, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::ClearRequests();

    ScsiPeripheralInquiryRequest request {};
    request.byte1 = 0x01;
    request.pageCode = 0x00;
    request.allocationLength = INQUIRY_ALLOCATION_LENGTH;
    request.control = CUSTOM_CONTROL;
    request.memMapSize = TEST_MEM_MAP_SIZE;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralInquiryInfo info {};
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->Inquiry(device_, request, info, response), HDF_SUCCESS);

    mock_scsi::RecordedRequest recorded = mock_scsi::GetLastRequest();
    ExpectCdbEquals(recorded.cdb, {SCSI_OP_INQUIRY, 0x01, 0x00, 0x00, 0x24, CUSTOM_CONTROL});
    EXPECT_EQ(recorded.cdb.size(), SIX_BYTE_CDB_LENGTH);
    EXPECT_EQ(recorded.direction, SG_DXFER_FROM_DEV);
    EXPECT_EQ(recorded.dxferLen, INQUIRY_ALLOCATION_LENGTH);
}

HWTEST_F(ScsiMockTest, InquiryReportsCustomIdentity, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::SetInquiry(CUSTOM_DEVICE_TYPE, CUSTOM_VENDOR, CUSTOM_PRODUCT, CUSTOM_REVISION);

    ScsiPeripheralInquiryRequest request {};
    request.allocationLength = INQUIRY_ALLOCATION_LENGTH;
    request.memMapSize = TEST_MEM_MAP_SIZE;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralInquiryInfo info {};
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->Inquiry(device_, request, info, response), HDF_SUCCESS);

    EXPECT_EQ(info.deviceType, CUSTOM_DEVICE_TYPE);
    EXPECT_EQ(std::string(info.idVendor.begin(), info.idVendor.end()), CUSTOM_VENDOR);
    EXPECT_EQ(std::string(info.idProduct.begin(), info.idProduct.end()), CUSTOM_PRODUCT);
    EXPECT_EQ(std::string(info.revProduct.begin(), info.revProduct.end()), CUSTOM_REVISION);
}

HWTEST_F(ScsiMockTest, InquiryWithShortAllocationLeavesIdentityEmpty, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);

    ScsiPeripheralInquiryRequest request {};
    request.allocationLength = SHORT_INQUIRY_ALLOCATION;
    request.memMapSize = TEST_MEM_MAP_SIZE;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralInquiryInfo info {};
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->Inquiry(device_, request, info, response), HDF_SUCCESS);

    EXPECT_EQ(info.deviceType, mock_scsi::MOCK_SCSI_DEFAULT_DEVICE_TYPE);
    EXPECT_EQ(info.idVendor, std::vector<uint8_t>(8, 0));
    EXPECT_EQ(info.idProduct, std::vector<uint8_t>(16, 0));
}

HWTEST_F(ScsiMockTest, InquiryRejectsTooSmallMemMapSize, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);

    ScsiPeripheralInquiryRequest request {};
    request.allocationLength = INQUIRY_ALLOCATION_LENGTH;
    request.memMapSize = INQUIRY_ALLOCATION_LENGTH - 1;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralInquiryInfo info {};
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->Inquiry(device_, request, info, response), SCSIPERIPHERAL_DDK_INVALID_PARAMETER);
}

HWTEST_F(ScsiMockTest, InquiryRejectsAllocationLargerThanMemMap, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);

    ScsiPeripheralInquiryRequest request {};
    request.allocationLength = TEST_MEM_MAP_SIZE;
    request.memMapSize = SMALL_MEM_MAP_SIZE;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralInquiryInfo info {};
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->Inquiry(device_, request, info, response), SCSIPERIPHERAL_DDK_INVALID_PARAMETER);
}

HWTEST_F(ScsiMockTest, InquiryReportsMemoryErrorWhenMemMapFdIsInvalid, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    device_.memMapFd = INVALID_FD;

    ScsiPeripheralInquiryRequest request {};
    request.allocationLength = INQUIRY_ALLOCATION_LENGTH;
    request.memMapSize = TEST_MEM_MAP_SIZE;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralInquiryInfo info {};
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->Inquiry(device_, request, info, response), SCSIPERIPHERAL_DDK_MEMORY_ERROR);
}

HWTEST_F(ScsiMockTest, InquiryReportsIoError, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::FailNextIoctl(EIO);

    ScsiPeripheralInquiryRequest request {};
    request.allocationLength = INQUIRY_ALLOCATION_LENGTH;
    request.memMapSize = TEST_MEM_MAP_SIZE;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralInquiryInfo info {};
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->Inquiry(device_, request, info, response), SCSIPERIPHERAL_DDK_IO_ERROR);
}

HWTEST_F(ScsiMockTest, RequestSenseBuildsCdbFromRequest, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::ClearRequests();

    ScsiPeripheralRequestSenseRequest request {};
    request.byte1 = 0x01;
    request.allocationLength = REQUEST_SENSE_ALLOCATION_LENGTH;
    request.control = CUSTOM_CONTROL;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->RequestSense(device_, request, response), HDF_SUCCESS);

    mock_scsi::RecordedRequest recorded = mock_scsi::GetLastRequest();
    ExpectCdbEquals(
        recorded.cdb, {SCSI_OP_REQUEST_SENSE, 0x01, 0x00, 0x00, REQUEST_SENSE_ALLOCATION_LENGTH, CUSTOM_CONTROL});
    EXPECT_EQ(recorded.cdb.size(), SIX_BYTE_CDB_LENGTH);
    EXPECT_EQ(recorded.direction, SG_DXFER_FROM_DEV);
}

HWTEST_F(ScsiMockTest, RequestSenseCapsAllocationLengthAtMax, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::SetSense(SENSE_RESPONSE_CODE_CURRENT, SENSE_KEY_MEDIUM_ERROR, SENSE_ASC_WRITE_ERROR, SENSE_ASCQ_NONE);

    ScsiPeripheralRequestSenseRequest request {};
    request.allocationLength = MAX_SENSE_ALLOCATION;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->RequestSense(device_, request, response), HDF_SUCCESS);

    ASSERT_EQ(response.senseData.size(), MAX_SENSE_DATA_LEN);
    EXPECT_EQ(response.senseData[SENSE_KEY_OFFSET] & SENSE_KEY_MASK, SENSE_KEY_MEDIUM_ERROR);
    EXPECT_EQ(response.senseData[SENSE_ASC_OFFSET], SENSE_ASC_WRITE_ERROR);
}

HWTEST_F(ScsiMockTest, RequestSenseWithZeroAllocationReturnsEmptySense, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);

    ScsiPeripheralRequestSenseRequest request {};
    request.allocationLength = 0;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->RequestSense(device_, request, response), HDF_SUCCESS);
    EXPECT_TRUE(response.senseData.empty());
}

HWTEST_F(ScsiMockTest, RequestSenseReportsIoError, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::FailNextIoctl(EIO);

    ScsiPeripheralRequestSenseRequest request {};
    request.allocationLength = REQUEST_SENSE_ALLOCATION_LENGTH;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->RequestSense(device_, request, response), SCSIPERIPHERAL_DDK_IO_ERROR);
}

HWTEST_F(ScsiMockTest, Read10BuildsCdbFromRequest, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::ClearRequests();

    ScsiPeripheralIORequest request = MakeIoRequest(CUSTOM_TRANSFER_LENGTH, CUSTOM_IO_MEM_MAP_SIZE);
    request.lbAddress = CUSTOM_LBA;
    request.byte1 = CUSTOM_BYTE1;
    request.byte6 = CUSTOM_BYTE6;
    request.control = CUSTOM_CONTROL;
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->Read10(device_, request, response), HDF_SUCCESS);

    mock_scsi::RecordedRequest recorded = mock_scsi::GetLastRequest();
    ExpectCdbEquals(recorded.cdb,
        {SCSI_OP_READ_10, CUSTOM_BYTE1, 0x12, 0x34, 0x56, 0x78, CUSTOM_BYTE6, 0x01, 0x02, CUSTOM_CONTROL});
    EXPECT_EQ(recorded.cdb.size(), READ_WRITE_CDB_LENGTH);
    EXPECT_EQ(recorded.direction, SG_DXFER_FROM_DEV);
    EXPECT_EQ(recorded.lba, CUSTOM_LBA);
    EXPECT_EQ(recorded.transferLength, CUSTOM_TRANSFER_LENGTH);
}

HWTEST_F(ScsiMockTest, Read10RejectsTransferLargerThanMemMap, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);

    ScsiPeripheralIORequest request = MakeIoRequest(READ10_TRANSFER_BLOCKS, mock_scsi::MOCK_SCSI_DEFAULT_BLOCK_SIZE);
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->Read10(device_, request, response), SCSIPERIPHERAL_DDK_INVALID_PARAMETER);
}

HWTEST_F(ScsiMockTest, Read10RejectsOversizedTransfer, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    device_.lbLength = LARGE_BLOCK_SIZE;

    ScsiPeripheralIORequest request = MakeIoRequest(OVERSIZED_TRANSFER_BLOCKS, TEST_MEM_MAP_SIZE);
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->Read10(device_, request, response), SCSIPERIPHERAL_DDK_INVALID_PARAMETER);
}

HWTEST_F(ScsiMockTest, Read10ReportsMemoryErrorWhenMemMapFdIsInvalid, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    device_.memMapFd = INVALID_FD;

    ScsiPeripheralIORequest request = MakeIoRequest(1, TEST_MEM_MAP_SIZE);
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->Read10(device_, request, response), SCSIPERIPHERAL_DDK_MEMORY_ERROR);
}

HWTEST_F(ScsiMockTest, Read10ReportsIoError, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::FailNextIoctl(EIO);

    ScsiPeripheralIORequest request = MakeIoRequest(1, TEST_MEM_MAP_SIZE);
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->Read10(device_, request, response), SCSIPERIPHERAL_DDK_IO_ERROR);
}

HWTEST_F(ScsiMockTest, Read10ReportsResidualLength, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::SetResid(RESIDUAL_LENGTH);

    ScsiPeripheralIORequest request = MakeIoRequest(READ10_TRANSFER_BLOCKS, TEST_MEM_MAP_SIZE);
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->Read10(device_, request, response), HDF_SUCCESS);

    EXPECT_EQ(response.resId, RESIDUAL_LENGTH);
    EXPECT_EQ(response.transferredLength,
        static_cast<int>(READ10_TRANSFER_BLOCKS * mock_scsi::MOCK_SCSI_DEFAULT_BLOCK_SIZE) - RESIDUAL_LENGTH);
}

HWTEST_F(ScsiMockTest, Read10WithZeroTransferLengthSucceeds, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::ClearRequests();

    ScsiPeripheralIORequest request = MakeIoRequest(0, TEST_MEM_MAP_SIZE);
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->Read10(device_, request, response), HDF_SUCCESS);

    mock_scsi::RecordedRequest recorded = mock_scsi::GetLastRequest();
    EXPECT_EQ(recorded.transferLength, 0);
    EXPECT_EQ(recorded.dxferLen, 0U);
    EXPECT_EQ(response.transferredLength, 0);
}

HWTEST_F(ScsiMockTest, Read10PropagatesCheckCondition, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::SetStatus(CHECK_CONDITION, 0x01);
    mock_scsi::SetSense(SENSE_RESPONSE_CODE_CURRENT, SENSE_KEY_MEDIUM_ERROR, SENSE_ASC_WRITE_ERROR, SENSE_ASCQ_NONE);

    ScsiPeripheralIORequest request = MakeIoRequest(1, TEST_MEM_MAP_SIZE);
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->Read10(device_, request, response), HDF_SUCCESS);

    EXPECT_EQ(response.status, CHECK_CONDITION);
    ASSERT_GE(response.senseData.size(), SENSE_ASC_OFFSET + 1);
    EXPECT_EQ(response.senseData[SENSE_KEY_OFFSET] & SENSE_KEY_MASK, SENSE_KEY_MEDIUM_ERROR);
    EXPECT_EQ(response.senseData[SENSE_ASC_OFFSET], SENSE_ASC_WRITE_ERROR);
}

HWTEST_F(ScsiMockTest, Write10BuildsCdbFromRequest, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::ClearRequests();

    ScsiPeripheralIORequest request = MakeIoRequest(CUSTOM_TRANSFER_LENGTH, CUSTOM_IO_MEM_MAP_SIZE);
    request.lbAddress = CUSTOM_LBA;
    request.byte1 = CUSTOM_BYTE1;
    request.byte6 = CUSTOM_BYTE6;
    request.control = CUSTOM_CONTROL;
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->Write10(device_, request, response), HDF_SUCCESS);

    mock_scsi::RecordedRequest recorded = mock_scsi::GetLastRequest();
    ExpectCdbEquals(recorded.cdb,
        {SCSI_OP_WRITE_10, CUSTOM_BYTE1, 0x12, 0x34, 0x56, 0x78, CUSTOM_BYTE6, 0x01, 0x02, CUSTOM_CONTROL});
    EXPECT_EQ(recorded.cdb.size(), READ_WRITE_CDB_LENGTH);
    EXPECT_EQ(recorded.direction, SG_DXFER_TO_DEV);
    EXPECT_EQ(recorded.lba, CUSTOM_LBA);
    EXPECT_EQ(recorded.transferLength, CUSTOM_TRANSFER_LENGTH);
}

HWTEST_F(ScsiMockTest, Write10RejectsTransferLargerThanMemMap, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);

    ScsiPeripheralIORequest request = MakeIoRequest(READ10_TRANSFER_BLOCKS, mock_scsi::MOCK_SCSI_DEFAULT_BLOCK_SIZE);
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->Write10(device_, request, response), SCSIPERIPHERAL_DDK_INVALID_PARAMETER);
}

HWTEST_F(ScsiMockTest, Write10RejectsOversizedTransfer, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    device_.lbLength = LARGE_BLOCK_SIZE;

    ScsiPeripheralIORequest request = MakeIoRequest(OVERSIZED_TRANSFER_BLOCKS, TEST_MEM_MAP_SIZE);
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->Write10(device_, request, response), SCSIPERIPHERAL_DDK_INVALID_PARAMETER);
}

HWTEST_F(ScsiMockTest, Write10ReportsMemoryErrorWhenMemMapFdIsInvalid, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    device_.memMapFd = INVALID_FD;

    ScsiPeripheralIORequest request = MakeIoRequest(1, TEST_MEM_MAP_SIZE);
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->Write10(device_, request, response), SCSIPERIPHERAL_DDK_MEMORY_ERROR);
}

HWTEST_F(ScsiMockTest, Write10ReportsIoError, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::FailNextIoctl(EIO);

    ScsiPeripheralIORequest request = MakeIoRequest(1, TEST_MEM_MAP_SIZE);
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->Write10(device_, request, response), SCSIPERIPHERAL_DDK_IO_ERROR);
}

HWTEST_F(ScsiMockTest, Write10WithZeroTransferLengthSucceeds, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::ClearRequests();

    ScsiPeripheralIORequest request = MakeIoRequest(0, TEST_MEM_MAP_SIZE);
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->Write10(device_, request, response), HDF_SUCCESS);

    mock_scsi::RecordedRequest recorded = mock_scsi::GetLastRequest();
    EXPECT_EQ(recorded.transferLength, 0);
    EXPECT_EQ(recorded.dxferLen, 0U);
    EXPECT_FALSE(recorded.hasBuffer);
}

HWTEST_F(ScsiMockTest, Verify10BuildsCdbFromRequest, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::ClearRequests();

    ScsiPeripheralVerifyRequest request = MakeVerifyRequest(CUSTOM_TRANSFER_LENGTH);
    request.lbAddress = CUSTOM_LBA;
    request.byte1 = CUSTOM_BYTE1;
    request.byte6 = CUSTOM_BYTE6;
    request.control = CUSTOM_CONTROL;
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->Verify10(device_, request, response), HDF_SUCCESS);

    mock_scsi::RecordedRequest recorded = mock_scsi::GetLastRequest();
    ExpectCdbEquals(recorded.cdb,
        {SCSI_OP_VERIFY_10, CUSTOM_BYTE1, 0x12, 0x34, 0x56, 0x78, CUSTOM_BYTE6, 0x01, 0x02, CUSTOM_CONTROL});
    EXPECT_EQ(recorded.cdb.size(), VERIFY10_CDB_LENGTH);
    EXPECT_EQ(recorded.direction, SG_DXFER_NONE);
    EXPECT_EQ(recorded.lba, CUSTOM_LBA);
    EXPECT_EQ(recorded.transferLength, CUSTOM_TRANSFER_LENGTH);
}

HWTEST_F(ScsiMockTest, Verify10ReportsIoError, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::FailNextIoctl(EIO);

    ScsiPeripheralVerifyRequest request = MakeVerifyRequest(1);
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->Verify10(device_, request, response), SCSIPERIPHERAL_DDK_IO_ERROR);
}

HWTEST_F(ScsiMockTest, Verify10PropagatesCheckCondition, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::SetStatus(CHECK_CONDITION, 0x01);
    mock_scsi::SetSense(
        SENSE_RESPONSE_CODE_CURRENT, SENSE_KEY_ILLEGAL_REQUEST, SENSE_ASC_INVALID_FIELD, SENSE_ASCQ_NONE);

    ScsiPeripheralVerifyRequest request = MakeVerifyRequest(1);
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->Verify10(device_, request, response), HDF_SUCCESS);

    EXPECT_EQ(response.status, CHECK_CONDITION);
    ASSERT_GE(response.senseData.size(), SENSE_ASC_OFFSET + 1);
    EXPECT_EQ(response.senseData[SENSE_KEY_OFFSET] & SENSE_KEY_MASK, SENSE_KEY_ILLEGAL_REQUEST);
    EXPECT_EQ(response.senseData[SENSE_ASC_OFFSET], SENSE_ASC_INVALID_FIELD);
}

HWTEST_F(ScsiMockTest, SendRequestByCdbRejectsEmptyCdb, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);

    ScsiPeripheralRequest request {};
    request.dataTransferDirection = SG_DXFER_FROM_DEV;
    request.memMapSize = TEST_MEM_MAP_SIZE;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->SendRequestByCDB(device_, request, response), SCSIPERIPHERAL_DDK_INVALID_PARAMETER);
}

HWTEST_F(ScsiMockTest, SendRequestByCdbReportsMemoryErrorWhenMemMapFdIsInvalid, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    device_.memMapFd = INVALID_FD;

    ScsiPeripheralRequest request {};
    request.commandDescriptorBlock = {SCSI_OP_MODE_SENSE_6, 0, MODE_SENSE_ALLOCATION_LENGTH, 0, 0, 0};
    request.dataTransferDirection = SG_DXFER_FROM_DEV;
    request.memMapSize = TEST_MEM_MAP_SIZE;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->SendRequestByCDB(device_, request, response), SCSIPERIPHERAL_DDK_MEMORY_ERROR);
}

HWTEST_F(ScsiMockTest, SendRequestByCdbReportsIoError, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::FailNextIoctl(EIO);

    ScsiPeripheralRequest request {};
    request.commandDescriptorBlock = {SCSI_OP_MODE_SENSE_6, 0, MODE_SENSE_ALLOCATION_LENGTH, 0, 0, 0};
    request.dataTransferDirection = SG_DXFER_FROM_DEV;
    request.memMapSize = TEST_MEM_MAP_SIZE;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->SendRequestByCDB(device_, request, response), SCSIPERIPHERAL_DDK_IO_ERROR);
}

HWTEST_F(ScsiMockTest, SendRequestByCdbPropagatesDirectionAndResponse, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_scsi::SetStatus(CHECK_CONDITION, 0x01);
    mock_scsi::SetSense(
        SENSE_RESPONSE_CODE_CURRENT, SENSE_KEY_ILLEGAL_REQUEST, SENSE_ASC_INVALID_FIELD, SENSE_ASCQ_NONE);

    ScsiPeripheralRequest request {};
    request.commandDescriptorBlock = {SCSI_OP_MODE_SENSE_6, 0, MODE_SENSE_ALLOCATION_LENGTH, 0, 0, 0};
    request.dataTransferDirection = SG_DXFER_TO_DEV;
    request.memMapSize = TEST_MEM_MAP_SIZE;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralResponse response {};
    ASSERT_EQ(service_->SendRequestByCDB(device_, request, response), HDF_SUCCESS);

    mock_scsi::RecordedRequest recorded = mock_scsi::GetLastRequest();
    EXPECT_EQ(recorded.opcode, SCSI_OP_MODE_SENSE_6);
    EXPECT_EQ(recorded.direction, SG_DXFER_TO_DEV);
    EXPECT_EQ(recorded.dxferLen, TEST_MEM_MAP_SIZE);
    EXPECT_TRUE(recorded.hasBuffer);
    EXPECT_EQ(response.status, CHECK_CONDITION);
    ASSERT_EQ(response.senseData.size(), MAX_SENSE_DATA_LEN);
    EXPECT_EQ(response.senseData[SENSE_KEY_OFFSET] & SENSE_KEY_MASK, SENSE_KEY_ILLEGAL_REQUEST);
    EXPECT_EQ(response.senseData[SENSE_ASC_OFFSET], SENSE_ASC_INVALID_FIELD);
}

/*
 * The minimum accepted inquiry buffer is exactly 36 bytes (32-byte header plus
 * the 4-byte product revision); the size check is strict, so this boundary must
 * be accepted rather than rejected.
 */
HWTEST_F(ScsiMockTest, InquiryAcceptsMinimumMemMapSize, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);

    ScsiPeripheralInquiryRequest request {};
    request.allocationLength = INQUIRY_ALLOCATION_LENGTH;
    request.memMapSize = INQUIRY_ALLOCATION_LENGTH;
    request.timeout = TEST_TIMEOUT_MS;
    ScsiPeripheralInquiryInfo info {};
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->Inquiry(device_, request, info, response), HDF_SUCCESS);
}

/*
 * A transfer that consumes the whole mapped buffer must be accepted; the size
 * check rejects only a buffer strictly smaller than the transfer size.
 */
HWTEST_F(ScsiMockTest, Read10AcceptsExactMemMapSize, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);

    constexpr uint16_t exactBlocks = 8;
    constexpr uint32_t exactMemMapSize = exactBlocks * mock_scsi::MOCK_SCSI_DEFAULT_BLOCK_SIZE;
    ScsiPeripheralIORequest request = MakeIoRequest(exactBlocks, exactMemMapSize);
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->Read10(device_, request, response), HDF_SUCCESS);
}

HWTEST_F(ScsiMockTest, Write10AcceptsExactMemMapSize, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);

    constexpr uint16_t exactBlocks = 8;
    constexpr uint32_t exactMemMapSize = exactBlocks * mock_scsi::MOCK_SCSI_DEFAULT_BLOCK_SIZE;
    ScsiPeripheralIORequest request = MakeIoRequest(exactBlocks, exactMemMapSize);
    ScsiPeripheralResponse response {};
    EXPECT_EQ(service_->Write10(device_, request, response), HDF_SUCCESS);
}

/*
 * The HDI framework entry point must build a working service instance.
 */
HWTEST_F(ScsiMockTest, FactoryGetInstanceReturnsService, TestSize.Level1)
{
    IScsiPeripheralDdk *instance = ScsiPeripheralDdkImplGetInstance();
    ASSERT_NE(instance, nullptr);
    EXPECT_EQ(instance->Init(), HDF_SUCCESS);
    delete instance;
}
} // namespace
