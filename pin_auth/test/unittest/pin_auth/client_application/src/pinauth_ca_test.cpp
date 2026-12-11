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

#include "pinauth_ca_test.h"

#include <cstring>
#include <gtest/gtest.h>
#include <vector>

#include "buffer.h"
#include "client_application_node.h"
#include "client_application_type.h"
#include "data_parcel.h"
#include "defines.h"
#include "pinauth_ca.h"
#include "securec.h"

namespace OHOS {
namespace UserIam {
namespace PinAuth {
using namespace testing;
using namespace testing::ext;

namespace {
static ResultCode g_mockReturnValue = RESULT_SUCCESS;
static uint8_t g_mockResponseBuffer[DATA_PARCEL_MAX_BUF_SIZE];
static uint32_t g_mockResponseLen = 0;
static const uint64_t TEST_SUB_TYPE = 10010;

static void ResetMock()
{
    g_mockReturnValue = RESULT_SUCCESS;
    g_mockResponseLen = 0;
    (void)memset_s(g_mockResponseBuffer, sizeof(g_mockResponseBuffer), 0, sizeof(g_mockResponseBuffer));
}

static void BuildResponseHeader(ResultCode result)
{
    DataParcel parcel;
    DataParcelInit(&parcel, g_mockResponseBuffer, sizeof(g_mockResponseBuffer));
    (void)DataParcelWriteInt32(&parcel, static_cast<int32_t>(result));
    g_mockResponseLen = static_cast<uint32_t>(parcel.bufferCur - parcel.bufferBase);
}

static void BuildOtherSuccessResponse(DataParcel &parcel, uint32_t cmd)
{
    switch (cmd) {
        case CMD_SEND_MESSAGETOCOLLECTOR: {
            AlgoParamOut algoParamOut = {};
            (void)DataParcelWriteRawData(&parcel, &algoParamOut, sizeof(AlgoParamOut));
            break;
        }
        case CMD_QUERYPIN_INFO: {
            PinCredentialInfos info = {};
            (void)DataParcelWriteRawData(&parcel, &info, sizeof(PinCredentialInfos));
            break;
        }
        case CMD_GET_ALLINONE_EXECUTORINFO:
        case CMD_GET_COLLECTOREXECUTORINFO:
        case CMD_GET_VERIFIEREXECUTORINFO: {
            PinExecutorInfo info = {};
            (void)DataParcelWriteRawData(&parcel, &info, sizeof(PinExecutorInfo));
            break;
        }
        case CMD_COLLECT:
        case CMD_SET_DATATOCOLLECTOR: {
            uint8_t data[16] = {0};
            (void)DataParcelWriteUint32(&parcel, sizeof(data)); // msgSize
            (void)DataParcelWriteRawData(&parcel, data, sizeof(data));
            break;
        }
        case CMD_AUTH_VERIFIER:
        case CMD_SEND_MESSAGETOVERIFIER: {
            (void)DataParcelWriteUint32(&parcel, 0); // msgRepSize = 0
            (void)DataParcelWriteBool(&parcel, true); // isAuthEnd
            (void)DataParcelWriteInt32(&parcel, 0); // authResult
            break;
        }
        default:
            break;
    }
}
static void BuildSuccessResponse(uint32_t cmd)
{
    DataParcel parcel;
    DataParcelInit(&parcel, g_mockResponseBuffer, sizeof(g_mockResponseBuffer));
    (void)DataParcelWriteInt32(&parcel, static_cast<int32_t>(RESULT_SUCCESS));

    switch (cmd) {
        case CMD_ENROLL_PIN:
        case CMD_ABANDON_PIN: {
            uint8_t data[16] = {0};
            (void)DataParcelWriteUint32(&parcel, sizeof(data)); // contentSize
            (void)DataParcelWriteUint32(&parcel, sizeof(data)); // maxSize
            (void)DataParcelWriteRawData(&parcel, data, sizeof(data));
            break;
        }
        case CMD_AUTH_PIN: {
            uint8_t data[16] = {0};
            (void)DataParcelWriteUint32(&parcel, sizeof(data)); // contentSize
            (void)DataParcelWriteUint32(&parcel, sizeof(data)); // maxSize
            (void)DataParcelWriteRawData(&parcel, data, sizeof(data));
            (void)DataParcelWriteInt32(&parcel, 0); // compareRet
            break;
        }
        case CMD_GENERATE_ALGOPARAMETER: {
            uint8_t algoParam[CONST_SALT_LEN] = {0};
            (void)DataParcelWriteUint32(&parcel, CONST_SALT_LEN); // algoParameterLength
            (void)DataParcelWriteRawData(&parcel, algoParam, CONST_SALT_LEN);
            (void)DataParcelWriteUint32(&parcel, 1); // algoVersion
            break;
        }
        case CMD_AUTH_ALLINONE: {
            uint8_t salt[CONST_SALT_LEN] = {0};
            uint8_t challenge[CONST_CHALLENGE_LEN] = {0};
            (void)DataParcelWriteUint32(&parcel, 1); // algoVersion
            (void)DataParcelWriteUint64(&parcel, TEST_SUB_TYPE); // subType
            (void)DataParcelWriteRawData(&parcel, salt, CONST_SALT_LEN);
            (void)DataParcelWriteRawData(&parcel, challenge, CONST_CHALLENGE_LEN);
            break;
        }
        default: {
            BuildOtherSuccessResponse(parcel, cmd);
            break;
        }
    }
    g_mockResponseLen = static_cast<uint32_t>(parcel.bufferCur - parcel.bufferBase);
}
} // namespace

ResultCode ClientApplicationNodeWriteAndRead(uint32_t cmd, uint8_t *inbuffer, uint32_t len,
    uint8_t *outbuffer, uint32_t *outlen)
{
    (void)cmd;
    (void)inbuffer;
    (void)len;

    if (outbuffer == nullptr || outlen == nullptr) {
        return RESULT_BAD_PARAM;
    }
    if (g_mockReturnValue != RESULT_SUCCESS) {
        *outlen = 0;
        return g_mockReturnValue;
    }

    // Clamp the response length to the mock buffer capacity so a malformed test
    // payload can never drive an out-of-bounds read in memcpy_s.
    uint32_t copyLen = g_mockResponseLen;
    if (copyLen > sizeof(g_mockResponseBuffer)) {
        copyLen = sizeof(g_mockResponseBuffer);
    }
    if (copyLen > 0) {
        (void)memcpy_s(outbuffer, DATA_PARCEL_MAX_BUF_SIZE, g_mockResponseBuffer, copyLen);
        *outlen = copyLen;
    } else {
        *outlen = 0;
    }
    return RESULT_SUCCESS;
}

void PinAuthCaTest::SetUpTestCase() {}
void PinAuthCaTest::TearDownTestCase() {}
void PinAuthCaTest::SetUp() { ResetMock(); }
void PinAuthCaTest::TearDown() {}

/**
 * @tc.name: DoEnrollPin_Success
 * @tc.desc: verify DoEnrollPin success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoEnrollPin_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_ENROLL_PIN);
    PinEnrollParam param = {};
    uint8_t buf[32] = {0};
    Buffer retTlv = { buf, 0, sizeof(buf) };
    ResultCode ret = DoEnrollPin(&param, &retTlv);
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoEnrollPin_NodeFailed
 * @tc.desc: verify DoEnrollPin when ClientApplicationNodeWriteAndRead fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoEnrollPin_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    PinEnrollParam param = {};
    uint8_t buf[32] = {0};
    Buffer retTlv = { buf, 0, sizeof(buf) };
    ResultCode ret = DoEnrollPin(&param, &retTlv);
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoEnrollPin_ReadFailed
 * @tc.desc: verify DoEnrollPin when response data is incomplete
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoEnrollPin_ReadFailed, TestSize.Level1)
{
    BuildResponseHeader(RESULT_SUCCESS);
    PinEnrollParam param = {};
    uint8_t buf[32] = {0};
    Buffer retTlv = { buf, 0, sizeof(buf) };
    ResultCode ret = DoEnrollPin(&param, &retTlv);
    EXPECT_EQ(ret, RESULT_ERR_READ_FAILED);
}

/**
 * @tc.name: DoGenerateAlgoParameter_Success
 * @tc.desc: verify DoGenerateAlgoParameter success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoGenerateAlgoParameter_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_GENERATE_ALGOPARAMETER);
    uint8_t algoParam[CONST_SALT_LEN] = {0};
    uint32_t algoParamLen = CONST_SALT_LEN;
    uint32_t algoVersion = 0;
    uint8_t deviceId[16] = {0};
    int32_t ret = DoGenerateAlgoParameter(algoParam, &algoParamLen, &algoVersion, deviceId, sizeof(deviceId));
    EXPECT_EQ(ret, RESULT_SUCCESS);
    EXPECT_EQ(algoVersion, 1);
}

/**
 * @tc.name: DoGenerateAlgoParameter_NodeFailed
 * @tc.desc: verify DoGenerateAlgoParameter when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoGenerateAlgoParameter_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    uint8_t algoParam[CONST_SALT_LEN] = {0};
    uint32_t algoParamLen = CONST_SALT_LEN;
    uint32_t algoVersion = 0;
    uint8_t deviceId[16] = {0};
    int32_t ret = DoGenerateAlgoParameter(algoParam, &algoParamLen, &algoVersion, deviceId, sizeof(deviceId));
    EXPECT_EQ(ret, static_cast<int32_t>(RESULT_GENERAL_ERROR));
}

/**
 * @tc.name: DoAllInOneAuth_Success
 * @tc.desc: verify DoAllInOneAuth success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoAllInOneAuth_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_AUTH_ALLINONE);
    AlgoParamOut algoParam = {};
    uint8_t extraInfo[16] = {0};
    ResultCode ret = DoAllInOneAuth(1, 1, extraInfo, sizeof(extraInfo), &algoParam);
    EXPECT_EQ(ret, RESULT_SUCCESS);
    EXPECT_EQ(algoParam.subType, TEST_SUB_TYPE);
}

/**
 * @tc.name: DoAllInOneAuth_NodeFailed
 * @tc.desc: verify DoAllInOneAuth when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoAllInOneAuth_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    AlgoParamOut algoParam = {};
    uint8_t extraInfo[16] = {0};
    ResultCode ret = DoAllInOneAuth(1, 1, extraInfo, sizeof(extraInfo), &algoParam);
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoAuthPin_Success
 * @tc.desc: verify DoAuthPin success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoAuthPin_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_AUTH_PIN);
    PinAuthParam param = {};
    uint8_t extraBuf[32] = {0};
    Buffer extra = { extraBuf, 16, sizeof(extraBuf) };
    uint8_t retBuf[32] = {0};
    Buffer retTlv = { retBuf, 0, sizeof(retBuf) };
    ResultCode compareRet = RESULT_GENERAL_ERROR;
    ResultCode ret = DoAuthPin(&param, &extra, &retTlv, &compareRet);
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoAuthPin_NodeFailed
 * @tc.desc: verify DoAuthPin when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoAuthPin_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    PinAuthParam param = {};
    uint8_t extraBuf[32] = {0};
    Buffer extra = { extraBuf, 16, sizeof(extraBuf) };
    uint8_t retBuf[32] = {0};
    Buffer retTlv = { retBuf, 0, sizeof(retBuf) };
    ResultCode compareRet = RESULT_GENERAL_ERROR;
    ResultCode ret = DoAuthPin(&param, &extra, &retTlv, &compareRet);
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoQueryPinInfo_Success
 * @tc.desc: verify DoQueryPinInfo success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoQueryPinInfo_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_QUERYPIN_INFO);
    PinCredentialInfos info = {};
    int32_t ret = DoQueryPinInfo(1, &info);
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoQueryPinInfo_NodeFailed
 * @tc.desc: verify DoQueryPinInfo when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoQueryPinInfo_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    PinCredentialInfos info = {};
    int32_t ret = DoQueryPinInfo(1, &info);
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoDeleteTemplate_Success
 * @tc.desc: verify DoDeleteTemplate success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoDeleteTemplate_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_DELETE_TEMPLATE);
    ResultCode ret = DoDeleteTemplate(1);
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoDeleteTemplate_NodeFailed
 * @tc.desc: verify DoDeleteTemplate when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoDeleteTemplate_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    ResultCode ret = DoDeleteTemplate(1);
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoGetAllInOneExecutorInfo_Success
 * @tc.desc: verify DoGetAllInOneExecutorInfo success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoGetAllInOneExecutorInfo_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_GET_ALLINONE_EXECUTORINFO);
    PinExecutorInfo info = {};
    ResultCode ret = DoGetAllInOneExecutorInfo(&info);
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoGetAllInOneExecutorInfo_NodeFailed
 * @tc.desc: verify DoGetAllInOneExecutorInfo when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoGetAllInOneExecutorInfo_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    PinExecutorInfo info = {};
    ResultCode ret = DoGetAllInOneExecutorInfo(&info);
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoGetCollectorExecutorInfo_Success
 * @tc.desc: verify DoGetCollectorExecutorInfo success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoGetCollectorExecutorInfo_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_GET_COLLECTOREXECUTORINFO);
    PinExecutorInfo info = {};
    int32_t ret = DoGetCollectorExecutorInfo(&info);
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoGetCollectorExecutorInfo_NodeFailed
 * @tc.desc: verify DoGetCollectorExecutorInfo when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoGetCollectorExecutorInfo_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    PinExecutorInfo info = {};
    int32_t ret = DoGetCollectorExecutorInfo(&info);
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoGetVerifierExecutorInfo_Success
 * @tc.desc: verify DoGetVerifierExecutorInfo success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoGetVerifierExecutorInfo_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_GET_VERIFIEREXECUTORINFO);
    PinExecutorInfo info = {};
    ResultCode ret = DoGetVerifierExecutorInfo(&info);
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoGetVerifierExecutorInfo_NodeFailed
 * @tc.desc: verify DoGetVerifierExecutorInfo when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoGetVerifierExecutorInfo_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    PinExecutorInfo info = {};
    ResultCode ret = DoGetVerifierExecutorInfo(&info);
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoSetAllInOneFwkParam_Success
 * @tc.desc: verify DoSetAllInOneFwkParam success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoSetAllInOneFwkParam_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_SET_ALLINONEFWKPARAM);
    uint8_t pubKey[32] = {0};
    ResultCode ret = DoSetAllInOneFwkParam(nullptr, 0, pubKey, sizeof(pubKey));
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoSetAllInOneFwkParam_NodeFailed
 * @tc.desc: verify DoSetAllInOneFwkParam when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoSetAllInOneFwkParam_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    uint8_t pubKey[32] = {0};
    ResultCode ret = DoSetAllInOneFwkParam(nullptr, 0, pubKey, sizeof(pubKey));
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoWriteAntiBruteInfoToFile_Success
 * @tc.desc: verify DoWriteAntiBruteInfoToFile success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoWriteAntiBruteInfoToFile_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_WRITE_ANTIBRUTEINFO);
    ResultCode ret = DoWriteAntiBruteInfoToFile(1);
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoWriteAntiBruteInfoToFile_NodeFailed
 * @tc.desc: verify DoWriteAntiBruteInfoToFile when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoWriteAntiBruteInfoToFile_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    ResultCode ret = DoWriteAntiBruteInfoToFile(1);
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoSetCollectorFwkParam_Success
 * @tc.desc: verify DoSetCollectorFwkParam success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoSetCollectorFwkParam_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_SET_COLLECTORFWKPARAM);
    uint8_t pubKey[32] = {0};
    int32_t ret = DoSetCollectorFwkParam(pubKey, sizeof(pubKey));
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoSetCollectorFwkParam_NodeFailed
 * @tc.desc: verify DoSetCollectorFwkParam when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoSetCollectorFwkParam_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    uint8_t pubKey[32] = {0};
    int32_t ret = DoSetCollectorFwkParam(pubKey, sizeof(pubKey));
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoCollect_Success
 * @tc.desc: verify DoCollect success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoCollect_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_COLLECT);
    uint8_t extraInfo[16] = {0};
    uint8_t msg[32] = {0};
    uint32_t msgSize = sizeof(msg);
    int32_t ret = DoCollect(1, extraInfo, sizeof(extraInfo), msg, &msgSize);
    EXPECT_EQ(ret, RESULT_SUCCESS);
    EXPECT_EQ(msgSize, 16);
}

/**
 * @tc.name: DoCollect_NodeFailed
 * @tc.desc: verify DoCollect when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoCollect_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    uint8_t extraInfo[16] = {0};
    uint8_t msg[32] = {0};
    uint32_t msgSize = sizeof(msg);
    int32_t ret = DoCollect(1, extraInfo, sizeof(extraInfo), msg, &msgSize);
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoCancelCollect_Success
 * @tc.desc: verify DoCancelCollect success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoCancelCollect_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_CANCEL_COLLECT);
    int32_t ret = DoCancelCollect();
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoCancelCollect_NodeFailed
 * @tc.desc: verify DoCancelCollect when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoCancelCollect_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    int32_t ret = DoCancelCollect();
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoSendMessageToCollector_Success
 * @tc.desc: verify DoSendMessageToCollector success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoSendMessageToCollector_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_SEND_MESSAGETOCOLLECTOR);
    uint8_t msg[16] = {0};
    AlgoParamOut algoParam = {};
    int32_t ret = DoSendMessageToCollector(1, msg, sizeof(msg), &algoParam);
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoSendMessageToCollector_NodeFailed
 * @tc.desc: verify DoSendMessageToCollector when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoSendMessageToCollector_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    uint8_t msg[16] = {0};
    AlgoParamOut algoParam = {};
    int32_t ret = DoSendMessageToCollector(1, msg, sizeof(msg), &algoParam);
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoSetDataToCollector_Success
 * @tc.desc: verify DoSetDataToCollector success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoSetDataToCollector_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_SET_DATATOCOLLECTOR);
    uint8_t pinData[16] = {0};
    uint8_t msg[32] = {0};
    uint32_t msgSize = sizeof(msg);
    int32_t ret = DoSetDataToCollector(1, pinData, sizeof(pinData), msg, &msgSize);
    EXPECT_EQ(ret, RESULT_SUCCESS);
    EXPECT_EQ(msgSize, 16);
}

/**
 * @tc.name: DoSetDataToCollector_NodeFailed
 * @tc.desc: verify DoSetDataToCollector when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoSetDataToCollector_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    uint8_t pinData[16] = {0};
    uint8_t msg[32] = {0};
    uint32_t msgSize = sizeof(msg);
    int32_t ret = DoSetDataToCollector(1, pinData, sizeof(pinData), msg, &msgSize);
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoSetVerifierFwkParam_Success
 * @tc.desc: verify DoSetVerifierFwkParam success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoSetVerifierFwkParam_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_SET_VERIFIERFWKPARAM);
    uint8_t pubKey[32] = {0};
    int32_t ret = DoSetVerifierFwkParam(pubKey, sizeof(pubKey));
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoSetVerifierFwkParam_NodeFailed
 * @tc.desc: verify DoSetVerifierFwkParam when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoSetVerifierFwkParam_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    uint8_t pubKey[32] = {0};
    int32_t ret = DoSetVerifierFwkParam(pubKey, sizeof(pubKey));
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoVerifierAuth_Success
 * @tc.desc: verify DoVerifierAuth success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoVerifierAuth_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_AUTH_VERIFIER);
    uint8_t msgIn[16] = {0};
    uint8_t msgOut[32] = {0};
    VerifierMsg verifierMsg = {
        msgIn,
        sizeof(msgIn),
        msgOut,
        sizeof(msgOut),
        false,
        0,
    };
    int32_t ret = DoVerifierAuth(1, 1, &verifierMsg);
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoVerifierAuth_NodeFailed
 * @tc.desc: verify DoVerifierAuth when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoVerifierAuth_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    uint8_t msgIn[16] = {0};
    uint8_t msgOut[32] = {0};
    VerifierMsg verifierMsg = {
        msgIn,
        sizeof(msgIn),
        msgOut,
        sizeof(msgOut),
        false,
        0,
    };
    int32_t ret = DoVerifierAuth(1, 1, &verifierMsg);
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoCancelVerifierAuth_Success
 * @tc.desc: verify DoCancelVerifierAuth success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoCancelVerifierAuth_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_CANCEL_VERIFIERAUTH);
    int32_t ret = DoCancelVerifierAuth();
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoCancelVerifierAuth_NodeFailed
 * @tc.desc: verify DoCancelVerifierAuth when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoCancelVerifierAuth_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    int32_t ret = DoCancelVerifierAuth();
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoSendMessageToVerifier_Success
 * @tc.desc: verify DoSendMessageToVerifier success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoSendMessageToVerifier_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_SEND_MESSAGETOVERIFIER);
    uint8_t msgIn[16] = {0};
    uint8_t msgOut[32] = {0};
    VerifierMsg verifierMsg = {
        msgIn,
        sizeof(msgIn),
        msgOut,
        sizeof(msgOut),
        false,
        0,
    };
    int32_t ret = DoSendMessageToVerifier(1, &verifierMsg);
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoSendMessageToVerifier_NodeFailed
 * @tc.desc: verify DoSendMessageToVerifier when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoSendMessageToVerifier_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    uint8_t msgIn[16] = {0};
    uint8_t msgOut[32] = {0};
    VerifierMsg verifierMsg = {
        msgIn,
        sizeof(msgIn),
        msgOut,
        sizeof(msgOut),
        false,
        0,
    };
    int32_t ret = DoSendMessageToVerifier(1, &verifierMsg);
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoAbandonPin_Success
 * @tc.desc: verify DoAbandonPin success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoAbandonPin_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_ABANDON_PIN);
    PinAbandonParam param = { 1, 1 };
    uint8_t extraBuf[32] = {0};
    Buffer extraInfo = { extraBuf, 16, sizeof(extraBuf) };
    uint8_t retBuf[32] = {0};
    Buffer retTlv = { retBuf, 0, sizeof(retBuf) };
    ResultCode ret = DoAbandonPin(&param, &extraInfo, &retTlv);
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoAbandonPin_NodeFailed
 * @tc.desc: verify DoAbandonPin when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoAbandonPin_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    PinAbandonParam param = { 1, 1 };
    uint8_t extraBuf[32] = {0};
    Buffer extraInfo = { extraBuf, 16, sizeof(extraBuf) };
    uint8_t retBuf[32] = {0};
    Buffer retTlv = { retBuf, 0, sizeof(retBuf) };
    ResultCode ret = DoAbandonPin(&param, &extraInfo, &retTlv);
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoRestartLockoutDuration_Success
 * @tc.desc: verify DoRestartLockoutDuration success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoRestartLockoutDuration_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_RESTART_LOCKOUT_DURATION);
    ResultCode ret = DoRestartLockoutDuration(100);
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoRestartLockoutDuration_NodeFailed
 * @tc.desc: verify DoRestartLockoutDuration when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoRestartLockoutDuration_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    ResultCode ret = DoRestartLockoutDuration(100);
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoInit_Success
 * @tc.desc: verify DoInit success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoInit_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_DO_INIT);
    ResultCode ret = DoInit();
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoInit_NodeFailed
 * @tc.desc: verify DoInit when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoInit_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    ResultCode ret = DoInit();
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DoClose_Success
 * @tc.desc: verify DoClose success path
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoClose_Success, TestSize.Level1)
{
    BuildSuccessResponse(CMD_DO_CLOSE);
    ResultCode ret = DoClose();
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoClose_NodeFailed
 * @tc.desc: verify DoClose when node fails
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoClose_NodeFailed, TestSize.Level1)
{
    g_mockReturnValue = RESULT_GENERAL_ERROR;
    ResultCode ret = DoClose();
    EXPECT_EQ(ret, RESULT_ERR_CA_FAILED);
}

/**
 * @tc.name: DestroyAllInOneKeyPair_Success
 * @tc.desc: verify DestroyAllInOneKeyPair always returns success
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DestroyAllInOneKeyPair_Success, TestSize.Level1)
{
    ResultCode ret = DestroyAllInOneKeyPair();
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: DoAllInOneAuth_ReadFailed
 * @tc.desc: verify DoAllInOneAuth when response data is incomplete
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoAllInOneAuth_ReadFailed, TestSize.Level1)
{
    DataParcel parcel;
    DataParcelInit(&parcel, g_mockResponseBuffer, sizeof(g_mockResponseBuffer));
    (void)DataParcelWriteInt32(&parcel, static_cast<int32_t>(RESULT_SUCCESS));
    (void)DataParcelWriteUint32(&parcel, 1); // algoVersion
    // missing subType and following fields
    g_mockResponseLen = static_cast<uint32_t>(parcel.bufferCur - parcel.bufferBase);
    AlgoParamOut algoParam = {};
    uint8_t extraInfo[16] = {0};
    ResultCode ret = DoAllInOneAuth(1, 1, extraInfo, sizeof(extraInfo), &algoParam);
    EXPECT_EQ(ret, RESULT_ERR_READ_FAILED);
}

/**
 * @tc.name: DoVerifierAuth_ReadFailed
 * @tc.desc: verify DoVerifierAuth when response data is incomplete
 * @tc.type: FUNC
 */
HWTEST_F(PinAuthCaTest, DoVerifierAuth_ReadFailed, TestSize.Level1)
{
    DataParcel parcel;
    DataParcelInit(&parcel, g_mockResponseBuffer, sizeof(g_mockResponseBuffer));
    (void)DataParcelWriteInt32(&parcel, static_cast<int32_t>(RESULT_SUCCESS));
    (void)DataParcelWriteUint32(&parcel, 100); // msgRepSize > msgOutSize (32)
    g_mockResponseLen = static_cast<uint32_t>(parcel.bufferCur - parcel.bufferBase);
    uint8_t msgIn[16] = {0};
    uint8_t msgOut[32] = {0};
    VerifierMsg verifierMsg = {
        msgIn,
        sizeof(msgIn),
        msgOut,
        sizeof(msgOut),
        false,
        0,
    };
    int32_t ret = DoVerifierAuth(1, 1, &verifierMsg);
    EXPECT_EQ(ret, RESULT_ERR_READ_FAILED);
}

} // namespace PinAuth
} // namespace UserIam
} // namespace OHOS
