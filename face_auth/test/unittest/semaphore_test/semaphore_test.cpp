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

#include "sync_semaphore.h"

#include <gtest/gtest.h>
#include <atomic>
#include <chrono>
#include <thread>

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

class SemaphoreTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/**
 * @tc.name: SemaphoreTest_Constructor_001
 * @tc.desc: Test SyncSemaphore default constructor
 * @tc.type: FUNC
 */
HWTEST_F(SemaphoreTest, Constructor_001, TestSize.Level0)
{
    SyncSemaphore sem;
    /* With initial value 0, wait with timeout should return TIMEOUT */
    auto status = sem.Wait(10);
    ASSERT_EQ(status, SyncSemaphore::TIMEOUT);
}

/**
 * @tc.name: SemaphoreTest_ConstructorWithValue_001
 * @tc.desc: Test SyncSemaphore constructor with positive value
 * @tc.type: FUNC
 */
HWTEST_F(SemaphoreTest, ConstructorWithValue_001, TestSize.Level0)
{
    SyncSemaphore sem(2);
    /* Should be able to wait twice without blocking */
    ASSERT_EQ(sem.Wait(10), SyncSemaphore::OK);
    ASSERT_EQ(sem.Wait(10), SyncSemaphore::OK);
    /* Third wait should timeout */
    ASSERT_EQ(sem.Wait(10), SyncSemaphore::TIMEOUT);
}

/**
 * @tc.name: SemaphoreTest_PostAndWait_001
 * @tc.desc: Test Post then Wait
 * @tc.type: FUNC
 */
HWTEST_F(SemaphoreTest, PostAndWait_001, TestSize.Level0)
{
    SyncSemaphore sem;
    sem.Post();
    ASSERT_EQ(sem.Wait(10), SyncSemaphore::OK);
    /* After consuming, should timeout */
    ASSERT_EQ(sem.Wait(10), SyncSemaphore::TIMEOUT);
}

/**
 * @tc.name: SemaphoreTest_MultiplePosts_001
 * @tc.desc: Test multiple Posts then multiple Waits
 * @tc.type: FUNC
 */
HWTEST_F(SemaphoreTest, MultiplePosts_001, TestSize.Level0)
{
    SyncSemaphore sem;
    constexpr int count = 5;
    for (int i = 0; i < count; ++i) {
        sem.Post();
    }
    for (int i = 0; i < count; ++i) {
        ASSERT_EQ(sem.Wait(10), SyncSemaphore::OK);
    }
    ASSERT_EQ(sem.Wait(10), SyncSemaphore::TIMEOUT);
}

/**
 * @tc.name: SemaphoreTest_Clear_001
 * @tc.desc: Test Clear resets the count
 * @tc.type: FUNC
 */
HWTEST_F(SemaphoreTest, Clear_001, TestSize.Level0)
{
    SyncSemaphore sem(3);
    sem.Clear();
    ASSERT_EQ(sem.Wait(10), SyncSemaphore::TIMEOUT);
}

/**
 * @tc.name: SemaphoreTest_WaitTimeout_001
 * @tc.desc: Test Wait with timeout returns TIMEOUT
 * @tc.type: FUNC
 */
HWTEST_F(SemaphoreTest, WaitTimeout_001, TestSize.Level0)
{
    SyncSemaphore sem;
    auto start = std::chrono::steady_clock::now();
    auto status = sem.Wait(50);
    auto end = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();

    ASSERT_EQ(status, SyncSemaphore::TIMEOUT);
    /* Should have waited at least ~50ms */
    ASSERT_GE(elapsed, 30);
}

/**
 * @tc.name: SemaphoreTest_CrossThread_001
 * @tc.desc: Test Post from another thread unblocks Wait
 * @tc.type: FUNC
 */
HWTEST_F(SemaphoreTest, CrossThread_001, TestSize.Level0)
{
    SyncSemaphore sem;
    std::atomic<bool> waitCompleted {false};

    std::thread waiter([&sem, &waitCompleted]() {
        auto status = sem.Wait(5000);
        if (status == SyncSemaphore::OK) {
            waitCompleted.store(true);
        }
    });

    /* Give waiter time to start waiting */
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    sem.Post();

    waiter.join();
    ASSERT_TRUE(waitCompleted.load());
}

/**
 * @tc.name: SemaphoreTest_WaitInfinite_001
 * @tc.desc: Test infinite Wait (no timeout) with Post from another thread
 * @tc.type: FUNC
 */
HWTEST_F(SemaphoreTest, WaitInfinite_001, TestSize.Level0)
{
    SyncSemaphore sem;
    std::atomic<bool> waitCompleted {false};

    std::thread waiter([&sem, &waitCompleted]() {
        sem.Wait();
        waitCompleted.store(true);
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    sem.Post();

    waiter.join();
    ASSERT_TRUE(waitCompleted.load());
}

/**
 * @tc.name: SemaphoreTest_PostBeforeWait_001
 * @tc.desc: Test Post before Wait, wait should succeed immediately
 * @tc.type: FUNC
 */
HWTEST_F(SemaphoreTest, PostBeforeWait_001, TestSize.Level0)
{
    SyncSemaphore sem;
    sem.Post();
    sem.Post();
    sem.Post();

    ASSERT_EQ(sem.Wait(0), SyncSemaphore::OK);
    ASSERT_EQ(sem.Wait(0), SyncSemaphore::OK);
    ASSERT_EQ(sem.Wait(0), SyncSemaphore::OK);
    ASSERT_EQ(sem.Wait(10), SyncSemaphore::TIMEOUT);
}

} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
