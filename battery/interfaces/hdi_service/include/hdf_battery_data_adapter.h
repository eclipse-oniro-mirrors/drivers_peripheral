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

#ifndef HDI_HDF_BATTERY_DATA_ADAPTER_H
#define HDI_HDF_BATTERY_DATA_ADAPTER_H

#include <chrono>
#include <functional>
#include <optional>
#include <utility>
#include "hdf_battery_protocol.h"

namespace OHOS::HDI::Battery::Hdf {
// HDI-local state. Never keep an old measurement for use in a later snapshot.
class HdfBatteryDataAdapter final {
public:
    using Clock = std::chrono::steady_clock;
    enum class Source { WAITING, MOCK, HARDWARE, UNAVAILABLE };
    using ControlModeReader = std::function<int32_t(bool &)>;

    explicit HdfBatteryDataAdapter(ControlModeReader reader) : readControlMode_(std::move(reader)) {}

    // The backend serializes raw reads and adaptation for queries and callbacks.
    Source Adapt(BatterySnapshot &snapshot, Clock::time_point now);
    void Disconnect();

private:
    ControlModeReader readControlMode_;
    std::optional<Clock::time_point> emptySince_;
    bool mockBlocked_ = false;
    bool chargerSeen_ = false;
};
} // namespace OHOS::HDI::Battery::Hdf
#endif
