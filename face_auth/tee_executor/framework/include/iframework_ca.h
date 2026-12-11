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

#ifndef IFRAMEWORK_CA_H
#define IFRAMEWORK_CA_H

#include <vector>
#include "common_define.h"
#include "face_auth_hdi.h"
#include "buffer_producer_sequenceable.h"

namespace OHOS::HDI::FaceAuth {
using BufferProducerSequenceable = OHOS::HDI::Camera::V1_0::BufferProducerSequenceable;

class IFrameworkCa {
public:
    static std::shared_ptr<IFrameworkCa> GetInstance();

    IFrameworkCa() = default;
    virtual ~IFrameworkCa() = default;

    virtual ResultCode Init() = 0;
    virtual ResultCode Destroy() = 0;
    virtual ResultCode GetExecutorInfo(ExecutorInfo &executorInfo) = 0;
    virtual ResultCode OnRegisterFinish(const std::vector<uint64_t> &templateIdList,
        const std::vector<uint8_t> &frameworkPublicKey, const std::vector<uint8_t> &extraInfo) = 0;
    virtual ResultCode Enroll(uint64_t scheduleId, const std::vector<uint8_t> &extraInfo,
        const sptr<IExecutorCallback> &callbackObj) = 0;
    virtual ResultCode Authenticate(uint64_t scheduleId, const std::vector<uint64_t> &templateIdList,
        const std::vector<uint8_t> &extraInfo, const sptr<IExecutorCallback> &callbackObj) = 0;
    virtual ResultCode Identify(uint64_t scheduleId, const std::vector<uint8_t> &extraInfo,
        const sptr<IExecutorCallback> &callbackObj) = 0;
    virtual ResultCode Delete(const std::vector<uint64_t> &templateIdList) = 0;
    virtual ResultCode Cancel(uint64_t scheduleId) = 0;
    virtual ResultCode SendCommand(uint32_t commandId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out) = 0;
    virtual ResultCode SetBufferProducer(const sptr<BufferProducerSequenceable> &bufferProducer) = 0;
    virtual ResultCode SetCachedTemplates(const std::vector<uint64_t> &templateIdList) = 0;
    virtual ResultCode RegisterSaCommandCallback(const sptr<ISaCommandCallback> &callbackObj) = 0;
    virtual ResultCode GetProperty(const std::vector<uint64_t> &templateIdList,
        const std::vector<int32_t> &propertyTypes, Property &property) = 0;
    virtual ResultCode SendMessage(uint64_t scheduleId, int32_t srcRole, const std::vector<uint8_t>& msg) = 0;
};
} // namespace OHOS::HDI::FaceAuth
#endif /* IFRAMEWORK_CA_H */
