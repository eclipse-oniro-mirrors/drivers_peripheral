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

#include "mock_teec.h"
#include <cstring>
#include "securec.h"

namespace OHOS {
namespace UserIam {
namespace PinAuth {

TEEC_Result g_teecInitContextResult = TEEC_SUCCESS;
TEEC_Result g_teecOpenSessionResult = TEEC_SUCCESS;
TEEC_Result g_teecInvokeCommandResult = TEEC_SUCCESS;
uint32_t g_teecInvokeCommandOutSize = 0;
uint8_t *g_teecInvokeCommandOutBuffer = nullptr;
bool g_teecCaptureOp = false;
TEEC_Operation g_teecCapturedOp = {0};

void ResetMockTeec()
{
    g_teecInitContextResult = TEEC_SUCCESS;
    g_teecOpenSessionResult = TEEC_SUCCESS;
    g_teecInvokeCommandResult = TEEC_SUCCESS;
    g_teecInvokeCommandOutSize = 0;
    g_teecInvokeCommandOutBuffer = nullptr;
    g_teecCaptureOp = false;
    (void)memset_s(&g_teecCapturedOp, sizeof(g_teecCapturedOp), 0, sizeof(g_teecCapturedOp));
}

} // namespace PinAuth
} // namespace UserIam
} // namespace OHOS

using namespace OHOS::UserIam::PinAuth;

extern "C" {
TEEC_Result TEEC_InitializeContext(const char *name, TEEC_Context *context)
{
    (void)name;
    if (context != nullptr) {
        (void)memset_s(context, sizeof(TEEC_Context), 0, sizeof(TEEC_Context));
    }
    return g_teecInitContextResult;
}

void TEEC_FinalizeContext(TEEC_Context *context)
{
    (void)context;
}

TEEC_Result TEEC_OpenSession(TEEC_Context *context, TEEC_Session *session,
    const TEEC_UUID *destination, uint32_t connectionMethod,
    const void *connectionData, TEEC_Operation *operation, uint32_t *returnOrigin)
{
    (void)context;
    (void)destination;
    (void)connectionMethod;
    (void)connectionData;
    (void)operation;
    (void)returnOrigin;
    if (session != nullptr) {
        (void)memset_s(session, sizeof(TEEC_Session), 0, sizeof(TEEC_Session));
    }
    return g_teecOpenSessionResult;
}

void TEEC_CloseSession(TEEC_Session *session)
{
    (void)session;
}

TEEC_Result TEEC_InvokeCommand(TEEC_Session *session, uint32_t commandID,
    TEEC_Operation *operation, uint32_t *returnOrigin)
{
    (void)session;
    (void)commandID;
    (void)returnOrigin;

    if (g_teecCaptureOp && operation != nullptr) {
        g_teecCapturedOp = *operation;
    }

    if (operation != nullptr) {
        if (g_teecInvokeCommandOutBuffer != nullptr) {
            operation->params[1].tmpref.buffer = g_teecInvokeCommandOutBuffer;
        }
        operation->params[1].tmpref.size = g_teecInvokeCommandOutSize;
    }

    return g_teecInvokeCommandResult;
}

} // extern "C"
