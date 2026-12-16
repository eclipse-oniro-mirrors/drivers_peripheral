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

#include <deque>

#include "blockstorage_test_support.h"
#include "ddk_sysfs_dev_node.h"
#include "ipc_skeleton.h"
#include "usb_ddk_permission.h"
#include "v1_0/iblock_storage_peripheral_ddk.h"
#define private public
#include "blockstorage_ddk_service.h"
#include "blockstorage_linux_adapter.h"
#undef private
namespace OHOS::HDI::Usb::Ddk
{
class BlockStorageTestPermission
{
public:
    static bool VerifyPermission(const std::string&)
    {
        return BlockStorageTest::env.permission;
    }
};
}  // namespace OHOS::HDI::Usb::Ddk
#define DdkPermissionManager BlockStorageTestPermission
#define IPCSkeleton BlockStorageTest::TestIPCSkeleton
#define SysfsDevNode BlockStorageTest::TestSysfsDevNode
#include "blockstorage_ddk_service.cpp"
#undef HDF_LOG_TAG
#include "blockstorage_linux_adapter.cpp"
#undef SysfsDevNode
#undef IPCSkeleton
#undef DdkPermissionManager
#undef open
#undef close
#undef dup
#undef fcntl
#undef mkstemp
#undef unlink
#undef ftruncate
#undef fstat
#undef mmap
#undef munmap
#undef ioctl
#undef memcpy_s
#undef memset_s

