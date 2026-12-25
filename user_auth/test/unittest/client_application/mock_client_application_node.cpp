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
#include "mock_client_application_node.h"

namespace OHOS {
namespace HDI {
namespace UserAuth {

MockClientApplicationNode *g_mockClientAppNode = nullptr;

ResultCode ClientApplicationNodeWriteAndRead(uint16_t cmd, uint8_t *inbuffer, uint32_t len,
    uint8_t *outbuffer, uint32_t *outlen)
{
    (void)cmd;
    (void)inbuffer;
    (void)len;
    if (g_mockClientAppNode != nullptr) {
        return g_mockClientAppNode->WriteAndRead(cmd, inbuffer, len, outbuffer, outlen);
    }
    // No mock installed: fail loudly instead of silently succeeding.
    return RESULT_GENERAL_ERROR;
}

ResultCode TeeInit()
{
    // Mock: no-op for unit tests
    return RESULT_SUCCESS;
}

} // namespace UserAuth
} // namespace HDI
} // namespace OHOS
