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

#include <memory>
#include <unordered_set>
#include <vector>
#include <functional>
#include <atomic>
#include <cstdint>

#include "task_queue.h"

namespace OHOS::HDI::FaceAuth {

class StateMachine : public std::enable_shared_from_this<StateMachine> {
public:
    struct Context {
        uint32_t event;
        bool finished = false;
        int32_t result = 0;
        std::vector<uint8_t> data;
    };

    using Action = std::function<void(std::shared_ptr<Context>)>;
    using TransitionMap = std::unordered_map<uint64_t, uint32_t>;
    using CancelTransitionMap = std::unordered_map<uint32_t, uint32_t>;
    using StateMap = std::unordered_map<uint32_t, Action>;

    StateMachine(uint32_t initialState);

    std::shared_ptr<StateMachine> MakeTransition(uint32_t state, uint32_t event, uint32_t nextState);
    std::shared_ptr<StateMachine> MakeTransition(const std::unordered_set<uint32_t> &states, uint32_t event,
            uint32_t nextState);
    std::shared_ptr<StateMachine> MakeCancelTransition(uint32_t state, uint32_t nextState);
    std::shared_ptr<StateMachine> MakeCancelTransition(const std::unordered_set<uint32_t> &states,
            uint32_t nextState);
    std::shared_ptr<StateMachine> MakeOnState(uint32_t state, const Action &action);
    bool Commit();

    void Schedule();
    void Cancel(int32_t cancelReason);
    bool IsRunning() const;

private:
    static inline uint64_t GetTransitionIndex(uint32_t state, uint32_t event)
    {
        constexpr uint32_t uint32WidthLen = 32;
        return (static_cast<uint64_t>(state) << uint32WidthLen) | event;
    }

    void ScheduleInner();

    bool valid_ = true;
    std::atomic_bool canceled_ = false;
    std::atomic_bool running_ = false;
    std::atomic_int32_t cancelReason_ = 0;
    uint32_t currentState_;
    TaskQueue taskQueue_;

    TransitionMap transitionMap_;
    CancelTransitionMap cancelTransitionMap_;
    StateMap stateMap_;
};
} // namespace OHOS::HDI::FaceAuth
#endif /* STATE_MACHINE_H */
