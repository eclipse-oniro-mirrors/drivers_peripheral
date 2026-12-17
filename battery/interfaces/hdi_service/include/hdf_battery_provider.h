/* SPDX-License-Identifier: Apache-2.0 */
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
