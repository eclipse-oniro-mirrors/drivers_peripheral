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

#include "user_auth_hdi.h"
#include "user_auth.h"
#include "mock_client_application_node.h"
#include "mock_adaptor_memory.h"
#include "data_parcel.h"
#include "data_parcel_object.h"
#include "client_application_type.h"
#include "defines.h"

using namespace testing;
using namespace testing::ext;
using CredentialInfo = OHOS::HDI::UserAuth::V4_0::CredentialInfo;
using EnrolledInfo = OHOS::HDI::UserAuth::V4_0::EnrolledInfo;
using HdiUserInfo = OHOS::HDI::UserAuth::V4_0::UserInfo;
using HdiExtUserInfo = OHOS::HDI::UserAuth::V4_0::ExtUserInfo;
using ReuseUnlockParam = OHOS::HDI::UserAuth::V4_0::ReuseUnlockParam;
using ReuseUnlockInfo = OHOS::HDI::UserAuth::V4_0::ReuseUnlockInfo;
using EnrolledState = OHOS::HDI::UserAuth::V4_0::EnrolledState;
using UserAuthTokenPlain = OHOS::HDI::UserAuth::V4_0::UserAuthTokenPlain;

namespace OHOS {
namespace HDI {
namespace UserAuth {

class UserAuthInterfaceServiceTeeTest : public testing::Test {
protected:
    void SetUp() override
    {
        mockClientAppNode_ = std::make_unique<MockClientApplicationNode>();
        g_mockClientAppNode = mockClientAppNode_.get();
    }

    void TearDown() override
    {
        g_mockClientAppNode = nullptr;
        mockClientAppNode_.reset();
    }

