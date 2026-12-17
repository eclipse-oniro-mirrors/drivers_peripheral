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

#include "hdf_battery_provider.h"
#include "hdf_base.h"

namespace OHOS {
namespace HDI {
namespace Battery {
namespace Hdf {

HdfBatteryProvider::~HdfBatteryProvider()
{
    Close();
}

int32_t HdfBatteryProvider::Open(ChangedCallback callback, void *context)
{
    std::lock_guard<std::mutex> guard(ioMutex_);
    if (service_ != nullptr) {
        return HDF_ERR_DEVICE_BUSY;
    }
    service_ = HdfIoServiceBind(HDF_BATTERY_SERVICE);
    if (service_ == nullptr) {
        return HDF_ERR_INVALID_OBJECT;
    }
    {
        std::lock_guard<std::mutex> callbackGuard(callbackMutex_);
        callback_ = callback;
        callbackContext_ = context;
    }
    if (callback != nullptr) {
        listener_.onReceive = OnEvent;
        listener_.priv = this;
        int32_t ret = HdfDeviceRegisterEventListener(service_, &listener_);
        if (ret != HDF_SUCCESS) {
            HdfIoServiceRecycle(service_);
            service_ = nullptr;
            std::lock_guard<std::mutex> callbackGuard(callbackMutex_);
            callback_ = nullptr;
            callbackContext_ = nullptr;
            return ret;
        }
        listening_ = true;
    }
    return HDF_SUCCESS;
}

void HdfBatteryProvider::Close()
{
    HdfIoService *service;
    bool listening;
    {
        std::lock_guard<std::mutex> guard(callbackMutex_);
        callback_ = nullptr;
        callbackContext_ = nullptr;
    }
    {
        std::lock_guard<std::mutex> guard(ioMutex_);
        service = service_;
        listening = listening_;
        service_ = nullptr;
        listening_ = false;
    }
    /* Do not hold ioMutex_ while waiting for listener shutdown. */
    if (service != nullptr) {
        if (listening) {
            (void)HdfDeviceUnregisterEventListener(service, &listener_);
        }
        HdfIoServiceRecycle(service);
    }
    std::unique_lock<std::mutex> guard(callbackMutex_);
    callbackIdle_.wait(guard, [this] { return activeCallbacks_ == 0; });
}

int32_t HdfBatteryProvider::ReadSnapshot(BatterySnapshot &snapshot)
{
    std::lock_guard<std::mutex> guard(ioMutex_);
    if (service_ == nullptr || service_->dispatcher == nullptr || service_->dispatcher->Dispatch == nullptr) {
        return HDF_ERR_INVALID_OBJECT;
    }
    HdfSBuf *request = HdfSbufObtainDefaultSize();
    HdfSBuf *reply = HdfSbufObtainDefaultSize();
    int32_t ret = HDF_ERR_MALLOC_FAIL;
    if (request != nullptr && reply != nullptr) {
        if (!HdfSbufWriteUint32(request, HDF_BATTERY_VERSION) ||
            !HdfSbufWriteUint32(request, HDF_BATTERY_EXTENDED_SNAPSHOT_VERSION) ||
            !HdfSbufWriteUint32(request, HDF_BATTERY_REMAINING_SNAPSHOT_VERSION) ||
            !HdfSbufWriteUint32(request, HDF_BATTERY_INPUT_LIMITS_SNAPSHOT_VERSION) ||
            !HdfSbufWriteUint32(request, HDF_BATTERY_DEVICE_SNAPSHOT_VERSION)) {
            ret = HDF_ERR_IO;
        } else {
            ret = service_->dispatcher->Dispatch(&service_->object,
                HDF_BATTERY_GET_SNAPSHOT, request, reply);
            if (ret == HDF_SUCCESS && !BatteryReadSnapshot(reply, &snapshot)) {
                ret = HDF_ERR_IO;
            }
        }
    }
    if (request != nullptr) {
        HdfSbufRecycle(request);
    }
    if (reply != nullptr) {
        HdfSbufRecycle(reply);
    }
    return ret;
}

int32_t HdfBatteryProvider::ReadControlMode(bool &control)
{
    std::lock_guard<std::mutex> guard(ioMutex_);
    if (service_ == nullptr || service_->dispatcher == nullptr || service_->dispatcher->Dispatch == nullptr) {
        return HDF_ERR_INVALID_OBJECT;
    }
    HdfSBuf *request = HdfSbufObtainDefaultSize();
    HdfSBuf *reply = HdfSbufObtainDefaultSize();
    int32_t ret = HDF_ERR_MALLOC_FAIL;
    if (request != nullptr && reply != nullptr) {
        ret = HdfSbufWriteUint32(request, HDF_BATTERY_VERSION) ?
            service_->dispatcher->Dispatch(&service_->object, HDF_BATTERY_GET_MANAGEMENT, request, reply) : HDF_ERR_IO;
        if (ret == HDF_SUCCESS && !BatteryReadControlMode(reply, &control)) {
            ret = HDF_ERR_IO;
        }
    }
    if (request != nullptr) {
        HdfSbufRecycle(request);
    }
    if (reply != nullptr) {
        HdfSbufRecycle(reply);
    }
    return ret;
}

int32_t HdfBatteryProvider::UpdateChargingLimits(const BatteryHdiLimits &limits)
{
    std::lock_guard<std::mutex> guard(ioMutex_);
    if (service_ == nullptr || service_->dispatcher == nullptr || service_->dispatcher->Dispatch == nullptr) {
        return HDF_ERR_INVALID_OBJECT;
    }
    HdfSBuf *request = HdfSbufObtainDefaultSize();
    if (request == nullptr) {
        return HDF_ERR_MALLOC_FAIL;
    }
    int32_t ret = BatteryWriteHdiLimits(request, &limits) ?
        service_->dispatcher->Dispatch(&service_->object, HDF_BATTERY_UPDATE_HDI_LIMITS, request, nullptr) : HDF_ERR_IO;
    HdfSbufRecycle(request);
    return ret;
}

int HdfBatteryProvider::OnEvent(HdfDevEventlistener *listener, HdfIoService *service,
    uint32_t id, HdfSBuf *data)
{
    uint32_t version = 0;
    (void)service;
    if (listener == nullptr || listener->priv == nullptr || data == nullptr ||
        id != HDF_BATTERY_EVENT_CHANGED || !HdfSbufReadUint32(data, &version) ||
        version != HDF_BATTERY_VERSION) {
        return HDF_ERR_INVALID_PARAM;
    }
    auto *self = static_cast<HdfBatteryProvider *>(listener->priv);
    ChangedCallback callback;
    void *context;
    {
        std::lock_guard<std::mutex> guard(self->callbackMutex_);
        callback = self->callback_;
        context = self->callbackContext_;
        if (callback == nullptr) {
            return HDF_SUCCESS;
        }
        ++self->activeCallbacks_;
    }
    callback(context);
    {
        std::lock_guard<std::mutex> guard(self->callbackMutex_);
        --self->activeCallbacks_;
        self->callbackIdle_.notify_all();
    }
    return HDF_SUCCESS;
}

} // namespace Hdf
} // namespace Battery
} // namespace HDI
} // namespace OHOS
