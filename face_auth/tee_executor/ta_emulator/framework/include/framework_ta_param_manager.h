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

#ifndef FRAMEWORK_TA_PARAM_MANAGER_H
#define FRAMEWORK_TA_PARAM_MANAGER_H

#include "algo_ta_api.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct FrameworkTaParamManager_ {
    ResultCode (*setAlgoParam)(struct FrameworkTaParamManager_ *self, const AlgoParam algoParam);
    const AlgoParam *(*getAlgoParam)(struct FrameworkTaParamManager_ *self);

    ResultCode (*setEnrollParam)(struct FrameworkTaParamManager_ *self, const EnrollParam enrollParam);
    const EnrollParam *(*getEnrollParam)(struct FrameworkTaParamManager_ *self);

    ResultCode (*setAuthParam)(struct FrameworkTaParamManager_ *self, const AuthParam authParam);
    const AuthParam *(*getAuthParam)(struct FrameworkTaParamManager_ *self);

    ResultCode (*setIdentifyParam)(struct FrameworkTaParamManager_ *self, const IdentifyParam identifyParam);
    const IdentifyParam *(*getIdentifyParam)(struct FrameworkTaParamManager_ *self);
} FrameworkTaParamManager;

FrameworkTaParamManager *NewFrameworkTaParamManager(void);
void DeleteFrameworkTaParamManager(FrameworkTaParamManager **paramManager);

#ifdef __cplusplus
}
#endif /* __cplusplus */
#endif /* FRAMEWORK_TA_PARAM_MANAGER_H */
