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

#ifndef TEE_OBJECT_EX_H
#define TEE_OBJECT_EX_H

#include <cstdint>
#include "idm_common.h"
#include "user_idm_funcs.h"
#include "user_sign_centre.h"

namespace OHOS {
namespace HDI {
namespace UserAuth {
typedef struct {
    CredentialInfoHal origin;
    uint64_t executorIndex;
    int64_t validityPeriod;
} CredentialInfoHalEx;

typedef struct {
    UserAuthTokenPlainHal userAuthTokenPlain;
    uint64_t timeInterval;
} UserAuthTokenPlainHalEx;

typedef struct {
    OperateType operateType;
    CoAuthSchedule scheduleInfo;
    uint32_t credentialCount;
    // CredentialInfoHal expend
    CredentialInfoHalEx credentialInfos[MAX_CREDENTIAL_NUM_OF_ENROLL];

    // OperateResult expend
    Buffer *oldRootSecret;
    Buffer *newRootSecret;
} OperateResultEx;

typedef struct {
    uint64_t credentialId;
    // UpdateCredentialOutput expend
    CredentialInfoHalEx deletedCredential;
    Buffer *oldRootSecret;
    Buffer *rootSecret;
    Buffer *authToken;
} UpdateCredentialOutputEx;

typedef struct {
    CoAuthSchedule scheduleInfo;
    Uint8Array executorMessages[MAX_EXECUTOR_SIZE];
} CoAuthScheduleEx;
} // namespace UserAuth
} // namespace HDI
} // namespace OHOS
#endif // TEE_OBJECT_EX_H
