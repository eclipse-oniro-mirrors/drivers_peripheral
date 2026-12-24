/*
 * Copyright (c) 2023 Huawei Device Co., Ltd.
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

#include "camera_host_config.h"

namespace OHOS::Camera {
std::map<std::string, CameraId> CameraHostConfig::enumCameraIdMap_ = {
    { "CAMERA_FIRST", CAMERA_FIRST },
    { "CAMERA_SECOND", CAMERA_SECOND },
    { "CAMERA_THIRD", CAMERA_THIRD },
    { "CAMERA_FOURTH", CAMERA_FOURTH },
    { "CAMERA_FIFTH", CAMERA_FIFTH },
    { "CAMERA_SIXTH", CAMERA_SIXTH },
};
CameraHostConfig *CameraHostConfig::instance_ = nullptr;
CameraHostConfig::AutoRelease CameraHostConfig::autoRelease_;

CameraHostConfig *CameraHostConfig::GetInstance()
{
    static std::mutex instanceMutex;
    std::lock_guard<std::mutex> l(instanceMutex);
    if (instance_ == nullptr) {
        instance_ = new (std::nothrow) CameraHostConfig();
    }
    return instance_;
}

CameraHostConfig::CameraHostConfig()
{
}

CameraHostConfig::~CameraHostConfig()
{
}

RetCode CameraHostConfig::GetCameraIds(std::vector<std::string> &cameraIds)
{
    std::lock_guard<std::recursive_mutex> l(mapMutex_);
    auto itr = cameraAbilityMap_.begin();
    for (; itr != cameraAbilityMap_.end(); itr++) {
        cameraIds.push_back(itr->first);
    }

    return RC_OK;
}

RetCode CameraHostConfig::GetPhysicCameraIds(const std::string &lCameraId, std::vector<std::string> &pCameraIds)
{
    std::lock_guard<std::recursive_mutex> l(mapMutex_);
    auto itr = cameraIdMap_.find(lCameraId);
    if (itr != cameraIdMap_.end()) {
        pCameraIds = itr->second;
        return RC_OK;
    }
    return RC_ERROR;
}

RetCode CameraHostConfig::GetCameraAbility(
    const std::string &cameraId, std::shared_ptr<CameraAbility> &ability)
{
    std::lock_guard<std::recursive_mutex> l(mapMutex_);
    auto itr = cameraAbilityMap_.find(cameraId);
    if (itr != cameraAbilityMap_.end()) {
        ability = itr->second;
        return RC_OK;
    }

    return RC_ERROR;
}

RetCode CameraHostConfig::AddCameraId(const std::string &logicalCameraId,
    const std::vector<std::string> &physicalCameraIds, const std::shared_ptr<CameraAbility> ability)
{
    std::lock_guard<std::recursive_mutex> l(mapMutex_);
    auto itrCameraId = cameraIdMap_.find(logicalCameraId);
    auto itrCameraAbility = cameraAbilityMap_.find(logicalCameraId);
    if (itrCameraId != cameraIdMap_.end() || itrCameraAbility != cameraAbilityMap_.end()) {
        CAMERA_LOGE("logicalCameraId %{public}s Add Error", logicalCameraId.c_str());
        return RC_ERROR;
    } else {
        cameraIdMap_.insert(std::make_pair(logicalCameraId, physicalCameraIds));
        cameraAbilityMap_.insert(std::make_pair(logicalCameraId, ability));
        CAMERA_LOGI("logicalCameraId %{public}s Add Success", logicalCameraId.c_str());
        return RC_OK;
    }
}

std::string CameraHostConfig::SubtractCameraId(const std::vector<std::string> &physicalCameraIds)
{
    std::lock_guard<std::recursive_mutex> l(mapMutex_);
    if (physicalCameraIds.empty()) {
        CAMERA_LOGE("physicalCameraIds is empty");
        return std::string("");
    }
    if (physicalCameraIds.size() > 1) {
        CAMERA_LOGE("physicalCameraIds %{public}d >1 Error", physicalCameraIds.size());
    }
    std::string logicalCameraId = ReturnLogicalCameraIdToString(physicalCameraIds[0]);
    if (logicalCameraId.size() == 0) {
        return std::string("");
    }
    auto itrCameraId = cameraIdMap_.find(logicalCameraId);
    auto itrCameraAbility = cameraAbilityMap_.find(logicalCameraId);
    if (itrCameraId == cameraIdMap_.end() || itrCameraAbility == cameraAbilityMap_.end()) {
        CAMERA_LOGE("physicalCameraIds %{public}s Subtract Error", physicalCameraIds[0].c_str());
        return std::string("");
    } else {
        cameraIdMap_.erase(itrCameraId);
        cameraAbilityMap_.erase(itrCameraAbility);
        return logicalCameraId;
    }
}

std::string CameraHostConfig::ReturnEnableLogicalCameraId()
{
    std::lock_guard<std::recursive_mutex> l(mapMutex_);
    std::string logicalCameraId;
    bool logicalCameraIdStatus = false;
    for (int32_t id = 1; id < CAMERA_MAX+1; id++) {
        logicalCameraId = "lcam00";
        logicalCameraId = logicalCameraId + std::to_string(id);
        auto itr = cameraIdMap_.find(logicalCameraId);
        if (itr == cameraIdMap_.end()) {
            logicalCameraIdStatus = true;
            break;
        }
    }
    if (logicalCameraIdStatus) {
        return logicalCameraId;
    } else {
        return std::string("");
    }
}

std::string CameraHostConfig::GenerateNewLogicalCameraId(const std::string &cameraName)
{
    std::lock_guard<std::recursive_mutex> l(mapMutex_);
    std::string cameraIdPrefix = "lcam00";
    if (cameraName != "") {
        cameraIdPrefix = cameraName + "&id=";
    }
    for (int32_t id = 1; id < CAMERA_MAX + 1; id++) {
        std::string logicalCameraId = cameraIdPrefix + std::to_string(id);
        auto itr = cameraIdMap_.find(logicalCameraId);
        if (itr == cameraIdMap_.end()) {
            return logicalCameraId;
        }
    }
    return std::string("");
}

std::string CameraHostConfig::ReturnPhysicalCameraIdToString(const CameraId &physicalCameraId)
{
    for (auto iter = enumCameraIdMap_.begin(); iter != enumCameraIdMap_.end(); iter++) {
        if (iter->second == physicalCameraId) {
            return iter->first;
        }
    }
    return std::string("");
}

std::string CameraHostConfig::ReturnLogicalCameraIdToString(const std::string &physicalCameraId)
{
    std::lock_guard<std::recursive_mutex> l(mapMutex_);
    for (auto iter = cameraIdMap_.begin(); iter != cameraIdMap_.end(); iter++) {
        if (iter->second[0] == physicalCameraId) {
            return iter->first;
        }
    }
    return std::string("");
}

void CameraHostConfig::AddUsbCameraId(std::string cameraId)
{
    std::lock_guard<std::recursive_mutex> l(mapMutex_);
    usbCameraIdVector_.push_back(cameraId);
}

bool CameraHostConfig::SearchUsbCameraId(std::string cameraId)
{
    std::lock_guard<std::recursive_mutex> l(mapMutex_);
    auto iter = std::find(usbCameraIdVector_.begin(), usbCameraIdVector_.end(), cameraId);
    if (iter != usbCameraIdVector_.end()) {
        return true;
    }
    return false;
}

#ifdef USB_VIRTUAL_DUAL_CAMERA
void CameraHostConfig::SubtractCameraId(const std::string &cameraId)
{
    std::lock_guard<std::recursive_mutex> l(mapMutex_);
    auto iter = std::find(usbCameraIdVector_.begin(), usbCameraIdVector_.end(), cameraId);
    if (iter != usbCameraIdVector_.end()) {
        usbCameraIdVector_.erase(iter);
        cameraIdMap_.erase(cameraId);
        cameraAbilityMap_.erase(cameraId);
        for (auto it = virtualCameraMap_.begin(); it != virtualCameraMap_.end();) {
            if (it->second == cameraId) {
                it = virtualCameraMap_.erase(it);
            } else {
                ++it;
            }
        }
        CAMERA_LOGI("SubtractCameraId %{public}s removed", cameraId.c_str());
    }
}

void CameraHostConfig::VirtualMetaAddEntry(
    std::shared_ptr<CameraMetadata> virtualMeta, common_metadata_header_t *src, uint32_t itemCount)
{
    for (uint32_t index = 0; index < itemCount; index++) {
        camera_metadata_item_t item;
        int ret = CameraMetadata::GetCameraMetadataItem(src, index, &item);
        if (ret != CAM_META_SUCCESS) {
            CAMERA_LOGE("%{public}s get item [%{public}u] failed ret=%{public}d",
                __FUNCTION__, index, ret);
            continue;
        }
        const void *dataPtr = nullptr;
        switch (item.data_type) {
            case META_TYPE_BYTE: dataPtr = item.data.u8; break;
            case META_TYPE_INT32: dataPtr = item.data.i32; break;
            case META_TYPE_UINT32: dataPtr = item.data.ui32; break;
            case META_TYPE_FLOAT: dataPtr = item.data.f; break;
            case META_TYPE_INT64: dataPtr = item.data.i64; break;
            case META_TYPE_DOUBLE: dataPtr = item.data.d; break;
            case META_TYPE_RATIONAL: dataPtr = item.data.r; break;
            default:
                CAMERA_LOGW("%{public}s unknown data_type [%{public}u] for item=%{public}u index=%{public}u, skipped",
                    __FUNCTION__, item.data_type, item.item, index);
                continue;
        }
        if (!virtualMeta->addEntry(item.item, dataPtr, item.count)) {
            CAMERA_LOGW("%{public}s addEntry item=[%{public}u] failed", __FUNCTION__, item.item);
        }
    }
}

std::shared_ptr<CameraAbility> CameraHostConfig::GenerateVirtualAbility(
    const std::shared_ptr<CameraAbility> &physicalAbility)
{
    if (physicalAbility == nullptr) {
        CAMERA_LOGE("%{public}s physicalAbility is null", __FUNCTION__);
        return nullptr;
    }
    common_metadata_header_t *src = physicalAbility->get();
    if (src == nullptr) {
        CAMERA_LOGE("%{public}s src metadata is null", __FUNCTION__);
        return nullptr;
    }

    uint32_t itemCount = CameraMetadata::GetCameraMetadataItemCount(src);
    uint32_t itemCapacity = CameraMetadata::GetCameraMetadataItemCapacity(src);
    uint32_t dataSize = CameraMetadata::GetCameraMetadataDataSize(src);
    constexpr uint32_t VIRTUAL_META_DATA_MARGIN = 256;
    constexpr uint32_t VIRTUAL_META_DATA_DEFAULT_CAPACITY = 1024;
    uint32_t dataCapacity = VIRTUAL_META_DATA_DEFAULT_CAPACITY;
    if (dataSize > 0 && dataSize <= (UINT32_MAX - VIRTUAL_META_DATA_MARGIN) / 2) {
        dataCapacity = dataSize * 2 + VIRTUAL_META_DATA_MARGIN;
    }
    auto virtualMeta = std::make_shared<CameraMetadata>(itemCapacity + 1, dataCapacity);
    if (virtualMeta == nullptr || !virtualMeta->isValid()) {
        CAMERA_LOGE("%{public}s alloc virtual metadata failed", __FUNCTION__);
        return nullptr;
    }
    VirtualMetaAddEntry(virtualMeta, src, itemCount);
    camera_metadata_item_t posItem;
    int ret = FindCameraMetadataItem(virtualMeta->get(), OHOS_ABILITY_CAMERA_POSITION, &posItem);
    if (ret != CAM_META_SUCCESS || posItem.count == 0) {
        CAMERA_LOGE("%{public}s OHOS_ABILITY_CAMERA_POSITION not found", __FUNCTION__);
        return nullptr;
    }
    uint8_t virtualPos =
        (posItem.data.u8[0] == OHOS_CAMERA_POSITION_FRONT) ? OHOS_CAMERA_POSITION_BACK : OHOS_CAMERA_POSITION_FRONT;
    if (!virtualMeta->updateEntry(OHOS_ABILITY_CAMERA_POSITION, &virtualPos, 1)) {
        CAMERA_LOGE("%{public}s update position failed", __FUNCTION__);
        return nullptr;
    }
    return virtualMeta;
}

std::string CameraHostConfig::GenerateVirtualLogicalCameraIdLocked(const std::string &cameraName)
{
    std::string cameraIdPrefix = "lcam00";
    if (!cameraName.empty()) {
        cameraIdPrefix = cameraName + "&id=";
    }
    std::string virtualCameraId = cameraIdPrefix + "v1";
    if (cameraIdMap_.find(virtualCameraId) == cameraIdMap_.end()) {
        return virtualCameraId;
    }
    CAMERA_LOGI("%{public}s: %{public}s already exists, skip creating another",
        __FUNCTION__, virtualCameraId.c_str());
    return std::string("");
}

std::string CameraHostConfig::GenerateVirtualLogicalCameraId(const std::string &cameraName)
{
    std::lock_guard<std::recursive_mutex> l(mapMutex_);
    return GenerateVirtualLogicalCameraIdLocked(cameraName);
}

RetCode CameraHostConfig::AddVirtualCameraLocked(
    const std::string &virtualId, const std::string &physicalId,
    const std::shared_ptr<CameraAbility> &virtualAbility)
{
    auto itrAbility = cameraAbilityMap_.find(virtualId);
    if (itrAbility != cameraAbilityMap_.end()) {
        CAMERA_LOGE("%{public}s virtualId:%{public}s already exists in cameraAbilityMap_",
            __FUNCTION__, virtualId.c_str());
        return RC_ERROR;
    }
    auto itrId = cameraIdMap_.find(virtualId);
    if (itrId != cameraIdMap_.end()) {
        CAMERA_LOGE("%{public}s virtualId:%{public}s already exists in cameraIdMap_",
            __FUNCTION__, virtualId.c_str());
        return RC_ERROR;
    }
    auto itrPhy = cameraIdMap_.find(physicalId);
    if (itrPhy == cameraIdMap_.end()) {
        CAMERA_LOGE("%{public}s physicalId:%{public}s not found in cameraIdMap_",
            __FUNCTION__, physicalId.c_str());
        return RC_ERROR;
    }
    std::vector<std::string> phyCameraIds = itrPhy->second;
    if (!cameraIdMap_.insert(std::make_pair(virtualId, phyCameraIds)).second) {
        CAMERA_LOGE("%{public}s insert cameraIdMap_ failed:%{public}s", __FUNCTION__, virtualId.c_str());
        return RC_ERROR;
    }
    if (!cameraAbilityMap_.insert(std::make_pair(virtualId, virtualAbility)).second) {
        cameraIdMap_.erase(virtualId);
        CAMERA_LOGE("%{public}s insert cameraAbilityMap_ failed:%{public}s", __FUNCTION__, virtualId.c_str());
        return RC_ERROR;
    }
    if (!virtualCameraMap_.insert(std::make_pair(virtualId, physicalId)).second) {
        cameraIdMap_.erase(virtualId);
        cameraAbilityMap_.erase(virtualId);
        CAMERA_LOGE("%{public}s insert virtualCameraMap_ failed:%{public}s", __FUNCTION__, virtualId.c_str());
        return RC_ERROR;
    }
    CAMERA_LOGI("%{public}s %{public}s --> %{public}s success",
        __FUNCTION__, virtualId.c_str(), physicalId.c_str());
    return RC_OK;
}

RetCode CameraHostConfig::AddVirtualCamera(const std::string &virtualId, const std::string &physicalId,
    const std::shared_ptr<CameraAbility> &physicalAbility)
{
    if (virtualId.empty() || physicalId.empty()) {
        CAMERA_LOGE("%{public}s virtualId or physicalId empty", __FUNCTION__);
        return RC_ERROR;
    }

    auto virtualAbility = GenerateVirtualAbility(physicalAbility);
    if (virtualAbility == nullptr) {
        CAMERA_LOGE("%{public}s GenerateVirtualAbility failed virtualId:%{public}s",
            __FUNCTION__, virtualId.c_str());
        return RC_ERROR;
    }
    std::lock_guard<std::recursive_mutex> l(mapMutex_);
    return AddVirtualCameraLocked(virtualId, physicalId, virtualAbility);
}

void CameraHostConfig::RemoveVirtualCamera(const std::string &virtualId)
{
    if (virtualId.empty()) {
        return;
    }

    std::lock_guard<std::recursive_mutex> l(mapMutex_);
    cameraAbilityMap_.erase(virtualId);
    cameraIdMap_.erase(virtualId);
    virtualCameraMap_.erase(virtualId);
    CAMERA_LOGI("%{public}s %{public}s removed", __FUNCTION__, virtualId.c_str());
}

bool CameraHostConfig::IsVirtualCamera(const std::string &cameraId)
{
    std::lock_guard<std::recursive_mutex> l(mapMutex_);
    return (virtualCameraMap_.find(cameraId) != virtualCameraMap_.end());
}

std::string CameraHostConfig::GetPhysicalCameraId(const std::string &virtualId)
{
    std::lock_guard<std::recursive_mutex> l(mapMutex_);
    auto itr = virtualCameraMap_.find(virtualId);
    if (itr == virtualCameraMap_.end()) {
        return std::string("");
    }
    return itr->second;
}

std::string CameraHostConfig::GetVirtualIdByPhysicalId(const std::string &physicalId)
{
    std::lock_guard<std::recursive_mutex> l(mapMutex_);
    for (auto &itr : virtualCameraMap_) {
        if (itr.second == physicalId) {
            return itr.first;
        }
    }
    return std::string("");
}

std::tuple<std::shared_ptr<CameraAbility>, std::string> CameraHostConfig::GetOwnerAbilityLocked()
{
    std::string ownerId;
    if (!virtualCameraMap_.empty() || cameraIdMap_.empty()) {
        return {nullptr, std::string("")};
    }
    for (auto &entry : cameraIdMap_) {
        if (virtualCameraMap_.find(entry.first) != virtualCameraMap_.end()) {
            continue;
        }
        if (std::find(usbCameraIdVector_.begin(), usbCameraIdVector_.end(), entry.first)
                != usbCameraIdVector_.end()) {
            ownerId = entry.first;
            break;
        }
    }
    if (ownerId.empty()) {
        CAMERA_LOGE("%{public}s no usb camera left to own the virtual instance", __FUNCTION__);
        return {nullptr, std::string("")};
    }
    auto itr = cameraAbilityMap_.find(ownerId);
    if (itr == cameraAbilityMap_.end() || itr->second == nullptr) {
        CAMERA_LOGE("%{public}s ability of%{public}s not found", __FUNCTION__, ownerId.c_str());
        return {nullptr, std::string("")};
    }
    return {itr->second, ownerId};
}

std::string CameraHostConfig::RebuildVirtualCamera()
{
    std::shared_ptr<CameraAbility> ownerAbility;
    std::string ownerId;
    std::string cameraName;
    {
        std::lock_guard<std::recursive_mutex> l(mapMutex_);
        auto [ability, id] = GetOwnerAbilityLocked();
        ownerAbility = ability;
        ownerId = id;
    }
    if (ownerAbility == nullptr) {
        return std::string("");
    }
    std::string::size_type pos = ownerId.find("&id=");
    if (pos != std::string::npos) {
        cameraName = ownerId.substr(0, pos);
    }
    std::shared_ptr<CameraAbility> virtualAbility = GenerateVirtualAbility(ownerAbility);
    if (virtualAbility == nullptr) {
        CAMERA_LOGE("%{public}s GenerateVirtualAbility failed for %{public}s", __FUNCTION__, ownerId.c_str());
        return std::string("");
    }
    std::lock_guard<std::recursive_mutex> l(mapMutex_);
    if (cameraIdMap_.find(ownerId) == cameraIdMap_.end()) {
        CAMERA_LOGE("%{public}s owner %{public}s no longer in cameraIdMap_", __FUNCTION__, ownerId.c_str());
        return std::string("");
    }
    for (auto &entry : virtualCameraMap_) {
        if (entry.second == ownerId) {
            CAMERA_LOGE("%{public}s owner %{public}s already has a virtual camera", __FUNCTION__, ownerId.c_str());
            return std::string("");
        }
    }
    std::string virtualId = GenerateVirtualLogicalCameraIdLocked(cameraName);
    if (virtualId.empty()) {
        return std::string("");
    }
    if (AddVirtualCameraLocked(virtualId, ownerId, virtualAbility) != RC_OK) {
        CAMERA_LOGE("%{public}s three-map commit failed for %{public}s", __FUNCTION__, ownerId.c_str());
        return std::string("");
    }
    CAMERA_LOGI("%{public}s %{public}s --> %{public}s", __FUNCTION__, virtualId.c_str(), ownerId.c_str());
    return virtualId;
}
#endif
} // end namespace OHOS::Camera
