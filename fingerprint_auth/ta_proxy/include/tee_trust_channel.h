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

#include <atomic>
#include <mutex>

#include "tee_client_api.h"
#include "itrust_channel.h"

namespace OHOS::HDI::FingerprintAuth {

class TeeTrustChannel final : public ITrustChannel {
public:
    TeeTrustChannel() = default;
    ~TeeTrustChannel() override = default;

    TeeTrustChannel(const TeeTrustChannel &) = delete;
    TeeTrustChannel &operator=(const TeeTrustChannel &) = delete;
    TeeTrustChannel(TeeTrustChannel &&) = delete;
    TeeTrustChannel &operator=(TeeTrustChannel &&) = delete;

    ResultCode Open() override;
    ResultCode Close() override;
    ResultCode SendRequest(uint32_t cmd, const std::vector<uint8_t> &data, std::vector<uint8_t> &reply) override;

private:
    TEEC_Context context_ = {};
    TEEC_Session session_ = {};
    TEEC_UUID uuid_ = {0xf8cf10f1, 0x98db, 0x4fd2, {0x88, 0x72, 0xe0, 0x86, 0x6b, 0xcb, 0x51, 0x99}};
    std::atomic<bool> opened_ = false;
    // Mutex for thread-safe access; TEEC session is not thread-safe.
    std::mutex sendRequestMutex_;
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // TEE_TRUST_CHANNEL_H
