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

#include <cinttypes>
#include <cstdio>

#include "battery/v2_0/ibattery_interface.h"

using OHOS::HDI::Battery::V2_0::BatteryInfo;
using OHOS::HDI::Battery::V2_0::IBatteryInterface;

int main()
{
    auto battery = IBatteryInterface::Get();
    if (battery == nullptr) {
        std::fprintf(stderr, "Cannot connect to battery_interface_service (Battery HDI V2.0)\n");
        return 1;
    }

    BatteryInfo info {};
    const int32_t result = battery->GetBatteryInfo(info);
    if (result != HDF_SUCCESS) {
        std::fprintf(stderr, "GetBatteryInfo failed: %" PRId32 "\n", result);
        return 2;
    }

    std::printf("capacity=%" PRId32 "\n", info.capacity);
    std::printf("voltage=%" PRId32 "\n", info.voltage);
    std::printf("temperature=%" PRId32 "\n", info.temperature);
    std::printf("healthState=%" PRId32 "\n", info.healthState);
    std::printf("pluggedType=%" PRId32 "\n", info.pluggedType);
    std::printf("pluggedMaxCurrent=%" PRId32 "\n", info.pluggedMaxCurrent);
    std::printf("pluggedMaxVoltage=%" PRId32 "\n", info.pluggedMaxVoltage);
    std::printf("chargeState=%" PRId32 "\n", info.chargeState);
    std::printf("chargeCounter=%" PRId32 "\n", info.chargeCounter);
    std::printf("totalEnergy=%" PRId32 "\n", info.totalEnergy);
    std::printf("curAverage=%" PRId32 "\n", info.curAverage);
    std::printf("curNow=%" PRId32 "\n", info.curNow);
    std::printf("remainEnergy=%" PRId32 "\n", info.remainEnergy);
    std::printf("present=%d\n", static_cast<int>(info.present));
    std::printf("technology=%s\n", info.technology.c_str());
    std::printf("uevent=%s\n", info.uevent.c_str());
    return 0;
}
