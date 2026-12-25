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

#include "common_define.h"
#include "iframework_ca.h"
#include "iam_logger.h"

#undef LOG_TAG
#define LOG_TAG "FINGERPRINT_AUTH_IMPL"

namespace OHOS::HDI::FingerprintAuth {

AllInOneExecutorImpl::AllInOneExecutorImpl()
{
    frameworkCa_ = IFrameworkCa::GetInstance();
}

int32_t AllInOneExecutorImpl::GetExecutorInfo(ExecutorInfo &executorInfo)
{
    if (frameworkCa_ == nullptr) {
        IAM_LOGE("frameworkCa_ is nullptr");
        return HDF_FAILURE;
    }
    IAM_LOGI("interface GetExecutorInfo start:");

    auto ret = frameworkCa_->GetExecutorInfo(executorInfo);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("get executor information failed, ret = %{public}d", ret);
        return ResultCodeToHdfStatus(ret);
    }

    IAM_LOGI("get executor information success");
    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::OnRegisterFinish(const std::vector<uint64_t> &templateIdList,
    const std::vector<uint8_t> &frameworkPublicKey, const std::vector<uint8_t> &extraInfo)
{
    if (frameworkCa_ == nullptr) {
        IAM_LOGE("frameworkCa_ is nullptr");
        return HDF_FAILURE;
    }
    IAM_LOGI("OnRegisterFinish start");

    auto ret = frameworkCa_->OnRegisterFinish(templateIdList, frameworkPublicKey, extraInfo);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("OnRegisterFinish failed, ret = %{public}d", ret);
        return ResultCodeToHdfStatus(ret);
    }

    IAM_LOGI("OnRegisterFinish success");

    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::Enroll(
    uint64_t scheduleId, const std::vector<uint8_t> &extraInfo, const sptr<IExecutorCallback> &callbackObj)
{
    if (frameworkCa_ == nullptr) {
        IAM_LOGE("frameworkCa_ is nullptr");
        return HDF_FAILURE;
    }
    IAM_LOGI("HDI_Service: Enroll start");

    if (callbackObj == nullptr) {
        IAM_LOGE("callbackObj is nullptr");
        return HDF_ERR_INVALID_PARAM;
    }

    auto ret = frameworkCa_->Enroll(scheduleId, extraInfo, callbackObj);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("HDI_Service: Enroll failed, ret = %{public}d", ret);
        CallError(callbackObj, ret);
        return HDF_SUCCESS;
    }

