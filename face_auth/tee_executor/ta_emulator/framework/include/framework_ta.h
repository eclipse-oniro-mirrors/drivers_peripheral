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

#ifndef FRAMEWORK_TA_H
#define FRAMEWORK_TA_H

#include <stdbool.h>
#include "common_define.h"
#include "c_array.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    Esl esl;
    Acl maxTemplateAcl;
    Uint8Array publicKey;
} FaceExecutorInfo;

typedef struct FrameworkTa_ {
    ResultCode (*init)(void);
    ResultCode (*destroy)(void);
    ResultCode (*getFaceExecutorInfo)(FaceExecutorInfo *executorInfo);
    ResultCode (*onRegisterFinish)(const Uint64Array templateIdList, const Uint8Array frameworkPublicKey,
        const Uint8Array extraInfo);
    ResultCode (*beginEnroll)(uint64_t scheduleId, const Uint8Array in, Uint8Array *out);
    ResultCode (*endEnroll)(uint64_t scheduleId, ResultCode reason, const Uint8Array in, Uint8Array *out);
    ResultCode (*beginAuth)(uint64_t scheduleId, const Uint64Array templateIdList,
        const Uint8Array in, Uint8Array *out);
    ResultCode (*endAuth)(uint64_t scheduleId, ResultCode reason, const Uint8Array in, Uint8Array *out);
    ResultCode (*beginIdentify)(uint64_t scheduleId, const Uint8Array in, Uint8Array *out);
    ResultCode (*endIdentify)(uint64_t scheduleId, ResultCode reason, const Uint8Array in, Uint8Array *out);
    ResultCode (*deleteTemplates)(const Uint64Array templateIdList);
    ResultCode (*setCachedTemplates)(const Uint64Array cachedTemplateIdList);
    ResultCode (*sendCommand)(uint32_t commandId, const Uint8Array in, Uint8Array *out);
} FrameworkTa;

FrameworkTa *GetFrameworkTaInstance(void);

#ifdef __cplusplus
}
#endif /* __cplusplus */
#endif /* FRAMEWORK_TA_H */
