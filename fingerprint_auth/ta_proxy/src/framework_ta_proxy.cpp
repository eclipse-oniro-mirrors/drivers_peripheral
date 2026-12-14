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
#include "framework_ta_cmd.h"
#include "data_parcel.h"

namespace OHOS::HDI::FingerprintAuth {

#ifndef TA_ENV_IN_REE
std::unique_ptr<IFrameworkTaProxy> IFrameworkTaProxy::Create()
{
    return std::make_unique<FrameworkTaProxy>();
}
#endif

ResultCode FrameworkTaProxy::Init()
{
    auto ret = trustChannel_->Open();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Open trust channel failed");
        return ret;
    }
    std::vector<uint8_t> reply;
    ret = trustChannel_->SendRequest(TA_CMD_INIT, {}, reply);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Send request failed");
        trustChannel_->Close();
        return ret;
    }
    DataParcel parcel;
    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    auto ok = DataParcelReadInt32(&parcel, &result);
    if (!ok) {
        LOG_ERROR("Read result failed");
        trustChannel_->Close();
        return RESULT_SERIALIZE_FAILED;
    }
    if (result != RESULT_SUCCESS) {
        LOG_ERROR("Init failed");
        trustChannel_->Close();
        return static_cast<ResultCode>(result);
    }

    return RESULT_SUCCESS;
}

ResultCode FrameworkTaProxy::Destroy()
{
    std::vector<uint8_t> reply;
    auto ret = trustChannel_->SendRequest(TA_CMD_DESTROY, {}, reply);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Send request failed");
        trustChannel_->Close();
        return ret;
    }
    DataParcel parcel;
    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    auto ok = DataParcelReadInt32(&parcel, &result);
    if (!ok) {
        LOG_ERROR("Read result failed");
        trustChannel_->Close();
        return RESULT_SERIALIZE_FAILED;
    }
    if (result != RESULT_SUCCESS) {
        LOG_ERROR("Destroy failed");
        trustChannel_->Close();
        return static_cast<ResultCode>(result);
    }
    ret = trustChannel_->Close();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Close trust channel failed");
        return ret;
    }

    return RESULT_SUCCESS;
}

ResultCode FrameworkTaProxy::GetExecutorInfo(ExecutorInfo &executorInfo)
{
    std::vector<uint8_t> reply;
    auto ret = trustChannel_->SendRequest(TA_CMD_GET_EXECUTOR_INFO, {}, reply);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Send request failed");
        return ret;
    }

    DataParcel parcel;
    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    auto ok = DataParcelReadInt32(&parcel, &result);
    if (!ok) {
        LOG_ERROR("Read result failed");
        return RESULT_SERIALIZE_FAILED;
    }
    if (result != RESULT_SUCCESS) {
        LOG_ERROR("Get executor info failed");
        return static_cast<ResultCode>(result);
    }

    uint32_t esl = 0;
    ok = DataParcelReadUint32(&parcel, &esl);
    if (!ok) {
        LOG_ERROR("Read esl failed");
        return RESULT_SERIALIZE_FAILED;
    }
    executorInfo.esl = static_cast<Esl>(esl);

    uint32_t maxTemplateAcl = 0;
    ok = DataParcelReadUint32(&parcel, &maxTemplateAcl);
    if (!ok) {
        LOG_ERROR("Read maxTemplateAcl failed");
        return RESULT_SERIALIZE_FAILED;
    }
    executorInfo.maxTemplateAcl = static_cast<Acl>(maxTemplateAcl);

    uint32_t publicKeySize = 0;
    auto publicKeyPtr = DataParcelReadUint8Vector(&parcel, &publicKeySize);
    if (publicKeyPtr == nullptr || publicKeySize == 0) {
        LOG_ERROR("Read publicKey failed");
        return RESULT_SERIALIZE_FAILED;
    }

    executorInfo.publicKey.assign(publicKeyPtr, publicKeyPtr + publicKeySize);
    return RESULT_SUCCESS;
}

