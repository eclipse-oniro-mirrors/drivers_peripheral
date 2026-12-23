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
 * Mock tests for the USB DDK service, exercising the whole UsbDdkService
 * public API surface against the mock libusb.
 *
 * Scope:
 *   - service lifecycle: Init / Release, the UsbDdkImplGetInstance factory
 *   - device state: claim / release interface, select / query interface setting
 *   - descriptors: GetDeviceDescriptor / GetConfigDescriptor
 *   - transfers: SendControlReadRequest / SendControlWriteRequest / SendPipeRequest /
 *     SendPipeRequestWithAshmem / ControlTransfer
 *   - driver info: GetDevices / UpdateDriverInfo / RemoveDriverInfo
 *   - hub discovery: GetNonRootHubs
 *   - device memory mapping: GetDeviceMemMapFd
 *   - permission guard of every protected entry point
 *
 * The HAP API version reported to the adapter is driven by a test double of
 * AccessTokenCompatKit, so the legacy compatibility branches are exercised
 * deterministically instead of depending on the test process having a HAP token.
 *
 * Command line:
 *   --dump-transfers   print every transfer handled by the mock libusb
 */

#include <gtest/gtest.h>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/mman.h>
#include <unistd.h>
#include <vector>

#include "accesstoken_compat_kit.h"
#include "hdf_base.h"
#include "hdf_log.h"
#include "ipc_skeleton.h"
#include "mock_ddk_permission_control.h"
#include "mock_libusb_control.h"
#include "securec.h"
#include "v1_2/usb_ddk_service.h"

using namespace OHOS::HDI::Usb::Ddk::V1_2;
using namespace testing::ext;

/* Service factory defined in usb_ddk_service.cpp and bound by the driver host. */
extern "C" OHOS::HDI::Usb::Ddk::V1_2::IUsbDdk *UsbDdkImplGetInstance(void);

/* HAP API version returned by the AccessTokenCompatKit test double below. */
namespace {
int32_t g_testHapApiVersion = 0;
bool g_testHapApiVersionSet = false;
} // namespace

/* Test double for the access token compat kit. The real implementation asks the
 * system security service, which cannot report a HAP token for a native test
 * process; overriding it keeps the API-version dependent adapter branches
 * deterministic on every platform. */
namespace OHOS::Security::AccessToken {
int32_t AccessTokenCompatKit::GetHapTokenInfo(AccessTokenID tokenID, HapTokenInfoCompat &hapTokenInfo)
{
    (void)tokenID;
    if (!g_testHapApiVersionSet) {
        return -1;
    }
    hapTokenInfo.apiVersion = g_testHapApiVersion;
    return 0;
}
} // namespace OHOS::Security::AccessToken

/* Named constants of the mock device model used by these tests. */
#define BUS_NUM             1
#define ADDR_MAIN           2
#define MAIN_VID            0x1209
#define MAIN_PID            0x0001
#define ADDR_HUB            3 /* non-root hub: bDeviceClass = 0x09 */
#define ADDR_ROOT_HUB       1 /* root hub address: filtered out by GetNonRootHubs */
#define ADDR_OTHER          5 /* second device with a different vendor id */
#define OTHER_VID           0x8888
#define HUB_CLASS           0x09
#define HUB_VID             0x9999
#define INTERFACE_ID        0
#define ALT_SETTING_1       1
#define INVALID_ALT_SETTING 0xFF
#define BULK_IN_EP          0x81
#define BULK_OUT_EP         0x02
#define TRANSFER_TIMEOUT_MS 1000
/* MakeDeviceId() packs the bus number into the high bits of the device id. */
#define DEVICE_ID_BUS_SHIFT 32
/* Handle/address values for the negative branches. */
#define INVALID_HANDLE        0x1234
#define INVALID_HANDLE_OFFSET 0x1234
#define MISSING_DEVICE_ADDR   0x40
/* Size of the shared buffer used by the ashmem pipe requests. */
#define ASHMEM_SIZE 4096
/* libusb error codes injected through the mock, matching the real enum values. */
#define LIBUSB_ERROR_IO         (-1)
#define LIBUSB_ERROR_TIMEOUT    (-7)
#define LIBUSB_ERROR_OVERFLOW   (-8)
#define LIBUSB_ERROR_PIPE       (-9)
#define LIBUSB_ERROR_NO_DEVICE  (-4)
/* API version threshold above which the adapter stops masking transfer errors. */
#define API_VERSION_ID_18 18
#define API_VERSION_ID_20 20
/* GET_DESCRIPTOR is intercepted by the mock, so use a private request id. */
#define MOCK_VENDOR_REQUEST 0x22
/* Control requests larger than this are clamped by the service. */
#define MOCK_CONTROL_BUFF_SIZE 1024
#define MOCK_DEVICE_DESC_SIZE  18
/* Device mmap backing directory used by the adapter's GetDeviceMemMapFd. */
#define DEVICE_MMAP_PATH "/data/chipset/el1/public/usb/"

namespace {

uint64_t MakeDeviceId(uint8_t address)
{
    return (static_cast<uint64_t>(BUS_NUM) << DEVICE_ID_BUS_SHIFT) | address;
}

/* True if the given fd has been closed (the service closes the caller's fd on error). */
bool IsFdClosed(int fd)
{
    errno = 0;
    return fcntl(fd, F_GETFD) == -1 && errno == EBADF;
}

/* Creates a shared-memory backed fd that can be mmap'ed by the service. Prefer
 * the device test directories and fall back to a writable directory on the host. */
int MakeSharedMemFd()
{
    const char *candidates[] = {"/data/local/tmp", "/tmp", "."};
    for (const char *dir : candidates) {
        std::string tmpl = std::string(dir) + "/usbddk_ut_ashmem_XXXXXX";
        std::vector<char> path(tmpl.begin(), tmpl.end());
        path.push_back('\0');
        int fd = mkstemp(path.data());
        if (fd >= 0) {
            (void)unlink(path.data());
            (void)ftruncate(fd, ASHMEM_SIZE);
            return fd;
        }
    }
    return -1;
}

/* Hex preview of a payload in the format used by the mock transfer log. */
std::string MakeHexPreview(const std::vector<uint8_t> &payload)
{
    static const char *hexDigits = "0123456789abcdef";
    std::string text;
    for (uint8_t byte : payload) {
        text += hexDigits[byte >> 4]; // high 4 bits
        text += hexDigits[byte & 0x0F]; // low 4 bits
        text += ' ';
    }
    return text;
}

bool HasRecord(const std::string &kind, uint8_t endpoint, const std::string &data)
{
    for (size_t i = 0; i < mock_usb::RecordCount(); i++) {
        auto record = mock_usb::RecordAt(i);
        if (record.kind == kind && record.endpoint == endpoint && record.data.compare(0, data.size(), data) == 0) {
            return true;
        }
    }
    return false;
}

/* Drives the HAP API version reported to the adapter by the test double. */
void SetTestHapApiVersion(int32_t apiVersion)
{
    g_testHapApiVersion = apiVersion;
    g_testHapApiVersionSet = true;
}

class DdkStateBasicTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();

