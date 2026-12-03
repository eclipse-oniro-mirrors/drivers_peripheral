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

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <memory>
#include <termios.h>
#include <unistd.h>
#include <vector>

#include <gtest/gtest.h>

#include "hdf_base.h"
#include "mock_serial_control.h"
#include "usb_serial_ddk_service.h"
#include "usb_serial_linux_adapter.h"

using namespace OHOS::HDI::Usb::UsbSerialDdk::V1_0;
using namespace testing::ext;

/* HDI framework entry point exported by usb_serial_ddk_service.cpp. */
extern "C" IUsbSerialDdk *UsbSerialDdkImplGetInstance(void);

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
/* UsbSerialDdkService clamps a read request to this hard limit. */
constexpr size_t MAX_BUFFER_LENGTH = 4096;
constexpr uint8_t TEST_PAYLOAD[] = {0x01, 0x02, 0x03, 0x04};
constexpr uint8_t TEST_READ_PAYLOAD[] = {0x10, 0x20, 0x30, 0x40};
constexpr uint8_t TEST_FILL_BYTE = 0x5A;

/* Device-id decoding boundaries: bus, devNum and interfaceIndex are all u8. */
constexpr uint64_t OUT_OF_RANGE_DEV_NUM = 256;
constexpr uint64_t OUT_OF_RANGE_DEV_NUM_DEVICE_ID = (TEST_BUS_NUM << DEVICE_ID_BUS_SHIFT) | OUT_OF_RANGE_DEV_NUM;
constexpr uint64_t OUT_OF_RANGE_INTERFACE_INDEX = 256;
constexpr const char *CUSTOM_SYSFS_PATH = "/dev/mock_custom_ttyUSB";

/* Line-setting values that the adapter must reject or apply. */
constexpr uint8_t INVALID_DATA_BITS = 9;
constexpr uint8_t INVALID_STOP_BITS = 3;
constexpr int32_t INVALID_PARITY = 3;
constexpr int32_t NEGATIVE_FLOW_CONTROL = -1;
constexpr uint32_t UNSUPPORTED_BAUD_RATE = 12345;
constexpr uint32_t ALTERNATE_BAUD_RATE = 9600;

/* SetTimeout accepts [-1, 25500]; both ends are inclusive. */
constexpr int32_t MAX_TIMEOUT_MS = 25500;
constexpr int32_t MIN_TIMEOUT_MS = -1;
constexpr int32_t BELOW_MIN_TIMEOUT_MS = -2;
constexpr int32_t ABOVE_MAX_TIMEOUT_MS = 25501;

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
    EXPECT_EQ(cfgetispeed(&tty), static_cast<speed_t>(B115200));
    EXPECT_EQ(cfgetospeed(&tty), static_cast<speed_t>(B115200));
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
    EXPECT_EQ(static_cast<int>(tty.c_cflag & CSIZE), CS8);
    EXPECT_EQ(static_cast<int>(tty.c_cflag & CSTOPB), 0);
    EXPECT_EQ(static_cast<int>(tty.c_cflag & PARENB), 0);
    EXPECT_EQ(static_cast<int>(tty.c_cflag & PARODD), 0);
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

/*
 * Open caches the tty fd per (deviceId, interfaceIndex, caller token). A second
 * Open of the same device must hand back the cached descriptor without
 * re-creating the pty, so the same fake device stays open.
 */
HWTEST_F(SerialMockTest, OpenTwiceReturnsCachedFd, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    uint32_t firstFd = handle_.fd;
    ASSERT_NE(fcntl(static_cast<int32_t>(firstFd), F_GETFD), -1);

    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    EXPECT_EQ(handle_.fd, firstFd);
    EXPECT_TRUE(mock_serial::IsDeviceOpen());
}

/*
 * After the cable is unplugged the cached fd is stale. Open must probe it,
 * close it and open a fresh pty so the caller can recover by re-opening.
 */
