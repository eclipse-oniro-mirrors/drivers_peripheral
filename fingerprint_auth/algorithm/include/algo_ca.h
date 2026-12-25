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

#ifndef ALGO_CA_H
#define ALGO_CA_H

#include <memory>
#include <atomic>
#include <mutex>

#include "common_define.h"
#include "algo_ca_api.h"
#include "iexecutor.h"
#include "state_machine.h"

namespace OHOS::HDI::FingerprintAuth {

class AlgoCa final : public AlgoCaApi {
public:
    AlgoCa();
    ~AlgoCa() override = default;

    AlgoCa(const AlgoCa &) = delete;
    AlgoCa &operator=(const AlgoCa &) = delete;
    AlgoCa(AlgoCa &&) = delete;
    AlgoCa &operator=(AlgoCa &&) = delete;

    ResultCode Init(FrameworkCaCallback *callback, InitParam &outParam, const std::vector<uint8_t> &in,
                    std::vector<uint8_t> &out) override;
    ResultCode Destroy(const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;

    ResultCode BeginEnroll(uint64_t scheduleId, EnrollParam &param, const std::vector<uint8_t> &in,
                           std::vector<uint8_t> &out) override;
    ResultCode EndEnroll(uint64_t scheduleId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;

    ResultCode BeginAuth(uint64_t scheduleId, AuthParam &param, const std::vector<uint8_t> &in,
                         std::vector<uint8_t> &out) override;
    ResultCode EndAuth(uint64_t scheduleId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;

    ResultCode BeginIdentify(uint64_t scheduleId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;
    ResultCode EndIdentify(uint64_t scheduleId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;

    ResultCode BeginUpgradeTemplate(uint64_t scheduleId, const std::vector<uint64_t> &templateIdList,
                                    const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;
    ResultCode EndUpgradeTemplate(uint64_t scheduleId, const std::vector<uint8_t> &in,
                                  std::vector<uint8_t> &out) override;

    ResultCode Cancel(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
                      std::vector<uint8_t> &out) override;

    void ForceReset() override;

    ResultCode InitAlgo(const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;
    ResultCode DestroyAlgo(const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;

    ResultCode GetSensorInfo(std::string &outSensorInfo) override;
    ResultCode GetEnrollmentProgress(std::string &outEnrollmentProgress) override;

    ResultCode SetCachedTemplates(const std::vector<uint64_t> &cachedTemplateIdList) override;

    ResultCode SendCommand(uint32_t commandId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;

private:
    struct ScheduleInfo {
        std::atomic<ScheduleStatus> status;
        uint64_t scheduleId;
        bool endAfterFirstFail = false;
        std::string enrollmentProgress;
        std::shared_ptr<StateMachine> stateMachine;
    };

    ResultCode SendGetParamCmd();

    void CheckDeviceConnect(std::shared_ptr<StateMachine::Context> context);
    void DetectFingerAction(std::shared_ptr<StateMachine::Context> context);
    void WaitFingerUpAction(std::shared_ptr<StateMachine::Context> context);
    void ProcessAction(std::shared_ptr<StateMachine::Context> context);
    void OnResultAction(std::shared_ptr<StateMachine::Context> context);
    std::shared_ptr<StateMachine> CreateSchedulerStateMachine();

    ResultCode TryDetectFinger(bool &detected, bool &canceled);
    void HandleFingerDetected(std::shared_ptr<StateMachine::Context> context);
    void HandleProcessResult(std::shared_ptr<StateMachine::Context> context, ResultCode ret,
        const ProcessResult &rsp);
    void AppendFormatsJson(std::string &json, const std::vector<IFingerprintSensorAdapter::ImageFormat> &formats);

    ResultCode StartSchedule(uint64_t scheduleId);
    ResultCode StopSchedule(uint64_t scheduleId);

    bool IsTransientCaptureError(ResultCode code);
    static constexpr uint32_t MAX_CAPTURE_RETRIES = 3;

    std::optional<FingerprintTipCode> ConvertTipCode(ResultCode code);
    ResultCode OnFinishCommand(const std::vector<uint8_t> &in, std::vector<uint8_t> &out);

    // Execution backend abstracting capture + algorithm dispatch (F1~F4 site logic).
    std::unique_ptr<IExecutor> executor_;
    std::atomic<uint32_t> detectLoops_{0};
    std::atomic<uint32_t> detectPolls_{0};
    std::atomic<uint32_t> captureAttempts_{0};
    std::atomic<uint32_t> captureFails_{0};
    std::atomic<uint32_t> processFails_{0};
    ScheduleInfo scheduleInfo_;
    FrameworkCaCallback *frameworkCaCallback_ = nullptr;
    std::mutex scheduleInfoMutex_;
}; // class AlgoCa
} // namespace OHOS::HDI::FingerprintAuth

using AlgoCaApi = OHOS::HDI::FingerprintAuth::AlgoCaApi;

#ifdef __cplusplus
extern "C" {
#endif

uint32_t GetVersion();
AlgoCaApi *GetAlgoCaApi();

#ifdef __cplusplus
}
#endif
#endif // ALGO_CA_H
