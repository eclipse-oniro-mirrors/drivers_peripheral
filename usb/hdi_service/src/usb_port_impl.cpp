/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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

#include "usb_port_impl.h"

#include <cerrno>
#include <climits>
#include <fcntl.h>
#include <hdf_base.h>
#include <hdf_log.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "ddk_device_manager.h"
#include "ddk_pnp_listener_mgr.h"
#include "ddk_uevent_handle.h"
#include "device_resource_if.h"
#include "hitrace_meter.h"
#include "ipc_skeleton.h"
#include "parameter.h"
#include "parameters.h"
#include "usbd_wrapper.h"

#define HDF_LOG_TAG UsbPortImpl
constexpr int32_t DEFAULT_DEVICE_ROLE = 2;
using namespace OHOS::HiviewDFX;
bool g_productFlag = false;
namespace OHOS {
namespace HDI {
namespace Usb {
namespace V2_0 {
UsbdSubscriber UsbPortImpl::subscribers_[MAX_SUBSCRIBER] = {{0}};
std::shared_mutex UsbPortImpl::subscribersMutex_;
std::mutex UsbPortImpl::subscriberOpMutex_;
bool UsbPortImpl::isGadgetConnected_ = false;
std::vector<int32_t> usbPid_;
extern "C" IUsbPortInterface *UsbPortInterfaceImplGetInstance(void)
{
    using OHOS::HDI::Usb::V2_0::UsbPortImpl;
    UsbPortImpl *service = new (std::nothrow) UsbPortImpl();
    if (service == nullptr) {
        return nullptr;
    }
    return service;
}

UsbPortImpl::UsbPortImpl() : device_(nullptr) {}

UsbPortImpl::~UsbPortImpl() {}

int32_t UsbPortImpl::SetPortRole(int32_t portId, int32_t powerRole, int32_t dataRole)
{
    HDF_LOGI("%{public}s: enter: portId: %{public}d, powerRole: %{public}d, dataRole: %{public}d",
        __func__, portId, powerRole, dataRole);
    // SetPortRole does not hold subscriberOpMutex_, so Unbind/OnRemoteDied may clear the
    // slot fields concurrently. Reading the raw array unlocked would race on the
    // non-atomic sptr member, so copy the subscriber pointers under the shared lock.
    // Only the subscriber field is copied: the callees read nothing else, and skipping
    // usbPnpListener avoids racing with DdkListenerMgrRemove mutating its listNode
    // outside the slot lock, which a whole-struct copy would read.
    UsbdSubscriber subscriberSnapshot[MAX_SUBSCRIBER] = {};
    {
        std::shared_lock<std::shared_mutex> lock(subscribersMutex_);
        for (int32_t i = 0; i < MAX_SUBSCRIBER; i++) {
            subscriberSnapshot[i].subscriber = subscribers_[i].subscriber;
        }
    }
    int32_t ret = 0;
    if (g_productFlag) {
        ret = V1_2::UsbdPorts::GetInstance().SetPort(
            portId, powerRole, dataRole, subscriberSnapshot, MAX_SUBSCRIBER);
    } else {
        ret = V1_2::UsbdPort::GetInstance().SetUsbPort(
            portId, powerRole, dataRole, subscriberSnapshot, MAX_SUBSCRIBER);
    }

    if (ret != HDF_SUCCESS) {
        HDF_LOGE("%{public}s:SetUsbPort failed, ret:%{public}d", __func__, ret);
        return ret;
    }

    return HDF_SUCCESS;
}

int32_t UsbPortImpl::QueryPort(int32_t &portId, int32_t &powerRole, int32_t &dataRole, int32_t &mode)
{
    HDF_LOGI("%{public}s: enter", __func__);
    int32_t ret = 0;
    if (g_productFlag) {
        ret = V1_2::UsbdPorts::GetInstance().QueryPort(portId, powerRole, dataRole, mode);
    } else {
        ret = V1_2::UsbdPort::GetInstance().QueryPort(portId, powerRole, dataRole, mode);
    }
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("%{public}s:QueryPort failed, ret:%{public}d", __func__, ret);
        return ret;
    }

