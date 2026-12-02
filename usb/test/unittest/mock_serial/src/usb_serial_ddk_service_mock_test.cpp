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
 * First batch of tests for the USB serial mock skeleton.
 *
 * They prove that the fake ttyUSB device is wired correctly: the real
 * UsbSerialDdkService and LinuxUsbSerialOsAdapter run unmodified, open() is
 * served by mock_serial_ioctl.cpp with a pty pair, and no /dev/ttyUSB, /sys or
 * /data access is required. More scenarios are appended to this file as the
 * suite grows.
 */

#include <cerrno>
#include <fcntl.h>
#include <memory>
#include <termios.h>
#include <vector>

#include <gtest/gtest.h>

#include "hdf_base.h"
#include "mock_serial_control.h"
#include "usb_serial_ddk_service.h"
#include "usb_serial_linux_adapter.h"

using namespace OHOS::HDI::Usb::UsbSerialDdk::V1_0;
using namespace testing::ext;

namespace {
constexpr uint64_t DEVICE_ID_BUS_SHIFT = 32;
constexpr uint64_t TEST_BUS_NUM = 1;
constexpr uint64_t TEST_DEVICE_NUM = 2;
constexpr uint64_t TEST_DEVICE_ID = (TEST_BUS_NUM << DEVICE_ID_BUS_SHIFT) | TEST_DEVICE_NUM;
constexpr uint64_t TEST_INTERFACE_INDEX = 0;
constexpr uint64_t OUT_OF_RANGE_BUS_NUM = 256;
constexpr uint64_t OUT_OF_RANGE_DEVICE_NUM = 1;
constexpr uint64_t OUT_OF_RANGE_DEVICE_ID = (OUT_OF_RANGE_BUS_NUM << DEVICE_ID_BUS_SHIFT) | OUT_OF_RANGE_DEVICE_NUM;
constexpr uint32_t TEST_BAUD_RATE = 115200;
constexpr uint32_t INVALID_TIMEOUT_MS = 30000;
constexpr uint32_t VALID_TIMEOUT_MS = 1000;
constexpr uint32_t INVALID_FLOW_CONTROL = 3;
constexpr uint32_t UNKNOWN_FD = 0xFFFFFF;
constexpr size_t READ_BUFFER_SIZE = 64;
constexpr size_t SMALL_PAYLOAD_SIZE = 4;
constexpr uint32_t MAX_BUFFER_REQUEST = 8192;
constexpr uint8_t TEST_PAYLOAD[] = {0x01, 0x02, 0x03, 0x04};
constexpr uint8_t TEST_READ_PAYLOAD[] = {0x10, 0x20, 0x30, 0x40};
constexpr uint8_t TEST_FILL_BYTE = 0x5A;

class SerialMockTest : public testing::Test {
public:
    void SetUp() override
    {
        mock_serial::Reset();
        adapter_ = std::make_shared<LinuxUsbSerialOsAdapter>();
        service_ = std::make_unique<UsbSerialDdkService>(adapter_);
        handle_ = UsbSerialDeviceHandle();
        handle_.fd = 0;
        opened_ = false;
    }

    void TearDown() override
    {
        if (opened_) {
            (void)service_->Close(handle_);
            opened_ = false;
        }
        service_.reset();
        adapter_.reset();
        mock_serial::Reset();
    }

    int32_t OpenDevice(uint64_t deviceId = TEST_DEVICE_ID, uint64_t interfaceIndex = TEST_INTERFACE_INDEX)
    {
        int32_t ret = service_->Open(deviceId, interfaceIndex, handle_);
        if (ret == HDF_SUCCESS) {
            opened_ = true;
        }
        return ret;
    }