    void SetUp() override;
    void TearDown() override;

    /* Claims the main device interface and remembers the handle for TearDown. */
    uint64_t ClaimMainInterface();

    static UsbDdkService service_;
    static uint64_t mainDeviceId_;
    static uint64_t hubDeviceId_;
    static uint64_t otherDeviceId_;
    uint64_t interfaceHandle_ = 0;
    bool interfaceClaimed_ = false;
};

UsbDdkService DdkStateBasicTest::service_;
uint64_t DdkStateBasicTest::mainDeviceId_ = MakeDeviceId(ADDR_MAIN);
uint64_t DdkStateBasicTest::hubDeviceId_ = MakeDeviceId(ADDR_HUB);
uint64_t DdkStateBasicTest::otherDeviceId_ = MakeDeviceId(ADDR_OTHER);

void DdkStateBasicTest::SetUpTestCase()
{
    mock_ddk::SetPermissionGranted(true);
    mock_usb::Reset();
    mock_usb::AddDevice(mock_usb::MakeDefaultSpec(BUS_NUM, ADDR_MAIN, MAIN_VID, MAIN_PID));

    auto hubSpec = mock_usb::MakeDefaultSpec(BUS_NUM, ADDR_HUB, HUB_VID, MAIN_PID);
    hubSpec.deviceClass = HUB_CLASS;
    ASSERT_GE(mock_usb::AddDevice(hubSpec), 0);

    auto rootHubSpec = mock_usb::MakeDefaultSpec(BUS_NUM, ADDR_ROOT_HUB, HUB_VID, MAIN_PID);
    rootHubSpec.deviceClass = HUB_CLASS;
    ASSERT_GE(mock_usb::AddDevice(rootHubSpec), 0);

    ASSERT_GE(mock_usb::AddDevice(mock_usb::MakeDefaultSpec(BUS_NUM, ADDR_OTHER, OTHER_VID, MAIN_PID)), 0);
    ASSERT_EQ(HDF_SUCCESS, service_.Init());
}

void DdkStateBasicTest::TearDownTestCase()
{
    (void)service_.Release();
}

void DdkStateBasicTest::SetUp()
{
    mock_ddk::SetPermissionGranted(true);
    mock_usb::ClearRecords();
    /* Default to a current API version; the legacy cases lower it explicitly. */
    SetTestHapApiVersion(API_VERSION_ID_20);
}

void DdkStateBasicTest::TearDown()
{
    /* Restore the shared test state before releasing the claimed interface. */
    mock_ddk::SetPermissionGranted(true);
    if (interfaceClaimed_) {
        (void)service_.ReleaseInterface(interfaceHandle_);
        interfaceHandle_ = 0;
        interfaceClaimed_ = false;
    }
}

uint64_t DdkStateBasicTest::ClaimMainInterface()
{
    /* The interface handle is a hash of a per-process counter and may be 0,
     * so the claim flag is tracked separately from the handle value. */
    uint64_t handle = 0;
    EXPECT_EQ(HDF_SUCCESS, service_.ClaimInterface(mainDeviceId_, INTERFACE_ID, handle));
    interfaceHandle_ = handle;
    interfaceClaimed_ = true;
    return handle;
}

/**
 * @tc.name: InitAndReleaseLifecycle
 * @tc.desc: Test functions to Init / Release
 * @tc.desc: int32_t Init();
 * @tc.desc: int32_t Release();
 * @tc.desc: Positive test: repeated Init is idempotent and the service is usable again after Release
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, InitAndReleaseLifecycle, TestSize.Level1)
{
    EXPECT_EQ(HDF_SUCCESS, service_.Init()); // idempotent while already initialised
    ASSERT_EQ(HDF_SUCCESS, service_.Release());
    EXPECT_EQ(HDF_SUCCESS, service_.Init()); // usable again
}

/**
 * @tc.name: ClaimAndInterfaceSettingState
 * @tc.desc: Test functions to ClaimInterface / ReleaseInterface / SelectInterfaceSetting /
 *           GetCurrentInterfaceSetting
 * @tc.desc: int32_t ClaimInterface(uint64_t deviceId, uint8_t interfaceIndex, uint64_t &interfaceHandle);
 * @tc.desc: int32_t ReleaseInterface(uint64_t interfaceHandle);
 * @tc.desc: int32_t SelectInterfaceSetting(uint64_t interfaceHandle, uint8_t settingIndex);
 * @tc.desc: int32_t GetCurrentInterfaceSetting(uint64_t interfaceHandle, uint8_t &settingIndex);
 * @tc.desc: Positive test: claiming an interface and switching its alternate setting works
 * @tc.desc: Negative test: an invalid alternate setting, an unknown handle or unknown device is rejected
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, ClaimAndInterfaceSettingState, TestSize.Level1)
{
    uint64_t handle = 0;
    ASSERT_EQ(HDF_SUCCESS, service_.ClaimInterface(mainDeviceId_, INTERFACE_ID, handle));

    uint8_t setting = INVALID_ALT_SETTING;
    EXPECT_EQ(HDF_SUCCESS, service_.GetCurrentInterfaceSetting(handle, setting));
    EXPECT_EQ(0, setting);
    EXPECT_EQ(HDF_SUCCESS, service_.SelectInterfaceSetting(handle, ALT_SETTING_1));
    EXPECT_EQ(HDF_SUCCESS, service_.GetCurrentInterfaceSetting(handle, setting));
    EXPECT_EQ(ALT_SETTING_1, setting);
    /* an alternate setting that does not exist is rejected */
    EXPECT_NE(HDF_SUCCESS, service_.SelectInterfaceSetting(handle, INVALID_ALT_SETTING));
    /* unknown handle cannot be used */
    uint8_t unusedSetting = 0;
    EXPECT_NE(HDF_SUCCESS, service_.GetCurrentInterfaceSetting(handle + INVALID_HANDLE_OFFSET, unusedSetting));
    EXPECT_NE(HDF_SUCCESS, service_.SelectInterfaceSetting(handle + INVALID_HANDLE_OFFSET, 0));

    EXPECT_EQ(HDF_SUCCESS, service_.ReleaseInterface(handle));
    /* the handle is gone after the release */
    EXPECT_NE(HDF_SUCCESS, service_.ReleaseInterface(handle));
    /* claiming an interface of an unknown device fails */
    uint64_t missingHandle = 0;
    EXPECT_NE(HDF_SUCCESS, service_.ClaimInterface(MakeDeviceId(MISSING_DEVICE_ADDR), INTERFACE_ID, missingHandle));
}