    std::unique_ptr<MockClientApplicationNode> mockClientAppNode_;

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
};

/**
 * @tc.name: Init_Success
 * @tc.desc: verify Init_Success
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, Init_Success, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_SET_LOCALUDID, _, _, _, _))
        .WillOnce(Invoke([](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            DataParcel parcel;
            DataParcelInit(&parcel, outbuffer, DATA_PARCEL_MAX_BUF_SIZE);
            DataParcelWriteBool(&parcel, true);
            *outlen = static_cast<uint32_t>(parcel.bufferCur - parcel.bufferBase);
            return RESULT_SUCCESS;
        }));
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_DO_CLOSE, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupSuccessResponse(outbuffer, outlen, [](DataParcel*) {});
            return RESULT_SUCCESS;
        }));
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_DO_INIT, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupSuccessResponse(outbuffer, outlen, [](DataParcel*) {});
            return RESULT_SUCCESS;
        }));
    EXPECT_EQ(service.Init("test_udid"), HDF_SUCCESS);
}

/**
 * @tc.name: Init_SetLocalUdidFailed
 * @tc.desc: verify Init_SetLocalUdidFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, Init_SetLocalUdidFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_SET_LOCALUDID, _, _, _, _))
        .WillOnce(Invoke([](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            DataParcel parcel;
            DataParcelInit(&parcel, outbuffer, DATA_PARCEL_MAX_BUF_SIZE);
            DataParcelWriteBool(&parcel, false);
            *outlen = static_cast<uint32_t>(parcel.bufferCur - parcel.bufferBase);
            return RESULT_SUCCESS;
        }));
    EXPECT_EQ(service.Init("test_udid"), HDF_FAILURE);
}

/**
 * @tc.name: AddExecutor_InvalidPublicKeySize
 * @tc.desc: verify AddExecutor_InvalidPublicKeySize
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, AddExecutor_InvalidPublicKeySize, TestSize.Level0)
{
    UserAuthInterfaceService service;
    HdiExecutorRegisterInfo info = {};
    info.publicKey = std::vector<uint8_t>(1, 0x01);
    uint64_t index = 0;
    std::vector<uint8_t> publicKey;
    std::vector<uint64_t> templateIds;
    EXPECT_EQ(service.AddExecutor(info, index, publicKey, templateIds), RESULT_BAD_PARAM);
}

/**
 * @tc.name: AddExecutor_Success
 * @tc.desc: verify AddExecutor_Success
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, AddExecutor_Success, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_ADD_EXECUTOR, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupSuccessResponse(outbuffer, outlen, [](DataParcel *parcel) {
                uint64_t index = 42;
                DataParcelWriteUint64(parcel, index);
                uint32_t pubKeySize = PUBLIC_KEY_LEN;
                DataParcelWriteUint32(parcel, pubKeySize);
                uint8_t pubKeyData[PUBLIC_KEY_LEN] = {0};
                DataParcelWriteRawData(parcel, pubKeyData, PUBLIC_KEY_LEN);
                uint32_t templateCount = 0;
                DataParcelWriteUint32(parcel, templateCount);
            });
            return RESULT_SUCCESS;
        }));

    HdiExecutorRegisterInfo info = {};
    info.authType = 1;
    info.executorRole = 0;
    info.executorSensorHint = 0;
    info.executorMatcher = 0;
    info.esl = 0;
    info.maxTemplateAcl = 1;
    info.publicKey = std::vector<uint8_t>(PUBLIC_KEY_LEN, 0x01);
    uint64_t index = 0;
    std::vector<uint8_t> publicKey;
    std::vector<uint64_t> templateIds;
    EXPECT_EQ(service.AddExecutor(info, index, publicKey, templateIds), RESULT_SUCCESS);
    EXPECT_EQ(index, 42);
    EXPECT_EQ(publicKey.size(), PUBLIC_KEY_LEN);
}

/**
 * @tc.name: AddExecutor_TaFailed
 * @tc.desc: verify AddExecutor_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, AddExecutor_TaFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_ADD_EXECUTOR, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));

    HdiExecutorRegisterInfo info = {};
    info.publicKey = std::vector<uint8_t>(PUBLIC_KEY_LEN, 0x01);
    uint64_t index = 0;
    std::vector<uint8_t> publicKey;
    std::vector<uint64_t> templateIds;
    EXPECT_EQ(service.AddExecutor(info, index, publicKey, templateIds), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DeleteExecutor_Success
 * @tc.desc: verify DeleteExecutor_Success
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, DeleteExecutor_Success, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_UNREGISTER_EXECUTOR, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupSuccessResponse(outbuffer, outlen, [](DataParcel*) {});
            return RESULT_SUCCESS;
        }));
    EXPECT_EQ(service.DeleteExecutor(1), RESULT_SUCCESS);
}

/**
 * @tc.name: DeleteExecutor_TaFailed
 * @tc.desc: verify DeleteExecutor_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, DeleteExecutor_TaFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_UNREGISTER_EXECUTOR, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));
    EXPECT_EQ(service.DeleteExecutor(1), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: OpenSession_Success
 * @tc.desc: verify OpenSession_Success
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, OpenSession_Success, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_OPEN_EDITSESSION, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupSuccessResponse(outbuffer, outlen, [](DataParcel *parcel) {
                uint8_t challenge[CHALLENGE_LEN] = {0xAB};
                DataParcelWriteRawData(parcel, challenge, CHALLENGE_LEN);
            });
            return RESULT_SUCCESS;
        }));
    std::vector<uint8_t> challenge;
    EXPECT_EQ(service.OpenSession(100, challenge), RESULT_SUCCESS);
    EXPECT_EQ(challenge.size(), CHALLENGE_LEN);
}

/**
 * @tc.name: CloseSession_Success
 * @tc.desc: verify CloseSession_Success
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, CloseSession_Success, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_CLOSE_EDITSESSION, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupSuccessResponse(outbuffer, outlen, [](DataParcel*) {});
            return RESULT_SUCCESS;
        }));
    EXPECT_EQ(service.CloseSession(100), RESULT_SUCCESS);
}

/**
 * @tc.name: BeginEnrollmentExt_InvalidAuthToken
 * @tc.desc: verify BeginEnrollmentExt_InvalidAuthToken
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, BeginEnrollmentExt_InvalidAuthToken, TestSize.Level0)
{
    UserAuthInterfaceService service;
    std::vector<uint8_t> authToken(1, 0x01);
    HdiEnrollParamExt param = {};
    HdiScheduleInfo info = {};
    EXPECT_EQ(service.BeginEnrollmentExt(authToken, param, info), RESULT_BAD_PARAM);
}

/**
 * @tc.name: BeginEnrollmentExt_TaFailed
 * @tc.desc: verify BeginEnrollmentExt_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, BeginEnrollmentExt_TaFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_BEGIN_ENROLLMENT, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_BREAKOFF_COAUTHSCHEDULE, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupSuccessResponse(outbuffer, outlen, [](DataParcel*) {});
            return RESULT_SUCCESS;
        }));
    std::vector<uint8_t> authToken;
    HdiEnrollParamExt param = {};
    HdiScheduleInfo info = {};
    EXPECT_EQ(service.BeginEnrollmentExt(authToken, param, info), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: UpdateEnrollmentResult_EmptyScheduleResult
 * @tc.desc: verify UpdateEnrollmentResult_EmptyScheduleResult
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, UpdateEnrollmentResult_EmptyScheduleResult, TestSize.Level0)
{
    UserAuthInterfaceService service;
    HdiEnrollResultInfo info = {};
    EXPECT_EQ(service.UpdateEnrollmentResult(100, {}, info), RESULT_BAD_PARAM);
}

/**
 * @tc.name: UpdateEnrollmentResult_GetScheduleTypeFailed
 * @tc.desc: verify UpdateEnrollmentResult_GetScheduleTypeFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, UpdateEnrollmentResult_GetScheduleTypeFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_GET_SCHEDULETYPE, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));
    std::vector<uint8_t> scheduleResult(1, 0x01);
    HdiEnrollResultInfo info = {};
    EXPECT_EQ(service.UpdateEnrollmentResult(100, scheduleResult, info), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: BeginAuthenticationExt_TaFailed
 * @tc.desc: verify BeginAuthenticationExt_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, BeginAuthenticationExt_TaFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_GENERATE_SOLUTION, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));
    HdiAuthParamExt param = {};
    std::vector<HdiScheduleInfo> infos;
    EXPECT_EQ(service.BeginAuthenticationExt(1, param, infos), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: UpdateAuthenticationResult_TaFailed
 * @tc.desc: verify UpdateAuthenticationResult_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, UpdateAuthenticationResult_TaFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_UPDATE_AUTHENTICATION_RESULT, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));
    std::vector<uint8_t> scheduleResult(1, 0x01);
    HdiAuthResultInfo info = {};
    HdiEnrolledState enrolledState = {};
    EXPECT_EQ(service.UpdateAuthenticationResult(1, scheduleResult, info, enrolledState), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: CancelAuthentication_Success
 * @tc.desc: verify CancelAuthentication_Success
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, CancelAuthentication_Success, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_DESTORY_CONTEXTBYID, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupSuccessResponse(outbuffer, outlen, [](DataParcel*) {});
            return RESULT_SUCCESS;
        }));
    EXPECT_EQ(service.CancelAuthentication(1), RESULT_SUCCESS);
}

/**
 * @tc.name: CancelEnrollment_Success
 * @tc.desc: verify CancelEnrollment_Success
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, CancelEnrollment_Success, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_EQ(service.CancelEnrollment(100), RESULT_SUCCESS);
}

/**
 * @tc.name: CancelIdentification_Success
 * @tc.desc: verify CancelIdentification_Success
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, CancelIdentification_Success, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_EQ(service.CancelIdentification(100), RESULT_SUCCESS);
}

/**
 * @tc.name: GetAvailableStatus_Success
 * @tc.desc: verify GetAvailableStatus_Success
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, GetAvailableStatus_Success, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_GET_AVAILABLESTATUS, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupSuccessResponse(outbuffer, outlen, [](DataParcel *parcel) {
                int32_t status = RESULT_SUCCESS;
                DataParcelWriteInt32(parcel, status);
            });
            return RESULT_SUCCESS;
        }));
    int32_t status = 0;
    EXPECT_EQ(service.GetAvailableStatus(100, 1, 1, status), RESULT_SUCCESS);
    EXPECT_EQ(status, RESULT_SUCCESS);
}

/**
 * @tc.name: GetAvailableStatus_TaFailed
 * @tc.desc: verify GetAvailableStatus_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, GetAvailableStatus_TaFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_GET_AVAILABLESTATUS, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));
    int32_t status = 0;
    EXPECT_EQ(service.GetAvailableStatus(100, 1, 1, status), RESULT_SUCCESS);
    EXPECT_EQ(status, RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: DeleteUser_InvalidAuthToken
 * @tc.desc: verify DeleteUser_InvalidAuthToken
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, DeleteUser_InvalidAuthToken, TestSize.Level0)
{
    UserAuthInterfaceService service;
    std::vector<uint8_t> authToken(1, 0x01);
    std::vector<CredentialInfo> deletedInfos;
    std::vector<uint8_t> rootSecret;
    EXPECT_EQ(service.DeleteUser(100, authToken, deletedInfos, rootSecret), RESULT_VERIFY_TOKEN_FAIL);
}

/**
 * @tc.name: DeleteUser_TaFailed
 * @tc.desc: verify DeleteUser_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, DeleteUser_TaFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_DELETE_USER, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));
    std::vector<uint8_t> authToken(sizeof(UserAuthTokenHal), 0);
    std::vector<CredentialInfo> deletedInfos;
    std::vector<uint8_t> rootSecret;
    EXPECT_EQ(service.DeleteUser(100, authToken, deletedInfos, rootSecret), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: GetUserInfo_Success
 * @tc.desc: verify GetUserInfo_Success
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, GetUserInfo_Success, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_GET_USERINFO, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupSuccessResponse(outbuffer, outlen, [](DataParcel *parcel) {
                uint64_t secureUid = 12345;
                uint64_t pinSubType = 1;
                uint32_t enrolledNum = 0;
                DataParcelWriteUint64(parcel, secureUid);
                DataParcelWriteUint64(parcel, pinSubType);
                DataParcelWriteUint32(parcel, enrolledNum);
            });
            return RESULT_SUCCESS;
        }));
    uint64_t secureUid = 0;
    int32_t pinSubType = 0;
    std::vector<EnrolledInfo> enrolledInfos;
    EXPECT_EQ(service.GetUserInfo(100, secureUid, pinSubType, enrolledInfos), RESULT_SUCCESS);
    EXPECT_EQ(secureUid, 12345);
    EXPECT_EQ(pinSubType, 1);
}

/**
 * @tc.name: GetUserInfo_TaFailed
 * @tc.desc: verify GetUserInfo_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, GetUserInfo_TaFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_GET_USERINFO, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));
    uint64_t secureUid = 0;
    int32_t pinSubType = 0;
    std::vector<EnrolledInfo> enrolledInfos;
    EXPECT_EQ(service.GetUserInfo(100, secureUid, pinSubType, enrolledInfos), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: VerifyAuthToken_InvalidTokenSize
 * @tc.desc: verify VerifyAuthToken_InvalidTokenSize
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, VerifyAuthToken_InvalidTokenSize, TestSize.Level0)
{
    UserAuthInterfaceService service;
    std::vector<uint8_t> tokenIn(1, 0x01);
    UserAuthTokenPlain tokenPlain = {};
    std::vector<uint8_t> rootSecret;
    EXPECT_EQ(service.VerifyAuthToken(tokenIn, 1000, tokenPlain, rootSecret), RESULT_BAD_PARAM);
}

/**
 * @tc.name: VerifyAuthToken_Success
 * @tc.desc: verify VerifyAuthToken_Success
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, VerifyAuthToken_Success, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_VERIFY_USERAUTH, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupSuccessResponse(outbuffer, outlen, [](DataParcel *parcel) {
                uint8_t tokenPlainData[sizeof(UserAuthTokenPlainHal)] = {0};
                DataParcelWriteRawData(parcel, tokenPlainData, sizeof(tokenPlainData));
                uint64_t timeInterval = 0;
                DataParcelWriteUint64(parcel, timeInterval);
                uint32_t rootSecretSize = ROOT_SECRET_LEN;
                DataParcelWriteUint32(parcel, rootSecretSize);
                uint8_t rootSecretData[ROOT_SECRET_LEN] = {0xAB};
                DataParcelWriteRawData(parcel, rootSecretData, ROOT_SECRET_LEN);
            });
            return RESULT_SUCCESS;
        }));
    std::vector<uint8_t> tokenIn(sizeof(UserAuthTokenHal), 0);
    UserAuthTokenPlain tokenPlain = {};
    std::vector<uint8_t> rootSecret;
    EXPECT_EQ(service.VerifyAuthToken(tokenIn, 1000, tokenPlain, rootSecret), RESULT_SUCCESS);
    EXPECT_EQ(rootSecret.size(), ROOT_SECRET_LEN);
    EXPECT_EQ(rootSecret[0], 0xAB);
}

/**
 * @tc.name: VerifyAuthToken_TaFailed
 * @tc.desc: verify VerifyAuthToken_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, VerifyAuthToken_TaFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_VERIFY_USERAUTH, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));
    std::vector<uint8_t> tokenIn(sizeof(UserAuthTokenHal), 0);
    UserAuthTokenPlain tokenPlain = {};
    std::vector<uint8_t> rootSecret;
    EXPECT_EQ(service.VerifyAuthToken(tokenIn, 1000, tokenPlain, rootSecret), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: GetCredential_TaFailed
 * @tc.desc: verify GetCredential_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, GetCredential_TaFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_QUERY_CREDENTIAL, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));
    std::vector<CredentialInfo> infos;
    EXPECT_EQ(service.GetCredential(100, 1, infos), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: GetEnrolledState_Success
 * @tc.desc: verify GetEnrolledState_Success
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, GetEnrolledState_Success, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_GET_ENROLLEDSTATE, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupSuccessResponse(outbuffer, outlen, [](DataParcel *parcel) {
                uint64_t credentialDigest = 0xABCD;
                uint16_t credentialCount = 2;
                DataParcelWriteUint64(parcel, credentialDigest);
                DataParcelWriteUint16(parcel, credentialCount);
            });
            return RESULT_SUCCESS;
        }));
    EnrolledState enrolledState = {};
    EXPECT_EQ(service.GetEnrolledState(100, 1, enrolledState), RESULT_SUCCESS);
    EXPECT_EQ(enrolledState.credentialDigest, 0xABCD);
    EXPECT_EQ(enrolledState.credentialCount, 2);
}

/**
 * @tc.name: GetEnrolledState_TaFailed
 * @tc.desc: verify GetEnrolledState_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, GetEnrolledState_TaFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_GET_ENROLLEDSTATE, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));
    EnrolledState enrolledState = {};
    EXPECT_EQ(service.GetEnrolledState(100, 1, enrolledState), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: GetAllUserInfo_Success
 * @tc.desc: verify GetAllUserInfo_Success
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, GetAllUserInfo_Success, TestSize.Level0)
{
    UserAuthInterfaceService service;
    std::vector<HdiUserInfo> userInfos;
    EXPECT_EQ(service.GetAllUserInfo(userInfos), RESULT_SUCCESS);
}

/**
 * @tc.name: GetValidSolution_TaFailed
 * @tc.desc: verify GetValidSolution_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, GetValidSolution_TaFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_GET_VALID_SOLUTION, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));
    std::vector<int32_t> authTypes = {1};
    std::vector<int32_t> validTypes;
    EXPECT_EQ(service.GetValidSolution(100, authTypes, 1, validTypes), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: CheckReuseUnlockResult_TaFailed
 * @tc.desc: verify CheckReuseUnlockResult_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, CheckReuseUnlockResult_TaFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_CHECK_REUSEUNLOCKRESULT, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));
    ReuseUnlockParam param = {};
    param.authTypes = {1};
    param.reuseUnlockResultDuration = 1000;
    param.reuseUnlockResultMode = AUTH_TYPE_RELEVANT;
    ReuseUnlockInfo result = {};
    EXPECT_EQ(service.CheckReuseUnlockResult(param, result), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: SetGlobalConfigParam_TaFailed
 * @tc.desc: verify SetGlobalConfigParam_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, SetGlobalConfigParam_TaFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_SET_GLOBALCONFIGPARAM, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));
    HdiGlobalConfigParam param = {};
    param.type = ENABLE_STATUS;
    param.authTypes = {1};
    param.value.enableStatus = true;
    EXPECT_EQ(service.SetGlobalConfigParam(param), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: GetCredentialById_TaFailed
 * @tc.desc: verify GetCredentialById_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, GetCredentialById_TaFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_QUERY_CREDENTIALBYID, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));
    CredentialInfo info = {};
    EXPECT_EQ(service.GetCredentialById(1, info), RESULT_GENERAL_ERROR);
}

/**
 * @tc.name: UpdateAbandonResult_EmptyScheduleResult
 * @tc.desc: verify UpdateAbandonResult_EmptyScheduleResult
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, UpdateAbandonResult_EmptyScheduleResult, TestSize.Level0)
{
    UserAuthInterfaceService service;
    std::vector<CredentialInfo> infos;
    EXPECT_EQ(service.UpdateAbandonResult(100, {}, infos), RESULT_BAD_PARAM);
}

/**
 * @tc.name: UpdateAbandonResult_TaFailed
 * @tc.desc: verify UpdateAbandonResult_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, UpdateAbandonResult_TaFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_UPDATE_ABANDONRESULTFUNC, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));
    std::vector<uint8_t> scheduleResult(1, 0x01);
    std::vector<CredentialInfo> infos;
    EXPECT_EQ(service.UpdateAbandonResult(100, scheduleResult, infos), RESULT_ERR_TA_FAILED);
}

/**
 * @tc.name: ClearUnavailableCredential_TaFailed
 * @tc.desc: verify ClearUnavailableCredential ignores per-user TA failure and still
 *   succeeds (best-effort semantics: server `continue`s on error, returns SUCCESS).
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, ClearUnavailableCredential_TaFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_CLEAR_UNAVAILABLECREDENTIALFUNC, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));
    std::vector<int32_t> userIds = {100};
    std::vector<CredentialInfo> infos;
    EXPECT_EQ(service.ClearUnavailableCredential(userIds, infos), RESULT_SUCCESS);
    EXPECT_EQ(infos.size(), 0);
}

/**
 * @tc.name: GetAllExtUserInfo_TaFailed
 * @tc.desc: verify GetAllExtUserInfo_TaFailed
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(UserAuthInterfaceServiceTeeTest, GetAllExtUserInfo_TaFailed, TestSize.Level0)
{
    UserAuthInterfaceService service;
    EXPECT_CALL(*mockClientAppNode_, WriteAndRead(CMD_QUERY_ALLEXTUSERINFO, _, _, _, _))
        .WillOnce(Invoke([this](uint16_t, uint8_t*, uint32_t, uint8_t *outbuffer, uint32_t *outlen) {
            SetupErrorResponse(outbuffer, outlen, RESULT_ERR_TA_FAILED);
            return RESULT_SUCCESS;
        }));
    std::vector<HdiExtUserInfo> userInfos;
    EXPECT_EQ(service.GetAllExtUserInfo(userInfos), RESULT_GENERAL_ERROR);
}
} // namespace UserAuth
} // namespace HDI
} // namespace OHOS
