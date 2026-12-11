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
#include <cstring>

#include "client_application_node.h"
#include "client_application_type.h"
#include "defines.h"
#include "mock_teec.h"
#include "securec.h"
#include "tee_client_api.h"

namespace OHOS {
namespace UserIam {
namespace PinAuth {

using namespace testing::ext;

// Extern global state from client_application_node.cpp for reset
extern TEEC_Context g_ctx;
extern TEEC_Session g_sess;

class ClientApplicationNodeTest : public testing::Test {
protected:
    void SetUp() override
    {
        ResetMockTeec();
        // Reset global state
        (void)memset_s(&g_ctx, sizeof(g_ctx), 0, sizeof(g_ctx));
        (void)memset_s(&g_sess, sizeof(g_sess), 0, sizeof(g_sess));
    }

    void TearDown() override
    {
        TeeClose();
        ResetMockTeec();
    }
};

/**
 * @tc.name: TeeInit_Success
 * @tc.desc: verify TeeInit when both TEEC_InitializeContext and TEEC_OpenSession succeed
 * @tc.type: FUNC
 * @tc.require: NA
 */
HWTEST_F(ClientApplicationNodeTest, TeeInit_Success, TestSize.Level0)
{
    g_teecInitContextResult = TEEC_SUCCESS;
    g_teecOpenSessionResult = TEEC_SUCCESS;

    TeeInit();

    // Global g_ctx should have ta_path set
    EXPECT_NE(g_ctx.ta_path, nullptr);
}

/**
 * @tc.name: TeeInit_InitContextFailed
 * @tc.desc: verify TeeInit when TEEC_InitializeContext fails but OpenSession still called
 * @tc.type: FUNC
 * @tc.require: NA
 */
HWTEST_F(ClientApplicationNodeTest, TeeInit_InitContextFailed, TestSize.Level0)
{
    g_teecInitContextResult = TEEC_ERROR_GENERIC;
    g_teecOpenSessionResult = TEEC_SUCCESS;

    TeeInit();

    // Even if InitializeContext failed, the code continues to OpenSession
    EXPECT_EQ(g_ctx.ta_path, nullptr);
}

/**
 * @tc.name: TeeInit_OpenSessionFailed
 * @tc.desc: verify TeeInit when TEEC_OpenSession fails
 * @tc.type: FUNC
 * @tc.require: NA
 */
HWTEST_F(ClientApplicationNodeTest, TeeInit_OpenSessionFailed, TestSize.Level0)
{
    g_teecInitContextResult = TEEC_SUCCESS;
    g_teecOpenSessionResult = TEEC_ERROR_GENERIC;

    TeeInit();

    EXPECT_NE(g_ctx.ta_path, nullptr);
    // Function logs error but does not return any value
    SUCCEED();
}

/**
 * @tc.name: TeeInitForHats_Success
 * @tc.desc: verify TeeInitForHats when both TEEC APIs succeed
 * @tc.type: FUNC
 * @tc.require: NA
 */
HWTEST_F(ClientApplicationNodeTest, TeeInitForHats_Success, TestSize.Level0)
{
    g_teecInitContextResult = TEEC_SUCCESS;
    g_teecOpenSessionResult = TEEC_SUCCESS;

    ResultCode ret = TeeInitForHats();
    EXPECT_EQ(ret, RESULT_SUCCESS);
    EXPECT_NE(g_ctx.ta_path, nullptr);
}

/**
 * @tc.name: TeeInitForHats_InitContextFailed
 * @tc.desc: verify TeeInitForHats when TEEC_InitializeContext fails
 * @tc.type: FUNC
 * @tc.require: NA
 */
HWTEST_F(ClientApplicationNodeTest, TeeInitForHats_InitContextFailed, TestSize.Level0)
{
    g_teecInitContextResult = TEEC_ERROR_GENERIC;
    g_teecOpenSessionResult = TEEC_SUCCESS;

    ResultCode ret = TeeInitForHats();
    EXPECT_EQ(ret, RESULT_ERR_TEE_INIT_FAILED);
    EXPECT_EQ(g_ctx.ta_path, nullptr);
}

/**
 * @tc.name: TeeInitForHats_OpenSessionFailed
 * @tc.desc: verify TeeInitForHats when TEEC_OpenSession fails
 * @tc.type: FUNC
 * @tc.require: NA
 */
HWTEST_F(ClientApplicationNodeTest, TeeInitForHats_OpenSessionFailed, TestSize.Level0)
{
    g_teecInitContextResult = TEEC_SUCCESS;
    g_teecOpenSessionResult = TEEC_ERROR_GENERIC;

    ResultCode ret = TeeInitForHats();
    EXPECT_EQ(ret, RESULT_ERR_TEE_SESSION_FAILED);
    EXPECT_NE(g_ctx.ta_path, nullptr);
    SUCCEED();
}

/**
 * @tc.name: TeeClose_Normal
 * @tc.desc: verify TeeClose does not crash when called after TeeInit
 * @tc.type: FUNC
 * @tc.require: NA
 */
HWTEST_F(ClientApplicationNodeTest, TeeClose_Normal, TestSize.Level0)
{
    g_teecInitContextResult = TEEC_SUCCESS;
    g_teecOpenSessionResult = TEEC_SUCCESS;

    TeeInit();
    // No crash expected
    TeeClose();
    SUCCEED();
}

/**
 * @tc.name: ClientApplicationNodeWriteAndRead_Success
 * @tc.desc: verify WriteAndRead success path with output data
 * @tc.type: FUNC
 * @tc.require: NA
 */
HWTEST_F(ClientApplicationNodeTest, ClientApplicationNodeWriteAndRead_Success, TestSize.Level0)
{
    g_teecInvokeCommandResult = TEEC_SUCCESS;

    uint8_t inData[] = {0x01, 0x02, 0x03, 0x04};
    uint8_t mockOutData[] = {0xAA, 0xBB, 0xCC};
    g_teecInvokeCommandOutBuffer = mockOutData;
    g_teecInvokeCommandOutSize = sizeof(mockOutData);

    uint8_t outBuffer[MAX_IN_PACKAGE] = {0};
    uint32_t outLen = 0;

    ResultCode ret = ClientApplicationNodeWriteAndRead(0x1234, inData, sizeof(inData), outBuffer, &outLen);

    EXPECT_EQ(ret, RESULT_SUCCESS);
    EXPECT_EQ(outLen, sizeof(mockOutData));
    EXPECT_EQ(outBuffer[0], 0xAA);
    EXPECT_EQ(outBuffer[1], 0xBB);
    EXPECT_EQ(outBuffer[2], 0xCC);
}

/**
 * @tc.name: ClientApplicationNodeWriteAndRead_InvokeFailed
 * @tc.desc: verify WriteAndRead returns RESULT_GENERAL_ERROR when TEEC_InvokeCommand fails
 * @tc.type: FUNC
 * @tc.require: NA
 */
HWTEST_F(ClientApplicationNodeTest, ClientApplicationNodeWriteAndRead_InvokeFailed, TestSize.Level0)
{
    g_teecInvokeCommandResult = TEEC_ERROR_GENERIC;

    uint8_t inData[] = {0x01};
    uint8_t outBuffer[MAX_IN_PACKAGE] = {0};
    uint32_t outLen = 0;

    ResultCode ret = ClientApplicationNodeWriteAndRead(0x1234, inData, sizeof(inData), outBuffer, &outLen);

    EXPECT_EQ(ret, RESULT_GENERAL_ERROR);
}

/**
 * @tc.name: ClientApplicationNodeWriteAndRead_NullBuffer
 * @tc.desc: verify WriteAndRead handles null output buffer from TEEC_InvokeCommand
 * @tc.type: FUNC
 * @tc.require: NA
 */
HWTEST_F(ClientApplicationNodeTest, ClientApplicationNodeWriteAndRead_NullBuffer, TestSize.Level0)
{
    g_teecInvokeCommandResult = TEEC_SUCCESS;
    g_teecInvokeCommandOutBuffer = nullptr;
    g_teecInvokeCommandOutSize = 0;

    uint8_t inData[] = {0x01};
    uint8_t outBuffer[MAX_IN_PACKAGE] = {0};
    uint32_t outLen = 0xFFFFFFFF; // initialize to non-zero

    ResultCode ret = ClientApplicationNodeWriteAndRead(0x1234, inData, sizeof(inData), outBuffer, &outLen);

    EXPECT_EQ(ret, RESULT_SUCCESS);
    EXPECT_EQ(outLen, 0U);
}

/**
 * @tc.name: ClientApplicationNodeWriteAndRead_VerifyOpParams
 * @tc.desc: verify WriteAndRead sets TEEC_Operation parameters correctly
 * @tc.type: FUNC
 * @tc.require: NA
 */
HWTEST_F(ClientApplicationNodeTest, ClientApplicationNodeWriteAndRead_VerifyOpParams, TestSize.Level0)
{
    g_teecInvokeCommandResult = TEEC_SUCCESS;
    g_teecCaptureOp = true;
    (void)memset_s(&g_teecCapturedOp, sizeof(g_teecCapturedOp), 0, sizeof(g_teecCapturedOp));

    uint8_t inData[] = {0x11, 0x22, 0x33, 0x44, 0x55};
    uint8_t mockOutData[] = {0x00};
    g_teecInvokeCommandOutBuffer = mockOutData;
    g_teecInvokeCommandOutSize = 1;

    uint8_t outBuffer[MAX_IN_PACKAGE] = {0};
    uint32_t outLen = 0;
    uint32_t cmd = 0xABCD;

    ResultCode ret = ClientApplicationNodeWriteAndRead(cmd, inData, sizeof(inData), outBuffer, &outLen);

    EXPECT_EQ(ret, RESULT_SUCCESS);
    EXPECT_EQ(g_teecCapturedOp.started, 1U);
    EXPECT_EQ(g_teecCapturedOp.paramTypes,
        TEEC_PARAM_TYPES(TEEC_MEMREF_TEMP_INPUT, TEEC_MEMREF_TEMP_OUTPUT, TEEC_NONE, TEEC_NONE));
    EXPECT_EQ(g_teecCapturedOp.params[0].tmpref.buffer, inData);
    EXPECT_EQ(g_teecCapturedOp.params[0].tmpref.size, sizeof(inData));
    EXPECT_NE(g_teecCapturedOp.params[1].tmpref.buffer, nullptr); // recv buffer
    EXPECT_EQ(g_teecCapturedOp.params[1].tmpref.size, MAX_IN_PACKAGE);
}

/**
 * @tc.name: ClientApplicationNodeWriteAndRead_ZeroLenInput
 * @tc.desc: verify WriteAndRead with zero-length input buffer
 * @tc.type: FUNC
 * @tc.require: NA
 */
HWTEST_F(ClientApplicationNodeTest, ClientApplicationNodeWriteAndRead_ZeroLenInput, TestSize.Level0)
{
    g_teecInvokeCommandResult = TEEC_SUCCESS;

    uint8_t mockOutData[] = {0xDE, 0xAD};
    g_teecInvokeCommandOutBuffer = mockOutData;
    g_teecInvokeCommandOutSize = sizeof(mockOutData);

    uint8_t outBuffer[MAX_IN_PACKAGE] = {0};
    uint32_t outLen = 0;

    ResultCode ret = ClientApplicationNodeWriteAndRead(0x0000, nullptr, 0, outBuffer, &outLen);

    EXPECT_EQ(ret, RESULT_SUCCESS);
    EXPECT_EQ(outLen, sizeof(mockOutData));
}

} // namespace PinAuth
} // namespace UserIam
} // namespace OHOS
