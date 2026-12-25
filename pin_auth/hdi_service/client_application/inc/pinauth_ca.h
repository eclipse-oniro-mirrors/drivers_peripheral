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

#ifndef PINAUTH_CA
#define PINAUTH_CA

#include <string>
#include <unistd.h>
#include "data_parcel.h"
#include "parameter_type.h"
#include "securec.h"

namespace OHOS {
namespace UserIam {
namespace PinAuth {

#define CONST_PIN_DATA_LEN 64U
#define CONST_SALT_LEN 32U
#define CONST_CHALLENGE_LEN 32
#define ED25519_FIX_PUBKEY_BUFFER_SIZE 32

typedef struct AlgoParamOut {
    uint32_t algoVersion;
    uint64_t subType;
    uint8_t algoParameter[CONST_SALT_LEN];
    uint8_t challenge[CONST_CHALLENGE_LEN];
} AlgoParamOut;

typedef struct {
    uint64_t subType;
    uint32_t remainTimes;
    uint32_t freezeTime;
    int32_t nextFailLockoutDuration;
    uint32_t credentialLength;
} PinCredentialInfos;

typedef struct PinExecutorInfo {
    uint32_t esl;
    uint8_t pubKey[ED25519_FIX_PUBKEY_BUFFER_SIZE];
    uint32_t maxTemplateAcl;
} PinExecutorInfo;

typedef struct VerifierMsg {
    uint8_t *msgIn;
    uint32_t msgInSize;
    uint8_t *msgOut;
    uint32_t msgOutSize;
    bool isAuthEnd;
    int32_t authResult;
} VerifierMsg;

typedef struct {
    uint64_t scheduleId;
    uint64_t templateId;
} PinAbandonParam;

typedef struct {
    uint64_t oldTemplateId;
    uint64_t newTemplateId;
    Buffer *oldRootSecret;
    Buffer *newRootSecret;
} PinAbandonExtraInfo;

ResultCode DoEnrollPin(PinEnrollParam *pinEnrollParam, Buffer *retTlv);

int32_t DoGenerateAlgoParameter(uint8_t *algoParameter, uint32_t *algoParameterLength, uint32_t *algoVersion,
    uint8_t *localDeviceId, uint32_t deviceUuidLength);

ResultCode DoAllInOneAuth(uint64_t scheduleId, uint64_t templateId, const uint8_t *extraInfo,
    uint32_t extraInfoSize, AlgoParamOut *algoParam);

ResultCode DoAuthPin(PinAuthParam *pinAuthParam, Buffer *extra, Buffer *retTlv, ResultCode *compareRet);

int32_t DoQueryPinInfo(uint64_t templateId, PinCredentialInfos *pinCredentialInfo);

ResultCode DoDeleteTemplate(uint64_t templateId);

ResultCode DoGetAllInOneExecutorInfo(PinExecutorInfo *pinExecutorInfo);

int32_t DoGetCollectorExecutorInfo(PinExecutorInfo *pinExecutorInfo);

ResultCode DoGetVerifierExecutorInfo(PinExecutorInfo *pinExecutorInfo);

ResultCode DoSetAllInOneFwkParam(const uint64_t *templateIdList, uint32_t templateIdListLen,
    const uint8_t *fwkPubKey, uint32_t fwkPubKeySize);

ResultCode DoWriteAntiBruteInfoToFile(uint64_t templateId);

int32_t DoSetCollectorFwkParam(const uint8_t *fwkPubKey, uint32_t fwkPubKeySize);

int32_t DoCollect(uint64_t scheduleId, const uint8_t *extraInfo, uint32_t extraInfoSize,
    uint8_t *msg, uint32_t *msgSize);

int32_t DoCancelCollect();

int32_t DoSendMessageToCollector(uint64_t scheduleId, const uint8_t *msg, uint32_t msgSize, AlgoParamOut *algoParam);

int32_t DoSetDataToCollector(uint64_t scheduleId, uint8_t *pinData, uint32_t pinDataSize,
    uint8_t *msg, uint32_t *msgSize);

int32_t DoSetVerifierFwkParam(const uint8_t *fwkPubKey, uint32_t fwkPubKeySize);

int32_t DoVerifierAuth(uint64_t scheduleId, uint64_t templateId, VerifierMsg *verifierMsg);

int32_t DoCancelVerifierAuth();

int32_t DoSendMessageToVerifier(uint64_t scheduleId, VerifierMsg *verifierMsg);

ResultCode DoAbandonPin(PinAbandonParam *pinAbandonParam, Buffer *extraInfo, Buffer *retTlv);

ResultCode DoRestartLockoutDuration(int32_t userId);

ResultCode DestroyAllInOneKeyPair();

ResultCode DoInit();

ResultCode DoClose();

} // namespace PinAuth
} // namespace HDI
} // namespace OHOS

#endif // PIN_AUTH_HDI
