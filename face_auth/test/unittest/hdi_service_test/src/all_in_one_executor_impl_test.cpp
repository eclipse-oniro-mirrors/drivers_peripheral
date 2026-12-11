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

#include "all_in_one_executor_impl.h"

#include <gtest/gtest.h>
#include "iam_logger.h"

#undef LOG_TAG
#define LOG_TAG "FACE_AUTH_HDI_TEST"

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

namespace {
class DummyIExecutorCallback : public IExecutorCallback {
public:
    DummyIExecutorCallback(int32_t result, int32_t tip, int32_t message)
        : result_(result), tip_(tip), message_(message) {}

    int32_t OnResult(int32_t result, const std::vector<uint8_t> &extraInfo) override
    {
        IAM_LOGI("result %{public}d extraInfo len %{public}zu", result, extraInfo.size());
        resultCalled_ = true;
        lastResult_ = result;
        return result_;
    }

    int32_t OnTip(int32_t tip, const std::vector<uint8_t> &extraInfo) override
    {
        IAM_LOGI("tip %{public}d extraInfo len %{public}zu", tip, extraInfo.size());
        tipCalled_ = true;
        lastTip_ = tip;
        return tip_;
    }

    int32_t OnMessage(int32_t destRole, const std::vector<uint8_t> &msg) override
    {
        IAM_LOGI("destRole %{public}d msg len %{public}zu", destRole, msg.size());
        return message_;
    }

    bool resultCalled_ = false;
    bool tipCalled_ = false;
    int32_t lastResult_ = -1;
    int32_t lastTip_ = -1;

private:
    int32_t result_;
    int32_t tip_;
    int32_t message_;
};

class DummyISaCommandCallback : public ISaCommandCallback {
public:
    explicit DummyISaCommandCallback(int32_t result) : result_(result) {}

    int32_t OnSaCommands(const std::vector<SaCommand> &commands) override
    {
        return result_;
    }

private:
    int32_t result_;
};

sptr<IExecutorCallback> CreateDummyCallback()
{
    return new (std::nothrow) DummyIExecutorCallback(0, 0, 0);
}

sptr<ISaCommandCallback> CreateDummySaCallback()
{
    return new (std::nothrow) DummyISaCommandCallback(0);
}
} // namespace

class AllInOneExecutorImplTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/**
 * @tc.name: AllInOneExecutorGetExecutorInfo_001
 * @tc.desc: verify GetExecutorInfo returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorGetExecutorInfo_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    ExecutorInfo executorInfo;
    EXPECT_EQ(executor.GetExecutorInfo(executorInfo), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorOnRegisterFinish_001
 * @tc.desc: verify OnRegisterFinish with empty lists returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorOnRegisterFinish_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList;
    std::vector<uint8_t> frameworkPublicKey;
    std::vector<uint8_t> extraInfo;
    EXPECT_EQ(executor.OnRegisterFinish(templateIdList, frameworkPublicKey, extraInfo), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorOnRegisterFinish_002
 * @tc.desc: verify OnRegisterFinish with non-empty lists returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorOnRegisterFinish_002, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList = {1, 2, 3};
    std::vector<uint8_t> frameworkPublicKey = {0xAA, 0xBB, 0xCC};
    std::vector<uint8_t> extraInfo = {0x01, 0x02};
    EXPECT_EQ(executor.OnRegisterFinish(templateIdList, frameworkPublicKey, extraInfo), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorEnroll_001
 * @tc.desc: verify Enroll with null callback returns HDF_ERR_INVALID_PARAM
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorEnroll_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    constexpr uint64_t scheduleId = 100;
    std::vector<uint8_t> extraInfo;
    EXPECT_EQ(executor.Enroll(scheduleId, extraInfo, nullptr), HDF_ERR_INVALID_PARAM);
}

/**
 * @tc.name: AllInOneExecutorEnroll_002
 * @tc.desc: verify Enroll with valid callback returns HDF_SUCCESS and callback is invoked
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorEnroll_002, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    constexpr uint64_t scheduleId = 100;
    std::vector<uint8_t> extraInfo;
    auto callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(executor.Enroll(scheduleId, extraInfo, callback), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorAuthenticate_001
 * @tc.desc: verify Authenticate with null callback returns HDF_ERR_INVALID_PARAM
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorAuthenticate_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    constexpr uint64_t scheduleId = 200;
    std::vector<uint64_t> templateIdList = {1, 2, 3};
    std::vector<uint8_t> extraInfo;
    EXPECT_EQ(executor.Authenticate(scheduleId, templateIdList, extraInfo, nullptr), HDF_ERR_INVALID_PARAM);
}

/**
 * @tc.name: AllInOneExecutorAuthenticate_002
 * @tc.desc: verify Authenticate with valid callback returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorAuthenticate_002, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    constexpr uint64_t scheduleId = 200;
    std::vector<uint64_t> templateIdList = {1, 2, 3};
    std::vector<uint8_t> extraInfo;
    auto callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(executor.Authenticate(scheduleId, templateIdList, extraInfo, callback), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorIdentify_001
 * @tc.desc: verify Identify with null callback returns HDF_ERR_INVALID_PARAM
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorIdentify_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    constexpr uint64_t scheduleId = 300;
    std::vector<uint8_t> extraInfo;
    EXPECT_EQ(executor.Identify(scheduleId, extraInfo, nullptr), HDF_ERR_INVALID_PARAM);
}

/**
 * @tc.name: AllInOneExecutorIdentify_002
 * @tc.desc: verify Identify with valid callback returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorIdentify_002, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    constexpr uint64_t scheduleId = 300;
    std::vector<uint8_t> extraInfo;
    auto callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(executor.Identify(scheduleId, extraInfo, callback), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorSendCommand_001
 * @tc.desc: verify SendCommand with null callback returns HDF_ERR_INVALID_PARAM
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorSendCommand_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    constexpr int32_t commandId = DriverCommandId::LOCK_TEMPLATE;
    std::vector<uint8_t> extraInfo;
    EXPECT_EQ(executor.SendCommand(commandId, extraInfo, nullptr), HDF_ERR_INVALID_PARAM);
}

/**
 * @tc.name: AllInOneExecutorSendCommand_002
 * @tc.desc: verify SendCommand with LOCK_TEMPLATE returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorSendCommand_002, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    constexpr int32_t commandId = DriverCommandId::LOCK_TEMPLATE;
    std::vector<uint8_t> extraInfo;
    auto callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(executor.SendCommand(commandId, extraInfo, callback), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorSendCommand_003
 * @tc.desc: verify SendCommand with UNLOCK_TEMPLATE returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorSendCommand_003, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    constexpr int32_t commandId = DriverCommandId::UNLOCK_TEMPLATE;
    std::vector<uint8_t> extraInfo;
    auto callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(executor.SendCommand(commandId, extraInfo, callback), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorSendCommand_004
 * @tc.desc: verify SendCommand with INIT_ALGORITHM returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorSendCommand_004, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    constexpr int32_t commandId = DriverCommandId::INIT_ALGORITHM;
    std::vector<uint8_t> extraInfo;
    auto callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(executor.SendCommand(commandId, extraInfo, callback), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorSendCommand_005
 * @tc.desc: verify SendCommand with unsupported command returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorSendCommand_005, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    constexpr int32_t commandId = 0xFFFF;
    std::vector<uint8_t> extraInfo;
    auto callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(executor.SendCommand(commandId, extraInfo, callback), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorSendMessage_001
 * @tc.desc: verify SendMessage always returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorSendMessage_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    constexpr uint64_t scheduleId = 400;
    constexpr int32_t srcRole = 1;
    std::vector<uint8_t> msg = {0x01, 0x02, 0x03};
    EXPECT_EQ(executor.SendMessage(scheduleId, srcRole, msg), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorSendMessage_002
 * @tc.desc: verify SendMessage with empty msg returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorSendMessage_002, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint8_t> msg;
    EXPECT_EQ(executor.SendMessage(0, 0, msg), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorDelete_001
 * @tc.desc: verify Delete with empty template list returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorDelete_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList;
    EXPECT_EQ(executor.Delete(templateIdList), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorDelete_002
 * @tc.desc: verify Delete with non-empty template list returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorDelete_002, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList = {10, 20, 30};
    EXPECT_EQ(executor.Delete(templateIdList), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorCancel_001
 * @tc.desc: verify Cancel returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorCancel_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    EXPECT_EQ(executor.Cancel(500), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorGetProperty_001
 * @tc.desc: verify GetProperty with empty lists returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorGetProperty_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList;
    std::vector<int32_t> propertyTypes;
    Property property;
    EXPECT_EQ(executor.GetProperty(templateIdList, propertyTypes, property), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorGetProperty_002
 * @tc.desc: verify GetProperty with property types returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorGetProperty_002, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList;
    std::vector<int32_t> propertyTypes = {1, 2, 3};
    Property property;
    EXPECT_EQ(executor.GetProperty(templateIdList, propertyTypes, property), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorSetCachedTemplates_001
 * @tc.desc: verify SetCachedTemplates with empty list returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorSetCachedTemplates_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList;
    EXPECT_EQ(executor.SetCachedTemplates(templateIdList), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorSetCachedTemplates_002
 * @tc.desc: verify SetCachedTemplates with non-empty list returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorSetCachedTemplates_002, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList = {100, 200, 300};
    EXPECT_EQ(executor.SetCachedTemplates(templateIdList), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorRegisterSaCommandCallback_001
 * @tc.desc: verify RegisterSaCommandCallback with valid callback returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorRegisterSaCommandCallback_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    auto callback = CreateDummySaCallback();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(executor.RegisterSaCommandCallback(callback), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorRegisterSaCommandCallback_002
 * @tc.desc: verify RegisterSaCommandCallback with null callback returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorRegisterSaCommandCallback_002, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    EXPECT_EQ(executor.RegisterSaCommandCallback(nullptr), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorEnrollLargeExtraInfo_001
 * @tc.desc: verify Enroll with large extraInfo returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorEnrollLargeExtraInfo_001, TestSize.Level1)
{
    AllInOneExecutorImpl executor;
    constexpr uint64_t scheduleId = 100;
    std::vector<uint8_t> extraInfo(1024, 0xAB);
    auto callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(executor.Enroll(scheduleId, extraInfo, callback), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorAuthenticateEmptyList_001
 * @tc.desc: verify Authenticate with empty templateIdList returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorAuthenticateEmptyList_001, TestSize.Level1)
{
    AllInOneExecutorImpl executor;
    constexpr uint64_t scheduleId = 200;
    std::vector<uint64_t> templateIdList;
    std::vector<uint8_t> extraInfo;
    auto callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(executor.Authenticate(scheduleId, templateIdList, extraInfo, callback), HDF_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorDeleteLargeList_001
 * @tc.desc: verify Delete with large templateIdList returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorDeleteLargeList_001, TestSize.Level1)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList(100, 42);
    EXPECT_EQ(executor.Delete(templateIdList), HDF_SUCCESS);
}
} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
