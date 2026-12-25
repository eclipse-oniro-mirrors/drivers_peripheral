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

#ifndef COMMON_DEFINE_H
#define COMMON_DEFINE_H

#include <stdint.h>

#include <hdf_base.h>
#include "fingerprint_log.h"

#ifdef __cplusplus
template<typename... Ts>
inline void Unused(Ts &&...)
{
}

extern "C" {
#else
static inline void UnusedConstPtr(const volatile void *ptr)
{
    (void)ptr;
}
#endif

typedef enum {
    RESULT_SUCCESS = 0x0,
    RESULT_GENERAL_ERROR,
    RESULT_BAD_PARAM,
    RESULT_BAD_COPY,
    RESULT_BAD_ALLOC,
    RESULT_NEED_INIT,
    RESULT_NOT_FOUND,
    RESULT_REACH_LIMIT,
    RESULT_DUPLICATE_CHECK_FAILED,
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
    RESULT_NOT_DETECTED,
    RESULT_COMPARE_FAIL,
    RESULT_LOCKED,
    RESULT_NOT_ENROLLED,
    RESULT_TIMEOUT,
    RESULT_TYPE_NOT_SUPPORT,
    RESULT_TRUST_LEVEL_NOT_SUPPORT,
    RESULT_OPEN_TRUST_CHANNEL_FAIL,
    RESULT_CLOSE_TRUST_CHANNEL_FAIL,
    RESULT_TRUST_CHANNEL_SEND_REQUEST_FAIL,
    RESULT_ENROLL_PROGRESS,
    RESULT_ALREADY_INIT,
    RESULT_ALREADY_ENROLLED,
    RESULT_FINGER_DOWN,
    RESULT_FINGER_UP,
    RESULT_FP_INSUFFICIENT,
    RESULT_FP_SINGLE_AUTH_RESULT,
    RESULT_OUT_OF_BOUNDS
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
    GOOD = 0,
    IMAGE_DIRTY,
    INSUFFICIENT,
    PARTIAL,
    TOO_FAST,
    TOO_SLOW,
    FINGER_DOWN,
    FINGER_UP,
    SINGLE_AUTH_RESULT,
    SINGLE_PRESS_RESULT,
    SAME_FINGER_AREA,
    FINGER_ALREADY_ENROLLED,
    FINGER_TOO_WET,
    ENROLL_PROGRESS,
    TRIGGER_FACE_AUTH,
    NOT_DETECTED,
    OUT_OF_BOUNDS
} TipCode;

typedef enum {
    ESL0 = 0,
    ESL1 = 1,
    ESL2 = 2,
    ESL3 = 3
} Esl;

/* ACL: Authentication Capability Level */
typedef enum {
    ACL0 = 0,
    ACL1 = 1,
    ACL2 = 2,
    ACL3 = 3
} Acl;

typedef enum {
    FRAMEWORK_CA_CMD_MASK = 0x010000,
    FRAMEWORK_TA_CMD_MASK = 0x0020000,
    ALGO_CA_CMD_MASK = 0x0040000,
    ALGO_TA_CMD_MASK = 0x0080000
} CmdMask;

typedef enum {
    FRAMEWORK_CA_CMD_INIT_ALGORITHM = FRAMEWORK_CA_CMD_MASK | 0x00a,
    FRAMEWORK_CA_CMD_TURN_ON_SENSOR_ILLUMINATION = FRAMEWORK_CA_CMD_MASK | 0x00b,
    FRAMEWORK_CA_CMD_TURN_OFF_SENSOR_ILLUMINATION = FRAMEWORK_CA_CMD_MASK | 0x00c,

    FRAMEWORK_TA_CMD_LOCK_TEMPLATE = FRAMEWORK_TA_CMD_MASK | 0x00b,
    FRAMEWORK_TA_CMD_UNLOCK_TEMPLATE = FRAMEWORK_TA_CMD_MASK | 0x00c,
    FRAMEWORK_TA_CMD_GET_REMAIN_ATTEMPTS = FRAMEWORK_TA_CMD_MASK | 0x0d,
    FRAMEWORK_TA_CMD_RESET_SCHEDULE = FRAMEWORK_TA_CMD_MASK | 0x0e,

    ALGO_CA_CMD_FINISH = ALGO_CA_CMD_MASK | 0x001,

    ALGO_TA_CMD_GET_PARAM = ALGO_TA_CMD_MASK | 0x00101,
    ALGO_TA_CMD_ROLLBACK = ALGO_TA_CMD_MASK | 0x103,
    ALGO_TA_CMD_SET_CACHED_TEMPLATES = ALGO_TA_CMD_MASK | 0x104,
    ALGO_TA_CMD_DELETE_TEMPLATE_DATA = ALGO_TA_CMD_MASK | 0x105,
    /* Auth/enroll/identify share PROCESS; scheduleStatus distinguishes the flow. */
    ALGO_TA_CMD_PROCESS = ALGO_TA_CMD_MASK | 0x106
} FingerprintAuthCmd;

/* Execution site for image capture and algorithm processing. */
typedef enum {
    CAPTURE_SITE_REE = 0,
    CAPTURE_SITE_TEE = 1,
    CAPTURE_SITE_MODULE = 2
} CaptureSite;

typedef enum {
    ALGO_SITE_REE = 0,
    ALGO_SITE_TEE = 1,
    ALGO_SITE_MODULE = 2
} AlgoSite;

typedef enum {
    IDLE = 0,
    ENROLLING = 1,
    AUTHENTICATING = 2,
    IDENTIFYING = 3,
    END = 4
} ScheduleStatus;

typedef enum {
    UNLOCKED_STATUS = 0,
    LOCKED_STATUS = 1
} LockedStatus;

ResultCodeForCoAuth ResultCodeToCoAuth(ResultCode result);
HDF_STATUS ResultCodeToHdfStatus(ResultCode result);

#ifdef __cplusplus
}
#endif

#endif // COMMON_DEFINE_H
