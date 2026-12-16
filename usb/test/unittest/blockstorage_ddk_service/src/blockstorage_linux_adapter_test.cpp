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

#include "blockstorage_test_support.h"
#include "ddk_sysfs_dev_node.h"
#define SysfsDevNode BlockStorageTest::TestSysfsDevNode
#include "blockstorage_linux_adapter.cpp"
#undef SysfsDevNode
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
class BlockStorageLinuxAdapterTest : public Test
{
protected:
    void SetUp() override
    {
        BlockStorageTest::Reset();
    }
    Hdi::LinuxBlockStorageOsAdapter adapter_;
    std::array<uint8_t, 512> bytes_{};
    std::array<uint8_t, 16> cdb_{};
    Hdi::ScsiResponse response_{};
    int Send()
    {
        return adapter_.SendScsiCommand(10, cdb_.data(), 10, SG_DXFER_FROM_DEV, bytes_.data(), 512, 2000, response_);
    }
};
HWTEST_F(BlockStorageLinuxAdapterTest, OpenAndCloseResources, TestSize.Level1)
{
    int fd = -1;
    Hdi::AdapterDeviceInfo info{};
    BlockStorageTest::env.findResult = -1;
    EXPECT_EQ(adapter_.OpenDevice(2, 3, 0, fd, &info), Hdi::BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(fd, -1);
    BlockStorageTest::env.findResult = 0;
    BlockStorageTest::env.failOpen = true;
    EXPECT_EQ(adapter_.OpenDevice(2, 3, 0, fd, nullptr), Hdi::BLOCKSTORAGE_DDK_IO_ERROR);
    BlockStorageTest::env.failOpen = false;
    EXPECT_EQ(adapter_.OpenDevice(2, 3, 0, fd, &info), 0);
    EXPECT_GE(fd, 0);
    adapter_.CloseDevice(-1);
    adapter_.CloseDevice(fd);
    EXPECT_TRUE(BlockStorageTest::env.files.empty());
    fd = BlockStorageTest::NewFd();
    BlockStorageTest::env.failClose = true;
    adapter_.CloseDevice(fd);
    EXPECT_TRUE(BlockStorageTest::env.files.empty());
}
HWTEST_F(BlockStorageLinuxAdapterTest, ExactCdbEncoding, TestSize.Level1)
{
    adapter_.BuildCdb6(cdb_.data(), static_cast<Hdi::ScsiOpcode>(0x08), 0x123456, 7, 3);
    EXPECT_EQ(cdb_[0], 0x08);
    EXPECT_EQ(cdb_[1], 0x72);
    EXPECT_EQ(cdb_[2], 0x34);
    EXPECT_EQ(cdb_[3], 0x56);
    EXPECT_EQ(cdb_[4], 7);
    adapter_.BuildCdb10(cdb_.data(), Hdi::ScsiOpcode::WRITE_10, 0x12345678, 0x9ABC);
    EXPECT_EQ(std::vector<uint8_t>(cdb_.begin(), cdb_.begin() + 10),
              (std::vector<uint8_t>{0x2A, 0, 0x12, 0x34, 0x56, 0x78, 0, 0x9A, 0xBC, 0}));
    adapter_.BuildCdb16(cdb_.data(), Hdi::ScsiOpcode::READ_16, 0x1122334455667788ULL, 0x99AABBCC);
    EXPECT_EQ(
        std::vector<uint8_t>(cdb_.begin(), cdb_.end()),
        (std::vector<uint8_t>{0x88, 0, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 0xCC, 0, 0}));
    for (bool inc : {false, true})
    {
        adapter_.BuildCdb12(cdb_.data(), Hdi::ScsiOpcode::SECURITY_PROTOCOL_OUT, 0xEF, 0x1234, inc, 0x55667788);
        EXPECT_EQ(std::vector<uint8_t>(cdb_.begin(), cdb_.begin() + 12),
                  (std::vector<uint8_t>{0xB5, 0xEF, 0x12, 0x34, static_cast<uint8_t>(inc ? 0x80 : 0), 0, 0x55, 0x66,
                                        0x77, 0x88, 0, 0}));
    }
    std::array<uint8_t, 24> unmap{};
    EXPECT_EQ(adapter_.BuildUnmapParameters(unmap.data(), 0x1122334455667788ULL, 0x99AABBCC), 24u);
    EXPECT_EQ(unmap[1], 22);
    EXPECT_EQ(unmap[3], 16);
    EXPECT_EQ(unmap[8], 0x11);
    EXPECT_EQ(unmap[15], 0x88);
    EXPECT_EQ(unmap[16], 0x99);
    EXPECT_EQ(unmap[19], 0xCC);
}
HWTEST_F(BlockStorageLinuxAdapterTest, PointerAndLengthLegality, TestSize.Level1)
{
    EXPECT_EQ(adapter_.SendScsiCommand(1, nullptr, 10, SG_DXFER_NONE, nullptr, 0, 1, response_),
              Hdi::BLOCKSTORAGE_DDK_INVALID_PARAMETER);
    EXPECT_EQ(adapter_.SendScsiCommand(1, cdb_.data(), 0, SG_DXFER_NONE, nullptr, 0, 1, response_),
              Hdi::BLOCKSTORAGE_DDK_INVALID_PARAMETER);
    EXPECT_EQ(adapter_.SendScsiCommand(1, cdb_.data(), 6, SG_DXFER_FROM_DEV, nullptr, 1, 1, response_),
              Hdi::BLOCKSTORAGE_DDK_INVALID_PARAMETER);
    EXPECT_EQ(adapter_.SendScsiCommand(1, cdb_.data(), 6, SG_DXFER_NONE, nullptr, 0, 1, response_), 0);
}
HWTEST_F(BlockStorageLinuxAdapterTest, IoctlTransportErrors, TestSize.Level1)
{
    for (int failure : {ETIME, ETIMEDOUT, EIO})
    {
        BlockStorageTest::env.ioctlAction = [failure](sg_io_hdr&)
        {
            errno = failure;
            return -1;
        };
        EXPECT_EQ(Send(), failure == EIO ? Hdi::BLOCKSTORAGE_DDK_IO_ERROR : Hdi::BLOCKSTORAGE_DDK_TIMEOUT);
    }
}
HWTEST_F(BlockStorageLinuxAdapterTest, HostAndDriverCompletionClassification, TestSize.Level1)
{
    for (uint16_t host : {0, 3, 0x0A, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x14})
    {
        for (uint16_t driver : {0, 3, 6, 8, 1})
        {
            BlockStorageTest::env.ioctlAction = [host, driver](sg_io_hdr& r)
            {
                r.host_status = host;
                r.driver_status = driver;
                r.status = 2;
                r.masked_status = 1;
                r.msg_status = 4;
                r.duration = 123;
                r.resid = 384;
                r.sb_len_wr = 18;
                std::memset(r.sbp, 0xA5, 18);
                return 0;
            };
            const int expected = host == 3 || driver == 6 ? Hdi::BLOCKSTORAGE_DDK_TIMEOUT
                                 : ((host != 0 && host != 0x0A && !(host >= 0x10 && host <= 0x13)) ||
                                    (driver != 0 && driver != 3 && driver != 8))
                                     ? Hdi::BLOCKSTORAGE_DDK_IO_ERROR
                                     : 0;
            EXPECT_EQ(Send(), expected) << host << ":" << driver;
            if (expected == 0)
            {
                EXPECT_EQ(response_.status, 2);
                EXPECT_EQ(response_.transferredLength, 128u);
                EXPECT_EQ(response_.senseData.size(), 18u);
                EXPECT_EQ(response_.duration, 123u);
            }
        }
    }
}
HWTEST_F(BlockStorageLinuxAdapterTest, ResidueAndSenseBounds, TestSize.Level1)
{
    for (int residue : {-1, 0, 128, 512, 513})
    {
        for (uint8_t length : {uint8_t{0}, uint8_t{18}, uint8_t{252}, uint8_t{255}})
        {
            BlockStorageTest::env.ioctlAction = [residue, length](sg_io_hdr& r)
            {
                r.resid = residue;
                r.sb_len_wr = length;
                r.status = 8;
                return 0;
            };
            EXPECT_EQ(Send(), 0);
            EXPECT_EQ(response_.status, 8);
            EXPECT_EQ(response_.sbLenWr, std::min<uint8_t>(length, 252));
            EXPECT_EQ(response_.transferredLength,
                      residue >= 0 && residue <= 512 ? 512u - static_cast<uint32_t>(residue) : 0u);
        }
    }
}
}  // namespace
