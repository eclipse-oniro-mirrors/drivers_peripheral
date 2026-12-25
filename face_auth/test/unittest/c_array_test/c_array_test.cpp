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

#include "c_array.h"

#include <gtest/gtest.h>
#include <cstring>
#include <vector>

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

class CArrayTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/* ==================== Uint8Array Init/Valid/Empty Tests ==================== */

/**
 * @tc.name: CArrayTest_InitUint8Array_001
 * @tc.desc: Test InitUint8Array sets all fields to zero/null
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, InitUint8Array_001, TestSize.Level0)
{
    Uint8Array array;
    array.data = reinterpret_cast<uint8_t *>(0xDEAD);
    array.contentSize = 999;
    array.maxSize = 999;
    InitUint8Array(&array);
    ASSERT_EQ(array.data, nullptr);
    ASSERT_EQ(array.contentSize, 0u);
    ASSERT_EQ(array.maxSize, 0u);
}

/**
 * @tc.name: CArrayTest_InitUint8ArrayNull_001
 * @tc.desc: Test InitUint8Array with null, should not crash
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, InitUint8ArrayNull_001, TestSize.Level0)
{
    InitUint8Array(nullptr);
}

/**
 * @tc.name: CArrayTest_IsValidUint8Array_001
 * @tc.desc: Test IsValidUint8Array with various states
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, IsValidUint8Array_001, TestSize.Level0)
{
    ASSERT_FALSE(IsValidUint8Array(nullptr));

    Uint8Array array;
    InitUint8Array(&array);
    /* data=null, maxSize=0 => valid */
    ASSERT_TRUE(IsValidUint8Array(&array));

    array.data = reinterpret_cast<uint8_t *>(0xDEAD);
    array.maxSize = 0;
    /* data!=null, maxSize=0 => invalid */
    ASSERT_FALSE(IsValidUint8Array(&array));

    array.data = nullptr;
    array.maxSize = 10;
    /* data=null, maxSize!=0 => invalid */
    ASSERT_FALSE(IsValidUint8Array(&array));

    array.data = reinterpret_cast<uint8_t *>(0xDEAD);
    array.maxSize = 10;
    /* data!=null, maxSize!=0 => valid */
    ASSERT_TRUE(IsValidUint8Array(&array));
}

/**
 * @tc.name: CArrayTest_IsEmptyUint8Array_001
 * @tc.desc: Test IsEmptyUint8Array
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, IsEmptyUint8Array_001, TestSize.Level0)
{
    ASSERT_FALSE(IsEmptyUint8Array(nullptr));

    Uint8Array array;
    InitUint8Array(&array);
    /* empty (data=null, maxSize=0, contentSize=0) */
    ASSERT_TRUE(IsEmptyUint8Array(&array));
}

/* ==================== Uint8Array New/Copy/Move/Delete Tests ==================== */

