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

#include <chrono>
#include <thread>
#include <mutex>
#include <unistd.h>
#include "client_application_type.h"
#include "data_parcel.h"
#include "iam_logger.h"
#include "securec.h"
#include "tee_client_api.h"

#define LOG_TAG "USER_AUTH_HDI"
#define LOG_LABEL OHOS::UserIam::Common::LABEL_USER_AUTH_HDI
#define OPERATION_START_FLAG 1
namespace OHOS {
namespace HDI {
namespace UserAuth {

static TEEC_Context g_ctx = {0};
static TEEC_Session g_sess = {0};
static const TEEC_UUID g_uuid = { 0x6cce826a, 0x9343, 0x4991, { 0x85, 0x4b, 0x40, 0xfc, 0x7d, 0x03, 0x5f, 0x56} };
static TEEC_UUID g_uuidForHats = { 0x6cce826a, 0x9343, 0x4991, { 0x85, 0x4b, 0x40, 0xfc, 0x7d, 0x03, 0x5f, 0xff} };

#define USER_AUTH_TA_PATH    "/vendor/etc/passthrough/teeos/ta/6cce826a-9343-4991-854b-40fc7d035f56.sec"
#define USER_AUTH_TA_PATH_FOR_HATS "/data/local/tmp/6cce826a-9343-4991-854b-40fc7d035fff.sec"
static bool g_isInit = false;
/* Serializes access to the shared TEE context/session; TEE Client API requires
 * that only one thread invokes commands on a session at a time.
 */
static std::mutex g_teeMutex;

ResultCode TeeInit()
{
    std::lock_guard<std::mutex> lock(g_teeMutex);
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
    g_ctx.ta_path = const_cast<uint8_t *>(reinterpret_cast<const uint8_t *>(USER_AUTH_TA_PATH));
    uint32_t errOrigin = 0;
    res = TEEC_OpenSession(&g_ctx, &g_sess, &g_uuid, TEEC_LOGIN_IDENTIFY, NULL, &op, &errOrigin);
    if (res != TEEC_SUCCESS) {
        IAM_LOGE("TEEC_Opensession failed with code 0x%{public}x origin 0x%{public}x", res, errOrigin);
        // g_isInit stays false so a later TeeInit() can retry.
        TEEC_FinalizeContext(&g_ctx);
        return RESULT_ERR_TEE_SESSION_FAILED;
    }
    g_isInit = true;
    IAM_LOGI("TeeInit end");
    return RESULT_SUCCESS;
}

ResultCode TeeInitForHats()
{
    std::lock_guard<std::mutex> lock(g_teeMutex);
    if (g_isInit) {
        return RESULT_SUCCESS;
    }
    IAM_LOGI("TeeInitForHats start");
    TEEC_Result res = TEEC_InitializeContext(NULL, &g_ctx);
    if (res != TEEC_SUCCESS) {
        IAM_LOGE("TEEC_InitializeContext failed with code 0x%{public}x. Retrying...", res);
        return RESULT_ERR_TEE_INIT_FAILED;
    }
    TEEC_Operation op = {0};
    op.started = OPERATION_START_FLAG;
    op.paramTypes = TEEC_PARAM_TYPES(TEEC_NONE, TEEC_NONE, TEEC_NONE, TEEC_NONE);
    g_ctx.ta_path = const_cast<uint8_t *>(reinterpret_cast<const uint8_t *>(USER_AUTH_TA_PATH_FOR_HATS));
    uint32_t errOrigin = 0;
    res = TEEC_OpenSession(&g_ctx, &g_sess, &g_uuidForHats, TEEC_LOGIN_IDENTIFY, NULL, &op, &errOrigin);
    if (res != TEEC_SUCCESS) {
        IAM_LOGE("TEEC_Opensession failed with code 0x%{public}x origin 0x%{public}x", res, errOrigin);
        // g_isInit stays false so a later TeeInitForHats() can retry.
        TEEC_FinalizeContext(&g_ctx);
        return RESULT_ERR_TEE_SESSION_FAILED;
    }
    g_isInit = true;
    IAM_LOGI("TeeInitForHats end");
    return RESULT_SUCCESS;
}

void TeeClose()
{
    std::lock_guard<std::mutex> lock(g_teeMutex);
    if (!g_isInit) {
        IAM_LOGI("TeeClose skip, TEE not initialized");
        return;
    }
    IAM_LOGI("start");
    TEEC_CloseSession(&g_sess);
    (void)memset_s(&g_sess, sizeof(g_sess), 0, sizeof(g_sess));
    TEEC_FinalizeContext(&g_ctx);
    (void)memset_s(&g_ctx, sizeof(g_ctx), 0, sizeof(g_ctx));
    g_isInit = false;
}

ResultCode ClientApplicationNodeWriteAndRead(uint16_t cmd, uint8_t *inbuffer, uint32_t len,
    uint8_t *outbuffer, uint32_t *outlen)
{
    if (inbuffer == nullptr || outbuffer == nullptr || outlen == nullptr) {
        IAM_LOGE("invalid inbuffer/outbuffer/outlen");
        return RESULT_BAD_PARAM;
    }
    std::lock_guard<std::mutex> lock(g_teeMutex);
    IAM_LOGI("ClientApplicationNodeWriteAndRead start, len = %{public}d", len);
    uint8_t recv[MAX_IN_PACKAGE] = {0};
    int32_t recvSize = sizeof(recv);
    TEEC_Operation op = {0};
    op.started = OPERATION_START_FLAG;
    op.paramTypes = TEEC_PARAM_TYPES(TEEC_MEMREF_TEMP_INPUT, TEEC_MEMREF_TEMP_OUTPUT, TEEC_NONE, TEEC_NONE);
    op.params[0].tmpref.buffer = inbuffer;
    op.params[0].tmpref.size   = len;
    op.params[1].tmpref.buffer = recv;
    op.params[1].tmpref.size   = recvSize;
    IAM_LOGI(" ClientApplicationNodeWrite TEEC_InvokeCommand is begin,%{public}x", cmd);
    uint32_t errOrigin = 0;
    TEEC_Result ret = TEEC_InvokeCommand(&g_sess, cmd, &op, &errOrigin);
    if (ret != TEEC_SUCCESS) {
        IAM_LOGE(" TEEC_InvokeCommand failed with code 0x%{public}x origin 0x%{public}x", ret, errOrigin);
        return RESULT_GENERAL_ERROR;
    }
    IAM_LOGI(" TA incremented value to succeed");
    *outlen = op.params[1].tmpref.size;
    // The TEE-reported length is untrusted; clamp it to the local recv buffer capacity so it
    // can never drive an out-of-bounds read/write through memcpy_s.
    if (*outlen > static_cast<uint32_t>(recvSize)) {
        IAM_LOGE(" tee reported size %{public}u exceeds recv buffer %{public}d, clamped", *outlen, recvSize);
        *outlen = static_cast<uint32_t>(recvSize);
    }
    if (*outlen > 0 &&
        memcpy_s(outbuffer, DATA_PARCEL_MAX_BUF_SIZE, op.params[1].tmpref.buffer, *outlen) != EOK) {
        IAM_LOGE(" memcpy_s failed");
        return RESULT_GENERAL_ERROR;
    }
    IAM_LOGI(" get buffer and quit");
    return RESULT_SUCCESS;
}
} // UserAuth
} // HDI
} // OHOS
