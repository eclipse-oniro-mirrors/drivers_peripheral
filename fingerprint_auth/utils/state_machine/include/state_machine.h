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

#ifndef STATE_MACHINE_H
#define STATE_MACHINE_H

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "thread_pool.h"

namespace OHOS::HDI::FingerprintAuth {

using OHOS::ThreadPool;

class StateMachine final : public std::enable_shared_from_this<StateMachine> {
public:
    struct Context {
        uint32_t event = 0;
        bool finished = false;
        int32_t result = 0;
        std::vector<uint8_t> data;
        uint32_t retryCount = 0;
        /* Snapshot of the schedule this state machine was created for. Keeping it in the
         * per-run context prevents a late callback from a cancelled run from being tagged
         * with the next schedule's id. */
        uint64_t scheduleId = 0;
        uint32_t scheduleStatus = 0;
        bool endAfterFirstFail = false;
    };

    using Action = std::function<void(std::shared_ptr<Context>)>;
    using TransitionMap = std::unordered_map<uint64_t, uint32_t>;
    using CancelTransitionMap = std::unordered_map<uint32_t, uint32_t>;
    using StateMap = std::unordered_map<uint32_t, Action>;

    static std::shared_ptr<StateMachine> Create(uint32_t initialState)
    {
        return std::make_shared<StateMachine>(initialState, ConstructorTag{});
    }

    StateMachine(const StateMachine &) = delete;
    StateMachine &operator=(const StateMachine &) = delete;
    StateMachine(StateMachine &&) = delete;
    StateMachine &operator=(StateMachine &&) = delete;

    std::shared_ptr<StateMachine> MakeTransition(uint32_t state, uint32_t event, uint32_t nextState);
    std::shared_ptr<StateMachine> MakeTransition(const std::unordered_set<uint32_t> &states, uint32_t event,
                                                 uint32_t nextState);
    std::shared_ptr<StateMachine> MakeCancelTransition(uint32_t state, uint32_t nextState);
    std::shared_ptr<StateMachine> MakeCancelTransition(const std::unordered_set<uint32_t> &states, uint32_t nextState);
    std::shared_ptr<StateMachine> MakeOnState(uint32_t state, const Action &action);
    bool Commit();

    void SetScheduleContext(uint64_t scheduleId, uint32_t scheduleStatus, bool endAfterFirstFail);
    void Schedule();
    void Cancel(int32_t reason);
    bool IsRunning() const;

    struct ConstructorTag {};

    StateMachine(uint32_t initialState, ConstructorTag);

private:
    static constexpr uint32_t UINT32_WIDTH = 32;
    static constexpr uint32_t MAX_STATE_MACHINE_ITERATIONS = 100000;

    static uint64_t GetTransitionIndex(uint32_t state, uint32_t event)
    {
        return (static_cast<uint64_t>(state) << UINT32_WIDTH) | event;
    }

    void ScheduleInner();

private:
    bool valid_ = true;
    std::atomic_bool canceled_ = false;
    std::atomic_bool running_ = false;
    std::atomic_int32_t cancelReason_ = 0;
    std::atomic<uint64_t> scheduleId_ = 0;
    std::atomic<uint32_t> scheduleStatus_ = 0;
    std::atomic_bool endAfterFirstFail_ = false;
    uint32_t currentState_;
    ThreadPool threadPool_;
    std::atomic<bool> threadPoolStarted_ = false;

    TransitionMap transitionMap_;
    CancelTransitionMap cancelTransitionMap_;
    StateMap stateMap_;
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // STATE_MACHINE_H
