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
#include "face_log.h"
#include "tee_trust_channel.h"

/*
 * Mock TEEC_* C functions. The mock_tee/ header directory is placed ahead of
 * the system include path so the stub tee_client_api.h / tee_client_type.h are
 * used. These C symbols are the only TEEC_* definitions linked.
 */

namespace {
constexpr uint32_t MOCK_DEFAULT_OUTPUT_SIZE = 8;
TEEC_Result g_initContextResult = TEEC_SUCCESS;
TEEC_Result g_openSessionResult = TEEC_SUCCESS;
TEEC_Result g_invokeCommandResult = TEEC_SUCCESS;
uint32_t g_invokeOutputSize = MOCK_DEFAULT_OUTPUT_SIZE;
bool g_closeSessionCalled = false;
bool g_finalizeContextCalled = false;
} // namespace

extern "C" {
TEEC_Result TEEC_InitializeContext(const char *name, TEEC_Context *context)
{
    (void)name;
    (void)context;
    return g_initContextResult;
}

void TEEC_FinalizeContext(TEEC_Context *context)
{
    (void)context;
    g_finalizeContextCalled = true;
}

// NOLINTNEXTLINE -- standard GP TEEC API signature, parameter count fixed by the GlobalPlatform spec
TEEC_Result TEEC_OpenSession(TEEC_Context *context, TEEC_Session *session, const TEEC_UUID *destination,
    uint32_t connectionMethod, const void *connectionData, TEEC_Operation *operation, uint32_t *returnOrigin)
{
    (void)context;
    (void)session;
    (void)destination;
    (void)connectionMethod;
    (void)connectionData;
    (void)operation;
    if (returnOrigin != nullptr) {
        *returnOrigin = TEEC_SUCCESS;
    }
    return g_openSessionResult;
}

void TEEC_CloseSession(TEEC_Session *session)
{
    (void)session;
    g_closeSessionCalled = true;
}

TEEC_Result TEEC_InvokeCommand(TEEC_Session *session, uint32_t commandID,
    TEEC_Operation *operation, uint32_t *returnOrigin)
{
    (void)session;
    (void)commandID;
    if (operation != nullptr && g_invokeCommandResult == TEEC_SUCCESS) {
        operation->params[1].tmpref.size = g_invokeOutputSize;
    }
    if (returnOrigin != nullptr) {
        *returnOrigin = TEEC_SUCCESS;
    }
    return g_invokeCommandResult;
}
} // extern "C"

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

class TeeTrustChannelTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp()
    {
        g_initContextResult = TEEC_SUCCESS;
        g_openSessionResult = TEEC_SUCCESS;
        g_invokeCommandResult = TEEC_SUCCESS;
        g_invokeOutputSize = MOCK_DEFAULT_OUTPUT_SIZE;
        g_closeSessionCalled = false;
        g_finalizeContextCalled = false;
    };
    void TearDown() {};
};

/**
 * @tc.name: TeeTrustChannelOpenSuccess_001
 * @tc.desc: verify Open returns RESULT_SUCCESS when TEEC_InitializeContext and TEEC_OpenSession succeed
 * @tc.type: FUNC
 */
HWTEST_F(TeeTrustChannelTest, TeeTrustChannelOpenSuccess_001, TestSize.Level0)
{
    TeeTrustChannel channel;
    EXPECT_EQ(channel.Open(), RESULT_SUCCESS);
    (void)channel.Close();
}

/**
 * @tc.name: TeeTrustChannelOpenInitFail_001
 * @tc.desc: verify Open returns RESULT_OPEN_TRUST_CHANNEL_FAIL when TEEC_InitializeContext fails
 * @tc.type: FUNC
 */
HWTEST_F(TeeTrustChannelTest, TeeTrustChannelOpenInitFail_001, TestSize.Level0)
{
    g_initContextResult = TEEC_ERROR_GENERIC;
    TeeTrustChannel channel;
    EXPECT_EQ(channel.Open(), RESULT_OPEN_TRUST_CHANNEL_FAIL);
}

/**
 * @tc.name: TeeTrustChannelOpenSessionFail_001
 * @tc.desc: verify Open returns FAIL and finalizes context when TEEC_OpenSession fails
 * @tc.type: FUNC
 */