/**
 * @tc.name: GetDeviceDescriptorFields
 * @tc.desc: Test function to GetDeviceDescriptor
 * @tc.desc: int32_t GetDeviceDescriptor(uint64_t deviceId, UsbDeviceDescriptor &desc);
 * @tc.desc: Positive test: the descriptor fields mirror the mock device spec
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, GetDeviceDescriptorFields, TestSize.Level1)
{
    UsbDeviceDescriptor desc;
    ASSERT_EQ(HDF_SUCCESS, service_.GetDeviceDescriptor(mainDeviceId_, desc));
    EXPECT_EQ(MOCK_DEVICE_DESC_SIZE, desc.bLength);
    EXPECT_EQ(64, desc.bMaxPacketSize0);
    EXPECT_EQ(0, desc.bDeviceClass);
    EXPECT_EQ(MAIN_VID, desc.idVendor);
    EXPECT_EQ(MAIN_PID, desc.idProduct);
}

/**
 * @tc.name: GetDeviceDescriptorUnknownDevice
 * @tc.desc: Test function to GetDeviceDescriptor
 * @tc.desc: int32_t GetDeviceDescriptor(uint64_t deviceId, UsbDeviceDescriptor &desc);
 * @tc.desc: Negative test: a device id that has no matching device fails
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, GetDeviceDescriptorUnknownDevice, TestSize.Level1)
{
    UsbDeviceDescriptor desc;
    EXPECT_EQ(HDF_FAILURE, service_.GetDeviceDescriptor(MakeDeviceId(0x40), desc));
}

/**
 * @tc.name: GetConfigDescriptorContentAndIndex
 * @tc.desc: Test function to GetConfigDescriptor
 * @tc.desc: int32_t GetConfigDescriptor(uint64_t deviceId, uint8_t configIndex, std::vector<uint8_t> &configDesc);
 * @tc.desc: Positive test: the config index 0 and the active config value 1 both return the descriptor
 * @tc.desc: Negative test: an unknown config value or an unknown device fails
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, GetConfigDescriptorContentAndIndex, TestSize.Level1)
{
    std::vector<uint8_t> configDesc;
    ASSERT_EQ(HDF_SUCCESS, service_.GetConfigDescriptor(mainDeviceId_, 1, configDesc));
    ASSERT_GE(configDesc.size(), static_cast<size_t>(MOCK_DEVICE_DESC_SIZE) / 2);
    EXPECT_EQ(0x09, configDesc[0]); /* bLength of the configuration descriptor */
    EXPECT_EQ(0x02, configDesc[1]); /* bDescriptorType = LIBUSB_DT_CONFIG */

    configDesc.clear();
    EXPECT_EQ(HDF_SUCCESS, service_.GetConfigDescriptor(mainDeviceId_, 0, configDesc));
    EXPECT_EQ(0x02, configDesc[1]);

    configDesc.clear();
    EXPECT_EQ(HDF_FAILURE, service_.GetConfigDescriptor(mainDeviceId_, 3, configDesc));
    EXPECT_EQ(HDF_FAILURE, service_.GetConfigDescriptor(MakeDeviceId(0x40), 0, configDesc));
}

/**
 * @tc.name: SendControlReadRequestReturnsPayload
 * @tc.desc: Test function to SendControlReadRequest
 * @tc.desc: int32_t SendControlReadRequest(uint64_t interfaceHandle, const UsbControlRequestSetup &setup,
 *           uint32_t timeout, std::vector<uint8_t> &data);
 * @tc.desc: Positive test: a canned control response is returned in the data vector
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, SendControlReadRequestReturnsPayload, TestSize.Level1)
{
    uint64_t handle = ClaimMainInterface();

    const std::vector<uint8_t> payload = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
    ASSERT_EQ(0, mock_usb::SetControlResponse(BUS_NUM, ADDR_MAIN, 0x80, MOCK_VENDOR_REQUEST, payload));

    UsbControlRequestSetup setup = {0x80, MOCK_VENDOR_REQUEST, 0, 0, static_cast<uint16_t>(payload.size())};
    std::vector<uint8_t> data;
    ASSERT_EQ(HDF_SUCCESS, service_.SendControlReadRequest(handle, setup, TRANSFER_TIMEOUT_MS, data));
    EXPECT_EQ(payload, data);
    EXPECT_TRUE(HasRecord("control-in", 0, "01 02 03 04 "));
}

/**
 * @tc.name: SendControlReadRequestClampsLengthAndRejectsBadHandle
 * @tc.desc: Test function to SendControlReadRequest
 * @tc.desc: int32_t SendControlReadRequest(uint64_t interfaceHandle, const UsbControlRequestSetup &setup,
 *           uint32_t timeout, std::vector<uint8_t> &data);
 * @tc.desc: Positive test: a setup length above MAX_CONTROL_BUFF_SIZE is clamped to 1024 bytes
 * @tc.desc: Negative test: an unknown interface handle is rejected
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, SendControlReadRequestClampsLengthAndRejectsBadHandle, TestSize.Level1)
{
    uint64_t handle = ClaimMainInterface();

    std::vector<uint8_t> largePayload(MOCK_CONTROL_BUFF_SIZE + 100, 0xAB);
    ASSERT_EQ(0, mock_usb::SetControlResponse(BUS_NUM, ADDR_MAIN, 0x80, MOCK_VENDOR_REQUEST, largePayload));

    UsbControlRequestSetup setup = {0x80, MOCK_VENDOR_REQUEST, 0, 0, 0xFFFF};
    std::vector<uint8_t> data;
    ASSERT_EQ(HDF_SUCCESS, service_.SendControlReadRequest(handle, setup, TRANSFER_TIMEOUT_MS, data));
    EXPECT_EQ(static_cast<size_t>(MOCK_CONTROL_BUFF_SIZE), data.size());

    UsbControlRequestSetup smallSetup = {0x80, MOCK_VENDOR_REQUEST, 0, 0, 4};
    data.clear();
    EXPECT_EQ(
        HDF_ERR_INVALID_PARAM, service_.SendControlReadRequest(INVALID_HANDLE, smallSetup, TRANSFER_TIMEOUT_MS, data));
}

/**
 * @tc.name: SendControlWriteRequestAndFailure
 * @tc.desc: Test function to SendControlWriteRequest
 * @tc.desc: int32_t SendControlWriteRequest(uint64_t interfaceHandle, const UsbControlRequestSetup &setup,
 *           uint32_t timeout, const std::vector<uint8_t> &data);
 * @tc.desc: Positive test: a control write is forwarded to the device
 * @tc.desc: Negative test: a failed control write and an unknown handle both yield HDF_ERR_INVALID_PARAM
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, SendControlWriteRequestAndFailure, TestSize.Level1)
{
    uint64_t handle = ClaimMainInterface();

    const std::vector<uint8_t> payload = {0xDE, 0xAD, 0xBE, 0xEF};
    UsbControlRequestSetup setup = {0x00, MOCK_VENDOR_REQUEST, 0, 0, 0};
    ASSERT_EQ(HDF_SUCCESS, service_.SendControlWriteRequest(handle, setup, TRANSFER_TIMEOUT_MS, payload));
    EXPECT_TRUE(HasRecord("control-out", 0, "de ad be ef "));

    /* A failed control write is reported as HDF_ERR_INVALID_PARAM. */
    mock_usb::FailNextCall(mock_usb::MockApi::CONTROL_TRANSFER, LIBUSB_ERROR_IO);
    EXPECT_EQ(HDF_ERR_INVALID_PARAM, service_.SendControlWriteRequest(handle, setup, TRANSFER_TIMEOUT_MS, payload));

    /* An unknown handle is rejected before any transfer. */
    EXPECT_EQ(
        HDF_ERR_INVALID_PARAM, service_.SendControlWriteRequest(INVALID_HANDLE, setup, TRANSFER_TIMEOUT_MS, payload));
}

