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

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <mutex>
#include <scsi/sg.h>
#include <sys/mman.h>
#include <unistd.h>
#include <utility>
#include <vector>
#include "hdf_base.h"
#include "ipc_skeleton.h"
#include "scsi_os_adapter.h"
#include "v1_0/iscsi_peripheral_ddk.h"
// 测试夹具直接建立设备表项，以真实临时文件验证映射和描述符生命周期。
#define private public
#include "scsi_ddk_service.h"
#undef private
#include "scsi_ddk_err_code.h"
#include "scsi_linux_adapter.h"
#include "usbd_wrapper.h"
#include "usb_ddk_permission.h"

using namespace OHOS::HDI::Usb::ScsiDdk::V1_0;
using namespace testing::ext;
namespace {
bool permissionGranted = true;
}
namespace OHOS::HDI::Usb::Ddk {
bool DdkPermissionManager::VerifyPermission(const std::string &) {
    return permissionGranted;
}
void DdkPermissionManager::Reset() {}
int32_t DdkPermissionManager::GetHapApiVersion(int32_t &apiVersion) {
    apiVersion = 0;
    return HDF_SUCCESS;
}
} // namespace OHOS::HDI::Usb::Ddk

namespace {
constexpr uint64_t DEVICE_ID = 1;
constexpr uint8_t INTERFACE_INDEX = 2;
constexpr uint32_t DEVICE_MEM_MAP_SIZE = 150000;
constexpr uint32_t TIMEOUT_MS = 5000;

// 记录服务层生成的命令和数据，并返回可控制的设备响应。
class MockScsiOsAdapter : public ScsiOsAdapter {
  public:
    std::vector<uint8_t> bytes = std::vector<uint8_t>(36, 0);
    std::vector<uint8_t> command;
    std::vector<uint8_t> sent;
    int32_t result = HDF_SUCCESS;
    int actual = -1;
    int direction = SG_DXFER_NONE;
    uint32_t length = 0;
    int calls = 0;
    int32_t SendRequest(const Request &request, uint8_t *buffer, uint32_t size, Response &response) override {
        ++calls;
        command = request.commandDescriptorBlock;
        direction = request.dataTransferDirection;
        length = size;
        sent.clear();
        if (buffer != nullptr && size != 0) {
            sent.assign(buffer, buffer + size);
        }
        if (direction == SG_DXFER_FROM_DEV && buffer != nullptr) {
            std::copy_n(bytes.begin(), std::min<size_t>(bytes.size(), size), buffer);
        }
        response.transferredLength =
            actual >= 0 ? static_cast<uint32_t>(actual)
                        : (direction == SG_DXFER_FROM_DEV ? std::min<uint32_t>(bytes.size(), size) : size);
        response.status = 2;
        response.hostStatus = 0;
        response.driverStatus = 8;
        response.resId = size - std::min(size, response.transferredLength);
        if (!command.empty() && command[0] != 3) {
            response.senseData = {0x72, 5, 0x20, 0};
            response.sbLenWr = 4;
        }
        return result;
    }
};

class ScsiDdkServiceTest : public testing::Test {
  protected:
    std::shared_ptr<MockScsiOsAdapter> adapter;
    std::unique_ptr<ScsiDdkService> service;
    uint8_t *memory = nullptr;
    size_t memorySize = 0;
    void SetUp() override {
        permissionGranted = true;
        adapter = std::make_shared<MockScsiOsAdapter>();
        service = std::make_unique<ScsiDdkService>(adapter);
    }
    void TearDown() override {
        permissionGranted = true;
        ResetMapping();
        service.reset();
    }
    void ResetMapping() {
        if (memory != nullptr) {
            EXPECT_EQ(munmap(memory, memorySize), 0);
            memory = nullptr;
            memorySize = 0;
        }
    }
    // 为设备表登记当前调用方和两类带所有权标签的真实 fd。
    void Open(uint32_t size = DEVICE_MEM_MAP_SIZE, uint8_t interfaceIndex = INTERFACE_INDEX) {
        ResetMapping();
        auto device = std::make_shared<ScsiDdkService::OpenDevice>();
        device->key = {DEVICE_ID, interfaceIndex};
        device->pid = OHOS::IPCSkeleton::GetCallingPid();
        ASSERT_GT(device->pid, 0);
        ASSERT_EQ(service->devices_.count(device->key), 0U);
        device->devFd = open("/dev/null", O_RDWR | O_CLOEXEC);
        ASSERT_GE(device->devFd, 0);
        const auto tag = fdsan_create_owner_tag(FDSAN_OWNER_TYPE_FILE, LOG_DOMAIN);
        fdsan_exchange_owner_tag(device->devFd, 0, tag);
        service->devices_.emplace(device->key, device);
        char name[] = "/data/local/tmp/scsi_service_ut_XXXXXX";
        device->memMapFd = mkstemp(name);
        if (device->memMapFd < 0) {
            FAIL() << "创建共享后备对象失败，errno=" << errno;
        }
        fdsan_exchange_owner_tag(device->memMapFd, 0, tag);
        if (unlink(name) != 0 || ftruncate(device->memMapFd, size) != 0) {
            FAIL() << "准备共享后备对象失败，errno=" << errno;
        }
        void *address = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, device->memMapFd, 0);
        ASSERT_NE(address, MAP_FAILED);
        memory = static_cast<uint8_t *>(address);
        memorySize = size;
    }
    // 覆盖未打开、权限拒绝、归属不符、设备响应、底层失败和空适配器。
    template <class Call> void Exercise(Call call) {
        ScsiPeripheralResponse response{};
        EXPECT_EQ(call(*service, response), SCSIPERIPHERAL_DDK_DEVICE_NOT_FOUND);
        permissionGranted = false;
        EXPECT_EQ(call(*service, response), SCSIPERIPHERAL_DDK_NO_PERM);
        permissionGranted = true;
        ASSERT_NO_FATAL_FAILURE(Open());
        ASSERT_NE(memory, nullptr);
        auto device = service->devices_.at({DEVICE_ID, INTERFACE_INDEX});
        const int32_t pid = device->pid;
        device->pid = pid + 1;
        EXPECT_EQ(call(*service, response), SCSIPERIPHERAL_DDK_NO_PERM);
        device->pid = pid;
        EXPECT_EQ(call(*service, response), HDF_SUCCESS);
        EXPECT_EQ(response.status, 2);
        EXPECT_EQ(response.driverStatus, 8);
        adapter->result = SCSIPERIPHERAL_DDK_TIMEOUT;
        EXPECT_EQ(call(*service, response), SCSIPERIPHERAL_DDK_TIMEOUT);
        adapter->result = HDF_SUCCESS;
        EXPECT_EQ(service->Close(DEVICE_ID, INTERFACE_INDEX), HDF_SUCCESS);
        EXPECT_TRUE(service->devices_.empty());
        service = std::make_unique<ScsiDdkService>(nullptr);
        ASSERT_NO_FATAL_FAILURE(Open());
        ASSERT_NE(memory, nullptr);
        EXPECT_EQ(call(*service, response), SCSIPERIPHERAL_DDK_INVALID_OPERATION);
    }
};

