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

#ifndef FRAMEWORK_TA_RESULT_MANAGER_H
#define FRAMEWORK_TA_RESULT_MANAGER_H

#include "algo_ta_api.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct FrameworkTaResultManager_ {
    ResultCode (*setEnrollResult)(struct FrameworkTaResultManager_ *self, const EnrollResult enrollResult);
    const EnrollResult *(*getEnrollResult)(struct FrameworkTaResultManager_ *self);

    ResultCode (*setAuthResult)(struct FrameworkTaResultManager_ *self, const AuthResult authResult);
    const AuthResult *(*getAuthResult)(struct FrameworkTaResultManager_ *self);

    ResultCode (*setIdentifyResult)(struct FrameworkTaResultManager_ *self, const IdentifyResult identifyResult);
    const IdentifyResult *(*getIdentifyResult)(struct FrameworkTaResultManager_ *self);
} FrameworkTaResultManager;

FrameworkTaResultManager *NewFrameworkTaResultManager(void);
void DeleteFrameworkTaResultManager(FrameworkTaResultManager **resultManager);

#ifdef __cplusplus
}
#endif /* __cplusplus */
#endif /* FRAMEWORK_TA_RESULT_MANAGER_H */
