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

#include <gtest/gtest.h>
#include <atomic>
#include <chrono>
#include <thread>
#include <unordered_set>

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

class StateMachineTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};

    enum TestState : uint32_t {
        STATE_INIT = 0,
        STATE_A = 1,
        STATE_B = 2,
        STATE_C = 3,
        STATE_DONE = 100,
        STATE_CANCELLED = 200,
    };

    enum TestEvent : uint32_t {
        EVENT_NEXT = 0,
        EVENT_FINISH = 1,
    };
};

/**
 * @tc.name: StateMachineTest_Constructor_001
 * @tc.desc: Test StateMachine construction
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, Constructor_001, TestSize.Level0)
{
    auto sm = std::make_shared<StateMachine>(STATE_INIT);
    ASSERT_NE(sm, nullptr);
    ASSERT_FALSE(sm->IsRunning());
}

/**
 * @tc.name: StateMachineTest_CommitValid_001
 * @tc.desc: Test Commit on valid state machine
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, CommitValid_001, TestSize.Level0)
{
    auto sm = std::make_shared<StateMachine>(STATE_INIT);
    sm->MakeTransition(STATE_INIT, EVENT_NEXT, STATE_A);
    sm->MakeOnState(STATE_INIT, [](std::shared_ptr<StateMachine::Context> ctx) {
        ctx->event = EVENT_NEXT;
    });
    sm->MakeOnState(STATE_A, [](std::shared_ptr<StateMachine::Context> ctx) {
        ctx->finished = true;
    });
    ASSERT_TRUE(sm->Commit());
}

/**
 * @tc.name: StateMachineTest_CommitInvalid_001
 * @tc.desc: Test Commit with duplicate transitions makes machine invalid
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, CommitInvalid_001, TestSize.Level0)
{
    auto sm = std::make_shared<StateMachine>(STATE_INIT);
    sm->MakeTransition(STATE_INIT, EVENT_NEXT, STATE_A);
    /* duplicate transition */
    sm->MakeTransition(STATE_INIT, EVENT_NEXT, STATE_B);
    ASSERT_FALSE(sm->Commit());
}

/**
 * @tc.name: StateMachineTest_CommitInvalidOnState_001
 * @tc.desc: Test Commit with duplicate OnState makes machine invalid
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, CommitInvalidOnState_001, TestSize.Level0)
{
    auto sm = std::make_shared<StateMachine>(STATE_INIT);
    sm->MakeOnState(STATE_INIT, [](std::shared_ptr<StateMachine::Context> ctx) {
        ctx->finished = true;
    });
    /* duplicate onState */
    sm->MakeOnState(STATE_INIT, [](std::shared_ptr<StateMachine::Context> ctx) {
        ctx->finished = true;
    });
    ASSERT_FALSE(sm->Commit());
}

/**
 * @tc.name: StateMachineTest_CommitInvalidCancelTransition_001
 * @tc.desc: Test Commit with duplicate cancel transition
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, CommitInvalidCancelTransition_001, TestSize.Level0)
{
    auto sm = std::make_shared<StateMachine>(STATE_INIT);
    sm->MakeCancelTransition(STATE_INIT, STATE_CANCELLED);
    /* duplicate cancel transition */
    sm->MakeCancelTransition(STATE_INIT, STATE_CANCELLED);
    ASSERT_FALSE(sm->Commit());
}

/**
 * @tc.name: StateMachineTest_ScheduleSimple_001
 * @tc.desc: Test Schedule runs through states to completion
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, ScheduleSimple_001, TestSize.Level0)
{
    auto sm = std::make_shared<StateMachine>(STATE_INIT);
    std::atomic<int32_t> stateReached {0};

    sm->MakeOnState(STATE_INIT, [&stateReached](std::shared_ptr<StateMachine::Context> ctx) {
        stateReached.store(STATE_INIT);
        ctx->event = EVENT_NEXT;
    });
    sm->MakeOnState(STATE_A, [&stateReached](std::shared_ptr<StateMachine::Context> ctx) {
        stateReached.store(STATE_A);
        ctx->finished = true;
    });
    sm->MakeTransition(STATE_INIT, EVENT_NEXT, STATE_A);
    ASSERT_TRUE(sm->Commit());

    sm->Schedule();

    /* Wait for state machine to finish */
    constexpr int maxWaitMs = 2000;
    constexpr int stepMs = 10;
    int waited = 0;
    while (sm->IsRunning() && waited < maxWaitMs) {
        std::this_thread::sleep_for(std::chrono::milliseconds(stepMs));
        waited += stepMs;
    }

    ASSERT_FALSE(sm->IsRunning());
    ASSERT_EQ(stateReached.load(), static_cast<int32_t>(STATE_A));
}

