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

#ifndef USER_AUTH_H
#define USER_AUTH_H

#include <cstdint>

#include "adaptor_memory.h"
#include "attribute.h"
#include "client_application_node.h"
#include "client_application_type.h"
#include "context_manager.h"
#include "data_parcel.h"
#include "iam_logger.h"
#include "tee_object_ex.h"
#include "user_auth_funcs.h"
#include "user_idm_funcs.h"

namespace OHOS {
namespace HDI {
namespace UserAuth {
// ATTRIBUTE_LEN is defined in attribute.h and must match the attribute.c table.

typedef enum CredentialConditionTag {
    CREDENTIAL_CONDITION_CREDENTIAL_ID = 1,
    CREDENTIAL_CONDITION_AUTH_TYPE = 2, // 1 << 1
    CREDENTIAL_CONDITION_TEMPLATE_ID = 4, // 1 << 2
    CREDENTIAL_CONDITION_SENSOR_HINT = 8, // 1 << 3
    CREDENTIAL_CONDITION_EXECUTOR_MATCHER = 16, // 1 << 4
    CREDENTIAL_CONDITION_USER_ID = 32, // 1 << 5
    CREDENTIAL_CONDITION_NEED_CACHE_PIN = 64, // 1 << 6
    CREDENTIAL_CONDITION_NEED_ABANDON = 128, // 1 << 7
    CREDENTIAL_CONDITION_ABANDON = 256, // 1 << 8
    CREDENTIAL_CONDITION_CACHE_PIN = 512, // 1 << 9
} CredentialConditionTag;

typedef struct {
    Uint8Array *values[ATTRIBUTE_LEN];
} AttributeImpl;

typedef struct {
    AuthResult authResult;
    int32_t authIntent;
    uint32_t executorMsgCount;
    Buffer executorMsgsBuffer;
} UpdateAuthResultOutParam;

ResultCode DoGetAttributeExecutorMsg(const Attribute *attribute, Uint8Array *retMsg, SignParam signParam);
ResultCode DoQueryCredentialFunc(int32_t userId, uint32_t authType, LinkedList **creds);
ResultCode DoGenerateSolutionFunc(AuthParamHal param, LinkedList **schedules);
ResultCode DoDestroyContextbyId(uint64_t contextId);
ResultCode DoIdentifyNew(const IdentifyParam param, LinkedList **schedule);
ResultCode DoUpdateIdentifyNew(uint64_t contextId, const Buffer *scheduleResult, int32_t *userId,
    UserAuthTokenHal *token, int32_t *result);
ResultCode DoOpenEditSession(int32_t userId, uint8_t *challenge, uint32_t challengeLen);
ResultCode DoCloseEditSession(void);
void DoBreakOffCoauthSchedule(void);
ResultCode DoUpdateCredentialFunc(int32_t userId, const Buffer *scheduleResult, UpdateCredentialOutputEx *output);
ResultCode DoAddCredentialFunc(int32_t userId, const Buffer *scheduleResult, uint64_t *credentialId,
    Buffer **rootSecret, Buffer **authToken);
ResultCode DoDeleteCredentialFunc(CredentialDeleteParam param, OperateResultEx *operateResult);
ResultCode DoGetUserInfoFunc(int32_t userId, uint64_t *secureUid, uint64_t *pinSubType,
    EnrolledInfoHal **enrolledInfoArray, uint32_t *enrolledNum);
ResultCode DoUnRegisterExecutor(uint64_t executorIndex);
ResultCode DoQueryAllExtUserInfoFunc(UserInfoResult *userInfos, uint32_t userInfolen, uint32_t *userInfoCount);
ResultCode DoDeleteUserInfo(int32_t userId, LinkedList **creds);
bool DoSetLocalUdid(const char *udid);
ResultCode DoGetAvailableStatusFunc(int32_t userId, int32_t authType, uint32_t authTrustLevel);
ResultCode DoGetEnrolledStateFunc(int32_t userId, uint32_t authType, EnrolledStateHal *enrolledStateHal);
ResultCode DoCheckReuseUnlockResultFunc(const ReuseUnlockParamHal *info, ReuseUnlockResult *reuseResult);
ResultCode DoGenerateScheduleFunc(const Buffer *tlv, Uint8Array remoteUdid, ScheduleInfoParam *scheduleInfo);
ResultCode DoGenerateAuthResultFunc(const Buffer *tlv, AuthResultParam *authResultInfo);
ResultCode DoSetGlobalConfigParamFunc(GlobalConfigParamHal *param);
ResultCode DoQueryCredentialExByIdFunc(uint64_t credentialId, LinkedList **creds);
ResultCode DoGetScheduleType(ScheduleType *scheduleType);
ResultCode DoUserAuthTokenVerify(const UserAuthTokenHal *userAuthToken, uint64_t allowableDuration,
    UserAuthTokenPlainHalEx *tokenPlain, Buffer *rootSecret);
ResultCode DoUpdateAbandonResultFunc(int32_t userId, const Buffer *scheduleResult,
    bool *isDelete, CredentialInfoHalEx *credentialInfo);
ResultCode DoClearUnavailableCredentialFunc(int32_t userId, CredentialInfoHalEx *credentialInfo);
ResultCode DoGetSignedExecutorInfo(const Buffer *authTypeBuff, int32_t executorRole,
    Uint8Array remoteUdid, Buffer *signedExecutorInfo);
ResultCode DoAddExecutor(ExecutorInfoHal *executor,  Buffer *execInfoMsg, uint64_t *index,
    Buffer *PubKeyBuff, Uint64Array *templateIdArray);
ResultCode DoGetValidSolution(int32_t userId, const Buffer *authTypeBuffer, uint32_t authTrustLevel,
    Buffer *validTypeBuffer);
ResultCode DoUpdateAuthenticationResult(uint64_t contextId, const Buffer *scheduleResultBuffer,
    UserAuthTokenHal *authToken, UpdateAuthResultOutParam *outParam);

ResultCode DoBeginEnrollment(PermissionCheckParam *param, CoAuthScheduleEx *scheduleResult);

ResultCode DoDeleteUser(int32_t userId, UserAuthTokenHal *authTokenStruct, LinkedList **credList, Buffer *rootSecret);
ResultCode DoInit();
ResultCode DoClose();

#define MAX_ATTRIBUTE_DATA_SIZE 128

typedef struct {
    uint32_t count;
    uint32_t size[ATTRIBUTE_LEN];
    uint32_t seek[ATTRIBUTE_LEN];
    uint8_t data[MAX_ATTRIBUTE_DATA_SIZE];
} NewAttribute;
} // namespace UserAuth
} // namespace HDI
} // namespace OHOS
#endif // USER_AUTH_H
