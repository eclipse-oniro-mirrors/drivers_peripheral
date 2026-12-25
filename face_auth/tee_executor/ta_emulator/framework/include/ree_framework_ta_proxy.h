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

#ifndef REE_FRAMEWORK_TA_PROXY_H
#define REE_FRAMEWORK_TA_PROXY_H

#include <vector>

#include "common_define.h"
#include "iframework_ta_proxy.h"
#include "framework_ta.h"

namespace OHOS::HDI::FaceAuth {

class ReeFrameworkTaProxy : public IFrameworkTaProxy {
public:
    ResultCode Init() override;
    ResultCode Destroy() override;
    ResultCode GetExecutorInfo(ExecutorInfo &executorInfo) override;
    ResultCode OnRegisterFinish(const std::vector<uint64_t> &templateIdList,
        const std::vector<uint8_t> &frameworkPublicKey, const std::vector<uint8_t> &extraInfo) override;
    ResultCode BeginEnroll(uint64_t scheduleId, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) override;
    ResultCode EndEnroll(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) override;
    ResultCode BeginAuth(uint64_t scheduleId, const std::vector<uint64_t>
        &templateIdList, const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;
    ResultCode EndAuth(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) override;
    ResultCode BeginIdentify(uint64_t scheduleId, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) override;
    ResultCode EndIdentify(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) override;
    ResultCode Delete(const std::vector<uint64_t> &templateIdList) override;
    ResultCode SetCachedTemplates(const std::vector<uint64_t> &cachedTemplateIdList) override;
    ResultCode SendCommand(uint32_t commandId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;

private:
    template<typename VectorType, typename CArrayType>
    void VectorToCArray(const VectorType &vec, CArrayType &array);

    FrameworkTa *frameworkTa_ = nullptr;
};
} // namespace OHOS::HDI::FaceAuth
#endif /* REE_FRAMEWORK_TA_PROXY_H */
