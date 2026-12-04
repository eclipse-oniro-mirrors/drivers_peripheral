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

#include <cerrno>
#include <string>
#include <sys/stat.h>
#include <vector>

#include "hdf_base.h"
#include "common/pcie_ut_common.h"

// Pulls in the host service implementation so the file-local helpers
// (GetDriverFileName, ResolveDriverPath, MapKernelErrnoToLoadStatus,
// SetFinitModuleResult) are directly testable.
#include "../../driver_service/src/pcie_host_service.cpp"

namespace OHOS {
namespace HDI {
namespace Pcie {
namespace Driver {
using namespace testing::ext;

namespace {
constexpr const char *SANDBOX = "/data/service/el1/public/pcie_driver";
} // namespace

class PcieDriverHostServiceTest : public testing::Test {
public:
    void SetUp() override {}
    void TearDown() override {}
};

HWTEST_F(PcieDriverHostServiceTest, GetDriverFileNameValidTest, TestSize.Level1)
{
    std::string fileName;
    int32_t errCode = 0;
    EXPECT_TRUE(GetDriverFileName(std::string(SANDBOX) + "/foo.ko", fileName, errCode));
    EXPECT_EQ(fileName, "foo.ko");
    EXPECT_EQ(errCode, 0);
}

HWTEST_F(PcieDriverHostServiceTest, GetDriverFileNameOutsideSandboxTest, TestSize.Level1)
{
    std::string fileName;
    int32_t errCode = 0;
    EXPECT_FALSE(GetDriverFileName("/etc/foo.ko", fileName, errCode));
    EXPECT_EQ(errCode, EXDEV);
}

HWTEST_F(PcieDriverHostServiceTest, GetDriverFileNameTooShortTest, TestSize.Level1)
{
    std::string fileName;
    int32_t errCode = 0;
    EXPECT_FALSE(GetDriverFileName(std::string(SANDBOX) + "/.ko", fileName, errCode));
    EXPECT_EQ(errCode, EINVAL);
}

HWTEST_F(PcieDriverHostServiceTest, GetDriverFileNameContainsSlashTest, TestSize.Level1)
{
    std::string fileName;
    int32_t errCode = 0;
    EXPECT_FALSE(GetDriverFileName(std::string(SANDBOX) + "/sub/foo.ko", fileName, errCode));
    EXPECT_EQ(errCode, EINVAL);
}

HWTEST_F(PcieDriverHostServiceTest, GetDriverFileNameWrongSuffixTest, TestSize.Level1)
{
    std::string fileName;
    int32_t errCode = 0;
    EXPECT_FALSE(GetDriverFileName(std::string(SANDBOX) + "/foo.txt", fileName, errCode));
    EXPECT_EQ(errCode, EINVAL);
}

HWTEST_F(PcieDriverHostServiceTest, ResolveDriverPathInvalidNameTest, TestSize.Level1)
{
    std::string resolvedPath;
    int32_t driverFd = -1;
    struct stat validatedStatus = {};
    int32_t errCode = 0;
    int32_t ret = ResolveDriverPath("/etc/foo.ko", resolvedPath, driverFd, validatedStatus, errCode);
    EXPECT_EQ(ret, HDF_ERR_INVALID_PARAM);
}

HWTEST_F(PcieDriverHostServiceTest, MapKernelErrnoToLoadStatusTest, TestSize.Level1)
{
    EXPECT_EQ(MapKernelErrnoToLoadStatus(EBUSY), PcieDriverLoadStatus::LOAD_RESOURCE_BUSY);
    EXPECT_EQ(MapKernelErrnoToLoadStatus(EPERM), PcieDriverLoadStatus::LOAD_OPERATION_NOT_PERMITTED);
    EXPECT_EQ(MapKernelErrnoToLoadStatus(EACCES), PcieDriverLoadStatus::LOAD_ACCESS_DENIED);
    EXPECT_EQ(MapKernelErrnoToLoadStatus(ENOMEM), PcieDriverLoadStatus::LOAD_OUT_OF_MEMORY);
    EXPECT_EQ(MapKernelErrnoToLoadStatus(EIO), PcieDriverLoadStatus::LOAD_IO_ERROR);
    EXPECT_EQ(MapKernelErrnoToLoadStatus(EBADF), PcieDriverLoadStatus::LOAD_INVALID_FILE_DESCRIPTOR);
    EXPECT_EQ(MapKernelErrnoToLoadStatus(ENOSYS), PcieDriverLoadStatus::LOAD_NOT_SUPPORTED);
    EXPECT_EQ(MapKernelErrnoToLoadStatus(EFAULT), PcieDriverLoadStatus::LOAD_INVALID_MEMORY_ADDRESS);
    EXPECT_EQ(MapKernelErrnoToLoadStatus(EINVAL), PcieDriverLoadStatus::LOAD_INVALID_ARGUMENT);
    EXPECT_EQ(MapKernelErrnoToLoadStatus(ENOEXEC), PcieDriverLoadStatus::LOAD_INVALID_MODULE_FORMAT);
    EXPECT_EQ(MapKernelErrnoToLoadStatus(EEXIST), PcieDriverLoadStatus::LOAD_MODULE_ALREADY_EXISTS);
    EXPECT_EQ(MapKernelErrnoToLoadStatus(EFBIG), PcieDriverLoadStatus::LOAD_FILE_TOO_LARGE);
    EXPECT_EQ(MapKernelErrnoToLoadStatus(ETXTBSY), PcieDriverLoadStatus::LOAD_FILE_BUSY);
    EXPECT_EQ(MapKernelErrnoToLoadStatus(ENOENT), PcieDriverLoadStatus::LOAD_REQUIRED_OBJECT_MISSING);
    EXPECT_EQ(MapKernelErrnoToLoadStatus(ENOSPC), PcieDriverLoadStatus::LOAD_INSUFFICIENT_SPACE);
    EXPECT_EQ(MapKernelErrnoToLoadStatus(ENODEV), PcieDriverLoadStatus::LOAD_DEVICE_UNAVAILABLE);
    EXPECT_EQ(MapKernelErrnoToLoadStatus(9999), PcieDriverLoadStatus::LOAD_UNKNOWN);
}

HWTEST_F(PcieDriverHostServiceTest, MapKernelErrnoToLoadStatusConditionalTest, TestSize.Level1)
{
#if defined(EBADFD) && EBADFD != EBADF
    EXPECT_EQ(MapKernelErrnoToLoadStatus(EBADFD), PcieDriverLoadStatus::LOAD_INVALID_FILE_DESCRIPTOR);
#endif
#ifdef ENOKEY
    EXPECT_EQ(MapKernelErrnoToLoadStatus(ENOKEY), PcieDriverLoadStatus::LOAD_SIGNING_KEY_MISSING);
#endif
#ifdef EKEYREJECTED
    EXPECT_EQ(MapKernelErrnoToLoadStatus(EKEYREJECTED), PcieDriverLoadStatus::LOAD_SIGNATURE_REJECTED);
#endif
#ifdef EKEYEXPIRED
    EXPECT_EQ(MapKernelErrnoToLoadStatus(EKEYEXPIRED), PcieDriverLoadStatus::LOAD_SIGNING_KEY_EXPIRED);
#endif
#ifdef EKEYREVOKED
    EXPECT_EQ(MapKernelErrnoToLoadStatus(EKEYREVOKED), PcieDriverLoadStatus::LOAD_SIGNING_KEY_REVOKED);
#endif
#ifdef EBADMSG
    EXPECT_EQ(MapKernelErrnoToLoadStatus(EBADMSG), PcieDriverLoadStatus::LOAD_INVALID_DATA);
#endif
}

HWTEST_F(PcieDriverHostServiceTest, SetFinitModuleResultSuccessTest, TestSize.Level1)
{
    PcieDriverLoadResult loadResult;
    SetFinitModuleResult(loadResult, 0, 0);
    EXPECT_EQ(loadResult.statusCode, static_cast<int32_t>(PcieDriverLoadStatus::LOADED));
    EXPECT_EQ(loadResult.statusMessage, "driver loaded");
}

HWTEST_F(PcieDriverHostServiceTest, SetFinitModuleResultFailureTest, TestSize.Level1)
{
    PcieDriverLoadResult loadResult;
    SetFinitModuleResult(loadResult, -1, ENOENT);
    EXPECT_EQ(loadResult.statusCode, static_cast<int32_t>(PcieDriverLoadStatus::LOAD_REQUIRED_OBJECT_MISSING));
    EXPECT_EQ(loadResult.statusMessage, "kernel rejected driver load");
}

HWTEST_F(PcieDriverHostServiceTest, StartEdmSaScanFailedTest, TestSize.Level1)
{
    PcieSysfsScanner scanner("/definitely/not/exist/pcie");
    PcieDriverHostService service(scanner);
    EXPECT_FALSE(service.StartEdmSaForPcieDevices());
}

HWTEST_F(PcieDriverHostServiceTest, StartEdmSaScanEmptyTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    ASSERT_TRUE(MakeDir(tempDir.Path() + "/devices"));

    PcieSysfsScanner scanner(tempDir.Path());
    PcieDriverHostService service(scanner);
    EXPECT_TRUE(service.StartEdmSaForPcieDevices());
}

HWTEST_F(PcieDriverHostServiceTest, StartEdmSaAlreadyAvailableTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    std::string devicesRoot = tempDir.Path() + "/devices";
    ASSERT_TRUE(MakeDir(devicesRoot));
    ASSERT_TRUE(MakeDir(devicesRoot + "/0000:01:00.0"));

    PcieDriverHostDeps deps;
    deps.isEdmSaAvailable = []() { return true; };
    PcieSysfsScanner scanner(tempDir.Path());
    PcieDriverHostService service(scanner, deps);
    EXPECT_TRUE(service.StartEdmSaForPcieDevices());
}

HWTEST_F(PcieDriverHostServiceTest, StartEdmSaLoadSucceededTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    std::string devicesRoot = tempDir.Path() + "/devices";
    ASSERT_TRUE(MakeDir(devicesRoot));
    ASSERT_TRUE(MakeDir(devicesRoot + "/0000:01:00.0"));

    PcieDriverHostDeps deps;
    deps.isEdmSaAvailable = []() { return false; };
    deps.loadEdmSaAndWait = []() { return true; };
    PcieSysfsScanner scanner(tempDir.Path());
    PcieDriverHostService service(scanner, deps);
    EXPECT_TRUE(service.StartEdmSaForPcieDevices());
}

HWTEST_F(PcieDriverHostServiceTest, StartEdmSaLoadFailedTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    std::string devicesRoot = tempDir.Path() + "/devices";
    ASSERT_TRUE(MakeDir(devicesRoot));
    ASSERT_TRUE(MakeDir(devicesRoot + "/0000:01:00.0"));

    PcieDriverHostDeps deps;
    deps.isEdmSaAvailable = []() { return false; };
    deps.loadEdmSaAndWait = []() { return false; };
    PcieSysfsScanner scanner(tempDir.Path());
    PcieDriverHostService service(scanner, deps);
    EXPECT_FALSE(service.StartEdmSaForPcieDevices());
}

HWTEST_F(PcieDriverHostServiceTest, StartEdmSaLoadCallbackMissingTest, TestSize.Level1)
{
    TempDir tempDir;
    if (!tempDir.Valid()) {
        GTEST_SKIP() << "cannot create temp dir";
    }
    std::string devicesRoot = tempDir.Path() + "/devices";
    ASSERT_TRUE(MakeDir(devicesRoot));
    ASSERT_TRUE(MakeDir(devicesRoot + "/0000:01:00.0"));

    PcieDriverHostDeps deps;
    deps.isEdmSaAvailable = []() { return false; };
    PcieSysfsScanner scanner(tempDir.Path());
    PcieDriverHostService service(scanner, deps);
    EXPECT_FALSE(service.StartEdmSaForPcieDevices());
}

HWTEST_F(PcieDriverHostServiceTest, ExecuteDriverLoadsEmptyTest, TestSize.Level1)
{
    PcieSysfsScanner scanner("/definitely/not/exist/pcie");
    PcieDriverHostService service(scanner);
    auto result = service.ExecuteDriverLoads({});
    EXPECT_TRUE(result.loadResults.empty());
}

HWTEST_F(PcieDriverHostServiceTest, ExecuteDriverLoadsCopiesIdentityTest, TestSize.Level1)
{
    std::vector<PcieDriverLoadItem> loadRequests(2);
    loadRequests[0].driverIdentity.boardId = "0000:01:00.0";
    loadRequests[0].driverIdentity.moduleName = "mod_a";
    loadRequests[1].driverIdentity.boardId = "0000:02:00.0";
    loadRequests[1].driverIdentity.moduleName = "mod_b";

    PcieSysfsScanner scanner("/definitely/not/exist/pcie");
    PcieDriverHostService service(scanner);
    auto result = service.ExecuteDriverLoads(loadRequests);
    ASSERT_EQ(result.loadResults.size(), 2u);
    EXPECT_EQ(result.loadResults[0].driverIdentity.boardId, "0000:01:00.0");
    EXPECT_EQ(result.loadResults[0].driverIdentity.moduleName, "mod_a");
    EXPECT_EQ(result.loadResults[1].driverIdentity.boardId, "0000:02:00.0");
    EXPECT_EQ(result.loadResults[1].driverIdentity.moduleName, "mod_b");
}

} // namespace Driver
} // namespace Pcie
} // namespace HDI
} // namespace OHOS