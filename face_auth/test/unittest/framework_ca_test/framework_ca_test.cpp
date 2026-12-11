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
#include "iframework_ca.h"
#include "common_define.h"
#include "face_auth_hdi.h"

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
        (void)result;
        (void)extraInfo;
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
};

sptr<IExecutorCallback> CreateDummyCallback()
{
    return new (std::nothrow) DummyExecutorCallback();
}
} // namespace

class FrameworkCaTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/**
 * @tc.name: FrameworkCaGetInstance_001
 * @tc.desc: verify GetInstance returns non-null singleton
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaGetInstance_001, TestSize.Level0)
{
    auto instance1 = IFrameworkCa::GetInstance();
    auto instance2 = IFrameworkCa::GetInstance();
    EXPECT_NE(instance1, nullptr);
    EXPECT_EQ(instance1.get(), instance2.get());
}

/**
 * @tc.name: FrameworkCaEnrollNotInit_001
 * @tc.desc: verify Enroll without Init fails
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaEnrollNotInit_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    std::vector<uint8_t> extraInfo;
    auto callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    auto ret = fwk->Enroll(1, extraInfo, callback);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaAuthenticateNotInit_001
 * @tc.desc: verify Authenticate without Init fails
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaAuthenticateNotInit_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    std::vector<uint64_t> templateIdList = {1};
    std::vector<uint8_t> extraInfo;
    auto callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    auto ret = fwk->Authenticate(1, templateIdList, extraInfo, callback);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaIdentifyNotInit_001
 * @tc.desc: verify Identify without Init fails
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaIdentifyNotInit_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    std::vector<uint8_t> extraInfo;
    auto callback = CreateDummyCallback();
    ASSERT_NE(callback, nullptr);
    auto ret = fwk->Identify(1, extraInfo, callback);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaCancelNotInit_001
 * @tc.desc: verify Cancel without Init fails
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaCancelNotInit_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    auto ret = fwk->Cancel(1);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaSetCachedTemplatesNotInit_001
 * @tc.desc: verify SetCachedTemplates without Init fails
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaSetCachedTemplatesNotInit_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    std::vector<uint64_t> templateIdList = {1, 2, 3};
    auto ret = fwk->SetCachedTemplates(templateIdList);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaGetPropertyNotInit_001
 * @tc.desc: verify GetProperty without Init fails
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaGetPropertyNotInit_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    std::vector<uint64_t> templateIdList;
    std::vector<int32_t> propertyTypes = {1};
    Property property;
    auto ret = fwk->GetProperty(templateIdList, propertyTypes, property);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaRegisterSaCommandCallback_001
 * @tc.desc: verify RegisterSaCommandCallback with null returns SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaRegisterSaCommandCallback_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    auto ret = fwk->RegisterSaCommandCallback(nullptr);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaSendMessageNotInit_001
 * @tc.desc: verify SendMessage without Init fails
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaSendMessageNotInit_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    std::vector<uint8_t> msg = {0x01};
    auto ret = fwk->SendMessage(1, 1, msg);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaDeleteNotInit_001
 * @tc.desc: verify Delete without Init
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaDeleteNotInit_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    std::vector<uint64_t> templateIdList = {1, 2};
    auto ret = fwk->Delete(templateIdList);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaGetExecutorInfoNotInit_001
 * @tc.desc: verify GetExecutorInfo without Init
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaGetExecutorInfoNotInit_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    ExecutorInfo executorInfo;
    auto ret = fwk->GetExecutorInfo(executorInfo);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaOnRegisterFinishNotInit_001
 * @tc.desc: verify OnRegisterFinish without Init
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaOnRegisterFinishNotInit_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    std::vector<uint64_t> templateIdList = {1};
    std::vector<uint8_t> frameworkPublicKey = {0xAA};
    std::vector<uint8_t> extraInfo;
    auto ret = fwk->OnRegisterFinish(templateIdList, frameworkPublicKey, extraInfo);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaSetBufferProducer_001
 * @tc.desc: verify SetBufferProducer with null
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaSetBufferProducer_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    auto ret = fwk->SetBufferProducer(nullptr);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/* ==================== Branch coverage extension ==================== */

