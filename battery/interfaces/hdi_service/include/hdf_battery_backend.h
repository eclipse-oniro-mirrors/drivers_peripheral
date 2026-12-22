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

#ifndef HDI_HDF_BATTERY_BACKEND_H
#define HDI_HDF_BATTERY_BACKEND_H

#include <condition_variable>
#include <functional>
#include <thread>
#include <vector>
#include "hdf_battery_data_adapter.h"
#include "hdf_battery_provider.h"
#include "v2_0/types.h"

namespace OHOS::HDI::Battery::Hdf {
/* Owns transport recovery and callback delivery, never a battery data cache.
 * Start/Stop belong to one lifecycle thread. GetSnapshot may run concurrently.
 * The worker calls the sink synchronously without the read lock. A stalled Update
 * IPC delays event delivery, polling and Stop(), but not direct GetSnapshot calls.
 * The sink must not destroy this backend or call Stop from its worker thread.
 */
class HdfBatteryBackend final {
public:
    // Return false to retry delivery of the latest snapshot on the next refresh.
    using Sink = std::function<bool(const BatterySnapshot &)>;
    explicit HdfBatteryBackend(Sink sink) : sink_(std::move(sink)) {}
    ~HdfBatteryBackend() { Stop(); }
    void Start();
    void Stop();
    void Refresh();
    int32_t GetSnapshot(BatterySnapshot &snapshot);
    int32_t SetChargingLimit(const std::vector<V2_0::ChargingLimit> &limits);
    static int32_t FieldStatus(const BatterySnapshot &snapshot, uint32_t fields);
    static int32_t DecodeChargeType(const BatterySnapshot &snapshot, V2_0::ChargeType &type);
private:
    using Source = HdfBatteryDataAdapter::Source;
    int32_t ReadAdapted(BatterySnapshot &snapshot, Source &source);
    static void Changed(void *context);
    void Run();
    HdfBatteryProvider provider_;
    HdfBatteryDataAdapter adapter_ { [this](bool &control) { return provider_.ReadControlMode(control); } };
    std::mutex readMutex_;
    Sink sink_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::thread worker_;
    bool stopping_ = false;
    bool pending_ = true;
    bool forceDelivery_ = true;
};
} // namespace OHOS::HDI::Battery::Hdf
#endif