HWTEST_F(ScsiDdkServiceTest, ModulePermissionAndCloseOwnership, TestSize.Level1) {
    EXPECT_EQ(service->Init(), HDF_SUCCESS);
    EXPECT_EQ(service->Release(), HDF_SUCCESS);
    permissionGranted = false;
    EXPECT_EQ(service->Init(), SCSIPERIPHERAL_DDK_NO_PERM);
    EXPECT_EQ(service->Release(), SCSIPERIPHERAL_DDK_NO_PERM);
    int fd = -1;
    EXPECT_EQ(service->Open(DEVICE_ID, INTERFACE_INDEX, fd), SCSIPERIPHERAL_DDK_NO_PERM);
    EXPECT_EQ(service->Close(DEVICE_ID, INTERFACE_INDEX), SCSIPERIPHERAL_DDK_NO_PERM);
    permissionGranted = true;
    ASSERT_NO_FATAL_FAILURE(Open());
    ASSERT_NE(memory, nullptr);
    EXPECT_EQ(service->Open(DEVICE_ID, INTERFACE_INDEX, fd), SCSIPERIPHERAL_DDK_INVALID_OPERATION);
    auto device = service->devices_.at({DEVICE_ID, INTERFACE_INDEX});
    const int32_t pid = device->pid;
    device->pid = pid + 1;
    EXPECT_EQ(service->Close(DEVICE_ID, INTERFACE_INDEX), SCSIPERIPHERAL_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service->devices_.size(), 1U);
    device->pid = pid;
    const int devFd = device->devFd;
    const int mapFd = device->memMapFd;
    EXPECT_EQ(service->Close(DEVICE_ID, INTERFACE_INDEX), HDF_SUCCESS);
    EXPECT_EQ(device->devFd, -1);
    EXPECT_EQ(device->memMapFd, -1);
    EXPECT_EQ(fcntl(devFd, F_GETFD), -1);
    EXPECT_EQ(fcntl(mapFd, F_GETFD), -1);
    EXPECT_EQ(service->Close(DEVICE_ID, INTERFACE_INDEX), SCSIPERIPHERAL_DDK_DEVICE_NOT_FOUND);
}

