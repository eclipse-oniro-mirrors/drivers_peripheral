/*
 * Copyright (c) 2022 Huawei Device Co., Ltd.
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

#include "battery_interface_impl.h"
#include "battery_log.h"
#ifndef BATTERY_USE_HDF_BACKEND
#include "battery_config.h"
#include "battery_xcollie.h"
#endif

namespace OHOS {
namespace HDI {
namespace Battery {
namespace V2_0 {
namespace {
#ifdef BATTERY_USE_HDF_BACKEND
BatteryHealthState Health(int32_t value)
{
    switch (value) {
        case HDF_BATTERY_HEALTH_GOOD: return BATTERY_HEALTH_GOOD;
        case HDF_BATTERY_HEALTH_OVERHEAT: return BATTERY_HEALTH_OVERHEAT;
        case HDF_BATTERY_HEALTH_OVERVOLTAGE: return BATTERY_HEALTH_OVERVOLTAGE;
        case HDF_BATTERY_HEALTH_COLD: return BATTERY_HEALTH_COLD;
        case HDF_BATTERY_HEALTH_DEAD: return BATTERY_HEALTH_DEAD;
        default: return BATTERY_HEALTH_UNKNOWN;
    }
}

BatteryChargeState Charge(int32_t value)
{
    switch (value) {
        case HDF_BATTERY_STATUS_CHARGING: return CHARGE_STATE_ENABLE;
        case HDF_BATTERY_STATUS_DISCHARGING: return CHARGE_STATE_NONE;
        case HDF_BATTERY_STATUS_NOT_CHARGING: return CHARGE_STATE_DISABLE;
        case HDF_BATTERY_STATUS_FULL: return CHARGE_STATE_FULL;
        default: return CHARGE_STATE_NONE;
    }
}

BatteryPluggedType Plug(int32_t value)
{
    switch (value) {
        case HDF_BATTERY_PLUG_AC: return PLUGGED_TYPE_AC;
        case HDF_BATTERY_PLUG_USB: return PLUGGED_TYPE_USB;
        case HDF_BATTERY_PLUG_WIRELESS: return PLUGGED_TYPE_WIRELESS;
        default: return PLUGGED_TYPE_NONE;
    }
}

BatteryInfo Convert(const BatterySnapshot& snapshot)
{
    BatteryInfo info = {};
    info.capacity = snapshot.capacityPercent;
    info.voltage = snapshot.voltageUv;
    info.curNow = snapshot.currentUa;
    info.curAverage = (snapshot.validMask & BATTERY_CURRENT_AVERAGE) ? snapshot.currentAverageUa : -1;
    info.temperature = snapshot.temperatureDeciC;
    info.present = snapshot.present;
    info.healthState = (snapshot.validMask & BATTERY_HEALTH) ? Health(snapshot.health) : BATTERY_HEALTH_UNKNOWN;
    info.chargeState = Charge(snapshot.status);
    info.pluggedType = Plug(snapshot.plugged);
    info.pluggedMaxCurrent = (snapshot.validMask & BATTERY_INPUT_LIMITS) ? snapshot.pluggedMaxCurrentUa : -1;
    info.pluggedMaxVoltage = (snapshot.validMask & BATTERY_INPUT_LIMITS) ? snapshot.pluggedMaxVoltageUv : -1;
    info.remainEnergy = (snapshot.validMask & BATTERY_REMAINING_CAPACITY) ? snapshot.remainingCapacityUah : -1;
    // Match the vendor's charge_counter, which exposes charge_now with a minimum of 1 uAh.
    info.chargeCounter = info.remainEnergy == 0 ? 1 : info.remainEnergy;
    info.totalEnergy = (snapshot.validMask & BATTERY_FULL_CAPACITY) ? snapshot.fullCapacityUah : -1;
    if (snapshot.validMask & BATTERY_TECHNOLOGY) {
        info.technology = snapshot.technology;
    }
    return info;
}

// HDI BatteryInfo has no validity mask. Wait for a complete update before
// passing the battery state to callers that use it for shutdown decisions.
int32_t HdfSnapshotStatus(const BatterySnapshot& snapshot)
{
    constexpr uint32_t required = BATTERY_CAPACITY | BATTERY_VOLTAGE | BATTERY_CURRENT |
        BATTERY_TEMPERATURE | BATTERY_PRESENT | BATTERY_STATUS | BATTERY_PLUG;
    return OHOS::HDI::Battery::Hdf::HdfBatteryBackend::FieldStatus(snapshot, required);
}
#else
sptr<BatteryInterfaceImpl::BatteryDeathRecipient> g_deathRecipient = nullptr;
std::atomic_bool g_isHdiStart = false;
#endif
}

extern "C" IBatteryInterface *BatteryInterfaceImplGetInstance(void)
{
    using OHOS::HDI::Battery::V2_0::BatteryInterfaceImpl;
    BatteryInterfaceImpl *service = new (std::nothrow) BatteryInterfaceImpl();
    if (service == nullptr) {
        return nullptr;
    }

    if (service->Init() != HDF_SUCCESS) {
        delete service;
        return nullptr;
    }

    return service;
}

int32_t BatteryInterfaceImpl::Init()
{
#ifdef BATTERY_USE_HDF_BACKEND
    backend_.Start();
    return HDF_SUCCESS;
#else
    powerSupplyProvider_ = std::make_unique<OHOS::HDI::Battery::V2_0::PowerSupplyProvider>();
    if (powerSupplyProvider_ == nullptr) {
        BATTERY_HILOGE(COMP_HDI, "make_unique PowerSupplyProvider error");
        return HDF_ERR_MALLOC_FAIL;
    }
    powerSupplyProvider_->InitBatteryPath();
    powerSupplyProvider_->InitPowerSupplySysfs();

    auto& batteryConfig = BatteryConfig::GetInstance();
    batteryConfig.ParseConfig();

    loop_ = std::make_unique<OHOS::HDI::Battery::V2_0::BatteryThread>();
    if (loop_ == nullptr) {
        BATTERY_HILOGE(COMP_HDI, "make_unique BatteryThread error");
        return HDF_ERR_MALLOC_FAIL;
    }

    if (batteryCallback_ != nullptr) {
        loop_->InitCallback(batteryCallback_);
    } else {
        BATTERY_HILOGW(COMP_HDI, "batteryCallback_ is nullptr");
    }
    loop_->StartThread(this);

    return HDF_SUCCESS;
#endif
}

int32_t BatteryInterfaceImpl::Register(const sptr<IBatteryCallback>& callback)
{
#ifdef BATTERY_USE_HDF_BACKEND
    if (callback == nullptr) {
        return HDF_ERR_INVALID_PARAM;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (batteryCallback_ != nullptr) {
            return HDF_ERR_DEVICE_BUSY;
        }
        auto remote = OHOS::HDI::hdi_objcast<IBatteryCallback>(callback);
        if (remote != nullptr && remote->IsProxyObject()) {
            sptr<BatteryDeathRecipient> recipient = new (std::nothrow) BatteryDeathRecipient(this, ++callbackGeneration_);
            if (recipient == nullptr) {
                return HDF_ERR_MALLOC_FAIL;
            }
            if (!remote->AddDeathRecipient(recipient)) {
                return HDF_FAILURE;
            }
            deathRecipient_ = recipient;
        }
        batteryCallback_ = callback;
    }
    backend_.Refresh();
    return HDF_SUCCESS;
#else
    std::lock_guard<std::mutex> lock(mutex_);
    if (callback == nullptr) {
        BATTERY_HILOGW(FEATURE_BATT_INFO, "callback is nullptr");
        return HDF_ERR_INVALID_PARAM;
    }
    if (!g_isHdiStart) {
        batteryCallback_ = callback;
        loop_->InitCallback(batteryCallback_);

        g_deathRecipient = new BatteryInterfaceImpl::BatteryDeathRecipient(this);
        if (g_deathRecipient == nullptr) {
            BATTERY_HILOGE(COMP_HDI, "Failed to allocate BatteryDeathRecipient");
            return HDF_ERR_MALLOC_FAIL;
        }
        AddBatteryDeathRecipient(batteryCallback_);
        g_isHdiStart = true;
    }
    return HDF_SUCCESS;
#endif
}

int32_t BatteryInterfaceImpl::UnRegister()
{
#ifdef BATTERY_USE_HDF_BACKEND
    sptr<IBatteryCallback> callback;
    sptr<BatteryDeathRecipient> recipient;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        callback = batteryCallback_;
        recipient = deathRecipient_;
        batteryCallback_ = nullptr;
        deathRecipient_ = nullptr;
        ++callbackGeneration_;
    }
    if (callback != nullptr && recipient != nullptr) {
        auto remote = OHOS::HDI::hdi_objcast<IBatteryCallback>(callback);
        if (remote != nullptr) {
            remote->RemoveDeathRecipient(recipient);
        }
    }
    return HDF_SUCCESS;
#else
    std::lock_guard<std::mutex> lock(mutex_);
    RemoveBatteryDeathRecipient(batteryCallback_);
    batteryCallback_ = nullptr;
    g_isHdiStart = false;
    return HDF_SUCCESS;
#endif
}

int32_t BatteryInterfaceImpl::ChangePath(const std::string& path)
{
#ifdef BATTERY_USE_HDF_BACKEND
    (void)path;
    return HDF_ERR_NOT_SUPPORT;
#else
    powerSupplyProvider_->SetSysFilePath(path);
    powerSupplyProvider_->InitPowerSupplySysfs();
    return HDF_SUCCESS;
#endif
}

int32_t BatteryInterfaceImpl::GetCapacity(int32_t& capacity)
{
#ifdef BATTERY_USE_HDF_BACKEND
    return ReadHdfField(BATTERY_CAPACITY, &BatterySnapshot::capacityPercent, capacity);
#else
    return powerSupplyProvider_->ParseCapacity(&capacity);
#endif
}

int32_t BatteryInterfaceImpl::GetVoltage(int32_t& voltage)
{
#ifdef BATTERY_USE_HDF_BACKEND
    return ReadHdfField(BATTERY_VOLTAGE, &BatterySnapshot::voltageUv, voltage);
#else
    return powerSupplyProvider_->ParseVoltage(&voltage);
#endif
}

int32_t BatteryInterfaceImpl::GetTemperature(int32_t& temperature)
{
#ifdef BATTERY_USE_HDF_BACKEND
    return ReadHdfField(BATTERY_TEMPERATURE, &BatterySnapshot::temperatureDeciC, temperature);
#else
    return powerSupplyProvider_->ParseTemperature(&temperature);
#endif
}

int32_t BatteryInterfaceImpl::GetHealthState(BatteryHealthState& healthState)
{
#ifdef BATTERY_USE_HDF_BACKEND
    int32_t raw;
    int32_t ret = ReadHdfField(BATTERY_HEALTH, &BatterySnapshot::health, raw);
    if (ret == HDF_SUCCESS) {
        healthState = Health(raw);
    }
    return ret;
#else
    int32_t state = 0;
    int32_t ret = powerSupplyProvider_->ParseHealthState(&state);
    if (ret != HDF_SUCCESS) {
        return ret;
    }

    healthState = BatteryHealthState(state);
    return HDF_SUCCESS;
#endif
}

int32_t BatteryInterfaceImpl::GetPluggedType(BatteryPluggedType& pluggedType)
{
#ifdef BATTERY_USE_HDF_BACKEND
    int32_t raw;
    int32_t ret = ReadHdfField(BATTERY_PLUG, &BatterySnapshot::plugged, raw);
    if (ret == HDF_SUCCESS) {
        pluggedType = Plug(raw);
    }
    return ret;
#else
    int32_t type = 0;
    int32_t ret = powerSupplyProvider_->ParsePluggedType(&type);
    if (ret != HDF_SUCCESS) {
        return ret;
    }

    pluggedType = BatteryPluggedType(type);
    return HDF_SUCCESS;
#endif
}

int32_t BatteryInterfaceImpl::GetChargeState(BatteryChargeState& chargeState)
{
#ifdef BATTERY_USE_HDF_BACKEND
    int32_t raw;
    int32_t ret = ReadHdfField(BATTERY_STATUS, &BatterySnapshot::status, raw);
    if (ret == HDF_SUCCESS) {
        chargeState = Charge(raw);
    }
    return ret;
#else
    int32_t state = 0;
    int32_t ret = powerSupplyProvider_->ParseChargeState(&state);
    if (ret != HDF_SUCCESS) {
        return ret;
    }

    chargeState = BatteryChargeState(state);
    return HDF_SUCCESS;
#endif
}

int32_t BatteryInterfaceImpl::GetPresent(bool& present)
{
#ifdef BATTERY_USE_HDF_BACKEND
    int32_t raw;
    int32_t ret = ReadHdfField(BATTERY_PRESENT, &BatterySnapshot::present, raw);
    if (ret == HDF_SUCCESS) {
        present = raw != 0;
    }
    return ret;
#else
    int8_t isPresent = 0;
    int32_t ret = powerSupplyProvider_->ParsePresent(&isPresent);
    if (ret != HDF_SUCCESS) {
        return ret;
    }

    present = bool(isPresent);
    return HDF_SUCCESS;
#endif
}

int32_t BatteryInterfaceImpl::GetTechnology(std::string& technology)
{
#ifdef BATTERY_USE_HDF_BACKEND
    BatterySnapshot snapshot {};
    int32_t ret = backend_.GetSnapshot(snapshot);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    ret = backend_.FieldStatus(snapshot, BATTERY_TECHNOLOGY);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    technology = snapshot.technology;
    return HDF_SUCCESS;
#else
    return powerSupplyProvider_->ParseTechnology(technology);
#endif
}

int32_t BatteryInterfaceImpl::GetTotalEnergy(int32_t& totalEnergy)
{
#ifdef BATTERY_USE_HDF_BACKEND
    return ReadHdfField(BATTERY_FULL_CAPACITY, &BatterySnapshot::fullCapacityUah, totalEnergy);
#else
    return powerSupplyProvider_->ParseTotalEnergy(&totalEnergy);
#endif
}

int32_t BatteryInterfaceImpl::GetCurrentAverage(int32_t& curAverage)
{
#ifdef BATTERY_USE_HDF_BACKEND
    return ReadHdfField(BATTERY_CURRENT_AVERAGE, &BatterySnapshot::currentAverageUa, curAverage);
#else
    return powerSupplyProvider_->ParseCurrentAverage(&curAverage);
#endif
}

int32_t BatteryInterfaceImpl::GetCurrentNow(int32_t& curNow)
{
#ifdef BATTERY_USE_HDF_BACKEND
    return ReadHdfField(BATTERY_CURRENT, &BatterySnapshot::currentUa, curNow);
#else
    return powerSupplyProvider_->ParseCurrentNow(&curNow);
#endif
}

int32_t BatteryInterfaceImpl::GetRemainEnergy(int32_t& remainEnergy)
{
#ifdef BATTERY_USE_HDF_BACKEND
    return ReadHdfField(BATTERY_REMAINING_CAPACITY, &BatterySnapshot::remainingCapacityUah, remainEnergy);
#else
    return powerSupplyProvider_->ParseRemainEnergy(&remainEnergy);
#endif
}

int32_t BatteryInterfaceImpl::GetBatteryInfo(BatteryInfo& info)
{
#ifdef BATTERY_USE_HDF_BACKEND
    BatterySnapshot snapshot {};
    int32_t ret = backend_.GetSnapshot(snapshot);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    ret = HdfSnapshotStatus(snapshot);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    info = Convert(snapshot);
    return HDF_SUCCESS;
#else
    if (powerSupplyProvider_ == nullptr) {
        BATTERY_HILOGE(COMP_HDI, "GetBatteryInfo powerSupplyProvider_ is nullptr");
        return HDF_FAILURE;
    }

    BatterydInfo batteryInfo = powerSupplyProvider_->GetBatteryInfo();
    info.capacity = batteryInfo.capacity_;
    info.voltage = batteryInfo.voltage_;
    info.temperature = batteryInfo.temperature_;
    info.healthState = batteryInfo.healthState_;
    info.pluggedType = batteryInfo.pluggedType_;
    info.pluggedMaxCurrent = batteryInfo.pluggedMaxCurrent_;
    info.pluggedMaxVoltage = batteryInfo.pluggedMaxVoltage_;
    info.chargeState = batteryInfo.chargeState_;
    info.chargeCounter = batteryInfo.chargeCounter_;
    info.curNow = batteryInfo.curNow_;
    info.curAverage = batteryInfo.curAverage_;
    info.remainEnergy = batteryInfo.remainEnergy_;
    info.totalEnergy = batteryInfo.totalEnergy_;
    info.present = batteryInfo.present_;
    info.technology = batteryInfo.technology_;

    return HDF_SUCCESS;
#endif
}

int32_t BatteryInterfaceImpl::SetChargingLimit(const std::vector<ChargingLimit>& chargingLimit)
{
#ifdef BATTERY_USE_HDF_BACKEND
    return backend_.SetChargingLimit(chargingLimit);
#else
    auto& batteryConfig = BatteryConfig::GetInstance();
    BatteryConfig::ChargerConfig chargerConfig = batteryConfig.GetChargerConfig();

    if (powerSupplyProvider_ == nullptr) {
        BATTERY_HILOGE(COMP_HDI, "SetChargingLimit powerSupplyProvider_ is nullptr");
        return HDF_FAILURE;
    }
    return powerSupplyProvider_->SetChargingLimit(chargingLimit, chargerConfig.currentPath, chargerConfig.voltagePath);
#endif
}

int32_t BatteryInterfaceImpl::GetChargeType(ChargeType& chargeType)
{
#ifdef BATTERY_USE_HDF_BACKEND
    BatterySnapshot snapshot {};
    int32_t ret = backend_.GetSnapshot(snapshot);
    return ret == HDF_SUCCESS ? backend_.DecodeChargeType(snapshot, chargeType) : ret;
#else
    auto& batteryConfig = BatteryConfig::GetInstance();
    BatteryConfig::ChargerConfig chargerConfig = batteryConfig.GetChargerConfig();

    int32_t type = static_cast<int32_t>(CHARGE_TYPE_NONE);
    if (powerSupplyProvider_ == nullptr) {
        BATTERY_HILOGE(COMP_HDI, "GetChargeType powerSupplyProvider_ is nullptr");
        return HDF_FAILURE;
    }
    int32_t ret = powerSupplyProvider_->ParseChargeType(&type, chargerConfig.chargeTypePath);
    if (ret != HDF_SUCCESS) {
        return ret;
    }

    chargeType = ChargeType(type);
    return HDF_SUCCESS;
#endif
}

int32_t BatteryInterfaceImpl::SetBatteryConfig(const std::string& sceneName, const std::string& value)
{
#ifdef BATTERY_USE_HDF_BACKEND
    (void)sceneName;
    (void)value;
    return HDF_ERR_NOT_SUPPORT;
#else
    Battery::BatteryXCollie batteryXcollie("Battery_SetBatteryConfig");
    if (powerSupplyProvider_ == nullptr) {
        BATTERY_HILOGE(COMP_HDI, "SetBatteryConfig powerSupplyProvider_ is nullptr");
        return HDF_FAILURE;
    }

    auto& batteryConfig = BatteryConfig::GetInstance();
    std::map<std::string, BatteryConfig::ChargeSceneConfig>
        chargeSceneConfigMap = batteryConfig.GetChargeSceneConfigMap();
    if (chargeSceneConfigMap.empty()) {
        BATTERY_HILOGE(FEATURE_BATT_INFO, "chargeSceneConfigMap is empty");
        return HDF_ERR_NOT_SUPPORT;
    }

    std::map<std::string, BatteryConfig::ChargeSceneConfig>::iterator it = chargeSceneConfigMap.find(sceneName);
    if (it != chargeSceneConfigMap.end()) {
        std::string setPath = (it -> second).setPath;
        return powerSupplyProvider_->SetConfigByPath(setPath, value);
    }

    BATTERY_HILOGW(FEATURE_BATT_INFO, "key:%{public}s not found", sceneName.c_str());
    return HDF_ERR_NOT_SUPPORT;
#endif
}

int32_t BatteryInterfaceImpl::GetBatteryConfig(const std::string& sceneName, std::string& value)
{
#ifdef BATTERY_USE_HDF_BACKEND
    (void)sceneName;
    (void)value;
    return HDF_ERR_NOT_SUPPORT;
#else
    Battery::BatteryXCollie batteryXcollie("Battery_GetBatteryConfig");
    if (powerSupplyProvider_ == nullptr) {
        BATTERY_HILOGE(COMP_HDI, "GetBatteryConfig powerSupplyProvider_ is nullptr");
        value = "";
        return HDF_FAILURE;
    }

    auto& batteryConfig = BatteryConfig::GetInstance();
    std::map<std::string, BatteryConfig::ChargeSceneConfig>
        chargeSceneConfigMap = batteryConfig.GetChargeSceneConfigMap();
    if (chargeSceneConfigMap.empty()) {
        BATTERY_HILOGE(FEATURE_BATT_INFO, "chargeSceneConfigMap is empty");
        value = "";
        return HDF_ERR_NOT_SUPPORT;
    }

    std::map<std::string, BatteryConfig::ChargeSceneConfig>::iterator it = chargeSceneConfigMap.find(sceneName);
    if (it != chargeSceneConfigMap.end()) {
        std::string getPath = (it -> second).getPath;
        return powerSupplyProvider_->GetConfigByPath(getPath, value);
    }

    BATTERY_HILOGE(FEATURE_BATT_INFO, "key:%{public}s not found", sceneName.c_str());
    value = "";
    return HDF_ERR_NOT_SUPPORT;
#endif
}

int32_t BatteryInterfaceImpl::IsBatteryConfigSupported(const std::string& sceneName, bool& value)
{
#ifdef BATTERY_USE_HDF_BACKEND
    (void)sceneName;
    value = false;
    return HDF_ERR_NOT_SUPPORT;
#else
    Battery::BatteryXCollie batteryXcollie("Battery_IsBatteryConfigSupported");
    if (powerSupplyProvider_ == nullptr) {
        BATTERY_HILOGE(COMP_HDI, "IsBatteryConfigSupported powerSupplyProvider_ is nullptr");
        value = false;
        return HDF_FAILURE;
    }

    auto& batteryConfig = BatteryConfig::GetInstance();
    std::map<std::string, BatteryConfig::ChargeSceneConfig>
        chargeSceneConfigMap = batteryConfig.GetChargeSceneConfigMap();
    if (chargeSceneConfigMap.empty()) {
        BATTERY_HILOGE(FEATURE_BATT_INFO, "chargeSceneConfigMap is empty");
        value = false;
        return HDF_ERR_NOT_SUPPORT;
    }
    
    std::map<std::string, BatteryConfig::ChargeSceneConfig>::iterator it = chargeSceneConfigMap.find(sceneName);
    if (it != chargeSceneConfigMap.end()) {
        std::string supportPath = (it -> second).supportPath;
        std::string type = (it -> second).type;
        std::string expectValue = (it -> second).expectValue;
        BATTERY_HILOGI(FEATURE_BATT_INFO,
            "is support charge config, path:%{public}s, type:%{public}s, expect_value:%{public}s",
            supportPath.c_str(), type.c_str(), expectValue.c_str());
        
        if (type == "dir") {
            return powerSupplyProvider_->CheckPathExists(supportPath, value);
        } else if (type == "file") {
            std::string temp;
            int ret = powerSupplyProvider_->GetConfigByPath(supportPath, temp);
            value = ret == HDF_SUCCESS ? expectValue == temp : false;
            return ret;
        } else {
            value = false;
            return HDF_SUCCESS;
        }
    }
    BATTERY_HILOGE(FEATURE_BATT_INFO, "key:%{public}s not found", sceneName.c_str());
    value = false;
    return HDF_ERR_NOT_SUPPORT;
#endif
}

#ifdef BATTERY_USE_HDF_BACKEND
BatteryInterfaceImpl::~BatteryInterfaceImpl()
{
    backend_.Stop();
    UnRegister();
}

int32_t BatteryInterfaceImpl::ReadHdfField(uint32_t field, int32_t BatterySnapshot::*member, int32_t& value)
{
    BatterySnapshot snapshot {};
    int32_t ret = backend_.GetSnapshot(snapshot);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    ret = backend_.FieldStatus(snapshot, field);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    value = snapshot.*member;
    return HDF_SUCCESS;
}

bool BatteryInterfaceImpl::NotifyHdfSnapshot(const BatterySnapshot& snapshot)
{
    if (HdfSnapshotStatus(snapshot) != HDF_SUCCESS) {
        return true;
    }
    sptr<IBatteryCallback> callback;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        callback = batteryCallback_;
    }
    return callback == nullptr || callback->Update(Convert(snapshot)) == HDF_SUCCESS;
}

void BatteryInterfaceImpl::HdfCallbackDied(uint64_t generation)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (generation == callbackGeneration_) {
        batteryCallback_ = nullptr;
        deathRecipient_ = nullptr;
        ++callbackGeneration_;
    }
}
#else
int32_t BatteryInterfaceImpl::AddBatteryDeathRecipient(const sptr<IBatteryCallback>& callback)
{
    if (callback == nullptr) {
        BATTERY_HILOGE(COMP_HDI, "AddBatteryDeathRecipient callback is nullptr");
        return HDF_FAILURE;
    }
    const sptr<IRemoteObject>& remote = OHOS::HDI::hdi_objcast<IBatteryCallback>(callback);
    bool result = remote->AddDeathRecipient(g_deathRecipient);
    if (!result) {
        BATTERY_HILOGE(COMP_HDI, "AddDeathRecipient fail");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

int32_t BatteryInterfaceImpl::RemoveBatteryDeathRecipient(const sptr<IBatteryCallback>& callback)
{
    if (callback == nullptr) {
        BATTERY_HILOGW(FEATURE_BATT_INFO, "remove callback is nullptr");
        return HDF_ERR_INVALID_PARAM;
    }
    const sptr<IRemoteObject>& remote = OHOS::HDI::hdi_objcast<IBatteryCallback>(callback);
    bool result = remote->RemoveDeathRecipient(g_deathRecipient);
    if (!result) {
        BATTERY_HILOGE(COMP_HDI, "RemoveDeathRecipient fail");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

#endif

void BatteryInterfaceImpl::BatteryDeathRecipient::OnRemoteDied(const wptr<IRemoteObject>& object)
{
#ifdef BATTERY_USE_HDF_BACKEND
    (void)object;
    auto impl = interfaceImpl_.promote();
    if (impl != nullptr) {
        impl->HdfCallbackDied(generation_);
    }
#else
    if (interfaceImpl_ == nullptr) {
        BATTERY_HILOGE(COMP_HDI, "OnRemoteDied interfaceImpl_ is nullptr");
        return;
    }
    interfaceImpl_->UnRegister();
#endif
}
}  // namespace V2_0
}  // namespace Battery
}  // namespace Hdi
}  // namespace OHOS
