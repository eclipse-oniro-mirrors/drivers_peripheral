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

#include "pciedriverhostservice_fuzzer.h"

#include <cerrno>
#include <cstdint>
#include <string>
#include <sys/stat.h>
#include <utility>
#include <vector>

#include <fuzzer/FuzzedDataProvider.h>

#include "hdf_base.h"
#include "pcie_host_service.h"
#include "pcie_fuzz_common.h"

namespace OHOS {
namespace HDI {
namespace Pcie {
namespace Driver {
namespace {
constexpr size_t MAX_FUZZ_REQUEST_COUNT = 16;
constexpr size_t FUZZ_MAX_BOARD_ID_LEN = 16;
constexpr size_t FUZZ_MAX_DRIVER_PATH_LEN = 32;
constexpr size_t FUZZ_MAX_MODULE_NAME_LEN = 16;
constexpr size_t FUZZ_MAX_OPTIONS_LEN = 16;
constexpr int32_t FUZZ_RESOLVE_STATUS_MAX = 2;
constexpr int32_t FUZZ_MAX_ERRNO = 100;
constexpr uint8_t FUZZ_SCAN_MODE_MAX = 2;
}

static std::vector<PcieDriverLoadItem> BuildLoadRequests(FuzzedDataProvider &provider)
{
    size_t count = provider.ConsumeIntegralInRange<size_t>(0, MAX_FUZZ_REQUEST_COUNT);
    std::vector<PcieDriverLoadItem> requests;
    requests.reserve(count);
    for (size_t index = 0; index < count; ++index) {
        PcieDriverLoadItem item;
        item.driverIdentity.boardId = provider.ConsumeRandomLengthString(FUZZ_MAX_BOARD_ID_LEN);
        item.driverIdentity.driverPath = provider.ConsumeRandomLengthString(FUZZ_MAX_DRIVER_PATH_LEN);
        item.driverIdentity.moduleName = provider.ConsumeRandomLengthString(FUZZ_MAX_MODULE_NAME_LEN);
        item.options = provider.ConsumeRandomLengthString(FUZZ_MAX_OPTIONS_LEN);
        requests.push_back(std::move(item));
    }
    return requests;
}

static bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    FuzzedDataProvider provider(data, size);

    PcieDriverHostDeps deps;
    bool saAvailable = provider.ConsumeBool();
    bool saLoadResult = provider.ConsumeBool();
    deps.isEdmSaAvailable = [saAvailable]() { return saAvailable; };
    deps.loadEdmSaAndWait = [saLoadResult]() { return saLoadResult; };
    deps.resolveDriverPath = [&provider](const std::string &driverPath, std::string &resolvedDriverPath,
        int32_t &driverFd, struct stat &, int32_t &resolveErrorCode) {
        resolvedDriverPath = driverPath;
        driverFd = 0;
        int32_t status = provider.ConsumeIntegralInRange<int32_t>(0, FUZZ_RESOLVE_STATUS_MAX);
        if (status == 0) {
            resolveErrorCode = 0;
            return static_cast<int32_t>(HDF_SUCCESS);
        }
        if (status == 1) {
            resolveErrorCode = 0;
            return static_cast<int32_t>(HDF_ERR_INVALID_PARAM);
        }
        resolveErrorCode = provider.ConsumeIntegralInRange<int32_t>(1, FUZZ_MAX_ERRNO);
        return static_cast<int32_t>(HDF_FAILURE);
    };
    deps.finitModule = [&provider](int32_t, const std::string &) {
        int32_t result = provider.ConsumeIntegralInRange<int32_t>(0, 1);
        errno = provider.ConsumeIntegralInRange<int32_t>(1, FUZZ_MAX_ERRNO);
        return result;
    };

    // A sysfs root driven by fuzz: nonexistent vs empty vs populated with one device.
    std::string sysfsRoot = "/definitely/not/exist/pcie";
    PcieFuzzTempDir tempDir;
    uint8_t scanMode = provider.ConsumeIntegralInRange<uint8_t>(0, FUZZ_SCAN_MODE_MAX);
    if (scanMode != 0 && tempDir.Valid()) {
        std::string devicesRoot = tempDir.Path() + "/devices";
        if (MakeDir(devicesRoot)) {
            sysfsRoot = tempDir.Path();
            if (scanMode == FUZZ_SCAN_MODE_MAX) {
                (void)MakeDir(devicesRoot + "/0000:00:00.0");
            }
        }
    }

    PcieSysfsScanner scanner(sysfsRoot);
    PcieDriverHostService service(scanner, deps);

    std::vector<PcieDriverLoadItem> loadRequests = BuildLoadRequests(provider);
    (void)service.ExecuteDriverLoads(loadRequests);
    (void)service.StartEdmSaForPcieDevices();
    return true;
}

} // namespace Driver
} // namespace Pcie
} // namespace HDI
} // namespace OHOS

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    OHOS::HDI::Pcie::Driver::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}