/**
 * @tc.name: SendPipeRequestValidation
 * @tc.desc: Test function to SendPipeRequest
 * @tc.desc: int32_t SendPipeRequest(const UsbRequestPipe &pipe, uint32_t size, uint32_t offset, uint32_t length,
 *           uint32_t &transferedLength);
 * @tc.desc: Negative test: an offset or length outside the buffer is rejected before any device access
 * @tc.desc: Negative test: an unknown handle and an unknown endpoint are rejected
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, SendPipeRequestValidation, TestSize.Level1)
{
    uint32_t transferred = 0;
    UsbRequestPipe pipe = {INVALID_HANDLE, TRANSFER_TIMEOUT_MS, BULK_IN_EP};

    EXPECT_EQ(HDF_ERR_INVALID_PARAM, service_.SendPipeRequest(pipe, 64, 65, 1, transferred));
    EXPECT_EQ(HDF_ERR_INVALID_PARAM, service_.SendPipeRequest(pipe, 64, 32, 33, transferred));
    /* The boundary offset == size with a zero length passes validation. */
    EXPECT_EQ(HDF_ERR_INVALID_PARAM, service_.SendPipeRequest(pipe, 64, 64, 0, transferred));
    EXPECT_EQ(HDF_ERR_INVALID_PARAM, service_.SendPipeRequest(pipe, 64, 0, 64, transferred));

    uint64_t handle = ClaimMainInterface();
    UsbRequestPipe claimedPipe = {handle, TRANSFER_TIMEOUT_MS, 0x99};
    EXPECT_EQ(HDF_FAILURE, service_.SendPipeRequest(claimedPipe, 64, 0, 64, transferred));
}

/**
 * @tc.name: SendPipeRequestWithAshmemBulkIn
 * @tc.desc: Test function to SendPipeRequestWithAshmem
 * @tc.desc: int32_t SendPipeRequestWithAshmem(const UsbRequestPipe &pipe, const UsbAshmem &ashmem,
 *           uint32_t &transferredLength);
 * @tc.desc: Positive test: a bulk-in transfer writes the endpoint payload into the shared buffer
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, SendPipeRequestWithAshmemBulkIn, TestSize.Level1)
{
    uint64_t handle = ClaimMainInterface();

    const std::vector<uint8_t> payload = {0x10, 0x21, 0x32, 0x43, 0x54, 0x65, 0x76, 0x87};
    mock_usb::EndpointSpec ep;
    ep.address = BULK_IN_EP;
    ep.mode = mock_usb::DataMode::FIXED;
    ep.fixed = payload;
    ASSERT_EQ(0, mock_usb::SetEndpointBehavior(BUS_NUM, ADDR_MAIN, BULK_IN_EP, ep));

    int fd = MakeSharedMemFd();
    ASSERT_GE(fd, 0);
    uint8_t *mapping =
        reinterpret_cast<uint8_t *>(mmap(nullptr, ASHMEM_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));
    ASSERT_NE(nullptr, mapping);

    UsbRequestPipe pipe = {handle, TRANSFER_TIMEOUT_MS, BULK_IN_EP};
    UsbAshmem ashmem = {fd, {}, ASHMEM_SIZE, 0, static_cast<uint32_t>(payload.size()), 0};
    uint32_t transferred = 0;
    ASSERT_EQ(HDF_SUCCESS, service_.SendPipeRequestWithAshmem(pipe, ashmem, transferred));
    EXPECT_EQ(payload.size(), transferred);
    EXPECT_EQ(0, memcmp(mapping, payload.data(), payload.size()));
    /* The service takes over ownership of the ashmem fd and closes it. */
    EXPECT_TRUE(IsFdClosed(fd));

    (void)munmap(mapping, ASHMEM_SIZE);
}