HWTEST_F(ScsiDdkServiceTest, ReplyFdScopesAndServiceDestruction, TestSize.Level1) {
    EXPECT_EQ(ScsiDdkReplyFd::Keep(-1), -1);
    int outerFd = open("/dev/null", O_RDWR | O_CLOEXEC);
    int innerFd = open("/dev/null", O_RDWR | O_CLOEXEC);
    ASSERT_GE(outerFd, 0);
    ASSERT_GE(innerFd, 0);
    {
        ScsiDdkReplyFd outer;
        EXPECT_EQ(ScsiDdkReplyFd::Keep(outerFd), outerFd);
        {
            ScsiDdkReplyFd inner;
            EXPECT_EQ(ScsiDdkReplyFd::Keep(innerFd), innerFd);
        }
        EXPECT_EQ(fcntl(innerFd, F_GETFD), -1);
        EXPECT_GE(fcntl(outerFd, F_GETFD), 0);
    }
    EXPECT_EQ(fcntl(outerFd, F_GETFD), -1);
    ASSERT_NO_FATAL_FAILURE(Open());
    ASSERT_NE(memory, nullptr);
    auto device = service->devices_.at({DEVICE_ID, INTERFACE_INDEX});
    const int devFd = device->devFd;
    const int mapFd = device->memMapFd;
    service.reset();
    EXPECT_EQ(fcntl(devFd, F_GETFD), -1);
    EXPECT_EQ(fcntl(mapFd, F_GETFD), -1);
}

HWTEST_F(ScsiDdkServiceTest, IndependentInterfaceOwnershipAndClosedState, TestSize.Level1) {
    ASSERT_NO_FATAL_FAILURE(Open());
    ASSERT_NE(memory, nullptr);
    auto first = service->devices_.at({DEVICE_ID, INTERFACE_INDEX});
    ASSERT_NO_FATAL_FAILURE(Open(DEVICE_MEM_MAP_SIZE, INTERFACE_INDEX + 1));
    ASSERT_NE(memory, nullptr);
    EXPECT_EQ(service->devices_.size(), 2U);
    EXPECT_EQ(service->Close(DEVICE_ID, INTERFACE_INDEX + 1), HDF_SUCCESS);
    EXPECT_EQ(service->devices_.size(), 1U);
    EXPECT_EQ(service->Close(DEVICE_ID, INTERFACE_INDEX), HDF_SUCCESS);
    service->devices_.emplace(first->key, first);
    ScsiPeripheralTestUnitReadyRequest request{};
    ScsiPeripheralResponse response{};
    EXPECT_EQ(service->TestUnitReady(DEVICE_ID, INTERFACE_INDEX, request, response),
              SCSIPERIPHERAL_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service->Close(DEVICE_ID, INTERFACE_INDEX), HDF_SUCCESS);
}

HWTEST_F(ScsiDdkServiceTest, MappingFileSizeAndInvalidDescriptor, TestSize.Level1) {
    ASSERT_NO_FATAL_FAILURE(Open());
    ASSERT_NE(memory, nullptr);
    ScsiPeripheralIORequest request{};
    request.memMapSize = DEVICE_MEM_MAP_SIZE;
    request.bufferLength = 512;
    ScsiPeripheralResponse response{};
    auto device = service->devices_.at({DEVICE_ID, INTERFACE_INDEX});
    ASSERT_EQ(ftruncate(device->memMapFd, 128), 0);
    EXPECT_EQ(service->Read10(DEVICE_ID, INTERFACE_INDEX, request, response), SCSIPERIPHERAL_DDK_INVALID_PARAMETER);
    ASSERT_EQ(ftruncate(device->memMapFd, DEVICE_MEM_MAP_SIZE), 0);
    int fd = std::exchange(device->memMapFd, -1);
    EXPECT_EQ(service->Read10(DEVICE_ID, INTERFACE_INDEX, request, response), SCSIPERIPHERAL_DDK_IO_ERROR);
    device->memMapFd = fd;
    request.memMapSize = 0;
    EXPECT_EQ(service->Read10(DEVICE_ID, INTERFACE_INDEX, request, response), SCSIPERIPHERAL_DDK_INVALID_PARAMETER);
    EXPECT_EQ(adapter->calls, 0);
}