HWTEST_F(SerialMockTest, ReopenAfterDisconnectAllocatesNewFd, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_serial::DisconnectDevice();
    ASSERT_FALSE(mock_serial::IsDeviceOpen());

    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    EXPECT_TRUE(mock_serial::IsDeviceOpen());
    ASSERT_NE(fcntl(static_cast<int32_t>(handle_.fd), F_GETFD), -1);

    /* The freshly opened pty must carry data end to end. */
    std::vector<uint8_t> payload(TEST_READ_PAYLOAD, TEST_READ_PAYLOAD + sizeof(TEST_READ_PAYLOAD));
    ASSERT_EQ(mock_serial::WriteToDevice(payload), static_cast<int32_t>(payload.size()));
    std::vector<uint8_t> buffer;
    ASSERT_EQ(service_->Read(handle_, READ_BUFFER_SIZE, buffer), HDF_SUCCESS);
    EXPECT_EQ(buffer, payload);
}

HWTEST_F(SerialMockTest, OpenRejectsOutOfRangeDeviceNum, TestSize.Level1)
{
    EXPECT_EQ(OpenDevice(OUT_OF_RANGE_DEV_NUM_DEVICE_ID), USB_SERIAL_DDK_INVALID_PARAMETER);
}

HWTEST_F(SerialMockTest, OpenRejectsOutOfRangeInterfaceIndex, TestSize.Level1)
{
    EXPECT_EQ(OpenDevice(TEST_DEVICE_ID, OUT_OF_RANGE_INTERFACE_INDEX), USB_SERIAL_DDK_INVALID_PARAMETER);
}

HWTEST_F(SerialMockTest, OpenSucceedsWithConfiguredSysfsPath, TestSize.Level1)
{
    mock_serial::SetSysfsPath(CUSTOM_SYSFS_PATH);
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    EXPECT_TRUE(mock_serial::IsDeviceOpen());
    EXPECT_NE(fcntl(static_cast<int32_t>(handle_.fd), F_GETFD), -1);
}

/*
 * Every API entry point must reject a caller without the DDK permission before
 * touching the device or validating parameters.
 */
HWTEST_F(SerialMockTest, AllOperationsDeniedWithoutPermission, TestSize.Level1)
{
    mock_serial::SetPermissionGranted(false);

    UsbSerialDeviceHandle dev {};
    UsbSerialParams params {};
    std::vector<uint8_t> buffer;
    std::vector<uint8_t> payload(TEST_PAYLOAD, TEST_PAYLOAD + sizeof(TEST_PAYLOAD));
    uint32_t bytesWritten = 0;

    EXPECT_EQ(service_->Init(), USB_SERIAL_DDK_NO_PERM);
    EXPECT_EQ(service_->Release(), USB_SERIAL_DDK_NO_PERM);
    EXPECT_EQ(service_->Open(TEST_DEVICE_ID, TEST_INTERFACE_INDEX, dev), USB_SERIAL_DDK_NO_PERM);
    EXPECT_EQ(service_->Close(dev), USB_SERIAL_DDK_NO_PERM);
    EXPECT_EQ(service_->Read(dev, READ_BUFFER_SIZE, buffer), USB_SERIAL_DDK_NO_PERM);
    EXPECT_EQ(service_->Write(dev, payload, bytesWritten), USB_SERIAL_DDK_NO_PERM);
    EXPECT_EQ(service_->SetBaudRate(dev, TEST_BAUD_RATE), USB_SERIAL_DDK_NO_PERM);
    EXPECT_EQ(service_->SetParams(dev, params), USB_SERIAL_DDK_NO_PERM);
    EXPECT_EQ(service_->SetTimeout(dev, VALID_TIMEOUT_MS), USB_SERIAL_DDK_NO_PERM);
    EXPECT_EQ(service_->SetFlowControl(dev, USB_SERIAL_NO_FLOW_CONTROL), USB_SERIAL_DDK_NO_PERM);
    EXPECT_EQ(service_->Flush(dev), USB_SERIAL_DDK_NO_PERM);
    EXPECT_EQ(service_->FlushInput(dev), USB_SERIAL_DDK_NO_PERM);
    EXPECT_EQ(service_->FlushOutput(dev), USB_SERIAL_DDK_NO_PERM);
}

