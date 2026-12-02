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

#include "loadpciedrivers_fuzzer.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <fuzzer/FuzzedDataProvider.h>

#include "hdf_base.h"
#include "pcie_ddk_service.h"
#include "pcie_host_types.h"

namespace OHOS {
namespace HDI {
namespace Pcie {
namespace V1_0 {
namespace {
constexpr size_t MAX_FUZZ_REQUEST_COUNT = 80; // upper bound exceeds 64 to cover the limit branch.
constexpr size_t OPTIONS_LIMIT = 4096;
constexpr size_t MAX_OVERSIZED_OPTIONS = 5000;
constexpr size_t FUZZ_MAX_BOARD_ID_LEN = 16;
constexpr size_t FUZZ_MAX_DRIVER_PATH_LEN = 32;
constexpr size_t FUZZ_MAX_MODULE_NAME_LEN = 16;
}

static bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    FuzzedDataProvider provider(data, size);
    size_t requestCount = provider.ConsumeIntegralInRange<size_t>(0, MAX_FUZZ_REQUEST_COUNT);
    std::vector<PcieDriverLoadItem> loadRequests;
    loadRequests.reserve(requestCount);
    for (size_t index = 0; index < requestCount; ++index) {
        PcieDriverLoadItem item;
        item.driverIdentity.boardId = provider.ConsumeRandomLengthString(FUZZ_MAX_BOARD_ID_LEN);
        item.driverIdentity.driverPath = provider.ConsumeRandomLengthString(FUZZ_MAX_DRIVER_PATH_LEN);
        item.driverIdentity.moduleName = provider.ConsumeRandomLengthString(FUZZ_MAX_MODULE_NAME_LEN);
        size_t optionsLength = 0;
        if (provider.ConsumeBool()) {
            optionsLength = provider.ConsumeIntegralInRange<size_t>(OPTIONS_LIMIT + 1, MAX_OVERSIZED_OPTIONS);
        } else {
            optionsLength = provider.ConsumeIntegralInRange<size_t>(0, OPTIONS_LIMIT);
        }
        item.options = std::string(optionsLength, 'a');
        loadRequests.push_back(std::move(item));
    }

    PcieDdkServiceDeps deps;
    deps.executeDriverLoads = [](const std::vector<PcieDriverLoadItem> &requests) {
        OHOS::HDI::Pcie::Driver::PcieDriverHostExecutionResult result;
        result.loadResults.reserve(requests.size());
        for (const auto &request : requests) {
            PcieDriverLoadResult loadResult;
            loadResult.driverIdentity = request.driverIdentity;
            loadResult.statusCode = 0;
            loadResult.statusMessage = "ok";
            result.loadResults.push_back(std::move(loadResult));
        }
        return result;
    };

    PcieDdkService service(deps);
    std::vector<PcieDriverLoadResult> loadResults;
    (void)service.LoadPcieDrivers(loadRequests, loadResults);
    return true;
}

} // namespace V1_0
} // namespace Pcie
} // namespace HDI
} // namespace OHOS

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    OHOS::HDI::Pcie::V1_0::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}