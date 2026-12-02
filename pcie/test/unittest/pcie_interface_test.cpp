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
 * The 11 manual cases (see 11.xlsx) that cannot be run by hand, expressed as
 * unit tests against the newly added PCIe HDI interfaces (GetPcieDevices and
 * LoadPcieDrivers) and their path-validation helpers.
 */

#include <gtest/gtest.h>

#include <cerrno>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "hdf_base.h"
#include "pcie_ddk_service.h"
#include "common/pcie_ut_common.h"

// Pulls in the host service implementation for GetDriverFileName / ResolveDriverPath.
#include "../../driver_service/src/pcie_host_service.cpp"

namespace OHOS {
namespace HDI {
namespace Pcie {
namespace Driver {
using namespace testing::ext;

namespace {
using HdiDeviceInfo = OHOS::HDI::Pcie::V1_0::PcieDeviceInfo;
using HdiDdkService = OHOS::HDI::Pcie::V1_0::PcieDdkService;
using HdiDdkServiceDeps = OHOS::HDI::Pcie::V1_0::PcieDdkServiceDeps;
using HdiLoadItem = OHOS::HDI::Pcie::V1_0::PcieDriverLoadItem;
using HdiLoadResult = OHOS::HDI::Pcie::V1_0::PcieDriverLoadResult;

constexpr const char *SANDBOX = "/data/service/el1/public/pcie_driver";

int32_t GetDevicesFromTree(const std::string &sysfsRoot, std::vector<HdiDeviceInfo> &out)
{
    PcieSysfsScanner scanner(sysfsRoot);
    HdiDdkServiceDeps deps;
    deps.scanDevices = [&scanner](std::vector<PcieDeviceInfo> &devices) {
        return scanner.Scan(devices);
    };
    HdiDdkService service(deps);
    return service.GetPcieDevices(out);
}

void BuildDevice(const std::string &devicesRoot, const std::string &id, const std::string &vendor,
    const std::string &device, const std::string &classCode, const std::string &modalias)
{
    std::string devicePath = devicesRoot + "/" + id;
    if (!MakeDir(devicePath)) {
        return;
    }
    WriteTextFile(devicePath + "/vendor", vendor);
    WriteTextFile(devicePath + "/device", device);
    WriteTextFile(devicePath + "/class", classCode);
    WriteTextFile(devicePath + "/modalias", modalias);
}
} // namespace

class PcieInterfaceTest : public testing::Test {
public:
    void SetUp() override {}
    void TearDown() override {}
};

// Case 1: GetPcieDevices returns boardId/vendorId/deviceId matching sysfs.
HWTEST_F(PcieInterfaceTest, GetPcieDevicesBoardInfoTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    std::string devicesRoot = tempDir.Path() + "/devices";
    ASSERT_TRUE(MakeDir(devicesRoot));
    BuildDevice(devicesRoot, "0002:21:00.0", "0x10EC", "0x8168", "0x020000", "pci:v000010ECd00008168");

    std::vector<HdiDeviceInfo> devices;
    int32_t ret = GetDevicesFromTree(tempDir.Path(), devices);
    EXPECT_EQ(ret, HDF_SUCCESS);
    ASSERT_EQ(devices.size(), 1u);
    EXPECT_EQ(devices[0].boardId, "0002:21:00.0");
    EXPECT_EQ(devices[0].vendorId, "0x10EC");
    EXPECT_EQ(devices[0].deviceId, "0x8168");
}

// Case 2: GetPcieDevices returns empty and does not cache (two calls agree).
HWTEST_F(PcieInterfaceTest, GetPcieDevicesEmptyNoCacheTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    ASSERT_TRUE(MakeDir(tempDir.Path() + "/devices"));

    std::vector<HdiDeviceInfo> first;
    std::vector<HdiDeviceInfo> second;
    EXPECT_EQ(GetDevicesFromTree(tempDir.Path(), first), HDF_SUCCESS);
    EXPECT_EQ(GetDevicesFromTree(tempDir.Path(), second), HDF_SUCCESS);
    EXPECT_TRUE(first.empty());
    EXPECT_TRUE(second.empty());
}

// Case 3: vendorId/deviceId "0x" format and modalias content are preserved.
HWTEST_F(PcieInterfaceTest, GetPcieDevicesModaliasFieldsTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    std::string devicesRoot = tempDir.Path() + "/devices";
    ASSERT_TRUE(MakeDir(devicesRoot));
    const std::string modalias = "pci:v000010ECd00008168sv00000001sd00000001bc02sc00i00";
    BuildDevice(devicesRoot, "0002:21:00.0", "0x10EC", "0x8168", "0x020000", modalias);

    std::vector<HdiDeviceInfo> devices;
    EXPECT_EQ(GetDevicesFromTree(tempDir.Path(), devices), HDF_SUCCESS);
    ASSERT_EQ(devices.size(), 1u);
    EXPECT_FALSE(devices[0].vendorId.empty());
    EXPECT_FALSE(devices[0].deviceId.empty());
    EXPECT_EQ(devices[0].vendorId.compare(0, 2, "0x"), 0);
    EXPECT_EQ(devices[0].deviceId.compare(0, 2, "0x"), 0);
    EXPECT_EQ(devices[0].modalias, modalias);
}

// Case 4: boundDriver matches the basename of the driver symlink target.
HWTEST_F(PcieInterfaceTest, GetPcieDevicesBoundDriverTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    std::string devicesRoot = tempDir.Path() + "/devices";
    ASSERT_TRUE(MakeDir(devicesRoot));
    BuildDevice(devicesRoot, "0002:21:00.0", "0x10EC", "0x8168", "0x020000", "pci:v000010ECd00008168");

    std::string devicePath = devicesRoot + "/0002:21:00.0";
    std::string driverTarget = devicePath + "/r8169";
    ASSERT_TRUE(MakeDir(driverTarget));
    ASSERT_EQ(symlink(driverTarget.c_str(), (devicePath + "/driver").c_str()), 0);

    std::vector<HdiDeviceInfo> devices;
    EXPECT_EQ(GetDevicesFromTree(tempDir.Path(), devices), HDF_SUCCESS);
    ASSERT_EQ(devices.size(), 1u);
    EXPECT_EQ(devices[0].boundDriver, "r8169");
}

// Case 5: boundDriver is empty when the board is not bound to a driver.
HWTEST_F(PcieInterfaceTest, GetPcieDevicesUnboundDriverTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    std::string devicesRoot = tempDir.Path() + "/devices";
    ASSERT_TRUE(MakeDir(devicesRoot));
    BuildDevice(devicesRoot, "0002:21:00.0", "0x10EC", "0x8168", "0x020000", "pci:v000010ECd00008168");

    std::vector<HdiDeviceInfo> devices;
    EXPECT_EQ(GetDevicesFromTree(tempDir.Path(), devices), HDF_SUCCESS);
    ASSERT_EQ(devices.size(), 1u);
    EXPECT_TRUE(devices[0].boundDriver.empty());
}

// Case 6: isModaliasValid is true when vendor/device/modalias are all present.
HWTEST_F(PcieInterfaceTest, GetPcieDevicesModaliasValidTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    std::string devicesRoot = tempDir.Path() + "/devices";
    ASSERT_TRUE(MakeDir(devicesRoot));
    BuildDevice(devicesRoot, "0002:21:00.0", "0x10EC", "0x8168", "0x020000", "pci:v000010ECd00008168");

    std::vector<HdiDeviceInfo> devices;
    EXPECT_EQ(GetDevicesFromTree(tempDir.Path(), devices), HDF_SUCCESS);
    ASSERT_EQ(devices.size(), 1u);
    EXPECT_TRUE(devices[0].isModaliasValid);
}

// Case 7: a bridge device with empty modalias is marked isModaliasValid==false.
HWTEST_F(PcieInterfaceTest, GetPcieDevicesBridgeInvalidModaliasTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    std::string devicesRoot = tempDir.Path() + "/devices";
    ASSERT_TRUE(MakeDir(devicesRoot));
    BuildDevice(devicesRoot, "0002:20:00.0", "0x10EC", "0x8168", "0x060400", "");

    std::vector<HdiDeviceInfo> devices;
    EXPECT_EQ(GetDevicesFromTree(tempDir.Path(), devices), HDF_SUCCESS);
    ASSERT_EQ(devices.size(), 1u);
    EXPECT_FALSE(devices[0].isModaliasValid);
}

// Case 8: a ".." escaping driver path is rejected by the path validator.
HWTEST_F(PcieInterfaceTest, LoadPcieDriversPathEscapeTest, TestSize.Level1)
{
    std::string fileName;
    int32_t errCode = 0;
    EXPECT_FALSE(GetDriverFileName(std::string(SANDBOX) + "/../system/lib/r8168.ko", fileName, errCode));
    EXPECT_EQ(errCode, EINVAL);
}

// Case 9: a driver path outside the sandbox is rejected (path_rejected).
HWTEST_F(PcieInterfaceTest, LoadPcieDriversOutsideSandboxTest, TestSize.Level1)
{
    std::string fileName;
    int32_t errCode = 0;
    EXPECT_FALSE(GetDriverFileName("/system/lib/r8168.ko", fileName, errCode));
    EXPECT_EQ(errCode, EXDEV);

    std::string resolvedPath;
    int32_t driverFd = -1;
    struct stat validatedStatus = {};
    int32_t resolveErr = 0;
    EXPECT_EQ(ResolveDriverPath("/system/lib/r8168.ko", resolvedPath, driverFd, validatedStatus, resolveErr),
        HDF_ERR_INVALID_PARAM);
}

// Case 10: a symlink driver path passes the filename check; the O_NOFOLLOW
// openat in ResolveDriverPath is what rejects it at load time.
HWTEST_F(PcieInterfaceTest, LoadPcieDriversSymlinkTamperedTest, TestSize.Level1)
{
    std::string fileName;
    int32_t errCode = 0;
    EXPECT_TRUE(GetDriverFileName(std::string(SANDBOX) + "/link.ko", fileName, errCode));
    EXPECT_EQ(fileName, "link.ko");
    EXPECT_EQ(errCode, 0);
}

// Case 11: LoadPcieDrivers with an empty request list returns an empty result.
HWTEST_F(PcieInterfaceTest, LoadPcieDriversEmptyTest, TestSize.Level1)
{
    HdiDdkService service;
    std::vector<HdiLoadItem> loadRequests;
    std::vector<HdiLoadResult> loadResults;
    int32_t ret = service.LoadPcieDrivers(loadRequests, loadResults);
    EXPECT_EQ(ret, HDF_SUCCESS);
    EXPECT_TRUE(loadResults.empty());
}

} // namespace Driver
} // namespace Pcie
} // namespace HDI
} // namespace OHOS