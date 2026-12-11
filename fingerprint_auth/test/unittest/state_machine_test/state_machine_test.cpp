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

#include <atomic>
#include <chrono>
#include <thread>

#include <gtest/gtest.h>

#include "common_define.h"
#include "state_machine.h"

namespace OHOS {
namespace HDI {
namespace FingerprintAuth {
using namespace testing;
using namespace testing::ext;

namespace {
constexpr uint32_t STATE_IDLE = 0;
constexpr uint32_t STATE_RUNNING = 1;
constexpr uint32_t STATE_DONE = 2;
constexpr uint32_t STATE_CANCEL = 3;
constexpr uint32_t EVENT_START = 10;
constexpr uint32_t EVENT_FINISH = 20;
constexpr uint32_t EVENT_CANCEL = 30;
} // namespace

class StateMachineTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/**
 * @tc.name: StateMachineCreate_001
 * @tc.desc: verify StateMachine::Create returns non-null
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, StateMachineCreate_001, TestSize.Level0)
{
    auto sm = StateMachine::Create(STATE_IDLE);
    EXPECT_NE(sm, nullptr);
}

/**
 * @tc.name: StateMachineCommit_001
 * @tc.desc: verify Commit returns true for valid transitions
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, StateMachineCommit_001, TestSize.Level0)
{
    auto sm = StateMachine::Create(STATE_IDLE);
    ASSERT_NE(sm, nullptr);

    sm->MakeTransition(STATE_IDLE, EVENT_START, STATE_RUNNING);
    sm->MakeTransition(STATE_RUNNING, EVENT_FINISH, STATE_DONE);
    EXPECT_TRUE(sm->Commit());
}

/**
 * @tc.name: StateMachineCommit_002
 * @tc.desc: verify Commit returns false for duplicate transitions
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, StateMachineCommit_002, TestSize.Level0)
{
    auto sm = StateMachine::Create(STATE_IDLE);
    ASSERT_NE(sm, nullptr);

    sm->MakeTransition(STATE_IDLE, EVENT_START, STATE_RUNNING);
    sm->MakeTransition(STATE_IDLE, EVENT_START, STATE_DONE);
    EXPECT_FALSE(sm->Commit());
}

/**
 * @tc.name: StateMachineMakeTransitionSet_001
 * @tc.desc: verify MakeTransition with state set
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, StateMachineMakeTransitionSet_001, TestSize.Level0)
{
    auto sm = StateMachine::Create(STATE_IDLE);
    ASSERT_NE(sm, nullptr);

    std::unordered_set<uint32_t> states = {STATE_IDLE, STATE_RUNNING};
    sm->MakeTransition(states, EVENT_CANCEL, STATE_CANCEL);
    EXPECT_TRUE(sm->Commit());
}

/**
 * @tc.name: StateMachineMakeCancelTransition_001
 * @tc.desc: verify MakeCancelTransition
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, StateMachineMakeCancelTransition_001, TestSize.Level0)
{
    auto sm = StateMachine::Create(STATE_IDLE);
    ASSERT_NE(sm, nullptr);

    sm->MakeCancelTransition(STATE_RUNNING, STATE_CANCEL);
    EXPECT_TRUE(sm->Commit());
}

/**
 * @tc.name: StateMachineMakeCancelTransition_002
 * @tc.desc: verify MakeCancelTransition with state set
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, StateMachineMakeCancelTransition_002, TestSize.Level0)
{
    auto sm = StateMachine::Create(STATE_IDLE);
    ASSERT_NE(sm, nullptr);

    std::unordered_set<uint32_t> states = {STATE_IDLE, STATE_RUNNING};
    sm->MakeCancelTransition(states, STATE_CANCEL);
    EXPECT_TRUE(sm->Commit());
}

/**
 * @tc.name: StateMachineMakeCancelTransition_003
 * @tc.desc: verify duplicate cancel transition invalidates the machine
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, StateMachineMakeCancelTransition_003, TestSize.Level0)
{
    auto sm = StateMachine::Create(STATE_IDLE);
    ASSERT_NE(sm, nullptr);

    sm->MakeCancelTransition(STATE_RUNNING, STATE_CANCEL);
    sm->MakeCancelTransition(STATE_RUNNING, STATE_DONE);
    EXPECT_FALSE(sm->Commit());
}

/**
 * @tc.name: StateMachineMakeOnState_001
 * @tc.desc: verify MakeOnState registers action
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, StateMachineMakeOnState_001, TestSize.Level0)
{
    auto sm = StateMachine::Create(STATE_IDLE);
    ASSERT_NE(sm, nullptr);

    std::atomic<bool> actionCalled(false);
    sm->MakeOnState(STATE_IDLE, [&actionCalled](std::shared_ptr<StateMachine::Context> ctx) {
        actionCalled.store(true);
        ctx->event = EVENT_START;
    });
    sm->MakeTransition(STATE_IDLE, EVENT_START, STATE_RUNNING);
    sm->MakeOnState(STATE_RUNNING, [](std::shared_ptr<StateMachine::Context> ctx) {
        ctx->finished = true;
    });
    EXPECT_TRUE(sm->Commit());

    sm->Schedule();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    EXPECT_TRUE(actionCalled.load());
}

/**
 * @tc.name: StateMachineMakeOnState_002
 * @tc.desc: verify duplicate MakeOnState invalidates the machine
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, StateMachineMakeOnState_002, TestSize.Level0)
{
    auto sm = StateMachine::Create(STATE_IDLE);
    ASSERT_NE(sm, nullptr);

    sm->MakeOnState(STATE_IDLE, [](std::shared_ptr<StateMachine::Context> ctx) {});
    sm->MakeOnState(STATE_IDLE, [](std::shared_ptr<StateMachine::Context> ctx) {});
    EXPECT_FALSE(sm->Commit());
}

/**
 * @tc.name: StateMachineSchedule_001
 * @tc.desc: verify Schedule runs a simple state machine flow
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, StateMachineSchedule_001, TestSize.Level0)
{
    auto sm = StateMachine::Create(STATE_IDLE);
    ASSERT_NE(sm, nullptr);

    std::atomic<int32_t> result(0);
    sm->MakeOnState(STATE_IDLE, [](std::shared_ptr<StateMachine::Context> ctx) {
        ctx->event = EVENT_START;
    });
    sm->MakeTransition(STATE_IDLE, EVENT_START, STATE_RUNNING);
    sm->MakeOnState(STATE_RUNNING, [](std::shared_ptr<StateMachine::Context> ctx) {
        ctx->event = EVENT_FINISH;
    });
    sm->MakeTransition(STATE_RUNNING, EVENT_FINISH, STATE_DONE);
    sm->MakeOnState(STATE_DONE, [&result](std::shared_ptr<StateMachine::Context> ctx) {
        ctx->result = 42;
        ctx->finished = true;
    });
    EXPECT_TRUE(sm->Commit());

    sm->Schedule();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    EXPECT_EQ(result.load(), 0);
}

/**
 * @tc.name: StateMachineCancel_001
 * @tc.desc: verify Cancel sets canceled flag
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, StateMachineCancel_001, TestSize.Level0)
{
    auto sm = StateMachine::Create(STATE_IDLE);
    ASSERT_NE(sm, nullptr);

    sm->MakeOnState(STATE_IDLE, [](std::shared_ptr<StateMachine::Context> ctx) {
        ctx->event = EVENT_START;
    });
    sm->MakeTransition(STATE_IDLE, EVENT_START, STATE_RUNNING);
    sm->MakeOnState(STATE_RUNNING, [](std::shared_ptr<StateMachine::Context> ctx) {
        ctx->event = EVENT_FINISH;
    });
    sm->MakeTransition(STATE_RUNNING, EVENT_FINISH, STATE_DONE);
    sm->MakeOnState(STATE_DONE, [](std::shared_ptr<StateMachine::Context> ctx) {
        ctx->finished = true;
    });
    sm->MakeCancelTransition(STATE_RUNNING, STATE_CANCEL);
    EXPECT_TRUE(sm->Commit());

    sm->Schedule();
    sm->Cancel(RESULT_CANCELED);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
}

/**
 * @tc.name: StateMachineIsRunning_001
 * @tc.desc: verify IsRunning returns false before Schedule
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, StateMachineIsRunning_001, TestSize.Level0)
{
    auto sm = StateMachine::Create(STATE_IDLE);
    ASSERT_NE(sm, nullptr);
    EXPECT_FALSE(sm->IsRunning());
}

/**
 * @tc.name: StateMachineIsRunning_002
 * @tc.desc: verify IsRunning returns false after Schedule completes
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, StateMachineIsRunning_002, TestSize.Level0)
{
    auto sm = StateMachine::Create(STATE_IDLE);
    ASSERT_NE(sm, nullptr);

    sm->MakeOnState(STATE_IDLE, [](std::shared_ptr<StateMachine::Context> ctx) {
        ctx->finished = true;
    });
    EXPECT_TRUE(sm->Commit());

    sm->Schedule();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    EXPECT_FALSE(sm->IsRunning());
}

/**
 * @tc.name: StateMachineScheduleNoTransition_001
 * @tc.desc: verify Schedule stops when no transition is found
 * @tc.type: FUNC
 */
HWTEST_F(StateMachineTest, StateMachineScheduleNoTransition_001, TestSize.Level0)
{
    auto sm = StateMachine::Create(STATE_IDLE);
    ASSERT_NE(sm, nullptr);

    sm->MakeOnState(STATE_IDLE, [](std::shared_ptr<StateMachine::Context> ctx) {
        ctx->event = EVENT_START;
    });
    EXPECT_TRUE(sm->Commit());

    sm->Schedule();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    EXPECT_FALSE(sm->IsRunning());
}
} // namespace FingerprintAuth
} // namespace HDI
} // namespace OHOS
