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

#ifndef MOCK_MODULE_PROXY_H
#define MOCK_MODULE_PROXY_H

#include <cstdint>
#include <map>
#include <vector>

#include "imodule_proxy.h"

namespace OHOS::HDI::FingerprintAuth {

/*
 * Mock IModuleProxy for build/test environments without a physical security
 * module. Simulates the F4 module behaviour entirely in REE memory:
 *  - ENROLL_CAPTURE: generates a deterministic mock feature and stores it.
 *  - AUTH_CAPTURE:   compares the mock feature against stored templates.
 *  - GET_CAPABILITIES: returns a capacitive sensor capability set.
 */
class MockModuleProxy final : public IModuleProxy {
public:
    MockModuleProxy() = default;
    ~MockModuleProxy() override = default;

    MockModuleProxy(const MockModuleProxy &) = delete;
    MockModuleProxy &operator=(const MockModuleProxy &) = delete;
    MockModuleProxy(MockModuleProxy &&) = delete;
    MockModuleProxy &operator=(MockModuleProxy &&) = delete;

    ResultCode Init() override;
    ResultCode SendCommand(const ModuleRequest &req, ModuleResponse &rsp) override;
    ResultCode GetCapabilities(SensorCapabilities &caps) override;

private:
    ResultCode DoEnrollBegin(ModuleResponse &rsp);
    ResultCode DoEnrollCapture(ModuleResponse &rsp);
    ResultCode DoEnrollFinish(ModuleResponse &rsp);
    ResultCode DoAuthBegin(ModuleResponse &rsp);
    ResultCode DoAuthCapture(ModuleResponse &rsp);
    ResultCode DoAuthFinish(ModuleResponse &rsp);
    ResultCode DoDeleteTemplate(const ModuleRequest &req, ModuleResponse &rsp);
    ResultCode DoGetTemplateList(ModuleResponse &rsp);
    ResultCode DoGetCapabilities(ModuleResponse &rsp);
    bool FindSimilarFeature(const std::vector<uint8_t> &feature, uint64_t &matchedTemplateId);
    std::vector<uint8_t> GenerateMockFeature();

    bool initialized_ = false;

    /* In-memory template store simulating module-internal SE storage. */
    std::map<uint64_t, std::vector<uint8_t>> templateStore_;
    uint64_t nextTemplateId_ = 1;

    /* PRNG state for deterministic mock feature generation. */
    uint32_t prngState_ = 0x5A5A5A5AU;

    /* Enrollment session state. */
    struct EnrollSession {
        uint64_t templateId = 0;
        int32_t enrollProgress = 0;
        bool active = false;
    } enrollSession_;

    /* Authentication failure tracking. */
    uint32_t authFailedAttempts_ = 0;
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // MOCK_MODULE_PROXY_H