ResultCode FrameworkTaProxy::OnRegisterFinish(const std::vector<uint64_t> &templateIdList,
    const std::vector<uint8_t> &frameworkPublicKey, const std::vector<uint8_t> &extraInfo)
{
    LOG_INFO("FrameworkTaProxy::OnRegisterFinish start");
    std::unique_lock<std::mutex> lock(dataParcelMutex_);
    dataParcelBuf_.assign(DATA_PARCEL_MAX_BUF_SIZE, 0);
    DataParcel parcel;
    DataParcelInit(&parcel, dataParcelBuf_.data(), dataParcelBuf_.size());

    bool ok = DataParcelWriteUint64Vector(&parcel, templateIdList.data(), templateIdList.size());
    if (!ok) {
        LOG_ERROR("Write templateIdList failed");
        return RESULT_SERIALIZE_FAILED;
    }

    ok = DataParcelWriteUint8Vector(&parcel, frameworkPublicKey.data(), frameworkPublicKey.size());
    if (!ok) {
        LOG_ERROR("Write frameworkPublicKey failed");
        return RESULT_SERIALIZE_FAILED;
    }

    ok = DataParcelWriteUint8Vector(&parcel, extraInfo.data(), extraInfo.size());
    if (!ok) {
        LOG_ERROR("Write extraInfo failed");
        return RESULT_SERIALIZE_FAILED;
    }

    dataParcelBuf_.resize(DataParcelGetSize(&parcel));
    std::vector<uint8_t> data = dataParcelBuf_;
    lock.unlock();
    std::vector<uint8_t> reply;

    LOG_INFO("FrameworkTaProxy::OnRegisterFinish send request");
    auto ret = trustChannel_->SendRequest(TA_CMD_ON_REGISTER, data, reply);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Send request failed");
        return ret;
    }
    int32_t result = RESULT_GENERAL_ERROR;
    DataParcelInit(&parcel, reply.data(), reply.size());
    ok = DataParcelReadInt32(&parcel, &result);
    if (!ok) {
        LOG_ERROR("Read result failed");
        return RESULT_SERIALIZE_FAILED;
    }
    if (result != RESULT_SUCCESS) {
        LOG_ERROR("OnRegisterFinish failed");
        return static_cast<ResultCode>(result);
    }

    LOG_INFO("FrameworkTaProxy::OnRegisterFinish end");
    return RESULT_SUCCESS;
}

ResultCode FrameworkTaProxy::BeginEnroll(uint64_t scheduleId, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    LOG_INFO("FrameworkTaProxy::BeginEnroll start");
    std::unique_lock<std::mutex> lock(dataParcelMutex_);
    dataParcelBuf_.assign(DATA_PARCEL_MAX_BUF_SIZE, 0);
    DataParcel parcel;
    DataParcelInit(&parcel, dataParcelBuf_.data(), dataParcelBuf_.size());
    bool ok = DataParcelWriteUint64(&parcel, scheduleId);
    if (!ok) {
        LOG_ERROR("Write scheduleId failed");
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint8Vector(&parcel, in.data(), in.size());
    if (!ok) {
        LOG_ERROR("Write in failed");
        return RESULT_SERIALIZE_FAILED;
    }
    dataParcelBuf_.resize(DataParcelGetSize(&parcel));
    std::vector<uint8_t> data = dataParcelBuf_;
    lock.unlock();
    std::vector<uint8_t> reply;
    LOG_INFO("FrameworkTaProxy::BeginEnroll send request");
    auto ret = trustChannel_->SendRequest(TA_CMD_BEGIN_ENROLL, data, reply);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Send request failed");
        return ret;
    }

    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    ok = DataParcelReadInt32(&parcel, &result);
    if (!ok) {
        LOG_ERROR("Read result failed");
        return RESULT_SERIALIZE_FAILED;
    }
    if (result != RESULT_SUCCESS) {
        LOG_ERROR("BeginEnroll failed");
        return static_cast<ResultCode>(result);
    }
    uint32_t outSize = 0;
    auto outPtr = DataParcelReadUint8Vector(&parcel, &outSize);
    if (outPtr != nullptr && outSize > 0) {
        out.assign(outPtr, outPtr + outSize);
    }

    LOG_INFO("FrameworkTaProxy::BeginEnroll end");
    return RESULT_SUCCESS;
}

