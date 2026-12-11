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

#include "framework_ta_proxy.h"

#include <cinttypes>

#include "framework_ta_cmd.h"
#include "data_parcel.h"

namespace OHOS::HDI::FaceAuth {

#ifdef TA_ENV_IN_TEE
std::unique_ptr<IFrameworkTaProxy> IFrameworkTaProxy::Create(void)
{
    return std::make_unique<FrameworkTaProxy>();
}
#endif

ResultCode FrameworkTaProxy::Init(void)
{
    auto ret = trustChannel_->Open();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Open trust channel failed")) {
        return ret;
    }
    std::vector<uint8_t> reply;
    LOG_INFO("TA_CMD_INIT send");
    ret = trustChannel_->SendRequest(TA_CMD_INIT, {}, reply);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Send request failed")) {
        return ret;
    }

    DataParcel parcel;
    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    auto ok = DataParcelReadInt32(&parcel, &result);
    if (IfTrueLogError(!ok, "Read result failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    if (IfTrueLogError(result != RESULT_SUCCESS, "Init failed")) {
        return static_cast<ResultCode>(result);
    }
    LOG_INFO("TA_CMD_INIT done, result=%" LOG_PUBLIC "d", result);
    return RESULT_SUCCESS;
}

ResultCode FrameworkTaProxy::Destroy(void)
{
    std::vector<uint8_t> reply;
    auto ret = trustChannel_->SendRequest(TA_CMD_DESTROY, {}, reply);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Send request failed")) {
        (void)trustChannel_->Close();
        return ret;
    }

    DataParcel parcel;
    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    auto ok = DataParcelReadInt32(&parcel, &result);
    if (IfTrueLogError(!ok, "Read result failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    if (IfTrueLogError(result != RESULT_SUCCESS, "destroy failed")) {
        return static_cast<ResultCode>(result);
    }
    ret =  trustChannel_->Close();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Close trust channel failed")) {
        return ret;
    }
    return RESULT_SUCCESS;
}

