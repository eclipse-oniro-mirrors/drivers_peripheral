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
#include "client_application_node.h"

#include "client_application_type.h"
#include "data_parcel.h"
#include "iam_logger.h"
#include "tee_client_api.h"
#include "securec.h"
#include <chrono>
#include <thread>
#include <time.h>

#undef LOG_TAG
#define LOG_TAG "PIN_AUTH_IMPL_C"
#define OPERATION_START_FLAG 1

namespace OHOS {
namespace UserIam {
namespace PinAuth {
TEEC_Context g_ctx = {0};
TEEC_Session g_sess = {0};
static bool g_isInit = false;
TEEC_UUID g_uuid = { 0x737faea9, 0xa9ae, 0x4f5f, { 0x82, 0xbb, 0x2a, 0xdc, 0x3b, 0x7d, 0x35, 0xab} };
TEEC_UUID g_uuid_for_hats = { 0x737faea9, 0xa9ae, 0x4f5f, { 0x82, 0xbb, 0x2a, 0xdc, 0x3b, 0x7d, 0x35, 0xff} };

#define PIN_AUTH_TA_PATH    "/vendor/etc/passthrough/teeos/ta/737faea9-a9ae-4f5f-82bb-2adc3b7d35ab.sec"
#define PIN_AUTH_TA_PATH_FOR_HATS "/data/local/tmp/737faea9-a9ae-4f5f-82bb-2adc3b7d35ff.sec"

ResultCode TeeInit()
{
    if (g_isInit) {
        return RESULT_SUCCESS;
    }
    IAM_LOGI("TeeInit start");
    constexpr int32_t MAX_TEE_INIT_RETRY_TIMES = 20;
    constexpr int32_t TEE_INIT_RETRY_INTERVAL_MS = 300;
    TEEC_Result res = TEEC_SUCCESS;
    for (int32_t retry = 0; retry < MAX_TEE_INIT_RETRY_TIMES; retry++) {
        res = TEEC_InitializeContext(NULL, &g_ctx);
        if (res == TEEC_SUCCESS) {
            break;
        }
        IAM_LOGE("TEEC_InitializeContext failed with code 0x%{public}x, retry %{public}d", res, retry + 1);
        std::this_thread::sleep_for(std::chrono::milliseconds(TEE_INIT_RETRY_INTERVAL_MS));
    }
    if (res != TEEC_SUCCESS) {
        return RESULT_ERR_TEE_INIT_FAILED;
    }
    TEEC_Operation op = {0};
    op.started = OPERATION_START_FLAG;
    op.paramTypes = TEEC_PARAM_TYPES(TEEC_NONE, TEEC_NONE, TEEC_NONE, TEEC_NONE);
    g_ctx.ta_path = (uint8_t *)PIN_AUTH_TA_PATH;

    uint32_t errOrigin = 0;
    res = TEEC_OpenSession(&g_ctx, &g_sess, &g_uuid, TEEC_LOGIN_IDENTIFY, NULL, &op, &errOrigin);
    if (res != TEEC_SUCCESS) {
        IAM_LOGE("TEEC_Opensession failed with code 0x%{public}x origin 0x%{public}x", res, errOrigin);
        TEEC_FinalizeContext(&g_ctx);
        return RESULT_ERR_TEE_SESSION_FAILED;
    }
    g_isInit = true;
    IAM_LOGI("TeeInit end");
    return RESULT_SUCCESS;
}

ResultCode TeeInitForHats()
{
    if (g_isInit) {
        return RESULT_SUCCESS;
    }
    IAM_LOGI("TeeInitForHats start");
    TEEC_Result res = TEEC_InitializeContext(NULL, &g_ctx);
    if (res != TEEC_SUCCESS) {
        IAM_LOGE("TEEC_InitializeContext failed with code 0x%{public}x", res);
        return RESULT_ERR_TEE_INIT_FAILED;
    }
    TEEC_Operation op = {0};
    op.started = OPERATION_START_FLAG;
    op.paramTypes = TEEC_PARAM_TYPES(TEEC_NONE, TEEC_NONE, TEEC_NONE, TEEC_NONE);
    g_ctx.ta_path = (uint8_t *)PIN_AUTH_TA_PATH_FOR_HATS;
    uint32_t errOrigin = 0;
    res = TEEC_OpenSession(&g_ctx, &g_sess, &g_uuid_for_hats, TEEC_LOGIN_IDENTIFY, NULL, &op, &errOrigin);
    if (res != TEEC_SUCCESS) {
        IAM_LOGE("TEEC_Opensession failed with code 0x%{public}x origin 0x%{public}x", res, errOrigin);
        TEEC_FinalizeContext(&g_ctx);
        return RESULT_ERR_TEE_SESSION_FAILED;
    }
    g_isInit = true;
    IAM_LOGI("TeeInitForHats end");
    return RESULT_SUCCESS;
}

ResultCode TeeClose()
{
    if (!g_isInit) {
        IAM_LOGI("TeeClose skip, TEE not initialized");
        return RESULT_SUCCESS;
    }
    IAM_LOGI("start");
    TEEC_CloseSession(&g_sess);
    (void)memset_s(&g_sess, sizeof(g_sess), 0, sizeof(g_sess));
    TEEC_FinalizeContext(&g_ctx);
    (void)memset_s(&g_ctx, sizeof(g_ctx), 0, sizeof(g_ctx));
    g_isInit = false;
    IAM_LOGI("TeeClose end");
    return RESULT_SUCCESS;
}

ResultCode ClientApplicationNodeWriteAndRead(uint32_t cmd, uint8_t *inbuffer, uint32_t len,
    uint8_t *outbuffer, uint32_t *outlen)
{
    if (outbuffer == nullptr || outlen == nullptr) {
        IAM_LOGE("invalid outbuffer or outlen");
        return RESULT_BAD_PARAM;
    }
    IAM_LOGI("start");
    uint32_t writtenDataLen = 0;
    int32_t ret = RESULT_SUCCESS;
    uint8_t recv[MAX_IN_PACKAGE] = {0};
    int32_t recvSize = sizeof(recv);
    TEEC_Operation op = {0};
    op.started = OPERATION_START_FLAG;
    op.paramTypes = TEEC_PARAM_TYPES(TEEC_MEMREF_TEMP_INPUT, TEEC_MEMREF_TEMP_OUTPUT, TEEC_NONE, TEEC_NONE);
    op.params[0].tmpref.buffer = inbuffer;
    op.params[0].tmpref.size   = len;
    op.params[1].tmpref.buffer = recv;
    op.params[1].tmpref.size   = recvSize;
    struct timespec ts = {0};
    uint64_t caTimeMs = 0;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        caTimeMs = static_cast<uint64_t>(ts.tv_sec) * 1000 + static_cast<uint64_t>(ts.tv_nsec) / 1000000;
    }
    if (len >= MAX_IN_PACKAGE) {
        (void)memcpy_s(inbuffer + MAX_IN_PACKAGE - sizeof(caTimeMs), sizeof(caTimeMs),
            &caTimeMs, sizeof(caTimeMs));
    }
    if (!g_isInit) {
        ResultCode teeRet = TeeInit();
        if (teeRet != RESULT_SUCCESS) {
            IAM_LOGE("TeeInit before invoke failed, result=%{public}d", teeRet);
            return teeRet;
        }
    }
    IAM_LOGI("ClientApplicationNodeWrite TEEC_InvokeCommand is begin, %{public}d", cmd);
    uint32_t errOrigin;
    ret = TEEC_InvokeCommand(&g_sess, cmd, &op, &errOrigin);
    if (ret != TEEC_SUCCESS) {
        IAM_LOGE("TEEC_InvokeCommand failed with code 0x%{public}x origin 0x%{public}x", ret, errOrigin);
        return RESULT_GENERAL_ERROR;
    }
    writtenDataLen += ret < 0 ? 0 : ret;
    *outlen = op.params[1].tmpref.size;
    // The TEE-reported length is untrusted; clamp it to the local recv buffer capacity so it
    // can never drive an out-of-bounds read/write through memcpy_s.
    if (*outlen > (uint32_t)recvSize) {
        IAM_LOGE("tee reported size %{public}u exceeds recv buffer %{public}d, clamped", *outlen, recvSize);
        *outlen = (uint32_t)recvSize;
    }
    IAM_LOGI("op.params[1].tmpref.size = %{public}u", *outlen);
    if (*outlen > 0 &&
        memcpy_s(outbuffer, DATA_PARCEL_MAX_BUF_SIZE, op.params[1].tmpref.buffer, *outlen) != EOK) {
        IAM_LOGE("memcpy_s failed");
        return RESULT_GENERAL_ERROR;
    }
    IAM_LOGI("get buffer and quit");
    return RESULT_SUCCESS;
}

} // PinAuth
} // UserIam
} // OHOS
