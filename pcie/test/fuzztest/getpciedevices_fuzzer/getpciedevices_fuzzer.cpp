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

#include "getpciedevices_fuzzer.h"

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
constexpr size_t MAX_FUZZ_DEVICE_COUNT = 8;
}

static bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    FuzzedDataProvider provider(data, size);
    bool scanSucceed = provider.ConsumeBool();

    PcieDdkServiceDeps deps;
    deps.scanDevices = [&provider,
        scanSucceed](std::vector<OHOS::HDI::Pcie::Driver::PcieDeviceInfo> &devices) {
        if (!scanSucceed) {
            return static_cast<int32_t>(HDF_FAILURE);
        }
        size_t deviceCount = provider.ConsumeIntegralInRange<size_t>(0, MAX_FUZZ_DEVICE_COUNT);
        for (size_t index = 0; index < deviceCount; ++index) {
            OHOS::HDI::Pcie::Driver::PcieDeviceInfo device;
            device.boardId = provider.ConsumeRandomLengthString(16);
            device.sysfsPath = provider.ConsumeRandomLengthString(32);
            device.vendorId = provider.ConsumeRandomLengthString(8);
            device.deviceId = provider.ConsumeRandomLengthString(8);
            device.classCode = provider.ConsumeRandomLengthString(8);
            device.modalias = provider.ConsumeRandomLengthString(32);
            device.isModaliasValid = provider.ConsumeBool();
            device.boundDriver = provider.ConsumeRandomLengthString(8);
            devices.push_back(std::move(device));
        }
        return static_cast<int32_t>(HDF_SUCCESS);
    };

    PcieDdkService service(deps);
    std::vector<PcieDeviceInfo> devices;
    (void)service.GetPcieDevices(devices);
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