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

#ifndef MOCK_TEE_CLIENT_API_H
#define MOCK_TEE_CLIENT_API_H

#include <gmock/gmock.h>
#include "tee_client_api.h"

class MockTeeClientApi {
public:
    MOCK_METHOD(TEEC_Result, TEEC_InitializeContext, (const char *name, TEEC_Context *context));
    MOCK_METHOD(TEEC_Result, TEEC_OpenSession,
        (TEEC_Context *context, TEEC_Session *session, const TEEC_UUID *destination,
         uint32_t connectionMethod, const void *connectionData, TEEC_Operation *operation,
         uint32_t *returnOrigin));
    MOCK_METHOD(void, TEEC_CloseSession, (TEEC_Session *session));
    MOCK_METHOD(void, TEEC_FinalizeContext, (TEEC_Context *context));
    MOCK_METHOD(TEEC_Result, TEEC_InvokeCommand,
        (TEEC_Session *session, uint32_t commandID, TEEC_Operation *operation, uint32_t *returnOrigin));
};

extern MockTeeClientApi *g_mockTeeClientApi;

#endif // MOCK_TEE_CLIENT_API_H
