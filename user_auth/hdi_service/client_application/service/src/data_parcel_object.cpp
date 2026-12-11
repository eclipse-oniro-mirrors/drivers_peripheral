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
#include "data_parcel_object.h"

#undef LOG_TAG
#define LOG_TAG "USER_AUTH_HDI"

namespace OHOS {
namespace HDI {
namespace UserAuth {

#define SERIALIZE_VARIABLE(parcel, var, type) \
    do { \
        if (!DataParcelWrite##type(parcel, (var))) { \
            IAM_LOGE(#var" write failed"); \
            return false; \
        } \
    } while (0)

#define DESERIALIZE_VARIABLE(parcel, var, type) \
    do { \
        if (!DataParcelRead##type(parcel, (var))) { \
            IAM_LOGE(#var" read failed"); \
            return false; \
        } \
    } while (0)

#define SERIALIZE_FIELD(parcel, object, field, type, realType) \
    do { \
        if (!DataParcelWrite##type(parcel, (object)->field)) { \
            IAM_LOGE(#object" "#field" write failed"); \
            return false; \
        } \
    } while (0)

#define DESERIALIZE_FIELD(parcel, object, field, type, realType) \
    do { \
        if (!DataParcelRead##type(parcel, (realType *)(&((object)->field)))) { \
            IAM_LOGE(#object" "#field" read failed"); \
            return false; \
        } \
    } while (0)

static bool SerializeArray(DataParcel *parcel, const void *data, uint32_t len)
{
    if (len == 0) {
        return true;
    }
    if (!DataParcelWriteRawData(parcel, data, len)) {
        IAM_LOGE("Array write failed");
        return false;
    }
    return true;
}

static bool DeserializeArray(DataParcel *parcel, void *dest, uint32_t destSize, bool isDestFree)
{
    if (dest == NULL) {
        return false;
    }
    const void *arrData = DataParcelReadRawData(parcel, destSize);
    if (arrData == NULL) {
        IAM_LOGE("Array read failed");
        if (isDestFree) {
            Free(dest);
        }
        return false;
    }
    if (memcpy_s(dest, destSize, arrData, destSize) != 0) {
        IAM_LOGE("Array memcpy failed");
        if (isDestFree) {
            Free(dest);
        }
        return false;
    }
    return true;
}

static bool SerializeBuffer(DataParcel *parcel, const Buffer *buf)
{
    if (!buf) {
        LOG_INFO("Buffer is NULL");
        if (!DataParcelWriteUint32(parcel, 0)) {
            IAM_LOGE("Buffer contentSize write failed");
            return false;
        }
        return true;
    }

    if (!DataParcelWriteUint32(parcel, buf->contentSize)) {
        IAM_LOGE("Buffer contentSize write failed");
        return false;
    }
    if (buf->contentSize > 0 && buf->buf) {
        if (!DataParcelWriteRawData(parcel, buf->buf, buf->contentSize)) {
            IAM_LOGE("Buffer buf write failed");
            return false;
        }
    }
    return true;
}

static bool DeserializeBufferContent(DataParcel *parcel, Buffer *buf)
{
    // contentSize originates from the TA; bound it before Malloc to prevent OOM.
    if (buf->contentSize > DATA_PARCEL_MAX_BUF_SIZE) {
        IAM_LOGE("Buffer contentSize %{public}u exceeds max %{public}u", buf->contentSize,
            DATA_PARCEL_MAX_BUF_SIZE);
        return false;
    }
    buf->maxSize = buf->contentSize;
    if (buf->contentSize > 0) {
        buf->buf = (uint8_t *)Malloc(buf->contentSize);
        if (!buf->buf) {
            IAM_LOGE("Buffer buf alloc failed");
            return false;
        }
        const void *rawData = DataParcelReadRawData(parcel, buf->contentSize);
        if (rawData == NULL) {
            IAM_LOGE("Buffer buf read failed");
            Free(buf->buf);
            buf->buf = NULL;
            return false;
        }
        if (memcpy_s(buf->buf, buf->contentSize, rawData, buf->contentSize) != 0) {
            IAM_LOGE("Buffer buf copy failed");
            Free(buf->buf);
            buf->buf = NULL;
            return false;
        }
    } else {
        // Keep the non-null struct with an empty buf, symmetric with DataParcelReadBufferObj,
        // so callers that check *buf != NULL do not get a dangling/NULL object on success.
        buf->buf = NULL;
        buf->maxSize = 0;
    }
    return true;
}

static bool DeserializeBuffer(DataParcel *parcel, Buffer **buf)
{
    if (!buf) {
        IAM_LOGE("buf is invalid");
        return false;
    }
    *buf = (Buffer *)Malloc(sizeof(Buffer));
    if (*buf == NULL) {
        IAM_LOGE("Buffer malloc failed");
        return false;
    }
    if (!DataParcelReadUint32(parcel, &(*buf)->contentSize)) {
        IAM_LOGE("Buffer contentSize read failed");
        Free(*buf);
        *buf = NULL;
        return false;
    }
    if (!DeserializeBufferContent(parcel, *buf)) {
        Free((*buf)->buf);
        Free(*buf);
        *buf = NULL;
        return false;
    }
    return true;
}

// --- AssociateId ---
bool DataParcelWriteAssociateId(DataParcel *parcel, const AssociateId *associateId)
{
    IAM_LOGI("AssociateId write start");
    if (parcel == NULL || associateId == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, associateId, contextId, Uint64, uint64_t);
    SERIALIZE_FIELD(parcel, associateId, userId, Int32, int32_t);
    return true;
}

bool DataParcelReadAssociateId(DataParcel *parcel, AssociateId *associateId)
{
    IAM_LOGI("AssociateId read start");
    if (parcel == NULL || associateId == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, associateId, contextId, Uint64, uint64_t);
    DESERIALIZE_FIELD(parcel, associateId, userId, Int32, int32_t);
    return true;
}

// --- Uint64Array ---
bool DataParcelWriteUint64Array(DataParcel *parcel, const Uint64Array *array)
{
    IAM_LOGI("Uint64Array write start");
    if (parcel == NULL || array == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, array, len, Uint32, uint32_t);
    if (array->len > 0 && array->data != NULL) {
        if (!SerializeArray(parcel, (uint8_t *)array->data, array->len * sizeof(uint64_t))) {
            return false;
        }
    }
    return true;
}

bool DataParcelReadUint64Array(DataParcel *parcel, Uint64Array *array)
{
    IAM_LOGI("Uint64Array read start");
    if (parcel == NULL || array == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, array, len, Uint32, uint32_t);
    if (array->len == 0) {
        array->data = NULL;
        return true;
    }
    if (array->len > UINT32_MAX / sizeof(uint64_t) || array->len > parcel->bufferLeft / sizeof(uint64_t)) {
        IAM_LOGE("array len %{public}u too large", array->len);
        return false;
    }
    array->data = (uint64_t *)Malloc(array->len * sizeof(uint64_t));
    if (!array->data) {
        IAM_LOGE("alloc failed");
        return false;
    }
    if (!DeserializeArray(parcel, (uint8_t *)array->data, (array->len * sizeof(uint64_t)), true)) {
        // DeserializeArray frees array->data on failure; clear the dangling pointer.
        array->data = NULL;
        return false;
    }
    return true;
}

// --- ExecutorInfoHal ---
bool DataParcelWriteExecutorInfoHal(DataParcel *parcel, const ExecutorInfoHal *excutor)
{
    if (parcel == NULL || excutor == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, excutor, executorIndex, Uint64, uint64_t);
    SERIALIZE_FIELD(parcel, excutor, authType, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, excutor, executorSensorHint, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, excutor, executorRole, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, excutor, executorMatcher, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, excutor, esl, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, excutor, maxTemplateAcl, Uint32, uint32_t);
    if (!SerializeArray(parcel, excutor->pubKey, PUBLIC_KEY_LEN)) {
        return false;
    }
    if (!SerializeArray(parcel, excutor->deviceUdid, UDID_LEN)) {
        return false;
    }
    return true;
}

bool DataParcelReadExecutorInfoHal(DataParcel *parcel, ExecutorInfoHal *excutor)
{
    if (parcel == NULL || excutor == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, excutor, executorIndex, Uint64, uint64_t);
    DESERIALIZE_FIELD(parcel, excutor, authType, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, excutor, executorSensorHint, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, excutor, executorRole, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, excutor, executorMatcher, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, excutor, esl, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, excutor, maxTemplateAcl, Uint32, uint32_t);
    if (!DeserializeArray(parcel, excutor->pubKey, PUBLIC_KEY_LEN, false)) {
        return false;
    }
    if (!DeserializeArray(parcel, excutor->deviceUdid, UDID_LEN, false)) {
        return false;
    }
    return true;
}

// --- CoAuthSchedule ---
bool DataParcelWriteCoAuthSchedule(DataParcel *parcel, const CoAuthSchedule *schedule)
{
    IAM_LOGI("CoAuthSchedule write start");
    if (parcel == NULL || schedule == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, schedule, scheduleId, Uint64, uint64_t);
    SERIALIZE_FIELD(parcel, schedule, authType, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, schedule, scheduleMode, Uint32, uint32_t);
    if (!DataParcelWriteAssociateId(parcel, &schedule->associateId)) {
        IAM_LOGE("schedule associateId write failed");
        return false;
    }
    if (!DataParcelWriteUint64Array(parcel, &schedule->templateIds)) {
        IAM_LOGE("schedule templateIds write failed");
        return false;
    }
    SERIALIZE_FIELD(parcel, schedule, executorSize, Uint32, uint32_t);
    if (schedule->executorSize > MAX_EXECUTOR_SIZE) {
        IAM_LOGE("executorSize %{public}u exceeds max %{public}d", schedule->executorSize, MAX_EXECUTOR_SIZE);
        return false;
    }
    for (uint32_t i = 0; i < schedule->executorSize; i++) {
        SERIALIZE_VARIABLE(parcel, &schedule->executors[i], ExecutorInfoHal);
    }
    SERIALIZE_FIELD(parcel, schedule, userType, Int32, int32_t);
    IAM_LOGI("CoAuthSchedule write end");
    return true;
}

bool DataParcelReadCoAuthSchedule(DataParcel *parcel, CoAuthSchedule *schedule)
{
    if (parcel == NULL || schedule == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, schedule, scheduleId, Uint64, uint64_t);
    DESERIALIZE_FIELD(parcel, schedule, authType, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, schedule, scheduleMode, Uint32, uint32_t);
    if (!DataParcelReadAssociateId(parcel, &schedule->associateId)) {
        IAM_LOGE("schedule associateId read failed");
        return false;
    }
    if (!DataParcelReadUint64Array(parcel, &schedule->templateIds)) {
        IAM_LOGE("schedule templateIds read failed");
        return false;
    }
    DESERIALIZE_FIELD(parcel, schedule, executorSize, Uint32, uint32_t);
    if (schedule->executorSize > MAX_EXECUTOR_SIZE) {
        IAM_LOGE("executorSize %{public}u exceeds max %{public}d", schedule->executorSize, MAX_EXECUTOR_SIZE);
        return false;
    }
    for (uint32_t i = 0; i < schedule->executorSize; i++) {
        DESERIALIZE_VARIABLE(parcel, &schedule->executors[i], ExecutorInfoHal);
    }
    DESERIALIZE_FIELD(parcel, schedule, userType, Int32, int32_t);
    return true;
}

bool DataParcelReadCoAuthScheduleGuard(DataParcel *parcel, CoAuthSchedule *schedule)
{
    if (parcel == NULL || schedule == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    if (!DataParcelReadCoAuthSchedule(parcel, schedule)) {
        if (schedule->templateIds.data) {
            Free(schedule->templateIds.data);
            schedule->templateIds.data = NULL;
        }
        return false;
    }
    return true;
}

void FreeCoAuthSchedule(CoAuthSchedule *schedule)
{
    if (schedule == NULL) {
        return;
    }

    if (schedule->templateIds.data) {
        Free(schedule->templateIds.data);
        schedule->templateIds.data = NULL;
    }
    Free(schedule);
}

// --- Buffer ---
bool DataParcelWriteBufferObj(DataParcel *parcel, const Buffer *buf)
{
    if (parcel == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    if (buf == NULL) {
        IAM_LOGI("buf NULL");
        if (!DataParcelWriteUint32(parcel, 0)) {
            IAM_LOGE("write size 0 failed");
            return false;
        }
        return true;
    }
    if (!DataParcelWriteUint32(parcel, buf->contentSize)) {
        IAM_LOGE("write content size failed");
        return false;
    }
    if (buf->contentSize > 0 && buf->buf) {
        if (!DataParcelWriteRawData(parcel, buf->buf, buf->contentSize)) {
            IAM_LOGE("write buf data failed");
            return false;
        }
    }
    return true;
}

bool DataParcelReadBufferObj(DataParcel *parcel, Buffer *buf)
{
    if (parcel == NULL || buf == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    if (!DataParcelReadUint32(parcel, &buf->contentSize)) {
        IAM_LOGE("contentSize read failed");
        return false;
    }
    // contentSize originates from the TA; bound it before Malloc to prevent OOM.
    if (buf->contentSize > DATA_PARCEL_MAX_BUF_SIZE) {
        IAM_LOGE("contentSize %{public}u exceeds max %{public}u", buf->contentSize, DATA_PARCEL_MAX_BUF_SIZE);
        buf->contentSize = 0;
        buf->maxSize = 0;
        return false;
    }
    buf->maxSize = buf->contentSize;
    if (buf->contentSize > 0) {
        buf->buf = (uint8_t *)Malloc(buf->contentSize);
        if (!buf->buf) {
            IAM_LOGE("buf alloc failed");
            return false;
        }
        const void *rawData = DataParcelReadRawData(parcel, buf->contentSize);
        if (rawData == NULL) {
            IAM_LOGE("read buf data failed");
            Free(buf->buf);
            buf->buf = NULL;
            return false;
        }
        if (memcpy_s(buf->buf, buf->maxSize, rawData, buf->contentSize) != 0) {
            IAM_LOGE("copy buf data failed");
            Free(buf->buf);
            buf->buf = NULL;
            return false;
        }
    } else {
        buf->buf = NULL;
    }
    return true;
}

// --- CredentialInfoHal ---
bool DataParcelWriteCredentialInfoHal(DataParcel *parcel, const CredentialInfoHal *info)
{
    if (parcel == NULL || info == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, info, credentialId, Uint64, uint64_t);
    SERIALIZE_FIELD(parcel, info, templateId, Uint64, uint64_t);
    SERIALIZE_FIELD(parcel, info, authType, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, info, executorSensorHint, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, info, executorMatcher, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, info, capabilityLevel, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, info, credentialType, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, info, isAbandoned, Bool, bool);
    SERIALIZE_FIELD(parcel, info, enrolledSysTime, Uint64, uint64_t);
    SERIALIZE_FIELD(parcel, info, abandonedSysTime, Uint64, uint64_t);
    return true;
}

bool DataParcelReadCredentialInfoHal(DataParcel *parcel, CredentialInfoHal *info)
{
    if (parcel == NULL || info == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, info, credentialId, Uint64, uint64_t);
    DESERIALIZE_FIELD(parcel, info, templateId, Uint64, uint64_t);
    DESERIALIZE_FIELD(parcel, info, authType, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, info, executorSensorHint, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, info, executorMatcher, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, info, capabilityLevel, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, info, credentialType, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, info, isAbandoned, Bool, bool);
    DESERIALIZE_FIELD(parcel, info, enrolledSysTime, Uint64, uint64_t);
    DESERIALIZE_FIELD(parcel, info, abandonedSysTime, Uint64, uint64_t);
    return true;
}

// --- CredentialInfoHalEx ---
bool DataParcelWriteCredentialInfoHalEx(DataParcel *parcel, const CredentialInfoHalEx *info)
{
    if (parcel == NULL || info == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    if (!DataParcelWriteCredentialInfoHal(parcel, &info->origin)) {
        IAM_LOGE("info origin write failed");
        return false;
    }
    SERIALIZE_FIELD(parcel, info, executorIndex, Uint64, uint64_t);
    SERIALIZE_FIELD(parcel, info, validityPeriod, Int64, int64_t);
    return true;
}

bool DataParcelReadCredentialInfoHalEx(DataParcel *parcel, CredentialInfoHalEx *info)
{
    if (parcel == NULL || info == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    if (!DataParcelReadCredentialInfoHal(parcel, &info->origin)) {
        IAM_LOGE("info origin read failed");
        return false;
    }
    DESERIALIZE_FIELD(parcel, info, executorIndex, Uint64, uint64_t);
    DESERIALIZE_FIELD(parcel, info, validityPeriod, Int64, int64_t);
    return true;
}

// --- EnrolledInfoHal ---
bool DataParcelWriteEnrolledInfoHal(DataParcel *parcel, const EnrolledInfoHal *info)
{
    if (parcel == NULL || info == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, info, authType, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, info, enrolledId, Uint64, uint64_t);
    return true;
}

bool DataParcelReadEnrolledInfoHal(DataParcel *parcel, EnrolledInfoHal *info)
{
    if (parcel == NULL || info == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, info, authType, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, info, enrolledId, Uint64, uint64_t);
    return true;
}

// --- EnrolledStateHal ---
bool DataParcelWriteEnrolledStateHal(DataParcel *parcel, const EnrolledStateHal *state)
{
    if (parcel == NULL || state == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, state, credentialDigest, Uint64, uint64_t);
    SERIALIZE_FIELD(parcel, state, credentialCount, Uint16, uint16_t);
    return true;
}

bool DataParcelReadEnrolledStateHal(DataParcel *parcel, EnrolledStateHal *state)
{
    if (parcel == NULL || state == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, state, credentialDigest, Uint64, uint64_t);
    DESERIALIZE_FIELD(parcel, state, credentialCount, Uint16, uint16_t);
    return true;
}

// --- GlobalConfigParamHal ---
bool DataParcelWriteGlobalConfigParamHal(DataParcel *parcel, const GlobalConfigParamHal *param)
{
    if (parcel == NULL || param == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, param, type, Int32, int32_t);
    SERIALIZE_FIELD(parcel, param, value.pinExpiredPeriod, Int64, int64_t);
    SERIALIZE_FIELD(parcel, param, userIdNum, Uint32, uint32_t);
    for (uint32_t i = 0; i < param->userIdNum && i < MAX_USER; i++) {
        SERIALIZE_FIELD(parcel, param, userIds[i], Int32, int32_t);
    }
    SERIALIZE_FIELD(parcel, param, authTypeNum, Uint32, uint32_t);
    for (uint32_t i = 0; i < param->authTypeNum && i < MAX_AUTH_TYPE_LEN; i++) {
        SERIALIZE_FIELD(parcel, param, authTypes[i], Uint32, uint32_t);
    }
    return true;
}

bool DataParcelReadGlobalConfigParamHal(DataParcel *parcel, GlobalConfigParamHal *param)
{
    if (parcel == NULL || param == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, param, type, Int32, int32_t);
    DESERIALIZE_FIELD(parcel, param, value.pinExpiredPeriod, Int64, int64_t);
    DESERIALIZE_FIELD(parcel, param, userIdNum, Uint32, uint32_t);
    for (uint32_t i = 0; i < param->userIdNum && i < MAX_USER; i++) {
        DESERIALIZE_FIELD(parcel, param, userIds[i], Int32, int32_t);
    }
    DESERIALIZE_FIELD(parcel, param, authTypeNum, Uint32, uint32_t);
    for (uint32_t i = 0; i < param->authTypeNum && i < MAX_AUTH_TYPE_LEN; i++) {
        DESERIALIZE_FIELD(parcel, param, authTypes[i], Uint32, uint32_t);
    }
    return true;
}

// --- PermissionCheckParam ---
bool DataParcelWritePermissionCheckParam(DataParcel *parcel, const PermissionCheckParam *param)
{
    if (parcel == NULL || param == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    if (!SerializeArray(parcel, param->token, AUTH_TOKEN_LEN)) {
        return false;
    }
    SERIALIZE_FIELD(parcel, param, userId, Int32, int32_t);
    SERIALIZE_FIELD(parcel, param, authType, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, param, executorSensorHint, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, param, userType, Int32, int32_t);
    return true;
}

bool DataParcelReadPermissionCheckParam(DataParcel *parcel, PermissionCheckParam *param)
{
    if (parcel == NULL || param == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    if (!DeserializeArray(parcel, param->token, AUTH_TOKEN_LEN, false)) {
        return false;
    }
    DESERIALIZE_FIELD(parcel, param, userId, Int32, int32_t);
    DESERIALIZE_FIELD(parcel, param, authType, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, param, executorSensorHint, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, param, userType, Int32, int32_t);
    return true;
}

// --- CredentialDeleteParam ---
bool DataParcelWriteCredentialDeleteParam(DataParcel *parcel, const CredentialDeleteParam *param)
{
    if (parcel == NULL || param == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    if (!SerializeArray(parcel, param->token, AUTH_TOKEN_LEN)) {
        return false;
    }
    SERIALIZE_FIELD(parcel, param, userId, Int32, int32_t);
    SERIALIZE_FIELD(parcel, param, credentialId, Uint64, uint64_t);
    return true;
}

bool DataParcelReadCredentialDeleteParam(DataParcel *parcel, CredentialDeleteParam *param)
{
    if (parcel == NULL || param == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    if (!DeserializeArray(parcel, param->token, AUTH_TOKEN_LEN, false)) {
        return false;
    }
    DESERIALIZE_FIELD(parcel, param, userId, Int32, int32_t);
    DESERIALIZE_FIELD(parcel, param, credentialId, Uint64, uint64_t);
    return true;
}

// --- IdentifyParam ---
bool DataParcelWriteIdentifyParam(DataParcel *parcel, const IdentifyParam *param)
{
    if (parcel == NULL || param == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, param, contextId, Uint64, uint64_t);
    if (!SerializeArray(parcel, param->challenge, CHALLENGE_LEN)) {
        return false;
    }
    SERIALIZE_FIELD(parcel, param, authType, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, param, executorSensorHint, Uint32, uint32_t);
    return true;
}

bool DataParcelReadIdentifyParam(DataParcel *parcel, IdentifyParam *param)
{
    if (parcel == NULL || param == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, param, contextId, Uint64, uint64_t);
    if (!DeserializeArray(parcel, param->challenge, CHALLENGE_LEN, false)) {
        return false;
    }
    DESERIALIZE_FIELD(parcel, param, authType, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, param, executorSensorHint, Uint32, uint32_t);
    return true;
}

// --- CreateExecutorMsgInfo ---
bool DataParcelWriteCreateExecutorMsgInfo(DataParcel *parcel, const CreateExecutorMsgInfo *info)
{
    if (parcel == NULL || info == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, info, userId, Int32, int32_t);
    SERIALIZE_FIELD(parcel, info, authPropertyMode, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, info, triggerAuthType, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, info, authTrustLevel, Uint32, uint32_t);
    return true;
}

bool DataParcelReadCreateExecutorMsgInfo(DataParcel *parcel, CreateExecutorMsgInfo *info)
{
    if (parcel == NULL || info == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, info, userId, Int32, int32_t);
    DESERIALIZE_FIELD(parcel, info, authPropertyMode, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, info, triggerAuthType, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, info, authTrustLevel, Uint32, uint32_t);
    return true;
}

// --- CredentialCondition ---
bool DataParcelWriteCredentialCondition(DataParcel *parcel, const CredentialCondition *cond)
{
    if (parcel == NULL || cond == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, cond, conditionFactor, Uint64, uint64_t);
    SERIALIZE_FIELD(parcel, cond, credentialId, Uint64, uint64_t);
    SERIALIZE_FIELD(parcel, cond, templateId, Uint64, uint64_t);
    SERIALIZE_FIELD(parcel, cond, authType, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, cond, executorSensorHint, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, cond, executorMatcher, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, cond, userId, Int32, int32_t);
    return true;
}

bool DataParcelReadCredentialCondition(DataParcel *parcel, CredentialCondition *cond)
{
    if (parcel == NULL || cond == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, cond, conditionFactor, Uint64, uint64_t);
    DESERIALIZE_FIELD(parcel, cond, credentialId, Uint64, uint64_t);
    DESERIALIZE_FIELD(parcel, cond, templateId, Uint64, uint64_t);
    DESERIALIZE_FIELD(parcel, cond, authType, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, cond, executorSensorHint, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, cond, executorMatcher, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, cond, userId, Int32, int32_t);
    return true;
}

// --- ReuseUnlockParamHal ---
bool DataParcelWriteReuseUnlockParamHal(DataParcel *parcel, const ReuseUnlockParamHal *param)
{
    if (parcel == NULL || param == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, param, userId, Int32, int32_t);
    SERIALIZE_FIELD(parcel, param, authTrustLevel, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, param, authTypeSize, Uint32, uint32_t);
    for (uint32_t i = 0; i < param->authTypeSize && i < MAX_AUTH_TYPE_LEN; i++) {
        SERIALIZE_FIELD(parcel, param, authTypes[i], Uint32, uint32_t);
    }
    if (!SerializeArray(parcel, param->challenge, CHALLENGE_LEN)) {
        return false;
    }
    SERIALIZE_FIELD(parcel, param, reuseUnlockResultDuration, Uint64, uint64_t);
    SERIALIZE_FIELD(parcel, param, reuseUnlockResultMode, Uint32, uint32_t);
    return true;
}

bool DataParcelReadReuseUnlockParamHal(DataParcel *parcel, ReuseUnlockParamHal *param)
{
    if (parcel == NULL || param == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, param, userId, Int32, int32_t);
    DESERIALIZE_FIELD(parcel, param, authTrustLevel, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, param, authTypeSize, Uint32, uint32_t);
    for (uint32_t i = 0; i < param->authTypeSize && i < MAX_AUTH_TYPE_LEN; i++) {
        DESERIALIZE_FIELD(parcel, param, authTypes[i], Uint32, uint32_t);
    }
    if (!DeserializeArray(parcel, param->challenge, CHALLENGE_LEN, false)) {
        return false;
    }
    DESERIALIZE_FIELD(parcel, param, reuseUnlockResultDuration, Uint64, uint64_t);
    DESERIALIZE_FIELD(parcel, param, reuseUnlockResultMode, Uint32, uint32_t);
    return true;
}

// --- ReuseUnlockResult ---
bool DataParcelWriteReuseUnlockResult(DataParcel *parcel, const ReuseUnlockResult *result)
{
    if (parcel == NULL || result == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, result, authType, Int32, int32_t);
    if (!SerializeArray(parcel, result->token, AUTH_TOKEN_LEN)) {
        return false;
    }
    if (!DataParcelWriteEnrolledStateHal(parcel, &result->enrolledState)) {
        IAM_LOGE("result enrolledState write failed");
        return false;
    }
    return true;
}

bool DataParcelReadReuseUnlockResult(DataParcel *parcel, ReuseUnlockResult *result)
{
    if (parcel == NULL || result == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, result, authType, Int32, int32_t);
    if (!DeserializeArray(parcel, result->token, AUTH_TOKEN_LEN, false)) {
        return false;
    }
    if (!DataParcelReadEnrolledStateHal(parcel, &result->enrolledState)) {
        IAM_LOGE("result enrolledState read failed");
        return false;
    }
    return true;
}

// --- ScheduleInfoParam ---
bool DataParcelWriteScheduleInfoParam(DataParcel *parcel, const ScheduleInfoParam *param)
{
    if (parcel == NULL || param == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, param, scheduleId, Uint64, uint64_t);
    SERIALIZE_FIELD(parcel, param, authType, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, param, executorMatcher, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, param, scheduleMode, Int32, int32_t);
    SERIALIZE_FIELD(parcel, param, executorIndex, Uint64, uint64_t);
    if (!SerializeBuffer(parcel, param->executorMessages)) {
        return false;
    }
    if (!SerializeArray(parcel, param->localUdid, UDID_LEN)) {
        return false;
    }
    if (!SerializeArray(parcel, param->remoteUdid, UDID_LEN)) {
        return false;
    }
    return true;
}

bool DataParcelReadScheduleInfoParam(DataParcel *parcel, ScheduleInfoParam *param)
{
    if (parcel == NULL || param == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, param, scheduleId, Uint64, uint64_t);
    DESERIALIZE_FIELD(parcel, param, authType, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, param, executorMatcher, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, param, scheduleMode, Int32, int32_t);
    DESERIALIZE_FIELD(parcel, param, executorIndex, Uint64, uint64_t);
    if (!DeserializeBuffer(parcel, &param->executorMessages)) {
        return false;
    }
    if (!DeserializeArray(parcel, param->localUdid, UDID_LEN, false)) {
        return false;
    }
    if (!DeserializeArray(parcel, param->remoteUdid, UDID_LEN, false)) {
        return false;
    }
    return true;
}

void FreeScheduleInfoParam(ScheduleInfoParam *param)
{
    if (param == NULL) {
        return;
    }
    DestoryBuffer(param->executorMessages);
    param->executorMessages = NULL;
}

// --- AuthResultParam ---
bool DataParcelWriteAuthResultParam(DataParcel *parcel, const AuthResultParam *param)
{
    if (parcel == NULL || param == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, param, result, Int32, int32_t);
    SERIALIZE_FIELD(parcel, param, lockoutDuration, Int32, int32_t);
    SERIALIZE_FIELD(parcel, param, remainAttempts, Int32, int32_t);
    SERIALIZE_FIELD(parcel, param, userId, Int32, int32_t);
    if (!SerializeBuffer(parcel, param->token)) {
        return false;
    }
    if (!SerializeBuffer(parcel, param->remoteAuthResultMsg)) {
        return false;
    }
    if (!SerializeArray(parcel, param->localUdid, UDID_LEN)) {
        return false;
    }
    if (!SerializeArray(parcel, param->remoteUdid, UDID_LEN)) {
        return false;
    }
    return true;
}

bool DataParcelReadAuthResultParam(DataParcel *parcel, AuthResultParam *param)
{
    if (parcel == NULL || param == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, param, result, Int32, int32_t);
    DESERIALIZE_FIELD(parcel, param, lockoutDuration, Int32, int32_t);
    DESERIALIZE_FIELD(parcel, param, remainAttempts, Int32, int32_t);
    DESERIALIZE_FIELD(parcel, param, userId, Int32, int32_t);
    if (!DeserializeBuffer(parcel, &param->token)) {
        return false;
    }
    if (!DeserializeBuffer(parcel, &param->remoteAuthResultMsg)) {
        return false;
    }
    if (!DeserializeArray(parcel, &param->localUdid, UDID_LEN, false)) {
        return false;
    }
    if (!DeserializeArray(parcel, &param->remoteUdid, UDID_LEN, false)) {
        return false;
    }
    return true;
}

void FreeAuthResultParam(AuthResultParam *param)
{
    if (param == NULL) {
        return;
    }

    DestoryBuffer(param->token);
    DestoryBuffer(param->remoteAuthResultMsg);
    param->token = NULL;
    param->remoteAuthResultMsg = NULL;
}

// --- AuthResult ---
bool DataParcelWriteAuthResult(DataParcel *parcel, const AuthResult *result)
{
    if (parcel == NULL || result == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, result, userId, Int32, int32_t);
    SERIALIZE_FIELD(parcel, result, authType, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, result, freezingTime, Int32, int32_t);
    SERIALIZE_FIELD(parcel, result, remainTimes, Int32, int32_t);
    SERIALIZE_FIELD(parcel, result, result, Int32, int32_t);
    if (!SerializeBuffer(parcel, result->rootSecret)) {
        return false;
    }
    SERIALIZE_FIELD(parcel, result, credentialDigest, Uint64, uint64_t);
    SERIALIZE_FIELD(parcel, result, credentialCount, Uint16, uint16_t);
    SERIALIZE_FIELD(parcel, result, pinExpiredInfo, Int64, int64_t);
    if (!SerializeBuffer(parcel, result->remoteAuthResultMsg)) {
        return false;
    }
    SERIALIZE_FIELD(parcel, result, credentialId, Uint64, uint64_t);
    return true;
}

bool DataParcelReadAuthResult(DataParcel *parcel, AuthResult *result)
{
    if (parcel == NULL || result == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, result, userId, Int32, int32_t);
    DESERIALIZE_FIELD(parcel, result, authType, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, result, freezingTime, Int32, int32_t);
    DESERIALIZE_FIELD(parcel, result, remainTimes, Int32, int32_t);
    DESERIALIZE_FIELD(parcel, result, result, Int32, int32_t);
    if (!DeserializeBuffer(parcel, &result->rootSecret)) {
        return false;
    }
    DESERIALIZE_FIELD(parcel, result, credentialDigest, Uint64, uint64_t);
    DESERIALIZE_FIELD(parcel, result, credentialCount, Uint16, uint16_t);
    DESERIALIZE_FIELD(parcel, result, pinExpiredInfo, Int64, int64_t);
    if (!DeserializeBuffer(parcel, &result->remoteAuthResultMsg)) {
        return false;
    }
    DESERIALIZE_FIELD(parcel, result, credentialId, Uint64, uint64_t);
    return true;
}

void FreeAuthResult(AuthResult *result)
{
    if (result == NULL) {
        return;
    }

    DestoryBuffer(result->rootSecret);
    DestoryBuffer(result->remoteAuthResultMsg);
    result->rootSecret = NULL;
    result->remoteAuthResultMsg = NULL;
}

// --- UpdateCredentialOutput ---
bool DataParcelWriteUpdateCredentialOutput(DataParcel *parcel, const UpdateCredentialOutput *output)
{
    if (parcel == NULL || output == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, output, credentialId, Uint64, uint64_t);
    if (!DataParcelWriteCredentialInfoHal(parcel, &output->deletedCredential)) {
        IAM_LOGE("output deletedCredential write failed");
        return false;
    }
    if (!SerializeBuffer(parcel, output->oldRootSecret)) {
        return false;
    }
    if (!SerializeBuffer(parcel, output->rootSecret)) {
        return false;
    }
    if (!SerializeBuffer(parcel, output->authToken)) {
        return false;
    }
    return true;
}

bool DataParcelReadUpdateCredentialOutput(DataParcel *parcel, UpdateCredentialOutput *output)
{
    if (parcel == NULL || output == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, output, credentialId, Uint64, uint64_t);
    if (!DataParcelReadCredentialInfoHal(parcel, &output->deletedCredential)) {
        IAM_LOGE("output deletedCredential read failed");
        return false;
    }
    if (!DeserializeBuffer(parcel, &output->oldRootSecret)) {
        return false;
    }
    if (!DeserializeBuffer(parcel, &output->rootSecret)) {
        return false;
    }
    if (!DeserializeBuffer(parcel, &output->authToken)) {
        return false;
    }
    return true;
}

// --- UpdateCredentialOutputEx ---
bool DataParcelWriteUpdateCredentialOutputEx(DataParcel *parcel, const UpdateCredentialOutputEx *output)
{
    if (parcel == NULL || output == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, output, credentialId, Uint64, uint64_t);
    if (!DataParcelWriteCredentialInfoHalEx(parcel, &output->deletedCredential)) {
        IAM_LOGE("output deletedCredentialEx write failed");
        return false;
    }
    if (!SerializeBuffer(parcel, output->oldRootSecret)) {
        return false;
    }
    if (!SerializeBuffer(parcel, output->rootSecret)) {
        return false;
    }
    if (!SerializeBuffer(parcel, output->authToken)) {
        return false;
    }
    return true;
}

bool DataParcelReadUpdateCredentialOutputEx(DataParcel *parcel, UpdateCredentialOutputEx *output)
{
    if (parcel == NULL || output == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, output, credentialId, Uint64, uint64_t);
    if (!DataParcelReadCredentialInfoHalEx(parcel, &output->deletedCredential)) {
        IAM_LOGE("output deletedCredentialEx read failed");
        return false;
    }
    if (!DeserializeBuffer(parcel, &output->oldRootSecret)) {
        return false;
    }
    if (!DeserializeBuffer(parcel, &output->rootSecret)) {
        return false;
    }
    if (!DeserializeBuffer(parcel, &output->authToken)) {
        return false;
    }
    return true;
}

void FreeUpdateCredentialOutputEx(UpdateCredentialOutputEx *output)
{
    if (output == NULL) {
        return;
    }

    DestoryBuffer(output->oldRootSecret);
    DestoryBuffer(output->rootSecret);
    DestoryBuffer(output->authToken);
    output->oldRootSecret = NULL;
    output->rootSecret = NULL;
    output->authToken = NULL;
}

// --- OperateResult ---
bool DataParcelWriteOperateResult(DataParcel *parcel, const OperateResult *result)
{
    if (parcel == NULL || result == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, result, operateType, Int32, int32_t);
    if (!DataParcelWriteCoAuthSchedule(parcel, &result->scheduleInfo)) {
        IAM_LOGE("result scheduleInfo write failed");
        return false;
    }
    SERIALIZE_FIELD(parcel, result, credentialCount, Uint32, uint32_t);
    for (uint32_t i = 0; i < result->credentialCount && i < MAX_CREDENTIAL_NUM_OF_ENROLL; i++) {
        if (!DataParcelWriteCredentialInfoHal(parcel, &result->credentialInfos[i])) {
            IAM_LOGE("result credentialInfos[i] write failed");
            return false;
        }
    }
    return true;
}

bool DataParcelReadOperateResult(DataParcel *parcel, OperateResult *result)
{
    if (parcel == NULL || result == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, result, operateType, Int32, int32_t);
    if (!DataParcelReadCoAuthScheduleGuard(parcel, &result->scheduleInfo)) {
        IAM_LOGE("result scheduleInfo read failed");
        return false;
    }
    DESERIALIZE_FIELD(parcel, result, credentialCount, Uint32, uint32_t);
    for (uint32_t i = 0; i < result->credentialCount && i < MAX_CREDENTIAL_NUM_OF_ENROLL; i++) {
        if (!DataParcelReadCredentialInfoHal(parcel, &result->credentialInfos[i])) {
            IAM_LOGE("result credentialInfos[i] read failed");
            return false;
        }
    }
    return true;
}

// --- OperateResultEx ---
bool DataParcelWriteOperateResultEx(DataParcel *parcel, const OperateResultEx *result)
{
    if (parcel == NULL || result == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, result, operateType, Int32, int32_t);
    if (!DataParcelWriteCoAuthSchedule(parcel, &result->scheduleInfo)) {
        IAM_LOGE("result scheduleInfo write failed");
        return false;
    }
    SERIALIZE_FIELD(parcel, result, credentialCount, Uint32, uint32_t);
    for (uint32_t i = 0; i < result->credentialCount && i < MAX_CREDENTIAL_NUM_OF_ENROLL; i++) {
        if (!DataParcelWriteCredentialInfoHalEx(parcel, &result->credentialInfos[i])) {
            IAM_LOGE("result credentialInfos[i] write failed");
            return false;
        }
    }
    if (!SerializeBuffer(parcel, result->oldRootSecret)) {
        return false;
    }
    if (!SerializeBuffer(parcel, result->newRootSecret)) {
        return false;
    }
    return true;
}

bool DataParcelReadOperateResultEx(DataParcel *parcel, OperateResultEx *result)
{
    if (parcel == NULL || result == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, result, operateType, Int32, int32_t);
    if (!DataParcelReadCoAuthScheduleGuard(parcel, &result->scheduleInfo)) {
        IAM_LOGE("result scheduleInfo read failed");
        return false;
    }
    DESERIALIZE_FIELD(parcel, result, credentialCount, Uint32, uint32_t);
    for (uint32_t i = 0; i < result->credentialCount && i < MAX_CREDENTIAL_NUM_OF_ENROLL; i++) {
        if (!DataParcelReadCredentialInfoHalEx(parcel, &result->credentialInfos[i])) {
            IAM_LOGE("result credentialInfos[i] read failed");
            return false;
        }
    }
    if (!DeserializeBuffer(parcel, &result->oldRootSecret)) {
        return false;
    }
    if (!DeserializeBuffer(parcel, &result->newRootSecret)) {
        return false;
    }
    return true;
}

void FreeOperateResultEx(OperateResultEx *result)
{
    if (result == NULL) {
        return;
    }
    // scheduleInfo is an embedded member, not heap-allocated; never pass it to
    // FreeCoAuthSchedule (which would free() the interior pointer). Release only
    // the heap-owned fields.
    if (result->scheduleInfo.templateIds.data) {
        Free(result->scheduleInfo.templateIds.data);
        result->scheduleInfo.templateIds.data = NULL;
    }
    DestoryBuffer(result->oldRootSecret);
    DestoryBuffer(result->newRootSecret);
    result->oldRootSecret = NULL;
    result->newRootSecret = NULL;
}

// --- UserAuthContext ---
bool DataParcelWriteUserAuthContext(DataParcel *parcel, const UserAuthContext *ctx)
{
    if (parcel == NULL || ctx == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, ctx, contextId, Uint64, uint64_t);
    SERIALIZE_FIELD(parcel, ctx, userId, Int32, int32_t);
    if (!SerializeArray(parcel, ctx->challenge, CHALLENGE_LEN)) {
        return false;
    }
    SERIALIZE_FIELD(parcel, ctx, authType, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, ctx, authTrustLevel, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, ctx, collectorSensorHint, Uint32, uint32_t);
    if (!SerializeArray(parcel, ctx->localUdid, UDID_LEN)) {
        return false;
    }
    if (!SerializeArray(parcel, ctx->collectorUdid, UDID_LEN)) {
        return false;
    }
    SERIALIZE_FIELD(parcel, ctx, authExpiredSysTime, Uint64, uint64_t);
    SERIALIZE_FIELD(parcel, ctx, authIntent, Int32, int32_t);
    SERIALIZE_FIELD(parcel, ctx, isExpiredReturnSuccess, Bool, bool);
    return true;
}

bool DataParcelReadUserAuthContext(DataParcel *parcel, UserAuthContext *ctx)
{
    if (parcel == NULL || ctx == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, ctx, contextId, Uint64, uint64_t);
    DESERIALIZE_FIELD(parcel, ctx, userId, Int32, int32_t);
    if (!DeserializeArray(parcel, ctx->challenge, CHALLENGE_LEN, false)) {
        return false;
    }
    DESERIALIZE_FIELD(parcel, ctx, authType, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, ctx, authTrustLevel, Uint32, uint32_t);
    // Must mirror DataParcelWriteUserAuthContext field-for-field; otherwise the
    // parcel cursor desyncs and the remaining fields are misread.
    DESERIALIZE_FIELD(parcel, ctx, collectorSensorHint, Uint32, uint32_t);
    if (!DeserializeArray(parcel, ctx->localUdid, UDID_LEN, false)) {
        return false;
    }
    if (!DeserializeArray(parcel, ctx->collectorUdid, UDID_LEN, false)) {
        return false;
    }
    DESERIALIZE_FIELD(parcel, ctx, authExpiredSysTime, Uint64, uint64_t);
    DESERIALIZE_FIELD(parcel, ctx, authIntent, Int32, int32_t);
    DESERIALIZE_FIELD(parcel, ctx, isExpiredReturnSuccess, Bool, bool);
    return true;
}

// --- ExecutorMsg ---
bool DataParcelWriteExecutorMsg(DataParcel *parcel, const ExecutorMsg *executor)
{
    if (parcel == NULL || executor == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    SERIALIZE_FIELD(parcel, executor, executorIndex, Uint64, uint64_t);
    if (!SerializeBuffer(parcel, executor->msg)) {
        return false;
    }
    return true;
}

bool DataParcelReadExecutorMsg(DataParcel *parcel, ExecutorMsg *executor)
{
    if (parcel == NULL || executor == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, executor, executorIndex, Uint64, uint64_t);
    if (!DeserializeBuffer(parcel, &executor->msg)) {
        return false;
    }
    return true;
}

// --- AuthParamHal ---
bool DataParcelWriteAuthParamHal(DataParcel *parcel, const AuthParamHal *authParam)
{
    if (parcel == NULL || authParam == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    SERIALIZE_FIELD(parcel, authParam, contextId, Uint64, uint64_t);
    SERIALIZE_FIELD(parcel, authParam, userId, Int32, int32_t);
    if (!SerializeArray(parcel, authParam->challenge, CHALLENGE_LEN)) {
        return false;
    }
    SERIALIZE_FIELD(parcel, authParam, authType, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, authParam, authTrustLevel, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, authParam, executorSensorHint, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, authParam, authIntent, Int32, int32_t);
    SERIALIZE_FIELD(parcel, authParam, isExpiredReturnSuccess, Bool, bool);
    if (!SerializeArray(parcel, authParam->localUdid, UDID_LEN)) {
        return false;
    }
    if (!SerializeArray(parcel, authParam->collectorUdid, UDID_LEN)) {
        return false;
    }
    return true;
}

bool DataParcelReadAuthParamHal(DataParcel *parcel, AuthParamHal *authParam)
{
    if (parcel == NULL || authParam == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }

    DESERIALIZE_FIELD(parcel, authParam, contextId, Uint64, uint64_t);
    DESERIALIZE_FIELD(parcel, authParam, userId, Int32, int32_t);
    if (!DeserializeArray(parcel, authParam->challenge, CHALLENGE_LEN, false)) {
        return false;
    }
    DESERIALIZE_FIELD(parcel, authParam, authType, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, authParam, authTrustLevel, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, authParam, executorSensorHint, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, authParam, authIntent, Int32, int32_t);
    DESERIALIZE_FIELD(parcel, authParam, isExpiredReturnSuccess, Bool, bool);
    if (!DeserializeArray(parcel, authParam->localUdid, UDID_LEN, false)) {
        return false;
    }
    if (!DeserializeArray(parcel, authParam->collectorUdid, UDID_LEN, false)) {
        return false;
    }
    return true;
}

// --- UserInfoResult ---
bool DataParcelWriteUserInfoResult(DataParcel *parcel, const UserInfoResult *userInfo)
{
    if (parcel == NULL || userInfo == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    SERIALIZE_FIELD(parcel, userInfo, userId, Int32, int32_t);
    SERIALIZE_FIELD(parcel, userInfo, secUid, Uint64, uint64_t);
    SERIALIZE_FIELD(parcel, userInfo, pinSubType, Uint32, uint32_t);
    SERIALIZE_FIELD(parcel, userInfo, enrollNum, Uint32, uint32_t);

    for (int32_t i = 0; i < MAX_ENROLL_OUTPUT; i++) {
        if (!DataParcelWriteEnrolledInfoHal(parcel, &userInfo->enrolledInfo[i])) {
            IAM_LOGE("write enrolledInfo failed");
            return false;
        }
    }

    return true;
}

bool DataParcelReadUserInfoResult(DataParcel *parcel, UserInfoResult *userInfo)
{
    if (parcel == NULL || userInfo == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, userInfo, userId, Int32, int32_t);
    DESERIALIZE_FIELD(parcel, userInfo, secUid, Uint64, uint64_t);
    DESERIALIZE_FIELD(parcel, userInfo, pinSubType, Uint32, uint32_t);
    DESERIALIZE_FIELD(parcel, userInfo, enrollNum, Uint32, uint32_t);
    if (userInfo->enrollNum > MAX_ENROLL_OUTPUT) {
        IAM_LOGE("enrollNum %{public}u exceeds max %{public}d", userInfo->enrollNum, MAX_ENROLL_OUTPUT);
        return false;
    }

    for (int32_t i = 0; i < MAX_ENROLL_OUTPUT; i++) {
        if (!DataParcelReadEnrolledInfoHal(parcel, &userInfo->enrolledInfo[i])) {
            IAM_LOGE("read enrolledInfo failed");
            return false;
        }
    }

    return true;
}

// --- Uint8Array ---
bool DataParcelWriteUint8Array(DataParcel *parcel, const Uint8Array *array)
{
    IAM_LOGI("Uint8Array write start");
    if (parcel == NULL || array == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }
    SERIALIZE_FIELD(parcel, array, len, Uint32, uint32_t);
    if (array->len > 0 && array->data != NULL) {
        if (!SerializeArray(parcel, (uint8_t *)array->data, array->len)) {
            return false;
        }
    }
    return true;
}

bool DataParcelReadUint8Array(DataParcel *parcel, Uint8Array *array)
{
    IAM_LOGI("Uint8Array read start");
    if (parcel == NULL || array == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }
    DESERIALIZE_FIELD(parcel, array, len, Uint32, uint32_t);
    if (array->len == 0) {
        array->data = NULL;
        return true;
    }
    if (array->len > parcel->bufferLeft) {
        IAM_LOGE("array len %{public}u too large", array->len);
        return false;
    }
    array->data = (uint8_t *)Malloc(array->len);
    if (!array->data) {
        IAM_LOGE("alloc failed");
        return false;
    }
    if (!DeserializeArray(parcel, (uint8_t *)array->data, array->len, true)) {
        // DeserializeArray frees array->data on failure; clear the dangling pointer.
        array->data = NULL;
        return false;
    }
    return true;
}

// --- LinkedList<CredentialInfoHalEx> ---
static int32_t ReadCredInfoNode(DataParcel *parcel, LinkedList *creds)
{
    CredentialInfoHalEx *InfoHal = static_cast<CredentialInfoHalEx *>(Malloc(sizeof(CredentialInfoHalEx)));
    if (InfoHal == nullptr) {
        IAM_LOGE("Malloc InfoHal failed");
        return RESULT_NO_MEMORY;
    }
    if (!DataParcelReadCredentialInfoHalEx(parcel, InfoHal)) {
        IAM_LOGE("DataParcelReadRawCredentialInfoHal failed");
        Free(InfoHal);
        return RESULT_ERR_READ_FAILED;
    }
    ResultCode insertRet = creds->insert(creds, InfoHal);
    if (insertRet != RESULT_SUCCESS) {
        Free(InfoHal);
        LOG_ERROR("insert failed");
        return insertRet;
    }
    return RESULT_SUCCESS;
}

int32_t DataParcelReadCredInfoList(DataParcel *parcel, LinkedList **creds)
{
    if (!creds || !parcel) {
        IAM_LOGE("creds or parcel is null");
        return RESULT_ERR_CREATE_LINKLIST;
    }
    *creds = CreateLinkedList(DestroyCredentialNode);
    if (*creds == NULL) {
        IAM_LOGE("creds create failed");
        return RESULT_ERR_CREATE_LINKLIST;
    }
    // get credsSize
    uint32_t credsSize = 0;
    if (!DataParcelReadUint32(parcel, &credsSize)) {
        IAM_LOGE("Read credsSize failed");
        DestroyLinkedList(*creds);
        *creds = NULL;
        return RESULT_ERR_READ_FAILED;
    }
    if (credsSize == 0) {
        IAM_LOGI("no credential");
        return RESULT_SUCCESS;
    }
    // credsSize originates from the TA; bound it before the allocation loop.
    if (credsSize > MAX_CREDENTIAL) {
        IAM_LOGE("credsSize %{public}u exceeds max %{public}d", credsSize, MAX_CREDENTIAL);
        DestroyLinkedList(*creds);
        *creds = NULL;
        return RESULT_BAD_PARAM;
    }
    IAM_LOGI("has credential");
    for (uint32_t i = 0; i < credsSize; ++i) {
        int32_t ret = ReadCredInfoNode(parcel, *creds);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("insert cred list failed");
            DestroyLinkedList(*creds);
            *creds = NULL;
            return ret;
        }
    }
    return RESULT_SUCCESS;
}

int32_t DataParcelWriteCredInfoList(DataParcel *parcel, LinkedList *creds)
{
    if (parcel == NULL || creds == NULL) {
        LOG_ERROR("parcel or creds is null");
        return RESULT_BAD_PARAM;
    }
    uint32_t credsSize = creds->getSize(creds);
    if (!DataParcelWriteUint32(parcel, credsSize)) {
        LOG_ERROR("Write credsSize failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    LinkedListNode *temp = creds->head;
    while (temp != NULL) {
        if (temp->data == NULL) {
            LOG_ERROR("cred node data is null");
            return RESULT_ERR_WRITE_FAILED;
        }
        if (!DataParcelWriteCredentialInfoHalEx(parcel,
            static_cast<const CredentialInfoHalEx *>(temp->data))) {
            LOG_ERROR("Write credentialInfo failed");
            return RESULT_ERR_WRITE_FAILED;
        }
        temp = temp->next;
    }
    return RESULT_SUCCESS;
}

// DataParcelReadCoAuthScheduleEx
bool DataParcelWriteCoAuthScheduleEx(DataParcel *parcel, const CoAuthScheduleEx *schedule)
{
    if (parcel == NULL || schedule == NULL) {
        IAM_LOGE("parcel NULL");
        return false;
    }

    if (!DataParcelWriteCoAuthSchedule(parcel, &schedule->scheduleInfo)) {
        IAM_LOGE("schedule scheduleInfo write failed");
        return false;
    }
    if (schedule->scheduleInfo.executorSize > MAX_EXECUTOR_SIZE) {
        IAM_LOGE("executorSize %{public}u exceeds max %{public}d", schedule->scheduleInfo.executorSize,
            MAX_EXECUTOR_SIZE);
        return false;
    }
    for (uint32_t i = 0; i < schedule->scheduleInfo.executorSize; i++) {
        if (!DataParcelWriteUint8Array(parcel, &schedule->executorMessages[i])) {
            IAM_LOGE("schedule executorMessages write failed");
            return false;
        }
    }
    return true;
}
bool DataParcelReadCoAuthScheduleEx(DataParcel *parcel, CoAuthScheduleEx *schedule)
{
    if (parcel == NULL || schedule == NULL) {
        IAM_LOGE("NULL param");
        return false;
    }

    if (!DataParcelReadCoAuthScheduleGuard(parcel, &schedule->scheduleInfo)) {
        IAM_LOGE("schedule CoAuthSchedule read failed");
        return false;
    }

    if (schedule->scheduleInfo.executorSize > MAX_EXECUTOR_SIZE) {
        IAM_LOGE("executorSize %{public}u exceeds max %{public}d", schedule->scheduleInfo.executorSize,
            MAX_EXECUTOR_SIZE);
        return false;
    }
    for (uint32_t i = 0; i < schedule->scheduleInfo.executorSize; i++) {
        if (!DataParcelReadUint8Array(parcel, &schedule->executorMessages[i])) {
            IAM_LOGE("schedule executorMessages read failed");
            return false;
        }
    }
    return true;
}
} // namespace UserAuth
} // namespace HDI
} // namespace OHOS