HWTEST_F(TeeTrustChannelTest, TeeTrustChannelOpenSessionFail_001, TestSize.Level0)
{
    g_openSessionResult = TEEC_ERROR_BAD_PARAMETERS;
    g_finalizeContextCalled = false;
    TeeTrustChannel channel;
    EXPECT_EQ(channel.Open(), RESULT_OPEN_TRUST_CHANNEL_FAIL);
    EXPECT_TRUE(g_finalizeContextCalled);
}

/**
 * @tc.name: TeeTrustChannelClose_001
 * @tc.desc: verify Close returns RESULT_SUCCESS and invokes CloseSession + FinalizeContext
 * @tc.type: FUNC
 */
HWTEST_F(TeeTrustChannelTest, TeeTrustChannelClose_001, TestSize.Level0)
{
    TeeTrustChannel channel;
    ASSERT_EQ(channel.Open(), RESULT_SUCCESS);
    g_closeSessionCalled = false;
    g_finalizeContextCalled = false;
    EXPECT_EQ(channel.Close(), RESULT_SUCCESS);
    EXPECT_TRUE(g_closeSessionCalled);
    EXPECT_TRUE(g_finalizeContextCalled);
}

/**
 * @tc.name: TeeTrustChannelSendRequestSuccess_001
 * @tc.desc: verify SendRequest returns RESULT_SUCCESS and reply size equals mock output size
 * @tc.type: FUNC
 */
HWTEST_F(TeeTrustChannelTest, TeeTrustChannelSendRequestSuccess_001, TestSize.Level0)
{
    TeeTrustChannel channel;
    ASSERT_EQ(channel.Open(), RESULT_SUCCESS);
    std::vector<uint8_t> data = {0x01, 0x02, 0x03};
    std::vector<uint8_t> reply;
    g_invokeOutputSize = 16;
    EXPECT_EQ(channel.SendRequest(100, data, reply), RESULT_SUCCESS);
    EXPECT_EQ(reply.size(), 16U);
    (void)channel.Close();
}

/**
 * @tc.name: TeeTrustChannelSendRequestEmptyInput_001
 * @tc.desc: verify SendRequest with empty data constructs the 0xFACE header and succeeds
 * @tc.type: FUNC
 */
HWTEST_F(TeeTrustChannelTest, TeeTrustChannelSendRequestEmptyInput_001, TestSize.Level0)
{
    TeeTrustChannel channel;
    ASSERT_EQ(channel.Open(), RESULT_SUCCESS);
    std::vector<uint8_t> data;
    std::vector<uint8_t> reply;
    g_invokeOutputSize = 4;
    EXPECT_EQ(channel.SendRequest(100, data, reply), RESULT_SUCCESS);
    EXPECT_EQ(reply.size(), 4U);
    (void)channel.Close();
}

/**
 * @tc.name: TeeTrustChannelSendRequestFail_001
 * @tc.desc: verify SendRequest returns RESULT_TRUST_CHANNEL_SEND_REQUEST_FAIL when InvokeCommand fails
 * @tc.type: FUNC
 */
HWTEST_F(TeeTrustChannelTest, TeeTrustChannelSendRequestFail_001, TestSize.Level0)
{
    TeeTrustChannel channel;
    ASSERT_EQ(channel.Open(), RESULT_SUCCESS);
    g_invokeCommandResult = TEEC_ERROR_GENERIC;
    std::vector<uint8_t> data = {0x01};
    std::vector<uint8_t> reply = {0xFF};
    EXPECT_EQ(channel.SendRequest(100, data, reply), RESULT_TRUST_CHANNEL_SEND_REQUEST_FAIL);
    (void)channel.Close();
}

/**
 * @tc.name: TeeTrustChannelSendRequestZeroOutput_001
 * @tc.desc: verify SendRequest handles zero-size TA output correctly
 * @tc.type: FUNC
 */
HWTEST_F(TeeTrustChannelTest, TeeTrustChannelSendRequestZeroOutput_001, TestSize.Level0)
{
    TeeTrustChannel channel;
    ASSERT_EQ(channel.Open(), RESULT_SUCCESS);
    std::vector<uint8_t> data = {0x01};
    std::vector<uint8_t> reply;
    g_invokeOutputSize = 0;
    EXPECT_EQ(channel.SendRequest(100, data, reply), RESULT_SUCCESS);
    EXPECT_EQ(reply.size(), 0U);
    (void)channel.Close();
}

} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