ResultCode FrameworkTaProxy::GetExecutorInfo(ExecutorInfo &executorInfo)
{
    std::vector<uint8_t> reply;
    LOG_INFO("TA_CMD_GET_EXECUTOR_INFO send");
    auto ret = trustChannel_->SendRequest(TA_CMD_GET_EXECUTOR_INFO, {}, reply);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Send request failed")) {
        return ret;
    }

    DataParcel parcel;
    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    auto ok = DataParcelReadInt32(&parcel, &result);
    if (IfTrueLogError(!ok, "Read result failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    if (IfTrueLogError(result != RESULT_SUCCESS, "Get executor info failed")) {
        return static_cast<ResultCode>(result);
    }
    ok = DataParcelReadUint32(&parcel, reinterpret_cast<uint32_t *>(&executorInfo.esl));
    if (IfTrueLogError(!ok, "Read esl failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelReadUint32(&parcel, reinterpret_cast<uint32_t *>(&executorInfo.maxTemplateAcl));
    if (IfTrueLogError(!ok, "Read maxTemplateAcl failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    uint32_t publicKeySize = 0;
    auto publicKeyPtr = DataParcelReadUint8Vector(&parcel, &publicKeySize);
    if (IfTrueLogError(publicKeyPtr == nullptr, "Read publicKey failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    executorInfo.publicKey.assign(publicKeyPtr, publicKeyPtr + publicKeySize);
    LOG_INFO("TA_CMD_GET_EXECUTOR_INFO done, esl=%" LOG_PUBLIC "u, acl=%" LOG_PUBLIC "u, pubKeySize=%" LOG_PUBLIC "u",
        executorInfo.esl, executorInfo.maxTemplateAcl, publicKeySize);
    return RESULT_SUCCESS;
}

ResultCode FrameworkTaProxy::OnRegisterFinish(const std::vector<uint64_t> &templateIdList,
    const std::vector<uint8_t> &frameworkPublicKey, const std::vector<uint8_t> &extraInfo)
{
    std::vector<uint8_t> data(DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel parcel;
    DataParcelInit(&parcel, data.data(), data.size());
    bool ok = DataParcelWriteUint64Vector(&parcel, templateIdList.data(), templateIdList.size());
    if (IfTrueLogError(!ok, "Write templateIdList failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint8Vector(&parcel, frameworkPublicKey.data(), frameworkPublicKey.size());
    if (IfTrueLogError(!ok, "Write frameworkPublicKey failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint8Vector(&parcel, extraInfo.data(), extraInfo.size());
    if (IfTrueLogError(!ok, "Write extraInfo failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    data.resize(GetDataParcelSize(&parcel));
    std::vector<uint8_t> reply;
    auto ret = trustChannel_->SendRequest(TA_CMD_ON_REGISTER, data, reply);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Send request failed")) {
        return ret;
    }
    int32_t result = RESULT_GENERAL_ERROR;

    DataParcelInit(&parcel, reply.data(), reply.size());
    ok = DataParcelReadInt32(&parcel, &result);
    if (IfTrueLogError(!ok, "Read result failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    if (IfTrueLogError(result != RESULT_SUCCESS, "OnRegisterFinish failed")) {
        return static_cast<ResultCode>(result);
    }
    return RESULT_SUCCESS;
}

ResultCode FrameworkTaProxy::BeginEnroll(uint64_t scheduleId, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    std::vector<uint8_t> data(DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel parcel;
    DataParcelInit(&parcel, data.data(), data.size());
    bool ok = DataParcelWriteUint64(&parcel, scheduleId);
    if (IfTrueLogError(!ok, "Write scheduleId failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint8Vector(&parcel, in.data(), in.size());
    if (IfTrueLogError(!ok, "Write in failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    data.resize(GetDataParcelSize(&parcel));
    std::vector<uint8_t> reply;
    LOG_INFO("TA_CMD_BEGIN_ENROLL send, scheduleId=%" LOG_PUBLIC PRIu64, scheduleId);
    auto ret = trustChannel_->SendRequest(TA_CMD_BEGIN_ENROLL, data, reply);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Send request failed")) {
        return ret;
    }

    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    ok = DataParcelReadInt32(&parcel, &result);
    if (IfTrueLogError(!ok, "Read result failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    uint32_t outSize = 0;
    auto outPtr = DataParcelReadUint8Vector(&parcel, &outSize);
    if (outPtr != nullptr && outSize > 0) {
        out.assign(outPtr, outPtr + outSize);
    }
    LOG_INFO("TA_CMD_BEGIN_ENROLL done, result=%" LOG_PUBLIC "d, outSize=%" LOG_PUBLIC "u", result, outSize);
    return static_cast<ResultCode>(result);
}

ResultCode FrameworkTaProxy::EndEnroll(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    std::vector<uint8_t> data(DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel parcel;
    DataParcelInit(&parcel, data.data(), data.size());
    bool ok = DataParcelWriteUint64(&parcel, scheduleId);
    if (IfTrueLogError(!ok, "Write scheduleId failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint32(&parcel, (uint32_t)reason);
    if (IfTrueLogError(!ok, "Write reason failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint8Vector(&parcel, in.data(), in.size());
    if (IfTrueLogError(!ok, "Write in failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    data.resize(GetDataParcelSize(&parcel));
    std::vector<uint8_t> reply;
    LOG_INFO("TA_CMD_END_ENROLL send, scheduleId=%" LOG_PUBLIC PRIu64 ", reason=%" LOG_PUBLIC "d", scheduleId, reason);
    auto ret = trustChannel_->SendRequest(TA_CMD_END_ENROLL, data, reply);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Send request failed")) {
        return ret;
    }

    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    ok = DataParcelReadInt32(&parcel, &result);
    if (IfTrueLogError(!ok, "Read result failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    uint32_t outSize = 0;
    auto outPtr = DataParcelReadUint8Vector(&parcel, &outSize);
    if (outPtr != nullptr && outSize > 0) {
        out.assign(outPtr, outPtr + outSize);
    }
    LOG_INFO("TA_CMD_END_ENROLL done, result=%" LOG_PUBLIC "d, outSize=%" LOG_PUBLIC "u", result, outSize);
    return static_cast<ResultCode>(result);
}

ResultCode FrameworkTaProxy::BeginAuth(uint64_t scheduleId, const std::vector<uint64_t> &templateIdList,
    const std::vector<uint8_t> &in, std::vector<uint8_t> &out)
{
    std::vector<uint8_t> data(DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel parcel;
    DataParcelInit(&parcel, data.data(), data.size());
    bool ok = DataParcelWriteUint64(&parcel, scheduleId);
    if (IfTrueLogError(!ok, "Write scheduleId failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint64Vector(&parcel, templateIdList.data(), templateIdList.size());
    if (IfTrueLogError(!ok, "Write templateIdList failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint8Vector(&parcel, in.data(), in.size());
    if (IfTrueLogError(!ok, "Write in failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    data.resize(GetDataParcelSize(&parcel));
    std::vector<uint8_t> reply;
    LOG_INFO("TA_CMD_BEGIN_AUTH send, scheduleId=%" LOG_PUBLIC PRIu64 ", templateCount=%zu",
        scheduleId, templateIdList.size());
    auto ret = trustChannel_->SendRequest(TA_CMD_BEGIN_AUTH, data, reply);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Send request failed")) {
        return ret;
    }

    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    ok = DataParcelReadInt32(&parcel, &result);
    if (IfTrueLogError(!ok, "Read result failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    uint32_t outSize = 0;
    auto outPtr = DataParcelReadUint8Vector(&parcel, &outSize);
    if (outPtr != nullptr && outSize > 0) {
        out.assign(outPtr, outPtr + outSize);
    }
    LOG_INFO("TA_CMD_BEGIN_AUTH done, result=%" LOG_PUBLIC "d, outSize=%" LOG_PUBLIC "u", result, outSize);
    return static_cast<ResultCode>(result);
}

ResultCode FrameworkTaProxy::EndAuth(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    std::vector<uint8_t> data(DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel parcel;
    DataParcelInit(&parcel, data.data(), data.size());
    bool ok = DataParcelWriteUint64(&parcel, scheduleId);
    if (IfTrueLogError(!ok, "Write scheduleId failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint32(&parcel, static_cast<uint32_t>(reason));
    if (IfTrueLogError(!ok, "Write reason failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint8Vector(&parcel, in.data(), in.size());
    if (IfTrueLogError(!ok, "Write in failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    data.resize(GetDataParcelSize(&parcel));
    std::vector<uint8_t> reply;
    LOG_INFO("TA_CMD_END_AUTH send, scheduleId=%" LOG_PUBLIC PRIu64 ", reason=%" LOG_PUBLIC "d", scheduleId, reason);
    auto ret = trustChannel_->SendRequest(TA_CMD_END_AUTH, data, reply);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Send request failed")) {
        return ret;
    }

    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    ok = DataParcelReadInt32(&parcel, &result);
    if (IfTrueLogError(!ok, "Read result failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    uint32_t outSize = 0;
    auto outPtr = DataParcelReadUint8Vector(&parcel, &outSize);
    if (outPtr != nullptr && outSize > 0) {
        out.assign(outPtr, outPtr + outSize);
    }
    LOG_INFO("TA_CMD_END_AUTH done, result=%" LOG_PUBLIC "d, outSize=%" LOG_PUBLIC "u", result, outSize);
    return static_cast<ResultCode>(result);
}

ResultCode FrameworkTaProxy::BeginIdentify(uint64_t scheduleId, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    std::vector<uint8_t> data(DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel parcel;
    DataParcelInit(&parcel, data.data(), data.size());
    bool ok = DataParcelWriteUint64(&parcel, scheduleId);
    if (IfTrueLogError(!ok, "Write scheduleId failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint8Vector(&parcel, in.data(), in.size());
    if (IfTrueLogError(!ok, "Write in failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    data.resize(GetDataParcelSize(&parcel));
    std::vector<uint8_t> reply;
    LOG_INFO("TA_CMD_BEGIN_IDENTIFY send, scheduleId=%" LOG_PUBLIC PRIu64, scheduleId);
    auto ret = trustChannel_->SendRequest(TA_CMD_BEGIN_IDENTIFY, data, reply);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Send request failed")) {
        return ret;
    }

    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    ok = DataParcelReadInt32(&parcel, &result);
    if (IfTrueLogError(!ok, "Read result failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    uint32_t outSize = 0;
    auto outPtr = DataParcelReadUint8Vector(&parcel, &outSize);
    if (outPtr != nullptr && outSize > 0) {
        out.assign(outPtr, outPtr + outSize);
    }
    LOG_INFO("TA_CMD_BEGIN_IDENTIFY done, result=%" LOG_PUBLIC "d, outSize=%" LOG_PUBLIC "u", result, outSize);
    return static_cast<ResultCode>(result);
}

ResultCode FrameworkTaProxy::EndIdentify(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    std::vector<uint8_t> data(DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel parcel;
    DataParcelInit(&parcel, data.data(), data.size());
    bool ok = DataParcelWriteUint64(&parcel, scheduleId);
    if (IfTrueLogError(!ok, "Write scheduleId failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint32(&parcel, (uint32_t)reason);
    if (IfTrueLogError(!ok, "Write reason failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint8Vector(&parcel, in.data(), in.size());
    if (IfTrueLogError(!ok, "Write in failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    data.resize(GetDataParcelSize(&parcel));
    std::vector<uint8_t> reply;
    LOG_INFO("TA_CMD_END_IDENTIFY send, scheduleId=%" LOG_PUBLIC PRIu64 ", reason=%" LOG_PUBLIC "d",
        scheduleId, reason);
    auto ret = trustChannel_->SendRequest(TA_CMD_END_IDENTIFY, data, reply);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Send request failed")) {
        return ret;
    }

    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    ok = DataParcelReadInt32(&parcel, &result);
    if (IfTrueLogError(!ok, "Read result failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    uint32_t outSize = 0;
    auto outPtr = DataParcelReadUint8Vector(&parcel, &outSize);
    if (outPtr != nullptr && outSize > 0) {
        out.assign(outPtr, outPtr + outSize);
    }
    LOG_INFO("TA_CMD_END_IDENTIFY done, result=%" LOG_PUBLIC "d, outSize=%" LOG_PUBLIC "u", result, outSize);
    return static_cast<ResultCode>(result);
}

ResultCode FrameworkTaProxy::Delete(const std::vector<uint64_t> &templateIdList)
{
    std::vector<uint8_t> data(DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel parcel;
    DataParcelInit(&parcel, data.data(), data.size());
    bool ok = DataParcelWriteUint64Vector(&parcel, templateIdList.data(), templateIdList.size());
    if (IfTrueLogError(!ok, "Write templateIdList failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    data.resize(GetDataParcelSize(&parcel));
    std::vector<uint8_t> reply;
    LOG_INFO("TA_CMD_DELETE send, templateCount=%zu", templateIdList.size());
    auto ret = trustChannel_->SendRequest(TA_CMD_DELETE, data, reply);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Send request failed")) {
        return ret;
    }

    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    ok = DataParcelReadInt32(&parcel, &result);
    if (IfTrueLogError(!ok, "Read result failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    if (IfTrueLogError(result != RESULT_SUCCESS, "Delete failed")) {
        return static_cast<ResultCode>(result);
    }
    LOG_INFO("TA_CMD_DELETE done, result=%" LOG_PUBLIC "d", result);
    return RESULT_SUCCESS;
}

ResultCode FrameworkTaProxy::SetCachedTemplates(const std::vector<uint64_t> &cachedTemplateIdList)
{
    std::vector<uint8_t> data(DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel parcel;
    DataParcelInit(&parcel, data.data(), data.size());
    bool ok = DataParcelWriteUint64Vector(&parcel, cachedTemplateIdList.data(), cachedTemplateIdList.size());
    if (IfTrueLogError(!ok, "Write cachedTemplateIdList failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    data.resize(GetDataParcelSize(&parcel));
    std::vector<uint8_t> reply;
    LOG_INFO("TA_CMD_SET_CACHED_TEMPLATES send, templateCount=%zu", cachedTemplateIdList.size());
    auto ret = trustChannel_->SendRequest(TA_CMD_SET_CACHED_TEMPLATES, data, reply);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Send request failed")) {
        return ret;
    }

    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    ok = DataParcelReadInt32(&parcel, &result);
    if (IfTrueLogError(!ok, "Read result failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    if (IfTrueLogError(result != RESULT_SUCCESS, "SetCachedTemplates failed")) {
        return static_cast<ResultCode>(result);
    }
    LOG_INFO("TA_CMD_SET_CACHED_TEMPLATES done, result=%" LOG_PUBLIC "d", result);
    return RESULT_SUCCESS;
}

ResultCode FrameworkTaProxy::SendCommand(uint32_t commandId, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    LOG_DEBUG("FrameworkTaProxy::SendCommand commandId = %" LOG_PUBLIC "#x", commandId);
    std::vector<uint8_t> data(DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel parcel;
    DataParcelInit(&parcel, data.data(), data.size());
    bool ok = DataParcelWriteUint32(&parcel, commandId);
    if (IfTrueLogError(!ok, "Write commandId failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint8Vector(&parcel, in.data(), in.size());
    if (IfTrueLogError(!ok, "Write in failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    data.resize(GetDataParcelSize(&parcel));
    std::vector<uint8_t> reply;
    auto ret = trustChannel_->SendRequest(TA_CMD_SEND_COMMAND, data, reply);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Send request failed")) {
        return ret;
    }

    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    ok = DataParcelReadInt32(&parcel, &result);
    if (IfTrueLogError(!ok, "Read result failed")) {
        return RESULT_SERIALIZE_FAILED;
    }
    uint32_t outSize = 0;
    auto outPtr = DataParcelReadUint8Vector(&parcel, &outSize);
    if (outPtr != nullptr && outSize > 0) {
        out.assign(outPtr, outPtr + outSize);
    }
    LOG_INFO("TA_CMD_SEND_COMMAND done, cmd=0x%" LOG_PUBLIC "x, result=%" LOG_PUBLIC "d, outSize=%" LOG_PUBLIC "u",
        commandId, result, outSize);
    return static_cast<ResultCode>(result);
}
} // namespace OHOS::HDI::FaceAuth