HWTEST_F(ScsiDdkServiceTest, CapacityCommandsDecodeOnlyCompleteFields, TestSize.Level1) {
    ScsiPeripheralReadCapacityRequest request{};
    ScsiPeripheralCapacityInfo output{};
    Exercise([&](auto &svc, auto &response) { return svc.ReadCapacity10(1, 2, request, output, response); });
    ResetMapping();
    service = std::make_unique<ScsiDdkService>(adapter);
    ASSERT_NO_FATAL_FAILURE(Open());
    adapter->bytes = {0x12, 0x34, 0x56, 0x78, 0, 0, 2, 0};
    ScsiPeripheralResponse response{};
    EXPECT_EQ(service->ReadCapacity10(1, 2, request, output, response), 0);
    EXPECT_EQ(output.lbAddress, 0x12345678U);
    EXPECT_EQ(output.lbLength, 512U);
    adapter->actual = 7;
    EXPECT_EQ(service->ReadCapacity10(1, 2, request, output, response), 0);
    EXPECT_EQ(output.lbLength, 0U);
    adapter->actual = 9;
    EXPECT_EQ(service->ReadCapacity10(1, 2, request, output, response), 0);
    EXPECT_EQ(output.lbLength, 0U);
}

HWTEST_F(ScsiDdkServiceTest, Capacity16BranchesAndWideValues, TestSize.Level1) {
    ScsiPeripheralReadCapacity16Request request{};
    ScsiPeripheralCapacity16Info output{};
    Exercise([&](auto &svc, auto &response) { return svc.ReadCapacity16(1, 2, request, output, response); });
    ResetMapping();
    service = std::make_unique<ScsiDdkService>(adapter);
    ASSERT_NO_FATAL_FAILURE(Open());
    adapter->bytes.assign(32, 0);
    adapter->bytes[3] = 1;
    adapter->bytes[7] = 2;
    adapter->bytes[10] = 0x10;
    ScsiPeripheralResponse response{};
    EXPECT_EQ(service->ReadCapacity16(1, 2, request, output, response), 0);
    EXPECT_EQ(output.returnedLba, 0x100000002ULL);
    EXPECT_EQ(output.lbLength, 4096U);
    adapter->actual = 11;
    EXPECT_EQ(service->ReadCapacity16(1, 2, request, output, response), 0);
    EXPECT_EQ(output.lbLength, 0U);
    adapter->actual = 33;
    EXPECT_EQ(service->ReadCapacity16(1, 2, request, output, response), 0);
    EXPECT_EQ(output.returnedLba, 0U);
}

HWTEST_F(ScsiDdkServiceTest, InquiryStandardVpdAndZeroLength, TestSize.Level1) {
    ScsiPeripheralInquiryRequest request{};
    request.memMapSize = 150000;
    request.offset = 32;
    request.allocationLength = 36;
    ScsiPeripheralInquiryInfo output{};
    Exercise([&](auto &svc, auto &response) { return svc.Inquiry(1, 2, request, output, response); });
    ResetMapping();
    service = std::make_unique<ScsiDdkService>(adapter);
    ASSERT_NO_FATAL_FAILURE(Open());
    ScsiPeripheralResponse response{};
    adapter->bytes.assign(36, 'A');
    adapter->bytes[0] = 0;
    EXPECT_EQ(service->Inquiry(1, 2, request, output, response), 0);
    EXPECT_EQ(output.idVendor.size(), 8U);
    EXPECT_EQ(output.idProduct.size(), 16U);
    EXPECT_EQ(output.revProduct.size(), 4U);
    request.allocationLength = 20;
    EXPECT_EQ(service->Inquiry(1, 2, request, output, response), 0);
    EXPECT_EQ(output.idProduct.at(3), 'A');
    EXPECT_EQ(output.idProduct.at(4), 0);
    request.byte1 = 1;
    request.pageCode = 0x80;
    EXPECT_EQ(service->Inquiry(1, 2, request, output, response), 0);
    EXPECT_TRUE(output.idVendor.empty());
    request.allocationLength = 0;
    EXPECT_EQ(service->Inquiry(1, 2, request, output, response), 0);
    request.byte1 = 0;
    EXPECT_EQ(service->Inquiry(1, 2, request, output, response), 0);
    request.memMapSize = 0;
    EXPECT_EQ(service->Inquiry(1, 2, request, output, response), 401);
}

HWTEST_F(ScsiDdkServiceTest, ExplicitSenseActualLengthAndClamp, TestSize.Level1) {
    ScsiPeripheralRequestSenseRequest request{};
    request.allocationLength = 18;
    Exercise([&](auto &svc, auto &response) { return svc.RequestSense(1, 2, request, response); });
    ResetMapping();
    service = std::make_unique<ScsiDdkService>(adapter);
    ASSERT_NO_FATAL_FAILURE(Open());
    ScsiPeripheralResponse response{};
    adapter->bytes.assign(252, 0x70);
    EXPECT_EQ(service->RequestSense(1, 2, request, response), 0);
    EXPECT_EQ(response.sbLenWr, 18);
    EXPECT_EQ(response.senseData.size(), 18U);
    request.allocationLength = 255;
    EXPECT_EQ(service->RequestSense(1, 2, request, response), 0);
    EXPECT_EQ(response.sbLenWr, 252);
    adapter->actual = 253;
    EXPECT_EQ(service->RequestSense(1, 2, request, response), 0);
    EXPECT_EQ(response.sbLenWr, 0);
    request.allocationLength = 0;
    adapter->actual = 0;
    EXPECT_EQ(service->RequestSense(1, 2, request, response), 0);
}

