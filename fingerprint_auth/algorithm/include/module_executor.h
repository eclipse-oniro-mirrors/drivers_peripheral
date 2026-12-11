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

#ifndef MODULE_EXECUTOR_H
#define MODULE_EXECUTOR_H

#include <memory>

#include "algo_ca_api.h"
#include "iexecutor.h"
#include "imodule_proxy.h"

namespace OHOS::HDI::FingerprintAuth {

/*
 * F4 executor: independent security module (Windows Hello style).
 *
 * The module integrates MCU/SE and performs image capture, feature extraction,
 * comparison, and template storage internally. This executor does NOT send
 * ALGO_TA_CMD_PROCESS to TEE for algorithm work - it issues ModuleCommandId
 * commands to the module via IModuleProxy and relays results to the state
 * machine.
 *
 * Process maps ScheduleStatus to the module command sequence:
 *  ENROLLING     -> ENROLL_BEGIN / ENROLL_CAPTURE / ENROLL_FINISH
 *  AUTHENTICATING-> AUTH_BEGIN   / AUTH_CAPTURE   / AUTH_FINISH
 *  IDENTIFYING   -> AUTH_BEGIN   / AUTH_CAPTURE   / AUTH_FINISH
 *
 */
class ModuleExecutor final : public IExecutor {
public:
    explicit ModuleExecutor(FrameworkCaCallback *callback);
    ~ModuleExecutor() override = default;

    ModuleExecutor(const ModuleExecutor &) = delete;
    ModuleExecutor &operator=(const ModuleExecutor &) = delete;
    ModuleExecutor(ModuleExecutor &&) = delete;
    ModuleExecutor &operator=(ModuleExecutor &&) = delete;

    ResultCode Init() override;
    void Release() override;
    ResultCode TestConnect() override;
    ResultCode DetectFinger(bool &detected) override;
    ResultCode DetectDirty(bool &dirty) override;
    ResultCode Process(const ProcessRequest &req, ProcessResult &rsp) override;
    ResultCode SetIllumination(bool on) override;

    std::vector<IFingerprintSensorAdapter::ImageFormat> GetModuleInfo() override;
    SensorCapabilities GetCapabilities() override;
    std::string GetVendorName() override;
    std::string GetModelName() override;

private:
    ResultCode DoEnroll(const ProcessRequest &req, ProcessResult &rsp);
    ResultCode DoAuth(const ProcessRequest &req, ProcessResult &rsp);
    ResultCode SendModuleCommand(uint32_t commandId, ModuleResponse &moduleRsp);
    void MapModuleResponse(const ProcessRequest &req, const ModuleResponse &moduleRsp, ProcessResult &rsp);
    bool IsNewSchedule(uint64_t scheduleId);

    std::unique_ptr<IModuleProxy> moduleProxy_;
    FrameworkCaCallback *callback_;

    /* Session tracking for begin/capture/finish lifecycle. */
    uint64_t currentScheduleId_ = 0;
    ScheduleStatus currentMode_ = IDLE;
    bool sessionBegun_ = false;
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // MODULE_EXECUTOR_H