/**
 * @tc.name: StateMachineTest_MakeTransitionSet_001
 * @tc.desc: Test MakeTransition with set of states
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, MakeTransitionSet_001, TestSize.Level0)
{
    auto sm = std::make_shared<StateMachine>(STATE_INIT);
    std::unordered_set<uint32_t> states = {STATE_INIT, STATE_A, STATE_B};

    sm->MakeTransition(states, EVENT_NEXT, STATE_DONE);
    sm->MakeOnState(STATE_INIT, [](std::shared_ptr<StateMachine::Context> ctx) {
        ctx->event = EVENT_NEXT;
    });
    sm->MakeOnState(STATE_DONE, [](std::shared_ptr<StateMachine::Context> ctx) {
        ctx->finished = true;
    });
    ASSERT_TRUE(sm->Commit());

    sm->Schedule();

    constexpr int maxWaitMs = 2000;
    constexpr int stepMs = 10;
    int waited = 0;
    while (sm->IsRunning() && waited < maxWaitMs) {
        std::this_thread::sleep_for(std::chrono::milliseconds(stepMs));
        waited += stepMs;
    }
    ASSERT_FALSE(sm->IsRunning());
}

/**
 * @tc.name: StateMachineTest_MakeCancelTransitionSet_001
 * @tc.desc: Test MakeCancelTransition with set of states
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, MakeCancelTransitionSet_001, TestSize.Level0)
{
    auto sm = std::make_shared<StateMachine>(STATE_INIT);
    std::unordered_set<uint32_t> states = {STATE_INIT, STATE_A};

    sm->MakeCancelTransition(states, STATE_CANCELLED);
    sm->MakeOnState(STATE_INIT, [](std::shared_ptr<StateMachine::Context> ctx) {
        /* Don't set event, don't finish - will be cancelled */
        ctx->event = EVENT_NEXT;
    });
    sm->MakeOnState(STATE_CANCELLED, [](std::shared_ptr<StateMachine::Context> ctx) {
        ctx->finished = true;
    });
    sm->MakeTransition(STATE_INIT, EVENT_NEXT, STATE_A);
    ASSERT_TRUE(sm->Commit());

    sm->Schedule();
    /* Give it a moment to start */
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    sm->Cancel(-1);

    constexpr int maxWaitMs = 2000;
    constexpr int stepMs = 10;
    int waited = 0;
    while (sm->IsRunning() && waited < maxWaitMs) {
        std::this_thread::sleep_for(std::chrono::milliseconds(stepMs));
        waited += stepMs;
    }
    ASSERT_FALSE(sm->IsRunning());
}

/**
 * @tc.name: StateMachineTest_MultiStepTransition_001
 * @tc.desc: Test multi-step state transition chain
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, MultiStepTransition_001, TestSize.Level0)
{
    auto sm = std::make_shared<StateMachine>(STATE_INIT);
    std::vector<uint32_t> visitedStates;
    std::mutex mutex;

    sm->MakeOnState(STATE_INIT, [&visitedStates, &mutex](std::shared_ptr<StateMachine::Context> ctx) {
        std::lock_guard<std::mutex> lock(mutex);
        visitedStates.push_back(STATE_INIT);
        ctx->event = EVENT_NEXT;
    });
    sm->MakeOnState(STATE_A, [&visitedStates, &mutex](std::shared_ptr<StateMachine::Context> ctx) {
        std::lock_guard<std::mutex> lock(mutex);
        visitedStates.push_back(STATE_A);
        ctx->event = EVENT_NEXT;
    });
    sm->MakeOnState(STATE_B, [&visitedStates, &mutex](std::shared_ptr<StateMachine::Context> ctx) {
        std::lock_guard<std::mutex> lock(mutex);
        visitedStates.push_back(STATE_B);
        ctx->finished = true;
    });
    sm->MakeTransition(STATE_INIT, EVENT_NEXT, STATE_A);
    sm->MakeTransition(STATE_A, EVENT_NEXT, STATE_B);
    ASSERT_TRUE(sm->Commit());

    sm->Schedule();

    constexpr int maxWaitMs = 2000;
    constexpr int stepMs = 10;
    int waited = 0;
    while (sm->IsRunning() && waited < maxWaitMs) {
        std::this_thread::sleep_for(std::chrono::milliseconds(stepMs));
        waited += stepMs;
    }

    ASSERT_FALSE(sm->IsRunning());
    std::lock_guard<std::mutex> lock(mutex);
    ASSERT_EQ(visitedStates.size(), 3u);
    ASSERT_EQ(visitedStates[0], STATE_INIT);
    ASSERT_EQ(visitedStates[1], STATE_A);
    ASSERT_EQ(visitedStates[2], STATE_B);
}

/**
 * @tc.name: StateMachineTest_NoTransitionForEvent_001
 * @tc.desc: Test state machine stops when no transition found for current state+event
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, NoTransitionForEvent_001, TestSize.Level0)
{
    auto sm = std::make_shared<StateMachine>(STATE_INIT);

    /* No transition defined for STATE_INIT + EVENT_NEXT */
    sm->MakeOnState(STATE_INIT, [](std::shared_ptr<StateMachine::Context> ctx) {
        ctx->event = EVENT_NEXT; /* request transition but none exists */
    });
    ASSERT_TRUE(sm->Commit());

    sm->Schedule();

    constexpr int maxWaitMs = 2000;
    constexpr int stepMs = 10;
    int waited = 0;
    while (sm->IsRunning() && waited < maxWaitMs) {
        std::this_thread::sleep_for(std::chrono::milliseconds(stepMs));
        waited += stepMs;
    }
    ASSERT_FALSE(sm->IsRunning());
}

/**
 * @tc.name: StateMachineTest_CancelNotRunning_001
 * @tc.desc: Test Cancel before Schedule does not crash
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, CancelNotRunning_001, TestSize.Level0)
{
    auto sm = std::make_shared<StateMachine>(STATE_INIT);
    sm->Cancel(-1);
    ASSERT_FALSE(sm->IsRunning());
}

} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
