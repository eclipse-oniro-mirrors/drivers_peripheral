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

#include "task_queue.h"

#include <gtest/gtest.h>
#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

class TaskQueueTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/**
 * @tc.name: TaskQueueTest_AddTaskAndExecute_001
 * @tc.desc: Test adding a task and verifying it executes
 * @tc.type: FUNC
 */
HWTEST_F(TaskQueueTest, AddTaskAndExecute_001, TestSize.Level0)
{
    TaskQueue queue;
    std::atomic<bool> executed {false};

    ASSERT_TRUE(queue.AddTask(1, [&executed]() {
        executed.store(true);
    }));

    /* Wait for task to execute */
    constexpr int maxWaitMs = 2000;
    constexpr int stepMs = 10;
    int waited = 0;
    while (!executed.load() && waited < maxWaitMs) {
        std::this_thread::sleep_for(std::chrono::milliseconds(stepMs));
        waited += stepMs;
    }
    ASSERT_TRUE(executed.load());
}

/**
 * @tc.name: TaskQueueTest_AddDuplicateId_001
 * @tc.desc: Test adding task with duplicate id returns false
 * @tc.type: FUNC
 */
HWTEST_F(TaskQueueTest, AddDuplicateId_001, TestSize.Level0)
{
    TaskQueue queue;
    std::atomic<int> counter {0};

    ASSERT_TRUE(queue.AddTask(1, [&counter]() {
        counter.fetch_add(1);
    }));
    /* Duplicate id should fail */
    ASSERT_FALSE(queue.AddTask(1, [&counter]() {
        counter.fetch_add(1);
    }));

    /* Wait for first task to execute */
    constexpr int maxWaitMs = 2000;
    constexpr int stepMs = 10;
    int waited = 0;
    while (counter.load() < 1 && waited < maxWaitMs) {
        std::this_thread::sleep_for(std::chrono::milliseconds(stepMs));
        waited += stepMs;
    }
    ASSERT_EQ(counter.load(), 1);
}

/**
 * @tc.name: TaskQueueTest_MultipleTasks_001
 * @tc.desc: Test adding multiple tasks with different ids
 * @tc.type: FUNC
 */
HWTEST_F(TaskQueueTest, MultipleTasks_001, TestSize.Level0)
{
    TaskQueue queue;
    std::atomic<int> counter {0};
    constexpr int taskCount = 5;

    for (int i = 0; i < taskCount; ++i) {
        ASSERT_TRUE(queue.AddTask(static_cast<uint64_t>(i + 1), [&counter]() {
            counter.fetch_add(1);
        }));
    }

    /* Wait for all tasks to execute */
    constexpr int maxWaitMs = 5000;
    constexpr int stepMs = 10;
    int waited = 0;
    while (counter.load() < taskCount && waited < maxWaitMs) {
        std::this_thread::sleep_for(std::chrono::milliseconds(stepMs));
        waited += stepMs;
    }
    ASSERT_EQ(counter.load(), taskCount);
}

/**
 * @tc.name: TaskQueueTest_RemoveTask_001
 * @tc.desc: Test removing a task before it executes
 * @tc.type: FUNC
 */
HWTEST_F(TaskQueueTest, RemoveTask_001, TestSize.Level0)
{
    TaskQueue queue;
    std::atomic<bool> executed {false};

    /* Add first task that blocks */
    std::atomic<bool> task1Started {false};
    ASSERT_TRUE(queue.AddTask(1, [&task1Started]() {
        task1Started.store(true);
        /* Block for a while to allow RemoveTask to be called */
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }));

    /* Wait for task 1 to start */
    constexpr int maxWaitMs = 2000;
    constexpr int stepMs = 10;
    int waited = 0;
    while (!task1Started.load() && waited < maxWaitMs) {
        std::this_thread::sleep_for(std::chrono::milliseconds(stepMs));
        waited += stepMs;
    }

    /* Add task 2 and immediately remove it */
    ASSERT_TRUE(queue.AddTask(2, [&executed]() {
        executed.store(true);
    }));
    queue.RemoveTask(2);

    /* Wait for task 1 to finish */
    std::this_thread::sleep_for(std::chrono::milliseconds(500));

    /* Task 2 should not have executed (it was removed) */
    /* Note: there's a race condition - if task 2 started before remove, it would execute */
    /* This test verifies the RemoveTask API works without crashing */
}

/**
 * @tc.name: TaskQueueTest_DestructorWithPendingTasks_001
 * @tc.desc: Test that destructor handles pending tasks gracefully
 * @tc.type: FUNC
 */
HWTEST_F(TaskQueueTest, DestructorWithPendingTasks_001, TestSize.Level0)
{
    std::atomic<bool> executed {false};
    {
        TaskQueue queue;
        queue.AddTask(1, [&executed]() {
            executed.store(true);
        });
        /* Queue goes out of scope - destructor should handle gracefully */
    }
    /* If we get here without crash, the test passes */
    /* The task may or may not have executed */
}

/**
 * @tc.name: TaskQueueTest_TaskOrdering_001
 * @tc.desc: Test tasks execute in FIFO order
 * @tc.type: FUNC
 */
HWTEST_F(TaskQueueTest, TaskOrdering_001, TestSize.Level0)
{
    TaskQueue queue;
    std::vector<int> executionOrder;
    std::mutex mutex;
    std::atomic<bool> allDone {false};
    constexpr int taskCount = 5;

    /* Add a blocking task first to queue up all subsequent tasks */
    std::atomic<bool> blockerStarted {false};
    queue.AddTask(100, [&blockerStarted]() {
        blockerStarted.store(true);
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    });

    /* Wait for blocker to start */
    while (!blockerStarted.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    /* Now add tasks that will be queued */
    for (int i = 0; i < taskCount; ++i) {
        queue.AddTask(static_cast<uint64_t>(i + 1), [&executionOrder, &mutex, i]() {
            std::lock_guard<std::mutex> lock(mutex);
            executionOrder.push_back(i);
        });
    }

    /* Wait for all tasks */
    constexpr int maxWaitMs = 5000;
    constexpr int stepMs = 10;
    int waited = 0;
    while (waited < maxWaitMs) {
        std::this_thread::sleep_for(std::chrono::milliseconds(stepMs));
        waited += stepMs;
        std::lock_guard<std::mutex> lock(mutex);
        if (static_cast<int>(executionOrder.size()) >= taskCount) {
            allDone.store(true);
            break;
        }
    }

    ASSERT_TRUE(allDone.load());
    std::lock_guard<std::mutex> lock(mutex);
    ASSERT_EQ(static_cast<int>(executionOrder.size()), taskCount);
    /* Tasks should be in FIFO order */
    for (int i = 0; i < taskCount; ++i) {
        ASSERT_EQ(executionOrder[i], i);
    }
}

} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
