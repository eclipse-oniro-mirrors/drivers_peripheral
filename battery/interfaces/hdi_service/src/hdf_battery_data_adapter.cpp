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

#include "hdf_battery_data_adapter.h"
#include <algorithm>
#include "hdf_base.h"

namespace OHOS::HDI::Battery::Hdf {
namespace {
constexpr auto EMPTY_WAIT = std::chrono::seconds(5);
constexpr uint32_t GAUGE_REQUIRED = BATTERY_CAPACITY | BATTERY_PRESENT | BATTERY_VOLTAGE |
    BATTERY_CURRENT | BATTERY_TEMPERATURE;

void ApplyEmptyDeviceDefaults(BatterySnapshot &snapshot)
{
    // Keep the legacy empty-board UI percentage and nominal gauge values for HDI getters.
    snapshot.validMask = BATTERY_V4_FIELDS;
    snapshot.capacityPercent = 11;
    snapshot.voltageUv = 4123456;
    // Do not signal charging or an external power source to Battery Manager.
    snapshot.currentUa = 0;
    snapshot.currentAverageUa = 0;
    snapshot.temperatureDeciC = 222;
    snapshot.present = 0;
    snapshot.health = HDF_BATTERY_HEALTH_GOOD;
    snapshot.status = HDF_BATTERY_STATUS_NOT_CHARGING;
    snapshot.plugged = HDF_BATTERY_PLUG_NONE;
    snapshot.fullCapacityUah = 4000000;
    snapshot.remainingCapacityUah = snapshot.fullCapacityUah * snapshot.capacityPercent / 100;
    constexpr char technology[] = "Li-ion";
    static_assert(sizeof(technology) <= sizeof(snapshot.technology));
    std::copy_n(technology, sizeof(technology), snapshot.technology);
}

void AdaptGaugeOnly(BatterySnapshot &snapshot)
{
    if (snapshot.devices[BATTERY_GAUGE].state != BATTERY_DEVICE_READY ||
        snapshot.devices[BATTERY_CHARGER].state != BATTERY_DEVICE_EMPTY ||
        (snapshot.validMask & GAUGE_REQUIRED) != GAUGE_REQUIRED || !snapshot.present) {
        return;
    }
    // HDI defines NONE as unknown. Never synthesize capacity, presence or measurements.
    if (!(snapshot.validMask & BATTERY_STATUS)) {
        snapshot.status = HDF_BATTERY_STATUS_UNKNOWN;
        snapshot.validMask |= BATTERY_STATUS;
    }
    if (!(snapshot.validMask & BATTERY_PLUG)) {
        snapshot.plugged = HDF_BATTERY_PLUG_NONE;
        snapshot.validMask |= BATTERY_PLUG;
    }
}
} // namespace

void HdfBatteryDataAdapter::Disconnect()
{
    // A transport outage breaks the empty interval but cannot turn real hardware into a mock.
    emptySince_.reset();
}

HdfBatteryDataAdapter::Source HdfBatteryDataAdapter::Adapt(
    BatterySnapshot &snapshot, Clock::time_point now)
{
    const auto gauge = snapshot.devices[BATTERY_GAUGE].state;
    const auto charger = snapshot.devices[BATTERY_CHARGER].state;
    if (snapshot.validMask != 0 || gauge != BATTERY_DEVICE_EMPTY || charger != BATTERY_DEVICE_EMPTY) {
        emptySince_.reset();
        // V2-V5 do not report slot states. They cannot establish eligibility for mock data.
        if (snapshot.validMask != 0 || gauge != BATTERY_DEVICE_UNKNOWN || charger != BATTERY_DEVICE_UNKNOWN) {
            mockBlocked_ = true;
        }
        // Losing a registered charger is a degraded state, not a gauge-only product.
        if ((charger != BATTERY_DEVICE_UNKNOWN && charger != BATTERY_DEVICE_EMPTY) ||
            (snapshot.validMask & BATTERY_CHARGER_V2_FIELDS)) {
            chargerSeen_ = true;
        }
        if (!chargerSeen_) {
            AdaptGaugeOnly(snapshot);
        }
        return Source::HARDWARE;
    }
    if (mockBlocked_) {
        return Source::UNAVAILABLE;
    }
    if (!emptySince_) {
        emptySince_ = now;
    }
    if (now - *emptySince_ < EMPTY_WAIT) {
        return Source::WAITING;
    }
    bool control = false;
    if (!readControlMode_ || readControlMode_(control) != HDF_SUCCESS) {
        emptySince_.reset();
        return Source::UNAVAILABLE;
    }
    if (control) {
        mockBlocked_ = true;
        return Source::UNAVAILABLE;
    }
    ApplyEmptyDeviceDefaults(snapshot);
    return Source::MOCK;
}
} // namespace OHOS::HDI::Battery::Hdf