HWTEST_F(ScsiDdkServiceTest, GenericCdbBranches, TestSize.Level1) {
    ScsiPeripheralRequest request{};
    request.commandDescriptorBlock = {0};
    request.dataTransferDirection = SG_DXFER_NONE;
    Exercise([&](auto &svc, auto &response) { return svc.SendRequestByCDB(1, 2, request, response); });
    ResetMapping();
    service = std::make_unique<ScsiDdkService>(adapter);
    ASSERT_NO_FATAL_FAILURE(Open());
    ScsiPeripheralResponse response{};
    request.commandDescriptorBlock.clear();
    EXPECT_EQ(service->SendRequestByCDB(1, 2, request, response), 401);
    request.commandDescriptorBlock.resize(17);
    EXPECT_EQ(service->SendRequestByCDB(1, 2, request, response), 401);
    request.commandDescriptorBlock.resize(16);
    request.dataTransferDirection = SG_DXFER_FROM_DEV;
    request.memMapSize = 150000;
    request.bufferLength = 64;
    EXPECT_EQ(service->SendRequestByCDB(1, 2, request, response), 0);
    EXPECT_EQ(adapter->length, 64U);
    request.dataTransferDirection = SG_DXFER_TO_FROM_DEV;
    EXPECT_EQ(service->SendRequestByCDB(1, 2, request, response), 0);
    request.memMapSize = 0;
    EXPECT_EQ(service->SendRequestByCDB(1, 2, request, response), 401);
}

HWTEST_F(ScsiDdkServiceTest, UnmapActualParameterLengthBoundary, TestSize.Level1) {
    ScsiPeripheralUnmapRequest request{};
    request.memMapSize = 150000;
    request.offset = 1024;
    request.bufferLength = 24;
    Exercise([&](auto &svc, auto &response) { return svc.Unmap(1, 2, request, response); });
    ResetMapping();
    service = std::make_unique<ScsiDdkService>(adapter);
    ASSERT_NO_FATAL_FAILURE(Open());
    ScsiPeripheralResponse response{};
    request.bufferLength = 65536;
    EXPECT_EQ(service->Unmap(1, 2, request, response), 401);
    request.bufferLength = 65535;
    EXPECT_EQ(service->Unmap(1, 2, request, response), 0);
    EXPECT_EQ(adapter->command[7], 255);
    EXPECT_EQ(adapter->command[8], 255);
    EXPECT_EQ(adapter->length, 65535U);
}

HWTEST_F(ScsiDdkServiceTest, TestUnitReadyAccessResultAndCommand, TestSize.Level1) {
    ScsiPeripheralTestUnitReadyRequest request{};
    Exercise([&](auto &svc, auto &response) { return svc.TestUnitReady(1, 2, request, response); });
    EXPECT_EQ(adapter->command[0], 0);
}

HWTEST_F(ScsiDdkServiceTest, Read10AccessResultAndCommand, TestSize.Level1) {
    ScsiPeripheralIORequest request{};
    request.memMapSize = 150000;
    request.offset = 1024;
    request.bufferLength = 512;
    request.lbAddress = 0x12345678;
    request.transferLength = 1;
    Exercise([&](auto &svc, auto &response) { return svc.Read10(1, 2, request, response); });
    EXPECT_EQ(adapter->command[0], 40);
}

HWTEST_F(ScsiDdkServiceTest, Write10AccessResultAndCommand, TestSize.Level1) {
    ScsiPeripheralIORequest request{};
    request.memMapSize = 150000;
    request.offset = 1024;
    request.bufferLength = 512;
    request.lbAddress = 0x12345678;
    request.transferLength = 1;
    Exercise([&](auto &svc, auto &response) { return svc.Write10(1, 2, request, response); });
    EXPECT_EQ(adapter->command[0], 42);
}

HWTEST_F(ScsiDdkServiceTest, Read16AccessResultAndCommand, TestSize.Level1) {
    ScsiPeripheralIO16Request request{};
    request.memMapSize = 150000;
    request.offset = 1024;
    request.bufferLength = 512;
    request.lbAddress = 0x123456789abcdef0ULL;
    request.transferLength = 0x12345678;
    Exercise([&](auto &svc, auto &response) { return svc.Read16(1, 2, request, response); });
    EXPECT_EQ(adapter->command[0], 136);
    ASSERT_EQ(adapter->command.size(), 16U);
    EXPECT_EQ((std::vector<uint8_t>(adapter->command.begin() + 2, adapter->command.begin() + 10)),
              (std::vector<uint8_t>{0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc, 0xde, 0xf0}));
    EXPECT_EQ((std::vector<uint8_t>(adapter->command.begin() + 10, adapter->command.begin() + 14)),
              (std::vector<uint8_t>{0x12, 0x34, 0x56, 0x78}));
}

