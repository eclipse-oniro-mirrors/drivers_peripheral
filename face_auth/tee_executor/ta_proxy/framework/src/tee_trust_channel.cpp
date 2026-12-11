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

#include "tee_trust_channel.h"

#include <chrono>
#include <thread>
#include <future>
#include <cinttypes>

#include "face_log.h"

namespace OHOS::HDI::FaceAuth {

namespace {
    constexpr uint32_t TA_OUT_BUFFER_SIZE = 8192;
    constexpr const char *TA_PATH = "/vendor/etc/passthrough/teeos/ta/a7444cef-3030-4c94-8283-3731ae3cb99d.sec";
    constexpr uint32_t OPERATION_START_FLAG = 1;
    constexpr uint32_t FIXED_HEADER = 0xFACE;
}

std::unique_ptr<ITrustChannel> ITrustChannel::Create()
{
    return std::make_unique<TeeTrustChannel>();
}

ResultCode TeeTrustChannel::Open()
{
    LOG_DEBUG("Open TeeTrustChannel");
    constexpr int32_t MAX_INIT_RETRY_TIMES = 20;
    constexpr int32_t INIT_RETRY_INTERVAL_MS = 300;
    TEEC_Result ret = TEEC_SUCCESS;
    for (int32_t retry = 0; retry < MAX_INIT_RETRY_TIMES; ++retry) {
        ret = TEEC_InitializeContext(nullptr, &context_);
        if (ret == TEEC_SUCCESS) {
            break;
        }
        LOG_ERROR("TEEC_InitializeContext failed, ret = %" LOG_PUBLIC "d, retry %" LOG_PUBLIC "d",
            ret, retry + 1);
        std::this_thread::sleep_for(std::chrono::milliseconds(INIT_RETRY_INTERVAL_MS));
    }
    if (ret != TEEC_SUCCESS) {
        return RESULT_OPEN_TRUST_CHANNEL_FAIL;
    }

    TEEC_Operation operation{};
    operation.started = OPERATION_START_FLAG;
    operation.paramTypes = TEEC_PARAM_TYPES(TEEC_NONE, TEEC_NONE, TEEC_NONE, TEEC_NONE);
    uint32_t returnOrigin = TEEC_SUCCESS;
    context_.ta_path = const_cast<uint8_t *>(reinterpret_cast<const uint8_t *>(TA_PATH));
    ret = TEEC_OpenSession(&context_, &session_, &uuid_, TEEC_LOGIN_IDENTIFY, nullptr, &operation, &returnOrigin);
    if (ret != TEEC_SUCCESS) {
        LOG_ERROR("TEEC_OpenSession failed, ret = %" LOG_PUBLIC "#x, returnOrigin = %" LOG_PUBLIC "#x", ret,
            returnOrigin);
        TEEC_FinalizeContext(&context_);
        return RESULT_OPEN_TRUST_CHANNEL_FAIL;
    }
    LOG_DEBUG("Open TeeTrustChannel success");
    opened_ = true;
    return RESULT_SUCCESS;
}

ResultCode TeeTrustChannel::Close()
{
    if (!opened_) {
        return RESULT_SUCCESS;
    }
    TEEC_CloseSession(&session_);
    TEEC_FinalizeContext(&context_);
    opened_ = false;
    return RESULT_SUCCESS;
}

ResultCode TeeTrustChannel::SendRequest(uint32_t cmd, const std::vector<uint8_t> &data, std::vector<uint8_t> &reply)
{
    std::lock_guard<std::mutex> lock(sendRequestMutex_);
    LOG_INFO("SendRequest begin, cmd=%" LOG_PUBLIC "u, inputSize=%zu", cmd, data.size());
    // To prevent the input data from being empty, add a fixed header.
    uint32_t fixHeader = FIXED_HEADER;
    uint8_t *header = reinterpret_cast<uint8_t *>(&fixHeader);
    std::vector<uint8_t> inData(header, header + sizeof(fixHeader));
    inData.insert(inData.end(), data.begin(), data.end());
    TEEC_Operation operation{};
    operation.started = OPERATION_START_FLAG;
    operation.paramTypes = TEEC_PARAM_TYPES(TEEC_MEMREF_TEMP_INPUT, TEEC_MEMREF_TEMP_OUTPUT, TEEC_NONE, TEEC_NONE);
    operation.params[0].tmpref.buffer = reinterpret_cast<void *>(const_cast<uint8_t *>(inData.data()));
    operation.params[0].tmpref.size = inData.size();
    std::vector<uint8_t> outData(TA_OUT_BUFFER_SIZE);
    operation.params[1].tmpref.buffer = reinterpret_cast<void *>(outData.data());
    operation.params[1].tmpref.size = outData.size();

    uint32_t returnOrigin = TEEC_SUCCESS;
    ResultCode ret = RESULT_SUCCESS;
    if (auto err = TEEC_InvokeCommand(&session_, cmd, &operation, &returnOrigin); err != TEEC_SUCCESS) {
        LOG_ERROR("TEEC_InvokeCommand failed, cmd=%" LOG_PUBLIC "u, ret=%" LOG_PUBLIC "#x, returnOrigin=%"
            LOG_PUBLIC "#x", cmd, err, returnOrigin);
        ret = RESULT_TRUST_CHANNEL_SEND_REQUEST_FAIL;
    }

    if (ret == RESULT_SUCCESS) {
        uint32_t actualOutSize = operation.params[1].tmpref.size;
        if (actualOutSize > outData.size()) {
            LOG_ERROR("SendRequest output size out of range, actualOutSize=%" LOG_PUBLIC "u", actualOutSize);
            return RESULT_TRUST_CHANNEL_SEND_REQUEST_FAIL;
        }
        LOG_INFO("SendRequest success, cmd=%" LOG_PUBLIC "u, outputSize=%" LOG_PUBLIC "u", cmd, actualOutSize);
        reply.assign(outData.begin(), outData.begin() + actualOutSize);
    }
    return ret;
}
} // namespace OHOS::HDI::FaceAuth