/**
 * @tc.name: SendPipeRequestWithAshmemBulkOut
 * @tc.desc: Test function to SendPipeRequestWithAshmem
 * @tc.desc: int32_t SendPipeRequestWithAshmem(const UsbRequestPipe &pipe, const UsbAshmem &ashmem,
 *           uint32_t &transferredLength);
 * @tc.desc: Positive test: a bulk-out transfer reads the payload from the shared buffer
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, SendPipeRequestWithAshmemBulkOut, TestSize.Level1)
{
    uint64_t handle = ClaimMainInterface();

    const std::vector<uint8_t> payload = {0xDE, 0xAD, 0xBE, 0xEF, 0xBA, 0xDC, 0x0F, 0xFE};
    int fd = MakeSharedMemFd();
    ASSERT_GE(fd, 0);
    uint8_t *mapping =
        reinterpret_cast<uint8_t *>(mmap(nullptr, ASHMEM_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));
    ASSERT_NE(nullptr, mapping);
    ASSERT_EQ(0, memcpy_s(mapping, ASHMEM_SIZE, payload.data(), payload.size()));

    UsbRequestPipe pipe = {handle, TRANSFER_TIMEOUT_MS, BULK_OUT_EP};
    UsbAshmem ashmem = {fd, {}, ASHMEM_SIZE, 0, static_cast<uint32_t>(payload.size()), 0};
    uint32_t transferred = 0;
    ASSERT_EQ(HDF_SUCCESS, service_.SendPipeRequestWithAshmem(pipe, ashmem, transferred));
    EXPECT_EQ(payload.size(), transferred);
    EXPECT_TRUE(HasRecord("bulk-out", BULK_OUT_EP, MakeHexPreview(payload)));
    EXPECT_TRUE(IsFdClosed(fd));

    (void)munmap(mapping, ASHMEM_SIZE);
}

/**
 * @tc.name: SendPipeRequestWithAshmemClosesFdOnInvalidHandle
 * @tc.desc: Test function to SendPipeRequestWithAshmem
 * @tc.desc: int32_t SendPipeRequestWithAshmem(const UsbRequestPipe &pipe, const UsbAshmem &ashmem,
 *           uint32_t &transferredLength);
 * @tc.desc: Negative test: the caller's fd is still closed when the handle is unknown
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, SendPipeRequestWithAshmemClosesFdOnInvalidHandle, TestSize.Level1)
{
    int fd = MakeSharedMemFd();
    ASSERT_GE(fd, 0);

    UsbRequestPipe pipe = {INVALID_HANDLE, TRANSFER_TIMEOUT_MS, BULK_IN_EP};
    UsbAshmem ashmem = {fd, {}, ASHMEM_SIZE, 0, 8, 0};
    uint32_t transferred = 0xFFFF;
    EXPECT_EQ(HDF_ERR_INVALID_PARAM, service_.SendPipeRequestWithAshmem(pipe, ashmem, transferred));
    EXPECT_TRUE(IsFdClosed(fd));
}

/**
 * @tc.name: SendPipeRequestWithAshmemErrorMapping
 * @tc.desc: Test function to SendPipeRequestWithAshmem
 * @tc.desc: int32_t SendPipeRequestWithAshmem(const UsbRequestPipe &pipe, const UsbAshmem &ashmem,
 *           uint32_t &transferredLength);
 * @tc.desc: Negative test: a stalled IN endpoint fails on API version 20 and above
 * @tc.desc: Positive test: below API version 20 the same failure is passed through as success
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, SendPipeRequestWithAshmemErrorMapping, TestSize.Level1)
{
    uint64_t handle = ClaimMainInterface();
    UsbRequestPipe pipe = {handle, TRANSFER_TIMEOUT_MS, BULK_IN_EP};

    mock_usb::EndpointSpec ep;
    ep.address = BULK_IN_EP;
    ep.failInTimes = 1;
    ep.errorIn = LIBUSB_ERROR_PIPE;

    /* Current API version: the transfer error is propagated as HDF_FAILURE. */
    SetTestHapApiVersion(API_VERSION_ID_20);
    int fd = MakeSharedMemFd();
    ASSERT_GE(fd, 0);
    ASSERT_EQ(0, mock_usb::SetEndpointBehavior(BUS_NUM, ADDR_MAIN, BULK_IN_EP, ep));
    UsbAshmem ashmem = {fd, {}, ASHMEM_SIZE, 0, 8, 0};
    uint32_t transferred = 0xFFFF;
    EXPECT_EQ(HDF_FAILURE, service_.SendPipeRequestWithAshmem(pipe, ashmem, transferred));
    EXPECT_EQ(0U, transferred);
    EXPECT_TRUE(IsFdClosed(fd));

    /* Legacy API version: the same error is masked as success with a zero length. */
    SetTestHapApiVersion(API_VERSION_ID_20 - 1);
    int legacyFd = MakeSharedMemFd();
    ASSERT_GE(legacyFd, 0);
    ASSERT_EQ(0, mock_usb::SetEndpointBehavior(BUS_NUM, ADDR_MAIN, BULK_IN_EP, ep));
    UsbAshmem legacyAshmem = {legacyFd, {}, ASHMEM_SIZE, 0, 8, 0};
    transferred = 0xFFFF;
    EXPECT_EQ(HDF_SUCCESS, service_.SendPipeRequestWithAshmem(pipe, legacyAshmem, transferred));
    EXPECT_EQ(0U, transferred);
    EXPECT_TRUE(IsFdClosed(legacyFd));
}