/**
 * @tc.name: CArrayTest_NewUint8ArrayBySize_001
 * @tc.desc: Test NewUint8ArrayBySize with normal size
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, NewUint8ArrayBySize_001, TestSize.Level0)
{
    Uint8Array *array = NewUint8ArrayBySize(128);
    ASSERT_NE(array, nullptr);
    ASSERT_NE(array->data, nullptr);
    ASSERT_EQ(array->maxSize, 128u);
    ASSERT_EQ(array->contentSize, 0u);
    DeleteUint8Array(&array);
    ASSERT_EQ(array, nullptr);
}

/**
 * @tc.name: CArrayTest_NewUint8ArrayBySizeZero_001
 * @tc.desc: Test NewUint8ArrayBySize with size 0, creates empty array
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, NewUint8ArrayBySizeZero_001, TestSize.Level0)
{
    Uint8Array *array = NewUint8ArrayBySize(0);
    ASSERT_NE(array, nullptr);
    ASSERT_EQ(array->data, nullptr);
    ASSERT_EQ(array->maxSize, 0u);
    ASSERT_EQ(array->contentSize, 0u);
    DeleteUint8Array(&array);
}

/**
 * @tc.name: CArrayTest_NewUint8ArrayByData_001
 * @tc.desc: Test NewUint8ArrayByData with valid data
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, NewUint8ArrayByData_001, TestSize.Level0)
{
    std::vector<uint8_t> srcData = {1, 2, 3, 4, 5};
    Uint8Array *array = NewUint8ArrayByData(srcData.data(), static_cast<uint32_t>(srcData.size()));
    ASSERT_NE(array, nullptr);
    ASSERT_EQ(array->contentSize, static_cast<uint32_t>(srcData.size()));
    ASSERT_EQ(array->maxSize, static_cast<uint32_t>(srcData.size()));
    for (uint32_t i = 0; i < srcData.size(); ++i) {
        ASSERT_EQ(array->data[i], srcData[i]);
    }
    DeleteUint8Array(&array);
}

/**
 * @tc.name: CArrayTest_NewUint8ArrayByDataNull_001
 * @tc.desc: Test NewUint8ArrayByData with null data and non-zero len
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, NewUint8ArrayByDataNull_001, TestSize.Level0)
{
    Uint8Array *array = NewUint8ArrayByData(nullptr, 10);
    ASSERT_EQ(array, nullptr);
}

/**
 * @tc.name: CArrayTest_NewUint8ArrayByDataZeroLen_001
 * @tc.desc: Test NewUint8ArrayByData with null data and zero len
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, NewUint8ArrayByDataZeroLen_001, TestSize.Level0)
{
    Uint8Array *array = NewUint8ArrayByData(nullptr, 0);
    ASSERT_NE(array, nullptr);
    ASSERT_EQ(array->data, nullptr);
    ASSERT_EQ(array->contentSize, 0u);
    DeleteUint8Array(&array);
}

/**
 * @tc.name: CArrayTest_CopyUint8Array_001
 * @tc.desc: Test CopyUint8Array normal copy
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, CopyUint8Array_001, TestSize.Level0)
{
    std::vector<uint8_t> srcData = {10, 20, 30, 40};
    Uint8Array *src = NewUint8ArrayByData(srcData.data(), static_cast<uint32_t>(srcData.size()));
    ASSERT_NE(src, nullptr);

    Uint8Array dst;
    InitUint8Array(&dst);
    ASSERT_TRUE(CopyUint8Array(*src, &dst));
    ASSERT_EQ(dst.contentSize, src->contentSize);
    for (uint32_t i = 0; i < src->contentSize; ++i) {
        ASSERT_EQ(dst.data[i], src->data[i]);
    }

    ClearUint8Array(&dst);
    DeleteUint8Array(&src);
}

/**
 * @tc.name: CArrayTest_CopyUint8ArrayNullDst_001
 * @tc.desc: Test CopyUint8Array with null dst
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, CopyUint8ArrayNullDst_001, TestSize.Level0)
{
    Uint8Array src;
    InitUint8Array(&src);
    ASSERT_FALSE(CopyUint8Array(src, nullptr));
}

/**
 * @tc.name: CArrayTest_CopyUint8ArrayEmptySrc_001
 * @tc.desc: Test CopyUint8Array with empty src (data=null, contentSize=0)
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, CopyUint8ArrayEmptySrc_001, TestSize.Level0)
{
    Uint8Array src;
    InitUint8Array(&src);
    Uint8Array dst;
    InitUint8Array(&dst);
    ASSERT_TRUE(CopyUint8Array(src, &dst));
    ASSERT_EQ(dst.contentSize, 0u);
}

/**
 * @tc.name: CArrayTest_MoveUint8Array_001
 * @tc.desc: Test MoveUint8Array transfers ownership
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, MoveUint8Array_001, TestSize.Level0)
{
    std::vector<uint8_t> srcData = {5, 10, 15};
    Uint8Array *src = NewUint8ArrayByData(srcData.data(), static_cast<uint32_t>(srcData.size()));
    ASSERT_NE(src, nullptr);
    uint8_t *origData = src->data;

    Uint8Array dst;
    InitUint8Array(&dst);
    ASSERT_TRUE(MoveUint8Array(src, &dst));

    ASSERT_EQ(dst.data, origData);
    ASSERT_EQ(dst.contentSize, static_cast<uint32_t>(srcData.size()));
    ASSERT_EQ(src->data, nullptr);
    ASSERT_EQ(src->contentSize, 0u);
    ASSERT_EQ(src->maxSize, 0u);

    DeleteUint8Array(&src);
    ClearUint8Array(&dst);
}

/**
 * @tc.name: CArrayTest_MoveUint8ArrayNull_001
 * @tc.desc: Test MoveUint8Array with null params
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, MoveUint8ArrayNull_001, TestSize.Level0)
{
    Uint8Array array;
    InitUint8Array(&array);
    ASSERT_FALSE(MoveUint8Array(nullptr, &array));
    ASSERT_FALSE(MoveUint8Array(&array, nullptr));
}

/**
 * @tc.name: CArrayTest_DeleteUint8ArrayNull_001
 * @tc.desc: Test DeleteUint8Array with null, should not crash
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, DeleteUint8ArrayNull_001, TestSize.Level0)
{
    DeleteUint8Array(nullptr);
    Uint8Array *nullArr = nullptr;
    DeleteUint8Array(&nullArr);
}

/**
 * @tc.name: CArrayTest_ClearUint8ArrayNull_001
 * @tc.desc: Test ClearUint8Array with null, should not crash
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, ClearUint8ArrayNull_001, TestSize.Level0)
{
    ClearUint8Array(nullptr);
}

/* ==================== Uint64Array Tests ==================== */

