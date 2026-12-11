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

#ifndef FACE_COMMON_DEFINE_H
#define FACE_COMMON_DEFINE_H
#include <stdint.h>
#include <stdbool.h>
#include <hdf_base.h>
#include "face_log.h"

#ifdef __cplusplus
extern "C" {
#endif

void MarkParameterUnused(const void *parameter);

void MarkParameterUnusedBool(bool value);

bool IfTrueLogError(bool condition, const char *fmt, ...);

typedef enum {
    RESULT_SUCCESS = 0x0,
    RESULT_GENERAL_ERROR,
    RESULT_BAD_PARAM,
    RESULT_BAD_COPY,
    RESULT_BAD_ALLOC,
    RESULT_NEED_INIT,
    RESULT_NOT_FOUND,
    RESULT_REACH_LIMIT,
    RESULT_ALREADY_INIT,
    RESULT_SERIALIZE_FAILED,
    RESULT_BAD_OPEN,
    RESULT_BAD_CLOSE,
    RESULT_BAD_READ,
    RESULT_BAD_WRITE,
    RESULT_BAD_DEL,
    RESULT_BAD_MATCH,
    RESULT_BAD_SIGN,
    RESULT_BAD_VERIFY,
    RESULT_BUSY,
    RESULT_CANCELED,
    RESULT_OPERATION_NOT_SUPPORT,
    RESULT_FACE_FREEZE,
    RESULT_COMPARE_FAIL,
    RESULT_LOCKED,
    RESULT_NOT_ENROLLED,
    RESULT_TIMEOUT,
    RESULT_TYPE_NOT_SUPPORT,
    RESULT_TRUST_LEVEL_NOT_SUPPORT,
    RESULT_OPEN_TRUST_CHANNEL_FAIL,
    RESULT_CLOSE_TRUST_CHANNEL_FAIL,
    RESULT_TRUST_CHANNEL_SEND_REQUEST_FAIL
} ResultCode;

typedef enum {
    SUCCESS = 0,
    FAIL = 1,
    GENERAL_ERROR = 2,
    CANCELED = 3,
    TIMEOUT = 4,
    TYPE_NOT_SUPPORT = 5,
    TRUST_LEVEL_NOT_SUPPORT = 6,
    BUSY = 7,
    INVALID_PARAMETERS = 8,
    LOCKED = 9,
    NOT_ENROLLED = 10,
    OPERATION_NOT_SUPPORT = 11,
    FRAMEWORK_RESULT_CODE_MAX,
    VENDOR_RESULT_CODE_BEGIN = 10000
} ResultCodeForCoAuth;

typedef enum {
    ESL0 = 0,
    ESL1 = 1,
    ESL2 = 2,
    ESL3 = 3
} Esl;

typedef enum {
    ACL0 = 0,
    ACL1 = 1,
    ACL2 = 2,
    ACL3 = 3
} Acl;

typedef enum {
    FRAMEWORK_CA_CMD_MASK = 0x10000,
    ALGO_CA_CMD_MASK = 0x20000,
    FRAMEWORK_TA_CMD_MASK = 0x40000,
    ALGO_TA_CMD_MASK = 0x80000
} CmdMask;

typedef enum {
    FRAMEWORK_CA_CMD_INIT_ALGORITHM = FRAMEWORK_CA_CMD_MASK | 0x0001,

    FRAMEWORK_TA_CMD_LOCK_TEMPLATE = FRAMEWORK_TA_CMD_MASK | 0x0001,
    FRAMEWORK_TA_CMD_UNLOCK_TEMPLATE = FRAMEWORK_TA_CMD_MASK | 0x0002,
    FRAMEWORK_TA_CMD_GET_REMAIN_ATTEMPTS = FRAMEWORK_TA_CMD_MASK | 0x0003,

    ALGO_CA_CMD_FINISH = ALGO_CA_CMD_MASK | 0x0001,
    ALGO_CA_CMD_SET_IMAGE_ENCODE_TYPE = ALGO_CA_CMD_MASK | 0x0002,

    ALGO_TA_CMD_GET_PARAM = ALGO_TA_CMD_MASK | 0x0001,
    ALGO_TA_CMD_SET_FEATURE = ALGO_TA_CMD_MASK | 0x0002,
    ALGO_TA_CMD_ROLLBACK = ALGO_TA_CMD_MASK | 0x0003,
    ALGO_TA_CMD_SET_CACHED_TEMPLATES = ALGO_TA_CMD_MASK | 0x0004,
    ALGO_TA_CMD_DELETE_TEMPLATE_DATA = ALGO_TA_CMD_MASK | 0x0005
} FaceAuthCmd;

typedef enum {
    IDLE = 0,
    ENROLLING = 1,
    AUTHENTICATING = 2,
    IDENTIFYING = 3,
    END = 4
} ScheduleState;

typedef enum {
    UNLOCKED_STATUS = 0,
    LOCKED_STATUS = 1
} LockedStatus;

typedef enum {
    IMAGE_ENCODE_TYPE_NULL = 0,
    IMAGE_ENCODE_TYPE_JPEG = 1
} ImageEncodeType;

int32_t ResultCodeToCoAuth(ResultCode result);
HDF_STATUS ResultCodeToHdfStatus(ResultCode result);

#ifdef __cplusplus
}
#endif

#endif // FACE_COMMON_DEFINE_H