/**
 * @tc.name: SendPipeRequestErrorMapping
 * @tc.desc: Test function to SendPipeRequest
 * @tc.desc: int32_t SendPipeRequest(const UsbRequestPipe &pipe, uint32_t size, uint32_t offset, uint32_t length,
 *           uint32_t &transferedLength);
 * @tc.desc: Negative test: a stalled / timed out / overflowed / no-device transfer maps to a specific HDF code
 * @tc.desc: Positive test: below API version 20 the same failures are masked as success
 * @tc.desc: The pipe path maps the device mmap backing, so these assertions only run when the backing
 * @tc.desc: directory is writable on the host.
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, SendPipeRequestErrorMapping, TestSize.Level1)
{
    uint64_t handle = ClaimMainInterface();

    constexpr uint32_t pipeSize = 64;
    UsbRequestPipe pipe = {handle, TRANSFER_TIMEOUT_MS, BULK_IN_EP};
    uint32_t transferred = 0;

    /* The pipe path maps the device mmap backing file; without a writable backing
     * directory the call fails cleanly before the libusb transfer is reached and
     * the per-error mapping below cannot be observed on this host. */
    int memFd = -1;
    if (service_.GetDeviceMemMapFd(mainDeviceId_, memFd) != HDF_SUCCESS) {
        EXPECT_NE(HDF_SUCCESS, service_.SendPipeRequest(pipe, pipeSize, 0, pipeSize, transferred));
        return;
    }

    mock_usb::EndpointSpec ep;
    ep.address = BULK_IN_EP;
    ep.failInTimes = 1;

    /* A completed transfer still succeeds and reports the transferred length. */
    mock_usb::EndpointSpec sink;
    sink.address = BULK_IN_EP;
    sink.mode = mock_usb::DataMode::SINK_ONLY;
    ASSERT_EQ(0, mock_usb::SetEndpointBehavior(BUS_NUM, ADDR_MAIN, BULK_IN_EP, sink));
    transferred = 0xFFFF;
    EXPECT_EQ(HDF_SUCCESS, service_.SendPipeRequest(pipe, pipeSize, 0, pipeSize, transferred));
    EXPECT_EQ(0U, transferred);

    /* A stalled endpoint is an I/O failure. */
    ep.errorIn = LIBUSB_ERROR_PIPE;
    ASSERT_EQ(0, mock_usb::SetEndpointBehavior(BUS_NUM, ADDR_MAIN, BULK_IN_EP, ep));
    transferred = 0xFFFF;
    EXPECT_EQ(HDF_ERR_IO, service_.SendPipeRequest(pipe, pipeSize, 0, pipeSize, transferred));
    EXPECT_EQ(0U, transferred);

    /* A timed out transfer keeps HDF_ERR_TIMEOUT instead of the generic failure. */
    ep.errorIn = LIBUSB_ERROR_TIMEOUT;
    ASSERT_EQ(0, mock_usb::SetEndpointBehavior(BUS_NUM, ADDR_MAIN, BULK_IN_EP, ep));
    transferred = 0xFFFF;
    EXPECT_EQ(HDF_ERR_TIMEOUT, service_.SendPipeRequest(pipe, pipeSize, 0, pipeSize, transferred));
    EXPECT_EQ(0U, transferred);

    /* An overflow maps to HDF_ERR_INVALID_PARAM. */
    ep.errorIn = LIBUSB_ERROR_OVERFLOW;
    ASSERT_EQ(0, mock_usb::SetEndpointBehavior(BUS_NUM, ADDR_MAIN, BULK_IN_EP, ep));
    transferred = 0xFFFF;
    EXPECT_EQ(HDF_ERR_INVALID_PARAM, service_.SendPipeRequest(pipe, pipeSize, 0, pipeSize, transferred));
    EXPECT_EQ(0U, transferred);

    /* A disconnected device maps to an I/O failure. */
    ep.errorIn = LIBUSB_ERROR_NO_DEVICE;
    ASSERT_EQ(0, mock_usb::SetEndpointBehavior(BUS_NUM, ADDR_MAIN, BULK_IN_EP, ep));
    transferred = 0xFFFF;
    EXPECT_EQ(HDF_ERR_IO, service_.SendPipeRequest(pipe, pipeSize, 0, pipeSize, transferred));
    EXPECT_EQ(0U, transferred);

    /* Legacy callers below API version 20 keep the old success-on-error behaviour. */
    SetTestHapApiVersion(API_VERSION_ID_20 - 1);
    ep.errorIn = LIBUSB_ERROR_PIPE;
    ASSERT_EQ(0, mock_usb::SetEndpointBehavior(BUS_NUM, ADDR_MAIN, BULK_IN_EP, ep));
    transferred = 0xFFFF;
    EXPECT_EQ(HDF_SUCCESS, service_.SendPipeRequest(pipe, pipeSize, 0, pipeSize, transferred));
    EXPECT_EQ(0U, transferred);
}

/**
 * @tc.name: GetDeviceMemMapFdOutcome
 * @tc.desc: Test function to GetDeviceMemMapFd
 * @tc.desc: int32_t GetDeviceMemMapFd(uint64_t deviceId, int &fd);
 * @tc.desc: Positive test: with a writable mmap backing directory a usable fd is returned
 * @tc.desc: Negative test: without that directory (native host process) the request fails cleanly
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, GetDeviceMemMapFdOutcome, TestSize.Level1)
{
    /* The adapter opens the backing file directly and does not validate the
     * device id, so the outcome only depends on the mmap directory being
     * writable: a real fd on a device, a clean failure in a host process. */
    int fd = -1;
    int32_t ret = service_.GetDeviceMemMapFd(MakeDeviceId(MISSING_DEVICE_ADDR), fd);
    if (access(DEVICE_MMAP_PATH, W_OK) == 0) {
        EXPECT_EQ(HDF_SUCCESS, ret);
        EXPECT_GE(fd, 0);
    } else {
        EXPECT_NE(HDF_SUCCESS, ret);
    }
}

/**
 * @tc.name: GetDeviceMemMapFdErrorNotCollapsed
 * @tc.desc: Test function to GetDeviceMemMapFd
 * @tc.desc: int32_t GetDeviceMemMapFd(uint64_t deviceId, int &fd);
 * @tc.desc: Negative test: when the mmap backing file cannot be opened the failure is a specific
 * @tc.desc: HDF code (NO_PERM / NO_MEMORY / IO), never the generic HDF_FAILURE of the old mapping
 * @tc.desc: Positive test: a writable backing directory still returns a usable fd
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, GetDeviceMemMapFdErrorNotCollapsed, TestSize.Level1)
{
    int fd = -1;
    int32_t ret = service_.GetDeviceMemMapFd(MakeDeviceId(MISSING_DEVICE_ADDR), fd);
    if (ret == HDF_SUCCESS) {
        EXPECT_GE(fd, 0);
        return;
    }
    /* The open failure must surface as a specific HDF code rather than the
     * generic HDF_FAILURE used before the errno based mapping. */
    EXPECT_NE(HDF_FAILURE, ret);
    EXPECT_TRUE(ret == HDF_ERR_NOPERM || ret == HDF_DEV_ERR_NO_MEMORY || ret == HDF_ERR_IO);
}