/**
 * @tc.name: CArrayTest_InitUint64Array_001
 * @tc.desc: Test InitUint64Array
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, InitUint64Array_001, TestSize.Level0)
{
    Uint64Array array;
    array.data = reinterpret_cast<uint64_t *>(0xDEAD);
    array.contentSize = 999;
    array.maxSize = 999;
    InitUint64Array(&array);
    ASSERT_EQ(array.data, nullptr);
    ASSERT_EQ(array.contentSize, 0u);
    ASSERT_EQ(array.maxSize, 0u);
}

/**
 * @tc.name: CArrayTest_InitUint64ArrayNull_001
 * @tc.desc: Test InitUint64Array with null
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, InitUint64ArrayNull_001, TestSize.Level0)
{
    InitUint64Array(nullptr);
}

/**
 * @tc.name: CArrayTest_IsValidUint64Array_001
 * @tc.desc: Test IsValidUint64Array
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, IsValidUint64Array_001, TestSize.Level0)
{
    ASSERT_FALSE(IsValidUint64Array(nullptr));

    Uint64Array array;
    InitUint64Array(&array);
    ASSERT_TRUE(IsValidUint64Array(&array));

    array.data = reinterpret_cast<uint64_t *>(0xDEAD);
    array.maxSize = 0;
    ASSERT_FALSE(IsValidUint64Array(&array));
}

/**
 * @tc.name: CArrayTest_IsEmptyUint64Array_001
 * @tc.desc: Test IsEmptyUint64Array
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, IsEmptyUint64Array_001, TestSize.Level0)
{
    ASSERT_FALSE(IsEmptyUint64Array(nullptr));

    Uint64Array array;
    InitUint64Array(&array);
    ASSERT_TRUE(IsEmptyUint64Array(&array));
}

/**
 * @tc.name: CArrayTest_NewUint64ArrayBySize_001
 * @tc.desc: Test NewUint64ArrayBySize with normal size
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, NewUint64ArrayBySize_001, TestSize.Level0)
{
    Uint64Array *array = NewUint64ArrayBySize(10);
    ASSERT_NE(array, nullptr);
    ASSERT_NE(array->data, nullptr);
    ASSERT_EQ(array->maxSize, 10u);
    ASSERT_EQ(array->contentSize, 0u);
    DeleteUint64Array(&array);
    ASSERT_EQ(array, nullptr);
}

/**
 * @tc.name: CArrayTest_NewUint64ArrayBySizeZero_001
 * @tc.desc: Test NewUint64ArrayBySize with size 0
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, NewUint64ArrayBySizeZero_001, TestSize.Level0)
{
    Uint64Array *array = NewUint64ArrayBySize(0);
    ASSERT_NE(array, nullptr);
    ASSERT_EQ(array->data, nullptr);
    ASSERT_EQ(array->maxSize, 0u);
    DeleteUint64Array(&array);
}

/**
 * @tc.name: CArrayTest_NewUint64ArrayByData_001
 * @tc.desc: Test NewUint64ArrayByData with valid data
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, NewUint64ArrayByData_001, TestSize.Level0)
{
    std::vector<uint64_t> srcData = {100, 200, 300};
    Uint64Array *array = NewUint64ArrayByData(srcData.data(), static_cast<uint32_t>(srcData.size()));
    ASSERT_NE(array, nullptr);
    ASSERT_EQ(array->contentSize, static_cast<uint32_t>(srcData.size()));
    for (uint32_t i = 0; i < srcData.size(); ++i) {
        ASSERT_EQ(array->data[i], srcData[i]);
    }
    DeleteUint64Array(&array);
}

/**
 * @tc.name: CArrayTest_NewUint64ArrayByDataNull_001
 * @tc.desc: Test NewUint64ArrayByData with null data and non-zero len
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, NewUint64ArrayByDataNull_001, TestSize.Level0)
{
    Uint64Array *array = NewUint64ArrayByData(nullptr, 5);
    ASSERT_EQ(array, nullptr);
}

/**
 * @tc.name: CArrayTest_CopyUint64Array_001
 * @tc.desc: Test CopyUint64Array
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, CopyUint64Array_001, TestSize.Level0)
{
    std::vector<uint64_t> srcData = {1000, 2000, 3000};
    Uint64Array *src = NewUint64ArrayByData(srcData.data(), static_cast<uint32_t>(srcData.size()));
    ASSERT_NE(src, nullptr);

    Uint64Array dst;
    InitUint64Array(&dst);
    ASSERT_TRUE(CopyUint64Array(*src, &dst));
    ASSERT_EQ(dst.contentSize, src->contentSize);
    for (uint32_t i = 0; i < src->contentSize; ++i) {
        ASSERT_EQ(dst.data[i], src->data[i]);
    }

    ClearUint64Array(&dst);
    DeleteUint64Array(&src);
}

/**
 * @tc.name: CArrayTest_CopyUint64ArrayNullDst_001
 * @tc.desc: Test CopyUint64Array with null dst
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, CopyUint64ArrayNullDst_001, TestSize.Level0)
{
    Uint64Array src;
    InitUint64Array(&src);
    ASSERT_FALSE(CopyUint64Array(src, nullptr));
}

/**
 * @tc.name: CArrayTest_MoveUint64Array_001
 * @tc.desc: Test MoveUint64Array
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, MoveUint64Array_001, TestSize.Level0)
{
    std::vector<uint64_t> srcData = {11, 22, 33};
    Uint64Array *src = NewUint64ArrayByData(srcData.data(), static_cast<uint32_t>(srcData.size()));
    ASSERT_NE(src, nullptr);
    uint64_t *origData = src->data;

    Uint64Array dst;
    InitUint64Array(&dst);
    ASSERT_TRUE(MoveUint64Array(src, &dst));

    ASSERT_EQ(dst.data, origData);
    ASSERT_EQ(dst.contentSize, static_cast<uint32_t>(srcData.size()));
    ASSERT_EQ(src->data, nullptr);
    ASSERT_EQ(src->contentSize, 0u);

    DeleteUint64Array(&src);
    ClearUint64Array(&dst);
}

/**
 * @tc.name: CArrayTest_MoveUint64ArrayNull_001
 * @tc.desc: Test MoveUint64Array with null params
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, MoveUint64ArrayNull_001, TestSize.Level0)
{
    Uint64Array array;
    InitUint64Array(&array);
    ASSERT_FALSE(MoveUint64Array(nullptr, &array));
    ASSERT_FALSE(MoveUint64Array(&array, nullptr));
}

/**
 * @tc.name: CArrayTest_DeleteUint64ArrayNull_001
 * @tc.desc: Test DeleteUint64Array with null
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, DeleteUint64ArrayNull_001, TestSize.Level0)
{
    DeleteUint64Array(nullptr);
    Uint64Array *nullArr = nullptr;
    DeleteUint64Array(&nullArr);
}

/**
 * @tc.name: CArrayTest_ClearUint64ArrayNull_001
 * @tc.desc: Test ClearUint64Array with null
 * @tc.type: FUNC
 */
HWTEST_F(CArrayTest, ClearUint64ArrayNull_001, TestSize.Level0)
{
    ClearUint64Array(nullptr);
}

} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
