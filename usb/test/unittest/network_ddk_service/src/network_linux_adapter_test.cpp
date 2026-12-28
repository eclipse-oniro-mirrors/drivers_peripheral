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

#include "network_adapter_test_support.h"
#define private public
#include "network_linux_adapter.h"
#undef private
// 直接编译完整生产翻译单元，系统调用替换只用于主机和硬件边界。
#define ioctl NetworkAdapterTest::Ioctl
#define open NetworkAdapterTest::Open
#define close NetworkAdapterTest::Close
#define eventfd NetworkAdapterTest::Eventfd
#define read NetworkRead
#define write NetworkAdapterTest::Write
#define poll NetworkAdapterTest::Poll
#define socket NetworkAdapterTest::Socket
#define bind NetworkAdapterTest::Bind
#define recv NetworkAdapterTest::Recv
#define select NetworkAdapterTest::Select
#define usleep NetworkAdapterTest::Sleep
#define filesystem conditional_t<true, ::NetworkAdapterTest::TestFilesystem, void>
#define ifstream conditional_t<true, ::NetworkAdapterTest::TestIfstream, void>
#include "network_linux_adapter.cpp"
#include "network_linux_descriptor.cpp"
#include "network_linux_parser.cpp"
#include "network_linux_usb.cpp"
#include "network_linux_notification.cpp"
#include "network_linux_rndis.cpp"
#include "network_linux_protocol.cpp"
#undef filesystem
#undef ifstream
#undef ioctl
#undef open
#undef close
#undef eventfd
#undef read
#undef write
#undef poll
#undef socket
#undef bind
#undef recv
#undef select
#undef usleep
using namespace testing;
using namespace testing::ext;
using namespace OHOS::HDI::Usb::NetworkDdk::V1_0;
using namespace NetworkAdapterTest;
namespace {
class NetworkLinuxAdapterTest : public Test {
  public:
    void SetUp() override {
        env = {};
        // 为当前用例创建独占临时目录，清理前核对创建记录和完整归属路径。
        const char *tempOverride = std::getenv("NETWORK_ADAPTER_TEST_TMPDIR");
        const auto temp = tempOverride ? std::filesystem::path(tempOverride) : std::filesystem::temp_directory_path();
        fixtureTemp_ = std::filesystem::canonical(temp);
        for (unsigned attempt = 0; attempt < 100; ++attempt) {
            auto token = std::chrono::high_resolution_clock::now().time_since_epoch().count();
            fixturePath_ = temp / ("network-adapter-ut-" + std::to_string(token) + "-" + std::to_string(attempt));
            if (std::filesystem::create_directory(fixturePath_)) {
                ownsFixture_ = true;
                break;
            }
        }
        ASSERT_TRUE(ownsFixture_);
        fixturePath_ = std::filesystem::canonical(fixturePath_);
        ASSERT_EQ(fixturePath_.parent_path(), std::filesystem::canonical(temp));
        root = fixturePath_.string();
        std::filesystem::create_directories(fixturePath_ / "sys/bus/usb/devices");
    }
    void TearDown() override {
        if (!ownsFixture_)
            return;
        ASSERT_EQ(std::filesystem::canonical(root), fixturePath_);
        ASSERT_EQ(fixturePath_.parent_path(), fixtureTemp_);
        ASSERT_EQ(fixturePath_.filename().string().rfind("network-adapter-ut-", 0), 0u);
        std::filesystem::remove_all(fixturePath_);
        ownsFixture_ = false;
    }
    std::filesystem::path fixturePath_;
    std::filesystem::path fixtureTemp_;
    bool ownsFixture_ = false;
    std::shared_ptr<LinuxNetworkOsAdapter::DeviceCtx> Add(LinuxNetworkOsAdapter &a, uint32_t protocol = 0) {
        auto c = std::make_shared<LinuxNetworkOsAdapter::DeviceCtx>();
        c->protocol = protocol;
        c->usbFd = 20;
        c->busNum = 1;
        c->devAddr = 2;
        c->ecm.maxFrameSize = 1514;
        c->ecm.inMaxPacket = 64;
        c->ecm.outMaxPacket = 64;
        c->ecm.multicastCapacity = 4;
        c->etherMcFilterCount = 4;
        c->ecm.dataAlt = 1;
        c->maxSegmentSize = 1514;
        a.devices_[1] = c;
        return c;
    }

    std::vector<uint8_t> Config(bool ncm = false, bool notify = false) {
        std::vector<uint8_t> v = {9,    2,
                                  0,    0,
                                  2,    1,
                                  0,    0x80,
                                  50,   9,
                                  4,    0,
                                  0,    static_cast<uint8_t>(notify),
                                  2,    static_cast<uint8_t>(ncm ? 13 : 6),
                                  0,    0,
                                  5,    0x24,
                                  6,    0,
                                  1,    13,
                                  0x24, 15,
                                  1,    1,
                                  0,    0,
                                  0,    0xea,
                                  5,    4,
                                  0,    0};
        if (ncm)
            v.insert(v.end(), {6, 0x24, 0x1a, 0, 1, 0x1b});
        if (notify)
            v.insert(v.end(), {7, 5, 0x83, 3, 16, 0, 8});
        v.insert(v.end(), {9, 4, 1, 0, 0,    10, 0,  0, 0, 9, 4, 1, 1, 2,  10, 0,
                           0, 0, 7, 5, 0x81, 2,  64, 0, 0, 7, 5, 2, 2, 64, 0,  0});
        v[2] = v.size();
        v[3] = v.size() >> 8;
        return v;
    }
    std::vector<uint8_t> Ntb(uint32_t size = 16384) {
        std::vector<uint8_t> r(28);
        r[0] = 28;
        r[2] = 3;
        for (int offset : {4, 16})
            for (int i = 0; i < 4; i++)
                r[offset + i] = size >> (8 * i);
        r[8] = r[12] = r[20] = r[24] = 4;
        r[26] = 4;
        return r;
    }
    void DeviceFiles(bool ncm = false, bool notify = false) {
        std::string d = "/sys/bus/usb/devices/1-1";
        Put(d + "/devnum", "2\n");
        Put(d + "/idVendor", "1234");
        Put(d + "/idProduct", "5678");
        Put(d + "/bConfigurationValue", "1");
        Put(d + "/speed", "480");
        Put(d + "/1-1:1.0/bInterfaceNumber", "00");
        Put(d + "/1-1:1.0/bInterfaceClass", "02");
        Put(d + "/1-1:1.0/bInterfaceSubClass", ncm ? "0d" : "06");
        Put(d + "/1-1:1.0/bInterfaceProtocol", "00");
        Put(d + "/1-1:1.1/bInterfaceNumber", "01");
        Put(d + "/1-1:1.1/bInterfaceClass", "0a");
        Put(d + "/1-1:1.1/bInterfaceSubClass", "00");
        Put(d + "/1-1:1.1/bInterfaceProtocol", "00");
        auto b = Config(ncm, notify);
        std::vector<uint8_t> bytes(18);
        bytes[0] = 18;
        bytes[1] = 1;
        bytes[17] = 1;
        bytes.insert(bytes.end(), b.begin(), b.end());
        PutBytes(d + "/descriptors", bytes);
    }
    int StandardIoctl(unsigned long req, void *p) {
        if (req == USBDEVFS_CONTROL) {
            auto &c = *static_cast<UsbControlRequestData *>(p);
            if (c.requestCmd == 6) {
                if (c.value == 0x300) {
                    uint8_t v[] = {4, 3, 9, 4};
                    std::copy(v, v + 4, c.data);
                    return 4;
                }
                std::memset(c.data, 0, 26);
                c.data[0] = 26;
                c.data[1] = 3;
                const char *mac = "02aB12345678";
                for (int i = 0; i < 12; i++)
                    c.data[2 + i * 2] = mac[i];
                return 26;
            }
            if (c.requestCmd == 0x80) {
                auto r = Ntb();
                std::copy(r.begin(), r.end(), c.data);
            }
            if (c.requestCmd == 0x87) {
                c.data[0] = 0xea;
                c.data[1] = 5;
            }
            if (c.requestCmd == 0x81) {
                for (int i = 0; i < 6; i++)
                    c.data[i] = i + 2;
            }
            return c.length;
        }
        if (req == USBDEVFS_BULK)
            return static_cast<UsbAdapterBulkTransfer *>(p)->len;
        return 0;
    }
};
HWTEST_F(NetworkLinuxAdapterTest, MissingDeviceAndDefaults, TestSize.Level1) {
    LinuxNetworkOsAdapter a;
    int n = 0;
    uint32_t u = 0;
    bool up = false;
    uint8_t b[64] = {};
    AdapterMacResult result;
    AdapterLinkStateInfo info;
    bool format = false;
    uint16_t alignment = 0;
    EXPECT_EQ(a.StartDevice(9, 0), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.StopDevice(9), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.ControlTransfer(9, 0, 0, 0, 0, b, 6, n, 10), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.BulkWrite(9, b, 14, n, 0), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.BulkRead(9, b, 64, n, 0), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.GetMacAddr(9, b), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.SetMacAddr(9, b), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.ReconfigureMacAddr(9, b, result), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.GetMtu(9, u), 0);
    EXPECT_EQ(u, 1500u);
    EXPECT_EQ(a.GetMaxRxBufferSize(9, u), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.QueryCapabilities(9, 0, u), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.QueryNcmParams(9, format, u, u, alignment), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.SetPacketFilter(9, 0), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.SetMulticastFilter(9, b, 1), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.GetLinkState(9, up), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.GetEcmLinkState(9, info), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.SetEcmLinkCallback(9, nullptr, nullptr), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.SetTxTerminationMode(9, 0), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.RegisterLinkMonitor(9, nullptr, nullptr), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.InitCdcEcm(9), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.InitCdcNcm(9), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.ConfigureNcmMode(9, result), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.CloseDevice(9), 0);
}
} // namespace