/*
 * A service built without an OS adapter must fail closed on every adapter-backed
 * operation instead of dereferencing the null adapter.
 */
HWTEST_F(SerialMockTest, NullAdapterReturnsInvalidOperation, TestSize.Level1)
{
    std::shared_ptr<UsbSerialOsAdapter> nullAdapter;
    UsbSerialDdkService nullService(nullAdapter);

    UsbSerialDeviceHandle dev {};
    UsbSerialParams params {};
    std::vector<uint8_t> buffer;

    EXPECT_EQ(nullService.Read(dev, READ_BUFFER_SIZE, buffer), USB_SERIAL_DDK_INVALID_OPERATION);
    EXPECT_EQ(nullService.SetBaudRate(dev, TEST_BAUD_RATE), USB_SERIAL_DDK_INVALID_OPERATION);
    EXPECT_EQ(nullService.SetParams(dev, params), USB_SERIAL_DDK_INVALID_OPERATION);
    EXPECT_EQ(nullService.SetTimeout(dev, VALID_TIMEOUT_MS), USB_SERIAL_DDK_INVALID_OPERATION);
    EXPECT_EQ(nullService.SetFlowControl(dev, USB_SERIAL_NO_FLOW_CONTROL), USB_SERIAL_DDK_INVALID_OPERATION);
    EXPECT_EQ(nullService.Flush(dev), USB_SERIAL_DDK_INVALID_OPERATION);
    EXPECT_EQ(nullService.FlushInput(dev), USB_SERIAL_DDK_INVALID_OPERATION);
    EXPECT_EQ(nullService.FlushOutput(dev), USB_SERIAL_DDK_INVALID_OPERATION);
}

/*
 * A cache hit must be served without touching the OS adapter, so a service
 * built without one can still hand back an already-opened descriptor.
 */
HWTEST_F(SerialMockTest, OpenWithNullAdapterReusesCachedFd, TestSize.Level1)
{
    std::shared_ptr<UsbSerialOsAdapter> nullAdapter;
    UsbSerialDdkService nullService(nullAdapter);
    UsbSerialDeviceHandle dev {};
    ASSERT_EQ(nullService.Open(TEST_DEVICE_ID, TEST_INTERFACE_INDEX, dev), HDF_SUCCESS);
    ASSERT_NE(fcntl(static_cast<int32_t>(dev.fd), F_GETFD), -1);

    UsbSerialDeviceHandle again {};
    ASSERT_EQ(nullService.Open(TEST_DEVICE_ID, TEST_INTERFACE_INDEX, again), HDF_SUCCESS);
    EXPECT_EQ(again.fd, dev.fd);
    EXPECT_EQ(nullService.Close(dev), HDF_SUCCESS);
}

HWTEST_F(SerialMockTest, ReadWithInvalidFdReturnsInvalidOperation, TestSize.Level1)
{
    handle_.fd = UNKNOWN_FD;
    std::vector<uint8_t> buffer;
    EXPECT_EQ(service_->Read(handle_, READ_BUFFER_SIZE, buffer), USB_SERIAL_DDK_INVALID_OPERATION);
}

/*
 * If the descriptor is released behind the service's back, read() fails with
 * EBADF, which must map to INVALID_OPERATION rather than IO_ERROR.
 */
HWTEST_F(SerialMockTest, ReadAfterExternalCloseReturnsInvalidOperation, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    ASSERT_EQ(close(static_cast<int32_t>(handle_.fd)), 0);
    opened_ = false;

    std::vector<uint8_t> buffer;
    EXPECT_EQ(service_->Read(handle_, READ_BUFFER_SIZE, buffer), USB_SERIAL_DDK_INVALID_OPERATION);
}

