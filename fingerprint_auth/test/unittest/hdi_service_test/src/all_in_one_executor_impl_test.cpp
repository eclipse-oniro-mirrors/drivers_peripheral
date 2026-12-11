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

#include "all_in_one_executor_impl_test.h"

#include "all_in_one_executor_impl.h"
#include "iam_logger.h"

#undef LOG_TAG
#define LOG_TAG "FINGERPRINT_AUTH_HDI"

namespace OHOS {
namespace HDI {
namespace FingerprintAuth {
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
        return result_;
    }

    int32_t OnTip(int32_t tip, const std::vector<uint8_t> &extraInfo) override
    {
        IAM_LOGI("tip %{public}d extraInfo len %{public}zu", tip, extraInfo.size());
        return tip_;
    }

    int32_t OnMessage(int32_t destRole, const std::vector<uint8_t> &msg) override
    {
        IAM_LOGI("destRole %{public}d msg len %{public}zu", destRole, msg.size());
        return message_;
    }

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

void AllInOneExecutorImplTest::SetUpTestCase() {}
void AllInOneExecutorImplTest::TearDownTestCase() {}
void AllInOneExecutorImplTest::SetUp() {}
void AllInOneExecutorImplTest::TearDown() {}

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
 * @tc.desc: verify Enroll with valid callback returns RESULT_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorEnroll_002, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    constexpr uint64_t scheduleId = 100;
    std::vector<uint8_t> extraInfo;
    auto callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(executor.Enroll(scheduleId, extraInfo, callback), RESULT_SUCCESS);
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
    constexpr bool endAfterFirstFail = true;
    std::vector<uint8_t> extraInfo;
    EXPECT_EQ(executor.Authenticate(scheduleId, templateIdList, endAfterFirstFail, extraInfo, nullptr),
        HDF_ERR_INVALID_PARAM);
}

/**
 * @tc.name: AllInOneExecutorAuthenticate_002
 * @tc.desc: verify Authenticate with valid callback returns RESULT_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorAuthenticate_002, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    constexpr uint64_t scheduleId = 200;
    std::vector<uint64_t> templateIdList = {1, 2, 3};
    constexpr bool endAfterFirstFail = true;
    std::vector<uint8_t> extraInfo;
    auto callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(executor.Authenticate(scheduleId, templateIdList, endAfterFirstFail, extraInfo, callback),
        RESULT_SUCCESS);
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
 * @tc.desc: verify Identify with valid callback returns RESULT_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorIdentify_002, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    constexpr uint64_t scheduleId = 300;
    std::vector<uint8_t> extraInfo;
    auto callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(executor.Identify(scheduleId, extraInfo, callback), RESULT_SUCCESS);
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
 * @tc.desc: verify SendMessage always returns RESULT_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorSendMessage_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    constexpr uint64_t scheduleId = 400;
    constexpr int32_t srcRole = 1;
    std::vector<uint8_t> msg = {0x01, 0x02, 0x03};
    EXPECT_EQ(executor.SendMessage(scheduleId, srcRole, msg), RESULT_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorSendMessage_002
 * @tc.desc: verify SendMessage with empty msg returns RESULT_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorSendMessage_002, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    constexpr uint64_t scheduleId = 0;
    constexpr int32_t srcRole = 0;
    std::vector<uint8_t> msg;
    EXPECT_EQ(executor.SendMessage(scheduleId, srcRole, msg), RESULT_SUCCESS);
}

/**
 * @tc.name: AllInOneExecutorDelete_001
 * @tc.desc: verify Delete with empty template list
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorDelete_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList;
    executor.Delete(templateIdList);
}

/**
 * @tc.name: AllInOneExecutorDelete_002
 * @tc.desc: verify Delete with non-empty template list
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorDelete_002, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList = {10, 20, 30};
    executor.Delete(templateIdList);
}

/**
 * @tc.name: AllInOneExecutorCancel_001
 * @tc.desc: verify Cancel with scheduleId
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorCancel_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    constexpr uint64_t scheduleId = 500;
    executor.Cancel(scheduleId);
}

/**
 * @tc.name: AllInOneExecutorGetProperty_001
 * @tc.desc: verify GetProperty with empty lists
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorGetProperty_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList;
    std::vector<int32_t> propertyTypes;
    Property property;
    executor.GetProperty(templateIdList, propertyTypes, property);
}

/**
 * @tc.name: AllInOneExecutorSetCachedTemplates_001
 * @tc.desc: verify SetCachedTemplates with empty list
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorSetCachedTemplates_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList;
    executor.SetCachedTemplates(templateIdList);
}

/**
 * @tc.name: AllInOneExecutorSetCachedTemplates_002
 * @tc.desc: verify SetCachedTemplates with non-empty list
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorSetCachedTemplates_002, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList = {100, 200, 300};
    executor.SetCachedTemplates(templateIdList);
}

/**
 * @tc.name: AllInOneExecutorRegisterSaCommandCallback_001
 * @tc.desc: verify RegisterSaCommandCallback with valid callback
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorRegisterSaCommandCallback_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    auto callback = CreateDummySaCallback();
    ASSERT_NE(callback, nullptr);
    executor.RegisterSaCommandCallback(callback);
}

/**
 * @tc.name: AllInOneExecutorRegisterSaCommandCallback_002
 * @tc.desc: verify RegisterSaCommandCallback with null callback
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorRegisterSaCommandCallback_002, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    executor.RegisterSaCommandCallback(nullptr);
}

/**
 * @tc.name: AllInOneExecutorGetExecutorInfo_001
 * @tc.desc: verify GetExecutorInfo
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorGetExecutorInfo_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    ExecutorInfo executorInfo;
    executor.GetExecutorInfo(executorInfo);
}

/**
 * @tc.name: AllInOneExecutorOnRegisterFinish_001
 * @tc.desc: verify OnRegisterFinish with empty lists
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorOnRegisterFinish_001, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList;
    std::vector<uint8_t> frameworkPublicKey;
    std::vector<uint8_t> extraInfo;
    executor.OnRegisterFinish(templateIdList, frameworkPublicKey, extraInfo);
}

/**
 * @tc.name: AllInOneExecutorOnRegisterFinish_002
 * @tc.desc: verify OnRegisterFinish with non-empty lists
 * @tc.type: FUNC
 */
HWTEST_F(AllInOneExecutorImplTest, AllInOneExecutorOnRegisterFinish_002, TestSize.Level0)
{
    AllInOneExecutorImpl executor;
    std::vector<uint64_t> templateIdList = {1, 2, 3};
    std::vector<uint8_t> frameworkPublicKey = {0xAA, 0xBB, 0xCC};
    std::vector<uint8_t> extraInfo = {0x01, 0x02};
    executor.OnRegisterFinish(templateIdList, frameworkPublicKey, extraInfo);
}
} // namespace FingerprintAuth
} // namespace HDI
} // namespace OHOS
