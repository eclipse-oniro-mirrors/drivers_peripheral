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

#ifndef FRAMEWORK_TA_CALLBACK_H
#define FRAMEWORK_TA_CALLBACK_H

#include "algo_ta_api.h"
#include "framework_ta.h"
#include "framework_ta_param_manager.h"
#include "framework_ta_result_manager.h"
#include "template_database.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    FrameworkTaParamManager *paramManager;
    FrameworkTaResultManager *resultManager;
    TemplateDatabase *templateDatabase;
    FrameworkTa *frameworkTa;
} FrameworkTaCallbackInitArgs;

ResultCode InitFrameworkTaCallbackInstance(FrameworkTaCallbackInitArgs initArgs);
FrameworkTaCallback *GetFrameworkTaCallbackInstance(void);
void DestroyFrameworkTaCallbackInstance(void);

#ifdef __cplusplus
}
#endif /* __cplusplus */
#endif /* FRAMEWORK_TA_CALLBACK_H */