using namespace testing;
using namespace testing::ext;
namespace Hdi = OHOS::HDI::Usb::BlockstorageDdk::V1_0;
namespace
{
class MockStorageAdapter : public Hdi::LinuxBlockStorageOsAdapter
{
public:
    MOCK_METHOD(int32_t, OpenDevice, (uint32_t, uint32_t, uint8_t, int32_t&, Hdi::AdapterDeviceInfo*), (override));
    MOCK_METHOD(void, CloseDevice, (int32_t), (override));
    MOCK_METHOD(int32_t, SendScsiCommand,
                (int32_t, const uint8_t*, uint8_t, int32_t, uint8_t*, uint32_t, uint32_t, Hdi::ScsiResponse&),
                (override));
};
struct CommandPlan
{
    int result = 0;
    uint8_t status = 0;
    int actual = -1;
    std::vector<uint8_t> payload;
};
struct CommandRecord
{
    std::vector<uint8_t> cdb, data;
    uint32_t length, timeout;
    int direction;
};
class BlockStorageServiceTest : public Test
{
protected:
    void SetUp() override
    {
        BlockStorageTest::Reset();
        adapter_ = std::make_shared<NiceMock<MockStorageAdapter>>();
        ON_CALL(*adapter_, OpenDevice(_, _, _, _, _))
            .WillByDefault(Invoke(
                [](uint32_t, uint32_t, uint8_t, int32_t& fd, Hdi::AdapterDeviceInfo*)
                {
                    fd = BlockStorageTest::NewFd();
                    return 0;
                }));
        ON_CALL(*adapter_, CloseDevice(_)).WillByDefault(Invoke([](int fd) { BlockStorageTest::Close(fd); }));
        ON_CALL(*adapter_, SendScsiCommand(_, _, _, _, _, _, _, _))
            .WillByDefault(Invoke(
                [this](int, const uint8_t* cdb, uint8_t len, int direction, uint8_t* data, uint32_t size,
                       uint32_t timeout, Hdi::ScsiResponse& r)
                {
                    CommandRecord record{std::vector<uint8_t>(cdb, cdb + len), {}, size, timeout, direction};
                    if (direction == SG_DXFER_TO_DEV && size)
                        record.data.assign(data, data + size);
                    commands_.push_back(record);
                    CommandPlan p;
                    if (!plans_[cdb[0]].empty())
                    {
                        p = plans_[cdb[0]].front();
                        plans_[cdb[0]].pop_front();
                    }
                    r = {};
                    r.status = p.status;
                    r.transferredLength = p.actual < 0 ? size : static_cast<uint32_t>(p.actual);
                    r.resId = static_cast<int32_t>(size) - static_cast<int32_t>(r.transferredLength);
                    if (data && size)
                    {
                        std::memset(data, 0, size);
                        if (!p.payload.empty())
                            std::memcpy(data, p.payload.data(), std::min<size_t>(size, p.payload.size()));
                        else if (cdb[0] == 0x12)
                        {
                            data[1] = rmb_;
                            data[2] = version_;
                        }
                        else if (cdb[0] == 0x25)
                        {
                            Encode(data, lastLba_ > UINT32_MAX ? UINT32_MAX : lastLba_, 4);
                            Encode(data + 4, blockSize_, 4);
                        }
                        else if (cdb[0] == 0x9E)
                        {
                            Encode(data, lastLba_, 8);
                            Encode(data + 8, blockSize_, 4);
                        }
                        else if (direction == SG_DXFER_FROM_DEV)
                            std::memset(data, 0x5A, size);
                    }
                    return p.result;
                }));
        service_ = std::make_unique<Hdi::BlockStorageDdkService>(adapter_);
    }
    void TearDown() override
    {
        service_.reset();
        for (int fd : replies_)
            BlockStorageTest::Close(fd);
        EXPECT_TRUE(BlockStorageTest::env.maps.empty());
        EXPECT_TRUE(BlockStorageTest::env.files.empty());
    }
    static void Encode(uint8_t* p, uint64_t v, unsigned n)
    {
        for (unsigned i = 0; i < n; ++i)
            p[n - i - 1] = static_cast<uint8_t>(v >> (8 * i));
    }
    int Open(uint64_t id = 17)
    {
        int fd = -1;
        int ret = service_->Open(id, fd);
        if (fd >= 0)
            replies_.push_back(fd);
        return ret;
    }
    void Prepare()
    {
        ASSERT_EQ(Open(), 0);
        uint64_t n = 0;
        uint32_t b = 0;
        ASSERT_EQ(service_->ReadCapacity(17, n, b, response_), 0);
        ASSERT_EQ(b, 512u);
    }
    Hdi::BlockStorageServiceImpl* Device()
    {
        return service_->devMap_.at(17).get();
    }
    Hdi::BlockStorageIORequest Request(uint32_t bytes = 512)
    {
        return Hdi::BlockStorageIORequest{0, 1, 2048, 512, bytes};
    }
    void Backing(uint32_t size = 2048)
    {
        ASSERT_EQ(BlockStorageTest::Truncate(Device()->memMapFd, size), 0);
    }
    std::shared_ptr<NiceMock<MockStorageAdapter>> adapter_;
    std::unique_ptr<Hdi::BlockStorageDdkService> service_;
    std::map<int, std::deque<CommandPlan>> plans_;
    std::vector<CommandRecord> commands_;
    std::vector<int> replies_;
    Hdi::BlockStorageResponse response_{};
    uint64_t lastLba_ = 999;
    uint32_t blockSize_ = 512;
    uint8_t rmb_ = 0, version_ = 6;
};
HWTEST_F(BlockStorageServiceTest, InitReleaseNullAdapterAndPermissions, TestSize.Level1)
{
    EXPECT_EQ(service_->Init(), 0);
    EXPECT_EQ(service_->Release(), 0);
    Hdi::BlockStorageDdkService empty(nullptr);
    int fd = 1;
    EXPECT_EQ(empty.Init(), Hdi::BLOCKSTORAGE_DDK_INIT_ERROR);
    EXPECT_EQ(empty.Open(1, fd), Hdi::BLOCKSTORAGE_DDK_BUSY);
    EXPECT_EQ(fd, -1);
    BlockStorageTest::env.permission = false;
    EXPECT_EQ(service_->Init(), 201);
    EXPECT_EQ(service_->Release(), 201);
    EXPECT_EQ(Open(), 201);
    EXPECT_EQ(service_->Close(17), 201);
    Hdi::BlockStorageDeviceInfo info{};
    Hdi::BlockStorageErrorDetail error{};
    uint64_t n = 0;
    uint32_t b = 0;
    auto io = Request();
    Hdi::BlockStorageStartStopRequest req{};
    EXPECT_EQ(service_->GetDeviceInfo(17, info), 201);
    EXPECT_EQ(service_->ReadCapacity(17, n, b, response_), 201);
    EXPECT_EQ(service_->Read(17, io, response_), 201);
    EXPECT_EQ(service_->Write(17, io, response_), 201);
    EXPECT_EQ(service_->Sync(17, response_), 201);
    EXPECT_EQ(service_->Discard(17, 0, 1, response_), 201);
    EXPECT_EQ(service_->SendSecurityCommand(17, true, 0, 0, false, 2048, 0, 512, response_), 201);
    EXPECT_EQ(service_->GetLastError(17, error), 201);
    EXPECT_EQ(service_->Eject(17, response_), 201);
    EXPECT_EQ(service_->StartStopUnit(17, req, response_), 201);
}
HWTEST_F(BlockStorageServiceTest, MissingDeviceAndCallerOwnership, TestSize.Level1)
{
    Hdi::BlockStorageDeviceInfo info{};
    Hdi::BlockStorageErrorDetail error{};
    uint64_t n = 0;
    uint32_t b = 0;
    auto io = Request();
    Hdi::BlockStorageStartStopRequest req{};
    EXPECT_EQ(service_->Close(17), Hdi::BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service_->GetDeviceInfo(17, info), Hdi::BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service_->ReadCapacity(17, n, b, response_), Hdi::BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service_->Read(17, io, response_), Hdi::BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service_->Sync(17, response_), Hdi::BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service_->Discard(17, 0, 1, response_), Hdi::BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service_->SendSecurityCommand(17, true, 0, 0, false, 2048, 0, 512, response_),
              Hdi::BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service_->StartStopUnit(17, req, response_), Hdi::BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service_->GetLastError(17, error), 0);
    EXPECT_EQ(error.errorCode, 0);
    ASSERT_EQ(Open(), 0);
    BlockStorageTest::env.pid = 101;
    EXPECT_EQ(service_->ReadCapacity(17, n, b, response_), Hdi::BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service_->Read(17, io, response_), Hdi::BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service_->Sync(17, response_), Hdi::BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service_->Discard(17, 0, 1, response_), Hdi::BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service_->Eject(17, response_), Hdi::BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service_->StartStopUnit(17, req, response_), Hdi::BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND);

    EXPECT_EQ(service_->Close(17), Hdi::BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(service_->GetDeviceInfo(17, info), Hdi::BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND);
    BlockStorageTest::env.pid = 100;
    Device()->isOpen = false;
    EXPECT_EQ(service_->GetDeviceInfo(17, info), Hdi::BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND);
    Device()->isOpen = true;
    EXPECT_EQ(Open(), Hdi::BLOCKSTORAGE_DDK_BUSY);
}
HWTEST_F(BlockStorageServiceTest, OpenRollbackEveryAcquisitionBoundary, TestSize.Level1)
{
    EXPECT_CALL(*adapter_, OpenDevice(_, _, _, _, _)).WillOnce(Return(Hdi::BLOCKSTORAGE_DDK_IO_ERROR));
    EXPECT_EQ(Open(), Hdi::BLOCKSTORAGE_DDK_IO_ERROR);
    EXPECT_TRUE(service_->devMap_.empty());
    Mock::VerifyAndClearExpectations(adapter_.get());
    BlockStorageTest::env.failCreate = true;
    EXPECT_EQ(Open(), Hdi::BLOCKSTORAGE_DDK_IO_ERROR);
    BlockStorageTest::env.failCreate = false;
    BlockStorageTest::env.failUnlink = true;
    EXPECT_EQ(Open(), Hdi::BLOCKSTORAGE_DDK_IO_ERROR);
    BlockStorageTest::env.failUnlink = false;
    plans_[0x12].push_back({Hdi::BLOCKSTORAGE_DDK_TIMEOUT});
    EXPECT_EQ(Open(), Hdi::BLOCKSTORAGE_DDK_TIMEOUT);
    plans_[0x1B].push_back({Hdi::BLOCKSTORAGE_DDK_IO_ERROR});
    EXPECT_EQ(Open(), Hdi::BLOCKSTORAGE_DDK_IO_ERROR);
    BlockStorageTest::env.failDup = true;
    EXPECT_EQ(Open(), Hdi::BLOCKSTORAGE_DDK_IO_ERROR);
    BlockStorageTest::env.failDup = false;
    EXPECT_TRUE(service_->devMap_.empty());
    EXPECT_TRUE(BlockStorageTest::env.files.empty());
    ASSERT_EQ(Open(), 0);
    const auto count = commands_.size();
    EXPECT_EQ(service_->Close(17), 0);
    EXPECT_EQ(commands_.size(), count);
}
HWTEST_F(BlockStorageServiceTest, InquiryShortResponsesAndRemovableMedia, TestSize.Level1)
{
    uint64_t id = 100;
    for (uint8_t status : {uint8_t{0}, uint8_t{2}, uint8_t{8}})
    {
        for (int actual : {0, 1, 2, 3, 9, 18, 33, 36, 37})
        {
            for (uint8_t version : {uint8_t{0}, uint8_t{1}, uint8_t{2}, uint8_t{6}})
            {
                plans_[0x12].push_back({0, status, actual});
                rmb_ = 0x80;
                version_ = version;
                ASSERT_EQ(Open(id), 0);
                Hdi::BlockStorageDeviceInfo info{};
                ASSERT_EQ(service_->GetDeviceInfo(id, info), 0);
                const bool valid = status == 0 && actual <= 36;
                EXPECT_EQ(info.deviceType, valid && actual >= 1 ? 0 : 0xFF);
                EXPECT_EQ(info.blockSize, 0u);
                EXPECT_TRUE(info.serialNumber.empty());
                EXPECT_EQ(commands_[commands_.size() - 2].cdb[4], valid && actual >= 2 ? 3 : 1);
                EXPECT_EQ(service_->Close(id++), 0);
            }
        }
    }
}
HWTEST_F(BlockStorageServiceTest, ModeSenseAvailableFieldsAndOptionalFailures, TestSize.Level1)
{
    uint64_t id = 200;
    std::vector<std::pair<CommandPlan, uint32_t>> cases = {
        {{Hdi::BLOCKSTORAGE_DDK_TIMEOUT}, 0},
        {{0, 2, 64}, 0},
        {{0, 0, 2}, 0},
        {{0, 0, 65}, 0},
        {{0, 0, 3, {1, 0, 0x80}}, 0},
        {{0, 0, 3, {3, 0, 0x80}}, 1u << 2},
        {{0, 0, 7, {23, 0, 0x80, 0, 8, 18, 4}}, (1u << 2) | (1u << 4)},
        {{0, 0, 7, {23, 0, 0, 0, 8, 18, 0}}, 0},
        {{0, 0, 7, {23, 0, 0, 0, 8, 0, 4}}, 0},
        {{0, 0, 7, {23, 0, 0, 0, 9, 18, 4}}, 0},
        {{0, 0, 7, {23, 0, 0, 20, 8, 18, 4}}, 0},
        {{0, 0, 5, {23, 0, 0, 0, 8}}, 0}};
    for (const auto& sample : cases)
    {
        plans_[0x1A].push_back(sample.first);
        ASSERT_EQ(Open(id), 0);
        Hdi::BlockStorageDeviceInfo info{};
        ASSERT_EQ(service_->GetDeviceInfo(id, info), 0);
        EXPECT_EQ(info.capabilities, sample.second);
        EXPECT_EQ(service_->Close(id++), 0);
    }
}
HWTEST_F(BlockStorageServiceTest, ReadCapacityTenValidityAndCacheRetention, TestSize.Level1)
{
    ASSERT_EQ(Open(), 0);
    uint64_t n = 77;
    uint32_t b = 88;
    EXPECT_EQ(service_->ReadCapacity(17, n, b, response_), 0);
    EXPECT_EQ(n, 1000u);
    EXPECT_EQ(b, 512u);
    for (uint8_t status : {uint8_t{0}, uint8_t{2}})
    {
        for (int actual : {0, 4, 8, 9})
        {
            n = 77;
            b = 88;
            plans_[0x25].push_back({0, status, actual});
            auto count = commands_.size();
            EXPECT_EQ(service_->ReadCapacity(17, n, b, response_), 0);
            EXPECT_EQ(commands_.size(), count + 1);
            EXPECT_EQ(n, status == 0 && actual == 8 ? 1000u : 77u);
            EXPECT_EQ(Device()->blockSize, 512u);
        }
    }
    plans_[0x25].push_back({Hdi::BLOCKSTORAGE_DDK_TIMEOUT});
    EXPECT_EQ(service_->ReadCapacity(17, n, b, response_), Hdi::BLOCKSTORAGE_DDK_TIMEOUT);
    Hdi::BlockStorageErrorDetail error{};
    EXPECT_EQ(service_->GetLastError(17, error), 0);
    EXPECT_EQ(error.errorCode, Hdi::BLOCKSTORAGE_DDK_TIMEOUT);
    blockSize_ = 0;
    EXPECT_EQ(service_->ReadCapacity(17, n, b, response_), 0);
    EXPECT_EQ(Device()->blockSize, 512u);
}
HWTEST_F(BlockStorageServiceTest, ReadCapacitySixteenBoundaryAndInvalidGeometry, TestSize.Level1)
{
    lastLba_ = 0x100000000ULL;
    ASSERT_EQ(Open(), 0);
    uint64_t n = 0;
    uint32_t b = 0;
    EXPECT_EQ(service_->ReadCapacity(17, n, b, response_), 0);
    EXPECT_EQ(n, 0x100000001ULL);
    EXPECT_TRUE(Device()->use16Byte);
    EXPECT_EQ(commands_[commands_.size() - 2].cdb[0], 0x25);
    EXPECT_EQ(commands_.back().cdb[0], 0x9E);
    EXPECT_EQ(commands_.back().cdb[13], 32);
    for (uint8_t status : {uint8_t{0}, uint8_t{2}})
    {
        for (int actual : {0, 11, 12, 32, 33})
        {
            n = 77;
            b = 88;
            plans_[0x9E].push_back({0, status, actual});
            EXPECT_EQ(service_->ReadCapacity(17, n, b, response_), 0);
            EXPECT_EQ(n, status == 0 && (actual == 12 || actual == 32) ? 0x100000001ULL : 77u);
        }
    }
    plans_[0x9E].push_back({Hdi::BLOCKSTORAGE_DDK_IO_ERROR});
    EXPECT_EQ(service_->ReadCapacity(17, n, b, response_), Hdi::BLOCKSTORAGE_DDK_IO_ERROR);
    lastLba_ = UINT64_MAX;
    n = 77;
    EXPECT_EQ(service_->ReadCapacity(17, n, b, response_), 0);
    EXPECT_EQ(n, 77u);
}
HWTEST_F(BlockStorageServiceTest, ReadWriteLengthsAndCommandSelection, TestSize.Level1)
{
    ASSERT_EQ(Open(), 0);
    auto q = Request();
    EXPECT_EQ(service_->Read(17, q, response_), 401);
    uint64_t n = 0;
    uint32_t b = 0;
    ASSERT_EQ(service_->ReadCapacity(17, n, b, response_), 0);
    Backing();
    q.count = 0;
    EXPECT_EQ(service_->Read(17, q, response_), 401);
    q.count = 1;
    q.bufferLength = 511;
    EXPECT_EQ(service_->Write(17, q, response_), 401);
    q.bufferLength = 512;
    Device()->blockSize = UINT32_MAX;
    q.count = 2;
    EXPECT_EQ(service_->Read(17, q, response_), 401);
    Device()->blockSize = 512;
    q.count = 1;
    for (bool read : {true, false})
        for (bool use16 : {true, false})
            for (uint64_t lba : {uint64_t{0}, uint64_t{UINT32_MAX} + 1})
            {
                Device()->use16Byte = use16;
                q.lba = lba;
                EXPECT_EQ(read ? service_->Read(17, q, response_) : service_->Write(17, q, response_), 0);
                EXPECT_EQ(commands_.back().cdb.size(), use16 || lba > UINT32_MAX ? 16u : 10u);
                EXPECT_TRUE(BlockStorageTest::env.maps.empty());
            }
    Device()->use16Byte = false;
    Device()->blockSize = 1;
    q = {0, 65536, 70000, 0, 65536};
    Backing(70000);
    EXPECT_EQ(service_->Read(17, q, response_), 0);
    EXPECT_EQ(commands_.back().cdb[0], 0x88);
}
HWTEST_F(BlockStorageServiceTest, MappedRangeAndOperatingSystemFailures, TestSize.Level1)
{
    Prepare();
    Backing();
    auto q = Request();
    for (int which = 0; which < 5; ++which)
    {
        q = Request();
        if (which == 0)
            q.memMapSize = 0;
        if (which == 1)
            q.offset = 2049;
        if (which == 2)
            q.offset = 2040;
        if (which == 3)
            q.bufferLength = 0;
        if (which == 4)
            q.memMapSize = 4096;
        EXPECT_NE(service_->Read(17, q, response_), 0);
        EXPECT_TRUE(BlockStorageTest::env.maps.empty());
    }
    q = Request();
    BlockStorageTest::env.failStat = true;
    EXPECT_EQ(service_->Read(17, q, response_), Hdi::BLOCKSTORAGE_DDK_IO_ERROR);
    BlockStorageTest::env.failStat = false;
    BlockStorageTest::env.failMap = true;
    EXPECT_EQ(service_->Read(17, q, response_), Hdi::BLOCKSTORAGE_DDK_MEMORY_ERROR);
    BlockStorageTest::env.failMap = false;
    BlockStorageTest::env.failZero = true;
    EXPECT_EQ(service_->Read(17, q, response_), Hdi::BLOCKSTORAGE_DDK_MEMORY_ERROR);
    BlockStorageTest::env.failZero = false;
    plans_[0x28].push_back({Hdi::BLOCKSTORAGE_DDK_TIMEOUT});
    EXPECT_EQ(service_->Read(17, q, response_), Hdi::BLOCKSTORAGE_DDK_TIMEOUT);
    EXPECT_TRUE(BlockStorageTest::env.maps.empty());
}
HWTEST_F(BlockStorageServiceTest, ExplicitControlsAndSecurityDoNotGateOnCapabilities, TestSize.Level1)
{
    ASSERT_EQ(Open(), 0);
    Backing();
    Device()->capabilities = 0;
    Device()->cachedInfo.capabilities = 0;
    EXPECT_EQ(service_->Sync(17, response_), 0);
    EXPECT_EQ(commands_.back().cdb[0], 0x35);
    EXPECT_EQ(commands_.back().cdb.size(), 10u);
    EXPECT_EQ(service_->Discard(17, 0, 0, response_), 401);
    EXPECT_EQ(service_->Discard(17, UINT64_MAX, 7, response_), 0);
    EXPECT_EQ(commands_.back().data.size(), 24u);
    EXPECT_EQ(commands_.back().data[1], 22);
    Hdi::BlockStorageStartStopRequest request{0x81, 0xF3, 0xFF, 7000};
    EXPECT_EQ(service_->StartStopUnit(17, request, response_), 0);
    EXPECT_EQ(commands_.back().cdb[1], 0x81);
    EXPECT_EQ(commands_.back().cdb[4], 0xF3);
    EXPECT_EQ(commands_.back().timeout, 7000u);
    auto count = commands_.size();
    EXPECT_EQ(service_->Eject(17, response_), 0);
    EXPECT_EQ(commands_.size(), count + 1);
    EXPECT_EQ(commands_.back().cdb[4], 2);
    EXPECT_EQ(service_->SendSecurityCommand(17, true, 0, 0, true, 2048, 0, 513, response_), 401);
    for (bool in : {true, false})
        for (bool inc : {true, false})
        {
            EXPECT_EQ(service_->SendSecurityCommand(17, in, 0xEF, 0x1234, inc, 2048, 512, 512, response_), 0);
            EXPECT_EQ(commands_.back().cdb[0], in ? 0xA2 : 0xB5);
            EXPECT_EQ(commands_.back().cdb[9], inc ? 1 : 0);
            EXPECT_EQ(commands_.back().length, 512u);
            EXPECT_TRUE(BlockStorageTest::env.maps.empty());
        }
    plans_[0x35].push_back({0, 2});
    EXPECT_EQ(service_->Sync(17, response_), 0);
    EXPECT_EQ(response_.status, 2);
}
HWTEST_F(BlockStorageServiceTest, ErrorSenseBoundsAndResponseCopy, TestSize.Level1)
{
    Prepare();
    auto device = Device();
    Hdi::ScsiResponse source{};
    for (size_t size : {size_t{0}, size_t{2}, size_t{3}, size_t{13}, size_t{14}})
    {
        source.senseData.assign(size, 0xA5);
        Hdi::BlockStorageDdkService::RecordError(device, 123, source);
        EXPECT_EQ(device->lastError.senseKey, size > 2 ? 5 : 0);
        EXPECT_EQ(device->lastError.asc, size >= 14 ? 0xA5 : 0);
    }
    const std::array<const char *, 16> meanings = {
        "NO SENSE", "RECOVERED ERROR", "NOT READY", "MEDIUM ERROR", "HARDWARE ERROR", "ILLEGAL REQUEST",
        "UNIT ATTENTION", "DATA PROTECT", "BLANK CHECK", "VENDOR SPECIFIC", "COPY ABORTED", "ABORTED COMMAND",
        "EQUAL", "VOLUME OVERFLOW", "MISCOMPARE", "RESERVED"};
    for (uint8_t key = 0; key < meanings.size(); ++key)
    {
        EXPECT_STREQ(Hdi::BlockStorageDdkService::SenseKeyToString(key), meanings[key]);
        EXPECT_STREQ(Hdi::BlockStorageDdkService::SenseKeyToString(key | 0xF0), meanings[key]);
    }
    source.senseData = {1, 2, 3};
    source.sbLenWr = 10;
    source.status = 2;
    source.maskedStatus = 1;
    source.msgStatus = 4;
    source.hostStatus = 0x10;
    source.driverStatus = 8;
    source.resId = 7;
    source.duration = 33;
    source.transferredLength = 4;
    Hdi::CopyDeviceResponse(source, response_);
    EXPECT_EQ(response_.sbLenWr, 3);
    EXPECT_EQ(response_.senseData.size(), 3u);
    EXPECT_EQ(response_.duration, 33u);
    EXPECT_EQ(response_.status, 2);
    EXPECT_EQ(response_.maskedStatus, 1);
    EXPECT_EQ(response_.msgStatus, 4);
    EXPECT_EQ(response_.hostStatus, 0x10);
    EXPECT_EQ(response_.driverStatus, 8);
    EXPECT_EQ(response_.resId, 7);
    EXPECT_EQ(response_.transferredLength, 4u);
}
HWTEST_F(BlockStorageServiceTest, ReplyFdScopesAndDescriptorCleanup, TestSize.Level1)
{
    int fd = BlockStorageTest::NewFd();
    EXPECT_EQ(Hdi::BlockStorageDdkReplyFd::Keep(-1), -1);
    EXPECT_EQ(Hdi::BlockStorageDdkReplyFd::Keep(fd), fd);
    BlockStorageTest::Close(fd);
    {
        Hdi::BlockStorageDdkReplyFd scope;
        fd = BlockStorageTest::NewFd();
        EXPECT_EQ(Hdi::BlockStorageDdkReplyFd::Keep(fd), fd);
        {
            Hdi::BlockStorageDdkReplyFd inner;
        }
        EXPECT_TRUE(BlockStorageTest::env.files.count(fd));
    }
    EXPECT_FALSE(BlockStorageTest::env.files.count(fd));
    ASSERT_EQ(Open(), 0);
    BlockStorageTest::env.failClose = true;
    EXPECT_EQ(service_->Close(17), 0);
    BlockStorageTest::env.failClose = false;
    Hdi::BlockStorageServiceImpl impl;
    service_->ReleaseDeviceFds(impl);
    int negative = -1;
    Hdi::BlockStorageDdkService::CloseMemMapFd(negative);
    std::unique_ptr<Hdi::IBlockStoragePeripheralDdk> instance(Hdi::BlockStorageDdkImplGetInstance());
    ASSERT_NE(instance, nullptr);
    Hdi::MemMapGuard guard(nullptr, 0);
    Hdi::MemMapGuard failed(static_cast<uint8_t*>(MAP_FAILED), 0);
}
}  // namespace
