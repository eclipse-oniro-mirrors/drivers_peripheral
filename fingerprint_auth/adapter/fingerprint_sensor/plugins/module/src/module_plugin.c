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

#include "module_plugin.h"

#include <stdint.h>
#include <stdlib.h>

#define MOCK_MODULE_EXTRA_INFO_LEN 32
#define MOCK_MODULE_ENROLL_STEP 10
#define MOCK_MODULE_MAX_PROGRESS 100
#define MOCK_MODULE_AUTH_SCORE 100
#define MOCK_MODULE_MAX_TEMPLATE_COUNT 5
#define MOCK_MODULE_MAX_ENROLL_ATTEMPTS 10

struct FpModuleHandle {
    int initialized;
    uint64_t nextTemplateId;
    uint64_t enrolledTemplateId;
    int enrollProgress;
    int operation;
};

static FpModuleHandle *MockModuleCreate(void)
{
    FpModuleHandle *handle = (FpModuleHandle *)malloc(sizeof(*handle));
    if (handle != NULL) {
        handle->initialized = 0;
        handle->nextTemplateId = 1;
        handle->enrolledTemplateId = 0;
        handle->enrollProgress = 0;
        handle->operation = FP_MODULE_OP_NONE;
    }
    return handle;
}

static void MockModuleDestroy(FpModuleHandle *handle)
{
    if (handle != NULL) {
        free(handle);
        handle = NULL;
    }
}

static int MockModuleInit(FpModuleHandle *handle)
{
    if (handle == NULL) {
        return FP_MODULE_RESULT_BAD_PARAM;
    }
    handle->initialized = 1;
    return FP_MODULE_RESULT_SUCCESS;
}

static void MockModuleRelease(FpModuleHandle *handle)
{
    if (handle != NULL) {
        handle->initialized = 0;
    }
}

static int MockModuleTestConnect(FpModuleHandle *handle)
{
    return (handle == NULL) ? FP_MODULE_RESULT_BAD_PARAM : FP_MODULE_RESULT_SUCCESS;
}

static int MockModuleBeginEnroll(FpModuleHandle *handle, uint64_t templateId)
{
    if (handle == NULL || !handle->initialized) {
        return FP_MODULE_RESULT_NEED_INIT;
    }
    handle->operation = FP_MODULE_OP_ENROLL;
    handle->enrollProgress = 0;
    if (templateId != 0) {
        handle->enrolledTemplateId = templateId;
    }
    return FP_MODULE_RESULT_SUCCESS;
}

static int MockModuleBeginAuth(FpModuleHandle *handle, uint32_t templateCount, const uint64_t *templateIds)
{
    (void)templateCount;
    (void)templateIds;
    if (handle == NULL || !handle->initialized) {
        return FP_MODULE_RESULT_NEED_INIT;
    }
    handle->operation = FP_MODULE_OP_AUTH;
    return FP_MODULE_RESULT_SUCCESS;
}

static int MockModuleGetResult(FpModuleHandle *handle, FpModuleResult *result)
{
    static const uint8_t extraInfo[MOCK_MODULE_EXTRA_INFO_LEN] = {0};
    if (handle == NULL || result == NULL) {
        return FP_MODULE_RESULT_BAD_PARAM;
    }
    if (!handle->initialized) {
        return FP_MODULE_RESULT_NEED_INIT;
    }

    result->result = 0;
    result->templateId = 0;
    result->score = 0;
    result->remainAttempts = 0;
    result->enrollProgress = 0;
    result->operation = FP_MODULE_OP_NONE;
    result->extraInfo = extraInfo;
    result->extraInfoLen = sizeof(extraInfo);
    if (handle->operation == FP_MODULE_OP_NONE) {
        result->operation = FP_MODULE_OP_NONE;
        result->result = FP_MODULE_RESULT_GENERAL_ERROR;
        return result->result;
    }
    if (handle->operation == FP_MODULE_OP_ENROLL) {
        handle->enrollProgress += MOCK_MODULE_ENROLL_STEP;
        if (handle->enrolledTemplateId == 0) {
            handle->enrolledTemplateId = handle->nextTemplateId++;
        }
        result->templateId = handle->enrolledTemplateId;
        result->operation = FP_MODULE_OP_ENROLL;
        result->enrollProgress = handle->enrollProgress;
        result->result = (handle->enrollProgress >= MOCK_MODULE_MAX_PROGRESS) ?
            FP_MODULE_RESULT_SUCCESS : FP_MODULE_RESULT_ENROLL_PROGRESS;
        return result->result;
    }

    result->operation = FP_MODULE_OP_AUTH;
    result->templateId = handle->enrolledTemplateId;
    result->score = MOCK_MODULE_AUTH_SCORE;
    result->result = (handle->enrolledTemplateId == 0) ? FP_MODULE_RESULT_NOT_ENROLLED : FP_MODULE_RESULT_SUCCESS;
    return result->result;
}

static int MockModuleCancel(FpModuleHandle *handle)
{
    if (handle == NULL) {
        return FP_MODULE_RESULT_BAD_PARAM;
    }
    handle->operation = FP_MODULE_OP_NONE;
    return FP_MODULE_RESULT_SUCCESS;
}

static const FpModuleInfo *MockModuleGetInfo(FpModuleHandle *handle)
{
    (void)handle;
    static const FpModuleInfo info = {
        .vendor = "mock",
        .model = "module",
        .hardwareVersion = "1.0",
        .firmwareVersion = "1.0",
        .sensorType = FP_MODULE_SENSOR_TYPE_CAPACITIVE,
        .capabilities = FP_MODULE_CAP_ENROLL | FP_MODULE_CAP_AUTH | FP_MODULE_CAP_TEMPLATE_STORE |
            FP_MODULE_CAP_CANCEL,
        .maxTemplateCount = MOCK_MODULE_MAX_TEMPLATE_COUNT,
        .maxEnrollAttempts = MOCK_MODULE_MAX_ENROLL_ATTEMPTS,
    };
    return &info;
}

__attribute__((visibility("default"))) const FpModulePlugin *FpModulePluginEntry(void)
{
    static const FpModulePlugin plugin = {
        .version = FP_MODULE_PLUGIN_VERSION,
        .create = MockModuleCreate,
        .destroy = MockModuleDestroy,
        .init = MockModuleInit,
        .release = MockModuleRelease,
        .testConnect = MockModuleTestConnect,
        .beginEnroll = MockModuleBeginEnroll,
        .beginAuth = MockModuleBeginAuth,
        .getResult = MockModuleGetResult,
        .cancel = MockModuleCancel,
        .getInfo = MockModuleGetInfo,
        .setCertChain = NULL,
        .verifyResult = NULL,
    };
    return &plugin;
}
