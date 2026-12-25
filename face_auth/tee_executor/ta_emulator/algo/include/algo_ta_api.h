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

#ifndef ALGO_TA_API_H
#define ALGO_TA_API_H

#include <stdbool.h>

#include "c_array.h"
#include "common_define.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    Esl esl;
    Acl maxTemplateAcl;
    Uint8Array extraInfo;
} AlgoParam;

typedef struct {
    Uint64Array excludeTemplateIdList;
    Uint8Array extraInfo;
} EnrollParam;

typedef struct {
    ResultCode result;
    Acl acl;
    Uint64Array templateIdList;
    Uint8Array extraInfo;
} EnrollResult;

typedef struct {
    Acl acl;
    Uint64Array templateIdList;
    Uint8Array extraInfo;
} AuthParam;

typedef struct {
    ResultCode result;
    uint64_t templateId;
    uint32_t returnedFailedAttempts;
    Uint8Array extraInfo;
} AuthResult;

typedef struct {
    Uint64Array templateIdList;
    Uint8Array extraInfo;
} IdentifyParam;

typedef struct {
    ResultCode result;
    uint64_t templateId;
    Uint8Array extraInfo;
} IdentifyResult;

// Algo Ta -> Fwk Ta
typedef struct __attribute__((packed)) {
    ResultCode (*setAlgoParam)(const AlgoParam algoParam);
    // Enroll
    ResultCode (*getEnrollParam)(uint64_t scheduleId, EnrollParam *enrollParam);
    ResultCode (*onEnrollResult)(uint64_t scheduleId, const EnrollResult enrollResult);
    // Auth
    ResultCode (*getAuthParam)(uint64_t scheduleId, AuthParam *authParam);
    ResultCode (*onAuthResult)(uint64_t scheduleId, const AuthResult authResult);
    // Identify
    ResultCode (*getIdentifyParam)(uint64_t scheduleId, IdentifyParam *identifyParam);
    ResultCode (*onIdentifyResult)(uint64_t scheduleId, const IdentifyResult identifyResult);
    // Attempts
    ResultCode (*preAllocCompareFailedAttempts)(uint64_t scheduleId, uint32_t *preAllocFailedAttempts);
    // Template Operations
    ResultCode (*addTemplateData)(uint64_t *templateId, uint64_t dataId, bool shouldBeCached, const Uint8Array data);
    ResultCode (*updateTemplateData)(uint64_t templateId, uint64_t dataId, bool shouldBeCached, const Uint8Array data);
    ResultCode (*deleteTemplateData)(uint64_t templateId, uint64_t dataId);
    ResultCode (*getTemplateData)(uint64_t templateId, uint64_t dataId, Uint8Array *data);
    ResultCode (*getTemplateDataIds)(uint64_t templateId, Uint64Array *dataIdList);
    ResultCode (*deleteAllTemplateData)(void);
    // sendCommand
    ResultCode (*sendCommand)(uint32_t commandId, const Uint8Array in, Uint8Array *out);
} FrameworkTaCallback;

ResultCode InitAlgoTa(FrameworkTaCallback *frameworkTaCallback);
ResultCode DestroyAlgoTa(void);

ResultCode SendCommandToAlgoTa(uint32_t commandId, const Uint8Array in, Uint8Array *out);

#ifdef __cplusplus
}
#endif
#endif // ALGO_TA_API_H