ResultCode FrameworkTaProxy::EndEnroll(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    LOG_INFO("FrameworkTaProxy::EndEnroll start");
    std::unique_lock<std::mutex> lock(dataParcelMutex_);
    dataParcelBuf_.assign(DATA_PARCEL_MAX_BUF_SIZE, 0);
    DataParcel parcel;
    DataParcelInit(&parcel, dataParcelBuf_.data(), dataParcelBuf_.size());
    bool ok = DataParcelWriteUint64(&parcel, scheduleId);
    if (!ok) {
        LOG_ERROR("Write scheduleId failed");
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint32(&parcel, static_cast<uint32_t>(reason));
    if (!ok) {
        LOG_ERROR("Write reason failed");
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint8Vector(&parcel, in.data(), in.size());
    if (!ok) {
        LOG_ERROR("Write in failed");
        return RESULT_SERIALIZE_FAILED;
    }
    dataParcelBuf_.resize(DataParcelGetSize(&parcel));
    std::vector<uint8_t> data = dataParcelBuf_;
    lock.unlock();
    std::vector<uint8_t> reply;
    auto ret = trustChannel_->SendRequest(TA_CMD_END_ENROLL, data, reply);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Send request failed");
        return ret;
    }

    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    ok = DataParcelReadInt32(&parcel, &result);
    if (!ok) {
        LOG_ERROR("Read result failed");
        return RESULT_SERIALIZE_FAILED;
    }
    if ((result != RESULT_SUCCESS && result != RESULT_ENROLL_PROGRESS)) {
        LOG_ERROR("EndEnroll failed");
        return static_cast<ResultCode>(result);
    }
    uint32_t outSize = 0;
    auto outPtr = DataParcelReadUint8Vector(&parcel, &outSize);
    if (outPtr != nullptr && outSize > 0) {
        out.assign(outPtr, outPtr + outSize);
    }

    return RESULT_SUCCESS;
}

ResultCode FrameworkTaProxy::BeginAuth(uint64_t scheduleId, const std::vector<uint64_t> &templateIdList,
    const std::vector<uint8_t> &in, std::vector<uint8_t> &out)
{
    std::unique_lock<std::mutex> lock(dataParcelMutex_);
    dataParcelBuf_.assign(DATA_PARCEL_MAX_BUF_SIZE, 0);
    DataParcel parcel;
    DataParcelInit(&parcel, dataParcelBuf_.data(), dataParcelBuf_.size());
    bool ok = DataParcelWriteUint64(&parcel, scheduleId);
    if (!ok) {
        LOG_ERROR("Write scheduleId failed");
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint64Vector(&parcel, templateIdList.data(), templateIdList.size());
    if (!ok) {
        LOG_ERROR("Write templateIdList failed");
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint8Vector(&parcel, in.data(), in.size());
    if (!ok) {
        LOG_ERROR("Write in failed");
        return RESULT_SERIALIZE_FAILED;
    }
    dataParcelBuf_.resize(DataParcelGetSize(&parcel));
    std::vector<uint8_t> data = dataParcelBuf_;
    lock.unlock();
    std::vector<uint8_t> reply;
    auto ret = trustChannel_->SendRequest(TA_CMD_BEGIN_AUTH, data, reply);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Send request failed");
        return ret;
    }
    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    ok = DataParcelReadInt32(&parcel, &result);
    if (!ok) {
        LOG_ERROR("Read result failed");
        return RESULT_SERIALIZE_FAILED;
    }
    if (result != RESULT_SUCCESS) {
        LOG_ERROR("BeginAuth failed");
        return static_cast<ResultCode>(result);
    }
    uint32_t outSize = 0;
    auto outPtr = DataParcelReadUint8Vector(&parcel, &outSize);
    if (outPtr != nullptr && outSize > 0) {
        out.assign(outPtr, outPtr + outSize);
    }

    return RESULT_SUCCESS;
}

ResultCode FrameworkTaProxy::EndAuth(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    std::unique_lock<std::mutex> lock(dataParcelMutex_);
    dataParcelBuf_.assign(DATA_PARCEL_MAX_BUF_SIZE, 0);
    DataParcel parcel;
    DataParcelInit(&parcel, dataParcelBuf_.data(), dataParcelBuf_.size());
    bool ok = DataParcelWriteUint64(&parcel, scheduleId);
    if (!ok) {
        LOG_ERROR("Write scheduleId failed");
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint32(&parcel, static_cast<uint32_t>(reason));
    if (!ok) {
        LOG_ERROR("Write reason failed");
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint8Vector(&parcel, in.data(), in.size());
    if (!ok) {
        LOG_ERROR("Write in failed");
        return RESULT_SERIALIZE_FAILED;
    }
    dataParcelBuf_.resize(DataParcelGetSize(&parcel));
    std::vector<uint8_t> data = dataParcelBuf_;
    lock.unlock();
    std::vector<uint8_t> reply;
    auto ret = trustChannel_->SendRequest(TA_CMD_END_AUTH, data, reply);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Send request failed");
        return ret;
    }
    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    ok = DataParcelReadInt32(&parcel, &result);
    if (!ok) {
        LOG_ERROR("Read result failed");
        return RESULT_SERIALIZE_FAILED;
    }
    if (result != RESULT_SUCCESS) {
        LOG_ERROR("EndAuth failed, taResult=%{public}d replySize=%{public}zu", result, reply.size());
        return static_cast<ResultCode>(result);
    }
    uint32_t outSize = 0;
    auto outPtr = DataParcelReadUint8Vector(&parcel, &outSize);
    if (outPtr != nullptr && outSize > 0) {
        out.assign(outPtr, outPtr + outSize);
    }

    return RESULT_SUCCESS;
}

ResultCode FrameworkTaProxy::BeginIdentify(uint64_t scheduleId, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    std::unique_lock<std::mutex> lock(dataParcelMutex_);
    dataParcelBuf_.assign(DATA_PARCEL_MAX_BUF_SIZE, 0);
    DataParcel parcel;
    DataParcelInit(&parcel, dataParcelBuf_.data(), dataParcelBuf_.size());
    bool ok = DataParcelWriteUint64(&parcel, scheduleId);
    if (!ok) {
        LOG_ERROR("Write scheduleId failed");
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint8Vector(&parcel, in.data(), in.size());
    if (!ok) {
        LOG_ERROR("Write in failed");
        return RESULT_SERIALIZE_FAILED;
    }
    dataParcelBuf_.resize(DataParcelGetSize(&parcel));
    std::vector<uint8_t> data = dataParcelBuf_;
    lock.unlock();
    std::vector<uint8_t> reply;
    auto ret = trustChannel_->SendRequest(TA_CMD_BEGIN_IDENTIFY, data, reply);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Send request failed");
        return ret;
    }
    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    ok = DataParcelReadInt32(&parcel, &result);
    if (!ok) {
        LOG_ERROR("Read result failed");
        return RESULT_SERIALIZE_FAILED;
    }
    if (result != RESULT_SUCCESS) {
        LOG_ERROR("BeginIdentify failed");
        return static_cast<ResultCode>(result);
    }
    uint32_t outSize = 0;
    auto outPtr = DataParcelReadUint8Vector(&parcel, &outSize);
    if (outPtr != nullptr && outSize > 0) {
        out.assign(outPtr, outPtr + outSize);
    }
    return RESULT_SUCCESS;
}

ResultCode FrameworkTaProxy::EndIdentify(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    std::unique_lock<std::mutex> lock(dataParcelMutex_);
    dataParcelBuf_.assign(DATA_PARCEL_MAX_BUF_SIZE, 0);
    DataParcel parcel;
    DataParcelInit(&parcel, dataParcelBuf_.data(), dataParcelBuf_.size());
    bool ok = DataParcelWriteUint64(&parcel, scheduleId);
    if (!ok) {
        LOG_ERROR("Write scheduleId failed");
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint32(&parcel, static_cast<uint32_t>(reason));
    if (!ok) {
        LOG_ERROR("Write reason failed");
        return RESULT_SERIALIZE_FAILED;
    }
    ok = DataParcelWriteUint8Vector(&parcel, in.data(), in.size());
    if (!ok) {
        LOG_ERROR("Write in failed");
        return RESULT_SERIALIZE_FAILED;
    }
    dataParcelBuf_.resize(DataParcelGetSize(&parcel));
    std::vector<uint8_t> data = dataParcelBuf_;
    lock.unlock();
    std::vector<uint8_t> reply;
    auto ret = trustChannel_->SendRequest(TA_CMD_END_IDENTIFY, data, reply);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Send request failed");
        return ret;
    }
    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    ok = DataParcelReadInt32(&parcel, &result);
    if (!ok) {
        LOG_ERROR("Read result failed");
        return RESULT_SERIALIZE_FAILED;
    }
    if (result != RESULT_SUCCESS) {
        LOG_ERROR("EndIdentify failed");
        return static_cast<ResultCode>(result);
    }
    uint32_t outSize = 0;
    auto outPtr = DataParcelReadUint8Vector(&parcel, &outSize);
    if (outPtr != nullptr && outSize > 0) {
        out.assign(outPtr, outPtr + outSize);
    }

    return RESULT_SUCCESS;
}

ResultCode FrameworkTaProxy::Delete(const std::vector<uint64_t> &templateIdList)
{
    std::unique_lock<std::mutex> lock(dataParcelMutex_);
    dataParcelBuf_.assign(DATA_PARCEL_MAX_BUF_SIZE, 0);
    DataParcel parcel;
    DataParcelInit(&parcel, dataParcelBuf_.data(), dataParcelBuf_.size());
    bool ok = DataParcelWriteUint64Vector(&parcel, templateIdList.data(), templateIdList.size());
    if (!ok) {
        LOG_ERROR("Write templateIdList failed");
        return RESULT_SERIALIZE_FAILED;
    }
    dataParcelBuf_.resize(DataParcelGetSize(&parcel));
    std::vector<uint8_t> data = dataParcelBuf_;
    lock.unlock();
    std::vector<uint8_t> reply;
    auto ret = trustChannel_->SendRequest(TA_CMD_DELETE, data, reply);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Send request failed");
        return ret;
    }
    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    ok = DataParcelReadInt32(&parcel, &result);
    if (!ok) {
        LOG_ERROR("Read result failed");
        return RESULT_SERIALIZE_FAILED;
    }
    if (result != RESULT_SUCCESS) {
        LOG_ERROR("Delete failed");
        return static_cast<ResultCode>(result);
    }

    return RESULT_SUCCESS;
}

ResultCode FrameworkTaProxy::SetCachedTemplates(const std::vector<uint64_t> &cachedTemplateIdList)
{
    std::unique_lock<std::mutex> lock(dataParcelMutex_);
    dataParcelBuf_.assign(DATA_PARCEL_MAX_BUF_SIZE, 0);
    DataParcel parcel;
    DataParcelInit(&parcel, dataParcelBuf_.data(), dataParcelBuf_.size());
    bool ok = DataParcelWriteUint64Vector(&parcel, cachedTemplateIdList.data(), cachedTemplateIdList.size());
    if (!ok) {
        LOG_ERROR("Write cachedTemplateIdList failed");
        return RESULT_SERIALIZE_FAILED;
    }
    dataParcelBuf_.resize(DataParcelGetSize(&parcel));
    std::vector<uint8_t> data = dataParcelBuf_;
    lock.unlock();
    std::vector<uint8_t> reply;
    auto ret = trustChannel_->SendRequest(TA_CMD_SET_CACHED_TEMPLATES, data, reply);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Send request failed");
        return ret;
    }
    DataParcelInit(&parcel, reply.data(), reply.size());
    int32_t result = RESULT_GENERAL_ERROR;
    ok = DataParcelReadInt32(&parcel, &result);
    if (!ok) {
        LOG_ERROR("Read result failed");
        return RESULT_SERIALIZE_FAILED;
    }
    if (result != RESULT_SUCCESS) {
        LOG_ERROR("SetCachedTemplates failed");
        return static_cast<ResultCode>(result);
    }

    return RESULT_SUCCESS;
}

ResultCode FrameworkTaProxy::SendCommand(uint32_t commandId, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    LOG_INFO("FrameworkTaProxy::SendCommand commandId = %" LOG_PUBLIC "#x", commandId);

    std::unique_lock<std::mutex> lock(dataParcelMutex_);
    dataParcelBuf_.assign(DATA_PARCEL_MAX_BUF_SIZE, 0);
    DataParcel parcel;
    DataParcelInit(&parcel, dataParcelBuf_.data(), dataParcelBuf_.size());

    bool ok = DataParcelWriteUint32(&parcel, commandId);
    if (!ok) {
        LOG_ERROR("Write commandId failed");
        return RESULT_SERIALIZE_FAILED;
    }

    ok = DataParcelWriteUint8Vector(&parcel, in.data(), in.size());
    if (!ok) {
        LOG_ERROR("Write in failed");
        return RESULT_SERIALIZE_FAILED;
    }
    dataParcelBuf_.resize(DataParcelGetSize(&parcel));
    std::vector<uint8_t> data = dataParcelBuf_;
    lock.unlock();

    std::vector<uint8_t> reply;

    LOG_INFO("FrameworkTaProxy::SendCommand send request");
    auto ret = trustChannel_->SendRequest(TA_CMD_SEND_COMMAND, data, reply);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Send request failed");
        return ret;
    }
    DataParcelInit(&parcel, reply.data(), reply.size());

    int32_t result = RESULT_GENERAL_ERROR;
    ok = DataParcelReadInt32(&parcel, &result);
    if (!ok) {
        LOG_ERROR("Read result failed");
        return RESULT_SERIALIZE_FAILED;
    }

    LOG_INFO("FrameworkTaProxy::SendCommand ret = %" LOG_PUBLIC "d", result);
    uint32_t outSize = 0;
    auto outPtr = DataParcelReadUint8Vector(&parcel, &outSize);
    if (outPtr != nullptr && outSize > 0) {
        out.assign(outPtr, outPtr + outSize);
    }

    LOG_INFO("FrameworkTaProxy::SendCommand end, commandId = %" LOG_PUBLIC "#x", commandId);
    return static_cast<ResultCode>(result);
}

} // namespace OHOS::HDI::FingerprintAuth
