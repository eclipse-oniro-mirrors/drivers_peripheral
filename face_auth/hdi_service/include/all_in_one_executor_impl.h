/*
 * Copyright (c) 2022 Huawei Device Co., Ltd.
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

#ifndef FACE_AUTH_ALL_IN_ONE_EXECUTOR_IMPL_H
#define FACE_AUTH_ALL_IN_ONE_EXECUTOR_IMPL_H

#include <vector>

#include "face_auth_hdi.h"

#ifdef FACE_AUTH_TEE_ENABLE
#include "iframework_ca.h"
#endif

namespace OHOS {
namespace HDI {
namespace FaceAuth {
class AllInOneExecutorImpl final : public IAllInOneExecutor {
public:
    AllInOneExecutorImpl();

    ~AllInOneExecutorImpl() override = default;

    int32_t GetExecutorInfo(ExecutorInfo &executorInfo) override;

    int32_t OnRegisterFinish(const std::vector<uint64_t> &templateIdList,
        const std::vector<uint8_t> &frameworkPublicKey, const std::vector<uint8_t> &extraInfo) override;

    int32_t Enroll(uint64_t scheduleId, const std::vector<uint8_t> &extraInfo,
        const sptr<IExecutorCallback> &callbackObj) override;

    int32_t Authenticate(uint64_t scheduleId, const std::vector<uint64_t> &templateIdList,
        const std::vector<uint8_t> &extraInfo, const sptr<IExecutorCallback> &callbackObj) override;

    int32_t Identify(uint64_t scheduleId, const std::vector<uint8_t> &extraInfo,
        const sptr<IExecutorCallback> &callbackObj) override;

    int32_t Delete(const std::vector<uint64_t> &templateIdList) override;

    int32_t Cancel(uint64_t scheduleId) override;

    int32_t SendCommand(
        int32_t commandId, const std::vector<uint8_t> &extraInfo, const sptr<IExecutorCallback> &callbackObj) override;

    int32_t GetProperty(const std::vector<uint64_t> &templateIdList, const std::vector<int32_t> &propertyTypes,
        Property &property) override;

    int32_t SetCachedTemplates(const std::vector<uint64_t> &templateIdList) override;

    int32_t RegisterSaCommandCallback(const sptr<ISaCommandCallback> &callbackObj) override;

    int32_t SendMessage(uint64_t scheduleId, int32_t srcRole, const std::vector<uint8_t> &msg) override;

private:
    ExecutorInfo executorInfo_;

#ifdef FACE_AUTH_TEE_ENABLE
    void CallError(const sptr<IExecutorCallback> &callbackObj, ResultCode errorCode);
    std::shared_ptr<IFrameworkCa> frameworkCa_ = IFrameworkCa::GetInstance();
#endif //FACE_AUTH_TEE_ENABLE
};
} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
#endif // FACE_AUTH_ALL_IN_ONE_EXECUTOR_IMPL_H