// 描述符变异逐项验证长度、关联关系、类型和端点约束，保留合法布局结果断言。
HWTEST_F(NetworkLinuxAdapterTest, ConfigurationDescriptorBoundaries, TestSize.Level1) {
    EcmLayout layout;
    EXPECT_EQ(ParseEcmConfiguration(nullptr, 0, 1, false, layout), EcmParseResult::INVALID);
    for (bool ncm : {false, true})
        for (bool notify : {false, true}) {
            auto base = Config(ncm, notify);
            uint8_t sub = ncm ? 13 : 6;
            auto expected = ncm && !notify ? EcmParseResult::INVALID : EcmParseResult::VALID;
            EXPECT_EQ(ParseEcmConfiguration(base.data(), base.size(), 1, true, layout, sub), expected);
            if (expected == EcmParseResult::VALID) {
                EXPECT_EQ(layout.epIn, 0x81);
                EXPECT_EQ(layout.epOut, 2);
                EXPECT_EQ(layout.dataAlt, 1);
            }
            EXPECT_EQ(ParseEcmConfiguration(base.data(), base.size(), 2, false, layout, sub), EcmParseResult::NOT_ECM);
            for (size_t len = 0; len < base.size(); len++)
                EXPECT_NE(ParseEcmConfiguration(base.data(), len, 1, false, layout, sub), EcmParseResult::VALID);
            for (size_t i = 0; i < base.size(); i++)
                for (uint8_t value : {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 13, 15, 16, 17, 26, 0x80, 0x81, 0xff}) {
                    auto bytes = base;
                    bytes[i] = value;
                    auto result = ParseEcmConfiguration(bytes.data(), bytes.size(), 1, false, layout, sub);
                    if (result == EcmParseResult::VALID) {
                        EXPECT_NE(layout.epIn, 0);
                        EXPECT_NE(layout.epOut, 0);
                        EXPECT_GT(layout.maxFrameSize, 14);
                    }
                }
        }
    auto b = Config();
    std::vector<uint8_t> device(18);
    device[0] = 18;
    device[1] = 1;
    device.insert(device.end(), b.begin(), b.end());
    EXPECT_EQ(ParseEcmConfiguration(device.data(), device.size(), 1, false, layout), EcmParseResult::VALID);
    auto b2 = b;
    b2[5] = 2;
    device.insert(device.begin() + 18, b2.begin(), b2.end());
    EXPECT_EQ(ParseEcmConfiguration(device.data(), device.size(), 1, false, layout), EcmParseResult::VALID);
    auto dup = Config();
    dup.insert(dup.end(), {9, 4, 3, 0, 0, 2, 6, 0, 0});
    dup[2] = dup.size();
    EXPECT_EQ(ParseEcmConfiguration(dup.data(), dup.size(), 1, false, layout), EcmParseResult::INVALID);
}
HWTEST_F(NetworkLinuxAdapterTest, NcmParameterBoundaries, TestSize.Level1) {
    auto b = Ntb();
    NcmParameters p;
    EXPECT_TRUE(ParseNcmParameters(b.data(), 28, 1514, 64, p));
    EXPECT_EQ(p.rxMaxSize, 16384u);
    EXPECT_EQ(p.maxDatagrams, 4u);
    EXPECT_FALSE(ParseNcmParameters(nullptr, 28, 1514, 64, p));
    EXPECT_FALSE(ParseNcmParameters(b.data(), 27, 1514, 64, p));
    EXPECT_FALSE(ParseNcmParameters(b.data(), 28, 14, 64, p));
    EXPECT_FALSE(ParseNcmParameters(b.data(), 28, 1514, 0, p));
    for (size_t offset = 0; offset < 28; offset++)
        for (uint8_t v : {0, 1, 2, 3, 4, 5, 16, 40, 64, 0xff}) {
            auto x = b;
            x[offset] = v;
            bool ok = ParseNcmParameters(x.data(), 28, 1514, 64, p);
            if (ok) {
                EXPECT_GE(p.rxMaxSize, 1514u);
                EXPECT_GE(p.txMaxSize, 1514u);
                EXPECT_LE(p.maxDatagrams, 40);
            }
        }
    for (uint32_t size : {512u, 1536u, 1600u, 2048u, 16384u, 65535u, 65536u, 131072u}) {
        auto x = Ntb(size);
        for (uint32_t frame : {15u, 60u, 1514u, 1500u, 1600u, 65535u})
            for (uint16_t packet : {1, 4, 64, 512}) {
                const uint32_t receiveMinimum = frame + 30;
                uint32_t transmitMinimum = frame + 42;
                if (transmitMinimum % packet == 0 && transmitMinimum < size)
                    ++transmitMinimum;
                const bool fits = receiveMinimum <= std::min(size, 65535u) && transmitMinimum <= std::min(size, 65535u);
                ASSERT_EQ(ParseNcmParameters(x.data(), 28, frame, packet, p), fits)
                    << size << ":" << frame << ":" << packet;
                if (fits) {
                    EXPECT_EQ(p.rxMaxSize, std::max(receiveMinimum, std::min(size, 16384u)));
                    EXPECT_EQ(p.txMaxSize, std::max(transmitMinimum, std::min(size, 16384u)));
                    EXPECT_EQ(p.outPacket, packet);
                    EXPECT_EQ(p.maxDatagrams, 4);
                }
            }
    }
}
HWTEST_F(NetworkLinuxAdapterTest, MacStringAndNotificationParsing, TestSize.Level1) {
    uint8_t mac[6] = {};
    std::vector<uint8_t> b(26);
    b[0] = 26;
    b[1] = 3;
    std::string s = "02aBcDEF0198";
    for (int i = 0; i < 12; i++)
        b[2 + i * 2] = s[i];
    EXPECT_TRUE(DecodeEcmMacString(b.data(), 26, mac));
    EXPECT_EQ(mac[1], 0xab);
    EXPECT_FALSE(DecodeEcmMacString(nullptr, 26, mac));
    EXPECT_FALSE(DecodeEcmMacString(b.data(), 26, nullptr));
    for (size_t i = 0; i < b.size(); i++)
        for (uint8_t v : {0, 1, 2, 25, 26, 27, 47, 48, 57, 58, 65, 70, 71, 97, 102, 103, 255}) {
            auto x = b;
            x[i] = v;
            bool accepted =
                i == 0 ? v == 26
                       : (i == 1 ? v == 3 : ((i % 2) ? v == 0 : std::isxdigit(static_cast<unsigned char>(v)) != 0));
            std::fill_n(mac, 6, 0x7e);
            ASSERT_EQ(DecodeEcmMacString(x.data(), x.size(), mac), accepted) << i << ":" << static_cast<int>(v);
            if (accepted) {
                std::string expected = s;
                if (i >= 2 && i % 2 == 0)
                    expected[(i - 2) / 2] = static_cast<char>(v);
                for (size_t byte = 0; byte < 6; ++byte)
                    EXPECT_EQ(mac[byte], std::stoul(expected.substr(byte * 2, 2), nullptr, 16));
            } else
                for (auto byte : mac)
                    EXPECT_EQ(byte, 0x7e);
        }
    EcmNotificationParser parser;
    uint8_t up[] = {0xa1, 0, 1, 0, 0, 0, 0, 0};
    uint8_t down[] = {0xa1, 0, 0, 0, 0, 0, 0, 0};
    EXPECT_EQ(parser.Consume(nullptr, 8), -1);
    EXPECT_EQ(parser.Consume(up, 7), -1);
    EXPECT_EQ(parser.Consume(up, 8), 1);
    EXPECT_EQ(parser.Consume(down, 8), 0);
    uint8_t speed[] = {0xa1, 0x2a, 0, 0, 0, 0, 8, 0, 0, 0};
    EXPECT_EQ(parser.Consume(speed, 10), -1);
    EXPECT_EQ(parser.Consume(up, 4), -1);
    parser.Reset();
    for (size_t i = 0; i < 8; i++)
        for (uint8_t v : {0, 1, 8, 0xa1, 0x2a, 0xff}) {
            auto x = std::vector<uint8_t>(up, up + 8);
            x[i] = v;
            parser.Reset();
            const bool accepted = x[0] == 0xa1 && x[1] == 0 && x[6] == 0 && x[7] == 0;
            const int expected = accepted ? ((x[2] || x[3]) ? 1 : 0) : -1;
            EXPECT_EQ(parser.Consume(x.data(), x.size()), expected) << i << ":" << static_cast<int>(v);
        }
    std::vector<uint8_t> mixed(speed, speed + 8);
    mixed.resize(16);
    mixed.insert(mixed.end(), up, up + 8);
    parser.Reset();
    EXPECT_EQ(parser.Consume(mixed.data(), mixed.size()), 1);
}
HWTEST_F(NetworkLinuxAdapterTest, ControlAndBulkTransfers, TestSize.Level1) {
    LinuxNetworkOsAdapter a;
    auto c = Add(a);
    uint8_t data[1600] = {};
    int n = 0, native = 0;
    EXPECT_EQ(a.BulkRead(1, data, 64, n, 20), NETWORK_DDK_DEVICE_CLOSED);
    EXPECT_EQ(a.BulkWrite(1, data, 14, n, 20), NETWORK_DDK_DEVICE_CLOSED);
    EXPECT_EQ(a.BulkWrite(1, nullptr, 14, n, 20), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(a.BulkWrite(1, data, 0, n, 20), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(a.BulkRead(1, nullptr, 64, n, 20), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(a.BulkRead(1, data, 0, n, 20), NETWORK_DDK_INVALID_PARAMETER);
    c->started = true;
    env.ioctl = [&](auto r, auto p) { return StandardIoctl(r, p); };
    EXPECT_EQ(a.ControlTransfer(1, 0x21, 0, 0, 0, data, 6, n, 20, &native), 0);
    EXPECT_EQ(n, 6);
    EXPECT_EQ(a.BulkWrite(1, data, 13, n, 20), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(a.BulkWrite(1, data, 1515, n, 20), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(a.BulkWrite(1, data, 64, n, 20, &native), 0);
    EXPECT_EQ(n, 64);
    c->txTerminationMode = 1;
    EXPECT_EQ(a.BulkWrite(1, data, 64, n, 0), 0);
    EXPECT_EQ(n, 64);
    EXPECT_EQ(a.BulkWrite(1, data, 64, n, 1000), 0);
    EXPECT_EQ(a.BulkWrite(1, data, 60, n, 20), 0);
    EXPECT_EQ(a.BulkRead(1, data, 64, n, 20), 0);
    EXPECT_EQ(n, 64);
    for (int error : {ETIMEDOUT, ENODEV, ESHUTDOWN, EPIPE, EIO}) {
        env.ioctl = [&](auto, auto) {
            errno = error;
            return -1;
        };
        EXPECT_EQ(a.ControlTransfer(1, 0, 0, 0, 0, data, 6, n, 20, &native), MapUsbFailure(error));
        EXPECT_EQ(native, error);
        EXPECT_EQ(a.BulkWrite(1, data, 60, n, 20, &native), MapUsbFailure(error));
        EXPECT_EQ(native, error);
        EXPECT_EQ(a.BulkRead(1, data, 64, n, 20), MapUsbFailure(error));
    }
    env.ioctl = [](auto, auto) { return 1; };
    EXPECT_EQ(a.BulkWrite(1, data, 60, n, 20), NETWORK_DDK_IO_ERROR);
    int calls = 0;
    env.ioctl = [&](auto, void *p) {
        auto b = static_cast<UsbAdapterBulkTransfer *>(p);
        return ++calls == 1 ? static_cast<int>(b->len) : 1;
    };
    EXPECT_EQ(a.BulkWrite(1, data, 64, n, 20), NETWORK_DDK_IO_ERROR);
    calls = 0;
    env.ioctl = [&](auto, void *p) {
        auto b = static_cast<UsbAdapterBulkTransfer *>(p);
        if (++calls == 1)
            return static_cast<int>(b->len);
        errno = ETIMEDOUT;
        return -1;
    };
    EXPECT_EQ(a.BulkWrite(1, data, 64, n, 20, &native), NETWORK_DDK_TIMEOUT);
    env.ioctl = [&](auto, void *p) {
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
        return static_cast<int>(static_cast<UsbAdapterBulkTransfer *>(p)->len);
    };
    EXPECT_EQ(a.BulkWrite(1, data, 64, n, 1), NETWORK_DDK_TIMEOUT);
    c->protocol = 1;
    c->txTerminationMode = 0;
    env.ioctl = [&](auto r, auto p) { return StandardIoctl(r, p); };
    EXPECT_EQ(a.BulkWrite(1, data, 64, n, 10), 0);
    c->usbFd = -1;
    EXPECT_EQ(a.BulkRead(1, data, 64, n, 20), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.BulkWrite(1, data, 14, n, 20), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.ControlTransfer(1, 0, 0, 0, 0, data, 6, n, 20), NETWORK_DDK_DEVICE_NOT_FOUND);
}
HWTEST_F(NetworkLinuxAdapterTest, EcmAndNcmStateCapabilitiesAndFilters, TestSize.Level1) {
    LinuxNetworkOsAdapter a;
    auto c = Add(a);
    uint8_t mac[6] = {2, 1, 2, 3, 4, 5};
    uint32_t value = 0;
    int native = 0;
    bool up = true;
    AdapterLinkStateInfo info;
    bool f = false;
    uint16_t align = 0;
    env.ioctl = [&](auto r, auto p) { return StandardIoctl(r, p); };
    EXPECT_EQ(a.SetTxTerminationMode(1, 2), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(a.SetTxTerminationMode(1, 1), 0);
    EXPECT_EQ(a.StartDevice(1, 0), 0);
    EXPECT_TRUE(c->started);
    EXPECT_EQ(a.StartDevice(1, 0), 0);
    EXPECT_EQ(a.SetTxTerminationMode(1, 0), NETWORK_DDK_DEVICE_BUSY);
    EXPECT_EQ(a.StopDevice(1), 0);
    EXPECT_FALSE(c->started);
    EXPECT_EQ(a.InitCdcEcm(1), 0);
    EXPECT_EQ(a.GetMacAddr(1, mac), 0);
    EXPECT_EQ(a.GetMacAddr(1, nullptr), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.SetMacAddr(1, mac), NETWORK_DDK_NOT_SUPPORTED);
    EXPECT_EQ(a.GetMtu(1, value), 0);
    EXPECT_EQ(value, 1500u);
    EXPECT_EQ(a.GetMaxRxBufferSize(1, value), 0);
    EXPECT_EQ(value, 1536u);
    EXPECT_EQ(a.QueryCapabilities(1, 0, value), 0);
    EXPECT_EQ(value, 14u);
    c->ecm.multicastCapacity = 0;
    EXPECT_EQ(a.QueryCapabilities(1, 0, value), 0);
    EXPECT_EQ(value, 12u);
    EXPECT_EQ(a.GetEcmLinkState(1, info), NETWORK_DDK_NOT_SUPPORTED);
    EXPECT_EQ(a.SetEcmLinkCallback(1, nullptr, nullptr), NETWORK_DDK_NOT_SUPPORTED);
    EXPECT_EQ(a.GetLinkState(1, up), NETWORK_DDK_NOT_SUPPORTED);
    EXPECT_EQ(a.SetPacketFilter(1, 15, &native), 0);
    env.ioctl = [](auto, auto) {
        errno = EPIPE;
        return -1;
    };
    EXPECT_EQ(a.SetPacketFilter(1, 15), NETWORK_DDK_IO_ERROR);
    EXPECT_EQ(a.SetMulticastFilter(1, nullptr, 1), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(a.SetMulticastFilter(1, mac, 1), NETWORK_DDK_INVALID_PARAMETER);
    c->ecm.multicastCapacity = 4;
    c->etherMcFilterCount = 0;
    EXPECT_EQ(a.SetMulticastFilter(1, mac, 1), NETWORK_DDK_NOT_SUPPORTED);
    c->etherMcFilterCount = 4;
    env.ioctl = [&](auto r, auto p) { return StandardIoctl(r, p); };
    EXPECT_EQ(a.SetMulticastFilter(1, mac, 1, &native), 0);
    EXPECT_EQ(a.SetMulticastFilter(1, nullptr, 0), 0);
    c->protocol = 1;
    c->ncm.rxMaxSize = 8192;
    EXPECT_EQ(a.GetMaxRxBufferSize(1, value), 0);
    EXPECT_EQ(value, 8192u);
    for (uint8_t caps : {0, 1, 2, 3}) {
        c->ncmNetworkCapabilities = caps;
        EXPECT_EQ(a.QueryCapabilities(1, 1, value), 0);
        EXPECT_EQ(value, 10u + ((caps & 1) ? 4u : 0u) + ((caps & 2) ? 1u : 0u));
    }
    c->ncmNetworkCapabilities = 0;
    EXPECT_EQ(a.SetPacketFilter(1, 1), NETWORK_DDK_NOT_SUPPORTED);
    c->ncmNetworkCapabilities = 1;
    EXPECT_EQ(a.SetPacketFilter(1, 1), 0);
    EXPECT_EQ(a.QueryNcmParams(1, f, value, value, align), 0);
    c->protocol = 0;
    c->usbFd = -1;
    EXPECT_EQ(a.QueryCapabilities(1, 0, value), NETWORK_DDK_DEVICE_NOT_FOUND);
}

// 打开真实描述符文件，覆盖接口占用、MAC 准备、失败回收与关闭。
HWTEST_F(NetworkLinuxAdapterTest, OpenEcmDeviceAndFailureCleanup, TestSize.Level1) {
    DeviceFiles();
    LinuxNetworkOsAdapter a;
    AdapterNetDeviceInfo info{};
    int fd = -1;
    env.ioctl = [&](auto r, auto p) { return StandardIoctl(r, p); };
    ASSERT_EQ(a.OpenDevice(1, 2, fd, &info), 0);
    EXPECT_GT(fd, 0);
    EXPECT_EQ(info.protocol, 0u);
    EXPECT_EQ(info.vid, 0x1234);
    EXPECT_EQ(info.pid, 0x5678);
    EXPECT_EQ(info.mac[0], 2);
    EXPECT_EQ(info.mac[1], 0xab);
    EXPECT_TRUE(a.GetCtx(fd)->dataIfClaimed);
    EXPECT_EQ(a.CloseDevice(fd), 0);
    EXPECT_EQ(env.closed, 1);
    EXPECT_FALSE(a.GetCtx(fd));
    EXPECT_EQ(a.OpenDevice(2, 2, fd, &info), NETWORK_DDK_DEVICE_NOT_FOUND);
    env.openResult = -1;
    EXPECT_EQ(a.OpenDevice(1, 2, fd, &info), NETWORK_DDK_IO_ERROR);
    env.openResult = 20;
    for (int fail = 1; fail <= 5; fail++) {
        int calls = 0;
        env.ioctl = [&](auto r, auto p) {
            if (++calls == fail) {
                errno = EINVAL;
                return -1;
            }
            return StandardIoctl(r, p);
        };
        EXPECT_NE(a.OpenDevice(1, 2, fd, &info), 0);
        EXPECT_TRUE(a.devices_.empty());
    }
    for (int count : {0, 1, 2, 3, 5}) {
        env.ioctl = [&](auto r, auto p) {
            if (r == USBDEVFS_CONTROL)
                return count;
            return 0;
        };
        EXPECT_EQ(a.OpenDevice(1, 2, fd, &info), NETWORK_DDK_PROTOCOL_ERROR);
    }
    for (int field : {0, 1, 2}) {
        env.ioctl = [&](auto r, auto p) {
            int ret = StandardIoctl(r, p);
            if (r == USBDEVFS_CONTROL) {
                auto c = static_cast<UsbControlRequestData *>(p);
                if (c->value == 0x300)
                    c->data[field] = field == 0 ? 255 : 0;
            }
            return ret;
        };
        if (field < 2)
            EXPECT_EQ(a.OpenDevice(1, 2, fd, &info), NETWORK_DDK_PROTOCOL_ERROR);
        else {
            EXPECT_EQ(a.OpenDevice(1, 2, fd, &info), 0);
            a.CloseDevice(fd);
        }
    }
    env.ioctl = [&](auto r, auto p) {
        int ret = StandardIoctl(r, p);
        if (r == USBDEVFS_CONTROL) {
            auto c = static_cast<UsbControlRequestData *>(p);
            if (c->value != 0x300)
                c->data[0] = 0;
        }
        return ret;
    };
    EXPECT_EQ(a.OpenDevice(1, 2, fd, &info), NETWORK_DDK_PROTOCOL_ERROR);
    env.ioctl = [&](auto r, auto p) { return StandardIoctl(r, p); };
    for (int field : {0, 1, 17}) {
        DeviceFiles();
        auto bytes = Config();
        std::vector<uint8_t> d(18);
        d[0] = 18;
        d[1] = 1;
        d[17] = 1;
        d[field] = 0;
        d.insert(d.end(), bytes.begin(), bytes.end());
        PutBytes("/sys/bus/usb/devices/1-1/descriptors", d);
        EXPECT_EQ(a.OpenDevice(1, 2, fd, &info), NETWORK_DDK_PROTOCOL_ERROR);
    }
    DeviceFiles();
    std::filesystem::remove(MapPath("/sys/bus/usb/devices/1-1/descriptors"));
    EXPECT_EQ(a.OpenDevice(1, 2, fd, &info), NETWORK_DDK_IO_ERROR);
    DeviceFiles();
    Put("/sys/bus/usb/devices/1-1/bConfigurationValue", "2");
    EXPECT_EQ(a.OpenDevice(1, 2, fd, &info), NETWORK_DDK_PROTOCOL_ERROR);
    DeviceFiles();
    Put("/sys/bus/usb/devices/1-1/idVendor", "invalid");
    Put("/sys/bus/usb/devices/1-1/idProduct", "invalid");
    ASSERT_EQ(a.OpenDevice(1, 2, fd, &info), 0);
    EXPECT_EQ(info.vid, 0);
    EXPECT_EQ(info.pid, 0);
    a.CloseDevice(fd);
    EXPECT_EQ(a.ParseUsbDescriptor(1, nullptr), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(a.ParseUsbDescriptor(1, &info), NETWORK_DDK_DEVICE_NOT_FOUND);
    auto c = Add(a);
    c->busNum = 9;
    EXPECT_EQ(a.ParseUsbDescriptor(1, &info), NETWORK_DDK_DEVICE_NOT_FOUND);
}
HWTEST_F(NetworkLinuxAdapterTest, InterfaceClaimAndReleaseErrors, TestSize.Level1) {
    char driver[8];
    for (int error : {ENODATA, EINVAL, EIO})
        for (bool fallback : {false, true})
            for (bool output : {false, true}) {
                env.ioctl = [&](unsigned long req, void *) {
                    if (req == USBDEVFS_DISCONNECT_CLAIM) {
                        errno = error;
                        return -1;
                    }
                    return fallback ? 0 : -1;
                };
                int code = DetachAndClaimInterface(20, 1, output ? driver : nullptr, output ? sizeof(driver) : 0);
                EXPECT_EQ(code,
                          error == EINVAL ? NETWORK_DDK_INVALID_PARAMETER : (fallback ? 0 : NETWORK_DDK_IO_ERROR));
            }
    env.ioctl = [](auto, void *p) {
        auto d = static_cast<UsbdevfsDisconnectClaim *>(p);
        std::strcpy(d->driver, "cdc");
        return 0;
    };
    EXPECT_EQ(DetachAndClaimInterface(20, 1, driver, sizeof(driver)), 0);
    EXPECT_STREQ(driver, "cdc");
    EXPECT_EQ(DetachAndClaimInterface(20, 1, nullptr, 0), 0);
    env.ioctl = [](auto, auto) { return 0; };
    EXPECT_EQ(DetachAndClaimInterface(20, 1, driver, sizeof(driver)), 0);
    ReleaseInterface(20, 1);
    env.ioctl = [](auto, auto) {
        errno = EIO;
        return -1;
    };
    ReleaseInterface(20, 1);
    LinuxNetworkOsAdapter a;
    auto c = Add(a);
    c->dataIfClaimed = c->ctrlIfClaimed = true;
    c->netlinkFd = 22;
    env.closeResult = -1;
    EXPECT_EQ(a.CloseDevice(1), 0);
    EXPECT_EQ(env.closed, 2);
    c = Add(a);
    c->usbFd = -1;
    EXPECT_EQ(a.CloseDevice(1), 0);
}
HWTEST_F(NetworkLinuxAdapterTest, NcmInitializationAndReconfigurationStages, TestSize.Level1) {
    LinuxNetworkOsAdapter a;
    auto c = Add(a, 1);
    env.ioctl = [&](auto r, auto p) { return StandardIoctl(r, p); };
    c->ncmNetworkCapabilities = 0x1b;
    ASSERT_EQ(a.InitCdcNcm(1), 0);
    EXPECT_EQ(c->ntbInMaxSize, 16384u);
    EXPECT_TRUE(std::all_of(std::begin(c->mac), std::end(c->mac), [](uint8_t value) { return value == 0; }));
    for (int caps : {0, 1, 2, 8, 16, 27}) {
        c->ncmNetworkCapabilities = caps;
        EXPECT_EQ(a.InitCdcNcm(1), 0);
    }
    c->ncmNetworkCapabilities = 27;
    for (int request : {0x80, 0x84, 0x8a, 0x87})
        for (bool shortReply : {false, true}) {
            env.ioctl = [&](auto r, void *p) {
                if (r == USBDEVFS_CONTROL && static_cast<UsbControlRequestData *>(p)->requestCmd == request) {
                    errno = ETIMEDOUT;
                    return shortReply ? 1 : -1;
                }
                return StandardIoctl(r, p);
            };
            EXPECT_EQ(a.InitCdcNcm(1), shortReply ? NETWORK_DDK_PROTOCOL_ERROR : NETWORK_DDK_TIMEOUT);
        }
    for (int value : {0, 2, 3}) {
        env.ioctl = [&](auto r, void *p) {
            int ret = StandardIoctl(r, p);
            if (r == USBDEVFS_CONTROL) {
                auto x = static_cast<UsbControlRequestData *>(p);
                if (x->requestCmd == 0x80)
                    x->data[2] = value;
            }
            return ret;
        };
        EXPECT_EQ(a.InitCdcNcm(1), value == 3 ? 0 : NETWORK_DDK_NOT_SUPPORTED);
    }
    for (int frame : {0, 14, 1515}) {
        env.ioctl = [&](auto r, void *p) {
            int ret = StandardIoctl(r, p);
            if (r == USBDEVFS_CONTROL) {
                auto x = static_cast<UsbControlRequestData *>(p);
                if (x->requestCmd == 0x87) {
                    x->data[0] = frame;
                    x->data[1] = frame >> 8;
                }
            }
            return ret;
        };
        EXPECT_EQ(a.InitCdcNcm(1), NETWORK_DDK_PROTOCOL_ERROR);
    }
    env.ioctl = [&](auto r, void *p) {
        int ret = StandardIoctl(r, p);
        if (r == USBDEVFS_CONTROL) {
            auto x = static_cast<UsbControlRequestData *>(p);
            if (x->requestCmd == 0x80)
                x->data[8] = 0;
        }
        return ret;
    };
    EXPECT_EQ(a.InitCdcNcm(1), NETWORK_DDK_PROTOCOL_ERROR);
    for (bool fail : {false, true}) {
        env.ioctl = [&](auto r, void *p) {
            if (r == USBDEVFS_CONTROL) {
                auto x = static_cast<UsbControlRequestData *>(p);
                if (x->requestCmd == 0x80) {
                    auto b = Ntb(65536);
                    std::copy(b.begin(), b.end(), x->data);
                    return 28;
                }
                if (x->requestCmd == 0x86 && fail) {
                    errno = EIO;
                    return -1;
                }
            }
            return StandardIoctl(r, p);
        };
        EXPECT_EQ(a.InitCdcNcm(1), fail ? NETWORK_DDK_IO_ERROR : 0);
    }
    uint8_t mac[6] = {2, 8, 7, 6, 5, 4};
    AdapterMacResult result;
    env.ioctl = [&](auto r, auto p) { return StandardIoctl(r, p); };
    c->ncmNetworkCapabilities = 0;
    EXPECT_EQ(a.ReconfigureMacAddr(1, mac, result), NETWORK_DDK_NOT_SUPPORTED);
    c->ncmNetworkCapabilities = 27;
    c->started = true;
    EXPECT_EQ(a.ReconfigureMacAddr(1, mac, result), NETWORK_DDK_DEVICE_BUSY);
    c->started = false;
    EXPECT_EQ(a.ReconfigureMacAddr(1, nullptr, result), NETWORK_DDK_DEVICE_NOT_FOUND);
    c->ncm.rxMaxSize = 8192;
    c->ncm.deviceInMaxSize = 16384;
    c->ntbFormatsSupported = 3;
    EXPECT_EQ(a.ReconfigureMacAddr(1, mac, result), 0);
    EXPECT_TRUE(result.reconfigurationStarted);
    EXPECT_EQ(c->mac[1], 8);
    EXPECT_EQ(a.SetMacAddr(1, mac), 0);
    for (int fail = 1; fail <= 7; fail++)
        for (bool shortReply : {false, true}) {
            int calls = 0;
            env.ioctl = [&](auto r, void *p) {
                if (++calls == fail) {
                    errno = ENODEV;
                    return shortReply && r == USBDEVFS_CONTROL ? 1 : -1;
                }
                return StandardIoctl(r, p);
            };
            EXPECT_NE(a.ReconfigureMacAddr(1, mac, result), 0);
            EXPECT_TRUE(result.reconfigurationStarted);
        }
    for (int frame : {14, 1500, 1600}) {
        env.ioctl = [&](auto r, void *p) {
            int ret = StandardIoctl(r, p);
            if (r == USBDEVFS_CONTROL) {
                auto x = static_cast<UsbControlRequestData *>(p);
                if (x->requestCmd == 0x87) {
                    x->data[0] = frame;
                    x->data[1] = frame >> 8;
                }
            }
            return ret;
        };
        EXPECT_EQ(a.ReconfigureMacAddr(1, mac, result), frame == 1500 ? 0 : NETWORK_DDK_PROTOCOL_ERROR);
    }
    c->ncmNetworkCapabilities = 2;
    c->ntbFormatsSupported = 1;
    c->ncm.rxMaxSize = c->ncm.deviceInMaxSize;
    env.ioctl = [&](auto r, auto p) { return StandardIoctl(r, p); };
    EXPECT_EQ(a.ReconfigureMacAddr(1, mac, result), 0);
    c->protocol = 0;
    EXPECT_EQ(a.ReconfigureMacAddr(1, mac, result), NETWORK_DDK_NOT_SUPPORTED);
}

HWTEST_F(NetworkLinuxAdapterTest, NotificationWorkerCompletionAndCancellation, TestSize.Level1) {
    using State = LinuxNetworkOsAdapter::EcmNotificationState;
    for (int scenario = 0; scenario < 12; scenario++) {
        LinuxNetworkOsAdapter a;
        auto c = Add(a);
        auto state = std::make_shared<State>();
        c->notification = state;
        state->receive.resize(16);
        state->staging.resize(16);
        state->request = std::make_unique<UsbdevfsUrb>();
        state->wakeFd = 21;
        state->pending = true;
        state->receive = {0xa1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        state->request->actual_length = 8;
        if (scenario == 1)
            state->receive[2] = 0;
        if (scenario == 2)
            state->request->status = -EIO;
        if (scenario == 3)
            state->request->actual_length = -1;
        if (scenario == 4)
            state->request->actual_length = 17;
        int polls = 0, reaps = 0, submits = 0, callbacks = 0, cancels = 0;
        state->callback = [](void *p, const AdapterLinkStateInfo &) { ++*static_cast<int *>(p); };
        state->callbackCtx = &callbacks;
        env.poll = [&](pollfd *f, unsigned long n, int) {
            ++polls;
            if (polls > 1) {
                state->closeRequested = true;
                state->closing = true;
                if (n > 1)
                    f[1].revents = POLLIN;
                return 1;
            }
            if (scenario == 6) {
                errno = EINTR;
                return -1;
            }
            if (scenario == 7) {
                errno = EIO;
                return -1;
            }
            f[0].revents = scenario == 11 ? POLLHUP : POLLOUT;
            return 1;
        };
        env.ioctl = [&](unsigned long r, void *p) {
            if (r == USBDEVFS_REAPURBNDELAY) {
                ++reaps;
                if (!state->closeRequested) {
                    if (scenario == 8) {
                        errno = EINTR;
                        return -1;
                    }
                    if (scenario == 9) {
                        errno = EAGAIN;
                        return -1;
                    }
                    if (scenario == 10 || scenario == 11) {
                        errno = EIO;
                        return -1;
                    }
                }
                *static_cast<void **>(p) = scenario == 5 && !state->closeRequested ? nullptr : state->request.get();
                return 0;
            }
            if (r == USBDEVFS_SUBMITURB) {
                ++submits;
                if (scenario == 0) {
                    errno = ENODEV;
                    return -1;
                }
            }
            if (r == USBDEVFS_DISCARDURB)
                ++cancels;
            return 0;
        };
        LinuxNetworkOsAdapter::EcmNotificationLoop(c);
        const bool completionExit = scenario == 0 || (scenario >= 2 && scenario <= 4);
        const bool monitorFailed = scenario == 0 || (scenario >= 2 && scenario <= 5) || scenario == 7 || scenario >= 10;
        EXPECT_TRUE(state->exited);
        EXPECT_FALSE(state->pending);
        EXPECT_EQ(state->snapshot.linkState, scenario == 1 ? 0u : 2u);
        EXPECT_EQ(state->snapshot.monitorState, monitorFailed ? 1u : 0u);
        EXPECT_EQ(callbacks, (scenario == 1 || monitorFailed) ? 1 : 0);
        EXPECT_EQ(submits, scenario <= 1 ? 1 : 0);
        EXPECT_EQ(cancels, completionExit ? 0 : 1);
        EXPECT_EQ(reaps, completionExit || scenario == 6 || scenario == 7 ? 1 : 2);
        EXPECT_EQ(polls, completionExit ? 1 : 2);
        EXPECT_EQ(state->closeDone, !completionExit);
        EXPECT_EQ(state->closeResult, HDF_SUCCESS);
        EXPECT_EQ(a.StopEcmNotification(c), 0);
        EXPECT_FALSE(c->notification);
    }
    for (int scenario = 0; scenario < 7; scenario++) {
        LinuxNetworkOsAdapter a;
        auto c = Add(a);
        auto state = std::make_shared<State>();
        c->notification = state;
        state->request = std::make_unique<UsbdevfsUrb>();
        state->wakeFd = 21;
        state->pending = true;
        state->closeRequested = true;
        state->closing = true;
        int reaps = 0, polls = 0, cancels = 0, submits = 0, callbacks = 0;
        state->callback = [](void *p, const AdapterLinkStateInfo &) { ++*static_cast<int *>(p); };
        state->callbackCtx = &callbacks;
        env.ioctl = [&](unsigned long r, void *p) {
            if (r == USBDEVFS_DISCARDURB)
                ++cancels;
            if (r == USBDEVFS_SUBMITURB)
                ++submits;
            if (r == USBDEVFS_DISCARDURB && scenario == 1) {
                errno = EINVAL;
                return -1;
            }
            if (r == USBDEVFS_DISCARDURB && scenario == 2) {
                errno = EIO;
                return -1;
            }
            if (r == USBDEVFS_REAPURBNDELAY) {
                ++reaps;
                if (reaps == 1 && scenario != 0) {
                    errno = scenario == 3 ? EINTR : EAGAIN;
                    return -1;
                }
                *static_cast<void **>(p) = state->request.get();
                return 0;
            }
            return 0;
        };
        env.poll = [&](pollfd *f, unsigned long n, int) {
            ++polls;
            if (n == 1) {
                if (scenario == 4 && polls == 1) {
                    errno = EINTR;
                    return -1;
                }
                if (scenario == 5 && polls == 1) {
                    errno = EIO;
                    return -1;
                }
                f[0].revents = scenario == 6 ? POLLHUP : POLLOUT;
            } else {
                state->closeRequested = true;
                f[1].revents = POLLIN;
            }
            return 1;
        };
        LinuxNetworkOsAdapter::EcmNotificationLoop(c);
        EXPECT_TRUE(state->exited);
        EXPECT_FALSE(state->pending);
        EXPECT_TRUE(state->closeDone);
        EXPECT_EQ(state->closeResult, HDF_SUCCESS);
        EXPECT_EQ(state->snapshot.linkState, 2u);
        EXPECT_EQ(state->snapshot.monitorState, 0u);
        EXPECT_EQ(reaps, scenario == 0 ? 1 : 2);
        EXPECT_EQ(cancels, scenario == 2 || scenario == 5 ? 2 : 1);
        EXPECT_EQ(submits, 0);
        EXPECT_EQ(callbacks, 0);
        const int expectedPolls[] = {0, 1, 1, 0, 2, 2, 1};
        EXPECT_EQ(polls, expectedPolls[scenario]);
        EXPECT_EQ(a.StopEcmNotification(c), 0);
        EXPECT_FALSE(c->notification);
    }
}
HWTEST_F(NetworkLinuxAdapterTest, NotificationLifecycleAndSnapshots, TestSize.Level1) {
    LinuxNetworkOsAdapter a;
    auto c = Add(a);
    EXPECT_EQ(a.StartEcmNotification(c), 0);
    c->ecm.notifyEndpoint = 0x83;
    c->ecm.notifyMaxPacket = 16;
    env.eventResult = -1;
    EXPECT_EQ(a.StartEcmNotification(c), NETWORK_DDK_IO_ERROR);
    env.eventResult = 21;
    env.ioctl = [](auto, auto) {
        errno = ETIMEDOUT;
        return -1;
    };
    EXPECT_EQ(a.StartEcmNotification(c), NETWORK_DDK_TIMEOUT);
    EXPECT_FALSE(c->notification);
    UsbdevfsUrb *pending = nullptr;
    env.ioctl = [&](unsigned long r, void *p) {
        if (r == USBDEVFS_SUBMITURB)
            pending = static_cast<UsbdevfsUrb *>(p);
        if (r == USBDEVFS_REAPURBNDELAY)
            *static_cast<void **>(p) = pending;
        return 0;
    };
    ASSERT_EQ(a.StartEcmNotification(c), 0);
    EXPECT_TRUE(c->notification->pending);
    AdapterLinkStateInfo info;
    EXPECT_EQ(a.GetEcmLinkState(1, info), 0);
    int calls = 0;
    auto cb = +[](void *p, const AdapterLinkStateInfo &) { ++*static_cast<int *>(p); };
    EXPECT_EQ(a.SetEcmLinkCallback(1, cb, &calls), 0);
    EXPECT_EQ(calls, 1);
    {
        std::lock_guard<std::mutex> guard(c->notification->mutex);
        c->notification->Publish(1, 0);
        c->notification->Publish(1, 0);
    }
    EXPECT_EQ(calls, 2);
    bool up = false;
    EXPECT_EQ(a.GetLinkState(1, up), 0);
    EXPECT_TRUE(up);
    EXPECT_EQ(a.SetEcmLinkCallback(1, nullptr, nullptr), 0);
    env.writeResult = -1;
    errno = EIO;
    EXPECT_EQ(a.StopEcmNotification(c), NETWORK_DDK_IO_ERROR);
    env.writeResult = 8;
    EXPECT_EQ(a.StopEcmNotification(c), 0);
    EXPECT_FALSE(c->notification);
    EXPECT_EQ(a.StopEcmNotification(c), 0);
    // 已退出但内核请求尚未确认归还时保留上下文。
    auto state = std::make_shared<LinuxNetworkOsAdapter::EcmNotificationState>();
    state->exited = true;
    state->pending = true;
    c->notification = state;
    EXPECT_EQ(a.StopEcmNotification(c), NETWORK_DDK_IO_ERROR);
    state->pending = false;
    EXPECT_EQ(a.StopEcmNotification(c), 0);
}
HWTEST_F(NetworkLinuxAdapterTest, NcmOpenNotificationAndPrepareFailures, TestSize.Level1) {
    DeviceFiles(true, true);
    LinuxNetworkOsAdapter a;
    AdapterNetDeviceInfo info{};
    int fd = -1;
    UsbdevfsUrb *pending = nullptr;
    env.ioctl = [&](unsigned long r, void *p) {
        if (r == USBDEVFS_SUBMITURB)
            pending = static_cast<UsbdevfsUrb *>(p);
        if (r == USBDEVFS_REAPURBNDELAY)
            *static_cast<void **>(p) = pending;
        return StandardIoctl(r, p);
    };
    ASSERT_EQ(a.OpenDevice(1, 2, fd, &info), 0);
    EXPECT_EQ(info.protocol, 1u);
    EXPECT_EQ(info.ncm.rxMaxSize, 16384u);
    EXPECT_TRUE(info.notificationSupported);
    EXPECT_EQ(a.CloseDevice(fd), 0);
    for (int fail = 1; fail <= 11; fail++) {
        int calls = 0;
        pending = nullptr;
        env.ioctl = [&](unsigned long r, void *p) {
            if (r == USBDEVFS_SUBMITURB)
                pending = static_cast<UsbdevfsUrb *>(p);
            if (r == USBDEVFS_REAPURBNDELAY) {
                *static_cast<void **>(p) = pending;
                return 0;
            }
            if (r != USBDEVFS_DISCARDURB && ++calls == fail) {
                errno = EINVAL;
                return -1;
            }
            return StandardIoctl(r, p);
        };
        int ret = a.OpenDevice(1, 2, fd, &info);
        EXPECT_NE(ret, 0);
        EXPECT_TRUE(a.devices_.empty());
    }
    auto c = Add(a, 1);
    c->controlInterface = c->dataInterface = 0;
    c->ecm.macStringIndex = 1;
    env.ioctl = [&](unsigned long r, void *p) { return StandardIoctl(r, p); };
    EXPECT_EQ(a.PrepareEcmOpen(1, c, &info), 0);
}

HWTEST_F(NetworkLinuxAdapterTest, SysfsDeviceInterfaceAndEndpointScanning, TestSize.Level1) {
    std::string dir;
    EXPECT_FALSE(FindUsbDeviceDir(1, 2, dir));
    for (const std::string &name : {"entry", "2-1", "1-1:1.0", "1-2", "1-3", "1-4"}) {
        std::filesystem::create_directories(MapPath("/sys/bus/usb/devices/" + name));
    }
    Put("/sys/bus/usb/devices/file", "0");
    Put("/sys/bus/usb/devices/1-2/devnum", "abc");
    Put("/sys/bus/usb/devices/1-3/devnum", "3");
    Put("/sys/bus/usb/devices/1-4/devnum", " 2\n");
    EXPECT_TRUE(FindUsbDeviceDir(1, 2, dir));
    EXPECT_NE(dir.find("1-4"), std::string::npos);
    EXPECT_TRUE(FindUsbDeviceDir(1, 2, dir));
    std::filesystem::create_directories(MapPath("/sys/bus/usb/devices/1-4/net"));
    EXPECT_TRUE(FindUsbDeviceDir(1, 2, dir));
    EXPECT_FALSE(FindUsbDeviceDir(9, 2, dir));
    std::string intf = "/sys/bus/usb/devices/1-4/1-4:1.0";
    Put(intf + "/bInterfaceNumber", "zz");
    Put(intf + "/bInterfaceClass", "02");
    Put(intf + "/bInterfaceSubClass", "0d");
    Put(intf + "/bInterfaceProtocol", "");
    auto interfaces = ScanInterfaces("/sys/bus/usb/devices/1-4");
    ASSERT_EQ(interfaces.size(), 1u);
    EXPECT_EQ(interfaces[0].intfClass, 2);
    EXPECT_EQ(interfaces[0].intfSubClass, 13);
    Put(intf + "/file", "0");
    std::filesystem::create_directories(MapPath(intf + "/unused"));
    std::filesystem::create_directories(MapPath(intf + "/ep_zz"));
    Put(intf + "/ep_81/bmAttributes", "02");
    Put(intf + "/ep_02/bmAttributes", "02");
    Put(intf + "/ep_83/bmAttributes", "03");
    Put(intf + "/ep_84/bmAttributes", "bad-input");
    std::filesystem::create_directories(MapPath(intf + "/ep_85"));
    auto endpoints = ScanEndpoints(intf);
    EXPECT_EQ(endpoints.size(), 5u);
    LinuxNetworkOsAdapter a;
    auto c = Add(a);
    LinuxNetworkOsAdapter::DiscoverBulkEndpoints(interfaces, 1, 0, "", c);
    EXPECT_EQ(c->epIn, 0x81);
    EXPECT_EQ(c->epOut, 2);
    EXPECT_TRUE(c->deviceCaps & DeviceCapBits::SINGLE_INTERFACE);
    LinuxNetworkOsAdapter::DiscoverBulkEndpoints(interfaces, 0, 0, "", c);
    LinuxNetworkOsAdapter::DiscoverBulkEndpoints({}, 0, 0, "", c);
    std::filesystem::remove_all(MapPath(intf));
    std::filesystem::create_directories(MapPath(intf));
    LinuxNetworkOsAdapter::DiscoverBulkEndpoints(interfaces, 0, 0, "", c);
    uint8_t control = 0, data = 0;
    uint32_t caps = 0;
    AdapterNetDeviceInfo info{};
    DetectDeviceInterfaces({}, &info, control, data, caps);
    EXPECT_EQ(info.protocol, 255u);
    for (uint8_t sub : {6, 13, 1}) {
        std::vector<InterfaceInfo> list = {{3, 2, sub, 0, ""}, {5, 10, 0, 0, ""}, {7, 2, 6, 0, ""}};
        DetectDeviceInterfaces(list, &info, control, data, caps);
        EXPECT_EQ(data, 5);
        list.resize(1);
        DetectDeviceInterfaces(list, &info, control, data, caps);
        if (sub != 1)
            EXPECT_EQ(data, 4);
    }
    EXPECT_EQ(DetectProtocol(2, 1, 0), 255u);
    EXPECT_EQ(DetectProtocol(0, 0, 0), 255u);
}
HWTEST_F(NetworkLinuxAdapterTest, LegacyDescriptorAndEndpointFileBoundaries, TestSize.Level1) {
    std::string d = "/sys/bus/usb/devices/1-1";
    uint8_t out = 0, in = 0;
    EXPECT_FALSE(ParseDataEndpointsFromRawDesc(d, 1, out, in));
    EXPECT_FALSE(ParseCdcFuncDescriptors(d).etherDescFound);
    for (size_t size : {0u, 1u, 65601u}) {
        PutBytes(d + "/descriptors", std::vector<uint8_t>(size));
        EXPECT_FALSE(ParseDataEndpointsFromRawDesc(d, 1, out, in));
        EXPECT_FALSE(ParseCdcFuncDescriptors(d).etherDescFound);
    }
    auto base = Config(true, true);
    PutBytes(d + "/descriptors", base);
    EXPECT_TRUE(ParseDataEndpointsFromRawDesc(d, 1, out, in));
    EXPECT_EQ(out, 2);
    EXPECT_EQ(in, 0x81);
    auto parsed = ParseCdcFuncDescriptors(d);
    EXPECT_TRUE(parsed.etherDescFound);
    EXPECT_TRUE(parsed.ncmDescFound);
    EXPECT_EQ(parsed.wMaxSegmentSize, 1514);
    EXPECT_EQ(parsed.bmNetworkCapabilities, 27);
    struct Case {
        std::vector<uint8_t> bytes;
        bool pair;
        bool ethernet;
        bool ncm;
        uint8_t epIn;
        uint8_t epOut;
    };
    const std::vector<uint8_t> data = {9, 4, 1, 1, 2, 10, 0, 0, 0}, input = {7, 5, 0x81, 2, 64, 0, 0},
                               output = {7, 5, 2, 2, 64, 0, 0};
    const std::vector<uint8_t> ether = {13, 0x24, 15, 1, 1, 0, 0, 0, 0xea, 5, 4, 0, 0}, ncm = {6, 0x24, 26, 0, 1, 27};
    auto concat = [](std::initializer_list<std::vector<uint8_t>> descriptors) {
        std::vector<uint8_t> bytes;
        for (const auto &entry : descriptors)
            bytes.insert(bytes.end(), entry.begin(), entry.end());
        return bytes;
    };
    std::vector<Case> cases = {{{0, 0}, false, false, false, 0, 0},
                               {{1, 4}, false, false, false, 0, 0},
                               {{255, 4}, false, false, false, 0, 0},
                               {{2, 4}, false, false, false, 0, 0},
                               {{2, 0x24}, false, false, false, 0, 0},
                               {{3, 0x24, 0x55}, false, false, false, 0, 0},
                               {{3, 0x24, 15}, false, false, false, 0, 0},
                               {{3, 0x24, 26}, false, false, false, 0, 0},
                               {data, false, false, false, 0, 0},
                               {concat({data, input, output}), true, false, false, 0x81, 2},
                               {concat({data, input}), false, false, false, 0x81, 0},
                               {concat({input, output}), false, false, false, 0, 0},
                               {concat({data, {7, 5, 0x83, 3, 16, 0, 8}, output}), false, false, false, 0, 2},
                               {concat({data, {6, 5, 0x81, 2, 64, 0}, output}), false, false, false, 0, 2},
                               {concat({{9, 4, 1, 0, 1, 10, 0, 0, 0}, input, output}), false, false, false, 0x81, 0},
                               {concat({{9, 4, 2, 0, 2, 10, 0, 0, 0}, input, output}), false, false, false, 0, 0},
                               {concat({{9, 4, 1, 0, 2, 2, 6, 0, 0}, input, output}), false, false, false, 0, 0},
                               {ether, false, true, false, 0, 0},
                               {ncm, false, false, true, 0, 0},
                               {concat({data, input, output, ether, ncm}), true, true, true, 0x81, 2},
                               {concat({{9, 4, 1, 0, 3, 10, 0, 0, 0}, input, {7, 5, 0x84, 2, 64, 0, 0}, output}), true,
                                false, false, 0x84, 2}};
    for (const auto &test : cases) {
        PutBytes(d + "/descriptors", test.bytes);
        out = in = 0;
        EXPECT_EQ(ParseDataEndpointsFromRawDesc(d, 1, out, in), test.pair);
        EXPECT_EQ(in, test.epIn);
        EXPECT_EQ(out, test.epOut);
        auto result = ParseCdcFuncDescriptors(d);
        EXPECT_EQ(result.etherDescFound, test.ethernet);
        EXPECT_EQ(result.ncmDescFound, test.ncm);
        EXPECT_EQ(result.iMACAddress, test.ethernet ? 1 : 0);
        EXPECT_EQ(result.bmEthernetStatistics, test.ethernet ? 1u : 0u);
        EXPECT_EQ(result.wMaxSegmentSize, test.ethernet ? 1514 : 0);
        EXPECT_EQ(result.wNumberMCFilters, test.ethernet ? 4 : 0);
        EXPECT_EQ(result.bmNetworkCapabilities, test.ncm ? 27 : 0);
    }
    PutBytes(d + "/descriptors", base);
    LinuxNetworkOsAdapter a;
    auto c = Add(a);
    LinuxNetworkOsAdapter::DiscoverBulkEndpoints({}, 1, 0, d, c);
    EXPECT_EQ(c->epIn, 0x81);
}
HWTEST_F(NetworkLinuxAdapterTest, SysfsMacAndCompatibilityStateQueries, TestSize.Level1) {
    // 当前设备 MAC 和链路来自适配层上下文，验证内核网卡文件不能覆盖设备状态。
    LinuxNetworkOsAdapter a;
    auto c = Add(a, 255);
    uint8_t mac[6] = {};
    EXPECT_EQ(a.GetMacAddr(1, nullptr), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(a.GetMacAddr(9, mac), NETWORK_DDK_DEVICE_NOT_FOUND);
    DeviceFiles();
    std::string n = "/sys/bus/usb/devices/1-1/net/eth0";
    for (const std::string &value : {"", "bad address data bad", "02:01:02:03:04:05"}) {
        Put(n + "/address", value);
        ASSERT_EQ(a.GetMacAddr(1, mac), 0);
        EXPECT_TRUE(std::all_of(std::begin(mac), std::end(mac), [](uint8_t byte) { return byte == 0; }));
    }
    std::fill_n(c->mac, 6, 2);
    EXPECT_EQ(a.GetMacAddr(1, mac), 0);
    EXPECT_TRUE(std::all_of(std::begin(mac), std::end(mac), [](uint8_t byte) { return byte == 2; }));
    bool up = false;
    for (const std::string &value : {"1", "0", ""}) {
        Put(n + "/carrier", value);
        EXPECT_EQ(a.GetLinkState(1, up), NETWORK_DDK_NOT_SUPPORTED);
        EXPECT_FALSE(up);
    }
    c->deviceCaps = 0;
    EXPECT_EQ(a.SetTxTerminationMode(1, 0), NETWORK_DDK_NOT_SUPPORTED);
    EXPECT_EQ(a.SetMacAddr(1, mac), NETWORK_DDK_NOT_SUPPORTED);
    c->deviceCaps = DeviceCapBits::SET_NET_ADDRESS;
    env.ioctl = [](auto, auto) {
        errno = EIO;
        return -1;
    };
    EXPECT_EQ(a.SetMacAddr(1, mac), NETWORK_DDK_IO_ERROR);
    env.ioctl = [](auto, void *p) { return static_cast<UsbControlRequestData *>(p)->length; };
    EXPECT_EQ(a.SetMacAddr(1, mac), 0);
    EXPECT_EQ(a.SetMacAddr(1, nullptr), NETWORK_DDK_DEVICE_NOT_FOUND);
    uint32_t val;
    EXPECT_EQ(a.GetMtu(1, val), 0);
    EXPECT_EQ(val, 1514u);
    c->maxSegmentSize = 0;
    EXPECT_EQ(a.GetMtu(1, val), 0);
    EXPECT_EQ(val, 1500u);
    EXPECT_EQ(a.GetMaxRxBufferSize(1, val), 0);
    EXPECT_EQ(val, 65536u);
    for (bool desc : {false, true})
        for (uint16_t filters : {0, 4})
            for (uint32_t stats : {0u, 1u})
                for (uint32_t protocol : {0u, 1u, 255u}) {
                    c->etherDescFound = desc;
                    c->etherMcFilterCount = filters;
                    c->etherStatsBitmap = stats;
                    c->ntbFormatsSupported = 3;
                    EXPECT_EQ(a.QueryCapabilities(1, protocol, val), 0);
                    EXPECT_NE(val, 0u);
                }
}

HWTEST_F(NetworkLinuxAdapterTest, NetlinkRegistrationAndPendingSet, TestSize.Level1) {
    LinuxNetworkOsAdapter a;
    auto c = Add(a);
    env.socketResult = -1;
    EXPECT_EQ(a.RegisterLinkMonitor(1, nullptr, nullptr), NETWORK_DDK_IO_ERROR);
    env.socketResult = 22;
    env.bindResult = -1;
    EXPECT_EQ(a.RegisterLinkMonitor(1, nullptr, nullptr), NETWORK_DDK_IO_ERROR);
    EXPECT_EQ(c->netlinkFd, -1);
    env.bindResult = 0;
    env.select = [&] {
        a.netlinkRunning_ = false;
        return -1;
    };
    EXPECT_EQ(a.RegisterLinkMonitor(1, nullptr, nullptr), 0);
    a.StopLinkMonitoring();
    EXPECT_EQ(a.RegisterLinkMonitor(1, nullptr, nullptr), 0);
    a.netlinkRunning_ = true;
    c->netlinkFd = -1;
    EXPECT_EQ(a.RegisterLinkMonitor(1, nullptr, nullptr), 0);
    a.netlinkRunning_ = false;
    a.devices_[2] = nullptr;
    auto d = std::make_shared<LinuxNetworkOsAdapter::DeviceCtx>();
    d->netlinkFd = 20;
    a.devices_[3] = d;
    auto e = std::make_shared<LinuxNetworkOsAdapter::DeviceCtx>();
    a.devices_[4] = e;
    fd_set fds;
    FD_ZERO(&fds);
    EXPECT_EQ(a.BuildNetlinkFdSet(fds), 22);
    EXPECT_TRUE(FD_ISSET(20, &fds));
    std::vector<LinuxNetworkOsAdapter::NetlinkPendingEvent> pending;
    a.CollectNetlinkPending(fds, pending);
    EXPECT_EQ(pending.size(), 2u);
    FD_ZERO(&fds);
    pending.clear();
    a.CollectNetlinkPending(fds, pending);
    EXPECT_TRUE(pending.empty());
    a.devices_.erase(2);
    EXPECT_EQ(a.CloseDevice(1), 0);
    a.netlinkThread_ = std::make_unique<std::thread>();
    a.StopLinkMonitoring();
}
HWTEST_F(NetworkLinuxAdapterTest, NetlinkReceiveUpdatesAndEmptyPaths, TestSize.Level1) {
    LinuxNetworkOsAdapter a;
    auto c = Add(a);
    int selects = 0;
    env.select = [&] {
        a.netlinkRunning_ = false;
        return ++selects == 1 ? 0 : -1;
    };
    a.netlinkRunning_ = true;
    env.poll = {};
    // 没有有效 socket 时，经 usleep 边界结束本轮监听。
    c->netlinkFd = 22;
    for (int received : {-1, 0, 1, 32})
        for (int type : {0, static_cast<int>(RTM_NEWLINK)})
            for (bool up : {false, true})
                for (bool callback : {false, true}) {
                    int calls = 0;
                    c->linkCb = callback ? +[](void *p, NetlinkEvent) { ++*static_cast<int *>(p); } : nullptr;
                    c->linkCtx = &calls;
                    env.select = [&] {
                        a.netlinkRunning_ = false;
                        return 1;
                    };
                    env.recv = [&](void *data, size_t) {
                        std::memset(data, 0, 32);
                        auto h = static_cast<nlmsghdr *>(data);
                        h->nlmsg_len = 32;
                        h->nlmsg_type = type;
                        auto link = static_cast<ifinfomsg *>(NLMSG_DATA(h));
                        link->ifi_flags = up ? IFF_RUNNING : 0;
                        return received;
                    };
                    a.netlinkRunning_ = true;
                    a.NetlinkMonitorLoop();
                    if (received == 32 && type == RTM_NEWLINK) {
                        EXPECT_EQ(c->linkUp, up);
                        EXPECT_EQ(calls, callback ? 1 : 0);
                    }
                }
    env.select = [&] {
        a.netlinkRunning_ = false;
        return -1;
    };
    a.netlinkRunning_ = true;
    a.NetlinkMonitorLoop();
    a.netlinkRunning_ = true;
    std::thread stop([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        a.netlinkRunning_ = false;
    });
    c->netlinkFd = -1;
    a.NetlinkMonitorLoop();
    stop.join();
}
HWTEST_F(NetworkLinuxAdapterTest, RemainingPublicValidationAndDescriptorDuplicates, TestSize.Level1) {
    LinuxNetworkOsAdapter a;
    auto c = Add(a, 1);
    uint8_t mac[6] = {2, 1, 2, 3, 4, 5};
    int sent = 0;
    uint32_t value = 0;
    EXPECT_EQ(a.StartDevice(1, 1), 0);
    EXPECT_EQ(a.StopDevice(1), 0);
    EXPECT_EQ(a.GetMtu(1, value), 0);
    c->protocol = 255;
    EXPECT_EQ(a.StartDevice(1, 255), NETWORK_DDK_PROTOCOL_ERROR);
    c->started = true;
    MockFunction<int(unsigned long, void *)> call;
    EXPECT_CALL(call, Call(USBDEVFS_BULK, _)).WillOnce([](auto, void *) { return 60; });
    env.ioctl = [&](auto r, auto p) { return call.Call(r, p); };
    uint8_t frame[60] = {};
    EXPECT_EQ(a.BulkWrite(1, frame, 60, sent, 0), 0);
    EXPECT_EQ(sent, 60);
    DumpEthFrame(nullptr, 0);
    DumpEthFrame(frame, 0);
    DumpEthFrame(frame, 8);
    DumpEthFrame(frame, 60);
    uint8_t large[300] = {};
    DumpEthFrame(large, 300);
    env.ioctl = [](auto, auto) {
        errno = EIO;
        return -1;
    };
    c->protocol = 0;
    EXPECT_EQ(a.BulkWrite(1, frame, 60, sent, 0), NETWORK_DDK_IO_ERROR);
    c->ecm.outMaxPacket = 60;
    c->txTerminationMode = 1;
    int calls = 0;
    env.ioctl = [&](auto, void *p) {
        if (++calls == 1)
            return static_cast<int>(static_cast<UsbAdapterBulkTransfer *>(p)->len);
        errno = EIO;
        return -1;
    };
    EXPECT_EQ(a.BulkWrite(1, frame, 60, sent, 0), NETWORK_DDK_IO_ERROR);
    c->protocol = 1;
    c->ncmNetworkCapabilities = 0;
    c->ecm.multicastCapacity = 0;
    EXPECT_EQ(a.QueryCapabilities(1, 1, value), 0);
    EXPECT_EQ(a.SetMulticastFilter(1, mac, 1), NETWORK_DDK_INVALID_PARAMETER);
    c->protocol = 255;
    c->ntbFormatsSupported = 0;
    EXPECT_EQ(a.QueryCapabilities(1, 1, value), 0);
    c->usbFd = -1;
    EXPECT_EQ(a.QueryCapabilities(1, 255, value), NETWORK_DDK_DEVICE_NOT_FOUND);
    char driver[1];
    env.ioctl = [](auto, auto) { return 0; };
    EXPECT_EQ(DetachAndClaimInterface(20, 0, driver, 0), 0);
    for (int e : {ENODATA, EIO}) {
        env.ioctl = [&](auto req, auto) {
            if (req == USBDEVFS_DISCONNECT_CLAIM) {
                errno = e;
                return -1;
            }
            return 0;
        };
        EXPECT_EQ(DetachAndClaimInterface(20, 0, driver, 0), 0);
    }
    EcmLayout l;
    auto b = Config();
    b.insert(b.begin() + 23, {5, 0x24, 6, 0, 1});
    b[2] = b.size();
    EXPECT_EQ(ParseEcmConfiguration(b.data(), b.size(), 1, false, l), EcmParseResult::INVALID);
    b = Config();
    b.insert(b.begin() + 36, {13, 0x24, 15, 1, 0, 0, 0, 0, 0xea, 5, 4, 0, 0});
    b[2] = b.size();
    EXPECT_EQ(ParseEcmConfiguration(b.data(), b.size(), 1, false, l), EcmParseResult::INVALID);
    b = Config(false, true);
    b.insert(b.begin() + 43, {7, 5, 0x84, 3, 16, 0, 8});
    b[13] = 2;
    b[2] = b.size();
    EXPECT_EQ(ParseEcmConfiguration(b.data(), b.size(), 1, true, l), EcmParseResult::INVALID);
    b = Config(false, true);
    b[42] = 17;
    EXPECT_EQ(ParseEcmConfiguration(b.data(), b.size(), 1, true, l), EcmParseResult::INVALID);
    b = Config();
    b.insert(b.end(), {9, 4, 0, 2, 0, 2, 6, 0, 0});
    b[2] = b.size();
    EXPECT_EQ(ParseEcmConfiguration(b.data(), b.size(), 1, false, l), EcmParseResult::VALID);
    uint8_t desc[26] = {26, 3};
    EXPECT_FALSE(DecodeEcmMacString(desc, 25, mac));
}

HWTEST_F(NetworkLinuxAdapterTest, DirectoryRejectionAndMissingAttributes, TestSize.Level1) {
    std::string base = "/sys/bus/usb/devices";
    std::string path;
    for (const std::string &name : {"file", "entry", "1-1:1.0", "2-1", "1-1"}) {
        std::filesystem::remove_all(MapPath(base));
        std::filesystem::create_directories(MapPath(base));
        if (name == "file")
            Put(base + "/file", "x");
        else
            std::filesystem::create_directories(MapPath(base + "/" + name));
        EXPECT_FALSE(FindUsbDeviceDir(1, 2, path));
        EXPECT_FALSE(FindUsbDeviceDir(1, 2, path));
    }
    DeviceFiles();
    std::string device = base + "/1-1";
    for (const std::string &value : {"", "abc", "3"}) {
        Put(device + "/devnum", value);
        EXPECT_FALSE(FindUsbDeviceDir(1, 2, path));
        EXPECT_FALSE(FindUsbDeviceDir(1, 2, path));
    }
    DeviceFiles();
    Put(device + "/idVendor", "");
    Put(device + "/idProduct", "");
    LinuxNetworkOsAdapter a;
    AdapterNetDeviceInfo info{};
    int fd;
    env.ioctl = [&](auto r, auto p) { return StandardIoctl(r, p); };
    ASSERT_EQ(a.OpenDevice(1, 2, fd, &info), 0);
    a.CloseDevice(fd);
    Put(device + "/1-1:1.0/bInterfaceProtocol", "01");
    EXPECT_EQ(a.OpenDevice(1, 2, fd, &info), NETWORK_DDK_PROTOCOL_ERROR);
    Put(device + "/1-1:1.0/bInterfaceClass", "01");
    EXPECT_EQ(a.OpenDevice(1, 2, fd, &info), NETWORK_DDK_NOT_SUPPORTED);
    DeviceFiles(true, true);
    Put(device + "/1-1:1.0/bInterfaceProtocol", "01");
    EXPECT_EQ(a.OpenDevice(1, 2, fd, &info), NETWORK_DDK_PROTOCOL_ERROR);
    DeviceFiles();
    PutBytes(device + "/descriptors", {18, 1, 0, 0});
    EXPECT_EQ(a.OpenDevice(1, 2, fd, &info), NETWORK_DDK_PROTOCOL_ERROR);
    std::string intf = device + "/1-1:1.1";
    for (const std::string &name : {"e", "noep", "ex_1", "epx1"})
        std::filesystem::create_directories(MapPath(intf + "/" + name));
    EXPECT_TRUE(ScanEndpoints(intf).empty());
    auto ctx = Add(a, 1);
    ctx->ecm.multicastCapacity = 0;
    uint8_t mac[6] = {};
    EXPECT_EQ(a.SetMulticastFilter(1, mac, 1), NETWORK_DDK_INVALID_PARAMETER);
    bool up = false;
    EXPECT_EQ(a.GetLinkState(1, up), NETWORK_DDK_NOT_SUPPORTED);
    ctx->protocol = 255;
    ctx->started = true;
    ctx->busNum = 9;
    EXPECT_EQ(a.GetLinkState(1, up), NETWORK_DDK_NOT_SUPPORTED);
    EXPECT_FALSE(up);
    LinuxNetworkOsAdapter::DiscoverBulkEndpoints({}, 1, 0, device + "/missing", ctx);
    Put(device + "/net/eth0/address", "xx");
    EXPECT_EQ(a.GetMacAddr(1, mac), 0);
    EXPECT_TRUE(std::all_of(std::begin(mac), std::end(mac), [](uint8_t byte) { return byte == 0; }));
}
HWTEST_F(NetworkLinuxAdapterTest, DescriptorShortStructuresAndModeFailures, TestSize.Level1) {
    EcmLayout l;
    auto b = Config();
    b.insert(b.begin() + 18, {2, 0x24});
    b[2] = b.size();
    EXPECT_EQ(ParseEcmConfiguration(b.data(), b.size(), 1, false, l), EcmParseResult::VALID);
    b = Config();
    b.insert(b.begin() + 18, {4, 0x24, 6, 0});
    b[2] = b.size();
    EXPECT_EQ(ParseEcmConfiguration(b.data(), b.size(), 1, false, l), EcmParseResult::INVALID);
    b = Config();
    b[31] = 14;
    b[32] = 0;
    EXPECT_EQ(ParseEcmConfiguration(b.data(), b.size(), 1, false, l), EcmParseResult::INVALID);
    b = Config();
    b.insert(b.begin() + 54, {6, 5, 0x84, 2, 64, 0});
    b[2] = b.size();
    EXPECT_EQ(ParseEcmConfiguration(b.data(), b.size(), 1, false, l), EcmParseResult::INVALID);
    auto ntb = Ntb();
    ntb[12] = 0;
    ntb[13] = 64;
    NcmParameters params;
    EXPECT_FALSE(ParseNcmParameters(ntb.data(), 28, 1514, 64, params));
    LinuxNetworkOsAdapter a;
    auto c = Add(a);
    AdapterNetDeviceInfo info{};
    c->ecm.macStringIndex = 1;
    for (int length : {2, 5}) {
        env.ioctl = [&](unsigned long r, void *p) {
            int ret = StandardIoctl(r, p);
            if (r == USBDEVFS_CONTROL) {
                auto q = static_cast<UsbControlRequestData *>(p);
                if (q->value == 0x300) {
                    q->data[0] = length;
                    return 6;
                }
            }
            return ret;
        };
        EXPECT_EQ(a.PrepareEcmOpen(1, c, &info), NETWORK_DDK_PROTOCOL_ERROR);
    }
    c->protocol = 1;
    c->ncmNetworkCapabilities = 2;
    c->ntbFormatsSupported = 1;
    c->ncm.rxMaxSize = c->ncm.deviceInMaxSize;
    EXPECT_EQ(a.SetTxTerminationMode(1, 0), 0);
    AdapterMacResult result;
    uint8_t mac[6] = {};
    c->ncmNetworkCapabilities = 10;
    env.ioctl = [&](unsigned long r, void *p) {
        if (r == USBDEVFS_CONTROL) {
            auto q = static_cast<UsbControlRequestData *>(p);
            if (q->requestCmd == 0x87) {
                q->data[0] = 0xdc;
                q->data[1] = 5;
                return 2;
            }
            if (q->requestCmd == 0x88) {
                errno = EIO;
                return -1;
            }
        }
        return StandardIoctl(r, p);
    };
    EXPECT_EQ(a.ReconfigureMacAddr(1, mac, result), NETWORK_DDK_IO_ERROR);
    env.ioctl = [&](unsigned long r, void *p) {
        if (r == USBDEVFS_CONTROL) {
            auto q = static_cast<UsbControlRequestData *>(p);
            if (q->requestCmd == 0x80) {
                auto raw = Ntb(65536);
                std::copy(raw.begin(), raw.end(), q->data);
                return 28;
            }
            if (q->requestCmd == 0x86)
                return 1;
        }
        return StandardIoctl(r, p);
    };
    EXPECT_EQ(a.InitCdcNcm(1), NETWORK_DDK_PROTOCOL_ERROR);
    auto state = std::make_shared<LinuxNetworkOsAdapter::EcmNotificationState>();
    state->Publish(1, 0);
    int cb = 0;
    state->callback = +[](void *p, const AdapterLinkStateInfo &) { ++*static_cast<int *>(p); };
    state->callbackCtx = &cb;
    state->closing = true;
    state->Publish(0, 0);
    EXPECT_EQ(cb, 0);
}

namespace {
using RndisSession = LinuxNetworkOsAdapter::RndisState;
using RndisContext = LinuxNetworkOsAdapter::DeviceCtx;

// 构造设备侧控制响应，保留请求号以验证主机匹配逻辑。
std::vector<uint8_t> MakeRndisReply(const uint8_t* request)
{
    uint32_t type = RndisRead32(request);
    std::vector<uint8_t> reply(RNDIS_STATUS_HEADER_SIZE);
    if (type == RNDIS_MESSAGE_INITIALIZE) {
        reply.resize(RNDIS_INITIALIZE_CMPLT_SIZE);
        for (auto offset :
             {RNDIS_INIT_MAJOR_VERSION_OFFSET, RNDIS_INIT_DEVICE_FLAGS_OFFSET, RNDIS_INIT_MAX_PACKETS_OFFSET}) {
            RndisWrite32(reply.data() + offset, 1);
        }
        RndisWrite32(reply.data() + RNDIS_INIT_MAX_TRANSFER_OFFSET, 2048);
    } else if (type == RNDIS_MESSAGE_QUERY) {
        uint32_t oid = RndisRead32(request + RNDIS_OID_OFFSET);
        uint32_t length = oid == RNDIS_OID_CURRENT_ADDRESS ? 6 : 4;
        reply.resize(RNDIS_QUERY_CMPLT_SIZE + length);
        RndisWrite32(reply.data() + RNDIS_INFO_LENGTH_OFFSET, length);
        RndisWrite32(reply.data() + RNDIS_INFO_OFFSET_OFFSET, RNDIS_QUERY_CMPLT_SIZE - RNDIS_COMMON_HEADER_SIZE);
        uint32_t value = oid == RNDIS_OID_MAXIMUM_FRAME_SIZE ? 1500 : (oid == RNDIS_OID_MEDIA_STATUS ? 0 : 2);
        RndisWrite32(reply.data() + RNDIS_QUERY_CMPLT_SIZE, value);
    }
    RndisWrite32(reply.data(), type | 0x80000000u);
    RndisWrite32(reply.data() + RNDIS_MESSAGE_LENGTH_OFFSET, reply.size());
    RndisWrite32(reply.data() + RNDIS_REQUEST_ID_OFFSET, RndisRead32(request + RNDIS_REQUEST_ID_OFFSET));
    return reply;
}

// 模拟 usbfs 对通知请求的持有、完成和取消，控制传输沿真实响应线程返回。
struct RndisUsbPeer {
    std::mutex mutex;
    UsbdevfsUrb* pending = nullptr;
    UsbdevfsUrb* ready = nullptr;
    std::vector<uint8_t> reply;
    unsigned halts = 0;

    int Control(UsbControlRequestData& cmd)
    {
        if (cmd.requestType == 0xa1) {
            if (reply.empty()) {
                cmd.data[0] = 0;
                return 1;
            }
            auto count = std::min<size_t>(cmd.length, reply.size());
            std::copy_n(reply.begin(), count, cmd.data);
            reply.clear();
            return count;
        }
        if (RndisRead32(cmd.data) == RNDIS_MESSAGE_HALT) {
            ++halts;
        } else if (pending && pending->buffer_length >= 8) {
            reply = MakeRndisReply(cmd.data);
            ready = pending;
            pending = nullptr;
            ready->actual_length = 8;
            RndisWrite32(static_cast<uint8_t*>(ready->buffer), 1);
        } else {
            errno = EIO;
            return -1;
        }
        return cmd.length;
    }

    int Transfer(unsigned long op, void* arg)
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (op == USBDEVFS_CONTROL) {
            return Control(*static_cast<UsbControlRequestData*>(arg));
        }
        if (op == USBDEVFS_SUBMITURB) {
            pending = static_cast<UsbdevfsUrb*>(arg);
        } else if (op == USBDEVFS_DISCARDURB) {
            ready = static_cast<UsbdevfsUrb*>(arg);
            ready->status = -ENOENT;
            pending = nullptr;
        } else if (op == USBDEVFS_REAPURBNDELAY) {
            if (!ready) {
                errno = EAGAIN;
                return -1;
            }
            *static_cast<UsbdevfsUrb**>(arg) = ready;
            ready = nullptr;
        }
        return 0;
    }
};
}

HWTEST_F(NetworkLinuxAdapterTest, RndisOpenQueriesFiltersAndHalt, TestSize.Level1)
{
    RndisUsbPeer peer;
    LinuxNetworkOsAdapter adapter;
    auto ctx = Add(adapter, NET_PROTO_RNDIS);
    ctx->usbSpeed = 480;
    AdapterNetDeviceInfo info{};
    env.ioctl = [&](auto op, void* arg) { return peer.Transfer(op, arg); };
    int result = adapter.PrepareRndisOpen(1, ctx, &info);
    EXPECT_EQ(result, HDF_SUCCESS);
    if (result == HDF_SUCCESS) {
        EXPECT_EQ(info.maxFrameSize, 1514u);
        EXPECT_EQ(info.maxSegmentSize, 1500u);
        EXPECT_EQ(info.mac[0], 2);
        EXPECT_TRUE(info.notificationSupported);
        EXPECT_EQ(ctx->rndisMulticastCapacity, 2u);
        uint32_t size = 0;
        EXPECT_EQ(adapter.GetMaxRxBufferSize(1, size), 0);
        EXPECT_EQ(size, 65536u);
        EXPECT_EQ(adapter.GetMtu(1, size), 0);
        EXPECT_EQ(size, 1500u);
        EXPECT_EQ(adapter.SetMacAddr(1, ctx->mac), NETWORK_DDK_NOT_SUPPORTED);
        EXPECT_EQ(adapter.SetPacketFilter(1, 0x0c), 0);
        uint8_t group[18] = {1, 0, 0x5e, 0, 0, 1};
        EXPECT_EQ(adapter.SetMulticastFilter(1, group, 1), 0);
        EXPECT_EQ(adapter.SetMulticastFilter(1, nullptr, 0), 0);
        EXPECT_EQ(adapter.SetMulticastFilter(1, group, 3), NETWORK_DDK_INVALID_PARAMETER);
        EXPECT_EQ(adapter.StartDevice(1, NET_PROTO_RNDIS), 0);
        EXPECT_EQ(adapter.StopDevice(1), 0);
    }
    EXPECT_EQ(adapter.CloseDevice(1), 0);
    EXPECT_EQ(peer.halts, 1u);
    EXPECT_EQ(peer.pending, nullptr);
    EXPECT_EQ(peer.ready, nullptr);
    env.ioctl = {};
}

namespace {
// 控制命令边界用例直接注入完成消息，独立覆盖错误状态和异常长度。
class RndisAdapterTest : public NetworkLinuxAdapterTest {
public:
    LinuxNetworkOsAdapter adapter;
    std::shared_ptr<RndisContext> ctx;
    std::shared_ptr<RndisSession> session;
    std::function<void(std::vector<uint8_t>&)> edit;

    void SetUp() override
    {
        NetworkLinuxAdapterTest::SetUp();
        ctx = Add(adapter, NET_PROTO_RNDIS);
        session = std::make_shared<RndisSession>();
        ctx->rndis = session;
        ctx->rndisFrameSize = 1514;
        env.ioctl = [this](auto op, void* arg) {
            if (op != USBDEVFS_CONTROL) {
                return 0;
            }
            auto& cmd = *static_cast<UsbControlRequestData*>(arg);
            auto bytes = MakeRndisReply(cmd.data);
            if (edit) {
                edit(bytes);
            }
            session->MatchResponse(ctx, bytes.data(), bytes.size(), RndisRead32(bytes.data()), bytes.size(), true);
            return static_cast<int>(cmd.length);
        };
    }

    void TearDown() override
    {
        env.ioctl = {};
        adapter.devices_.clear();
        NetworkLinuxAdapterTest::TearDown();
    }
};
}

HWTEST_F(RndisAdapterTest, InitializationAndQueryBounds, TestSize.Level1)
{
    for (auto offset : {RNDIS_INIT_MAJOR_VERSION_OFFSET,
                        RNDIS_INIT_MINOR_VERSION_OFFSET,
                        RNDIS_INIT_DEVICE_FLAGS_OFFSET,
                        RNDIS_INIT_MEDIUM_OFFSET}) {
        edit = [offset](auto& v) { v[offset] ^= 1; };
        EXPECT_EQ(adapter.InitRndis(1), NETWORK_DDK_NOT_SUPPORTED);
    }
    for (auto offset : {RNDIS_INIT_MAX_PACKETS_OFFSET, RNDIS_INIT_MAX_TRANSFER_OFFSET}) {
        edit = [offset](auto& v) { RndisWrite32(v.data() + offset, 0); };
        EXPECT_EQ(adapter.InitRndis(1), NETWORK_DDK_PROTOCOL_ERROR);
    }
    for (uint32_t offset : {0u, 44u, UINT32_MAX}) {
        edit = [offset](auto& v) {
            RndisWrite32(v.data() + RNDIS_INIT_AF_SIZE_OFFSET, 1);
            RndisWrite32(v.data() + RNDIS_INIT_AF_OFFSET_OFFSET, offset);
        };
        EXPECT_EQ(adapter.InitRndis(1), NETWORK_DDK_PROTOCOL_ERROR);
    }
    uint8_t data[4] = {};
    for (uint32_t offset : {0u, 20u, UINT32_MAX}) {
        edit = [offset](auto& v) { RndisWrite32(v.data() + RNDIS_INFO_OFFSET_OFFSET, offset); };
        EXPECT_EQ(adapter.RndisQuery(1, RNDIS_OID_MEDIA_STATUS, data, sizeof(data)), NETWORK_DDK_PROTOCOL_ERROR);
    }
    edit = {};
    EXPECT_EQ(adapter.RndisQuery(1, RNDIS_OID_MEDIA_STATUS, data, 1), NETWORK_DDK_PROTOCOL_ERROR);
}

HWTEST_F(RndisAdapterTest, ControlErrorsAndRequestIdentity, TestSize.Level1)
{
    AdapterErrorDetail detail{};
    EXPECT_FALSE(adapter.GetErrorDetail(1, detail));
    EXPECT_FALSE(adapter.GetErrorDetail(2, detail));
    ctx->rndisXid = UINT32_MAX;
    for (uint32_t status : {RNDIS_STATUS_INVALID_DATA,
                            RNDIS_STATUS_INVALID_LENGTH,
                            RNDIS_STATUS_INVALID_PARAMETER,
                            RNDIS_STATUS_NOT_SUPPORTED,
                            1u}) {
        edit = [status](auto& v) { RndisWrite32(v.data() + RNDIS_STATUS_OFFSET, status); };
        int expected = status == RNDIS_STATUS_NOT_SUPPORTED ?
                           NETWORK_DDK_NOT_SUPPORTED :
                           (status == 1 ? NETWORK_DDK_IO_ERROR : NETWORK_DDK_INVALID_PARAMETER);
        EXPECT_EQ(adapter.SetPacketFilter(1, 0), expected);
        EXPECT_TRUE(adapter.GetErrorDetail(1, detail));
        EXPECT_NE(ctx->rndisXid, 0u);
    }
    edit = [](auto& v) { v.resize(RNDIS_REQUEST_HEADER_SIZE); };
    EXPECT_EQ(adapter.InitRndis(1), NETWORK_DDK_PROTOCOL_ERROR);
    for (int error : {EIO, ENODEV, ETIMEDOUT, ESHUTDOWN}) {
        env.ioctl = [error](auto, auto) {
            errno = error;
            return -1;
        };
        int expected =
            error == EIO ? NETWORK_DDK_IO_ERROR : (error == ETIMEDOUT ? NETWORK_DDK_TIMEOUT : NETWORK_DDK_DISCONNECTED);
        EXPECT_EQ(adapter.InitRndis(1), expected);
        EXPECT_TRUE(adapter.GetErrorDetail(1, detail));
        EXPECT_EQ(detail.nativeError, error);
    }
    session->halting = true;
    EXPECT_EQ(adapter.InitRndis(1), NETWORK_DDK_DEVICE_CLOSED);
    session->controlFailed = true;
    EXPECT_EQ(adapter.InitRndis(1), NETWORK_DDK_IO_ERROR);
}

HWTEST_F(RndisAdapterTest, FrameAndCapacityLimits, TestSize.Level1)
{
    AdapterNetDeviceInfo info{};
    ctx->rndisRawMtu = 1500;
    ctx->rndisMaxTransferSize = 0;
    EXPECT_EQ(adapter.ConfigureRndisFrame(1, ctx, &info), NETWORK_DDK_PROTOCOL_ERROR);
    ctx->rndisMaxTransferSize = 512;
    for (unsigned speed : {12u, 480u, 5000u}) {
        ctx->usbSpeed = speed;
        ASSERT_EQ(adapter.ConfigureRndisFrame(1, ctx, &info), 0);
        EXPECT_EQ(info.maxFrameSize, 467u);
        EXPECT_GE(session->slots, 1u);
    }
    ctx->rndisRawMtu = 0;
    EXPECT_EQ(adapter.ConfigureRndisFrame(1, ctx, &info), NETWORK_DDK_PROTOCOL_ERROR);
    ctx->ecm.outMaxPacket = 0;
    EXPECT_EQ(adapter.ConfigureRndisFrame(1, ctx, &info), NETWORK_DDK_PROTOCOL_ERROR);
    EXPECT_EQ(adapter.SetMulticastFilter(1, nullptr, 0), NETWORK_DDK_NOT_SUPPORTED);
}

HWTEST_F(RndisAdapterTest, SubmitAndCompletePackets, TestSize.Level1)
{
    std::vector<AdapterTxResult> results;
    auto collect = [](void* p, const AdapterTxResult& result) {
        static_cast<std::vector<AdapterTxResult>*>(p)->push_back(result);
    };
    ASSERT_EQ(adapter.SetRndisTxCallback(1, collect, &results), 0);
    std::vector<uint8_t> frame(84, 0x55);
    int native = 0;
    auto submit = [&] { return adapter.SubmitRndisFrame(1, frame.data(), frame.size(), native); };
    EXPECT_EQ(submit(), NETWORK_DDK_DEVICE_CLOSED);
    ASSERT_EQ(adapter.StartDevice(1, NET_PROTO_RNDIS), 0);
    for (int status : {0, -EIO, -ENOENT, -ECONNRESET}) {
        ASSERT_EQ(submit(), 0);
        EXPECT_EQ(submit(), NETWORK_DDK_DEVICE_BUSY);
        std::unique_lock<std::mutex> lock(session->mutex);
        ASSERT_EQ(session->tx.size(), 1u);
        auto& tx = *session->tx.begin()->second;
        ASSERT_EQ(tx.wire.size(), 129u);
        EXPECT_EQ(tx.wire.back(), 0);
        EXPECT_EQ(RndisRead32(tx.wire.data() + 4), 128u);
        EXPECT_EQ(RndisRead32(tx.wire.data() + 12), frame.size());
        EXPECT_TRUE(std::equal(frame.begin(), frame.end(), tx.wire.begin() + RNDIS_PACKET_HEADER_SIZE));
        if (status == -ENOENT) {
            tx.cancel = 1;
        } else if (status == -ECONNRESET) {
            tx.deadline = RndisSession::Clock::now();
        }
        session->CancelExpiredTransfers(ctx);
        tx.urb.status = status;
        tx.urb.actual_length = status ? 0 : tx.urb.buffer_length;
        session->CompleteTransmit(ctx, &tx.urb, lock);
        ASSERT_FALSE(results.empty());
        EXPECT_EQ(results.back().frameBytes, frame.size());
        EXPECT_EQ(results.back().stopCancelled, status == -ENOENT);
        EXPECT_EQ(session->reserved, 0u);
    }
    ASSERT_EQ(results.size(), 4u);
    EXPECT_EQ(results[0].errorCode, 0);
    EXPECT_EQ(results[1].nativeError, EIO);
    EXPECT_EQ(results[3].errorCode, NETWORK_DDK_TIMEOUT);
    EXPECT_EQ(adapter.SetRndisTxCallback(1, nullptr, nullptr), 0);
}

HWTEST_F(RndisAdapterTest, SubmitFailureRestoresSlots, TestSize.Level1)
{
    uint8_t data[1515] = {};
    int native = 0;
    EXPECT_EQ(adapter.SetRndisTxCallback(2, nullptr, nullptr), NETWORK_DDK_NOT_SUPPORTED);
    EXPECT_EQ(adapter.SubmitRndisFrame(2, data, 60, native), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(adapter.SubmitRndisFrame(1, nullptr, 60, native), NETWORK_DDK_INVALID_PARAMETER);
    for (auto len : {13u, 1515u}) {
        EXPECT_EQ(adapter.SubmitRndisFrame(1, data, len, native), NETWORK_DDK_INVALID_PARAMETER);
    }
    ASSERT_EQ(adapter.StartDevice(1, NET_PROTO_RNDIS), 0);
    env.ioctl = [](auto, auto) {
        errno = ENODEV;
        return -1;
    };
    EXPECT_EQ(adapter.SubmitRndisFrame(1, data, 60, native), NETWORK_DDK_DISCONNECTED);
    EXPECT_EQ(native, ENODEV);
    EXPECT_EQ(session->reserved, 0u);
    EXPECT_TRUE(session->tx.empty());
    session->completionFailed = true;
    EXPECT_EQ(adapter.SubmitRndisFrame(1, data, 60, native), NETWORK_DDK_IO_ERROR);
    EXPECT_EQ(adapter.StopDevice(1), 0);
    EXPECT_EQ(adapter.StartDevice(1, NET_PROTO_RNDIS), NETWORK_DDK_IO_ERROR);
}

HWTEST_F(RndisAdapterTest, MediaIndicationAndKeepalive, TestSize.Level1)
{
    uint8_t msg[RNDIS_INDICATE_HEADER_SIZE + 4] = {};
    for (auto status : {RNDIS_STATUS_MEDIA_CONNECTED, RNDIS_STATUS_MEDIA_DISCONNECTED}) {
        RndisWrite32(msg + 8, status);
        session->ProcessIndication(ctx, msg, sizeof(msg), true);
        EXPECT_EQ(session->snapshot.linkState,
                  status == RNDIS_STATUS_MEDIA_CONNECTED ? DEVICE_LINK_CONNECTED : DEVICE_LINK_DISCONNECTED);
    }
    auto revision = session->linkRevision;
    RndisWrite32(msg + 12, 4);
    for (uint32_t offset : {0u, 16u, UINT32_MAX}) {
        RndisWrite32(msg + 16, offset);
        session->ProcessIndication(ctx, msg, sizeof(msg), true);
    }
    session->ProcessIndication(ctx, msg, 8, true);
    session->ProcessIndication(ctx, msg, sizeof(msg), false);
    EXPECT_EQ(session->linkRevision, revision);
    RndisWrite32(msg + 16, RNDIS_INDICATE_HEADER_SIZE - RNDIS_COMMON_HEADER_SIZE);
    RndisWrite32(msg + 8, RNDIS_STATUS_MEDIA_CONNECTED);
    session->ProcessIndication(ctx, msg, sizeof(msg), true);
    EXPECT_EQ(session->snapshot.linkState, DEVICE_LINK_CONNECTED);
    RndisWrite32(msg + 8, 7);
    std::unique_lock<std::mutex> lock(session->mutex);
    int replies = 0;
    env.ioctl = [&](auto, void* arg) {
        auto& cmd = *static_cast<UsbControlRequestData*>(arg);
        EXPECT_EQ(RndisRead32(cmd.data), RNDIS_KEEPALIVE_CMPLT);
        EXPECT_EQ(RndisRead32(cmd.data + 8), 7u);
        return ++replies == 1 ? static_cast<int>(cmd.length) : 0;
    };
    for (unsigned size : {8u, 12u, 12u}) {
        session->ReplyKeepalive(ctx, msg, size, true, lock);
    }
    EXPECT_EQ(replies, 2);
    env.ioctl = [](auto, auto) {
        errno = EIO;
        return -1;
    };
    session->ReplyKeepalive(ctx, msg, sizeof(msg), true, lock);
    session->ReplyKeepalive(ctx, msg, sizeof(msg), false, lock);
    lock.unlock();
    AdapterErrorDetail error{};
    EXPECT_TRUE(adapter.GetErrorDetail(1, error));
}

HWTEST_F(RndisAdapterTest, InvalidNotificationStopsControl, TestSize.Level1)
{
    session->notification.resize(8);
    auto& urb = session->notify;
    for (auto size : {0, 8}) {
        urb.actual_length = size;
        session->CompleteNotification(ctx, &urb);
        EXPECT_TRUE(session->notifyPending);
        EXPECT_FALSE(session->pendingResponse);
    }
    RndisWrite32(session->notification.data(), 1);
    RndisWrite32(session->notification.data() + 4, 1);
    urb.actual_length = 8;
    session->CompleteNotification(ctx, &urb);
    EXPECT_FALSE(session->pendingResponse);
    urb.actual_length = 9;
    session->CompleteNotification(ctx, &urb);
    EXPECT_TRUE(session->controlFailed);
    EXPECT_FALSE(session->notifyPending);
    EXPECT_EQ(session->controlCode, NETWORK_DDK_PROTOCOL_ERROR);
}

HWTEST_F(RndisAdapterTest, TransportReapAndCancelFailures, TestSize.Level1)
{
    std::unique_lock<std::mutex> lock(session->mutex);
    int calls = 0;
    env.ioctl = [&](auto, auto) {
        errno = ++calls == 1 ? EINTR : ENODEV;
        return -1;
    };
    session->ReapCompletions(ctx, lock);
    EXPECT_EQ(calls, 2);
    EXPECT_TRUE(session->completionFailed);
    EXPECT_EQ(session->reclaimCode, NETWORK_DDK_DISCONNECTED);
    session->notifyPending = true;
    session->CancelExpiredTransfers(ctx);
    EXPECT_FALSE(session->notifyCancelIssued);
    env.ioctl = [](auto, auto) {
        errno = EINVAL;
        return -1;
    };
    session->CancelExpiredTransfers(ctx);
    EXPECT_TRUE(session->notifyCancelIssued);
}

HWTEST_F(RndisAdapterTest, MatchOnlyCurrentRequestAndValidateReplySize, TestSize.Level1)
{
    uint8_t request[RNDIS_INITIALIZE_SIZE] = {};
    uint8_t reply[RNDIS_INITIALIZE_CMPLT_SIZE] = {};
    int32_t length = 0;
    RndisWrite32(request, RNDIS_MESSAGE_INITIALIZE);
    auto command = [&](int fd, uint8_t* p, uint32_t size, uint8_t* out) {
        return adapter.RndisCommand(fd, p, size, RNDIS_INITIALIZE_CMPLT, out, 1, length);
    };
    EXPECT_EQ(command(2, request, sizeof(request), reply), NETWORK_DDK_DEVICE_NOT_FOUND);
    EXPECT_EQ(command(1, nullptr, sizeof(request), reply), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(command(1, request, 11, reply), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(command(1, request, sizeof(request), nullptr), NETWORK_DDK_INVALID_PARAMETER);
    EXPECT_EQ(command(1, request, sizeof(request), reply), NETWORK_DDK_PROTOCOL_ERROR);
    auto waiter = std::make_shared<RndisSession::Waiter>();
    waiter->type = RNDIS_INITIALIZE_CMPLT;
    waiter->id = 1;
    session->waiter = waiter;
    session->MatchResponse(ctx, reply, 8, waiter->type, sizeof(reply), true);
    session->MatchResponse(ctx, reply, sizeof(reply), RNDIS_QUERY_CMPLT, sizeof(reply), true);
    session->MatchResponse(ctx, reply, sizeof(reply), waiter->type, sizeof(reply), true);
    EXPECT_FALSE(waiter->done);
    RndisWrite32(reply + RNDIS_REQUEST_ID_OFFSET, waiter->id);
    session->MatchResponse(ctx, reply, sizeof(reply), waiter->type, sizeof(reply), false);
    session->MatchResponse(ctx, reply, sizeof(reply), waiter->type, sizeof(reply), true);
    EXPECT_TRUE(waiter->done);
    EXPECT_EQ(waiter->result, NETWORK_DDK_PROTOCOL_ERROR);
    waiter->done = false;
    auto now = RndisSession::Clock::now();
    EXPECT_EQ(session->FinishCommand(ctx, waiter, now, 0, 0, request, sizeof(request), reply, sizeof(reply), length),
              NETWORK_DDK_TIMEOUT);
    EXPECT_FALSE(session->waiter);
}

HWTEST_F(RndisAdapterTest, RequiredQueriesAndOptionalMediaStatus, TestSize.Level1)
{
    AdapterNetDeviceInfo info{};
    for (int failAt = 1; failAt <= 5; ++failAt) {
        int step = 0;
        edit = [&](auto& v) {
            if (++step == failAt) {
                RndisWrite32(v.data() + RNDIS_STATUS_OFFSET, RNDIS_STATUS_NOT_SUPPORTED);
            }
        };
        EXPECT_EQ(adapter.QueryRndisOpenParameters(1, ctx, &info),
                  failAt == 5 ? HDF_SUCCESS : NETWORK_DDK_NOT_SUPPORTED);
        EXPECT_EQ(step, failAt);
        edit = {};
    }
    unsigned events = 0;
    auto callback = [](void* arg, const AdapterLinkStateInfo&) { ++*static_cast<unsigned*>(arg); };
    EXPECT_EQ(adapter.SetEcmLinkCallback(1, callback, &events), 0);
    for (uint8_t media : {1, 0, 2}) {
        edit = [media](auto& v) { v.at(RNDIS_QUERY_CMPLT_SIZE) = media; };
        adapter.RndisDoQueryMediaStatus(1);
    }
    AdapterLinkStateInfo link{};
    EXPECT_EQ(adapter.GetEcmLinkState(1, link), 0);
    EXPECT_EQ(link.linkState, DEVICE_LINK_CONNECTED);
    EXPECT_EQ(events, 3u);
    EXPECT_EQ(adapter.SetEcmLinkCallback(1, nullptr, nullptr), 0);
    for (uint32_t count : {0u, 1u}) {
        ctx->rndisMulticastCapacity = count;
        uint32_t caps = 0;
        EXPECT_EQ(adapter.QueryCapabilities(1, NET_PROTO_RNDIS, caps), 0);
        EXPECT_NE(caps & NETWORK_CAP_PACKET_FILTER, 0u);
        EXPECT_EQ((caps & NETWORK_CAP_MULTICAST_FILTER) != 0, count != 0);
    }
}

HWTEST_F(RndisAdapterTest, NotificationAndPollingFaults, TestSize.Level1)
{
    for (int status : {-ETIMEDOUT, 0, -ENODEV}) {
        ctx->rndis = std::make_shared<RndisSession>();
        auto& state = *ctx->rndis;
        state.notification.resize(8);
        RndisWrite32(state.notification.data(), 1);
        state.notify.status = status;
        state.notify.actual_length = 8;
        env.ioctl = [](auto, auto) {
            errno = EIO;
            return -1;
        };
        state.CompleteNotification(ctx, &state.notify);
        EXPECT_TRUE(state.controlFailed);
        EXPECT_FALSE(state.pendingResponse);
        EXPECT_FALSE(state.notifyPending);
    }
    ctx->rndis = session;
    std::unique_lock<std::mutex> lock(session->mutex);
    env.poll = [](auto, auto, auto) {
        errno = EINTR;
        return -1;
    };
    EXPECT_TRUE(session->WaitForCompletions(ctx, lock, 0));
    env.poll = [](auto, auto, auto) {
        errno = EIO;
        return -1;
    };
    EXPECT_FALSE(session->WaitForCompletions(ctx, lock, 0));
    EXPECT_TRUE(session->completionFailed);
    EXPECT_FALSE(session->WaitForCompletions(ctx, lock, 0));
}

HWTEST_F(RndisAdapterTest, ControlReadAndStaleSubmission, TestSize.Level1)
{
    uint8_t buf[RNDIS_INITIALIZE_SIZE] = {};
    int native = 0;
    bool aborted = false;
    auto deadline = RndisSession::Clock::now();
    EXPECT_EQ(session->SendCommand(ctx, buf, sizeof(buf), deadline, native, aborted), NETWORK_DDK_TIMEOUT);
    deadline += std::chrono::seconds(1);
    session->closing = true;
    EXPECT_EQ(session->SendCommand(ctx, buf, sizeof(buf), deadline, native, aborted), NETWORK_DDK_DEVICE_CLOSED);
    EXPECT_TRUE(aborted);
    session->closing = false;
    env.ioctl = [](auto, auto) {
        errno = ENODEV;
        return -1;
    };
    std::unique_lock<std::mutex> lock(session->mutex);
    EXPECT_EQ(session->ReadResponse(ctx, buf, sizeof(buf), native, lock), -1);
    EXPECT_TRUE(session->controlFailed);
    EXPECT_EQ(session->ReadResponse(ctx, buf, sizeof(buf), native, lock), 0);
    lock.unlock();
    EXPECT_EQ(session->SendCommand(ctx, buf, sizeof(buf), deadline, native, aborted), NETWORK_DDK_DISCONNECTED);
    EXPECT_EQ(adapter.StopRndis(ctx, true), 0);
}

HWTEST_F(RndisAdapterTest, CancelFailureKeepsOwnershipUntilReap, TestSize.Level1)
{
    uint8_t frame[60] = {};
    int native = 0;
    ASSERT_EQ(adapter.StartDevice(1, NET_PROTO_RNDIS), 0);
    ASSERT_EQ(adapter.SubmitRndisFrame(1, frame, sizeof(frame), native), 0);
    ASSERT_EQ(session->tx.size(), 1u);
    auto& tx = *session->tx.begin()->second;
    tx.cancel = 1;
    env.ioctl = [](auto, auto) {
        errno = EIO;
        return -1;
    };
    session->CancelExpiredTransfers(ctx);
    EXPECT_EQ(session->reclaimCode, NETWORK_DDK_IO_ERROR);
    EXPECT_FALSE(tx.cancelIssued);
    EXPECT_EQ(session->reserved, 1u);
    env.ioctl = [](auto, auto) {
        errno = EINVAL;
        return -1;
    };
    session->CancelExpiredTransfers(ctx);
    EXPECT_TRUE(tx.cancelIssued);
    auto* urb = &tx.urb;
    env.ioctl = [&](auto, void* arg) {
        if (urb) {
            *static_cast<UsbdevfsUrb**>(arg) = urb;
            urb = nullptr;
            return 0;
        }
        errno = EAGAIN;
        return -1;
    };
    std::unique_lock<std::mutex> lock(session->mutex);
    session->ReapCompletions(ctx, lock);
    EXPECT_EQ(session->reserved, 0u);
    EXPECT_TRUE(session->tx.empty());
    UsbdevfsUrb unknown{};
    session->CompleteTransmit(ctx, &unknown, lock);
    EXPECT_TRUE(session->completionFailed);
}

HWTEST_F(RndisAdapterTest, ResponseLoopDispatchesIndicationAndKeepalive, TestSize.Level1)
{
    int reads = 0;
    int replies = 0;
    env.ioctl = [&](auto, void* arg) {
        auto& cmd = *static_cast<UsbControlRequestData*>(arg);
        if (cmd.requestType == 0x21) {
            EXPECT_EQ(RndisRead32(cmd.data), RNDIS_KEEPALIVE_CMPLT);
            ++replies;
            return static_cast<int>(cmd.length);
        }
        std::fill_n(cmd.data, RNDIS_INDICATE_HEADER_SIZE, 0);
        if (++reads == 1) {
            return 2;
        }
        if (reads > 3) {
            std::lock_guard<std::mutex> lock(session->mutex);
            session->responseQuit = true;
            return 0;
        }
        RndisWrite32(cmd.data, reads == 2 ? RNDIS_MESSAGE_INDICATE : RNDIS_MESSAGE_KEEPALIVE);
        RndisWrite32(cmd.data + 4, RNDIS_INDICATE_HEADER_SIZE);
        RndisWrite32(cmd.data + 8, RNDIS_STATUS_MEDIA_CONNECTED);
        return static_cast<int>(RNDIS_INDICATE_HEADER_SIZE);
    };
    session->pendingResponse = true;
    adapter.RndisResponseLoop(ctx);
    EXPECT_EQ(reads, 4);
    EXPECT_EQ(replies, 1);
    EXPECT_EQ(session->snapshot.linkState, DEVICE_LINK_CONNECTED);
}

HWTEST_F(RndisAdapterTest, OpenTransportFailures, TestSize.Level1)
{
    EXPECT_EQ(DetectProtocol(0xe0, 1, 3), NET_PROTO_RNDIS);
    EXPECT_EQ(DetectProtocol(0xe0, 1, 0), 255u);
    EXPECT_EQ(DetectProtocol(0xe0, 0, 3), 255u);
    ctx->rndis.reset();
    EXPECT_EQ(adapter.StartDevice(1, NET_PROTO_RNDIS), NETWORK_DDK_DEVICE_CLOSED);
    EXPECT_EQ(adapter.StopDevice(1), 0);
    AdapterNetDeviceInfo info{};
    for (unsigned long fail : std::vector<unsigned long>{USBDEVFS_SETINTERFACE, USBDEVFS_SUBMITURB}) {
        env.ioctl = [fail](unsigned long op, auto) {
            if (op == fail) {
                errno = ENODEV;
                return -1;
            }
            if (op == USBDEVFS_REAPURBNDELAY) {
                errno = EAGAIN;
                return -1;
            }
            return 0;
        };
        EXPECT_EQ(adapter.PrepareRndisOpen(1, ctx, &info), NETWORK_DDK_DISCONNECTED);
        EXPECT_EQ(adapter.StopRndis(ctx, true), 0);
    }
    env.eventResult = -1;
    EXPECT_NE(adapter.PrepareRndisOpen(1, ctx, &info), 0);
    EXPECT_EQ(adapter.StopRndis(ctx, true), 0);
}

HWTEST_F(RndisAdapterTest, StopRetainsFailedDiscardUntilRetry, TestSize.Level1)
{
    uint8_t data[60] = {};
    int native = 0;
    session->slots = 2;
    ASSERT_EQ(adapter.StartDevice(1, NET_PROTO_RNDIS), 0);
    ASSERT_EQ(adapter.SubmitRndisFrame(1, data, sizeof(data), native), 0);
    ASSERT_EQ(adapter.SubmitRndisFrame(1, data, sizeof(data), native), 0);
    ASSERT_EQ(session->tx.size(), 2u);
    session->tx.begin()->second->cancel = 2;
    env.ioctl = [](auto op, auto) {
        errno = op == USBDEVFS_DISCARDURB ? EIO : EAGAIN;
        return -1;
    };
    session->completion = std::thread(LinuxNetworkOsAdapter::RndisCompletionLoop, ctx);
    EXPECT_EQ(adapter.StopDevice(1), NETWORK_DDK_IO_ERROR);
    EXPECT_EQ(adapter.StartDevice(1, NET_PROTO_RNDIS), NETWORK_DDK_IO_ERROR);
    {
        std::unique_lock<std::mutex> lock(session->mutex);
        EXPECT_EQ(session->reserved, 2u);
        EXPECT_EQ(session->tx.begin()->second->cancel, 2);
        EXPECT_EQ(session->tx.rbegin()->second->cancel, 1);
        for (unsigned i = 0; i < 2 && !session->tx.empty(); ++i) {
            auto* urb = session->tx.begin()->first;
            urb->status = -ENOENT;
            session->CompleteTransmit(ctx, urb, lock);
        }
    }
    EXPECT_EQ(adapter.StopDevice(1), 0);
    session->initialized = true;
    EXPECT_EQ(adapter.StopRndis(ctx, true), 0);
    EXPECT_FALSE(session->completion.joinable());
}

HWTEST_F(RndisAdapterTest, RejectStoppedAndMalformedControl, TestSize.Level1)
{
    for (auto flag : {&RndisSession::closing, &RndisSession::halting, &RndisSession::stopping}) {
        session.get()->*flag = true;
        EXPECT_EQ(adapter.StartDevice(1, NET_PROTO_RNDIS), NETWORK_DDK_IO_ERROR);
        session.get()->*flag = false;
    }
    session->accepting = true;
    session->closing = true;
    EXPECT_EQ(session->ReserveTransmit(true), NETWORK_DDK_DEVICE_CLOSED);
    session->closing = false;
    session->stopping = true;
    EXPECT_EQ(session->ReserveTransmit(true), NETWORK_DDK_DEVICE_CLOSED);
    session->stopping = false;
    session->accepting = false;
    EXPECT_EQ(session->ReserveTransmit(true), NETWORK_DDK_DEVICE_CLOSED);
    env.ioctl = [](auto, auto) { return 1; };
    EXPECT_EQ(adapter.InitRndis(1), NETWORK_DDK_IO_ERROR);
    session->controlFailed = true;
    ctx->rndisRawMtu = 1500;
    ctx->rndisMaxTransferSize = 2048;
    AdapterNetDeviceInfo info{};
    EXPECT_EQ(adapter.ConfigureRndisFrame(1, ctx, &info), NETWORK_DDK_IO_ERROR);
}

HWTEST_F(RndisAdapterTest, NewIndicationOverridesEarlierMediaQuery, TestSize.Level1)
{
    edit = [&](auto&) { session->Publish(DEVICE_LINK_DISCONNECTED, ADAPTER_MONITOR_RUNNING); };
    adapter.RndisDoQueryMediaStatus(1);
    EXPECT_EQ(session->snapshot.linkState, DEVICE_LINK_DISCONNECTED);
    edit = [&](auto&) { session->controlFailed = true; };
    adapter.RndisDoQueryMediaStatus(1);
    EXPECT_EQ(session->snapshot.linkState, DEVICE_LINK_DISCONNECTED);
}

HWTEST_F(RndisAdapterTest, NotificationAfterShutdownCannotRearm, TestSize.Level1)
{
    auto& urb = session->notify;
    session->notification.resize(8);
    RndisWrite32(session->notification.data(), 1);
    urb.actual_length = 8;
    for (auto flag : {&RndisSession::closing, &RndisSession::controlFailed}) {
        session.get()->*flag = true;
        session->CompleteNotification(ctx, &urb);
        EXPECT_FALSE(session->notifyPending);
        EXPECT_FALSE(session->pendingResponse);
        session.get()->*flag = false;
    }
    urb.actual_length = -1;
    session->CompleteNotification(ctx, &urb);
    EXPECT_TRUE(session->controlFailed);
    EXPECT_EQ(session->controlCode, NETWORK_DDK_PROTOCOL_ERROR);
}

HWTEST_F(RndisAdapterTest, CancelAndShortWriteAreDistinct, TestSize.Level1)
{
    uint8_t data[60] = {};
    int native = 0;
    ASSERT_EQ(adapter.StartDevice(1, NET_PROTO_RNDIS), 0);
    AdapterTxResult result{};
    auto collect = [](void* arg, const AdapterTxResult& tx) { *static_cast<AdapterTxResult*>(arg) = tx; };
    ASSERT_EQ(adapter.SetRndisTxCallback(1, collect, &result), 0);
    for (int status : {0, -ENOENT, -ECONNRESET, -EIO}) {
        ASSERT_EQ(adapter.SubmitRndisFrame(1, data, sizeof(data), native), 0);
        std::unique_lock<std::mutex> lock(session->mutex);
        auto& tx = *session->tx.begin()->second;
        tx.cancel = status == -ECONNRESET ? 1 : 2;
        tx.urb.status = status;
        tx.urb.actual_length = tx.urb.buffer_length - 1;
        session->CompleteTransmit(ctx, &tx.urb, lock);
        EXPECT_EQ(result.stopCancelled, status == -ECONNRESET);
        if (result.stopCancelled) {
            EXPECT_EQ(result.nativeError, ECONNRESET);
        } else {
            EXPECT_EQ(result.errorCode, status == -ENOENT ? NETWORK_DDK_TIMEOUT : NETWORK_DDK_IO_ERROR);
        }
    }
    EXPECT_EQ(adapter.SetRndisTxCallback(1, nullptr, nullptr), 0);
}

// 即使设备声明地址能力，Open 也保持描述符地址，不查询设备工作地址。
HWTEST_F(NetworkLinuxAdapterTest, NcmOpenPreservesDescriptorAddress, TestSize.Level1)
{
    LinuxNetworkOsAdapter adapter;
    auto ctx = Add(adapter, NET_PROTO_CDC_NCM);
    ctx->ncmNetworkCapabilities = NCM_CAP_NETWORK_ADDRESS;
    ctx->ecm.macStringIndex = 1;
    unsigned queries = 0;
    env.ioctl = [&](auto op, void *arg) {
        if (op == USBDEVFS_CONTROL &&
            static_cast<UsbControlRequestData *>(arg)->requestCmd == NCM_GET_NET_ADDRESS) {
            ++queries;
            auto *data = static_cast<UsbControlRequestData *>(arg)->data;
            uint8_t wrong[6] = {0x3c, 0xab, 0x72, 0x84, 0, 0};
            std::copy_n(wrong, sizeof(wrong), data);
            return 6;
        }
        return StandardIoctl(op, arg);
    };
    AdapterNetDeviceInfo info{};
    ASSERT_EQ(adapter.PrepareEcmOpen(1, ctx, &info), 0);
    const std::vector<uint8_t> expected = {2, 0xab, 0x12, 0x34, 0x56, 0x78};
    EXPECT_EQ(queries, 0u);
    EXPECT_TRUE(std::equal(expected.begin(), expected.end(), ctx->mac));
    EXPECT_TRUE(std::equal(expected.begin(), expected.end(), info.mac));
    uint8_t mac[6] = {};
    EXPECT_EQ(adapter.GetMacAddr(1, mac), 0);
    EXPECT_TRUE(std::equal(expected.begin(), expected.end(), mac));
    EXPECT_EQ(adapter.CloseDevice(1), 0);
}
