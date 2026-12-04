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
#include <vector>

#include "hdf_base.h"
#include "pcie_ddk_service.h"
#include "pcie_host_types.h"

extern "C" OHOS::HDI::Pcie::V1_0::IPcieInterface *PcieInterfaceImplGetInstance(void);

namespace OHOS {
namespace HDI {
namespace Pcie {
namespace V1_0 {
using namespace testing::ext;

using OHOS::HDI::Pcie::Driver::PcieDriverHostExecutionResult;

namespace {
constexpr size_t MAX_LOAD_REQUESTS = 64;
constexpr size_t MAX_OPTIONS_LENGTH = 4096;

OHOS::HDI::Pcie::Driver::PcieDeviceInfo MakeDriverDevice(const std::string &boardId)
{
    OHOS::HDI::Pcie::Driver::PcieDeviceInfo device;
    device.boardId = boardId;
    device.sysfsPath = "/sys/bus/pci/devices/" + boardId;
    device.vendorId = "0x10EC";
    device.deviceId = "0x8168";
    device.classCode = "0x020000";
    device.modalias = "pci:v000010ECd00008168";
    device.isModaliasValid = true;
    device.boundDriver = "r8169";
    return device;
}
} // namespace

class PcieDdkServiceTest : public testing::Test {
public:
    void SetUp() override {}
    void TearDown() override {}
};

HWTEST_F(PcieDdkServiceTest, PcieInterfaceImplGetInstanceTest, TestSize.Level1)
{
    IPcieInterface *impl = PcieInterfaceImplGetInstance();
    ASSERT_NE(impl, nullptr);
}

HWTEST_F(PcieDdkServiceTest, GetPcieDevicesScanFailedTest, TestSize.Level1)
{
    PcieDdkServiceDeps deps;
    deps.scanDevices = [](std::vector<OHOS::HDI::Pcie::Driver::PcieDeviceInfo> &) {
        return static_cast<int32_t>(HDF_FAILURE);
    };
    PcieDdkService service(deps);

    std::vector<PcieDeviceInfo> devices;
    int32_t ret = service.GetPcieDevices(devices);
    EXPECT_EQ(ret, HDF_FAILURE);
    EXPECT_TRUE(devices.empty());
}

HWTEST_F(PcieDdkServiceTest, GetPcieDevicesEmptyTest, TestSize.Level1)
{
    PcieDdkServiceDeps deps;
    deps.scanDevices = [](std::vector<OHOS::HDI::Pcie::Driver::PcieDeviceInfo> &devices) {
        devices.clear();
        return static_cast<int32_t>(HDF_SUCCESS);
    };
    PcieDdkService service(deps);

    std::vector<PcieDeviceInfo> devices;
    int32_t ret = service.GetPcieDevices(devices);
    EXPECT_EQ(ret, HDF_SUCCESS);
    EXPECT_TRUE(devices.empty());
}

HWTEST_F(PcieDdkServiceTest, GetPcieDevicesConvertTest, TestSize.Level1)
{
    PcieDdkServiceDeps deps;
    deps.scanDevices = [](std::vector<OHOS::HDI::Pcie::Driver::PcieDeviceInfo> &devices) {
        devices.push_back(MakeDriverDevice("0000:01:00.0"));
        devices.push_back(MakeDriverDevice("0000:02:00.0"));
        return static_cast<int32_t>(HDF_SUCCESS);
    };
    PcieDdkService service(deps);

    std::vector<PcieDeviceInfo> devices;
    int32_t ret = service.GetPcieDevices(devices);
    EXPECT_EQ(ret, HDF_SUCCESS);
    ASSERT_EQ(devices.size(), 2u);
    EXPECT_EQ(devices[0].boardId, "0000:01:00.0");
    EXPECT_EQ(devices[0].vendorId, "0x10EC");
    EXPECT_EQ(devices[0].deviceId, "0x8168");
    EXPECT_EQ(devices[0].classCode, "0x020000");
    EXPECT_EQ(devices[0].modalias, "pci:v000010ECd00008168");
    EXPECT_TRUE(devices[0].isModaliasValid);
    EXPECT_EQ(devices[0].boundDriver, "r8169");
    EXPECT_EQ(devices[1].boardId, "0000:02:00.0");
}

HWTEST_F(PcieDdkServiceTest, LoadPcieDriversTooManyRequestsTest, TestSize.Level1)
{
    PcieDdkServiceDeps deps;
    PcieDdkService service(deps);

    std::vector<PcieDriverLoadItem> loadRequests(MAX_LOAD_REQUESTS + 1);
    std::vector<PcieDriverLoadResult> loadResults;
    int32_t ret = service.LoadPcieDrivers(loadRequests, loadResults);
    EXPECT_EQ(ret, HDF_FAILURE);
    EXPECT_TRUE(loadResults.empty());
}

HWTEST_F(PcieDdkServiceTest, LoadPcieDriversOptionsTooLongTest, TestSize.Level1)
{
    PcieDdkServiceDeps deps;
    PcieDdkService service(deps);

    std::vector<PcieDriverLoadItem> loadRequests(1);
    loadRequests[0].options = std::string(MAX_OPTIONS_LENGTH + 1, 'a');
    std::vector<PcieDriverLoadResult> loadResults;
    int32_t ret = service.LoadPcieDrivers(loadRequests, loadResults);
    EXPECT_EQ(ret, HDF_FAILURE);
    EXPECT_TRUE(loadResults.empty());
}

HWTEST_F(PcieDdkServiceTest, LoadPcieDriversSuccessTest, TestSize.Level1)
{
    PcieDdkServiceDeps deps;
    deps.executeDriverLoads = [](const std::vector<PcieDriverLoadItem> &requests) {
        PcieDriverHostExecutionResult result;
        for (const auto &request : requests) {
            PcieDriverLoadResult loadResult;
            loadResult.driverIdentity = request.driverIdentity;
            loadResult.statusCode = HDF_SUCCESS;
            loadResult.statusMessage = "ok";
            result.loadResults.push_back(loadResult);
        }
        return result;
    };
    PcieDdkService service(deps);

    std::vector<PcieDriverLoadItem> loadRequests(2);
    loadRequests[0].driverIdentity.moduleName = "mod_a";
    loadRequests[1].driverIdentity.moduleName = "mod_b";
    std::vector<PcieDriverLoadResult> loadResults;
    int32_t ret = service.LoadPcieDrivers(loadRequests, loadResults);
    EXPECT_EQ(ret, HDF_SUCCESS);
    ASSERT_EQ(loadResults.size(), 2u);
    EXPECT_EQ(loadResults[0].driverIdentity.moduleName, "mod_a");
    EXPECT_EQ(loadResults[1].driverIdentity.moduleName, "mod_b");
}

} // namespace V1_0
} // namespace Pcie
} // namespace HDI
} // namespace OHOS