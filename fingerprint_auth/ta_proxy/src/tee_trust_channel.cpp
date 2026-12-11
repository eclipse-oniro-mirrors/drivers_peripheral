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

#include <unistd.h>

#include "fingerprint_config.h"
#include "fingerprint_log.h"

namespace OHOS::HDI::FingerprintAuth {

namespace {
constexpr uint32_t TA_OUT_BUFFER_SIZE = FP_TA_OUT_BUFFER_SIZE;
constexpr const char *TA_PATH =
    "/vendor/etc/passthrough/teeos/ta/f8cf10f1-98db-4fd2-8872-e0866bcb5199.sec";
constexpr uint32_t OPERATION_START_FLAG = 1;
constexpr uint32_t FIXED_HEADER = 0xFACE;
// ATM/cadaemon may not be ready during early boot; retry TEEC init like face/pin/user auth.
constexpr int TEE_INIT_RETRY_TIMES = 20;
constexpr int TEE_INIT_RETRY_INTERVAL_MS = 300;
} // namespace

std::unique_ptr<ITrustChannel> ITrustChannel::Create()
{
    return std::make_unique<TeeTrustChannel>();
}

ResultCode TeeTrustChannel::Open()
{
    LOG_DEBUG("Open TeeTrustChannel");
    if (opened_.load()) {
        LOG_DEBUG("TeeTrustChannel already opened");
        return RESULT_SUCCESS;
    }
    TEEC_Result ret = TEEC_ERROR_GENERIC;
    for (int i = 0; i < TEE_INIT_RETRY_TIMES; ++i) {
        ret = TEEC_InitializeContext(nullptr, &context_);
        if (ret == TEEC_SUCCESS) {
            break;
        }
        LOG_ERROR("TEEC_InitializeContext failed, ret = 0x%" LOG_PUBLIC "x, retry %" LOG_PUBLIC "d/%"
            LOG_PUBLIC "d", ret, i + 1, TEE_INIT_RETRY_TIMES);
        usleep(TEE_INIT_RETRY_INTERVAL_MS * 1000);
    }
    if (ret != TEEC_SUCCESS) {
        LOG_ERROR("TEEC_InitializeContext failed after retry, ret = 0x%" LOG_PUBLIC "x", ret);
        return RESULT_OPEN_TRUST_CHANNEL_FAIL;
    }

    TEEC_Operation operation = {};
    operation.started = OPERATION_START_FLAG;
    operation.paramTypes = TEEC_PARAM_TYPES(TEEC_NONE, TEEC_NONE, TEEC_NONE, TEEC_NONE);
    uint32_t returnOrigin = TEEC_SUCCESS;
    context_.ta_path = const_cast<uint8_t *>(reinterpret_cast<const uint8_t *>(TA_PATH));
    for (int i = 0; i < TEE_INIT_RETRY_TIMES; ++i) {
        ret = TEEC_OpenSession(&context_, &session_, &uuid_, TEEC_LOGIN_IDENTIFY, nullptr, &operation,
            &returnOrigin);
        if (ret == TEEC_SUCCESS) {
            break;
        }
        LOG_ERROR("TEEC_OpenSession failed, ret = %" LOG_PUBLIC "#x, retry %" LOG_PUBLIC "d/%" LOG_PUBLIC "d",
            ret, i + 1, TEE_INIT_RETRY_TIMES);
        usleep(TEE_INIT_RETRY_INTERVAL_MS * 1000);
    }
    if (ret != TEEC_SUCCESS) {
        LOG_ERROR("TEEC_OpenSession failed after retry, ret = %" LOG_PUBLIC "#x, returnOrigin = %" LOG_PUBLIC "#x",
            ret, returnOrigin);
        TEEC_FinalizeContext(&context_);
        return RESULT_OPEN_TRUST_CHANNEL_FAIL;
    }
    opened_.store(true);
    LOG_DEBUG("Open TeeTrustChannel success");

    return RESULT_SUCCESS;
}

ResultCode TeeTrustChannel::Close()
{
    LOG_DEBUG("Close TeeTrustChannel");
    if (!opened_.load()) {
        return RESULT_OPEN_TRUST_CHANNEL_FAIL;
    }
    TEEC_CloseSession(&session_);
    TEEC_FinalizeContext(&context_);
    opened_.store(false);
    return RESULT_SUCCESS;
}

ResultCode TeeTrustChannel::SendRequest(uint32_t cmd, const std::vector<uint8_t> &data, std::vector<uint8_t> &reply)
{
    LOG_DEBUG("SendRequest cmd = %" LOG_PUBLIC "u, data size = %" LOG_PUBLIC "zu", cmd, data.size());

    std::lock_guard<std::mutex> lock(sendRequestMutex_);
    if (!opened_.load()) {
        if (auto ret = Open(); ret != RESULT_SUCCESS) {
            LOG_ERROR("lazy open trust channel failed");
            return ret;
        }
    }

    // Add a fixed header to prevent empty input data.
    uint32_t fixHeader = FIXED_HEADER;
    uint8_t *header = reinterpret_cast<uint8_t *>(&fixHeader);
    std::vector<uint8_t> inData(header, header + sizeof(fixHeader));
    inData.insert(inData.end(), data.begin(), data.end());

    TEEC_Operation operation = {};
    operation.started = OPERATION_START_FLAG;
    operation.paramTypes = TEEC_PARAM_TYPES(TEEC_MEMREF_TEMP_INPUT, TEEC_MEMREF_TEMP_OUTPUT,
        TEEC_NONE, TEEC_NONE);
    operation.params[0].tmpref.buffer = reinterpret_cast<void *>(inData.data());
    operation.params[0].tmpref.size = inData.size();

    std::vector<uint8_t> outData(TA_OUT_BUFFER_SIZE);
    operation.params[1].tmpref.buffer = reinterpret_cast<void *>(outData.data());
    operation.params[1].tmpref.size = outData.size();

    uint32_t returnOrigin = TEEC_SUCCESS;
    if (auto err = TEEC_InvokeCommand(&session_, cmd, &operation, &returnOrigin); err != TEEC_SUCCESS) {
        LOG_ERROR("TEEC_InvokeCommand failed, ret = %" LOG_PUBLIC "#x, returnOrigin = %" LOG_PUBLIC "#x", err,
            returnOrigin);
        return RESULT_TRUST_CHANNEL_SEND_REQUEST_FAIL;
    }

    if (operation.params[1].tmpref.size > TA_OUT_BUFFER_SIZE) {
        LOG_ERROR("TA output size exceeds buffer, size = %" LOG_PUBLIC "u", operation.params[1].tmpref.size);
        return RESULT_BAD_PARAM;
    }

    outData.resize(operation.params[1].tmpref.size);
    reply = std::move(outData);
    LOG_DEBUG("SendRequest success, reply size = %" LOG_PUBLIC "zu", reply.size());
    return RESULT_SUCCESS;
}

} // namespace OHOS::HDI::FingerprintAuth
