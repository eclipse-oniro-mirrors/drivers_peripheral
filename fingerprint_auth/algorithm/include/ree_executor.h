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

#ifndef REE_EXECUTOR_H
#define REE_EXECUTOR_H

#include <map>
#include <memory>
#include <vector>

#include "algo_ca_api.h"
#include "iexecutor.h"
#include "ifingerprint_algo_adapter.h"
#include "ifingerprint_sensor_adapter.h"

namespace OHOS::HDI::FingerprintAuth {

/*
 * F3 executor: capture image on REE, run algorithm on REE.
 *
 * Unlike F1 (ReeCaptureTeeAlgoExecutor) which forwards images to TEE via
 * ALGO_TA_CMD_PROCESS, this executor runs feature extraction and enrollment /
 * authentication / identification dispatch locally on REE using an
 * IFingerprintAlgoAdapter. Templates are stored in-memory (test scenario).
 * No ALGO_TA_CMD_PROCESS command is sent to TEE.
 */
class ReeExecutor final : public IExecutor {
public:
    explicit ReeExecutor(FrameworkCaCallback *callback);
    ~ReeExecutor() override;

    ReeExecutor(const ReeExecutor &) = delete;
    ReeExecutor &operator=(const ReeExecutor &) = delete;
    ReeExecutor(ReeExecutor &&) = delete;
    ReeExecutor &operator=(ReeExecutor &&) = delete;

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
    ResultCode DoEnroll(uint64_t scheduleId, const std::vector<uint8_t> &feature, std::vector<uint8_t> &out);
    ResultCode DoAuth(uint64_t scheduleId, const std::vector<uint8_t> &feature, std::vector<uint8_t> &out);
    ResultCode DoIdentify(uint64_t scheduleId, const std::vector<uint8_t> &feature);
    bool FindSimilarFeature(const std::vector<uint8_t> &feature, uint64_t &matchedTemplateId);

    std::unique_ptr<IFingerprintSensorAdapter> sensor_;
    std::unique_ptr<IFingerprintAlgoAdapter> algoAdapter_;
    FrameworkCaCallback *callback_;

    /* In-memory template store (test scenario: REE-side storage). */
    std::map<uint64_t, std::vector<uint8_t>> templateStore_;
    uint64_t nextTemplateId_ = 1;

    /* Enrollment session state. */
    struct EnrollSession {
        uint64_t scheduleId = 0;
        uint64_t templateId = 0;
        int32_t enrollProgress = 0;
        bool isFirstEnroll = true;
    } enrollSession_;

    /* Authentication failure tracking. */
    uint32_t authFailedAttempts_ = 0;
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // REE_EXECUTOR_H
