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

#ifndef PIN_AUTH_PARAMETER_TYPE_H
#define PIN_AUTH_PARAMETER_TYPE_H

#include "buffer.h"

#ifdef __cplusplus
extern "C" {
#endif // __cplusplus

#define CONST_PIN_DATA_LEN 64U
#define CONST_SALT_LEN 32U
#define RESULT_TLV_LEN 2048U

typedef struct {
    uint64_t scheduleId;
    uint64_t subType;
    uint8_t salt[CONST_SALT_LEN];
    uint8_t pinData[CONST_PIN_DATA_LEN];
    uint32_t pinLength;
} __attribute__((__packed__)) PinEnrollParam;

typedef struct {
    uint64_t oldTemplateId;
    uint64_t curTemplateId;
    uint64_t newTemplateId;
    Buffer *newRootSecret;
} __attribute__((__packed__)) AbandonCacheParam;

typedef struct {
    uint64_t scheduleId;
    uint64_t templateId;
    uint8_t pinData[CONST_PIN_DATA_LEN];
    uint32_t pinLength;
} PinAuthParam;

#ifdef __cplusplus
}
#endif // __cplusplus
#endif // PIN_AUTH_PARAMETER_TYPE_H
