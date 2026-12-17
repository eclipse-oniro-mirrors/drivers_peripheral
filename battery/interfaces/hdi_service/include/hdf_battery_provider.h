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

#ifndef HDI_HDF_BATTERY_PROVIDER_H
#define HDI_HDF_BATTERY_PROVIDER_H

#include <mutex>
#include <condition_variable>
#include "hdf_battery_protocol.h"
#include "hdf_io_service_if.h"

namespace OHOS {
namespace HDI {
namespace Battery {
namespace Hdf {

/* Optional low-level client, not an IBatteryInterface implementation.
 * The notification callback must ONLY queue work: do not ReadSnapshot/Open/Close there.
 * The context must outlive Close(). Serialize Open/Close from the owning HDI lifecycle. */
class HdfBatteryProvider final {
public:
    using ChangedCallback = void (*)(void *context);
    HdfBatteryProvider() = default;
    ~HdfBatteryProvider();
    HdfBatteryProvider(const HdfBatteryProvider &) = delete;
    HdfBatteryProvider &operator=(const HdfBatteryProvider &) = delete;

    int32_t Open(ChangedCallback callback = nullptr, void *context = nullptr);
    void Close();
    int32_t ReadSnapshot(BatterySnapshot &snapshot);
    int32_t ReadControlMode(bool &control);
    int32_t UpdateChargingLimits(const BatteryHdiLimits &limits);

private:
    static int OnEvent(HdfDevEventlistener *listener, HdfIoService *service, uint32_t id, HdfSBuf *data);
    std::mutex ioMutex_;
    std::mutex callbackMutex_;
    std::condition_variable callbackIdle_;
    uint32_t activeCallbacks_ = 0;
    HdfIoService *service_ = nullptr;
    HdfDevEventlistener listener_ = {};
    bool listening_ = false;
    ChangedCallback callback_ = nullptr;
    void *callbackContext_ = nullptr;
};

} // namespace Hdf
} // namespace Battery
} // namespace HDI
} // namespace OHOS
#endif