    return HDF_SUCCESS;
}

int32_t UsbPortImpl::QueryPorts(std::vector<UsbPort>& portList)
{
    HDF_LOGI("%{public}s: enter", __func__);
    int32_t ret = 0;
    if (g_productFlag) {
        ret = V1_2::UsbdPorts::GetInstance().QueryPorts(portList);
        if (ret != HDF_SUCCESS) {
            HDF_LOGE("%{public}s:QueryPorts failed, ret:%{public}d", __func__, ret);
            return ret;
        }
        if (!portList.empty()) {
            portList[0].usbPortStatus.currentDataRole = DEFAULT_DEVICE_ROLE;
        }
        return HDF_SUCCESS;
    }

    int32_t portId = 0;
    int32_t powerRole = 0;
    int32_t dataRole = 0;
    int32_t mode = 0;
    ret = V1_2::UsbdPort::GetInstance().QueryPort(portId, powerRole, dataRole, mode);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("%{public}s:QueryPorts failed, ret:%{public}d", __func__, ret);
        return ret;
    }

    UsbPort port;
    port.id = portId;
    int32_t supportedModes = 0;
    ret = V1_2::UsbdPort::GetInstance().GetSupportedModes(supportedModes);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("%{public}s:GetSupportedModes, ret:%{public}d", __func__, ret);
        return ret;
    }
    port.supportedModes = supportedModes;
    port.usbPortStatus.currentMode = mode;
    port.usbPortStatus.currentPowerRole = powerRole;
    port.usbPortStatus.currentDataRole = dataRole;
    portList.push_back(port);
    return HDF_SUCCESS;
}

void UsbPortImpl::UsbDeathRecipient::OnRemoteDied(const wptr<IRemoteObject> &object)
{
    std::lock_guard<std::mutex> opLock(UsbPortImpl::subscriberOpMutex_);
    sptr<IRemoteObject::DeathRecipient> self;
    int32_t i;
    {
        std::unique_lock<std::shared_mutex> lock(UsbPortImpl::subscribersMutex_);
        for (i = 0; i < MAX_SUBSCRIBER; i++) {
            if (UsbPortImpl::subscribers_[i].subscriber == deathSubscriber_) {
                break;
            }
        }
        if (i == MAX_SUBSCRIBER) {
            HDF_LOGE("%{public}s: current subscriber not bind", __func__);
            return;
        }
        // Hold a self reference so this object cannot be freed before the callback returns
        self = sptr<IRemoteObject::DeathRecipient>(
            static_cast<UsbDeathRecipient *>(subscribers_[i].deathRecipient));
        subscribers_[i].subscriber = nullptr;
        subscribers_[i].remote = nullptr;
        subscribers_[i].deathRecipient = nullptr;
        subscribers_[i].impl = nullptr;
        HDF_LOGI("%{public}s: remote died, unbind port subscriber, index: %{public}d.", __func__, i);
    }
    // usbPnpListener.callBack/priv must stay valid while the listener is still linked in
    // the global list (same ordering requirement as Unbind): DdkListenerMgrNotifyAll
    // invokes listener->callBack(listener->priv, ...) under listMutex, and with the
    // subscriber field already cleared such callbacks bail out via the null check.
    // DdkListenerMgrRemove waits for in-flight notify callbacks and unlinks the node,
    // so only after it returns is it safe to clear callBack/priv.
    if (DdkListenerMgrRemove(&subscribers_[i].usbPnpListener) != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: remove listener failed", __func__);
    }
    {
        std::unique_lock<std::shared_mutex> lock(subscribersMutex_);
        subscribers_[i].usbPnpListener.callBack = nullptr;
        subscribers_[i].usbPnpListener.priv = nullptr;
    }
}

int32_t UsbPortImpl::UsbdPnpLoaderEventReceived(void *priv, uint32_t id, HdfSBuf *data)
{
    HDF_LOGI("%{public}s: enter %{public}u", __func__, id);
    UsbdSubscriber *usbdSubscriber = static_cast<UsbdSubscriber *>(priv);
    sptr<IUsbdSubscriber> subscriber = GetUsbdSubscriber(usbdSubscriber);
    if (subscriber == nullptr) {
        HDF_LOGE("%{public}s: subscriber is nullptr, %{public}d", __func__, __LINE__);
        return HDF_FAILURE;
    }

    int32_t ret = HDF_SUCCESS;
    if (id == USB_PNP_DRIVER_PORT_HOST) {
        HITRACE_METER_NAME(HITRACE_TAG_HDF, "USB_PNP_DRIVER_PORT_HOST");
        if (g_productFlag) {
            return V1_2::UsbdPorts::GetInstance().UpdatePort(PORT_MODE_HOST, subscriber);
        } else {
            return V1_2::UsbdPort::GetInstance().UpdateUsbPort(PORT_MODE_HOST, subscriber);
        }
    } else if (id == USB_PNP_DRIVER_PORT_DEVICE) {
        HITRACE_METER_NAME(HITRACE_TAG_HDF, "USB_PNP_DRIVER_PORT_DEVICE");
        if (g_productFlag) {
            return V1_2::UsbdPorts::GetInstance().UpdatePort(PORT_MODE_DEVICE, subscriber);
        } else {
            return V1_2::UsbdPort::GetInstance().UpdateUsbPort(PORT_MODE_DEVICE, subscriber);
        }
    } else {
        HDF_LOGW("%{public}s: port not support this id %{public}u", __func__, id);
        return HDF_ERR_NOT_SUPPORT;
    }
    return ret;
}

int32_t UsbPortImpl::BindUsbdPortSubscriber(const sptr<IUsbdSubscriber> &subscriber)
{
    HDF_LOGI("%{public}s: enter", __func__);
    if (subscriber == nullptr) {
        HDF_LOGE("%{public}s:subscriber is  null", __func__);
        return HDF_ERR_INVALID_PARAM;
    }
    const sptr<IRemoteObject> &remote = OHOS::HDI::hdi_objcast<IUsbdSubscriber>(subscriber);
    std::lock_guard<std::mutex> opLock(subscriberOpMutex_);
    int32_t i;
    {
        std::unique_lock<std::shared_mutex> lock(subscribersMutex_);
        i = FindSubscriberIndex(remote);
        if (i < MAX_SUBSCRIBER) {
            HDF_LOGI("%{public}s: current subscriber was bind", __func__);
            return HDF_SUCCESS;
        }
        i = FindFreeSubscriberIndex();
        if (i == MAX_SUBSCRIBER) {
            HDF_LOGE("%{public}s: too many listeners", __func__);
            return HDF_ERR_OUT_OF_RANGE;
        }
        int32_t ret = RegisterSubscriber(i, subscriber, remote);
        if (ret != HDF_SUCCESS) {
            return ret;
        }
    }
    // DdkListenerMgrAdd invokes UsbdPnpLoaderEventReceived -> GetUsbdSubscriber synchronously,
    // so it must not be called while holding subscribersMutex_, or the same thread would
    // deadlock on the second lock acquisition. The whole bind is serialized by
    // subscriberOpMutex_, so Unbind/OnRemoteDied cannot clean up the slot being registered.
    if (DdkListenerMgrAdd(&subscribers_[i].usbPnpListener) != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: register listerer failed", __func__);
        CleanupSubscriber(i, subscriber, remote);
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

sptr<IUsbdSubscriber> UsbPortImpl::GetUsbdSubscriber(UsbdSubscriber *usbdSubscriber)
{
    std::shared_lock<std::shared_mutex> lock(subscribersMutex_);
    return usbdSubscriber->subscriber;
}

int32_t UsbPortImpl::FindSubscriberIndex(const sptr<IRemoteObject> &remote)
{
    for (int32_t i = 0; i < MAX_SUBSCRIBER; i++) {
        if (subscribers_[i].remote == remote) {
            return i;
        }
    }
    return MAX_SUBSCRIBER;
}

int32_t UsbPortImpl::FindFreeSubscriberIndex()
{
    for (int32_t i = 0; i < MAX_SUBSCRIBER; i++) {
        if (subscribers_[i].subscriber == nullptr) {
            return i;
        }
    }
    return MAX_SUBSCRIBER;
}

int32_t UsbPortImpl::RegisterSubscriber(int32_t i, const sptr<IUsbdSubscriber> &subscriber,
    const sptr<IRemoteObject> &remote)
{
    subscribers_[i].subscriber = subscriber;
    subscribers_[i].impl = this;
    subscribers_[i].usbPnpListener.callBack = UsbdPnpLoaderEventReceived;
    subscribers_[i].usbPnpListener.priv = &subscribers_[i];
    subscribers_[i].remote = remote;
    sptr<IRemoteObject::DeathRecipient> recipient(new (std::nothrow) UsbPortImpl::UsbDeathRecipient(subscriber));
    if (recipient == nullptr) {
        HDF_LOGE("%{public}s: new deathRecipient failed", __func__);
        subscribers_[i].subscriber = nullptr;
        subscribers_[i].impl = nullptr;
        subscribers_[i].remote = nullptr;
        subscribers_[i].usbPnpListener.callBack = nullptr;
        subscribers_[i].usbPnpListener.priv = nullptr;
        return HDF_FAILURE;
    }
    // The slot keeps a raw pointer; the refcount is owned by recipient/AddDeathRecipient,
    // and cleanup rebuilds an sptr from the raw pointer to take the ownership back.
    subscribers_[i].deathRecipient = recipient.GetRefPtr();
    bool result = subscribers_[i].remote->AddDeathRecipient(recipient);
    if (!result) {
        HDF_LOGE("%{public}s:AddUsbDeathRecipient failed", __func__);
        subscribers_[i].deathRecipient = nullptr;
        subscribers_[i].subscriber = nullptr;
        subscribers_[i].impl = nullptr;
        subscribers_[i].remote = nullptr;
        subscribers_[i].usbPnpListener.callBack = nullptr;
        subscribers_[i].usbPnpListener.priv = nullptr;
        return HDF_FAILURE;
    }
    HDF_LOGI("%{public}s: index = %{public}d", __func__, i);
    return HDF_SUCCESS;
}

void UsbPortImpl::CleanupSubscriber(int32_t i, const sptr<IUsbdSubscriber> &subscriber,
    const sptr<IRemoteObject> &remote)
{
    // DdkListenerMgrAdd may have inserted the listener into the global list before failing,
    // so Remove is required here to clear the partial registration
    (void)DdkListenerMgrRemove(&subscribers_[i].usbPnpListener);
    std::unique_lock<std::shared_mutex> lock(subscribersMutex_);
    if (subscribers_[i].subscriber != subscriber) {
        return;
    }
    if (subscribers_[i].deathRecipient != nullptr) {
        sptr<IRemoteObject::DeathRecipient> recipient(
            static_cast<UsbDeathRecipient *>(subscribers_[i].deathRecipient));
        remote->RemoveDeathRecipient(recipient);
        subscribers_[i].deathRecipient = nullptr;
    }
    subscribers_[i].subscriber = nullptr;
    subscribers_[i].remote = nullptr;
    subscribers_[i].impl = nullptr;
    subscribers_[i].usbPnpListener.callBack = nullptr;
    subscribers_[i].usbPnpListener.priv = nullptr;
}

int32_t UsbPortImpl::UnbindUsbdPortSubscriber(const sptr<IUsbdSubscriber> &subscriber)
{
    HDF_LOGI("%{public}s: enter", __func__);
    if (subscriber == nullptr) {
        HDF_LOGE("%{public}s:subscriber is  null", __func__);
        return HDF_ERR_INVALID_PARAM;
    }
    const sptr<IRemoteObject> &remote = OHOS::HDI::hdi_objcast<IUsbdSubscriber>(subscriber);
    std::lock_guard<std::mutex> opLock(subscriberOpMutex_);
    int32_t i;
    {
        std::unique_lock<std::shared_mutex> lock(subscribersMutex_);
        i = FindSubscriberIndex(remote);
        if (i == MAX_SUBSCRIBER) {
            HDF_LOGE("%{public}s: current subscriber not bind", __func__);
            return HDF_DEV_ERR_NO_DEVICE;
        }
        // Rebuild an explicit sptr from the raw slot pointer to take the ownership back;
        // an implicit temporary sptr would unbalance the refcount and cause use-after-free
        sptr<IRemoteObject::DeathRecipient> recipient(
            static_cast<UsbDeathRecipient *>(subscribers_[i].deathRecipient));
        bool result = remote->RemoveDeathRecipient(recipient);
        if (!result) {
            HDF_LOGE("%{public}s:RemoveUsbDeathRecipient failed", __func__);
            return HDF_FAILURE;
        }
        subscribers_[i].subscriber = nullptr;
        subscribers_[i].remote = nullptr;
        subscribers_[i].deathRecipient = nullptr;
        subscribers_[i].impl = nullptr;
        HDF_LOGI("%{public}s: unbind port subscriber, index: %{public}d.", __func__, i);
    }
    // usbPnpListener.callBack/priv must stay valid while the listener is still linked in
    // the global list: DdkListenerMgrNotifyAll invokes listener->callBack(listener->priv,
    // ...) under listMutex, so clearing them before removal would crash a concurrent
    // notify thread. With subscriber already cleared, such callbacks bail out via the
    // null check in UsbdPnpLoaderEventReceived. DdkListenerMgrRemove waits for in-flight
    // notify callbacks and unlinks the node, so only after it returns is it safe to
    // clear callBack/priv.
    // DdkListenerMgrRemove only fails when the node is not in the global list, in which
    // case no notify thread can reach this listener any more and clearing the fields is
    // safe; still clear callBack/priv to leave the slot fully cleaned up, then report
    // the removal failure through the original return value contract.
    bool listenerRemoved = DdkListenerMgrRemove(&subscribers_[i].usbPnpListener) == HDF_SUCCESS;
    if (!listenerRemoved) {
        HDF_LOGE("%{public}s: remove listener failed", __func__);
    }
    {
        std::unique_lock<std::shared_mutex> lock(subscribersMutex_);
        subscribers_[i].usbPnpListener.callBack = nullptr;
        subscribers_[i].usbPnpListener.priv = nullptr;
    }
    return listenerRemoved ? HDF_SUCCESS : HDF_FAILURE;
}

void UsbPortImpl::ParsePortPath()
{
    HDF_LOGI("%{public}s: enter", __func__);
    const char *path_ = nullptr;
    const char *pathDef_ = nullptr;
    struct DeviceResourceIface *iface = DeviceResourceGetIfaceInstance(HDF_CONFIG_SOURCE);
    if (iface == nullptr) {
        HDF_LOGE("%{public}s: iface is nullptr", __func__);
        return;
    }

    if (device_ == nullptr) {
        HDF_LOGE("%{public}s: device_ is nullptr", __func__);
        return;
    }
    if (iface->GetString(device_->property, "port_file_path", &path_, pathDef_) != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: read port_file_path failed", __func__);
        return;
    }
    HDF_LOGI("%{public}s: parsePortPath path_=%{public}s", __func__, path_);

    if (strcmp(path_, "/sys/class/dual_role_pd/") == 0) {
        g_productFlag = true;
        V1_2::UsbdPorts::GetInstance().setPortPath(path_);
        return;
    }

    g_productFlag = false;
    V1_2::UsbdPort::GetInstance().setPortPath(path_);
    return;
}

int32_t UsbPortImpl::UsbdEventHandle(const sptr<UsbPortImpl> &inst)
{
    HDF_LOGI("%{public}s: enter", __func__);
    inst->ParsePortPath();
    return HDF_SUCCESS;
}
} // namespace V2_0
} // namespace Usb
} // namespace HDI
} // namespace OHOS
