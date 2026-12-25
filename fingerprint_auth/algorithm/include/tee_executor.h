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

#ifndef TEE_EXECUTOR_H
#define TEE_EXECUTOR_H

#include "iexecutor.h"

namespace OHOS::HDI::FingerprintAuth {

/*
 * F2 executor: REE does not capture images; sends PROCESS trigger to TEE.
 *
 * The sensor is directly connected to TrustZone. REE sends a lightweight
 * trigger payload (scheduleId + mode only, no image data) via
 * ALGO_TA_CMD_PROCESS. TEE's TeeAlgoBackend captures the image via
 * ITeeSensorAdapter and runs the algorithm - pixel data never leaves TEE.
 *
 * Sensor-related methods (TestConnect, DetectFinger, GetCapabilities) return
 * simplified responses: finger detection happens in TEE during capture.
 */
class TeeExecutor final : public IExecutor {
public:
    explicit TeeExecutor(FrameworkCaCallback *callback);
    ~TeeExecutor() override = default;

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

#endif // TEE_EXECUTOR_H