/*
 * With VMIN=0 the slave read returns 0 when no data is pending; that is a
 * successful read, not a disconnect. The service sizes the output vector to the
 * requested capacity before reading, so a zero-byte read leaves it at that size
 * filled with zeros rather than empty.
 */
HWTEST_F(SerialMockTest, ReadReturnsEmptyBufferWhenNoData, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    std::vector<uint8_t> buffer;
    ASSERT_EQ(service_->Read(handle_, READ_BUFFER_SIZE, buffer), HDF_SUCCESS);
    EXPECT_EQ(buffer.size(), READ_BUFFER_SIZE);
    EXPECT_EQ(std::count(buffer.begin(), buffer.end(), 0), static_cast<std::ptrdiff_t>(READ_BUFFER_SIZE));
}

HWTEST_F(SerialMockTest, WriteWithInvalidFdReturnsInvalidOperation, TestSize.Level1)
{
    handle_.fd = UNKNOWN_FD;
    std::vector<uint8_t> payload(TEST_PAYLOAD, TEST_PAYLOAD + sizeof(TEST_PAYLOAD));
    uint32_t bytesWritten = 0;
    EXPECT_EQ(service_->Write(handle_, payload, bytesWritten), USB_SERIAL_DDK_INVALID_OPERATION);
}

HWTEST_F(SerialMockTest, WriteAfterDisconnectReturnsIoError, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    mock_serial::DisconnectDevice();

    std::vector<uint8_t> payload(TEST_PAYLOAD, TEST_PAYLOAD + sizeof(TEST_PAYLOAD));
    uint32_t bytesWritten = 0;
    EXPECT_EQ(service_->Write(handle_, payload, bytesWritten), USB_SERIAL_DDK_IO_ERROR);
}

HWTEST_F(SerialMockTest, SetBaudRateWithInvalidFdReturnsInvalidOperation, TestSize.Level1)
{
    handle_.fd = UNKNOWN_FD;
    EXPECT_EQ(service_->SetBaudRate(handle_, TEST_BAUD_RATE), USB_SERIAL_DDK_INVALID_OPERATION);
}

/*
 * A rate with no matching Bxxx constant makes cfsetospeed fail, which the
 * adapter must surface as an I/O error rather than silently ignoring.
 */
HWTEST_F(SerialMockTest, SetBaudRateUnsupportedRateReturnsIoError, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    EXPECT_EQ(service_->SetBaudRate(handle_, UNSUPPORTED_BAUD_RATE), USB_SERIAL_DDK_IO_ERROR);
}

HWTEST_F(SerialMockTest, SetParamsWithInvalidFdReturnsInvalidOperation, TestSize.Level1)
{
    handle_.fd = UNKNOWN_FD;
    UsbSerialParams params {};
    params.baudRate = TEST_BAUD_RATE;
    params.nDataBits = DATA_BITS_8;
    params.nStopBits = STOP_ONE;
    params.parity = USB_SERIAL_PARITY_NONE;
    EXPECT_EQ(service_->SetParams(handle_, params), USB_SERIAL_DDK_INVALID_OPERATION);
}

HWTEST_F(SerialMockTest, SetParamsRejectsInvalidDataBits, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    UsbSerialParams params {};
    params.baudRate = TEST_BAUD_RATE;
    params.nDataBits = INVALID_DATA_BITS;
    params.nStopBits = STOP_ONE;
    params.parity = USB_SERIAL_PARITY_NONE;
    EXPECT_EQ(service_->SetParams(handle_, params), USB_SERIAL_DDK_INVALID_PARAMETER);
}