HWTEST_F(ScsiDdkServiceTest, Write16AccessResultAndCommand, TestSize.Level1) {
    ScsiPeripheralIO16Request request{};
    request.memMapSize = 150000;
    request.offset = 1024;
    request.bufferLength = 512;
    request.lbAddress = 0x123456789abcdef0ULL;
    request.transferLength = 0x12345678;
    Exercise([&](auto &svc, auto &response) { return svc.Write16(1, 2, request, response); });
    EXPECT_EQ(adapter->command[0], 138);
    ASSERT_EQ(adapter->command.size(), 16U);
    EXPECT_EQ((std::vector<uint8_t>(adapter->command.begin() + 2, adapter->command.begin() + 10)),
              (std::vector<uint8_t>{0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc, 0xde, 0xf0}));
    EXPECT_EQ((std::vector<uint8_t>(adapter->command.begin() + 10, adapter->command.begin() + 14)),
              (std::vector<uint8_t>{0x12, 0x34, 0x56, 0x78}));
}

HWTEST_F(ScsiDdkServiceTest, Verify10AccessResultAndCommand, TestSize.Level1) {
    ScsiPeripheralVerifyRequest request{};
    Exercise([&](auto &svc, auto &response) { return svc.Verify10(1, 2, request, response); });
    EXPECT_EQ(adapter->command[0], 47);
}

HWTEST_F(ScsiDdkServiceTest, Verify16AccessResultAndCommand, TestSize.Level1) {
    ScsiPeripheralVerify16Request request{};
    Exercise([&](auto &svc, auto &response) { return svc.Verify16(1, 2, request, response); });
    EXPECT_EQ(adapter->command[0], 143);
}

HWTEST_F(ScsiDdkServiceTest, SynchronizeCacheAccessResultAndCommand, TestSize.Level1) {
    ScsiPeripheralSyncCacheRequest request{};
    Exercise([&](auto &svc, auto &response) { return svc.SynchronizeCache(1, 2, request, response); });
    EXPECT_EQ(adapter->command[0], 53);
}

HWTEST_F(ScsiDdkServiceTest, StartStopUnitAccessResultAndCommand, TestSize.Level1) {
    ScsiPeripheralStartStopRequest request{};
    Exercise([&](auto &svc, auto &response) { return svc.StartStopUnit(1, 2, request, response); });
    EXPECT_EQ(adapter->command[0], 27);
}

HWTEST_F(ScsiDdkServiceTest, Read10Normal001, TestSize.Level1) {
    ASSERT_NO_FATAL_FAILURE(Open());
    ASSERT_NE(memory, nullptr);
    ScsiPeripheralIORequest request{};
    request.memMapSize = 150000;
    request.offset = 0;
    request.bufferLength = 512U;
    request.transferLength = 1;
    request.timeout = TIMEOUT_MS;
    ScsiPeripheralResponse response{};
    EXPECT_EQ(service->Read10(DEVICE_ID, INTERFACE_INDEX, request, response), 0);
    EXPECT_EQ(adapter->calls, 1);
    EXPECT_EQ(adapter->length, 512U);
}

HWTEST_F(ScsiDdkServiceTest, Read10OverflowCheck001, TestSize.Level1) {
    ASSERT_NO_FATAL_FAILURE(Open());
    ASSERT_NE(memory, nullptr);
    ScsiPeripheralIORequest request{};
    request.memMapSize = 150000;
    request.offset = 1;
    request.bufferLength = 4294967295U;
    request.transferLength = 65535;
    request.timeout = TIMEOUT_MS;
    ScsiPeripheralResponse response{};
    EXPECT_EQ(service->Read10(DEVICE_ID, INTERFACE_INDEX, request, response), 401);
    EXPECT_EQ(adapter->calls, 0);
}

HWTEST_F(ScsiDdkServiceTest, Read10Boundary001, TestSize.Level1) {
    ASSERT_NO_FATAL_FAILURE(Open());
    ASSERT_NE(memory, nullptr);
    ScsiPeripheralIORequest request{};
    request.memMapSize = 150000;
    request.offset = 0;
    request.bufferLength = 150000U;
    request.transferLength = 65535;
    request.timeout = TIMEOUT_MS;
    ScsiPeripheralResponse response{};
    EXPECT_EQ(service->Read10(DEVICE_ID, INTERFACE_INDEX, request, response), 0);
    EXPECT_EQ(adapter->calls, 1);
    EXPECT_EQ(adapter->length, 150000U);
}

