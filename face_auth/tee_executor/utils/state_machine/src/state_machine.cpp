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

#include "state_machine.h"
#include "face_log.h"

namespace OHOS::HDI::FaceAuth {

namespace {
    constexpr uint64_t TASK_ID = 1;
}

StateMachine::StateMachine(uint32_t initialState)
    : currentState_(initialState)
{
}

std::shared_ptr<StateMachine> StateMachine::MakeTransition(uint32_t state, uint32_t event,
    uint32_t nextState)
{
    auto ret = transitionMap_.try_emplace(GetTransitionIndex(state, event), nextState);
    if (!ret.second) {
        LOG_ERROR("Duplicate transition for state %d and event %d", state, event);
        valid_ = false;
    }
    return shared_from_this();
}

std::shared_ptr<StateMachine> StateMachine::MakeTransition(
    const std::unordered_set<uint32_t> &states, uint32_t event, uint32_t nextState)
{
    for (auto state : states) {
        MakeTransition(state, event, nextState);
    }
    return shared_from_this();
}

std::shared_ptr<StateMachine> StateMachine::MakeCancelTransition(uint32_t state, uint32_t nextState)
{
    auto ret = cancelTransitionMap_.try_emplace(state, nextState);
    if (!ret.second) {
        LOG_ERROR("Duplicate cancel transition for state %d", state);
        valid_ = false;
    }
    return shared_from_this();
}

std::shared_ptr<StateMachine> StateMachine::MakeCancelTransition(const std::unordered_set<uint32_t> &states,
    uint32_t nextState)
{
    for (auto state : states) {
        MakeCancelTransition(state, nextState);
    }
    return shared_from_this();
}

std::shared_ptr<StateMachine> StateMachine::MakeOnState(uint32_t state, const Action &action)
{
    auto ret = stateMap_.try_emplace(state, action);
    if (!ret.second) {
        LOG_ERROR("Duplicate onStateEnter for state %" LOG_PUBLIC "u", state);
        valid_ = false;
    }
    return shared_from_this();
}

bool StateMachine::Commit()
{
    if (!valid_) {
        LOG_ERROR("Invalid state machine");
        stateMap_.clear();
        transitionMap_.clear();
        cancelTransitionMap_.clear();
        valid_ = true;
        return false;
    }

    return valid_;
}

void StateMachine::Schedule()
{
    running_.store(true, std::memory_order_release);
    canceled_.store(false, std::memory_order_release);
    if (!taskQueue_.AddTask(TASK_ID, [self = shared_from_this()]() { self->ScheduleInner(); })) {
        LOG_ERROR("AddTask failed");
        running_.store(false, std::memory_order_release);
    }
}

void StateMachine::ScheduleInner()
{
    LOG_INFO("Start state machine for state: %" LOG_PUBLIC "u", currentState_);
    auto context = std::make_shared<Context>();
    auto runStep = [this, &context]() -> bool {
        context->event = 0;
        if (const auto &stateIter = stateMap_.find(currentState_); stateIter != stateMap_.cend()) {
            stateIter->second(context);
        }
        if (context->finished) {
            LOG_INFO("Exit state machine for state: %" LOG_PUBLIC "u", currentState_);
            return false;
        }

        if (canceled_.load(std::memory_order_acquire)) {
            LOG_INFO("Cancel state machine for state: %" LOG_PUBLIC "u", currentState_);
            context->result = cancelReason_.load(std::memory_order_acquire);
            const auto &cancelIter = cancelTransitionMap_.find(currentState_);
            if (cancelIter == cancelTransitionMap_.cend()) {
                return false;
            }
            currentState_ = cancelIter->second;
            canceled_.store(false, std::memory_order_release);
            return true;
        }

        const auto &transitionIter = transitionMap_.find(GetTransitionIndex(currentState_, context->event));
        if (transitionIter == transitionMap_.cend()) {
            LOG_ERROR("No transition function for state: %" LOG_PUBLIC "u, event: %" LOG_PUBLIC "u",
                currentState_, context->event);
            return false;
        }
        currentState_ = transitionIter->second;
        return true;
    };

    while (runStep()) { }
    running_.store(false, std::memory_order_release);
}

void StateMachine::Cancel(int32_t cancelReason)
{
    canceled_.store(true, std::memory_order_release);
    cancelReason_.store(cancelReason, std::memory_order_release);
}

bool StateMachine::IsRunning() const
{
    return running_.load(std::memory_order_acquire);
}
} // namespace OHOS::HDI::FaceAuth
