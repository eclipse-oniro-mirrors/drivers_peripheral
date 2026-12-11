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

#ifndef MOCK_TEE_CLIENT_TYPE_H
#define MOCK_TEE_CLIENT_TYPE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TEEC_PARAM_NUM 4

struct ListNode {
    struct ListNode *next;
    struct ListNode *prev;
};

typedef enum {
    TEEC_SUCCESS = 0x0,
    TEEC_ERROR_GENERIC = 0x0000FFFF,
    TEEC_ERROR_BAD_PARAMETERS = 0xFFFF0006
} TEEC_Result;

typedef struct {
    uint32_t timeLow;
    uint16_t timeMid;
    uint16_t timeHiAndVersion;
    uint8_t clockSeqAndNode[8];
} TEEC_UUID;

typedef struct {
    int32_t fd;
    uint8_t *taPath;
    struct ListNode sessionList;
    struct ListNode shrdMemList;
    uint64_t imp;
} TEEC_Context;

typedef struct {
    uint32_t sessionId;
    TEEC_UUID serviceId;
    uint32_t opsCnt;
    uint64_t imp;
    TEEC_Context *context;
} TEEC_Session;

typedef struct {
    void *buffer;
    uint32_t size;
} TEEC_TempMemoryReference;

typedef struct {
    void *buffer;
    uint32_t size;
} TEEC_SharedMemory;

typedef struct {
    TEEC_SharedMemory *parent;
    uint32_t size;
    uint32_t offset;
} TEEC_RegisteredMemoryReference;

typedef struct {
    uint32_t a;
    uint32_t b;
} TEEC_Value;

typedef union {
    TEEC_TempMemoryReference tmpref;
    TEEC_RegisteredMemoryReference memref;
    TEEC_Value value;
} TEEC_Parameter;

typedef struct {
    uint32_t started;
    uint32_t paramTypes;
    TEEC_Parameter params[TEEC_PARAM_NUM];
    TEEC_Session *session;
    bool cancelFlag;
} TEEC_Operation;

#endif /* MOCK_TEE_CLIENT_TYPE_H */
