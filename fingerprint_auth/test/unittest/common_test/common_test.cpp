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

#include <gtest/gtest.h>

#include "common_define.h"

namespace OHOS {
namespace HDI {
namespace FingerprintAuth {
using namespace testing;
using namespace testing::ext;

class CommonTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/**
 * @tc.name: ResultCodeToCoAuth_001
 * @tc.desc: verify ResultCodeToCoAuth with known result codes
 * @tc.type: FUNC
 */
HWTEST_F(CommonTest, ResultCodeToCoAuth_001, TestSize.Level0)
{
    EXPECT_EQ(ResultCodeToCoAuth(RESULT_SUCCESS), SUCCESS);
    EXPECT_EQ(ResultCodeToCoAuth(RESULT_COMPARE_FAIL), FAIL);
    EXPECT_EQ(ResultCodeToCoAuth(RESULT_GENERAL_ERROR), GENERAL_ERROR);
    EXPECT_EQ(ResultCodeToCoAuth(RESULT_CANCELED), CANCELED);
    EXPECT_EQ(ResultCodeToCoAuth(RESULT_TIMEOUT), TIMEOUT);
    EXPECT_EQ(ResultCodeToCoAuth(RESULT_TYPE_NOT_SUPPORT), TYPE_NOT_SUPPORT);
    EXPECT_EQ(ResultCodeToCoAuth(RESULT_TRUST_LEVEL_NOT_SUPPORT), TRUST_LEVEL_NOT_SUPPORT);
    EXPECT_EQ(ResultCodeToCoAuth(RESULT_BUSY), BUSY);
    EXPECT_EQ(ResultCodeToCoAuth(RESULT_BAD_PARAM), INVALID_PARAMETERS);
    EXPECT_EQ(ResultCodeToCoAuth(RESULT_LOCKED), LOCKED);
    EXPECT_EQ(ResultCodeToCoAuth(RESULT_NOT_ENROLLED), NOT_ENROLLED);
    EXPECT_EQ(ResultCodeToCoAuth(RESULT_OPERATION_NOT_SUPPORT), OPERATION_NOT_SUPPORT);
}

/**
 * @tc.name: ResultCodeToCoAuth_002
 * @tc.desc: verify ResultCodeToCoAuth with unknown result codes falls back to GENERAL_ERROR
 * @tc.type: FUNC
 */
HWTEST_F(CommonTest, ResultCodeToCoAuth_002, TestSize.Level0)
{
    EXPECT_EQ(ResultCodeToCoAuth(RESULT_NEED_INIT), GENERAL_ERROR);
    EXPECT_EQ(ResultCodeToCoAuth(RESULT_NOT_FOUND), GENERAL_ERROR);
    EXPECT_EQ(ResultCodeToCoAuth(RESULT_REACH_LIMIT), GENERAL_ERROR);
    EXPECT_EQ(ResultCodeToCoAuth(static_cast<ResultCode>(0xFFFF)), GENERAL_ERROR);
}

/**
 * @tc.name: ResultCodeToHdfStatus_001
 * @tc.desc: verify ResultCodeToHdfStatus with known result codes
 * @tc.type: FUNC
 */
HWTEST_F(CommonTest, ResultCodeToHdfStatus_001, TestSize.Level0)
{
    EXPECT_EQ(ResultCodeToHdfStatus(RESULT_SUCCESS), HDF_SUCCESS);
    EXPECT_EQ(ResultCodeToHdfStatus(RESULT_GENERAL_ERROR), HDF_FAILURE);
    EXPECT_EQ(ResultCodeToHdfStatus(RESULT_TIMEOUT), HDF_ERR_TIMEOUT);
    EXPECT_EQ(ResultCodeToHdfStatus(RESULT_BUSY), HDF_ERR_DEVICE_BUSY);
    EXPECT_EQ(ResultCodeToHdfStatus(RESULT_BAD_PARAM), HDF_ERR_INVALID_PARAM);
    EXPECT_EQ(ResultCodeToHdfStatus(RESULT_OPERATION_NOT_SUPPORT), HDF_ERR_NOT_SUPPORT);
}

/**
 * @tc.name: ResultCodeToHdfStatus_002
 * @tc.desc: verify ResultCodeToHdfStatus with unknown result codes falls back to HDF_FAILURE
 * @tc.type: FUNC
 */
HWTEST_F(CommonTest, ResultCodeToHdfStatus_002, TestSize.Level0)
{
    EXPECT_EQ(ResultCodeToHdfStatus(RESULT_NEED_INIT), HDF_FAILURE);
    EXPECT_EQ(ResultCodeToHdfStatus(RESULT_NOT_FOUND), HDF_FAILURE);
    EXPECT_EQ(ResultCodeToHdfStatus(RESULT_CANCELED), HDF_FAILURE);
    EXPECT_EQ(ResultCodeToHdfStatus(static_cast<ResultCode>(0xFFFF)), HDF_FAILURE);
}
} // namespace FingerprintAuth
} // namespace HDI
} // namespace OHOS
