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

#include "ree_framework_ta_proxy.h"

#include "face_log.h"
#include <cstdio>

namespace OHOS::HDI::FaceAuth {

#ifdef TA_ENV_IN_REE
std::unique_ptr<IFrameworkTaProxy> IFrameworkTaProxy::Create(void)
{
    return std::make_unique<ReeFrameworkTaProxy>();
}
#endif

ResultCode ReeFrameworkTaProxy::Init()
{
    if (frameworkTa_ != nullptr) {
        LOG_ERROR("frameworkTa_ is not nullptr");
        return RESULT_ALREADY_INIT;
    }

    if (frameworkTa_ = GetFrameworkTaInstance(); frameworkTa_ == nullptr) {
        LOG_ERROR("NewFrameworkTa failed");
        return RESULT_BAD_ALLOC;
    }

    return frameworkTa_->init();
}

ResultCode ReeFrameworkTaProxy::Destroy(void)
{
    if (frameworkTa_ == nullptr) {
        LOG_ERROR("frameworkTa_ is nullptr");
        return RESULT_NEED_INIT;
    }

    if (auto ret = frameworkTa_->destroy(); ret != RESULT_SUCCESS) {
        LOG_ERROR("frameworkTa_->destroy failed");
        return ret;
    }
    frameworkTa_ = nullptr;
    return RESULT_SUCCESS;
}

ResultCode ReeFrameworkTaProxy::GetExecutorInfo(ExecutorInfo &executorInfo)
{
    if (frameworkTa_ == nullptr) {
        LOG_ERROR("frameworkTa_ is nullptr");
        return RESULT_NEED_INIT;
    }

    FaceExecutorInfo faceExecutorInfo;
    InitUint8Array(&faceExecutorInfo.publicKey);
    if (auto ret = frameworkTa_->getFaceExecutorInfo(&faceExecutorInfo); ret != RESULT_SUCCESS) {
        LOG_ERROR("frameworkTa_->getFaceExecutorInfo failed");
        return ret;
    }

    executorInfo.esl = faceExecutorInfo.esl;
    executorInfo.maxTemplateAcl = faceExecutorInfo.maxTemplateAcl;
    executorInfo.publicKey.assign(faceExecutorInfo.publicKey.data, faceExecutorInfo.publicKey.data +
        faceExecutorInfo.publicKey.contentSize);
    ClearUint8Array(&faceExecutorInfo.publicKey);
    return RESULT_SUCCESS;
}

template<typename VectorType, typename CArrayType>
void ReeFrameworkTaProxy::VectorToCArray(const VectorType &vec, CArrayType &array)
{
    array.data = vec.size() > 0 ? const_cast<typename VectorType::value_type *>(vec.data()) : nullptr;
    array.contentSize = vec.size();
    array.maxSize = vec.size();
}

ResultCode ReeFrameworkTaProxy::OnRegisterFinish(const std::vector<uint64_t> &templateIdList,
    const std::vector<uint8_t> &frameworkPublicKey, const std::vector<uint8_t> &extraInfo)
{
    if (frameworkTa_ == nullptr) {
        LOG_ERROR("frameworkTa_ is nullptr");
        return RESULT_NEED_INIT;
    }

    Uint64Array templateIdArray;
    VectorToCArray(templateIdList, templateIdArray);
    Uint8Array frameworkPublicKeyArray;
    VectorToCArray(frameworkPublicKey, frameworkPublicKeyArray);
    Uint8Array extraInfoArray;
    VectorToCArray(extraInfo, extraInfoArray);
    return frameworkTa_->onRegisterFinish(templateIdArray, frameworkPublicKeyArray, extraInfoArray);
}

ResultCode ReeFrameworkTaProxy::BeginEnroll(uint64_t scheduleId, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    if (frameworkTa_ == nullptr) {
        LOG_ERROR("frameworkTa_ is nullptr");
        return RESULT_NEED_INIT;
    }

    Uint8Array inArray;
    VectorToCArray(in, inArray);
    Uint8Array outArray = EMPTY_ARRAY;
    auto ret = frameworkTa_->beginEnroll(scheduleId, inArray, &outArray);
    if (outArray.contentSize > 0) {
        out.assign(outArray.data, outArray.data + outArray.contentSize);
    }
    ClearUint8Array(&outArray);
    return ret;
}

ResultCode ReeFrameworkTaProxy::EndEnroll(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    if (frameworkTa_ == nullptr) {
        LOG_ERROR("frameworkTa_ is nullptr");
        return RESULT_NEED_INIT;
    }

    Uint8Array inArray;
    VectorToCArray(in, inArray);
    Uint8Array outArray = EMPTY_ARRAY;
    auto ret = frameworkTa_->endEnroll(scheduleId, reason, inArray, &outArray);
    if (outArray.contentSize > 0) {
        out.assign(outArray.data, outArray.data + outArray.contentSize);
    }
    ClearUint8Array(&outArray);
    return ret;
}

ResultCode ReeFrameworkTaProxy::BeginAuth(uint64_t scheduleId, const std::vector<uint64_t> &templateIdList,
    const std::vector<uint8_t> &in, std::vector<uint8_t> &out)
{
    if (frameworkTa_ == nullptr) {
        LOG_ERROR("frameworkTa_ is nullptr");
        return RESULT_NEED_INIT;
    }

    Uint64Array templateIdArray;
    VectorToCArray(templateIdList, templateIdArray);
    Uint8Array inArray;
    VectorToCArray(in, inArray);
    Uint8Array outArray = EMPTY_ARRAY;
    auto ret = frameworkTa_->beginAuth(scheduleId, templateIdArray, inArray, &outArray);
    if (outArray.contentSize > 0) {
        out.assign(outArray.data, outArray.data + outArray.contentSize);
    }
    ClearUint8Array(&outArray);
    return ret;
}

ResultCode ReeFrameworkTaProxy::EndAuth(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    if (frameworkTa_ == nullptr) {
        LOG_ERROR("frameworkTa_ is nullptr");
        return RESULT_NEED_INIT;
    }

    Uint8Array inArray;
    VectorToCArray(in, inArray);
    Uint8Array outArray = EMPTY_ARRAY;
    auto ret = frameworkTa_->endAuth(scheduleId, reason, inArray, &outArray);
    if (outArray.contentSize > 0) {
        out.assign(outArray.data, outArray.data + outArray.contentSize);
    }
    ClearUint8Array(&outArray);
    return ret;
}

ResultCode ReeFrameworkTaProxy::BeginIdentify(
    uint64_t scheduleId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out)
{
    if (frameworkTa_ == nullptr) {
        LOG_ERROR("frameworkTa_ is nullptr");
        return RESULT_NEED_INIT;
    }

    Uint8Array inArray;
    VectorToCArray(in, inArray);
    Uint8Array outArray = EMPTY_ARRAY;
    auto ret = frameworkTa_->beginIdentify(scheduleId, inArray, &outArray);
    if (outArray.contentSize > 0) {
        out.assign(outArray.data, outArray.data + outArray.contentSize);
    }
    ClearUint8Array(&outArray);
    return ret;
}

ResultCode ReeFrameworkTaProxy::EndIdentify(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    if (frameworkTa_ == nullptr) {
        LOG_ERROR("frameworkTa_ is nullptr");
        return RESULT_NEED_INIT;
    }

    Uint8Array inArray;
    VectorToCArray(in, inArray);
    Uint8Array outArray = EMPTY_ARRAY;
    auto ret = frameworkTa_->endIdentify(scheduleId, reason, inArray, &outArray);
    if (outArray.contentSize > 0) {
        out.assign(outArray.data, outArray.data + outArray.contentSize);
    }
    ClearUint8Array(&outArray);
    return ret;
}

ResultCode ReeFrameworkTaProxy::Delete(const std::vector<uint64_t> &templateIdList)
{
    if (frameworkTa_ == nullptr) {
        LOG_ERROR("frameworkTa_ is nullptr");
        return RESULT_NEED_INIT;
    }

    Uint64Array templateIdArray;
    VectorToCArray(templateIdList, templateIdArray);
    return frameworkTa_->deleteTemplates(templateIdArray);
}

ResultCode ReeFrameworkTaProxy::SetCachedTemplates(const std::vector<uint64_t> &cachedTemplateIdList)
{
    if (frameworkTa_ == nullptr) {
        LOG_ERROR("frameworkTa_ is nullptr");
        return RESULT_NEED_INIT;
    }

    Uint64Array cachedTemplateIdArray;
    VectorToCArray(cachedTemplateIdList, cachedTemplateIdArray);
    return frameworkTa_->setCachedTemplates(cachedTemplateIdArray);
}

ResultCode ReeFrameworkTaProxy::SendCommand(uint32_t commandId, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    if (frameworkTa_ == nullptr) {
        LOG_ERROR("frameworkTa_ is nullptr");
        return RESULT_NEED_INIT;
    }

    Uint8Array inArray = EMPTY_ARRAY;
    VectorToCArray(in, inArray);
    Uint8Array outArray = EMPTY_ARRAY;
    auto ret = frameworkTa_->sendCommand(commandId, inArray, &outArray);
    if (outArray.contentSize > 0) {
        out.assign(outArray.data, outArray.data + outArray.contentSize);
    }
    ClearUint8Array(&outArray);
    return ret;
}
} // namespace OHOS::HDI::FaceAuth
