/* SPDX-License-Identifier: Apache-2.0 */
#ifndef HDI_HDF_BATTERY_DATA_ADAPTER_H
#define HDI_HDF_BATTERY_DATA_ADAPTER_H

#include <chrono>
#include <optional>
#include "hdf_battery_provider.h"

namespace OHOS::HDI::Battery::Hdf {
// HDI-local state. Never keep an old measurement for use in a later snapshot.
class HdfBatteryDataAdapter final {
public:
    using Clock = std::chrono::steady_clock;
    enum class Source { WAITING, MOCK, HARDWARE, UNAVAILABLE };

    // The backend serializes raw reads and adaptation for queries and callbacks.
    Source Adapt(BatterySnapshot &snapshot, HdfBatteryProvider &provider, Clock::time_point now);
    void Disconnect();

private:
    std::optional<Clock::time_point> emptySince_;
    bool mockBlocked_ = false;
    bool chargerSeen_ = false;
};
} // namespace OHOS::HDI::Battery::Hdf
#endif
