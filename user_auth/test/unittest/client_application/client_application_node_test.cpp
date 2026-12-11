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
#include <gmock/gmock.h>
#include <securec.h>

#include "client_application_node.h"
#include "client_application_type.h"
#include "data_parcel.h"
#include "mock_tee_client_api.h"

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace HDI {
namespace UserAuth {

class ClientApplicationNodeTest : public testing::Test {
protected:
    void SetUp() override
    {
        mockTeeClientApi_ = std::make_unique<MockTeeClientApi>();
        g_mockTeeClientApi = mockTeeClientApi_.get();
    }

    void TearDown() override
    {
        // Reset init state by calling TeeClose if needed
        TeeClose();
        g_mockTeeClientApi = nullptr;
        mockTeeClientApi_.reset();
    }

    std::unique_ptr<MockTeeClientApi> mockTeeClientApi_;
};

/**
 * @tc.name: TeeInit Success test
 * @tc.desc: verify TeeInit success scenario
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(ClientApplicationNodeTest, TeeInit_Success, TestSize.Level0)
{
    EXPECT_CALL(*mockTeeClientApi_, TEEC_InitializeContext(_, _))
        .WillOnce(Return(TEEC_SUCCESS));
    EXPECT_CALL(*mockTeeClientApi_, TEEC_OpenSession(_, _, _, _, _, _, _))
        .WillOnce(Return(TEEC_SUCCESS));
    TeeInit();
    // Second call should be no-op because isInit is true
    TeeInit();
}

/**
 * @tc.name: TeeInit TEEC_InitializeContext failed test
 * @tc.desc: verify TeeInit when TEEC_InitializeContext fails
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(ClientApplicationNodeTest, TeeInit_TeeInitContextFailed, TestSize.Level0)
{
    EXPECT_CALL(*mockTeeClientApi_, TEEC_InitializeContext(_, _))
        .WillOnce(Return(TEEC_ERROR_GENERIC));
    TeeInit();
}

/**
 * @tc.name: TeeInit TEEC_OpenSession failed test
 * @tc.desc: verify TeeInit when TEEC_OpenSession fails
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(ClientApplicationNodeTest, TeeInit_OpenSessionFailed, TestSize.Level0)
{
    EXPECT_CALL(*mockTeeClientApi_, TEEC_InitializeContext(_, _))
        .WillOnce(Return(TEEC_SUCCESS));
    EXPECT_CALL(*mockTeeClientApi_, TEEC_OpenSession(_, _, _, _, _, _, _))
        .WillOnce(Return(TEEC_ERROR_GENERIC));
    TeeInit();
}

/**
 * @tc.name: TeeInitForHats Success test
 * @tc.desc: verify TeeInitForHats success scenario
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(ClientApplicationNodeTest, TeeInitForHats_Success, TestSize.Level0)
{
    EXPECT_CALL(*mockTeeClientApi_, TEEC_InitializeContext(_, _))
        .WillOnce(Return(TEEC_SUCCESS));
    EXPECT_CALL(*mockTeeClientApi_, TEEC_OpenSession(_, _, _, _, _, _, _))
        .WillOnce(Return(TEEC_SUCCESS));
    TeeInitForHats();
}

/**
 * @tc.name: TeeClose Success test
 * @tc.desc: verify TeeClose success scenario and re-initialization
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(ClientApplicationNodeTest, TeeClose_Success, TestSize.Level0)
{
    EXPECT_CALL(*mockTeeClientApi_, TEEC_InitializeContext(_, _))
        .WillOnce(Return(TEEC_SUCCESS));
    EXPECT_CALL(*mockTeeClientApi_, TEEC_OpenSession(_, _, _, _, _, _, _))
        .WillOnce(Return(TEEC_SUCCESS));
    EXPECT_CALL(*mockTeeClientApi_, TEEC_CloseSession(_))
        .Times(2);
    EXPECT_CALL(*mockTeeClientApi_, TEEC_FinalizeContext(_))
        .Times(2);
    TeeInit();
    TeeClose();
    // After close, TeeInit should work again
    EXPECT_CALL(*mockTeeClientApi_, TEEC_InitializeContext(_, _))
        .WillOnce(Return(TEEC_SUCCESS));
    EXPECT_CALL(*mockTeeClientApi_, TEEC_OpenSession(_, _, _, _, _, _, _))
        .WillOnce(Return(TEEC_SUCCESS));
    TeeInit();
    // Reset g_isInit so TearDown's TeeClose() is a no-op; the two CloseSession/
    // FinalizeContext calls above come from the two explicit TeeClose() in this body.
    TeeClose();
}

/**
 * @tc.name: ClientApplicationNodeWriteAndRead Success test
 * @tc.desc: verify ClientApplicationNodeWriteAndRead success scenario
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(ClientApplicationNodeTest, ClientApplicationNodeWriteAndRead_Success, TestSize.Level0)
{
    EXPECT_CALL(*mockTeeClientApi_, TEEC_InitializeContext(_, _))
        .WillOnce(Return(TEEC_SUCCESS));
    EXPECT_CALL(*mockTeeClientApi_, TEEC_OpenSession(_, _, _, _, _, _, _))
        .WillOnce(Return(TEEC_SUCCESS));
    TeeInit();

    uint8_t expectedOut[] = {0xAA, 0xBB, 0xCC};
    EXPECT_CALL(*mockTeeClientApi_, TEEC_InvokeCommand(_, _, _, _))
        .WillOnce(Invoke([expectedOut](TEEC_Session *, uint32_t, TEEC_Operation *operation, uint32_t *) {
            if (operation != nullptr && operation->params[1].tmpref.buffer != nullptr) {
                uint32_t copyLen = sizeof(expectedOut);
                if (copyLen > operation->params[1].tmpref.size) {
                    copyLen = operation->params[1].tmpref.size;
                }
                (void)memcpy_s(operation->params[1].tmpref.buffer, operation->params[1].tmpref.size,
                    expectedOut, copyLen);
                // Report the actual written length so the caller's outlen is accurate.
                operation->params[1].tmpref.size = copyLen;
            }
            return TEEC_SUCCESS;
        }));

    uint8_t inbuffer[DATA_PARCEL_MAX_BUF_SIZE] = {0};
    uint8_t outbuffer[DATA_PARCEL_MAX_BUF_SIZE] = {0};
    uint32_t outlen = 0;
    EXPECT_EQ(ClientApplicationNodeWriteAndRead(0x0101, inbuffer, MAX_IN_PACKAGE, outbuffer, &outlen), RESULT_SUCCESS);
    EXPECT_EQ(outlen, sizeof(expectedOut));
    EXPECT_EQ(memcmp(outbuffer, expectedOut, sizeof(expectedOut)), 0);
}

/**
 * @tc.name: ClientApplicationNodeWriteAndRead InvokeCommand failed test
 * @tc.desc: verify ClientApplicationNodeWriteAndRead when TEEC_InvokeCommand fails
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(ClientApplicationNodeTest, ClientApplicationNodeWriteAndRead_InvokeFailed, TestSize.Level0)
{
    EXPECT_CALL(*mockTeeClientApi_, TEEC_InitializeContext(_, _))
        .WillOnce(Return(TEEC_SUCCESS));
    EXPECT_CALL(*mockTeeClientApi_, TEEC_OpenSession(_, _, _, _, _, _, _))
        .WillOnce(Return(TEEC_SUCCESS));
    TeeInit();

    EXPECT_CALL(*mockTeeClientApi_, TEEC_InvokeCommand(_, _, _, _))
        .WillOnce(Return(TEEC_ERROR_GENERIC));

    uint8_t inbuffer[DATA_PARCEL_MAX_BUF_SIZE] = {0};
    uint8_t outbuffer[DATA_PARCEL_MAX_BUF_SIZE] = {0};
    uint32_t outlen = 0;
    // TEEC_InvokeCommand mocked to fail -> WriteAndRead must propagate the failure
    // (RESULT_GENERAL_ERROR), not silently report success.
    EXPECT_EQ(ClientApplicationNodeWriteAndRead(0x0101, inbuffer, MAX_IN_PACKAGE, outbuffer, &outlen),
        RESULT_GENERAL_ERROR);
}

} // namespace UserAuth
} // namespace HDI
} // namespace OHOS