HWTEST_F(SerialMockTest, SetParamsRejectsInvalidStopBits, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    UsbSerialParams params {};
    params.baudRate = TEST_BAUD_RATE;
    params.nDataBits = DATA_BITS_8;
    params.nStopBits = INVALID_STOP_BITS;
    params.parity = USB_SERIAL_PARITY_NONE;
    EXPECT_EQ(service_->SetParams(handle_, params), USB_SERIAL_DDK_INVALID_PARAMETER);
}

HWTEST_F(SerialMockTest, SetParamsRejectsInvalidParity, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    UsbSerialParams params {};
    params.baudRate = TEST_BAUD_RATE;
    params.nDataBits = DATA_BITS_8;
    params.nStopBits = STOP_ONE;
    params.parity = static_cast<UsbSerialParity>(INVALID_PARITY);
    EXPECT_EQ(service_->SetParams(handle_, params), USB_SERIAL_DDK_INVALID_PARAMETER);
}

/*
 * A non-default but valid combination (7 data bits, two stop bits, even parity,
 * 9600 baud) must be accepted and programmed onto the tty. A pty normalises the
 * character size to 8 bits and drops parity enable, so only the baud rate and
 * stop-bit settings are observable through tcgetattr here.
 */
HWTEST_F(SerialMockTest, SetParamsAppliesAlternateLineSettings, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    UsbSerialParams params {};
    params.baudRate = ALTERNATE_BAUD_RATE;
    params.nDataBits = DATA_BITS_7;
    params.nStopBits = STOP_TWO;
    params.parity = USB_SERIAL_PARITY_EVEN;
    ASSERT_EQ(service_->SetParams(handle_, params), HDF_SUCCESS);

    struct termios tty;
    ASSERT_EQ(tcgetattr(static_cast<int32_t>(handle_.fd), &tty), 0);
    EXPECT_EQ(cfgetispeed(&tty), static_cast<speed_t>(B9600));
    EXPECT_EQ(cfgetospeed(&tty), static_cast<speed_t>(B9600));
    EXPECT_NE(tty.c_cflag & CSTOPB, 0U);
}

/*
 * The accepted timeout range is [-1, 25500]; both ends inclusive, one past each
 * end rejected.
 */
HWTEST_F(SerialMockTest, SetTimeoutBoundaryValues, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    EXPECT_EQ(service_->SetTimeout(handle_, MIN_TIMEOUT_MS), HDF_SUCCESS);
    EXPECT_EQ(service_->SetTimeout(handle_, 0), HDF_SUCCESS);
    EXPECT_EQ(service_->SetTimeout(handle_, MAX_TIMEOUT_MS), HDF_SUCCESS);
    EXPECT_EQ(service_->SetTimeout(handle_, BELOW_MIN_TIMEOUT_MS), USB_SERIAL_DDK_INVALID_PARAMETER);
    EXPECT_EQ(service_->SetTimeout(handle_, ABOVE_MAX_TIMEOUT_MS), USB_SERIAL_DDK_INVALID_PARAMETER);
}

HWTEST_F(SerialMockTest, SetTimeoutWithInvalidFdReturnsInvalidOperation, TestSize.Level1)
{
    handle_.fd = UNKNOWN_FD;
    EXPECT_EQ(service_->SetTimeout(handle_, VALID_TIMEOUT_MS), USB_SERIAL_DDK_INVALID_OPERATION);
}

HWTEST_F(SerialMockTest, SetFlowControlHardwareAppliesCrtscts, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    ASSERT_EQ(service_->SetFlowControl(handle_, USB_SERIAL_HARDWARE_FLOW_CONTROL), HDF_SUCCESS);

    struct termios tty;
    ASSERT_EQ(tcgetattr(static_cast<int32_t>(handle_.fd), &tty), 0);
    EXPECT_NE(tty.c_cflag & CRTSCTS, 0U);
}

HWTEST_F(SerialMockTest, SetFlowControlRejectsNegativeValue, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    EXPECT_EQ(service_->SetFlowControl(handle_, static_cast<UsbSerialFlowControl>(NEGATIVE_FLOW_CONTROL)),
        USB_SERIAL_DDK_INVALID_PARAMETER);
}

