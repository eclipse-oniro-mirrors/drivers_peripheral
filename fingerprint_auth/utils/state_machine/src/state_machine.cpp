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
#include "fingerprint_log.h"

namespace OHOS::HDI::FingerprintAuth {

StateMachine::StateMachine(uint32_t initialState, ConstructorTag)
    : currentState_(initialState)
{
}

std::shared_ptr<StateMachine> StateMachine::MakeTransition(uint32_t state, uint32_t event,
    uint32_t nextState)
{
    auto ret = transitionMap_.try_emplace(GetTransitionIndex(state, event), nextState);
    if (!ret.second) {
        LOG_ERROR("Duplicate transition for state %" LOG_PUBLIC "u, event %" LOG_PUBLIC "u", state, event);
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
        LOG_ERROR("Duplicate cancel transition for state %" LOG_PUBLIC "u", state);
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
        LOG_ERROR("Duplicate state action for state %" LOG_PUBLIC "u", state);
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

    return true;
}

void StateMachine::Schedule()
{
    bool expected = false;
    if (!running_.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
        LOG_ERROR("State machine is already running");
        return;
    }
    canceled_.store(false, std::memory_order_release);
    if (!threadPoolStarted_) {
        threadPool_.Start(1);
        threadPoolStarted_ = true;
    }
    threadPool_.AddTask([self = shared_from_this()]() { self->ScheduleInner(); });
}

void StateMachine::SetScheduleContext(uint64_t scheduleId, uint32_t scheduleStatus, bool endAfterFirstFail)
{
    scheduleId_.store(scheduleId, std::memory_order_release);
    scheduleStatus_.store(scheduleStatus, std::memory_order_release);
    endAfterFirstFail_.store(endAfterFirstFail, std::memory_order_release);
}

void StateMachine::ScheduleInner()
{
    std::shared_ptr<Context> context = std::make_shared<Context>();
    context->scheduleId = scheduleId_.load(std::memory_order_acquire);
    context->scheduleStatus = scheduleStatus_.load(std::memory_order_acquire);
    context->endAfterFirstFail = endAfterFirstFail_.load(std::memory_order_acquire);
    uint32_t iteration = 0;
    while (!context->finished && iteration < MAX_STATE_MACHINE_ITERATIONS) {
        ++iteration;
        if (const auto &stateIter = stateMap_.find(currentState_); stateIter != stateMap_.cend()) {
            stateIter->second(context);
        }
        if (context->finished) {
            break;
        }

        if (canceled_.load(std::memory_order_acquire)) {
            context->result = cancelReason_.load(std::memory_order_acquire);
            const auto &cancelIter = cancelTransitionMap_.find(currentState_);
            if (cancelIter != cancelTransitionMap_.cend()) {
                currentState_ = cancelIter->second;
                continue;
            }
            LOG_ERROR("No cancel transition for state %" LOG_PUBLIC "u", currentState_);
            break;
        }

        const auto &transitionIter = transitionMap_.find(GetTransitionIndex(currentState_, context->event));
        if (transitionIter == transitionMap_.cend()) {
            LOG_ERROR("No transition for state %" LOG_PUBLIC "u, event %" LOG_PUBLIC "u",
                currentState_, context->event);
            break;
        }
        currentState_ = transitionIter->second;
    }

    if (!context->finished && iteration >= MAX_STATE_MACHINE_ITERATIONS) {
        LOG_ERROR("State machine exceeded max iterations %" LOG_PUBLIC "u, state %" LOG_PUBLIC "u",
            MAX_STATE_MACHINE_ITERATIONS, currentState_);
    }
    running_.store(false, std::memory_order_release);
}

void StateMachine::Cancel(int32_t reason)
{
    canceled_.store(true, std::memory_order_release);
    cancelReason_.store(reason, std::memory_order_release);
}

bool StateMachine::IsRunning() const
{
    return running_.load(std::memory_order_acquire);
}

} // namespace OHOS::HDI::FingerprintAuth
