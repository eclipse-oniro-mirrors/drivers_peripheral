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

#ifndef TEE_CAPTURE_MODULE_ALGO_EXECUTOR_H
#define TEE_CAPTURE_MODULE_ALGO_EXECUTOR_H

#include "iexecutor.h"

namespace OHOS::HDI::FingerprintAuth {

/*
 * F5 executor: TEE captures the image and forwards it to the module algorithm backend.
 *
 * REE does not touch pixel data. It only sends a PROCESS trigger
 * (scheduleId + mode) to AlgTA. AlgTA captures the image through
 * ITeeSensorAdapter and forwards the encrypted mock payload to ModuleBackend.
 */
class TeeCaptureModuleAlgoExecutor final : public IExecutor {
public:
    explicit TeeCaptureModuleAlgoExecutor(FrameworkCaCallback *callback);
    ~TeeCaptureModuleAlgoExecutor() override = default;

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
    FrameworkCaCallback *callback_;
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // TEE_CAPTURE_MODULE_ALGO_EXECUTOR_H