    std::shared_ptr<UsbSerialOsAdapter> adapter_;
    std::unique_ptr<UsbSerialDdkService> service_;
    UsbSerialDeviceHandle handle_;
    bool opened_ = false;
};

HWTEST_F(SerialMockTest, OpenSucceedsWithFakeDevice, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    EXPECT_TRUE(mock_serial::IsDeviceOpen());
    /*
     * handle_.fd is unsigned int, so "fd >= 0" would be a tautology. Assert the
     * fd handed back by the production Open() is a live descriptor instead.
     */
    int32_t fd = static_cast<int32_t>(handle_.fd);
    EXPECT_NE(fcntl(fd, F_GETFD), -1);
}

HWTEST_F(SerialMockTest, OpenDeniedWithoutPermission, TestSize.Level1)
{
    mock_serial::SetPermissionGranted(false);
    EXPECT_EQ(OpenDevice(), USB_SERIAL_DDK_NO_PERM);
}

HWTEST_F(SerialMockTest, OpenFailsWhenDeviceNodeMissing, TestSize.Level1)
{
    mock_serial::SetSysfsFound(false);
    EXPECT_EQ(OpenDevice(), USB_SERIAL_DDK_DEVICE_NOT_FOUND);
}

HWTEST_F(SerialMockTest, OpenFailsWhenTtyCannotBeOpened, TestSize.Level1)
{
    mock_serial::FailNextOpen(EIO);
    EXPECT_EQ(OpenDevice(), USB_SERIAL_DDK_IO_ERROR);
}

HWTEST_F(SerialMockTest, OpenRejectsOutOfRangeDeviceId, TestSize.Level1)
{
    EXPECT_EQ(OpenDevice(OUT_OF_RANGE_DEVICE_ID), USB_SERIAL_DDK_INVALID_PARAMETER);
}

HWTEST_F(SerialMockTest, WriteDeliversBytesToDevice, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    std::vector<uint8_t> payload(TEST_PAYLOAD, TEST_PAYLOAD + sizeof(TEST_PAYLOAD));
    uint32_t bytesWritten = 0;
    ASSERT_EQ(service_->Write(handle_, payload, bytesWritten), HDF_SUCCESS);
    EXPECT_EQ(bytesWritten, payload.size());

    std::vector<uint8_t> received = mock_serial::ReadFromDevice(READ_BUFFER_SIZE);
    EXPECT_EQ(received, payload);
}

HWTEST_F(SerialMockTest, ReadReturnsBytesFromDevice, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    std::vector<uint8_t> payload(TEST_READ_PAYLOAD, TEST_READ_PAYLOAD + sizeof(TEST_READ_PAYLOAD));
    ASSERT_EQ(mock_serial::WriteToDevice(payload), static_cast<int32_t>(payload.size()));

    std::vector<uint8_t> buffer;
    ASSERT_EQ(service_->Read(handle_, READ_BUFFER_SIZE, buffer), HDF_SUCCESS);
    EXPECT_EQ(buffer, payload);
}

HWTEST_F(SerialMockTest, ReadRejectsZeroBufferSize, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    std::vector<uint8_t> buffer;
    EXPECT_EQ(service_->Read(handle_, 0, buffer), USB_SERIAL_DDK_INVALID_PARAMETER);
}

HWTEST_F(SerialMockTest, ReadCapsRequestedSizeAtMaxBuffer, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    std::vector<uint8_t> payload(SMALL_PAYLOAD_SIZE, TEST_FILL_BYTE);
    ASSERT_EQ(mock_serial::WriteToDevice(payload), static_cast<int32_t>(payload.size()));

    std::vector<uint8_t> buffer;
    ASSERT_EQ(service_->Read(handle_, MAX_BUFFER_REQUEST, buffer), HDF_SUCCESS);
    EXPECT_EQ(buffer, payload);
}

HWTEST_F(SerialMockTest, WriteWithEmptyBufferIsNoop, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    std::vector<uint8_t> payload;
    uint32_t bytesWritten = 1;
    EXPECT_EQ(service_->Write(handle_, payload, bytesWritten), HDF_SUCCESS);
    EXPECT_EQ(bytesWritten, 0U);
}

HWTEST_F(SerialMockTest, SetBaudRateSucceeds, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    ASSERT_EQ(service_->SetBaudRate(handle_, TEST_BAUD_RATE), HDF_SUCCESS);

    /* Production must program the requested speed onto the tty; read it back. */
    struct termios tty;
    ASSERT_EQ(tcgetattr(static_cast<int32_t>(handle_.fd), &tty), 0);
    EXPECT_EQ(cfgetispeed(&tty), B115200);
    EXPECT_EQ(cfgetospeed(&tty), B115200);
}

HWTEST_F(SerialMockTest, SetParamsSucceeds, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    UsbSerialParams params {};
    params.baudRate = TEST_BAUD_RATE;
    params.nDataBits = DATA_BITS_8;
    params.nStopBits = STOP_ONE;
    params.parity = USB_SERIAL_PARITY_NONE;
    ASSERT_EQ(service_->SetParams(handle_, params), HDF_SUCCESS);

    /* Production must apply data bits / stop bits / parity onto the tty; read them back. */
    struct termios tty;
    ASSERT_EQ(tcgetattr(static_cast<int32_t>(handle_.fd), &tty), 0);
    EXPECT_EQ(tty.c_cflag & CSIZE, CS8);
    EXPECT_EQ(tty.c_cflag & CSTOPB, 0);
    EXPECT_EQ(tty.c_cflag & PARENB, 0);
    EXPECT_EQ(tty.c_cflag & PARODD, 0);
}

HWTEST_F(SerialMockTest, SetTimeoutValidatesRange, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    EXPECT_EQ(service_->SetTimeout(handle_, VALID_TIMEOUT_MS), HDF_SUCCESS);
    EXPECT_EQ(service_->SetTimeout(handle_, INVALID_TIMEOUT_MS), USB_SERIAL_DDK_INVALID_PARAMETER);
}

HWTEST_F(SerialMockTest, SetFlowControlValidatesRange, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    EXPECT_EQ(service_->SetFlowControl(handle_, USB_SERIAL_SOFTWARE_FLOW_CONTROL), HDF_SUCCESS);
    EXPECT_EQ(service_->SetFlowControl(handle_, static_cast<UsbSerialFlowControl>(INVALID_FLOW_CONTROL)),
        USB_SERIAL_DDK_INVALID_PARAMETER);
}

HWTEST_F(SerialMockTest, FlushOperationsSucceed, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    EXPECT_EQ(service_->Flush(handle_), HDF_SUCCESS);
    EXPECT_EQ(service_->FlushInput(handle_), HDF_SUCCESS);
    EXPECT_EQ(service_->FlushOutput(handle_), HDF_SUCCESS);
}

HWTEST_F(SerialMockTest, DisconnectMakesReadFail, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_serial::DisconnectDevice();

    std::vector<uint8_t> buffer;
    EXPECT_EQ(service_->Read(handle_, READ_BUFFER_SIZE, buffer), USB_SERIAL_DDK_IO_ERROR);
}

HWTEST_F(SerialMockTest, CloseReleasesFakeDevice, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    int32_t fd = static_cast<int32_t>(handle_.fd);
    ASSERT_GE(fd, 0);

    EXPECT_EQ(service_->Close(handle_), HDF_SUCCESS);
    opened_ = false;

    /* Close must release the tty fd and drop the fake device. */
    errno = 0;
    int32_t fdRet = fcntl(fd, F_GETFD);
    int32_t fdErrno = errno;
    EXPECT_EQ(fdRet, -1);
    EXPECT_EQ(fdErrno, EBADF);
    EXPECT_FALSE(mock_serial::IsDeviceOpen());
}

HWTEST_F(SerialMockTest, CloseUnknownFdIsRejected, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    UsbSerialDeviceHandle unknown = handle_;
    unknown.fd = UNKNOWN_FD;
    EXPECT_EQ(service_->Close(unknown), USB_SERIAL_DDK_INVALID_OPERATION);
}

HWTEST_F(SerialMockTest, InitAndReleaseCheckPermission, TestSize.Level1)
{
    EXPECT_EQ(service_->Init(), HDF_SUCCESS);
    EXPECT_EQ(service_->Release(), HDF_SUCCESS);
    mock_serial::SetPermissionGranted(false);
    EXPECT_EQ(service_->Init(), USB_SERIAL_DDK_NO_PERM);
    EXPECT_EQ(service_->Release(), USB_SERIAL_DDK_NO_PERM);
}
} // namespace
