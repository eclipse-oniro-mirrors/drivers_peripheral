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

#include "fingerprint_auth_interface_service_test.h"

#include "common_define.h"
#include "fingerprint_auth_interface_service.h"
#include "iam_logger.h"

#undef LOG_TAG
#define LOG_TAG "FINGERPRINT_AUTH_HDI"

namespace OHOS {
namespace HDI {
namespace FingerprintAuth {
using namespace testing;
using namespace testing::ext;

void FingerprintAuthInterfaceServiceTest::SetUpTestCase() {}
void FingerprintAuthInterfaceServiceTest::TearDownTestCase() {}
void FingerprintAuthInterfaceServiceTest::SetUp() {}
void FingerprintAuthInterfaceServiceTest::TearDown() {}

/**
 * @tc.name: FingerprintAuthInterfaceServiceGetExecutorList_001
 * @tc.desc: verify GetExecutorList returns executors
 * @tc.type: FUNC
 */
HWTEST_F(FingerprintAuthInterfaceServiceTest, FingerprintAuthInterfaceServiceGetExecutorList_001, TestSize.Level0)
{
    auto service = std::make_shared<FingerprintAuthInterfaceService>();
    ASSERT_NE(service, nullptr);

    std::vector<sptr<IAllInOneExecutor>> executorList;
    EXPECT_EQ(service->GetExecutorList(executorList), HDF_SUCCESS);
}

/**
 * @tc.name: FingerprintAuthInterfaceServiceGetExecutorList_002
 * @tc.desc: verify GetExecutorList returns non-empty list
 * @tc.type: FUNC
 */
HWTEST_F(FingerprintAuthInterfaceServiceTest, FingerprintAuthInterfaceServiceGetExecutorList_002, TestSize.Level0)
{
    auto service = std::make_shared<FingerprintAuthInterfaceService>();
    ASSERT_NE(service, nullptr);

    std::vector<sptr<IAllInOneExecutor>> executorList;
    EXPECT_EQ(service->GetExecutorList(executorList), HDF_SUCCESS);
    EXPECT_FALSE(executorList.empty());
}

/**
 * @tc.name: FingerprintAuthInterfaceServiceGetExecutorList_003
 * @tc.desc: verify GetExecutorList can be called multiple times
 * @tc.type: FUNC
 */
HWTEST_F(FingerprintAuthInterfaceServiceTest, FingerprintAuthInterfaceServiceGetExecutorList_003, TestSize.Level0)
{
    auto service = std::make_shared<FingerprintAuthInterfaceService>();
    ASSERT_NE(service, nullptr);

    std::vector<sptr<IAllInOneExecutor>> executorList1;
    EXPECT_EQ(service->GetExecutorList(executorList1), HDF_SUCCESS);
    auto size1 = executorList1.size();

    std::vector<sptr<IAllInOneExecutor>> executorList2;
    EXPECT_EQ(service->GetExecutorList(executorList2), HDF_SUCCESS);
    EXPECT_EQ(executorList2.size(), size1);
}

/**
 * @tc.name: FingerprintAuthInterfaceServiceGetExecutorList_004
 * @tc.desc: verify executor from GetExecutorList can be used
 * @tc.type: FUNC
 */
HWTEST_F(FingerprintAuthInterfaceServiceTest, FingerprintAuthInterfaceServiceGetExecutorList_004, TestSize.Level0)
{
    auto service = std::make_shared<FingerprintAuthInterfaceService>();
    ASSERT_NE(service, nullptr);

    std::vector<sptr<IAllInOneExecutor>> executorList;
    EXPECT_EQ(service->GetExecutorList(executorList), HDF_SUCCESS);
    ASSERT_FALSE(executorList.empty());
    ASSERT_NE(executorList[0], nullptr);

    ExecutorInfo executorInfo;
    executorList[0]->GetExecutorInfo(executorInfo);
}

/**
 * @tc.name: FingerprintAuthInterfaceServiceGetExecutorList_005
 * @tc.desc: verify executor SendMessage returns success
 * @tc.type: FUNC
 */
HWTEST_F(FingerprintAuthInterfaceServiceTest, FingerprintAuthInterfaceServiceGetExecutorList_005, TestSize.Level0)
{
    auto service = std::make_shared<FingerprintAuthInterfaceService>();
    ASSERT_NE(service, nullptr);

    std::vector<sptr<IAllInOneExecutor>> executorList;
    EXPECT_EQ(service->GetExecutorList(executorList), HDF_SUCCESS);
    ASSERT_FALSE(executorList.empty());

    constexpr uint64_t scheduleId = 600;
    constexpr int32_t srcRole = 1;
    std::vector<uint8_t> msg = {0x01, 0x02};
    EXPECT_EQ(executorList[0]->SendMessage(scheduleId, srcRole, msg), RESULT_SUCCESS);
}
} // namespace FingerprintAuth
} // namespace HDI
} // namespace OHOS
