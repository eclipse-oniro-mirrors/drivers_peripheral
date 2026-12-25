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

#include <chrono>
#include <thread>

#include <gtest/gtest.h>

#include "sync_semaphore.h"

namespace OHOS {
namespace HDI {
namespace FingerprintAuth {
using namespace testing;
using namespace testing::ext;

class SyncSemaphoreTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/**
 * @tc.name: SyncSemaphoreConstructor_001
 * @tc.desc: verify SyncSemaphore constructor with positive value
 * @tc.type: FUNC
 */
HWTEST_F(SyncSemaphoreTest, SyncSemaphoreConstructor_001, TestSize.Level0)
{
    SyncSemaphore sem(3);
    EXPECT_EQ(sem.Wait(0), SyncSemaphore::OK);
    EXPECT_EQ(sem.Wait(0), SyncSemaphore::OK);
    EXPECT_EQ(sem.Wait(0), SyncSemaphore::OK);
}

/**
 * @tc.name: SyncSemaphoreConstructor_002
 * @tc.desc: verify SyncSemaphore constructor with zero value
 * @tc.type: FUNC
 */
HWTEST_F(SyncSemaphoreTest, SyncSemaphoreConstructor_002, TestSize.Level0)
{
    SyncSemaphore sem(0);
    EXPECT_EQ(sem.Wait(100), SyncSemaphore::TIMEOUT);
}

/**
 * @tc.name: SyncSemaphoreConstructor_003
 * @tc.desc: verify SyncSemaphore constructor with negative value clamps to zero
 * @tc.type: FUNC
 */
HWTEST_F(SyncSemaphoreTest, SyncSemaphoreConstructor_003, TestSize.Level0)
{
    SyncSemaphore sem(-5);
    EXPECT_EQ(sem.Wait(100), SyncSemaphore::TIMEOUT);
}

/**
 * @tc.name: SyncSemaphoreWaitTimeout_001
 * @tc.desc: verify Wait with timeout returns TIMEOUT when no post
 * @tc.type: FUNC
 */
HWTEST_F(SyncSemaphoreTest, SyncSemaphoreWaitTimeout_001, TestSize.Level0)
{
    SyncSemaphore sem(0);
    auto start = std::chrono::steady_clock::now();
    EXPECT_EQ(sem.Wait(200), SyncSemaphore::TIMEOUT);
    auto end = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
    EXPECT_GE(elapsed, 150);
}

/**
 * @tc.name: SyncSemaphoreWaitTimeout_002
 * @tc.desc: verify Wait with timeout returns OK when post is called
 * @tc.type: FUNC
 */
HWTEST_F(SyncSemaphoreTest, SyncSemaphoreWaitTimeout_002, TestSize.Level0)
{
    SyncSemaphore sem(0);
    std::thread t([&sem]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        sem.Post();
    });
    EXPECT_EQ(sem.Wait(500), SyncSemaphore::OK);
    t.join();
}

/**
 * @tc.name: SyncSemaphoreWait_001
 * @tc.desc: verify Wait without timeout blocks until post
 * @tc.type: FUNC
 */
HWTEST_F(SyncSemaphoreTest, SyncSemaphoreWait_001, TestSize.Level0)
{
    SyncSemaphore sem(0);
    std::thread t([&sem]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        sem.Post();
    });
    sem.Wait();
    t.join();
}

/**
 * @tc.name: SyncSemaphoreWait_002
 * @tc.desc: verify Wait decrements count
 * @tc.type: FUNC
 */
HWTEST_F(SyncSemaphoreTest, SyncSemaphoreWait_002, TestSize.Level0)
{
    SyncSemaphore sem(2);
    sem.Wait();
    EXPECT_EQ(sem.Wait(0), SyncSemaphore::OK);
    EXPECT_EQ(sem.Wait(100), SyncSemaphore::TIMEOUT);
}

/**
 * @tc.name: SyncSemaphorePost_001
 * @tc.desc: verify Post increments count
 * @tc.type: FUNC
 */
HWTEST_F(SyncSemaphoreTest, SyncSemaphorePost_001, TestSize.Level0)
{
    SyncSemaphore sem(0);
    sem.Post();
    EXPECT_EQ(sem.Wait(0), SyncSemaphore::OK);
}

/**
 * @tc.name: SyncSemaphorePost_002
 * @tc.desc: verify Post wakes up waiting thread
 * @tc.type: FUNC
 */
HWTEST_F(SyncSemaphoreTest, SyncSemaphorePost_002, TestSize.Level0)
{
    SyncSemaphore sem(0);
    std::atomic<bool> woken(false);
    std::thread t([&sem, &woken]() {
        sem.Wait();
        woken.store(true);
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_FALSE(woken.load());
    sem.Post();
    t.join();
    EXPECT_TRUE(woken.load());
}

/**
 * @tc.name: SyncSemaphoreClear_001
 * @tc.desc: verify Clear resets count to zero
 * @tc.type: FUNC
 */
HWTEST_F(SyncSemaphoreTest, SyncSemaphoreClear_001, TestSize.Level0)
{
    SyncSemaphore sem(3);
    sem.Clear();
    EXPECT_EQ(sem.Wait(100), SyncSemaphore::TIMEOUT);
}

/**
 * @tc.name: SyncSemaphoreClear_002
 * @tc.desc: verify Clear wakes up waiting threads with CANCELED
 * @tc.type: FUNC
 */
HWTEST_F(SyncSemaphoreTest, SyncSemaphoreClear_002, TestSize.Level0)
{
    SyncSemaphore sem(0);
    std::atomic<int32_t> result(-1);
    std::thread t([&sem, &result]() {
        result.store(sem.Wait(5000));
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    sem.Clear();
    t.join();
    EXPECT_EQ(result.load(), static_cast<int32_t>(SyncSemaphore::CANCELED));
}

/**
 * @tc.name: SyncSemaphoreClear_003
 * @tc.desc: verify Wait without timeout returns after Clear
 * @tc.type: FUNC
 */
HWTEST_F(SyncSemaphoreTest, SyncSemaphoreClear_003, TestSize.Level0)
{
    SyncSemaphore sem(0);
    std::atomic<bool> finished(false);
    std::thread t([&sem, &finished]() {
        sem.Wait();
        finished.store(true);
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_FALSE(finished.load());
    sem.Clear();
    t.join();
    EXPECT_TRUE(finished.load());
}

/**
 * @tc.name: SyncSemaphoreMultipleWait_001
 * @tc.desc: verify multiple Post allows multiple Wait
 * @tc.type: FUNC
 */
HWTEST_F(SyncSemaphoreTest, SyncSemaphoreMultipleWait_001, TestSize.Level0)
{
    SyncSemaphore sem(0);
    sem.Post();
    sem.Post();
    sem.Post();
    EXPECT_EQ(sem.Wait(0), SyncSemaphore::OK);
    EXPECT_EQ(sem.Wait(0), SyncSemaphore::OK);
    EXPECT_EQ(sem.Wait(0), SyncSemaphore::OK);
    EXPECT_EQ(sem.Wait(100), SyncSemaphore::TIMEOUT);
}
} // namespace FingerprintAuth
} // namespace HDI
} // namespace OHOS
