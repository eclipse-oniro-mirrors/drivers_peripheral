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

#ifndef TEMPLATE_CACHE_H
#define TEMPLATE_CACHE_H

#include "c_array.h"
#include "common_define.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct TemplateCache_ {
    ResultCode (*addTemplateDataByCopy)(struct TemplateCache_ *self, uint64_t templateId, uint64_t dataId,
        const Uint8Array data);
    ResultCode (*addTemplateDataByMove)(struct TemplateCache_ *self, uint64_t templateId, uint64_t dataId,
        Uint8Array *data);
    ResultCode (*updateTemplateDataByCopy)(struct TemplateCache_ *self, uint64_t templateId, uint64_t dataId,
        const Uint8Array data);
    ResultCode (*updateTemplateDataByMove)(struct TemplateCache_ *self, uint64_t templateId, uint64_t dataId,
        Uint8Array *data);
    ResultCode (*deleteTemplateData)(struct TemplateCache_ *self, uint64_t templateId, uint64_t dataId);
    ResultCode (*deleteTemplateDataByTemplateId)(struct TemplateCache_ *self, uint64_t templateId);
    ResultCode (*deleteTemplateDataByTemplateIds)(struct TemplateCache_ *self, const Uint64Array templateIdList);
    ResultCode (*getTemplateData)(struct TemplateCache_ *self, uint64_t templateId, uint64_t dataId, Uint8Array *data);
    ResultCode (*getTemplateIds)(struct TemplateCache_ *self, Uint64Array *templateIdList);
    ResultCode (*getTemplateDataIds)(struct TemplateCache_ *self, uint64_t templateId, Uint64Array *dataIdList);
    bool (*isEmpty)(struct TemplateCache_ *self);
    ResultCode (*deleteAllTemplateData)(struct TemplateCache_ *self);
} TemplateCache;

TemplateCache *NewTemplateCache(void);
void DeleteTemplateCache(TemplateCache **cache);

#ifdef __cplusplus
}
#endif
#endif /* TEMPLATE_CACHE_H */