HWTEST_F(SerialMockTest, SetFlowControlWithInvalidFdReturnsInvalidOperation, TestSize.Level1)
{
    handle_.fd = UNKNOWN_FD;
    EXPECT_EQ(service_->SetFlowControl(handle_, USB_SERIAL_SOFTWARE_FLOW_CONTROL), USB_SERIAL_DDK_INVALID_OPERATION);
}

HWTEST_F(SerialMockTest, FlushWithInvalidFdReturnsInvalidOperation, TestSize.Level1)
{
    handle_.fd = UNKNOWN_FD;
    EXPECT_EQ(service_->Flush(handle_), USB_SERIAL_DDK_INVALID_OPERATION);
    EXPECT_EQ(service_->FlushInput(handle_), USB_SERIAL_DDK_INVALID_OPERATION);
    EXPECT_EQ(service_->FlushOutput(handle_), USB_SERIAL_DDK_INVALID_OPERATION);
}

HWTEST_F(SerialMockTest, CloseTwiceReturnsInvalidOperation, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    ASSERT_EQ(service_->Close(handle_), HDF_SUCCESS);
    opened_ = false;
    EXPECT_EQ(service_->Close(handle_), USB_SERIAL_DDK_INVALID_OPERATION);
}

/*
 * If the descriptor was released behind the service's back, Close must map the
 * EBADF from fdsan_close_with_tag to INVALID_OPERATION rather than IO_ERROR.
 */
HWTEST_F(SerialMockTest, CloseAfterFdExternallyClosedReturnsInvalidOperation, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    int32_t fd = static_cast<int32_t>(handle_.fd);
    ASSERT_EQ(close(fd), 0);
    opened_ = false;

    EXPECT_EQ(service_->Close(handle_), USB_SERIAL_DDK_INVALID_OPERATION);
}

/*
 * SetParams must accept every supported data-bit width; 5 and 6 bits exercise
 * the non-default switch arms of the adapter.
 */
HWTEST_F(SerialMockTest, SetParamsAcceptsAllDataBits, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    UsbSerialParams params {};
    params.baudRate = TEST_BAUD_RATE;
    params.nStopBits = STOP_ONE;
    params.parity = USB_SERIAL_PARITY_NONE;

    /* A pty rejects a direct CS5->CS6 transition, so step through CS6 first. */
    params.nDataBits = DATA_BITS_6;
    EXPECT_EQ(service_->SetParams(handle_, params), HDF_SUCCESS);
    params.nDataBits = DATA_BITS_5;
    EXPECT_EQ(service_->SetParams(handle_, params), HDF_SUCCESS);
}

HWTEST_F(SerialMockTest, SetParamsAcceptsOddParity, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    UsbSerialParams params {};
    params.baudRate = TEST_BAUD_RATE;
    params.nDataBits = DATA_BITS_8;
    params.nStopBits = STOP_ONE;
    params.parity = USB_SERIAL_PARITY_ODD;
    EXPECT_EQ(service_->SetParams(handle_, params), HDF_SUCCESS);
}

/*
 * An unsupported baud rate fails inside the adapter's SetSpeed; SetParams must
 * propagate that I/O error instead of the success of the later steps.
 */
HWTEST_F(SerialMockTest, SetParamsRejectsUnsupportedBaud, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    UsbSerialParams params {};
    params.baudRate = UNSUPPORTED_BAUD_RATE;
    params.nDataBits = DATA_BITS_8;
    params.nStopBits = STOP_ONE;
    params.parity = USB_SERIAL_PARITY_NONE;
    EXPECT_EQ(service_->SetParams(handle_, params), USB_SERIAL_DDK_IO_ERROR);
}

/*
 * The HDI framework entry point must build a working service instance.
 */