/**
 * @tc.name: GetDevicesDriverFiltering
 * @tc.desc: Test functions to GetDevices / UpdateDriverInfo / RemoveDriverInfo
 * @tc.desc: int32_t GetDevices(std::vector<uint64_t> &deviceIds);
 * @tc.desc: int32_t UpdateDriverInfo(const DriverAbilityInfo &driverInfo);
 * @tc.desc: int32_t RemoveDriverInfo(const std::string &driverUid);
 * @tc.desc: Positive test: only devices whose vendor id is registered by the calling driver are listed
 * @tc.desc: Positive test: registering, updating in place and removing driver info keeps the list consistent
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, GetDevicesDriverFiltering, TestSize.Level1)
{
    /* GetDevices queries the driver info of the calling token, so the uid must
     * embed the current caller token id (0 when not in an IPC context). */
    const std::string callerToken = std::to_string(OHOS::IPCSkeleton::GetCallingTokenID());
    const std::string mainDriverUid = "ut-" + callerToken;
    const std::string otherDriverUid = "ut2-" + callerToken;

    std::vector<uint64_t> deviceIds;
    /* Without any driver info registered for the caller the result stays empty. */
    EXPECT_EQ(HDF_SUCCESS, service_.GetDevices(deviceIds));
    EXPECT_TRUE(deviceIds.empty());

    /* The driver uid encodes the caller token id after the first '-'. */
    DriverAbilityInfo mainInfo;
    mainInfo.driverUid = mainDriverUid;
    mainInfo.vids = {MAIN_VID};
    EXPECT_EQ(HDF_SUCCESS, service_.UpdateDriverInfo(mainInfo));

    deviceIds.clear();
    ASSERT_EQ(HDF_SUCCESS, service_.GetDevices(deviceIds));
    ASSERT_EQ(static_cast<size_t>(1), deviceIds.size());
    EXPECT_EQ(mainDeviceId_, deviceIds[0]);

    /* A second driver of the same caller adds the other vendor id. */
    DriverAbilityInfo otherInfo;
    otherInfo.driverUid = otherDriverUid;
    otherInfo.vids = {OTHER_VID};
    EXPECT_EQ(HDF_SUCCESS, service_.UpdateDriverInfo(otherInfo));

    deviceIds.clear();
    ASSERT_EQ(HDF_SUCCESS, service_.GetDevices(deviceIds));
    EXPECT_EQ(static_cast<size_t>(2), deviceIds.size());

    /* Removing the first driver drops only its device from the list. */
    EXPECT_EQ(HDF_SUCCESS, service_.RemoveDriverInfo(mainDriverUid));
    deviceIds.clear();
    ASSERT_EQ(HDF_SUCCESS, service_.GetDevices(deviceIds));
    ASSERT_EQ(static_cast<size_t>(1), deviceIds.size());
    EXPECT_EQ(otherDeviceId_, deviceIds[0]);

    EXPECT_EQ(HDF_SUCCESS, service_.RemoveDriverInfo(otherDriverUid));
    deviceIds.clear();
    EXPECT_EQ(HDF_SUCCESS, service_.GetDevices(deviceIds));
    EXPECT_TRUE(deviceIds.empty());
}

/**
 * @tc.name: DriverInfoValidation
 * @tc.desc: Test functions to UpdateDriverInfo / RemoveDriverInfo
 * @tc.desc: int32_t UpdateDriverInfo(const DriverAbilityInfo &driverInfo);
 * @tc.desc: int32_t RemoveDriverInfo(const std::string &driverUid);
 * @tc.desc: Negative test: a driver uid without a token id part is rejected
 * @tc.desc: Positive test: an update of an existing driver uid succeeds in place
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, DriverInfoValidation, TestSize.Level1)
{
    const std::string driverUid = "ut3-0";
    DriverAbilityInfo info;
    info.driverUid = driverUid;
    info.vids = {MAIN_VID};
    ASSERT_EQ(HDF_SUCCESS, service_.UpdateDriverInfo(info));

    /* An update of the same uid replaces the vids in place. */
    info.vids = {OTHER_VID};
    EXPECT_EQ(HDF_SUCCESS, service_.UpdateDriverInfo(info));

    /* A uid without the '<name>-<tokenId>' layout is rejected. */
    DriverAbilityInfo malformed;
    malformed.driverUid = "no-delimiter";
    malformed.vids = {MAIN_VID};
    EXPECT_EQ(HDF_FAILURE, service_.UpdateDriverInfo(malformed));
    EXPECT_EQ(HDF_FAILURE, service_.RemoveDriverInfo("no-delimiter"));

    /* Removing a valid uid that was never registered is a no-op that succeeds. */
    EXPECT_EQ(HDF_SUCCESS, service_.RemoveDriverInfo("ut9-7"));

    EXPECT_EQ(HDF_SUCCESS, service_.RemoveDriverInfo(driverUid));
    /* Removing twice still succeeds: the manager reports the missing entry as handled. */
    EXPECT_EQ(HDF_SUCCESS, service_.RemoveDriverInfo(driverUid));
}

/**
 * @tc.name: ControlTransferReadAndWrite
 * @tc.desc: Test function to ControlTransfer
 * @tc.desc: int32_t ControlTransfer(uint64_t deviceId, const UsbControlRequestSetup &setupPacket, uint32_t timeout,
 *           std::vector<uint8_t> &data, uint32_t &transferredLength);
 * @tc.desc: Positive test: the device is opened on demand and read / write control transfers complete
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, ControlTransferReadAndWrite, TestSize.Level1)
{
    const std::vector<uint8_t> payload = {0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48};
    ASSERT_EQ(0, mock_usb::SetControlResponse(BUS_NUM, ADDR_MAIN, 0x80, MOCK_VENDOR_REQUEST, payload));

    UsbControlRequestSetup readSetup = {0x80, MOCK_VENDOR_REQUEST, 0, 0, static_cast<uint16_t>(payload.size())};
    std::vector<uint8_t> data;
    uint32_t transferred = 0;
    ASSERT_EQ(HDF_SUCCESS, service_.ControlTransfer(mainDeviceId_, readSetup, TRANSFER_TIMEOUT_MS, data, transferred));
    EXPECT_EQ(payload, data);
    EXPECT_EQ(payload.size(), transferred);

    std::vector<uint8_t> outPayload = {0x01, 0x02, 0x03, 0x04, 0x05};
    UsbControlRequestSetup writeSetup = {0x00, MOCK_VENDOR_REQUEST, 0, 0, 0};
    transferred = 0;
    ASSERT_EQ(
        HDF_SUCCESS, service_.ControlTransfer(mainDeviceId_, writeSetup, TRANSFER_TIMEOUT_MS, outPayload, transferred));
    EXPECT_EQ(outPayload.size(), transferred);
    EXPECT_TRUE(HasRecord("control-out", 0, "01 02 03 04 05 "));
}

/**
 * @tc.name: ControlTransferErrorMapping
 * @tc.desc: Test function to ControlTransfer
 * @tc.desc: int32_t ControlTransfer(uint64_t deviceId, const UsbControlRequestSetup &setupPacket, uint32_t timeout,
 *           std::vector<uint8_t> &data, uint32_t &transferredLength);
 * @tc.desc: Negative test: an unknown device fails at OpenDevice with HDF_ERR_INVALID_PARAM
 * @tc.desc: Negative test: a timed out transfer maps to HDF_ERR_TIMEOUT, any other error to HDF_ERR_IO
 * @tc.desc: Positive test: below API version 18 a failed transfer is masked as success
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, ControlTransferErrorMapping, TestSize.Level1)
{
    UsbControlRequestSetup readSetup = {0x80, MOCK_VENDOR_REQUEST, 0, 0, 8};
    std::vector<uint8_t> data = {0x01, 0x02};
    uint32_t transferred = 0;

    /* The device is opened first; an unknown device id fails at that point. */
    EXPECT_EQ(HDF_ERR_INVALID_PARAM,
        service_.ControlTransfer(MakeDeviceId(0x40), readSetup, TRANSFER_TIMEOUT_MS, data, transferred));

    /* LIBUSB_ERROR_TIMEOUT shares the HDF_ERR_TIMEOUT value, so it is preserved. */
    mock_usb::FailNextCall(mock_usb::MockApi::CONTROL_TRANSFER, LIBUSB_ERROR_TIMEOUT);
    EXPECT_EQ(
        HDF_ERR_TIMEOUT, service_.ControlTransfer(mainDeviceId_, readSetup, TRANSFER_TIMEOUT_MS, data, transferred));

    /* Every other transfer error is folded into HDF_ERR_IO. */
    mock_usb::FailNextCall(mock_usb::MockApi::CONTROL_TRANSFER, LIBUSB_ERROR_IO);
    EXPECT_EQ(HDF_ERR_IO, service_.ControlTransfer(mainDeviceId_, readSetup, TRANSFER_TIMEOUT_MS, data, transferred));

    /* Legacy callers below API version 18 keep the old success-on-error behaviour. */
    SetTestHapApiVersion(API_VERSION_ID_18 - 1);
    mock_usb::FailNextCall(mock_usb::MockApi::CONTROL_TRANSFER, LIBUSB_ERROR_IO);
    EXPECT_EQ(HDF_SUCCESS, service_.ControlTransfer(mainDeviceId_, readSetup, TRANSFER_TIMEOUT_MS, data, transferred));
}

