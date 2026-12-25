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

#include "common_define.h"

#include <stdarg.h>
#include <securec.h>

#define LOG_ERROR_MESSAGE_MAX_LEN 512

void MarkParameterUnused(const void *parameter)
{
    (void)parameter;
}

void MarkParameterUnusedBool(bool value)
{
    (void)value;
}

bool IfTrueLogError(bool condition, const char *fmt, ...)
{
    if (!condition) {
        return false;
    }

    va_list args;
    va_start(args, fmt);
    char logMessage[LOG_ERROR_MESSAGE_MAX_LEN];
    int ret = vsnprintf_s(logMessage, LOG_ERROR_MESSAGE_MAX_LEN, LOG_ERROR_MESSAGE_MAX_LEN - 1, fmt, args);
    va_end(args);
    if (ret >= 0) {
        LOG_ERROR("%s", logMessage);
    }
    return true;
}

typedef struct {
    ResultCode result;
    ResultCodeForCoAuth coResult;
} ResultCodeToCoAuthTable;

typedef struct {
    ResultCode result;
    HDF_STATUS hdfStatus;
} ResultCodeToHdfStatusTable;

int32_t ResultCodeToCoAuth(ResultCode result)
{
    static const ResultCodeToCoAuthTable table[] = {
        {RESULT_SUCCESS, SUCCESS},
        {RESULT_COMPARE_FAIL, FAIL},
        {RESULT_GENERAL_ERROR, GENERAL_ERROR},
        {RESULT_CANCELED, CANCELED},
        {RESULT_TIMEOUT, TIMEOUT},
        {RESULT_TYPE_NOT_SUPPORT, TYPE_NOT_SUPPORT},
        {RESULT_TRUST_LEVEL_NOT_SUPPORT, TRUST_LEVEL_NOT_SUPPORT},
        {RESULT_BUSY, BUSY},
        {RESULT_BAD_PARAM, INVALID_PARAMETERS},
        {RESULT_LOCKED, LOCKED},
        {RESULT_NOT_ENROLLED, NOT_ENROLLED},
        {RESULT_OPERATION_NOT_SUPPORT, OPERATION_NOT_SUPPORT}
    };

    for (uint32_t i = 0; i < sizeof(table) / sizeof(ResultCodeToCoAuthTable); ++i) {
        if (table[i].result == result) {
            return table[i].coResult;
        }
    }
    return GENERAL_ERROR;
}

HDF_STATUS ResultCodeToHdfStatus(ResultCode result)
{
    static const ResultCodeToHdfStatusTable table[] = {
        {RESULT_SUCCESS, HDF_SUCCESS},
        {RESULT_GENERAL_ERROR, HDF_FAILURE},
        {RESULT_TIMEOUT, HDF_ERR_TIMEOUT},
        {RESULT_BUSY, HDF_ERR_DEVICE_BUSY},
        {RESULT_BAD_PARAM, HDF_ERR_INVALID_PARAM},
        {RESULT_OPERATION_NOT_SUPPORT, HDF_ERR_NOT_SUPPORT}
    };

    for (int i = 0; i < sizeof(table) / sizeof(ResultCodeToHdfStatusTable); i++) {
        if (table[i].result == result) {
            return table[i].hdfStatus;
        }
    }
    return HDF_FAILURE;
}