HWTEST_F(SerialMockTest, FactoryGetInstanceReturnsService, TestSize.Level1)
{
    IUsbSerialDdk *instance = UsbSerialDdkImplGetInstance();
    ASSERT_NE(instance, nullptr);
    EXPECT_EQ(instance->Init(), HDF_SUCCESS);
    delete instance;
}

/*
 * The timeout is expressed through VTIME/VMIN: -1 blocks until one byte is
 * available, 0 is non-blocking, and a positive value is timeout/100 seconds
 * with VMIN cleared.
 */
HWTEST_F(SerialMockTest, SetTimeoutAppliesTermiosValues, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    int32_t fd = static_cast<int32_t>(handle_.fd);
    struct termios tty;

    ASSERT_EQ(service_->SetTimeout(handle_, 1000), HDF_SUCCESS);
    ASSERT_EQ(tcgetattr(fd, &tty), 0);
    EXPECT_EQ(tty.c_cc[VTIME], 10);
    EXPECT_EQ(tty.c_cc[VMIN], 0);

    ASSERT_EQ(service_->SetTimeout(handle_, MIN_TIMEOUT_MS), HDF_SUCCESS);
    ASSERT_EQ(tcgetattr(fd, &tty), 0);
    EXPECT_EQ(tty.c_cc[VTIME], 0);
    EXPECT_EQ(tty.c_cc[VMIN], 1);

    ASSERT_EQ(service_->SetTimeout(handle_, 0), HDF_SUCCESS);
    ASSERT_EQ(tcgetattr(fd, &tty), 0);
    EXPECT_EQ(tty.c_cc[VTIME], 0);
    EXPECT_EQ(tty.c_cc[VMIN], 0);
}

/*
 * Software flow control must enable IXON/IXOFF/IXANY and leave CRTSCTS off.
 */
HWTEST_F(SerialMockTest, SetFlowControlSoftwareAppliesIxonFlags, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    ASSERT_EQ(service_->SetFlowControl(handle_, USB_SERIAL_SOFTWARE_FLOW_CONTROL), HDF_SUCCESS);

    struct termios tty;
    ASSERT_EQ(tcgetattr(static_cast<int32_t>(handle_.fd), &tty), 0);
    EXPECT_NE(tty.c_iflag & IXON, 0U);
    EXPECT_NE(tty.c_iflag & IXOFF, 0U);
    EXPECT_NE(tty.c_iflag & IXANY, 0U);
    EXPECT_EQ(tty.c_cflag & CRTSCTS, 0U);
}

/*
 * Selecting no flow control must clear the flags a previous mode had set.
 */
HWTEST_F(SerialMockTest, SetFlowControlNoneClearsFlags, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    ASSERT_EQ(service_->SetFlowControl(handle_, USB_SERIAL_SOFTWARE_FLOW_CONTROL), HDF_SUCCESS);
    ASSERT_EQ(service_->SetFlowControl(handle_, USB_SERIAL_NO_FLOW_CONTROL), HDF_SUCCESS);

    struct termios tty;
    ASSERT_EQ(tcgetattr(static_cast<int32_t>(handle_.fd), &tty), 0);
    EXPECT_EQ(tty.c_iflag & (IXON | IXOFF | IXANY), 0U);
    EXPECT_EQ(tty.c_cflag & CRTSCTS, 0U);
}

/*
 * A request above the service's 4096-byte limit is clamped, not rejected; with
 * no pending data the output vector therefore stays at the clamped size.
 */
HWTEST_F(SerialMockTest, ReadClampsRequestToMaxBuffer, TestSize.Level1)
{
    ASSERT_EQ(OpenDevice(), HDF_SUCCESS);
    std::vector<uint8_t> buffer;
    ASSERT_EQ(service_->Read(handle_, MAX_BUFFER_REQUEST, buffer), HDF_SUCCESS);
    EXPECT_EQ(buffer.size(), MAX_BUFFER_LENGTH);
}
} // namespace
