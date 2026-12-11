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
#include <functional>
#include <securec.h>

#include "user_auth.h"
#include "mock_client_application_node.h"
#include "mock_adaptor_memory.h"
#include "data_parcel.h"
#include "data_parcel_object.h"
#include "linked_list.h"

namespace OHOS {
namespace HDI {
namespace UserAuth {

using OHOS::UserIam::UserAuth::MockMemMgr;

using namespace testing;
using namespace testing::ext;

class UserAuthClientTest : public testing::Test {
public:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}

    void SetUp() override
    {
        mockClientAppNode_ = std::make_unique<MockClientApplicationNode>();
        g_mockClientAppNode = mockClientAppNode_.get();
        mockMemMgr_ = std::make_unique<MockMemMgr>();
    }

    void TearDown() override
    {
        g_mockClientAppNode = nullptr;
        mockClientAppNode_.reset();
        mockMemMgr_.reset();
    }

protected:
    std::unique_ptr<MockClientApplicationNode> mockClientAppNode_;
    std::unique_ptr<MockMemMgr> mockMemMgr_;

    void SetupSuccessResponse(uint8_t *outbuffer, uint32_t *outlen,
        const std::function<void(DataParcel*)> &writeResponse)
    {
        (void)memset_s(outbuffer, DATA_PARCEL_MAX_BUF_SIZE, 0, DATA_PARCEL_MAX_BUF_SIZE);
        DataParcel responseParcel;
        DataParcelInit(&responseParcel, outbuffer, DATA_PARCEL_MAX_BUF_SIZE);
        int32_t resultCode = RESULT_SUCCESS;
        DataParcelWriteInt32(&responseParcel, resultCode);
        writeResponse(&responseParcel);
        *outlen = static_cast<uint32_t>(responseParcel.bufferCur - responseParcel.bufferBase);
    }

    void SetupErrorResponse(uint8_t *outbuffer, uint32_t *outlen, int32_t errorCode)
    {
        (void)memset_s(outbuffer, DATA_PARCEL_MAX_BUF_SIZE, 0, DATA_PARCEL_MAX_BUF_SIZE);
        DataParcel responseParcel;
        DataParcelInit(&responseParcel, outbuffer, DATA_PARCEL_MAX_BUF_SIZE);
        DataParcelWriteInt32(&responseParcel, errorCode);
        *outlen = static_cast<uint32_t>(responseParcel.bufferCur - responseParcel.bufferBase);
    }

    void ExpectTaCommandSuccess(const std::function<void(DataParcel*)> &writeResponse)
    {
        EXPECT_CALL(*mockClientAppNode_, WriteAndRead(_, _, _, _, _))
            .WillRepeatedly(Invoke([this, writeResponse](uint16_t cmd, uint8_t *inbuffer, uint32_t len,
                uint8_t *outbuffer, uint32_t *outlen) -> ResultCode {
                (void)cmd;
                (void)inbuffer;
                (void)len;
                SetupSuccessResponse(outbuffer, outlen, writeResponse);
                return RESULT_SUCCESS;
            }));
    }

    void ExpectTaCommandError(int32_t errorCode)
    {
        EXPECT_CALL(*mockClientAppNode_, WriteAndRead(_, _, _, _, _))
            .WillRepeatedly(Invoke([this, errorCode](uint16_t cmd, uint8_t *inbuffer, uint32_t len,
                uint8_t *outbuffer, uint32_t *outlen) -> ResultCode {
                (void)cmd;
                (void)inbuffer;
                (void)len;
                SetupErrorResponse(outbuffer, outlen, errorCode);
                return RESULT_SUCCESS;
            }));
    }