HWTEST_F(ScsiDdkServiceTest, Read10ZeroLbLength001, TestSize.Level1) {
    ASSERT_NO_FATAL_FAILURE(Open());
    ASSERT_NE(memory, nullptr);
    ScsiPeripheralIORequest request{};
    request.memMapSize = 150000;
    request.offset = 0;
    request.bufferLength = 0U;
    request.transferLength = 1;
    request.timeout = TIMEOUT_MS;
    ScsiPeripheralResponse response{};
    EXPECT_EQ(service->Read10(DEVICE_ID, INTERFACE_INDEX, request, response), 0);
    EXPECT_EQ(adapter->calls, 1);
    EXPECT_EQ(adapter->length, 0U);
}

HWTEST_F(ScsiDdkServiceTest, Read10SmallMemMap001, TestSize.Level1) {
    ASSERT_NO_FATAL_FAILURE(Open());
    ASSERT_NE(memory, nullptr);
    ScsiPeripheralIORequest request{};
    request.memMapSize = 1;
    request.offset = 0;
    request.bufferLength = 512U;
    request.transferLength = 1;
    request.timeout = TIMEOUT_MS;
    ScsiPeripheralResponse response{};
    EXPECT_EQ(service->Read10(DEVICE_ID, INTERFACE_INDEX, request, response), 401);
    EXPECT_EQ(adapter->calls, 0);
}

HWTEST_F(ScsiDdkServiceTest, Write10OverflowCheck001, TestSize.Level1) {
    ASSERT_NO_FATAL_FAILURE(Open());
    ASSERT_NE(memory, nullptr);
    ScsiPeripheralIORequest request{};
    request.memMapSize = 150000;
    request.offset = 1;
    request.bufferLength = 4294967295U;
    request.transferLength = 65535;
    request.timeout = TIMEOUT_MS;
    ScsiPeripheralResponse response{};
    EXPECT_EQ(service->Write10(DEVICE_ID, INTERFACE_INDEX, request, response), 401);
    EXPECT_EQ(adapter->calls, 0);
}

HWTEST_F(ScsiDdkServiceTest, Read10TruncationBypass001, TestSize.Level1) {
    ASSERT_NO_FATAL_FAILURE(Open());
    ASSERT_NE(memory, nullptr);
    ScsiPeripheralIORequest request{};
    request.memMapSize = 150000;
    request.offset = 0;
    request.bufferLength = 65536U;
    request.transferLength = 128;
    request.timeout = TIMEOUT_MS;
    ScsiPeripheralResponse response{};
    EXPECT_EQ(service->Read10(DEVICE_ID, INTERFACE_INDEX, request, response), 0);
    EXPECT_EQ(adapter->calls, 1);
    EXPECT_EQ(adapter->length, 65536U);
}

HWTEST_F(ScsiDdkServiceTest, Read10TruncationBypass002, TestSize.Level1) {
    ASSERT_NO_FATAL_FAILURE(Open());
    ASSERT_NE(memory, nullptr);
    ScsiPeripheralIORequest request{};
    request.memMapSize = 150000;
    request.offset = 0;
    request.bufferLength = 135168U;
    request.transferLength = 264;
    request.timeout = TIMEOUT_MS;
    ScsiPeripheralResponse response{};
    EXPECT_EQ(service->Read10(DEVICE_ID, INTERFACE_INDEX, request, response), 0);
    EXPECT_EQ(adapter->calls, 1);
    EXPECT_EQ(adapter->length, 135168U);
}

HWTEST_F(ScsiDdkServiceTest, Read10ZeroTransferLength001, TestSize.Level1) {
    ASSERT_NO_FATAL_FAILURE(Open());
    ASSERT_NE(memory, nullptr);
    ScsiPeripheralIORequest request{};
    request.memMapSize = 150000;
    request.offset = 0;
    request.bufferLength = 0U;
    request.transferLength = 0;
    request.timeout = TIMEOUT_MS;
    ScsiPeripheralResponse response{};
    EXPECT_EQ(service->Read10(DEVICE_ID, INTERFACE_INDEX, request, response), 0);
    EXPECT_EQ(adapter->calls, 1);
    EXPECT_EQ(adapter->length, 0U);
}

