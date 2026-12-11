/*
 * Copyright (c) 2026 Hunan OpenValley Digital Industry Development Co., Ltd.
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

#include "all_in_one_executor_impl.h"
#include <hdf_base.h>
#include "face_log.h"
#include "common_define.h"

namespace OHOS {
namespace HDI {
namespace FaceAuth {

AllInOneExecutorImpl::AllInOneExecutorImpl()
    : executorInfo_ { }
{
    LOG_INFO("AllInOneExecutorImpl constructed");
}

int32_t AllInOneExecutorImpl::GetExecutorInfo(ExecutorInfo &executorInfo)
{
    LOG_INFO("GetExecutorInfo start");
    if (auto ret = frameworkCa_->GetExecutorInfo(executorInfo); ret != RESULT_SUCCESS) {
        LOG_ERROR("GetExecutorInfo failed, ret = %" LOG_PUBLIC "d", ret);
        return ResultCodeToHdfStatus(ret);
    }
    LOG_INFO("GetExecutorInfo success");
    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::OnRegisterFinish(const std::vector<uint64_t> &templateIdList,
    const std::vector<uint8_t> &frameworkPublicKey, const std::vector<uint8_t> &extraInfo)
{
    LOG_INFO("OnRegisterFinish start");
    if (auto ret = frameworkCa_->OnRegisterFinish(templateIdList, frameworkPublicKey, extraInfo);
        ret != RESULT_SUCCESS) {
        LOG_ERROR("OnRegisterFinish failed, ret = %" LOG_PUBLIC "d", ret);
        return ResultCodeToHdfStatus(ret);
    }
    LOG_INFO("OnRegisterFinish success");
    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::Enroll(
    uint64_t scheduleId, const std::vector<uint8_t> &extraInfo, const sptr<IExecutorCallback> &callbackObj)
{
    LOG_INFO("Enroll start");
    if (callbackObj == nullptr) {
        LOG_ERROR("Enroll failed, callbackObj is nullptr");
        return HDF_ERR_INVALID_PARAM;
    }
    if (auto ret = frameworkCa_->Enroll(scheduleId, extraInfo, callbackObj); ret != RESULT_SUCCESS) {
        LOG_ERROR("Enroll failed, ret = %" LOG_PUBLIC "d", ret);
        CallError(callbackObj, ret);
        return HDF_SUCCESS;
    }
    LOG_INFO("Enroll success");
    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::Authenticate(uint64_t scheduleId, const std::vector<uint64_t> &templateIdList,
    const std::vector<uint8_t> &extraInfo, const sptr<IExecutorCallback> &callbackObj)
{
    LOG_INFO("Authenticate start");
    if (callbackObj == nullptr) {
        LOG_ERROR("Authenticate failed, callbackObj is nullptr");
        return HDF_ERR_INVALID_PARAM;
    }
    if (auto ret = frameworkCa_->Authenticate(scheduleId, templateIdList, extraInfo, callbackObj);
        ret != RESULT_SUCCESS) {
        LOG_ERROR("Authenticate failed, ret = %" LOG_PUBLIC "d", ret);
        CallError(callbackObj, ret);
        return HDF_SUCCESS;
    }
    LOG_INFO("Authenticate success");
    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::Identify(
    uint64_t scheduleId, const std::vector<uint8_t> &extraInfo, const sptr<IExecutorCallback> &callbackObj)
{
    LOG_INFO("Identify start");
    if (callbackObj == nullptr) {
        LOG_ERROR("Identify failed, callbackObj is nullptr");
        return HDF_ERR_INVALID_PARAM;
    }
    if (auto ret = frameworkCa_->Identify(scheduleId, extraInfo, callbackObj); ret != RESULT_SUCCESS) {
        LOG_ERROR("Identify failed, ret = %" LOG_PUBLIC "d", ret);
        CallError(callbackObj, ret);
        return HDF_SUCCESS;
    }
    LOG_INFO("Identify success");
    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::Delete(const std::vector<uint64_t> &templateIdList)
{
    LOG_INFO("Delete start");
    if (auto ret = frameworkCa_->Delete(templateIdList); ret != RESULT_SUCCESS) {
        LOG_ERROR("Delete failed, ret = %" LOG_PUBLIC "d", ret);
        return ResultCodeToHdfStatus(ret);
    }
    LOG_INFO("Delete success");
    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::Cancel(uint64_t scheduleId)
{
    LOG_INFO("Cancel start");
    if (auto ret = frameworkCa_->Cancel(scheduleId); ret != RESULT_SUCCESS) {
        LOG_ERROR("Cancel failed, ret = %" LOG_PUBLIC "d", ret);
        return ResultCodeToHdfStatus(ret);
    }
    LOG_INFO("Cancel success");
    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::SendCommand(
    int32_t commandId, const std::vector<uint8_t> &extraInfo, const sptr<IExecutorCallback> &callbackObj)
{
    LOG_DEBUG("SendCommand start, commandId = %" LOG_PUBLIC "d", commandId);
    if (callbackObj == nullptr) {
        LOG_ERROR("SendCommand failed, callbackObj is nullptr");
        return HDF_ERR_INVALID_PARAM;
    }

    ResultCode ret = RESULT_SUCCESS;
    switch (commandId) {
        case DriverCommandId::LOCK_TEMPLATE: {
            std::vector<uint8_t> out;
            if (ret =
                frameworkCa_->SendCommand(FRAMEWORK_TA_CMD_LOCK_TEMPLATE, extraInfo, out); ret != RESULT_SUCCESS) {
                LOG_ERROR("LOCK_TEMPLATE failed, ret = %" LOG_PUBLIC "d", ret);
                CallError(callbackObj, ret);
            }
        }
            break;
        case DriverCommandId::UNLOCK_TEMPLATE: {
            std::vector<uint8_t> out;
            if (ret =
                frameworkCa_->SendCommand(FRAMEWORK_TA_CMD_UNLOCK_TEMPLATE, extraInfo, out); ret != RESULT_SUCCESS) {
                LOG_ERROR("UNLOCK_TEMPLATE failed, ret = %" LOG_PUBLIC "d", ret);
                CallError(callbackObj, ret);
            }
        }
            break;
        case DriverCommandId::INIT_ALGORITHM: {
            std::vector<uint8_t> out;
            if (ret =
                frameworkCa_->SendCommand(FRAMEWORK_CA_CMD_INIT_ALGORITHM, extraInfo, out); ret != RESULT_SUCCESS) {
                LOG_ERROR("INIT_ALGORITHM failed, ret = %" LOG_PUBLIC "d", ret);
                CallError(callbackObj, ret);
            }
        }
            break;
        default:
            LOG_WARN("SendCommand unsupported commandId = %" LOG_PUBLIC "d", commandId);
            CallError(callbackObj, RESULT_OPERATION_NOT_SUPPORT);
            break;
    }
    LOG_INFO("SendCommand end, commandId = %" LOG_PUBLIC "d", commandId);
    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::GetProperty(
    const std::vector<uint64_t> &templateIdList, const std::vector<int32_t> &propertyTypes, Property &property)
{
    if (auto ret = frameworkCa_->GetProperty(templateIdList, propertyTypes, property); ret != RESULT_SUCCESS) {
        LOG_ERROR("GetProperty failed, ret = %" LOG_PUBLIC "d", ret);
        return ResultCodeToHdfStatus(ret);
    }
    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::SetCachedTemplates(const std::vector<uint64_t> &templateIdList)
{
    if (auto ret = frameworkCa_->SetCachedTemplates(templateIdList); ret != RESULT_SUCCESS) {
        LOG_ERROR("SetCachedTemplates failed, ret = %" LOG_PUBLIC "d", ret);
        return ResultCodeToHdfStatus(ret);
    }
    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::RegisterSaCommandCallback(const sptr<ISaCommandCallback> &callbackObj)
{
    if (auto ret = frameworkCa_->RegisterSaCommandCallback(callbackObj); ret != RESULT_SUCCESS) {
        LOG_ERROR("RegisterSaCommandCallback failed, ret = %" LOG_PUBLIC "d", ret);
        return ResultCodeToHdfStatus(ret);
    }
    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::SendMessage(uint64_t scheduleId, int32_t srcRole, const std::vector<uint8_t> &msg)
{
    if (auto ret = frameworkCa_->SendMessage(scheduleId, srcRole, msg); ret != RESULT_SUCCESS) {
        LOG_ERROR("SendMessage failed, ret = %" LOG_PUBLIC "d", ret);
        return ResultCodeToHdfStatus(ret);
    }
    return HDF_SUCCESS;
}

void AllInOneExecutorImpl::CallError(const sptr<IExecutorCallback> &callbackObj, ResultCode errorCode)
{
    if (callbackObj == nullptr) {
        LOG_ERROR("call error failed, callbackObj is nullptr");
        return;
    }
    if (auto ret = callbackObj->OnResult(ResultCodeToCoAuth(errorCode), {}); ret != SUCCESS) {
        LOG_ERROR("CallError: OnResult failed, ret = %" LOG_PUBLIC "d", ret);
    }
}
} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
