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

#include "tee_client_type.h"

/* Each TEEC parameter type occupies one 4-bit nibble in the encoded types word. */
#define TEEC_PARAM_TYPE_BITS 4
#define TYPE_OFFSET_THREE 3
#define TYPE_OFFSET_TWO 2

static inline uint32_t TEEC_PARAM_TYPES(uint32_t param0Type, uint32_t param1Type, uint32_t param2Type,
    uint32_t param3Type)
{
    return (param3Type << (TEEC_PARAM_TYPE_BITS * TYPE_OFFSET_THREE)) |
	   (param2Type << (TEEC_PARAM_TYPE_BITS * TYPE_OFFSET_TWO)) |
           (param1Type << TEEC_PARAM_TYPE_BITS) | param0Type;
}

#define TEEC_NONE 0x0
#define TEEC_MEMREF_TEMP_INPUT 0x05
#define TEEC_MEMREF_TEMP_OUTPUT 0x06
#define TEEC_LOGIN_IDENTIFY 0x7

#ifdef __cplusplus
extern "C" {
#endif

TEEC_Result TEEC_InitializeContext(const char *name, TEEC_Context *context);
void TEEC_FinalizeContext(TEEC_Context *context);
// NOLINTNEXTLINE -- standard GP TEEC API signature, parameter count fixed by the GlobalPlatform spec
TEEC_Result TEEC_OpenSession(TEEC_Context *context, TEEC_Session *session, const TEEC_UUID *destination,
    uint32_t connectionMethod, const void *connectionData, TEEC_Operation *operation, uint32_t *returnOrigin);
void TEEC_CloseSession(TEEC_Session *session);
TEEC_Result TEEC_InvokeCommand(TEEC_Session *session, uint32_t commandID,
    TEEC_Operation *operation, uint32_t *returnOrigin);

#ifdef __cplusplus
}
#endif

#endif /* MOCK_TEE_CLIENT_API_H */