HWTEST_F(ScsiDdkServiceTest, Read10BufferSizeExceedsMemMap001, TestSize.Level1) {
    ASSERT_NO_FATAL_FAILURE(Open());
    ASSERT_NE(memory, nullptr);
    ScsiPeripheralIORequest request{};
    request.memMapSize = 4096;
    request.offset = 0;
    request.bufferLength = 10240U;
    request.transferLength = 20;
    request.timeout = TIMEOUT_MS;
    ScsiPeripheralResponse response{};
    EXPECT_EQ(service->Read10(DEVICE_ID, INTERFACE_INDEX, request, response), 401);
    EXPECT_EQ(adapter->calls, 0);
}

HWTEST_F(ScsiDdkServiceTest, Read10TruncationBypass4kSector001, TestSize.Level1) {
    ASSERT_NO_FATAL_FAILURE(Open());
    ASSERT_NE(memory, nullptr);
    ScsiPeripheralIORequest request{};
    request.memMapSize = 150000;
    request.offset = 0;
    request.bufferLength = 65536U;
    request.transferLength = 16;
    request.timeout = TIMEOUT_MS;
    ScsiPeripheralResponse response{};
    EXPECT_EQ(service->Read10(DEVICE_ID, INTERFACE_INDEX, request, response), 0);
    EXPECT_EQ(adapter->calls, 1);
    EXPECT_EQ(adapter->length, 65536U);
}

HWTEST_F(ScsiDdkServiceTest, Write10BufferSizeExceedsMemMap001, TestSize.Level1) {
    ASSERT_NO_FATAL_FAILURE(Open());
    ASSERT_NE(memory, nullptr);
    ScsiPeripheralIORequest request{};
    request.memMapSize = 8192;
    request.offset = 0;
    request.bufferLength = 65536U;
    request.transferLength = 128;
    request.timeout = TIMEOUT_MS;
    ScsiPeripheralResponse response{};
    EXPECT_EQ(service->Write10(DEVICE_ID, INTERFACE_INDEX, request, response), 401);
    EXPECT_EQ(adapter->calls, 0);
}

HWTEST_F(ScsiDdkServiceTest, MappedReadWritePreservesOffsetAndData, TestSize.Level1) {
    ASSERT_NO_FATAL_FAILURE(Open());
    ASSERT_NE(memory, nullptr);
    std::fill_n(memory, memorySize, 0xa5);
    adapter->bytes.assign(512, 0x3c);
    ScsiPeripheralIORequest request{};
    request.memMapSize = DEVICE_MEM_MAP_SIZE;
    request.offset = 1024;
    request.bufferLength = 512;
    request.transferLength = 1;
    ScsiPeripheralResponse response{};
    EXPECT_EQ(service->Read10(DEVICE_ID, INTERFACE_INDEX, request, response), HDF_SUCCESS);
    EXPECT_EQ(memory[1023], 0xa5);
    EXPECT_EQ(memory[1024], 0x3c);
    EXPECT_EQ(memory[1535], 0x3c);
    EXPECT_EQ(memory[1536], 0xa5);
    EXPECT_EQ(service->Write10(DEVICE_ID, INTERFACE_INDEX, request, response), HDF_SUCCESS);
    EXPECT_EQ(adapter->sent, adapter->bytes);
    EXPECT_EQ(adapter->direction, SG_DXFER_TO_DEV);
}


// 扩展关闭自己的接口时，保留其他调用方的资源并拒绝跨调用方关闭。
HWTEST_F(ScsiDdkServiceTest, ExtensionCloseKeepsOtherCallerResources, TestSize.Level1)
{
    ASSERT_NO_FATAL_FAILURE(Open());
    auto own = service->devices_.at({DEVICE_ID, INTERFACE_INDEX});
    ASSERT_NO_FATAL_FAILURE(Open(DEVICE_MEM_MAP_SIZE, INTERFACE_INDEX + 1));
    auto other = service->devices_.at({DEVICE_ID, INTERFACE_INDEX + 1});
    const auto ownerPid = other->pid;
    other->pid = ownerPid + 1;
    EXPECT_EQ(service->Close(DEVICE_ID, INTERFACE_INDEX), HDF_SUCCESS);
    EXPECT_EQ(service->devices_.size(), 1U);
    EXPECT_EQ(own->devFd, -1);
    EXPECT_EQ(own->memMapFd, -1);
    EXPECT_GE(other->devFd, 0);
    EXPECT_GE(other->memMapFd, 0);
    EXPECT_EQ(service->Close(DEVICE_ID, INTERFACE_INDEX + 1), SCSIPERIPHERAL_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service->devices_.size(), 1U);
    other->pid = ownerPid;
    EXPECT_EQ(service->Close(DEVICE_ID, INTERFACE_INDEX + 1), HDF_SUCCESS);
    EXPECT_TRUE(service->devices_.empty());
    EXPECT_EQ(other->devFd, -1);
    EXPECT_EQ(other->memMapFd, -1);
}

} // namespace
