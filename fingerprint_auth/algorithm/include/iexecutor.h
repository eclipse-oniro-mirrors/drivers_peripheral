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

#ifndef IEXECUTOR_H
#define IEXECUTOR_H

#include <memory>
#include <string>
#include <vector>

#include "algo_ca_api.h"
#include "common_define.h"
#include "ifingerprint_sensor_adapter.h"

namespace OHOS::HDI::FingerprintAuth {

struct ProcessRequest {
    uint64_t scheduleId = 0;
    ScheduleStatus mode = IDLE;
    std::vector<uint8_t> extra;
};

struct ProcessResult {
    ResultCode result = RESULT_SUCCESS;
    std::vector<uint8_t> out;
};

/*
 * Execution backend abstracting capture + algorithm dispatch.
 * AlgCA delegates all site-specific work to an IExecutor implementation so the
 * state machine stays site-agnostic (F1~F4 share one flow).
 */
class IExecutor {
public:
    static std::unique_ptr<IExecutor> Create(FrameworkCaCallback *callback);
    virtual ~IExecutor() = default;

    virtual ResultCode Init() = 0;
    virtual void Release() = 0;
    virtual ResultCode TestConnect() = 0;
    virtual ResultCode DetectFinger(bool &detected) = 0;
    virtual ResultCode DetectDirty(bool &dirty) = 0;
    virtual ResultCode Process(const ProcessRequest &req, ProcessResult &rsp) = 0;
    virtual ResultCode SetIllumination(bool on) = 0;

    virtual std::vector<IFingerprintSensorAdapter::ImageFormat> GetModuleInfo() = 0;
    virtual SensorCapabilities GetCapabilities() = 0;
    virtual std::string GetVendorName() = 0;
    virtual std::string GetModelName() = 0;
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // IEXECUTOR_H
