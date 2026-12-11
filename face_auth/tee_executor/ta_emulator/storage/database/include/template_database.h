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

#ifndef FRAMEWORK_TA_DATABASE_H
#define FRAMEWORK_TA_DATABASE_H

#include "c_array.h"
#include "common_define.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct TemplateDatabase_ {
    ResultCode (*setCompareFailedAttempts)(struct TemplateDatabase_ *self, uint32_t failedAttempts);
    ResultCode (*getCompareFailedAttempts)(struct TemplateDatabase_ *self, uint32_t *failedAttempts);

    ResultCode (*setLockedStatus)(struct TemplateDatabase_ *self, LockedStatus lockedStatus);
    ResultCode (*getLockedStatus)(struct TemplateDatabase_ *self, LockedStatus *lockedStatus);

    ResultCode (*getTemplateIds)(struct TemplateDatabase_ *self, Uint64Array *templateIdList);
    ResultCode (*addTemplateData)(struct TemplateDatabase_ *self, uint64_t *templateId, uint64_t dataId,
        const Uint8Array data);
    ResultCode (*updateTemplateData)(struct TemplateDatabase_ *self, uint64_t templateId, uint64_t dataId,
        const Uint8Array data);
    ResultCode (*deleteTemplateData)(struct TemplateDatabase_ *self, uint64_t templateId, uint64_t dataId);
    ResultCode (*deleteTemplateDataByTemplateIds)(struct TemplateDatabase_ *self, const Uint64Array templateIdList);
    ResultCode (*getTemplateData)(struct TemplateDatabase_ *self, uint64_t templateId, uint64_t dataId,
        Uint8Array *data);
    ResultCode (*getTemplateDataIds)(struct TemplateDatabase_ *self, uint64_t templateId, Uint64Array *dataIdList);
    ResultCode (*deleteAllTemplateData)(struct TemplateDatabase_ *self);
} TemplateDatabase;

TemplateDatabase *NewTemplateDatabase(uint32_t maxFailedAttempts);
void DeleteTemplateDatabase(TemplateDatabase **templateDatabase);

#ifdef __cplusplus
}
#endif
#endif //FRAMEWORK_TA_DATABASE_H
