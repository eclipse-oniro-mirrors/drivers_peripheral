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
#include "data_parcel.h"
#include "framework_ta_cmd.h"
#include "framework_ta_proxy.h"
#include "iframework_ta_proxy.h"
#include "itrust_channel.h"
#include "mock_trust_channel.h"

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

/*
 * Override ITrustChannel::Create() for test: returns a MockTrustChannel.
 */
std::unique_ptr<ITrustChannel> ITrustChannel::Create()
{
    return std::make_unique<MockTrustChannel>();
}

/*
 * Override IFrameworkTaProxy::Create() for test: since TA_ENV_IN_REE is defined,
 * framework_ta_proxy.cpp does not provide Create(). We provide one that
 * constructs FrameworkTaProxy (which will use MockTrustChannel).
 */
std::unique_ptr<IFrameworkTaProxy> IFrameworkTaProxy::Create(void)
{
    return std::make_unique<FrameworkTaProxy>();
}

namespace {

} // namespace

class FrameworkTaProxyTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/**
 * @tc.name: FrameworkTaProxyInit_001
 * @tc.desc: verify Init opens trust channel and sends TA_CMD_INIT
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkTaProxyTest, FrameworkTaProxyInit_001, TestSize.Level0)
{
    auto proxy = IFrameworkTaProxy::Create();
    ASSERT_NE(proxy, nullptr);
    EXPECT_EQ(proxy->Init(), RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkTaProxyDestroy_001
 * @tc.desc: verify Destroy sends TA_CMD_DESTROY and closes channel
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkTaProxyTest, FrameworkTaProxyDestroy_001, TestSize.Level0)
{
    auto proxy = IFrameworkTaProxy::Create();
    ASSERT_NE(proxy, nullptr);
    ASSERT_EQ(proxy->Init(), RESULT_SUCCESS);
    EXPECT_EQ(proxy->Destroy(), RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkTaProxyGetExecutorInfo_001
 * @tc.desc: verify GetExecutorInfo parses reply correctly
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkTaProxyTest, FrameworkTaProxyGetExecutorInfo_001, TestSize.Level0)
{
    auto proxy = IFrameworkTaProxy::Create();
    ASSERT_NE(proxy, nullptr);
    ASSERT_EQ(proxy->Init(), RESULT_SUCCESS);
    IFrameworkTaProxy::ExecutorInfo info;
    EXPECT_EQ(proxy->GetExecutorInfo(info), RESULT_SUCCESS);
    EXPECT_EQ(info.esl, ESL2);
    EXPECT_EQ(info.maxTemplateAcl, ACL3);
    EXPECT_FALSE(info.publicKey.empty());
}

/**
 * @tc.name: FrameworkTaProxyOnRegisterFinish_001
 * @tc.desc: verify OnRegisterFinish with empty lists
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkTaProxyTest, FrameworkTaProxyOnRegisterFinish_001, TestSize.Level0)
{
    auto proxy = IFrameworkTaProxy::Create();
    ASSERT_NE(proxy, nullptr);
    ASSERT_EQ(proxy->Init(), RESULT_SUCCESS);
    std::vector<uint64_t> templateIdList;
    std::vector<uint8_t> frameworkPublicKey;
    std::vector<uint8_t> extraInfo;
    EXPECT_EQ(proxy->OnRegisterFinish(templateIdList, frameworkPublicKey, extraInfo), RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkTaProxyOnRegisterFinish_002
 * @tc.desc: verify OnRegisterFinish with non-empty lists
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkTaProxyTest, FrameworkTaProxyOnRegisterFinish_002, TestSize.Level0)
{
    auto proxy = IFrameworkTaProxy::Create();
    ASSERT_NE(proxy, nullptr);
    ASSERT_EQ(proxy->Init(), RESULT_SUCCESS);
    std::vector<uint64_t> templateIdList = {1, 2, 3};
    std::vector<uint8_t> frameworkPublicKey = {0xAA, 0xBB};
    std::vector<uint8_t> extraInfo = {0x01};
    EXPECT_EQ(proxy->OnRegisterFinish(templateIdList, frameworkPublicKey, extraInfo), RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkTaProxyBeginEnroll_001
 * @tc.desc: verify BeginEnroll returns SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkTaProxyTest, FrameworkTaProxyBeginEnroll_001, TestSize.Level0)
{
    auto proxy = IFrameworkTaProxy::Create();
    ASSERT_NE(proxy, nullptr);
    ASSERT_EQ(proxy->Init(), RESULT_SUCCESS);
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    EXPECT_EQ(proxy->BeginEnroll(1, in, out), RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkTaProxyEndEnroll_001
 * @tc.desc: verify EndEnroll with SUCCESS reason
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkTaProxyTest, FrameworkTaProxyEndEnroll_001, TestSize.Level0)
{
    auto proxy = IFrameworkTaProxy::Create();
    ASSERT_NE(proxy, nullptr);
    ASSERT_EQ(proxy->Init(), RESULT_SUCCESS);
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    EXPECT_EQ(proxy->EndEnroll(1, RESULT_SUCCESS, in, out), RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkTaProxyBeginAuth_001
 * @tc.desc: verify BeginAuth returns SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkTaProxyTest, FrameworkTaProxyBeginAuth_001, TestSize.Level0)
{
    auto proxy = IFrameworkTaProxy::Create();
    ASSERT_NE(proxy, nullptr);
    ASSERT_EQ(proxy->Init(), RESULT_SUCCESS);
    std::vector<uint64_t> templateIdList = {1, 2};
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    EXPECT_EQ(proxy->BeginAuth(1, templateIdList, in, out), RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkTaProxyEndAuth_001
 * @tc.desc: verify EndAuth with SUCCESS reason
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkTaProxyTest, FrameworkTaProxyEndAuth_001, TestSize.Level0)
{
    auto proxy = IFrameworkTaProxy::Create();
    ASSERT_NE(proxy, nullptr);
    ASSERT_EQ(proxy->Init(), RESULT_SUCCESS);
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    EXPECT_EQ(proxy->EndAuth(1, RESULT_SUCCESS, in, out), RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkTaProxyBeginIdentify_001
 * @tc.desc: verify BeginIdentify returns SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkTaProxyTest, FrameworkTaProxyBeginIdentify_001, TestSize.Level0)
{
    auto proxy = IFrameworkTaProxy::Create();
    ASSERT_NE(proxy, nullptr);
    ASSERT_EQ(proxy->Init(), RESULT_SUCCESS);
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    EXPECT_EQ(proxy->BeginIdentify(1, in, out), RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkTaProxyEndIdentify_001
 * @tc.desc: verify EndIdentify returns SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkTaProxyTest, FrameworkTaProxyEndIdentify_001, TestSize.Level0)
{
    auto proxy = IFrameworkTaProxy::Create();
    ASSERT_NE(proxy, nullptr);
    ASSERT_EQ(proxy->Init(), RESULT_SUCCESS);
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    EXPECT_EQ(proxy->EndIdentify(1, RESULT_SUCCESS, in, out), RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkTaProxyDelete_001
 * @tc.desc: verify Delete with template list
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkTaProxyTest, FrameworkTaProxyDelete_001, TestSize.Level0)
{
    auto proxy = IFrameworkTaProxy::Create();
    ASSERT_NE(proxy, nullptr);
    ASSERT_EQ(proxy->Init(), RESULT_SUCCESS);
    std::vector<uint64_t> templateIdList = {1, 2, 3};
    EXPECT_EQ(proxy->Delete(templateIdList), RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkTaProxySetCachedTemplates_001
 * @tc.desc: verify SetCachedTemplates returns SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkTaProxyTest, FrameworkTaProxySetCachedTemplates_001, TestSize.Level0)
{
    auto proxy = IFrameworkTaProxy::Create();
    ASSERT_NE(proxy, nullptr);
    ASSERT_EQ(proxy->Init(), RESULT_SUCCESS);
    std::vector<uint64_t> templateIdList = {10, 20};
    EXPECT_EQ(proxy->SetCachedTemplates(templateIdList), RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkTaProxySendCommand_001
 * @tc.desc: verify SendCommand returns the result from TA
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkTaProxyTest, FrameworkTaProxySendCommand_001, TestSize.Level0)
{
    auto proxy = IFrameworkTaProxy::Create();
    ASSERT_NE(proxy, nullptr);
    ASSERT_EQ(proxy->Init(), RESULT_SUCCESS);
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    EXPECT_EQ(proxy->SendCommand(FRAMEWORK_TA_CMD_LOCK_TEMPLATE, in, out), RESULT_SUCCESS);
}

/**
 * @tc.name: FrameworkTaProxySendCommand_002
 * @tc.desc: verify SendCommand with GET_REMAIN_ATTEMPTS
 * @tc.type: FUNC
 */
HWTEST_F(FrameworkTaProxyTest, FrameworkTaProxySendCommand_002, TestSize.Level0)
{
    auto proxy = IFrameworkTaProxy::Create();
    ASSERT_NE(proxy, nullptr);
    ASSERT_EQ(proxy->Init(), RESULT_SUCCESS);
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    EXPECT_EQ(proxy->SendCommand(FRAMEWORK_TA_CMD_GET_REMAIN_ATTEMPTS, in, out), RESULT_SUCCESS);
}
} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