    void ExpectTaCommandNetworkError()
    {
        EXPECT_CALL(*mockClientAppNode_, WriteAndRead(_, _, _, _, _))
            .WillRepeatedly(Return(RESULT_ERR_TA_FAILED));
    }
};

/**
 * @tc.name: DoGetAttributeExecutorMsg_InvalidParam
 * @tc.desc: verify DoGetAttributeExecutorMsg_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoGetAttributeExecutorMsg_InvalidParam, TestSize.Level0)
{
    Uint8Array retMsg = {};
    SignParam signParam = {};
    EXPECT_EQ(DoGetAttributeExecutorMsg(nullptr, &retMsg, signParam), RESULT_BAD_PARAM);

    AttributeImpl attrImpl = {};
    EXPECT_EQ(DoGetAttributeExecutorMsg(reinterpret_cast<Attribute*>(&attrImpl), nullptr, signParam), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoQueryCredentialFunc_InvalidParam
 * @tc.desc: verify DoQueryCredentialFunc_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoQueryCredentialFunc_InvalidParam, TestSize.Level0)
{
    EXPECT_EQ(DoQueryCredentialFunc(0, 0, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoGenerateSolutionFunc_InvalidParam
 * @tc.desc: verify DoGenerateSolutionFunc_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoGenerateSolutionFunc_InvalidParam, TestSize.Level0)
{
    AuthParamHal param = {};
    EXPECT_EQ(DoGenerateSolutionFunc(param, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoIdentifyNew_InvalidParam
 * @tc.desc: verify DoIdentifyNew_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoIdentifyNew_InvalidParam, TestSize.Level0)
{
    IdentifyParam param = {};
    EXPECT_EQ(DoIdentifyNew(param, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoUpdateIdentifyNew_InvalidParam
 * @tc.desc: verify DoUpdateIdentifyNew_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoUpdateIdentifyNew_InvalidParam, TestSize.Level0)
{
    Buffer scheduleResult = {};
    int32_t userId = 0;
    UserAuthTokenHal token = {};
    int32_t result = 0;
    EXPECT_EQ(DoUpdateIdentifyNew(0, nullptr, &userId, &token, &result), RESULT_BAD_PARAM);
    EXPECT_EQ(DoUpdateIdentifyNew(0, &scheduleResult, nullptr, &token, &result), RESULT_BAD_PARAM);
    EXPECT_EQ(DoUpdateIdentifyNew(0, &scheduleResult, &userId, nullptr, &result), RESULT_BAD_PARAM);
    EXPECT_EQ(DoUpdateIdentifyNew(0, &scheduleResult, &userId, &token, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoOpenEditSession_InvalidParam
 * @tc.desc: verify DoOpenEditSession_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoOpenEditSession_InvalidParam, TestSize.Level0)
{
    EXPECT_EQ(DoOpenEditSession(0, nullptr, 32), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoUpdateCredentialFunc_InvalidParam
 * @tc.desc: verify DoUpdateCredentialFunc_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoUpdateCredentialFunc_InvalidParam, TestSize.Level0)
{
    Buffer scheduleResult = {};
    UpdateCredentialOutputEx output = {};
    EXPECT_EQ(DoUpdateCredentialFunc(0, nullptr, &output), RESULT_BAD_PARAM);
    EXPECT_EQ(DoUpdateCredentialFunc(0, &scheduleResult, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoAddCredentialFunc_InvalidParam
 * @tc.desc: verify DoAddCredentialFunc_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoAddCredentialFunc_InvalidParam, TestSize.Level0)
{
    Buffer scheduleResult = {};
    uint64_t credentialId = 0;
    Buffer *rootSecret = nullptr;
    Buffer *authToken = nullptr;
    EXPECT_EQ(DoAddCredentialFunc(0, &scheduleResult, nullptr, &rootSecret, &authToken), RESULT_BAD_PARAM);
    EXPECT_EQ(DoAddCredentialFunc(0, &scheduleResult, &credentialId, nullptr, &authToken), RESULT_BAD_PARAM);
    EXPECT_EQ(DoAddCredentialFunc(0, &scheduleResult, &credentialId, &rootSecret, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoDeleteCredentialFunc_InvalidParam
 * @tc.desc: verify DoDeleteCredentialFunc_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoDeleteCredentialFunc_InvalidParam, TestSize.Level0)
{
    CredentialDeleteParam param = {};
    EXPECT_EQ(DoDeleteCredentialFunc(param, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoGetUserInfoFunc_InvalidParam
 * @tc.desc: verify DoGetUserInfoFunc_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoGetUserInfoFunc_InvalidParam, TestSize.Level0)
{
    uint64_t secureUid = 0;
    uint64_t pinSubType = 0;
    EnrolledInfoHal *enrolledInfoArray = nullptr;
    uint32_t enrolledNum = 0;
    EXPECT_EQ(DoGetUserInfoFunc(0, nullptr, &pinSubType, &enrolledInfoArray, &enrolledNum), RESULT_BAD_PARAM);
    EXPECT_EQ(DoGetUserInfoFunc(0, &secureUid, nullptr, &enrolledInfoArray, &enrolledNum), RESULT_BAD_PARAM);
    EXPECT_EQ(DoGetUserInfoFunc(0, &secureUid, &pinSubType, nullptr, &enrolledNum), RESULT_BAD_PARAM);
    EXPECT_EQ(DoGetUserInfoFunc(0, &secureUid, &pinSubType, &enrolledInfoArray, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoQueryAllExtUserInfoFunc_InvalidParam
 * @tc.desc: verify DoQueryAllExtUserInfoFunc_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoQueryAllExtUserInfoFunc_InvalidParam, TestSize.Level0)
{
    UserInfoResult userInfos[10] = {};
    uint32_t userInfoCount = 0;
    EXPECT_EQ(DoQueryAllExtUserInfoFunc(nullptr, 10, &userInfoCount), RESULT_BAD_PARAM);
    EXPECT_EQ(DoQueryAllExtUserInfoFunc(userInfos, 10, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoDeleteUserInfo_InvalidParam
 * @tc.desc: verify DoDeleteUserInfo_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoDeleteUserInfo_InvalidParam, TestSize.Level0)
{
    EXPECT_EQ(DoDeleteUserInfo(0, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoSetLocalUdid_InvalidParam
 * @tc.desc: verify DoSetLocalUdid_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoSetLocalUdid_InvalidParam, TestSize.Level0)
{
    EXPECT_EQ(DoSetLocalUdid(nullptr), false);
}

/**
 * @tc.name: DoGetEnrolledStateFunc_InvalidParam
 * @tc.desc: verify DoGetEnrolledStateFunc_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoGetEnrolledStateFunc_InvalidParam, TestSize.Level0)
{
    EXPECT_EQ(DoGetEnrolledStateFunc(0, 0, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoCheckReuseUnlockResultFunc_InvalidParam
 * @tc.desc: verify DoCheckReuseUnlockResultFunc_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoCheckReuseUnlockResultFunc_InvalidParam, TestSize.Level0)
{
    ReuseUnlockParamHal info = {};
    ReuseUnlockResult reuseResult = {};
    EXPECT_EQ(DoCheckReuseUnlockResultFunc(nullptr, &reuseResult), RESULT_BAD_PARAM);
    EXPECT_EQ(DoCheckReuseUnlockResultFunc(&info, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoGenerateScheduleFunc_InvalidParam
 * @tc.desc: verify DoGenerateScheduleFunc_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoGenerateScheduleFunc_InvalidParam, TestSize.Level0)
{
    Buffer tlv = {};
    uint8_t udidData[] = {0x01, 0x02, 0x03, 0x04};
    Uint8Array remoteUdid = {udidData, sizeof(udidData)};
    ScheduleInfoParam scheduleInfo = {};
    EXPECT_EQ(DoGenerateScheduleFunc(nullptr, remoteUdid, &scheduleInfo), RESULT_BAD_PARAM);
    EXPECT_EQ(DoGenerateScheduleFunc(&tlv, remoteUdid, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoGenerateAuthResultFunc_InvalidParam
 * @tc.desc: verify DoGenerateAuthResultFunc_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoGenerateAuthResultFunc_InvalidParam, TestSize.Level0)
{
    Buffer tlv = {};
    AuthResultParam authResultInfo = {};
    EXPECT_EQ(DoGenerateAuthResultFunc(nullptr, &authResultInfo), RESULT_BAD_PARAM);
    EXPECT_EQ(DoGenerateAuthResultFunc(&tlv, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoSetGlobalConfigParamFunc_InvalidParam
 * @tc.desc: verify DoSetGlobalConfigParamFunc_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoSetGlobalConfigParamFunc_InvalidParam, TestSize.Level0)
{
    EXPECT_EQ(DoSetGlobalConfigParamFunc(nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoQueryCredentialExByIdFunc_InvalidParam
 * @tc.desc: verify DoQueryCredentialExByIdFunc_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoQueryCredentialExByIdFunc_InvalidParam, TestSize.Level0)
{
    EXPECT_EQ(DoQueryCredentialExByIdFunc(0, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoGetScheduleType_InvalidParam
 * @tc.desc: verify DoGetScheduleType_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoGetScheduleType_InvalidParam, TestSize.Level0)
{
    EXPECT_EQ(DoGetScheduleType(nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoUserAuthTokenVerify_InvalidParam
 * @tc.desc: verify DoUserAuthTokenVerify_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoUserAuthTokenVerify_InvalidParam, TestSize.Level0)
{
    UserAuthTokenHal token = {};
    UserAuthTokenPlainHalEx tokenPlain = {};
    Buffer rootSecret = {};
    EXPECT_EQ(DoUserAuthTokenVerify(&token, 0, nullptr, &rootSecret), RESULT_BAD_PARAM);
    EXPECT_EQ(DoUserAuthTokenVerify(&token, 0, &tokenPlain, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoUpdateAbandonResultFunc_InvalidParam
 * @tc.desc: verify DoUpdateAbandonResultFunc_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoUpdateAbandonResultFunc_InvalidParam, TestSize.Level0)
{
    Buffer scheduleResult = {};
    bool isDelete = false;
    CredentialInfoHalEx credentialInfo = {};
    EXPECT_EQ(DoUpdateAbandonResultFunc(0, nullptr, &isDelete, &credentialInfo), RESULT_BAD_PARAM);
    EXPECT_EQ(DoUpdateAbandonResultFunc(0, &scheduleResult, nullptr, &credentialInfo), RESULT_BAD_PARAM);
    EXPECT_EQ(DoUpdateAbandonResultFunc(0, &scheduleResult, &isDelete, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoClearUnavailableCredentialFunc_InvalidParam
 * @tc.desc: verify DoClearUnavailableCredentialFunc_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoClearUnavailableCredentialFunc_InvalidParam, TestSize.Level0)
{
    EXPECT_EQ(DoClearUnavailableCredentialFunc(0, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoGetSignedExecutorInfo_InvalidParam
 * @tc.desc: verify DoGetSignedExecutorInfo_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoGetSignedExecutorInfo_InvalidParam, TestSize.Level0)
{
    Buffer authTypeBuff = {};
    Uint8Array remoteUdid = {};
    Buffer signedExecutorInfo = {};
    EXPECT_EQ(DoGetSignedExecutorInfo(nullptr, 0, remoteUdid, &signedExecutorInfo), RESULT_BAD_PARAM);
    EXPECT_EQ(DoGetSignedExecutorInfo(&authTypeBuff, 0, remoteUdid, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoAddExecutor_InvalidParam
 * @tc.desc: verify DoAddExecutor_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoAddExecutor_InvalidParam, TestSize.Level0)
{
    ExecutorInfoHal executor = {};
    Buffer execInfoMsg = {};
    uint64_t index = 0;
    Buffer pubKeyBuff = {};
    Uint64Array templateIdArray = {};
    EXPECT_EQ(DoAddExecutor(nullptr, &execInfoMsg, &index, &pubKeyBuff, &templateIdArray), RESULT_BAD_PARAM);
    EXPECT_EQ(DoAddExecutor(&executor, nullptr, &index, &pubKeyBuff, &templateIdArray), RESULT_BAD_PARAM);
    EXPECT_EQ(DoAddExecutor(&executor, &execInfoMsg, nullptr, &pubKeyBuff, &templateIdArray), RESULT_BAD_PARAM);
    EXPECT_EQ(DoAddExecutor(&executor, &execInfoMsg, &index, nullptr, &templateIdArray), RESULT_BAD_PARAM);
    EXPECT_EQ(DoAddExecutor(&executor, &execInfoMsg, &index, &pubKeyBuff, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoDeleteUser_InvalidParam
 * @tc.desc: verify DoDeleteUser_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoDeleteUser_InvalidParam, TestSize.Level0)
{
    UserAuthTokenHal authTokenStruct = {};
    LinkedList *credList = nullptr;
    Buffer rootSecret = {};
    EXPECT_EQ(DoDeleteUser(0, nullptr, &credList, &rootSecret), RESULT_BAD_PARAM);
    EXPECT_EQ(DoDeleteUser(0, &authTokenStruct, nullptr, &rootSecret), RESULT_BAD_PARAM);
    EXPECT_EQ(DoDeleteUser(0, &authTokenStruct, &credList, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoBeginEnrollment_InvalidParam
 * @tc.desc: verify DoBeginEnrollment_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoBeginEnrollment_InvalidParam, TestSize.Level0)
{
    PermissionCheckParam param = {};
    CoAuthScheduleEx scheduleResult = {};
    EXPECT_EQ(DoBeginEnrollment(nullptr, &scheduleResult), RESULT_BAD_PARAM);
    EXPECT_EQ(DoBeginEnrollment(&param, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoGetValidSolution_InvalidParam
 * @tc.desc: verify DoGetValidSolution_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoGetValidSolution_InvalidParam, TestSize.Level0)
{
    Buffer authTypeBuffer = {};
    Buffer validTypeBuffer = {};
    EXPECT_EQ(DoGetValidSolution(0, nullptr, 0, &validTypeBuffer), RESULT_BAD_PARAM);
    EXPECT_EQ(DoGetValidSolution(0, &authTypeBuffer, 0, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoUpdateAuthenticationResult_InvalidParam
 * @tc.desc: verify DoUpdateAuthenticationResult_InvalidParam
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoUpdateAuthenticationResult_InvalidParam, TestSize.Level0)
{
    Buffer scheduleResultBuffer = {};
    UserAuthTokenHal authToken = {};
    UpdateAuthResultOutParam outParam = {};
    EXPECT_EQ(DoUpdateAuthenticationResult(0, nullptr, &authToken, &outParam), RESULT_BAD_PARAM);
    EXPECT_EQ(DoUpdateAuthenticationResult(0, &scheduleResultBuffer, nullptr, &outParam), RESULT_BAD_PARAM);
    EXPECT_EQ(DoUpdateAuthenticationResult(0, &scheduleResultBuffer, &authToken, nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: DoQueryCredentialFunc_TaFailed
 * @tc.desc: verify DoQueryCredentialFunc_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoQueryCredentialFunc_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    LinkedList *creds = nullptr;
    EXPECT_EQ(DoQueryCredentialFunc(0, 0, &creds), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoGenerateSolutionFunc_TaFailed
 * @tc.desc: verify DoGenerateSolutionFunc_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoGenerateSolutionFunc_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    AuthParamHal param = {};
    LinkedList *schedules = nullptr;
    EXPECT_EQ(DoGenerateSolutionFunc(param, &schedules), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoIdentifyNew_TaFailed
 * @tc.desc: verify DoIdentifyNew_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoIdentifyNew_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    IdentifyParam param = {};
    LinkedList *schedule = nullptr;
    EXPECT_EQ(DoIdentifyNew(param, &schedule), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoUpdateIdentifyNew_TaFailed
 * @tc.desc: verify DoUpdateIdentifyNew_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoUpdateIdentifyNew_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    Buffer scheduleResult = {};
    int32_t userId = 0;
    UserAuthTokenHal token = {};
    int32_t result = 0;
    EXPECT_EQ(DoUpdateIdentifyNew(0, &scheduleResult, &userId, &token, &result), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoOpenEditSession_TaFailed
 * @tc.desc: verify DoOpenEditSession_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoOpenEditSession_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    uint8_t challenge[32] = {0};
    EXPECT_EQ(DoOpenEditSession(0, challenge, 32), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoUpdateCredentialFunc_TaFailed
 * @tc.desc: verify DoUpdateCredentialFunc_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoUpdateCredentialFunc_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    Buffer scheduleResult = {};
    UpdateCredentialOutputEx output = {};
    EXPECT_EQ(DoUpdateCredentialFunc(0, &scheduleResult, &output), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoAddCredentialFunc_TaFailed
 * @tc.desc: verify DoAddCredentialFunc_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoAddCredentialFunc_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    Buffer scheduleResult = {};
    uint64_t credentialId = 0;
    Buffer *rootSecret = nullptr;
    Buffer *authToken = nullptr;
    EXPECT_EQ(DoAddCredentialFunc(0, &scheduleResult, &credentialId, &rootSecret, &authToken), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoDeleteCredentialFunc_TaFailed
 * @tc.desc: verify DoDeleteCredentialFunc_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoDeleteCredentialFunc_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    CredentialDeleteParam param = {};
    OperateResultEx operateResult = {};
    EXPECT_EQ(DoDeleteCredentialFunc(param, &operateResult), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoGetUserInfoFunc_TaFailed
 * @tc.desc: verify DoGetUserInfoFunc_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoGetUserInfoFunc_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    uint64_t secureUid = 0;
    uint64_t pinSubType = 0;
    EnrolledInfoHal *enrolledInfoArray = nullptr;
    uint32_t enrolledNum = 0;
    EXPECT_EQ(DoGetUserInfoFunc(0, &secureUid, &pinSubType, &enrolledInfoArray, &enrolledNum), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoQueryAllExtUserInfoFunc_TaFailed
 * @tc.desc: verify DoQueryAllExtUserInfoFunc_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoQueryAllExtUserInfoFunc_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    UserInfoResult userInfos[10] = {};
    uint32_t userInfoCount = 0;
    EXPECT_EQ(DoQueryAllExtUserInfoFunc(userInfos, 10, &userInfoCount), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoDeleteUserInfo_TaFailed
 * @tc.desc: verify DoDeleteUserInfo_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoDeleteUserInfo_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    LinkedList *creds = nullptr;
    EXPECT_EQ(DoDeleteUserInfo(0, &creds), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoGetEnrolledStateFunc_TaFailed
 * @tc.desc: verify DoGetEnrolledStateFunc_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoGetEnrolledStateFunc_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    EnrolledStateHal enrolledStateHal = {};
    EXPECT_EQ(DoGetEnrolledStateFunc(0, 0, &enrolledStateHal), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoCheckReuseUnlockResultFunc_TaFailed
 * @tc.desc: verify DoCheckReuseUnlockResultFunc_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoCheckReuseUnlockResultFunc_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    ReuseUnlockParamHal info = {};
    ReuseUnlockResult reuseResult = {};
    EXPECT_EQ(DoCheckReuseUnlockResultFunc(&info, &reuseResult), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoGenerateScheduleFunc_TaFailed
 * @tc.desc: verify DoGenerateScheduleFunc_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoGenerateScheduleFunc_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    Buffer tlv = {};
    uint8_t udidData[] = {0x01, 0x02, 0x03, 0x04};
    Uint8Array remoteUdid = {udidData, sizeof(udidData)};
    ScheduleInfoParam scheduleInfo = {};
    EXPECT_EQ(DoGenerateScheduleFunc(&tlv, remoteUdid, &scheduleInfo), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoGenerateAuthResultFunc_TaFailed
 * @tc.desc: verify DoGenerateAuthResultFunc_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoGenerateAuthResultFunc_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    Buffer tlv = {};
    AuthResultParam authResultInfo = {};
    EXPECT_EQ(DoGenerateAuthResultFunc(&tlv, &authResultInfo), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoSetGlobalConfigParamFunc_TaFailed
 * @tc.desc: verify DoSetGlobalConfigParamFunc_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoSetGlobalConfigParamFunc_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    GlobalConfigParamHal param = {};
    EXPECT_EQ(DoSetGlobalConfigParamFunc(&param), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoQueryCredentialExByIdFunc_TaFailed
 * @tc.desc: verify DoQueryCredentialExByIdFunc_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoQueryCredentialExByIdFunc_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    LinkedList *creds = nullptr;
    EXPECT_EQ(DoQueryCredentialExByIdFunc(0, &creds), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoGetScheduleType_TaFailed
 * @tc.desc: verify DoGetScheduleType_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoGetScheduleType_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    ScheduleType scheduleType = SCHEDULE_TYPE_ENROLL;
    EXPECT_EQ(DoGetScheduleType(&scheduleType), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoUserAuthTokenVerify_TaFailed
 * @tc.desc: verify DoUserAuthTokenVerify_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoUserAuthTokenVerify_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    UserAuthTokenHal token = {};
    UserAuthTokenPlainHalEx tokenPlain = {};
    Buffer rootSecret = {};
    EXPECT_EQ(DoUserAuthTokenVerify(&token, 0, &tokenPlain, &rootSecret), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoUpdateAbandonResultFunc_TaFailed
 * @tc.desc: verify DoUpdateAbandonResultFunc_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoUpdateAbandonResultFunc_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    Buffer scheduleResult = {};
    bool isDelete = false;
    CredentialInfoHalEx credentialInfo = {};
    EXPECT_EQ(DoUpdateAbandonResultFunc(0, &scheduleResult, &isDelete, &credentialInfo), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoClearUnavailableCredentialFunc_TaFailed
 * @tc.desc: verify DoClearUnavailableCredentialFunc_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoClearUnavailableCredentialFunc_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    CredentialInfoHalEx credentialInfo = {};
    EXPECT_EQ(DoClearUnavailableCredentialFunc(0, &credentialInfo), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoGetSignedExecutorInfo_TaFailed
 * @tc.desc: verify DoGetSignedExecutorInfo_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoGetSignedExecutorInfo_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    Buffer authTypeBuff = {};
    Uint8Array remoteUdid = {};
    Buffer signedExecutorInfo = {};
    EXPECT_EQ(DoGetSignedExecutorInfo(&authTypeBuff, 0, remoteUdid, &signedExecutorInfo), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoAddExecutor_TaFailed
 * @tc.desc: verify DoAddExecutor_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoAddExecutor_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    ExecutorInfoHal executor = {};
    Buffer execInfoMsg = {};
    uint64_t index = 0;
    Buffer pubKeyBuff = {};
    Uint64Array templateIdArray = {};
    EXPECT_EQ(DoAddExecutor(&executor, &execInfoMsg, &index, &pubKeyBuff, &templateIdArray), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoDeleteUser_TaFailed
 * @tc.desc: verify DoDeleteUser_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoDeleteUser_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    UserAuthTokenHal authTokenStruct = {};
    LinkedList *credList = nullptr;
    Buffer rootSecret = {};
    EXPECT_EQ(DoDeleteUser(0, &authTokenStruct, &credList, &rootSecret), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoBeginEnrollment_TaFailed
 * @tc.desc: verify DoBeginEnrollment_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoBeginEnrollment_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    PermissionCheckParam param = {};
    CoAuthScheduleEx scheduleResult = {};
    EXPECT_EQ(DoBeginEnrollment(&param, &scheduleResult), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoGetValidSolution_TaFailed
 * @tc.desc: verify DoGetValidSolution_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoGetValidSolution_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    Buffer authTypeBuffer = {};
    Buffer validTypeBuffer = {};
    EXPECT_EQ(DoGetValidSolution(0, &authTypeBuffer, 0, &validTypeBuffer), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoUpdateAuthenticationResult_TaFailed
 * @tc.desc: verify DoUpdateAuthenticationResult_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoUpdateAuthenticationResult_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    Buffer scheduleResultBuffer = {};
    UserAuthTokenHal authToken = {};
    UpdateAuthResultOutParam outParam = {};
    EXPECT_EQ(DoUpdateAuthenticationResult(0, &scheduleResultBuffer, &authToken, &outParam), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoInit_TaFailed
 * @tc.desc: verify DoInit_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoInit_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    EXPECT_EQ(DoInit(), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoClose_TaFailed
 * @tc.desc: verify DoClose_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoClose_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    EXPECT_EQ(DoClose(), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DoDestroyContextbyId_TaFailed
 * @tc.desc: verify DoDestroyContextbyId_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthClientTest, DoDestroyContextbyId_TaFailed, TestSize.Level0)
{
    ExpectTaCommandNetworkError();
    EXPECT_EQ(DoDestroyContextbyId(0), RESULT_ERR_TA_FAILED);
}
} // namespace UserAuth
} // namespace HDI
} // namespace OHOS
