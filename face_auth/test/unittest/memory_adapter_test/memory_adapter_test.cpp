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

#include "memory_adapter.h"

#include <gtest/gtest.h>

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

class MemoryAdapterTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/**
 * @tc.name: MemoryAdapterTest_MallocNormal_001
 * @tc.desc: Test Malloc with normal size, should return non-null pointer
 * @tc.type: FUNC
 */
HWTEST_F(MemoryAdapterTest, MallocNormal_001, TestSize.Level0)
{
    void *ptr = Malloc(128);
    ASSERT_NE(ptr, nullptr);
    Free(ptr);
}

/**
 * @tc.name: MemoryAdapterTest_MallocZero_001
 * @tc.desc: Test Malloc with size 0, should return null
 * @tc.type: FUNC
 */
HWTEST_F(MemoryAdapterTest, MallocZero_001, TestSize.Level0)
{
    void *ptr = Malloc(0);
    ASSERT_EQ(ptr, nullptr);
}

/**
 * @tc.name: MemoryAdapterTest_MallocLarge_001
 * @tc.desc: Test Malloc with size exceeding limit, should return null
 * @tc.type: FUNC
 */
HWTEST_F(MemoryAdapterTest, MallocLarge_001, TestSize.Level0)
{
    constexpr size_t tooLarge = 1024 * 1024 * 1024 + 1;
    void *ptr = Malloc(tooLarge);
    ASSERT_EQ(ptr, nullptr);
}

/**
 * @tc.name: MemoryAdapterTest_MallocBoundary_001
 * @tc.desc: Test Malloc with max allowed size boundary
 * @tc.type: FUNC
 */
HWTEST_F(MemoryAdapterTest, MallocBoundary_001, TestSize.Level0)
{
    constexpr size_t maxAllowed = 1024 * 1024 * 1024;
    void *ptr = Malloc(maxAllowed);
    /* may succeed or fail depending on available memory, just verify no crash */
    if (ptr != nullptr) {
        Free(ptr);
    }
}

/**
 * @tc.name: MemoryAdapterTest_FreeNull_001
 * @tc.desc: Test Free with null pointer, should not crash
 * @tc.type: FUNC
 */
HWTEST_F(MemoryAdapterTest, FreeNull_001, TestSize.Level0)
{
    Free(nullptr);
}

/**
 * @tc.name: MemoryAdapterTest_FreeAndSetNullNormal_001
 * @tc.desc: Test FreeAndSetNull with valid pointer
 * @tc.type: FUNC
 */
HWTEST_F(MemoryAdapterTest, FreeAndSetNullNormal_001, TestSize.Level0)
{
    void *ptr = Malloc(64);
    ASSERT_NE(ptr, nullptr);
    void **ptrPtr = &ptr;
    FreeAndSetNull(ptrPtr);
    ASSERT_EQ(ptr, nullptr);
}

/**
 * @tc.name: MemoryAdapterTest_FreeAndSetNullNull_001
 * @tc.desc: Test FreeAndSetNull with null pointer-to-pointer, should not crash
 * @tc.type: FUNC
 */
HWTEST_F(MemoryAdapterTest, FreeAndSetNullNull_001, TestSize.Level0)
{
    FreeAndSetNull(nullptr);
    void *ptr = nullptr;
    void **ptrPtr = &ptr;
    FreeAndSetNull(ptrPtr);
    ASSERT_EQ(ptr, nullptr);
}

/**
 * @tc.name: MemoryAdapterTest_MallocAndFreeMultiple_001
 * @tc.desc: Test multiple Malloc and Free operations
 * @tc.type: FUNC
 */
HWTEST_F(MemoryAdapterTest, MallocAndFreeMultiple_001, TestSize.Level0)
{
    constexpr int count = 10;
    void *ptrs[count];
    for (int i = 0; i < count; ++i) {
        ptrs[i] = Malloc(64 * (i + 1));
        ASSERT_NE(ptrs[i], nullptr);
    }
    for (int i = 0; i < count; ++i) {
        Free(ptrs[i]);
    }
}

} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
