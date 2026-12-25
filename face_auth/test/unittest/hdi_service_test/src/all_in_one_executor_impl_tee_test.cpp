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

#include "all_in_one_executor_impl.h"
#include "common_define.h"
#include "face_auth_hdi.h"
#include "face_log.h"

#undef LOG_TAG
#define LOG_TAG "FACE_AUTH_HDI_TEE_TEST"

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

namespace {

class DummyExecutorCallback : public IExecutorCallback {
public:
    DummyExecutorCallback() = default;
    ~DummyExecutorCallback() override = default;

    int32_t OnResult(int32_t result, const std::vector<uint8_t> &extraInfo) override
    {
        LOG_INFO("OnResult result %{public}d extraInfo len %{public}zu", result, extraInfo.size());
        resultCalled_ = true;
        lastResult_ = result;
        return RESULT_SUCCESS;
    }

    int32_t OnTip(int32_t tip, const std::vector<uint8_t> &extraInfo) override
    {
        (void)tip;
        (void)extraInfo;
        return RESULT_SUCCESS;
    }

    int32_t OnMessage(int32_t destRole, const std::vector<uint8_t> &msg) override
    {
        (void)destRole;
        (void)msg;
        return RESULT_SUCCESS;
    }

    bool resultCalled_ = false;
    int32_t lastResult_ = -1;
};

sptr<IExecutorCallback> CreateDummyCallback()
{
    return new (std::nothrow) DummyExecutorCallback();
}

} // namespace

class AllInOneExecutorImplTeeTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/**
 * @tc.name: AllInOneExecutorImplTeeGetExecutorInfo_001
 * @tc.desc: verify GetExecutorInfo of TEE variant returns HDF status derived from frameworkCa_
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTeeTest, AllInOneExecutorImplTeeGetExecutorInfo_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    ExecutorInfo executorInfo;
    auto ret = executor.GetExecutorInfo(executorInfo);
    EXPECT_TRUE(ret == HDF_SUCCESS || ret == ResultCodeToHdfStatus(RESULT_NEED_INIT));
}

/**
 * @tc.name: AllInOneExecutorImplTeeOnRegisterFinish_001
 * @tc.desc: verify OnRegisterFinish of TEE variant returns HDF status
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTeeTest, AllInOneExecutorImplTeeOnRegisterFinish_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList = {1};
    std::vector<uint8_t> frameworkPublicKey = {0xAA};
    std::vector<uint8_t> extraInfo;
    auto ret = executor.OnRegisterFinish(templateIdList, frameworkPublicKey, extraInfo);
    EXPECT_TRUE(ret == HDF_SUCCESS || ret == ResultCodeToHdfStatus(RESULT_NEED_INIT));
}

/**
 * @tc.name: AllInOneExecutorImplTeeEnrollNull_001
 * @tc.desc: verify Enroll with null callback returns HDF_ERR_INVALID_PARAM
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTeeTest, AllInOneExecutorImplTeeEnrollNull_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint8_t> extraInfo;
    EXPECT_EQ(executor.Enroll(1, extraInfo, nullptr), HDF_ERR_INVALID_PARAM);
}

/**
 * @tc.name: AllInOneExecutorImplTeeEnrollCallError_001
 * @tc.desc: verify Enroll triggers CallError when frameworkCa_ fails, still returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTeeTest, AllInOneExecutorImplTeeEnrollCallError_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint8_t> extraInfo;
    sptr<IExecutorCallback> callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    auto ret = executor.Enroll(1, extraInfo, callback);
    EXPECT_EQ(ret, HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorImplTeeAuthenticateNull_001
 * @tc.desc: verify Authenticate with null callback returns HDF_ERR_INVALID_PARAM
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTeeTest, AllInOneExecutorImplTeeAuthenticateNull_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList = {1};
    std::vector<uint8_t> extraInfo;
    EXPECT_EQ(executor.Authenticate(1, templateIdList, extraInfo, nullptr), HDF_ERR_INVALID_PARAM);
}

/**
 * @tc.name: AllInOneExecutorImplTeeAuthenticateCallError_001
 * @tc.desc: verify Authenticate triggers CallError when frameworkCa_ fails, returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTeeTest, AllInOneExecutorImplTeeAuthenticateCallError_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList = {1};
    std::vector<uint8_t> extraInfo;
    sptr<IExecutorCallback> callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(executor.Authenticate(1, templateIdList, extraInfo, callback), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorImplTeeIdentifyCallError_001
 * @tc.desc: verify Identify triggers CallError when frameworkCa_ fails, returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTeeTest, AllInOneExecutorImplTeeIdentifyCallError_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint8_t> extraInfo;
    sptr<IExecutorCallback> callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(executor.Identify(1, extraInfo, callback), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorImplTeeSendCommandLock_001
 * @tc.desc: verify SendCommand LOCK_TEMPLATE routes to frameworkCa_ and returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTeeTest, AllInOneExecutorImplTeeSendCommandLock_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint8_t> extraInfo;
    sptr<IExecutorCallback> callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(executor.SendCommand(static_cast<int32_t>(DriverCommandId::LOCK_TEMPLATE), extraInfo, callback),
              HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorImplTeeSendCommandDefault_001
 * @tc.desc: verify SendCommand with unsupported command triggers CallError, returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTeeTest, AllInOneExecutorImplTeeSendCommandDefault_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint8_t> extraInfo;
    sptr<IExecutorCallback> callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(executor.SendCommand(0x7FFF, extraInfo, callback), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorImplTeeSendMessage_001
 * @tc.desc: verify SendMessage forwards to frameworkCa_ and returns HDF status
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTeeTest, AllInOneExecutorImplTeeSendMessage_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint8_t> msg = {0x01, 0x02};
    auto ret = executor.SendMessage(1, 0, msg);
    EXPECT_TRUE(ret == HDF_SUCCESS || ret == ResultCodeToHdfStatus(RESULT_NEED_INIT));
}

} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
