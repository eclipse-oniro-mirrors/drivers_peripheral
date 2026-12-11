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

#ifndef REE_CAPTURE_TEE_ALGO_EXECUTOR_H
#define REE_CAPTURE_TEE_ALGO_EXECUTOR_H

#include "iexecutor.h"
#include "ifingerprint_sensor_adapter.h"

namespace OHOS::HDI::FingerprintAuth {

/* F1 executor: capture image on REE, forward to TEE via ALGO_TA_CMD_PROCESS. */
class ReeCaptureTeeAlgoExecutor final : public IExecutor {
public:
    explicit ReeCaptureTeeAlgoExecutor(FrameworkCaCallback *callback);
    ~ReeCaptureTeeAlgoExecutor() override = default;

    ReeCaptureTeeAlgoExecutor(const ReeCaptureTeeAlgoExecutor &) = delete;
    ReeCaptureTeeAlgoExecutor &operator=(const ReeCaptureTeeAlgoExecutor &) = delete;
    ReeCaptureTeeAlgoExecutor(ReeCaptureTeeAlgoExecutor &&) = delete;
    ReeCaptureTeeAlgoExecutor &operator=(ReeCaptureTeeAlgoExecutor &&) = delete;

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
    std::unique_ptr<IFingerprintSensorAdapter> sensor_;
    FrameworkCaCallback *callback_;
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // REE_CAPTURE_TEE_ALGO_EXECUTOR_H