    IAM_LOGI("HDI_Service: Enroll End with success");
    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::Authenticate(uint64_t scheduleId, const std::vector<uint64_t> &templateIdList,
    bool endAfterFirstFail, const std::vector<uint8_t> &extraInfo, const sptr<IExecutorCallback> &callbackObj)
{
    if (frameworkCa_ == nullptr) {
        IAM_LOGE("frameworkCa_ is nullptr");
        return HDF_FAILURE;
    }
    if (callbackObj == nullptr) {
        IAM_LOGE("callbackObj is nullptr");
        return HDF_ERR_INVALID_PARAM;
    }

    auto ret = frameworkCa_->Authenticate(scheduleId, templateIdList, endAfterFirstFail, extraInfo, callbackObj);
    if (ret != RESULT_SUCCESS) {
        CallError(callbackObj, ret);
    }
    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::Identify(
    uint64_t scheduleId, const std::vector<uint8_t> &extraInfo, const sptr<IExecutorCallback> &callbackObj)
{
    if (frameworkCa_ == nullptr) {
        IAM_LOGE("frameworkCa_ is nullptr");
        return HDF_FAILURE;
    }
    IAM_LOGI("Identify start");
    if (callbackObj == nullptr) {
        IAM_LOGE("callbackObj is nullptr");
        return HDF_ERR_INVALID_PARAM;
    }
    auto ret = frameworkCa_->Identify(scheduleId, extraInfo, callbackObj);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("identify failed, ret = %{public}d", ret);
        CallError(callbackObj, ret);
    }

    IAM_LOGI("Identify end. success");
    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::Delete(const std::vector<uint64_t> &templateIdList)
{
    if (frameworkCa_ == nullptr) {
        IAM_LOGE("frameworkCa_ is nullptr");
        return HDF_FAILURE;
    }
    IAM_LOGI("Delete start");
    auto ret = frameworkCa_->Delete(templateIdList);
    IAM_LOGI("Ca->delete ret = %{public}d", ret);
    return ResultCodeToHdfStatus(ret);
}

int32_t AllInOneExecutorImpl::Cancel(uint64_t scheduleId)
{
    if (frameworkCa_ == nullptr) {
        IAM_LOGE("frameworkCa_ is nullptr");
        return HDF_FAILURE;
    }
    IAM_LOGI("Cancel start");
    auto ret = frameworkCa_->Cancel(scheduleId);
    IAM_LOGI("fwk_ca->Cancel, ret = %{public}d", ret);
    return ResultCodeToHdfStatus(ret);
}

int32_t AllInOneExecutorImpl::SendCommand(
    int32_t commandId, const std::vector<uint8_t> &extraInfo, const sptr<IExecutorCallback> &callbackObj)
{
    if (frameworkCa_ == nullptr) {
        return HDF_FAILURE;
    }
    if (callbackObj == nullptr) {
        return HDF_ERR_INVALID_PARAM;
    }

    ResultCode ret = RESULT_SUCCESS;

    switch (commandId) {
        case DriverCommandId::LOCK_TEMPLATE:
            {
                std::vector<uint8_t> out;
                ret = frameworkCa_->SendCommand(FRAMEWORK_TA_CMD_LOCK_TEMPLATE, {}, out);
                if (ret != RESULT_SUCCESS) {
                    IAM_LOGE("lock template failed, ret = %{public}d", ret);
                    CallError(callbackObj, ret);
                }
            }
            break;
        case DriverCommandId::UNLOCK_TEMPLATE:
            {
                std::vector<uint8_t> out;
                ret = frameworkCa_->SendCommand(FRAMEWORK_TA_CMD_UNLOCK_TEMPLATE, {}, out);
                if (ret != RESULT_SUCCESS) {
                    IAM_LOGE("unlock template failed, ret = %{public}d", ret);
                    CallError(callbackObj, ret);
                }
            }
            break;
        case DriverCommandId::INIT_ALGORITHM:
            {
                std::vector<uint8_t> out;
                ret = frameworkCa_->SendCommand(FRAMEWORK_CA_CMD_INIT_ALGORITHM, {}, out);
                if (ret != RESULT_SUCCESS) {
                    IAM_LOGE("init algorithm failed with ret = %{public}d", ret);
                    CallError(callbackObj, ret);
                }
            }
            break;
        default:
            IAM_LOGW("not support DriverCommandId : %{public}d", commandId);
            CallError(callbackObj, RESULT_OPERATION_NOT_SUPPORT);
    }

    IAM_LOGI("exit send command, DriverCommandId = %{public}d", commandId);

    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::GetProperty(
    const std::vector<uint64_t> &templateIdList, const std::vector<int32_t> &propertyTypes, Property &property)
{
    if (frameworkCa_ == nullptr) {
        IAM_LOGE("frameworkCa_ is nullptr");
        return HDF_FAILURE;
    }
    IAM_LOGD("Get_Property start");
    auto ret = frameworkCa_->GetProperty(templateIdList, propertyTypes, property);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("get property failed, ret = %{public}d", ret);
        return ResultCodeToHdfStatus(ret);
    }

    IAM_LOGD("Get_Property end with success");

    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::SetCachedTemplates(const std::vector<uint64_t> &templateIdList)
{
    if (frameworkCa_ == nullptr) {
        IAM_LOGE("frameworkCa_ is nullptr");
        return HDF_FAILURE;
    }
    IAM_LOGI("SetCachedTemplates start");
    auto ret = frameworkCa_->SetCachedTemplates(templateIdList);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("SetCachedTemplates failed, ret = %{public}d", ret);
        return ResultCodeToHdfStatus(ret);
    }

    IAM_LOGI("SetCachedTemplates end with success");
    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::RegisterSaCommandCallback(const sptr<ISaCommandCallback> &callbackObj)
{
    if (frameworkCa_ == nullptr) {
        IAM_LOGE("frameworkCa_ is nullptr");
        return HDF_FAILURE;
    }
    if (callbackObj == nullptr) {
        IAM_LOGE("callbackObj is nullptr");
        return HDF_ERR_INVALID_PARAM;
    }
    IAM_LOGI("RegisterSaCommandCallback start");
    auto ret = frameworkCa_->RegisterSaCommandCallback(callbackObj);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("register sa command callback failed, ret = %{public}d", ret);
        return ResultCodeToHdfStatus(ret);
    }

    IAM_LOGI("RegisterSaCommandCallback end with success");

    return HDF_SUCCESS;
}

int32_t AllInOneExecutorImpl::SendMessage(uint64_t scheduleId, int32_t srcRole, const std::vector<uint8_t> &msg)
{
    if (frameworkCa_ == nullptr) {
        IAM_LOGE("frameworkCa_ is nullptr");
        return HDF_FAILURE;
    }
    Unused(scheduleId);
    Unused(srcRole);
    Unused(msg);
    IAM_LOGI("interface SendMessage mock start");
    IAM_LOGI("send message success");
    return HDF_SUCCESS;
}

void AllInOneExecutorImpl::CallError(const sptr<IExecutorCallback> &callbackObj, ResultCode errorCode)
{
    IAM_LOGI("CallError: errorCode = %{public}d", errorCode);
    if (callbackObj == nullptr) {
        IAM_LOGE("callbackObj is nullptr");
        return;
    }
    IAM_LOGI("CallError:->ResultCodeToCoAuth: errorCode = %{public}d", errorCode);
    if (auto ret = callbackObj->OnResult(ResultCodeToCoAuth(errorCode), {}); ret != RESULT_SUCCESS) {
        IAM_LOGE("call OnResult failed");
    }
    IAM_LOGI("CallError end.");
}

} // namespace OHOS::HDI::FingerprintAuth
