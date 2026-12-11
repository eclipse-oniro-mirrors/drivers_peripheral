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

#ifndef FRAMEWORK_CA_H
#define FRAMEWORK_CA_H

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>

#include "algo_ca_api.h"
#include "common_define.h"
#include "iframework_ca.h"
#include "iframework_ta_proxy.h"
#include "sync_semaphore.h"
#include "thread_pool.h"

namespace OHOS::HDI::FingerprintAuth {

using OHOS::ThreadPool;

class FrameworkCa final : public IFrameworkCa, public std::enable_shared_from_this<FrameworkCa> {
public:
    FrameworkCa();
    ~FrameworkCa() override = default;

    FrameworkCa(const FrameworkCa &) = delete;
    FrameworkCa &operator=(const FrameworkCa &) = delete;
    FrameworkCa(FrameworkCa &&) = delete;
    FrameworkCa &operator=(FrameworkCa &&) = delete;

    ResultCode Init() override;
    ResultCode Destroy() override;
    ResultCode GetExecutorInfo(ExecutorInfo &executorInfo) override;

    ResultCode OnRegisterFinish(const std::vector<uint64_t> &templateIdList,
                                const std::vector<uint8_t> &frameworkPublicKey,
                                const std::vector<uint8_t> &extraInfo) override;

    ResultCode Enroll(uint64_t scheduleId, const std::vector<uint8_t> &extraInfo,
                      const sptr<IExecutorCallback> &callbackObj) override;

    ResultCode Authenticate(uint64_t scheduleId, const std::vector<uint64_t> &templateIdList, bool endAfterFirstFail,
                            const std::vector<uint8_t> &extraInfo, const sptr<IExecutorCallback> &callbackObj) override;

    ResultCode Identify(uint64_t scheduleId, const std::vector<uint8_t> &extraInfo,
                        const sptr<IExecutorCallback> &callbackObj) override;

    ResultCode Delete(const std::vector<uint64_t> &templateIdList) override;
    ResultCode Cancel(uint64_t scheduleId) override;

    ResultCode SendCommand(uint32_t commandId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;

    ResultCode SetCachedTemplates(const std::vector<uint64_t> &templateIdList) override;
    ResultCode RegisterSaCommandCallback(const sptr<ISaCommandCallback> &callbackObj) override;
    ResultCode GetProperty(const std::vector<uint64_t> &templateIdList, const std::vector<int32_t> &propertyTypes,
                           Property &property) override;

private:
    class Callback {
    public:
        static ResultCode OnTip(uint64_t scheduleId, int32_t tip, const std::vector<uint8_t> &extraInfo);
        static ResultCode OnResult(uint64_t scheduleId, int32_t result, const std::vector<uint8_t> &extraInfo);
        static ResultCode OnFinish(uint64_t scheduleId, const std::vector<uint8_t> &extraInfo);
        static ResultCode SendCommand(uint32_t commandId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out);

        inline static std::weak_ptr<FrameworkCa> frameworkCa_;
    };

    using AlgoCaBeginFunc = std::function<ResultCode(const std::vector<uint8_t> &, std::vector<uint8_t> &)>;
    using AlgoCaEndFunc = std::function<ResultCode(const std::vector<uint8_t> &, std::vector<uint8_t> &)>;
    using FrameworkTaBeginFunc = std::function<ResultCode(const std::vector<uint8_t> &, std::vector<uint8_t> &)>;
    using FrameworkTaEndFunc =
        std::function<ResultCode(ResultCode, const std::vector<uint8_t> &, std::vector<uint8_t> &)>;

    struct ScheduleCallback {
        AlgoCaBeginFunc algoCaBegin;
        AlgoCaEndFunc algoCaEnd;

        FrameworkTaBeginFunc frameworkTaBegin;
        FrameworkTaEndFunc frameworkTaEnd;
    };

    struct AlgoCaBeginResult {
        ResultCode result;
        std::vector<uint8_t> extraInfo;
        SyncSemaphore resultSem;
    };

    struct FrameworkTaEndParam {
        ResultCode reason;
        std::vector<uint8_t> extraInfo;
    };

    struct ScheduleInfo {
        std::atomic<ScheduleStatus> status;
        uint64_t scheduleId;
        std::vector<uint64_t> templateIdList;
        std::vector<uint8_t> extraInfo;
        uint64_t timeoutMs;
        std::chrono::steady_clock::time_point phaseStartTime;
        bool endAfterFirstFail = false;
        sptr<IExecutorCallback> executorCallback;
        std::shared_ptr<ScheduleCallback> scheduleCallback;
        AlgoCaBeginResult algoCaBeginResult;
        FrameworkTaEndParam frameworkTaEndParam;
        SyncSemaphore finishSem;
    };

    void BuildEnrollScheduleCallback(std::shared_ptr<ScheduleCallback> &scheduleCallback);
    void BuildAuthScheduleCallback(std::shared_ptr<ScheduleCallback> &scheduleCallback);
    void BuildIdentifyScheduleCallback(std::shared_ptr<ScheduleCallback> &scheduleCallback);

    ResultCode LoadAlgoCa();
    ResultCode UnloadAlgoCa();
    ResultCode InitAlgoCa();
    ResultCode DestroyAlgoCa();
    ResultCode EnsureInitialized();

    ResultCode FrameworkTaBegin();
    void FrameworkTaEnd();

    ResultCode AlgoCaBegin();
    void AlgoCaEnd();

    ResultCode BeginSchedule(ScheduleStatus status);
    bool IsScheduleStuckLocked(ScheduleStatus status);
    bool IsCurrentSchedule(uint64_t generation);
    void Schedule(uint64_t generation);
    void ClearScheduleInfo(uint64_t generation);
    ResultCode InvokeSaIllumination(bool turnOn);
    std::shared_ptr<ScheduleCallback> CreateScheduleCallback(ScheduleStatus status);

    ResultCode GetPropertyByType(int32_t type, Property &property);
    ResultCode GetRemainAttempts(Property &property);
    sptr<IExecutorCallback> SnapshotExecutorCallback();
    void SetAlgoCaBeginResult(ResultCode result);

    std::unique_ptr<IFrameworkTaProxy> frameworkTa_ = IFrameworkTaProxy::Create();

    void *algoCaHandle_ = nullptr;
    uint32_t algoCaVersion_;
    std::atomic_bool initialized_ = false;

    AlgoCaApi *algoCa_ = nullptr;
    InitParam algoCaInitParam_;

    FrameworkCaCallback frameworkCaCallback_;
    sptr<ISaCommandCallback> saCommandCallback_;

    ScheduleInfo scheduleInfo_;
    std::atomic<uint64_t> scheduleGeneration_ = 0;
    mutable std::mutex scheduleMutex_;
    std::mutex initMutex_;
    ThreadPool threadPool_;
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // FRAMEWORK_CA_H
