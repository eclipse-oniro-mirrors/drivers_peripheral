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

#include "hdf_battery_backend.h"
#include <algorithm>
#include <chrono>
#include "hdf_base.h"

namespace OHOS::HDI::Battery::Hdf {
namespace {
constexpr auto NORMAL_CHECK = std::chrono::seconds(10);
constexpr auto STARTUP_CHECK = std::chrono::seconds(2);
constexpr auto EMPTY_CHECK = std::chrono::seconds(1);
constexpr auto RETRY_MIN = std::chrono::seconds(1);
constexpr auto RECONNECT_MAX = std::chrono::seconds(15);
constexpr uint32_t MICRO_PER_MILLI = 1000;

int32_t AddChargingLimit(const V2_0::ChargingLimit &limit, BatteryHdiLimits &update)
{
    BatteryLimitChannel channel;
    if (limit.protocol.empty()) {
        channel = HDF_BATTERY_LIMIT_DEFAULT;
    } else if (limit.protocol == "sc") {
        channel = HDF_BATTERY_LIMIT_SC;
    } else if (limit.protocol == "buck") {
        channel = HDF_BATTERY_LIMIT_BUCK;
    } else {
        return HDF_ERR_NOT_SUPPORT;
    }
    if (limit.value < 0) {
        return HDF_ERR_INVALID_PARAM;
    }
    // Thermal uses mA and mV. Check the range before scaling to the wire units.
    auto &entry = update.channel[channel];
    uint32_t value = static_cast<uint32_t>(limit.value);
    switch (limit.type) {
        case V2_0::TYPE_CURRENT:
            if (value > HDF_BATTERY_MAX_CURRENT_UA / MICRO_PER_MILLI) {
                return HDF_ERR_INVALID_PARAM;
            }
            entry.fields |= HDF_BATTERY_LIMIT_CURRENT;
            entry.chargeCurrentUa = value * MICRO_PER_MILLI;
            break;
        case V2_0::TYPE_VOLTAGE:
            if (value > HDF_BATTERY_MAX_VOLTAGE_UV / MICRO_PER_MILLI) {
                return HDF_ERR_INVALID_PARAM;
            }
            entry.fields |= HDF_BATTERY_LIMIT_VOLTAGE;
            entry.voltageUv = value * MICRO_PER_MILLI;
            break;
        default:
            return HDF_ERR_INVALID_PARAM;
    }
    return HDF_SUCCESS;
}

std::chrono::seconds ReconcileInterval(const BatterySnapshot &snapshot)
{
    auto gauge = snapshot.devices[BATTERY_GAUGE].state;
    auto charger = snapshot.devices[BATTERY_CHARGER].state;
    if ((gauge == BATTERY_DEVICE_EMPTY && charger == BATTERY_DEVICE_EMPTY) ||
        gauge == BATTERY_DEVICE_REGISTERED || charger == BATTERY_DEVICE_REGISTERED) {
        return STARTUP_CHECK;
    }
    return NORMAL_CHECK;
}
} // namespace

void HdfBatteryBackend::Start()
{
    if (!worker_.joinable()) {
        std::lock_guard<std::mutex> guard(mutex_);
        stopping_ = false;
        pending_ = true;
        forceDelivery_ = true;
        worker_ = std::thread(&HdfBatteryBackend::Run, this);
    }
}

void HdfBatteryBackend::Stop()
{
    {
        std::lock_guard<std::mutex> guard(mutex_);
        stopping_ = true;
        wake_.notify_all();
    }
    if (worker_.joinable()) {
        worker_.join();
    }
    provider_.Close();
    std::lock_guard<std::mutex> guard(readMutex_);
    adapter_.Disconnect();
}

void HdfBatteryBackend::Refresh()
{
    std::lock_guard<std::mutex> guard(mutex_);
    pending_ = true;
    forceDelivery_ = true;
    wake_.notify_all();
}

void HdfBatteryBackend::Changed(void *context)
{
    auto *self = static_cast<HdfBatteryBackend *>(context);
    std::lock_guard<std::mutex> guard(self->mutex_);
    self->pending_ = true; // Event is invalidation; duplicate events coalesce.
    self->wake_.notify_all();
}

int32_t HdfBatteryBackend::ReadAdapted(BatterySnapshot &snapshot, Source &source)
{
    // Serialize the read and state transition, without blocking the event listener.
    std::lock_guard<std::mutex> guard(readMutex_);
    int32_t ret = provider_.ReadSnapshot(snapshot);
    if (ret != HDF_SUCCESS) {
        adapter_.Disconnect();
        return ret;
    }
    source = adapter_.Adapt(snapshot, HdfBatteryDataAdapter::Clock::now());
    return HDF_SUCCESS;
}

int32_t HdfBatteryBackend::GetSnapshot(BatterySnapshot &snapshot)
{
    BatterySnapshot result {};
    Source source;
    int32_t ret = ReadAdapted(result, source);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    if (source == Source::WAITING || source == Source::UNAVAILABLE) {
        return source == Source::WAITING ? HDF_ERR_DEVICE_BUSY : HDF_DEV_ERR_NODATA;
    }
    snapshot = result;
    return HDF_SUCCESS;
}

int32_t HdfBatteryBackend::SetChargingLimit(const std::vector<V2_0::ChargingLimit> &limits)
{
    if (limits.empty()) {
        return HDF_ERR_INVALID_PARAM;
    }
    BatteryHdiLimits update {};
    for (const auto &limit : limits) {
        int32_t ret = AddChargingLimit(limit, update);
        if (ret != HDF_SUCCESS) {
            return ret;
        }
    }
    // Submit only after validating the whole batch. Retries may repeat a channel.
    return provider_.UpdateChargingLimits(update);
}

int32_t HdfBatteryBackend::FieldStatus(const BatterySnapshot &snapshot, uint32_t fields)
{
    uint32_t missing = fields & ~snapshot.validMask;
    if (missing == 0) {
        return HDF_SUCCESS;
    }
    if ((missing & BATTERY_GAUGE_FIELDS) && (snapshot.validMask & BATTERY_PRESENT) && !snapshot.present) {
        return HDF_DEV_ERR_NODATA;
    }
    for (int role = 0; role < BATTERY_ROLE_COUNT; ++role) {
        uint32_t supplied = role == BATTERY_GAUGE ? BATTERY_GAUGE_FIELDS : BATTERY_CHARGER_FIELDS;
        if (!(missing & supplied)) {
            continue;
        }
        switch (snapshot.devices[role].state) {
            case BATTERY_DEVICE_REGISTERED:
            case BATTERY_DEVICE_SUSPENDED:
                return HDF_ERR_DEVICE_BUSY;
            case BATTERY_DEVICE_OFFLINE:
                return HDF_DEV_ERR_NODATA;
            case BATTERY_DEVICE_ERROR:
                return HDF_ERR_IO;
            case BATTERY_DEVICE_STALE:
                return HDF_ERR_TIMEOUT;
            default:
                break;
        }
    }
    return HDF_ERR_NOT_SUPPORT;
}

int32_t HdfBatteryBackend::DecodeChargeType(const BatterySnapshot &snapshot, V2_0::ChargeType &type)
{
    int32_t ret = FieldStatus(snapshot, BATTERY_PLUG);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    // The snapshot reports the source, not a negotiated fast-charge mode.
    switch (snapshot.plugged) {
        case HDF_BATTERY_PLUG_NONE:
            type = V2_0::CHARGE_TYPE_NONE;
            return HDF_SUCCESS;
        case HDF_BATTERY_PLUG_USB:
        case HDF_BATTERY_PLUG_AC:
            type = V2_0::CHARGE_TYPE_WIRED_NORMAL;
            return HDF_SUCCESS;
        default:
            return HDF_ERR_NOT_SUPPORT;
    }
}

void HdfBatteryBackend::Run()
{
    bool connected = false;
    bool delivered = false;
    auto delay = NORMAL_CHECK;
    auto reconnect = RETRY_MIN;
    uint64_t lastSequence = 0; // Notification deduplication only, no retained battery values.
    Source lastSource = Source::UNAVAILABLE;
    for (;;) {
        bool force;
        {
            std::unique_lock<std::mutex> guard(mutex_);
            // Also reconcile missed events and detect a disappeared/restarted kernel service.
            wake_.wait_for(guard, delay, [this] { return pending_ || stopping_; });
            if (stopping_) {
                break;
            }
            pending_ = false;
            force = forceDelivery_;
            forceDelivery_ = false;
        }
        if (!connected) {
            connected = provider_.Open(Changed, this) == HDF_SUCCESS;
            delivered = false;
        }
        BatterySnapshot snapshot = {};
        Source source;
        if (!connected || ReadAdapted(snapshot, source) != HDF_SUCCESS) {
            provider_.Close();
            connected = false;
            delay = reconnect;
            reconnect = std::min(RECONNECT_MAX, reconnect * 2);
            continue;
        }
        reconnect = RETRY_MIN;
        if (source == Source::WAITING || source == Source::UNAVAILABLE) {
            // An empty registry is a valid reply, not a broken connection.
            delivered = false;
            delay = source == Source::WAITING ? EMPTY_CHECK : STARTUP_CHECK;
            continue;
        }
        // Subscribe before the first read. Reconnection always causes a fresh initial delivery.
        if (!delivered || force || source != lastSource || snapshot.sequence != lastSequence) {
            delivered = sink_(snapshot);
            lastSequence = snapshot.sequence;
            lastSource = source;
        }
        delay = delivered ? ReconcileInterval(snapshot) : RETRY_MIN;
    }
    provider_.Close(); // Context and listener outlive all queued event callbacks.
}
} // namespace OHOS::HDI::Battery::Hdf