/**
 * @tc.name: GetNonRootHubsFiltering
 * @tc.desc: Test function to GetNonRootHubs
 * @tc.desc: int32_t GetNonRootHubs(std::vector<uint64_t> &nonRootHubIds);
 * @tc.desc: Positive test: only hub class devices below the root hub address are reported
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, GetNonRootHubsFiltering, TestSize.Level1)
{
    std::vector<uint64_t> nonRootHubIds;
    ASSERT_EQ(HDF_SUCCESS, service_.GetNonRootHubs(nonRootHubIds));
    ASSERT_EQ(static_cast<size_t>(1), nonRootHubIds.size());
    EXPECT_EQ(hubDeviceId_, nonRootHubIds[0]);
}

/**
 * @tc.name: PermissionDeniedOnGuardedApis
 * @tc.desc: Test the access guard of every protected entry point of UsbDdkService
 * @tc.desc: Negative test: without the DDK permission every protected call returns HDF_ERR_NOPERM
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, PermissionDeniedOnGuardedApis, TestSize.Level1)
{
    mock_ddk::SetPermissionGranted(false);

    UsbDeviceDescriptor desc;
    EXPECT_EQ(HDF_ERR_NOPERM, service_.GetDeviceDescriptor(mainDeviceId_, desc));
    std::vector<uint8_t> configDesc;
    EXPECT_EQ(HDF_ERR_NOPERM, service_.GetConfigDescriptor(mainDeviceId_, 0, configDesc));

    uint64_t handle = 0;
    EXPECT_EQ(HDF_ERR_NOPERM, service_.ClaimInterface(mainDeviceId_, INTERFACE_ID, handle));
    EXPECT_EQ(HDF_ERR_NOPERM, service_.ReleaseInterface(0));
    EXPECT_EQ(HDF_ERR_NOPERM, service_.SelectInterfaceSetting(0, 0));
    uint8_t setting = 0;
    EXPECT_EQ(HDF_ERR_NOPERM, service_.GetCurrentInterfaceSetting(0, setting));

    UsbControlRequestSetup setup = {0x80, MOCK_VENDOR_REQUEST, 0, 0, 8};
    std::vector<uint8_t> data;
    EXPECT_EQ(HDF_ERR_NOPERM, service_.SendControlReadRequest(0, setup, TRANSFER_TIMEOUT_MS, data));
    EXPECT_EQ(HDF_ERR_NOPERM, service_.SendControlWriteRequest(0, setup, TRANSFER_TIMEOUT_MS, data));

    UsbRequestPipe pipe = {0, TRANSFER_TIMEOUT_MS, BULK_IN_EP};
    uint32_t transferred = 0;
    EXPECT_EQ(HDF_ERR_NOPERM, service_.SendPipeRequest(pipe, 64, 0, 8, transferred));

    int fd = MakeSharedMemFd();
    ASSERT_GE(fd, 0);
    UsbAshmem ashmem = {fd, {}, ASHMEM_SIZE, 0, 8, 0};
    EXPECT_EQ(HDF_ERR_NOPERM, service_.SendPipeRequestWithAshmem(pipe, ashmem, transferred));
    /* The fd is closed even when the permission check fails. */
    EXPECT_TRUE(IsFdClosed(fd));

    int memFd = -1;
    EXPECT_EQ(HDF_ERR_NOPERM, service_.GetDeviceMemMapFd(mainDeviceId_, memFd));
    std::vector<uint64_t> deviceIds;
    EXPECT_EQ(HDF_ERR_NOPERM, service_.GetDevices(deviceIds));
    uint32_t ctrlTransferred = 0;
    EXPECT_EQ(
        HDF_ERR_NOPERM, service_.ControlTransfer(mainDeviceId_, setup, TRANSFER_TIMEOUT_MS, data, ctrlTransferred));
    std::vector<uint64_t> hubIds;
    EXPECT_EQ(HDF_ERR_NOPERM, service_.GetNonRootHubs(hubIds));
}

/**
 * @tc.name: UsbDdkImplGetInstanceFactory
 * @tc.desc: Test the service factory entry point used by the driver host
 * @tc.desc: extern "C" IUsbDdk *UsbDdkImplGetInstance(void);
 * @tc.desc: Positive test: the factory returns a usable service instance
 * @tc.type: FUNC
 */
HWTEST_F(DdkStateBasicTest, UsbDdkImplGetInstanceFactory, TestSize.Level1)
{
    OHOS::HDI::Usb::Ddk::V1_2::IUsbDdk *instance = UsbDdkImplGetInstance();
    ASSERT_NE(nullptr, instance);
    UsbDeviceDescriptor desc;
    EXPECT_EQ(HDF_SUCCESS, instance->GetDeviceDescriptor(mainDeviceId_, desc));
    delete static_cast<UsbDdkService *>(instance);
}
} // namespace