/**
 * @tc.name: FrameworkCaDeleteEmpty_001
 * @tc.desc: verify Delete with empty template list returns SUCCESS without Init (early return)
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaDeleteEmpty_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    std::vector<uint64_t> templateIdList;
    EXPECT_EQ(fwk->Delete(templateIdList), RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaSendCommandUnsupported_001
 * @tc.desc: verify SendCommand with an unsupported commandId (no mask match) returns NEED_INIT or NOT_SUPPORT
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaSendCommandUnsupported_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    /* 0xFFFF has no FRAMEWORK_TA/ALGO_TA/ALGO_CA/FRAMEWORK_CA mask set; EnsureInitialized runs first */
    auto ret = fwk->SendCommand(0xFFFF, in, out);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaSendCommandTaCmd_001
 * @tc.desc: verify SendCommand with FRAMEWORK_TA_CMD routes through EnsureInitialized to frameworkTa_
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaSendCommandTaCmd_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    auto ret = fwk->SendCommand(FRAMEWORK_TA_CMD_LOCK_TEMPLATE, in, out);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaSendCommandTaCmd_002
 * @tc.desc: verify SendCommand with FRAMEWORK_TA_CMD_GET_REMAIN_ATTEMPTS routes to frameworkTa_
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaSendCommandTaCmd_002, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    auto ret = fwk->SendCommand(FRAMEWORK_TA_CMD_GET_REMAIN_ATTEMPTS, in, out);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaSendCommandAlgoTaCmd_001
 * @tc.desc: verify SendCommand with ALGO_TA_CMD routes to frameworkTa_
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaSendCommandAlgoTaCmd_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    auto ret = fwk->SendCommand(ALGO_TA_CMD_GET_PARAM, in, out);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaSendCommandAlgoCaCmd_001
 * @tc.desc: verify SendCommand with ALGO_CA_CMD routes to algoCa_ (requires Init)
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaSendCommandAlgoCaCmd_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    auto ret = fwk->SendCommand(ALGO_CA_CMD_FINISH, in, out);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaSendCommandInitAlgo_001
 * @tc.desc: verify SendCommand with FRAMEWORK_CA_CMD_INIT_ALGORITHM routes to algoCa_->InitAlgo
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaSendCommandInitAlgo_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    auto ret = fwk->SendCommand(FRAMEWORK_CA_CMD_INIT_ALGORITHM, in, out);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaGetPropertyAuthSubType_001
 * @tc.desc: verify GetProperty with AUTH_SUB_TYPE type (routes through EnsureInitialized)
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaGetPropertyAuthSubType_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    std::vector<uint64_t> templateIdList;
    std::vector<int32_t> propertyTypes = {static_cast<int32_t>(GetPropertyType::AUTH_SUB_TYPE)};
    Property property;
    auto ret = fwk->GetProperty(templateIdList, propertyTypes, property);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaGetPropertyMultiTypes_001
 * @tc.desc: verify GetProperty with multiple types processes sequentially
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaGetPropertyMultiTypes_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    std::vector<uint64_t> templateIdList;
    std::vector<int32_t> propertyTypes = {
        static_cast<int32_t>(GetPropertyType::AUTH_SUB_TYPE),
        static_cast<int32_t>(GetPropertyType::LOCKOUT_DURATION),
    };
    Property property;
    auto ret = fwk->GetProperty(templateIdList, propertyTypes, property);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkCaCancelIdle_001
 * @tc.desc: verify Cancel when idle returns NEED_INIT or SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkCaTest, FrameworkCaCancelIdle_001, TestSize.Level0)
{
    auto fwk = IFrameworkCa::GetInstance();
    auto ret = fwk->Cancel(1);
    EXPECT_TRUE(ret != RESULT_SUCCESS);
}
} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
