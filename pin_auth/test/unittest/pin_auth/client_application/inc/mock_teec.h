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

#ifndef MOCK_TEEC_H
#define MOCK_TEEC_H

#include <cstdint>
#include "tee_client_api.h"

namespace OHOS {
namespace UserIam {
namespace PinAuth {

// Global controls for mock TEEC behavior
extern TEEC_Result g_teecInitContextResult;
extern TEEC_Result g_teecOpenSessionResult;
extern TEEC_Result g_teecInvokeCommandResult;
extern uint32_t g_teecInvokeCommandOutSize;
extern uint8_t *g_teecInvokeCommandOutBuffer;

// Capture the operation passed to TEEC_InvokeCommand for verification
extern bool g_teecCaptureOp;
extern TEEC_Operation g_teecCapturedOp;

void ResetMockTeec();

} // namespace PinAuth
} // namespace UserIam
} // namespace OHOS

#endif // MOCK_TEEC_H
