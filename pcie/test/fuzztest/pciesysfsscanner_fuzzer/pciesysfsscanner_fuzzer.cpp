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

#include "pciesysfsscanner_fuzzer.h"

#include <cstdint>
#include <string>
#include <unistd.h>
#include <vector>

#include <fuzzer/FuzzedDataProvider.h>

#include "hdf_base.h"
#include "pcie_sysfs_scanner.h"
#include "pcie_fuzz_common.h"

namespace OHOS {
namespace HDI {
namespace Pcie {
namespace Driver {
namespace {
constexpr size_t MAX_FUZZ_DEVICE_COUNT = 4;
}

static bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    FuzzedDataProvider provider(data, size);

    // Cover the opendir-failure branch with a nonexistent sysfs root.
    if (!provider.ConsumeBool()) {
        PcieSysfsScanner scanner("/definitely/not/exist/pcie");
        std::vector<PcieDeviceInfo> devices;
        (void)scanner.Scan(devices);
        return true;
    }

    PcieFuzzTempDir tempDir;
    if (!tempDir.Valid()) {
        return false;
    }

    std::string devicesRoot = tempDir.Path() + "/devices";
    if (!MakeDir(devicesRoot)) {
        return false;
    }

    size_t deviceCount = provider.ConsumeIntegralInRange<size_t>(0, MAX_FUZZ_DEVICE_COUNT);
    for (size_t index = 0; index < deviceCount; ++index) {
        std::string devicePath = devicesRoot + "/0000:00:0" + std::to_string(index) + ".0";
        if (!MakeDir(devicePath)) {
            continue;
        }
        WriteTextFile(devicePath + "/vendor", provider.ConsumeRandomLengthString(8));
        WriteTextFile(devicePath + "/device", provider.ConsumeRandomLengthString(8));
        WriteTextFile(devicePath + "/class", provider.ConsumeRandomLengthString(8));
        WriteTextFile(devicePath + "/modalias", provider.ConsumeRandomLengthString(32));
        if (provider.ConsumeBool()) {
            std::string driverTarget = devicePath + "/driver_target";
            if (MakeDir(driverTarget)) {
                (void)symlink(driverTarget.c_str(), (devicePath + "/driver").c_str());
            }
        }
    }

    PcieSysfsScanner scanner(tempDir.Path());
    std::vector<PcieDeviceInfo> devices;
    (void)scanner.Scan(devices);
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