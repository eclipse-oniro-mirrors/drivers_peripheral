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
#include "mock_tee_client_api.h"

MockTeeClientApi *g_mockTeeClientApi = nullptr;

extern "C" {
TEEC_Result TEEC_InitializeContext(const char *name, TEEC_Context *context)
{
    (void)name;
    (void)context;
    if (g_mockTeeClientApi != nullptr) {
        return g_mockTeeClientApi->TEEC_InitializeContext(name, context);
    }
    // No mock installed: fail loudly instead of silently succeeding.
    return TEEC_ERROR_GENERIC;
}

TEEC_Result TEEC_OpenSession(TEEC_Context *context, TEEC_Session *session, const TEEC_UUID *destination,
    uint32_t connectionMethod, const void *connectionData, TEEC_Operation *operation, uint32_t *returnOrigin)
{
    (void)context;
    (void)session;
    (void)destination;
    (void)connectionMethod;
    (void)connectionData;
    (void)operation;
    (void)returnOrigin;
    if (g_mockTeeClientApi != nullptr) {
        return g_mockTeeClientApi->TEEC_OpenSession(context, session, destination, connectionMethod,
            connectionData, operation, returnOrigin);
    }
    // No mock installed: fail loudly instead of silently succeeding.
    return TEEC_ERROR_GENERIC;
}

void TEEC_CloseSession(TEEC_Session *session)
{
    (void)session;
    if (g_mockTeeClientApi != nullptr) {
        g_mockTeeClientApi->TEEC_CloseSession(session);
    }
}

void TEEC_FinalizeContext(TEEC_Context *context)
{
    (void)context;
    if (g_mockTeeClientApi != nullptr) {
        g_mockTeeClientApi->TEEC_FinalizeContext(context);
    }
}

TEEC_Result TEEC_InvokeCommand(TEEC_Session *session, uint32_t commandID,
    TEEC_Operation *operation, uint32_t *returnOrigin)
{
    (void)session;
    (void)commandID;
    (void)operation;
    (void)returnOrigin;
    if (g_mockTeeClientApi != nullptr) {
        return g_mockTeeClientApi->TEEC_InvokeCommand(session, commandID, operation, returnOrigin);
    }
    // No mock installed: fail loudly instead of silently succeeding.
    return TEEC_ERROR_GENERIC;
}

} // extern "C"
