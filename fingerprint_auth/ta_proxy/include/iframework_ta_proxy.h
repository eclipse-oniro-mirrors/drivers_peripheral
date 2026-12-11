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

#ifndef IFRAMEWORK_TA_PROXY_H
#define IFRAMEWORK_TA_PROXY_H

#include <vector>
#include <memory>

#include "common_define.h"

namespace OHOS::HDI::FingerprintAuth {

class IFrameworkTaProxy {
public:
    struct ExecutorInfo {
        Esl esl;
        Acl maxTemplateAcl;
        std::vector<uint8_t> publicKey;
    };

    static std::unique_ptr<IFrameworkTaProxy> Create();

    virtual ~IFrameworkTaProxy() = default;
    virtual ResultCode Init() = 0;
    virtual ResultCode Destroy() = 0;
    virtual ResultCode GetExecutorInfo(ExecutorInfo &executorInfo) = 0;
    virtual ResultCode OnRegisterFinish(const std::vector<uint64_t> &templateIdList,
        const std::vector<uint8_t> &frameworkPublicKey, const std::vector<uint8_t> &extraInfo) = 0;
    virtual ResultCode BeginEnroll(uint64_t scheduleId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out) = 0;
    virtual ResultCode EndEnroll(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) = 0;
    virtual ResultCode BeginAuth(uint64_t scheduleId, const std::vector<uint64_t> &templateIdList,
        const std::vector<uint8_t> &in, std::vector<uint8_t> &out) = 0;
    virtual ResultCode EndAuth(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) = 0;
    virtual ResultCode BeginIdentify(uint64_t scheduleId, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) = 0;
    virtual ResultCode EndIdentify(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) = 0;
    virtual ResultCode Delete(const std::vector<uint64_t> &templateIdList) = 0;
    virtual ResultCode SetCachedTemplates(const std::vector<uint64_t> &cachedTemplateIdList) = 0;
    virtual ResultCode SendCommand(uint32_t commandId, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) = 0;
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // IFRAMEWORK_TA_PROXY_H
