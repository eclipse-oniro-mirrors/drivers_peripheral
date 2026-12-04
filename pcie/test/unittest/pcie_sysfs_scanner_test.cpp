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

#include <gtest/gtest.h>

#include <string>
#include <unistd.h>
#include <vector>

#include "hdf_base.h"
#include "pcie_sysfs_scanner.h"
#include "common/pcie_ut_common.h"

namespace OHOS {
namespace HDI {
namespace Pcie {
namespace Driver {
using namespace testing::ext;

namespace {
void BuildDevice(const std::string &devicePath, const std::string &vendor, const std::string &device,
    const std::string &classCode, const std::string &modalias)
{
    if (!MakeDir(devicePath)) {
        return;
    }
    WriteTextFile(devicePath + "/vendor", vendor);
    WriteTextFile(devicePath + "/device", device);
    WriteTextFile(devicePath + "/class", classCode);
    WriteTextFile(devicePath + "/modalias", modalias);
}
} // namespace

class PcieSysfsScannerTest : public testing::Test {
public:
    void SetUp() override {}
    void TearDown() override {}
};

HWTEST_F(PcieSysfsScannerTest, ScanOpenDirFailedTest, TestSize.Level1)
{
    PcieSysfsScanner scanner("/definitely/not/exist/pcie");
    std::vector<PcieDeviceInfo> devices;
    int32_t ret = scanner.Scan(devices);
    EXPECT_EQ(ret, HDF_FAILURE);
    EXPECT_TRUE(devices.empty());
}

HWTEST_F(PcieSysfsScannerTest, ScanEmptyTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    ASSERT_TRUE(MakeDir(tempDir.Path() + "/devices"));

    PcieSysfsScanner scanner(tempDir.Path());
    std::vector<PcieDeviceInfo> devices;
    int32_t ret = scanner.Scan(devices);
    EXPECT_EQ(ret, HDF_SUCCESS);
    EXPECT_TRUE(devices.empty());
}

HWTEST_F(PcieSysfsScannerTest, ScanDevicesTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    std::string devicesRoot = tempDir.Path() + "/devices";
    ASSERT_TRUE(MakeDir(devicesRoot));
    BuildDevice(devicesRoot + "/0000:01:00.0", "0x10EC", "0x8168", "0x020000", "pci:v000010ECd00008168");
    BuildDevice(devicesRoot + "/0000:02:00.0", "0x8086", "0x15b7", "0x0c0320", "pci:v00008086d000015b7");

    PcieSysfsScanner scanner(tempDir.Path());
    std::vector<PcieDeviceInfo> devices;
    int32_t ret = scanner.Scan(devices);
    EXPECT_EQ(ret, HDF_SUCCESS);
    ASSERT_EQ(devices.size(), 2u);
    EXPECT_EQ(devices[0].boardId, "0000:01:00.0");
    EXPECT_EQ(devices[0].vendorId, "0x10EC");
    EXPECT_EQ(devices[0].deviceId, "0x8168");
    EXPECT_EQ(devices[0].classCode, "0x020000");
    EXPECT_EQ(devices[0].modalias, "pci:v000010ECd00008168");
    EXPECT_TRUE(devices[0].isModaliasValid);
    EXPECT_TRUE(devices[0].boundDriver.empty());
}

HWTEST_F(PcieSysfsScannerTest, ScanBoundDriverTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    std::string devicesRoot = tempDir.Path() + "/devices";
    ASSERT_TRUE(MakeDir(devicesRoot));
    std::string devicePath = devicesRoot + "/0000:01:00.0";
    BuildDevice(devicePath, "0x10EC", "0x8168", "0x020000", "pci:v000010ECd00008168");

    std::string driverTarget = devicePath + "/r8169_driver";
    ASSERT_TRUE(MakeDir(driverTarget));
    ASSERT_EQ(symlink(driverTarget.c_str(), (devicePath + "/driver").c_str()), 0);

    PcieSysfsScanner scanner(tempDir.Path());
    std::vector<PcieDeviceInfo> devices;
    int32_t ret = scanner.Scan(devices);
    EXPECT_EQ(ret, HDF_SUCCESS);
    ASSERT_EQ(devices.size(), 1u);
    EXPECT_EQ(devices[0].boundDriver, "r8169_driver");
}

HWTEST_F(PcieSysfsScannerTest, ScanPartialInfoTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    std::string devicesRoot = tempDir.Path() + "/devices";
    ASSERT_TRUE(MakeDir(devicesRoot));
    std::string devicePath = devicesRoot + "/0000:01:00.0";
    ASSERT_TRUE(MakeDir(devicePath));
    WriteTextFile(devicePath + "/vendor", "0x10EC");

    PcieSysfsScanner scanner(tempDir.Path());
    std::vector<PcieDeviceInfo> devices;
    int32_t ret = scanner.Scan(devices);
    EXPECT_EQ(ret, HDF_SUCCESS);
    ASSERT_EQ(devices.size(), 1u);
    EXPECT_FALSE(devices[0].isModaliasValid);
    EXPECT_EQ(devices[0].vendorId, "0x10EC");
    EXPECT_TRUE(devices[0].deviceId.empty());
    EXPECT_TRUE(devices[0].modalias.empty());
}

HWTEST_F(PcieSysfsScannerTest, ScanMissingModaliasTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    std::string devicesRoot = tempDir.Path() + "/devices";
    ASSERT_TRUE(MakeDir(devicesRoot));
    std::string devicePath = devicesRoot + "/0000:01:00.0";
    ASSERT_TRUE(MakeDir(devicePath));
    WriteTextFile(devicePath + "/vendor", "0x10EC");
    WriteTextFile(devicePath + "/device", "0x8168");

    PcieSysfsScanner scanner(tempDir.Path());
    std::vector<PcieDeviceInfo> devices;
    int32_t ret = scanner.Scan(devices);
    EXPECT_EQ(ret, HDF_SUCCESS);
    ASSERT_EQ(devices.size(), 1u);
    EXPECT_FALSE(devices[0].isModaliasValid);
    EXPECT_EQ(devices[0].vendorId, "0x10EC");
    EXPECT_EQ(devices[0].deviceId, "0x8168");
    EXPECT_TRUE(devices[0].modalias.empty());
}

HWTEST_F(PcieSysfsScannerTest, ScanSkipNonDirTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    std::string devicesRoot = tempDir.Path() + "/devices";
    ASSERT_TRUE(MakeDir(devicesRoot));
    WriteTextFile(devicesRoot + "/not_a_dir", "junk");
    std::string devicePath = devicesRoot + "/0000:01:00.0";
    BuildDevice(devicePath, "0x10EC", "0x8168", "0x020000", "pci:v000010ECd00008168");

    PcieSysfsScanner scanner(tempDir.Path());
    std::vector<PcieDeviceInfo> devices;
    int32_t ret = scanner.Scan(devices);
    EXPECT_EQ(ret, HDF_SUCCESS);
    ASSERT_EQ(devices.size(), 1u);
    EXPECT_EQ(devices[0].boardId, "0000:01:00.0");
}

HWTEST_F(PcieSysfsScannerTest, ScanTrimWhitespaceTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    std::string devicesRoot = tempDir.Path() + "/devices";
    ASSERT_TRUE(MakeDir(devicesRoot));
    std::string devicePath = devicesRoot + "/0000:01:00.0";
    ASSERT_TRUE(MakeDir(devicePath));
    WriteTextFile(devicePath + "/vendor", " 0x10EC \n");
    WriteTextFile(devicePath + "/device", "\t0x8168\n");
    WriteTextFile(devicePath + "/class", "0x020000");
    WriteTextFile(devicePath + "/modalias", "pci:v000010ECd00008168");

    PcieSysfsScanner scanner(tempDir.Path());
    std::vector<PcieDeviceInfo> devices;
    int32_t ret = scanner.Scan(devices);
    EXPECT_EQ(ret, HDF_SUCCESS);
    ASSERT_EQ(devices.size(), 1u);
    EXPECT_EQ(devices[0].vendorId, "0x10EC");
    EXPECT_EQ(devices[0].deviceId, "0x8168");
}

} // namespace Driver
} // namespace Pcie
} // namespace HDI
} // namespace OHOS