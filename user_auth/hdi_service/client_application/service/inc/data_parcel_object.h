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

#ifndef DATA_PARCEL_OBJECT_H
#define DATA_PARCEL_OBJECT_H

#include <cstdint>

#include "adaptor_memory.h"
#include "coauth_funcs.h"
#include "data_parcel.h"
#include "executor_message.h"
#include "iam_logger.h"
#include "idm_common.h"
#include "idm_database.h"
#include "identify_funcs.h"
#include "tee_object_ex.h"
#include "user_auth_funcs.h"
#include "user_idm_funcs.h"

namespace OHOS {
namespace HDI {
namespace UserAuth {

/* AssociateId */
bool DataParcelWriteAssociateId(DataParcel *parcel, const AssociateId *associateId);
bool DataParcelReadAssociateId(DataParcel *parcel, AssociateId *associateId);

/* Uint64Array */
bool DataParcelWriteUint64Array(DataParcel *parcel, const Uint64Array *array);
bool DataParcelReadUint64Array(DataParcel *parcel, Uint64Array *array);

/* ExecutorInfoHal */
bool DataParcelWriteExecutorInfoHal(DataParcel *parcel, const ExecutorInfoHal *excutor);
bool DataParcelReadExecutorInfoHal(DataParcel *parcel, ExecutorInfoHal *excutor);

/* CoAuthSchedule */
bool DataParcelWriteCoAuthSchedule(DataParcel *parcel, const CoAuthSchedule *schedule);
bool DataParcelReadCoAuthSchedule(DataParcel *parcel, CoAuthSchedule *schedule);
bool DataParcelReadCoAuthScheduleGuard(DataParcel *parcel, CoAuthSchedule *schedule);

/* Buffer */
bool DataParcelWriteBufferObj(DataParcel *parcel, const Buffer *buf);
bool DataParcelReadBufferObj(DataParcel *parcel, Buffer *buf);

/* CredentialInfoHal */
bool DataParcelWriteCredentialInfoHal(DataParcel *parcel, const CredentialInfoHal *info);
bool DataParcelReadCredentialInfoHal(DataParcel *parcel, CredentialInfoHal *info);

/* CredentialInfoHalEx */
bool DataParcelWriteCredentialInfoHalEx(DataParcel *parcel, const CredentialInfoHalEx *info);
bool DataParcelReadCredentialInfoHalEx(DataParcel *parcel, CredentialInfoHalEx *info);

/* EnrolledInfoHal */
bool DataParcelWriteEnrolledInfoHal(DataParcel *parcel, const EnrolledInfoHal *info);
bool DataParcelReadEnrolledInfoHal(DataParcel *parcel, EnrolledInfoHal *info);

/* EnrolledStateHal */
bool DataParcelWriteEnrolledStateHal(DataParcel *parcel, const EnrolledStateHal *state);
bool DataParcelReadEnrolledStateHal(DataParcel *parcel, EnrolledStateHal *state);

/* TokenDataPlain */
bool DataParcelWriteTokenDataPlain(DataParcel *parcel, const TokenDataPlain *data);
bool DataParcelReadTokenDataPlain(DataParcel *parcel, TokenDataPlain *data);

/* TokenDataToEncrypt */
bool DataParcelWriteTokenDataToEncrypt(DataParcel *parcel, const TokenDataToEncrypt *data);
bool DataParcelReadTokenDataToEncrypt(DataParcel *parcel, TokenDataToEncrypt *data);

/* UserAuthTokenPlainHal */
bool DataParcelWriteUserAuthTokenPlainHal(DataParcel *parcel, const UserAuthTokenPlainHal *token);
bool DataParcelReadUserAuthTokenPlainHal(DataParcel *parcel, UserAuthTokenPlainHal *token);

/* UserAuthTokenHal */
bool DataParcelWriteUserAuthTokenHal(DataParcel *parcel, const UserAuthTokenHal *token);
bool DataParcelReadUserAuthTokenHal(DataParcel *parcel, UserAuthTokenHal *token);

/* GlobalConfigParamHal */
bool DataParcelWriteGlobalConfigParamHal(DataParcel *parcel, const GlobalConfigParamHal *param);
bool DataParcelReadGlobalConfigParamHal(DataParcel *parcel, GlobalConfigParamHal *param);

/* PermissionCheckParam */
bool DataParcelWritePermissionCheckParam(DataParcel *parcel, const PermissionCheckParam *param);
bool DataParcelReadPermissionCheckParam(DataParcel *parcel, PermissionCheckParam *param);

/* CredentialDeleteParam */
bool DataParcelWriteCredentialDeleteParam(DataParcel *parcel, const CredentialDeleteParam *param);
bool DataParcelReadCredentialDeleteParam(DataParcel *parcel, CredentialDeleteParam *param);

/* IdentifyParam */
bool DataParcelWriteIdentifyParam(DataParcel *parcel, const IdentifyParam *param);
bool DataParcelReadIdentifyParam(DataParcel *parcel, IdentifyParam *param);

/* CreateExecutorMsgInfo */
bool DataParcelWriteCreateExecutorMsgInfo(DataParcel *parcel, const CreateExecutorMsgInfo *info);
bool DataParcelReadCreateExecutorMsgInfo(DataParcel *parcel, CreateExecutorMsgInfo *info);

/* CredentialCondition */
bool DataParcelWriteCredentialCondition(DataParcel *parcel, const CredentialCondition *cond);
bool DataParcelReadCredentialCondition(DataParcel *parcel, CredentialCondition *cond);

/* ReuseUnlockParamHal */
bool DataParcelWriteReuseUnlockParamHal(DataParcel *parcel, const ReuseUnlockParamHal *param);
bool DataParcelReadReuseUnlockParamHal(DataParcel *parcel, ReuseUnlockParamHal *param);

/* ReuseUnlockResult */
bool DataParcelWriteReuseUnlockResult(DataParcel *parcel, const ReuseUnlockResult *result);
bool DataParcelReadReuseUnlockResult(DataParcel *parcel, ReuseUnlockResult *result);

/* ScheduleInfoParam */
bool DataParcelWriteScheduleInfoParam(DataParcel *parcel, const ScheduleInfoParam *param);
bool DataParcelReadScheduleInfoParam(DataParcel *parcel, ScheduleInfoParam *param);

/* AuthResultParam */
bool DataParcelWriteAuthResultParam(DataParcel *parcel, const AuthResultParam *param);
bool DataParcelReadAuthResultParam(DataParcel *parcel, AuthResultParam *param);

/* AuthResult */
bool DataParcelWriteAuthResult(DataParcel *parcel, const AuthResult *result);
bool DataParcelReadAuthResult(DataParcel *parcel, AuthResult *result);

/* UpdateCredentialOutput */
bool DataParcelWriteUpdateCredentialOutput(DataParcel *parcel, const UpdateCredentialOutput *output);
bool DataParcelReadUpdateCredentialOutput(DataParcel *parcel, UpdateCredentialOutput *output);

/* OperateResult */
bool DataParcelWriteOperateResult(DataParcel *parcel, const OperateResult *result);
bool DataParcelReadOperateResult(DataParcel *parcel, OperateResult *result);

/* UserAuthContext */
bool DataParcelWriteUserAuthContext(DataParcel *parcel, const UserAuthContext *ctx);
bool DataParcelReadUserAuthContext(DataParcel *parcel, UserAuthContext *ctx);

/* ExecutorMsg */
bool DataParcelWriteExecutorMsg(DataParcel *parcel, const ExecutorMsg *executor);
bool DataParcelReadExecutorMsg(DataParcel *parcel, ExecutorMsg *executor);

/* AuthParamHal */
bool DataParcelWriteAuthParamHal(DataParcel *parcel, const AuthParamHal *authParam);
bool DataParcelReadAuthParamHal(DataParcel *parcel, AuthParamHal *authParam);

/* UserInfoResult */
bool DataParcelWriteUserInfoResult(DataParcel *parcel, const UserInfoResult *userInfo);
bool DataParcelReadUserInfoResult(DataParcel *parcel, UserInfoResult *userInfo);

/* Uint8Array */
bool DataParcelWriteUint8Array(DataParcel *parcel, const Uint8Array *array);
bool DataParcelReadUint8Array(DataParcel *parcel, Uint8Array *array);

/* CredInfoList */
int32_t DataParcelReadCredInfoList(DataParcel *parcel, LinkedList **creds);
int32_t DataParcelWriteCredInfoList(DataParcel *parcel, LinkedList *creds);

/* UpdateCredentialOutputEx */
bool DataParcelWriteUpdateCredentialOutputEx(DataParcel *parcel, const UpdateCredentialOutputEx *output);
bool DataParcelReadUpdateCredentialOutputEx(DataParcel *parcel, UpdateCredentialOutputEx *output);

/* OperateResultEx */
bool DataParcelWriteOperateResultEx(DataParcel *parcel, const OperateResultEx *result);
bool DataParcelReadOperateResultEx(DataParcel *parcel, OperateResultEx *result);

/* CoAuthScheduleEx */
bool DataParcelWriteCoAuthScheduleEx(DataParcel *parcel, const CoAuthScheduleEx *schedule);
bool DataParcelReadCoAuthScheduleEx(DataParcel *parcel, CoAuthScheduleEx *schedule);

/* free temp read object */
void FreeCoAuthSchedule(CoAuthSchedule *schedule);
void FreeScheduleInfoParam(ScheduleInfoParam *param);
void FreeAuthResultParam(AuthResultParam *param);
void FreeAuthResult(AuthResult *result);
} // namespace UserAuth
} // namespace HDI
} // namespace OHOS
#endif // DATA_PARCEL_OBJECT_H
