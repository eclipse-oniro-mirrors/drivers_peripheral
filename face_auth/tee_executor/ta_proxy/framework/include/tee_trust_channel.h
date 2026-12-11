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

#ifndef TEE_TRUST_CHANNEL_H
#define TEE_TRUST_CHANNEL_H

#include <mutex>
#include "tee_client_api.h"
#include "itrust_channel.h"

namespace OHOS::HDI::FaceAuth {
class TeeTrustChannel : public ITrustChannel {
public:
    TeeTrustChannel() = default;
    ~TeeTrustChannel() override
    {
        (void)Close();
    }

    ResultCode Open() override;
    ResultCode Close() override;
    ResultCode SendRequest(uint32_t cmd, const std::vector<uint8_t>& data, std::vector<uint8_t>& reply) override;

private:
    TEEC_Context context_;
    TEEC_Session session_;
    bool opened_ = false;
    TEEC_UUID uuid_ = {0xa7444cef, 0x3030, 0x4c94, {0x82, 0x83, 0x37, 0x31, 0xae, 0x3c, 0xb9, 0x9d}};
    // tee session 不是线程安全的，需要避免多个线程同时调用同一个session
    std::mutex sendRequestMutex_;
};
} // namespace OHOS::HDI::FaceAuth
#endif /* TEE_TRUST_CHANNEL_H */
