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

#include "common_define.h"

#include <gtest/gtest.h>

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

class CommonDefineTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/**
 * @tc.name: CommonDefineTest_MarkParameterUnused_001
 * @tc.desc: Test MarkParameterUnused does not crash
 * @tc.type: FUNC
 */
HWTEST_F(CommonDefineTest, MarkParameterUnused_001, TestSize.Level0)
{
    int value = 42;
    MarkParameterUnused(&value);
    MarkParameterUnused(nullptr);
}

/**
 * @tc.name: CommonDefineTest_MarkParameterUnusedBool_001
 * @tc.desc: Test MarkParameterUnusedBool does not crash
 * @tc.type: FUNC
 */
HWTEST_F(CommonDefineTest, MarkParameterUnusedBool_001, TestSize.Level0)
{
    MarkParameterUnusedBool(true);
    MarkParameterUnusedBool(false);
}

/**
 * @tc.name: CommonDefineTest_IfTrueLogError_TrueCondition_001
 * @tc.desc: Test IfTrueLogError returns true when condition is true
 * @tc.type: FUNC
 */
HWTEST_F(CommonDefineTest, IfTrueLogError_TrueCondition_001, TestSize.Level0)
{
    ASSERT_TRUE(IfTrueLogError(true, "test error message %d", 42));
}

/**
 * @tc.name: CommonDefineTest_IfTrueLogError_FalseCondition_001
 * @tc.desc: Test IfTrueLogError returns false when condition is false
 * @tc.type: FUNC
 */
HWTEST_F(CommonDefineTest, IfTrueLogError_FalseCondition_001, TestSize.Level0)
{
    ASSERT_FALSE(IfTrueLogError(false, "should not log"));
}

/**
 * @tc.name: CommonDefineTest_ResultCodeToCoAuth_Success_001
 * @tc.desc: Test ResultCodeToCoAuth with RESULT_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(CommonDefineTest, ResultCodeToCoAuth_Success_001, TestSize.Level0)
{
    ASSERT_EQ(ResultCodeToCoAuth(RESULT_SUCCESS), SUCCESS);
}

/**
 * @tc.name: CommonDefineTest_ResultCodeToCoAuth_GeneralError_001
 * @tc.desc: Test ResultCodeToCoAuth with RESULT_GENERAL_ERROR
 * @tc.type: FUNC
 */
HWTEST_F(CommonDefineTest, ResultCodeToCoAuth_GeneralError_001, TestSize.Level0)
{
    ASSERT_EQ(ResultCodeToCoAuth(RESULT_GENERAL_ERROR), GENERAL_ERROR);
}

/**
 * @tc.name: CommonDefineTest_ResultCodeToCoAuth_AllMappings_001
 * @tc.desc: Test ResultCodeToCoAuth with all defined mappings
 * @tc.type: FUNC
 */
HWTEST_F(CommonDefineTest, ResultCodeToCoAuth_AllMappings_001, TestSize.Level0)
{
    ASSERT_EQ(ResultCodeToCoAuth(RESULT_COMPARE_FAIL), FAIL);
    ASSERT_EQ(ResultCodeToCoAuth(RESULT_CANCELED), CANCELED);
    ASSERT_EQ(ResultCodeToCoAuth(RESULT_TIMEOUT), TIMEOUT);
    ASSERT_EQ(ResultCodeToCoAuth(RESULT_TYPE_NOT_SUPPORT), TYPE_NOT_SUPPORT);
    ASSERT_EQ(ResultCodeToCoAuth(RESULT_TRUST_LEVEL_NOT_SUPPORT), TRUST_LEVEL_NOT_SUPPORT);
    ASSERT_EQ(ResultCodeToCoAuth(RESULT_BUSY), BUSY);
    ASSERT_EQ(ResultCodeToCoAuth(RESULT_BAD_PARAM), INVALID_PARAMETERS);
    ASSERT_EQ(ResultCodeToCoAuth(RESULT_LOCKED), LOCKED);
    ASSERT_EQ(ResultCodeToCoAuth(RESULT_NOT_ENROLLED), NOT_ENROLLED);
    ASSERT_EQ(ResultCodeToCoAuth(RESULT_OPERATION_NOT_SUPPORT), OPERATION_NOT_SUPPORT);
}

/**
 * @tc.name: CommonDefineTest_ResultCodeToCoAuth_UnknownCode_001
 * @tc.desc: Test ResultCodeToCoAuth with unmapped code returns GENERAL_ERROR
 * @tc.type: FUNC
 */
HWTEST_F(CommonDefineTest, ResultCodeToCoAuth_UnknownCode_001, TestSize.Level0)
{
    ASSERT_EQ(ResultCodeToCoAuth(RESULT_BAD_ALLOC), GENERAL_ERROR);
    ASSERT_EQ(ResultCodeToCoAuth(RESULT_NEED_INIT), GENERAL_ERROR);
    ASSERT_EQ(ResultCodeToCoAuth(RESULT_NOT_FOUND), GENERAL_ERROR);
    ASSERT_EQ(ResultCodeToCoAuth(RESULT_REACH_LIMIT), GENERAL_ERROR);
    ASSERT_EQ(ResultCodeToCoAuth(RESULT_ALREADY_INIT), GENERAL_ERROR);
}

/**
 * @tc.name: CommonDefineTest_ResultCodeToHdfStatus_Success_001
 * @tc.desc: Test ResultCodeToHdfStatus with RESULT_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(CommonDefineTest, ResultCodeToHdfStatus_Success_001, TestSize.Level0)
{
    ASSERT_EQ(ResultCodeToHdfStatus(RESULT_SUCCESS), HDF_SUCCESS);
}

/**
 * @tc.name: CommonDefineTest_ResultCodeToHdfStatus_AllMappings_001
 * @tc.desc: Test ResultCodeToHdfStatus with all defined mappings
 * @tc.type: FUNC
 */
HWTEST_F(CommonDefineTest, ResultCodeToHdfStatus_AllMappings_001, TestSize.Level0)
{
    ASSERT_EQ(ResultCodeToHdfStatus(RESULT_GENERAL_ERROR), HDF_FAILURE);
    ASSERT_EQ(ResultCodeToHdfStatus(RESULT_TIMEOUT), HDF_ERR_TIMEOUT);
    ASSERT_EQ(ResultCodeToHdfStatus(RESULT_BUSY), HDF_ERR_DEVICE_BUSY);
    ASSERT_EQ(ResultCodeToHdfStatus(RESULT_BAD_PARAM), HDF_ERR_INVALID_PARAM);
    ASSERT_EQ(ResultCodeToHdfStatus(RESULT_OPERATION_NOT_SUPPORT), HDF_ERR_NOT_SUPPORT);
}

/**
 * @tc.name: CommonDefineTest_ResultCodeToHdfStatus_UnknownCode_001
 * @tc.desc: Test ResultCodeToHdfStatus with unmapped code returns HDF_FAILURE
 * @tc.type: FUNC
 */
HWTEST_F(CommonDefineTest, ResultCodeToHdfStatus_UnknownCode_001, TestSize.Level0)
{
    ASSERT_EQ(ResultCodeToHdfStatus(RESULT_BAD_ALLOC), HDF_FAILURE);
    ASSERT_EQ(ResultCodeToHdfStatus(RESULT_NEED_INIT), HDF_FAILURE);
    ASSERT_EQ(ResultCodeToHdfStatus(RESULT_CANCELED), HDF_FAILURE);
}

} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
