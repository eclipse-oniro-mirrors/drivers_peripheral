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

#include "data_parcel.h"

#include <string.h>
#include "adaptor_log.h"
#include "securec.h"

#define DATA_PARCEL_INITIALIZED 0x01 /* indicates whether io is initialized */
#define DATA_PARCEL_OVERFLOW    0x02 /* indicates whether io is running out of space */

#define ALIGN_SZ 4
#define DATA_PARCEL_ALIGN(sz) (((sz) + ALIGN_SZ - 1) & (~(ALIGN_SZ - 1)))

#define DATA_PARCEL_RETURN_IF_FAIL(value)                                       \
    do {                                                                        \
        if (!(value)) {                                                         \
            LOG_ERROR("DATA_PARCEL CHECK failed");                       \
            if (parcel != NULL) {                                               \
                parcel->flag |= DATA_PARCEL_OVERFLOW;                           \
            }                                                                   \
            return NULL;                                                        \
        }                                                                       \
    } while (0)

void DataParcelInit(DataParcel *parcel, void *buffer, size_t bufferSize)
{
    if (parcel == NULL || buffer == NULL || bufferSize == 0 || bufferSize > DATA_PARCEL_MAX_BUF_SIZE) {
        LOG_ERROR("DataParcelInit failed, invalid param");
        return;
    }

    parcel->bufferBase = (uint8_t *)buffer;
    parcel->bufferCur = parcel->bufferBase;
    parcel->bufferLeft = bufferSize;
    parcel->flag = DATA_PARCEL_INITIALIZED;
}

static bool DataParcelIoAvailable(DataParcel *parcel)
{
    bool ret = false;
    if (parcel != NULL) {
        ret = (parcel->flag & DATA_PARCEL_INITIALIZED) && !(parcel->flag & DATA_PARCEL_OVERFLOW);
    }
    return ret;
}

static void *Push(DataParcel *parcel, uint32_t size)
{
    DATA_PARCEL_RETURN_IF_FAIL(parcel != NULL);
    DATA_PARCEL_RETURN_IF_FAIL(DataParcelIoAvailable(parcel));
    // DATA_PARCEL_ALIGN may overflow when size is close to UINT32_MAX; detect it.
    uint32_t alignedSize = DATA_PARCEL_ALIGN(size);
    if (alignedSize < size || alignedSize > parcel->bufferLeft) {
        parcel->flag |= DATA_PARCEL_OVERFLOW;
        LOG_ERROR("PushData DATA_PARCEL_OVERFLOW.");
        return NULL;
    }
    void *ptr = parcel->bufferCur;
    parcel->bufferCur += alignedSize;
    parcel->bufferLeft -= alignedSize;
    return ptr;
}

static void *Pop(DataParcel *parcel, uint32_t size)
{
    DATA_PARCEL_RETURN_IF_FAIL(parcel != NULL);
    DATA_PARCEL_RETURN_IF_FAIL(DataParcelIoAvailable(parcel));
    // DATA_PARCEL_ALIGN may overflow when size is close to UINT32_MAX; detect it.
    uint32_t alignedSize = DATA_PARCEL_ALIGN(size);
    if (alignedSize < size || alignedSize > parcel->bufferLeft) {
        parcel->bufferLeft = 0;
        parcel->flag |= DATA_PARCEL_OVERFLOW;
        LOG_ERROR("PopData DATA_PARCEL_OVERFLOW.");
        return NULL;
    }
    void *ptr = parcel->bufferCur;
    parcel->bufferCur += alignedSize;
    parcel->bufferLeft -= alignedSize;
    return ptr;
}

bool DataParcelWriteInt32(DataParcel *parcel, int32_t value)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteInt32 failed, invalid param");
        return false;
    }
    int32_t *ptr = (int32_t *)Push(parcel, sizeof(value));
    if (ptr != NULL) {
        *ptr = value;
        return true;
    }
    return false;
}

bool DataParcelWriteInt64(DataParcel *parcel, int64_t value)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteInt64 failed, invalid param");
        return false;
    }
    int64_t *ptr = (int64_t *)Push(parcel, sizeof(value));
    if (ptr != NULL) {
        *ptr = value;
        return true;
    }
    return false;
}

bool DataParcelWriteUint8(DataParcel *parcel, uint8_t value)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteUint8 failed, invalid param");
        return false;
    }
    return DataParcelWriteUint32(parcel, (uint32_t)value);
}

bool DataParcelWriteUint16(DataParcel *parcel, uint16_t value)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteUint16 failed, invalid param");
        return false;
    }
    return DataParcelWriteUint32(parcel, (uint32_t)value);
}

bool DataParcelWriteUint32(DataParcel *parcel, uint32_t value)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteUint32 failed, invalid param");
        return false;
    }
    uint32_t *ptr = (uint32_t *)Push(parcel, sizeof(value));
    if (ptr != NULL) {
        *ptr = value;
        return true;
    }
    return false;
}

bool DataParcelWriteUint64(DataParcel *parcel, uint64_t value)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteUint64 failed, invalid param");
        return false;
    }
    uint64_t *ptr = (uint64_t *)Push(parcel, sizeof(value));
    if (ptr != NULL) {
        *ptr = value;
        return true;
    }
    return false;
}

bool DataParcelWriteFloat(DataParcel *parcel, float value)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteFloat failed, invalid param");
        return false;
    }
    float *ptr = (float *)Push(parcel, sizeof(value));
    if (ptr != NULL) {
        *ptr = value;
        return true;
    }
    return false;
}

bool DataParcelWriteDouble(DataParcel *parcel, double value)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteDouble failed, invalid param");
        return false;
    }
    double *ptr = (double *)Push(parcel, sizeof(value));
    if (ptr != NULL) {
        *ptr = value;
        return true;
    }
    return false;
}

bool DataParcelWriteString(DataParcel *parcel, const char *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelWriteString failed, invalid param");
        return false;
    }
    const unsigned char *str = (const unsigned char *)value;
    // Scan within the trusted buffer capacity; do not walk past DATA_PARCEL_MAX_BUF_SIZE.
    size_t len = strnlen(value, DATA_PARCEL_MAX_BUF_SIZE);
    if (len >= DATA_PARCEL_MAX_BUF_SIZE || len > UINT32_MAX) {
        LOG_ERROR("DataParcelWriteString failed, string too long");
        return false;
    }
    if (!DataParcelWriteUint32(parcel, (uint32_t)len)) {
        LOG_ERROR("DataParcelWriteString failed, write length failed");
        return false;
    }

    uint8_t *ptr = (uint8_t *)Push(parcel, len + 1);
    if (ptr != NULL) {
        if (memset_s(ptr, DATA_PARCEL_ALIGN(len + 1), 0, DATA_PARCEL_ALIGN(len + 1)) != EOK) {
            LOG_ERROR("DataParcelWriteString failed, memset failed");
            parcel->flag |= DATA_PARCEL_OVERFLOW;
            return false;
        }
        if (memcpy_s(ptr, DATA_PARCEL_ALIGN(len + 1), str, len + 1) != EOK) {
            parcel->flag |= DATA_PARCEL_OVERFLOW;
            return false;
        }
        return true;
    }
    return false;
}

bool DataParcelWriteBool(DataParcel *parcel, bool value)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteBool failed, invalid param");
        return false;
    }

    return DataParcelWriteInt32(parcel, (int32_t)value);
}

bool DataParcelWriteInt8(DataParcel *parcel, int8_t value)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteInt8 failed, invalid param");
        return false;
    }

    return DataParcelWriteInt32(parcel, (int32_t)value);
}

bool DataParcelWriteInt16(DataParcel *parcel, int16_t value)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteInt16 failed, invalid param");
        return false;
    }

    return DataParcelWriteInt32(parcel, (int32_t)value);
}

static bool DataParcelWriteBuffer(DataParcel *parcel, const void *data, size_t size)
{
    if (parcel == NULL || (data == NULL && size != 0)) {
        LOG_ERROR("DataParcelWriteBuffer failed, invalid param");
        return false;
    }
    if (size > UINT32_MAX) {
        LOG_ERROR("DataParcelWriteBuffer failed, size too large");
        return false;
    }
    if (size > parcel->bufferLeft) {
        LOG_ERROR("DataParcelWriteBuffer failed, buffer too small");
        return false;
    }
    if (size == 0) {
        return true;
    }

    size_t desireCapacity = DATA_PARCEL_ALIGN(size);
    uint8_t *ptr = (uint8_t *)Push(parcel, desireCapacity);
    if (ptr != NULL) {
        if (memcpy_s(ptr, desireCapacity, data, size) != EOK) {
            parcel->flag |= DATA_PARCEL_OVERFLOW;
            return false;
        }
        if (memset_s(ptr + size, desireCapacity - size, 0, desireCapacity - size) != EOK) {
            parcel->flag |= DATA_PARCEL_OVERFLOW;
            return false;
        }
        return true;
    }
    return false;
}

bool DataParcelWriteRawData(DataParcel *parcel, const void *data, size_t size)
{
    if (parcel == NULL || data == NULL || size == 0) {
        LOG_ERROR("DataParcelWriteRawData failed, invalid param");
        return false;
    }
    if (size > UINT32_MAX) {
        LOG_ERROR("DataParcelWriteRawData failed, size too large");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteRawData failed, write length failed");
        return false;
    }

    return DataParcelWriteBuffer(parcel, data, size);
}

bool DataParcelWriteInt8Vector(DataParcel *parcel, const int8_t *val, size_t size)
{
    if (parcel == NULL || val == NULL || size <= 0) {
        LOG_ERROR("DataParcelWriteInt8Vector failed, invalid param");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteInt8Vector failed, write length failed");
        return false;
    }

    if (size > UINT32_MAX / sizeof(int8_t)) {
        LOG_ERROR("DataParcelWriteInt8Vector failed, size too large");
        return false;
    }
    return DataParcelWriteBuffer(parcel, val, size * sizeof(int8_t));
}

bool DataParcelWriteInt16Vector(DataParcel *parcel, const int16_t *val, size_t size)
{
    if (parcel == NULL || val == NULL || size <= 0) {
        LOG_ERROR("DataParcelWriteInt16Vector failed, invalid param");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteInt16Vector failed, write length failed");
        return false;
    }

    if (size > UINT32_MAX / sizeof(int16_t)) {
        LOG_ERROR("DataParcelWriteInt16Vector failed, size too large");
        return false;
    }
    return DataParcelWriteBuffer(parcel, val, size * sizeof(int16_t));
}

bool DataParcelWriteInt32Vector(DataParcel *parcel, const int32_t *val, size_t size)
{
    if (parcel == NULL || val == NULL || size <= 0) {
        LOG_ERROR("DataParcelWriteInt32Vector failed, invalid param");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteInt32Vector failed, write length failed");
        return false;
    }

    if (size > UINT32_MAX / sizeof(int32_t)) {
        LOG_ERROR("DataParcelWriteInt32Vector failed, size too large");
        return false;
    }
    return DataParcelWriteBuffer(parcel, val, size * sizeof(int32_t));
}

bool DataParcelWriteInt64Vector(DataParcel *parcel, const int64_t *val, size_t size)
{
    if (parcel == NULL || val == NULL || size <= 0) {
        LOG_ERROR("WriteInt64Vector failed, invalid param");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("WriteInt64Vector failed, write length failed");
        return false;
    }

    if (size > UINT32_MAX / sizeof(int64_t)) {
        LOG_ERROR("DataParcelWriteInt64Vector failed, size too large");
        return false;
    }
    return DataParcelWriteBuffer(parcel, val, size * sizeof(int64_t));
}

bool DataParcelWriteUint8Vector(DataParcel *parcel, const uint8_t *val, size_t size)
{
    if (parcel == NULL || val == NULL || size <= 0) {
        LOG_ERROR("DataParcelWriteUInt8Vector failed, invalid param");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteUInt8Vector failed, write length failed");
        return false;
    }

    if (size > UINT32_MAX / sizeof(uint8_t)) {
        LOG_ERROR("DataParcelWriteUint8Vector failed, size too large");
        return false;
    }
    return DataParcelWriteBuffer(parcel, val, size * sizeof(uint8_t));
}

bool DataParcelWriteUint16Vector(DataParcel *parcel, const uint16_t *val, size_t size)
{
    if (parcel == NULL || val == NULL || size <= 0) {
        LOG_ERROR("DataParcelWriteUInt16Vector failed, invalid param");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteUInt16Vector failed, write length failed");
        return false;
    }

    if (size > UINT32_MAX / sizeof(uint16_t)) {
        LOG_ERROR("DataParcelWriteUint16Vector failed, size too large");
        return false;
    }
    return DataParcelWriteBuffer(parcel, val, size * sizeof(uint16_t));
}

bool DataParcelWriteUint32Vector(DataParcel *parcel, const uint32_t *val, size_t size)
{
    if (parcel == NULL || val == NULL || size <= 0) {
        LOG_ERROR("DataParcelWriteUInt32Vector failed, invalid param");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteUInt32Vector failed, write length failed");
        return false;
    }

    if (size > UINT32_MAX / sizeof(uint32_t)) {
        LOG_ERROR("DataParcelWriteUint32Vector failed, size too large");
        return false;
    }
    return DataParcelWriteBuffer(parcel, val, size * sizeof(uint32_t));
}

bool DataParcelWriteUint64Vector(DataParcel *parcel, const uint64_t *val, size_t size)
{
    if (parcel == NULL || val == NULL || size <= 0) {
        LOG_ERROR("DataParcelWriteUInt64Vector failed, invalid param");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteUInt64Vector failed, write length failed");
        return false;
    }

    if (size > UINT32_MAX / sizeof(uint64_t)) {
        LOG_ERROR("DataParcelWriteUint64Vector failed, size too large");
        return false;
    }
    return DataParcelWriteBuffer(parcel, val, size * sizeof(uint64_t));
}

bool DataParcelWriteFloatVector(DataParcel *parcel, const float *val, size_t size)
{
    if (parcel == NULL || val == NULL || size <= 0) {
        LOG_ERROR("DataParcelWriteFloatVector failed, invalid param");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteFloatVector failed, write length failed");
        return false;
    }

    if (size > UINT32_MAX / sizeof(float)) {
        LOG_ERROR("DataParcelWriteFloatVector failed, size too large");
        return false;
    }
    return DataParcelWriteBuffer(parcel, val, size * sizeof(float));
}

bool DataParcelWriteDoubleVector(DataParcel *parcel, const double *val, size_t size)
{
    if (parcel == NULL || val == NULL || size <= 0) {
        LOG_ERROR("DataParcelWriteDoubleVector failed, invalid param");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteDoubleVector failed, write length failed");
        return false;
    }

    if (size > UINT32_MAX / sizeof(double)) {
        LOG_ERROR("DataParcelWriteDoubleVector failed, size too large");
        return false;
    }
    return DataParcelWriteBuffer(parcel, val, size * sizeof(double));
}

bool DataParcelReadBoolCompat(DataParcel *parcel, bool *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelReadBool failed, invalid param");
        return false;
    }

    bool *ptr = (bool *)Pop(parcel, sizeof(*ptr));
    if (ptr != NULL) {
        *value = *ptr;
        return true;
    }
    return false;
}

bool DataParcelReadBool(DataParcel *parcel, bool *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelReadBool failed, invalid param");
        return false;
    }

    // WriteBool serializes as int32; read back the same 4-byte slot for symmetry.
    int32_t raw = 0;
    if (!DataParcelReadInt32(parcel, &raw)) {
        return false;
    }
    *value = (raw != 0);
    return true;
}

bool DataParcelReadInt8(DataParcel *parcel, int8_t *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelReadInt8 failed, invalid param");
        return false;
    }

    // WriteInt8 serializes as int32; read back the same 4-byte slot for symmetry.
    int32_t raw = 0;
    if (!DataParcelReadInt32(parcel, &raw)) {
        return false;
    }
    *value = (int8_t)raw;
    return true;
}

bool DataParcelReadInt16(DataParcel *parcel, int16_t *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelReadInt16 failed, invalid param");
        return false;
    }

    // WriteInt16 serializes as int32; read back the same 4-byte slot for symmetry.
    int32_t raw = 0;
    if (!DataParcelReadInt32(parcel, &raw)) {
        return false;
    }
    *value = (int16_t)raw;
    return true;
}

bool DataParcelReadInt32(DataParcel *parcel, int32_t *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelReadInt32 failed, invalid param");
        return false;
    }

    int32_t *ptr = (int32_t *)Pop(parcel, sizeof(*ptr));
    if (ptr != NULL) {
        *value = *ptr;
        return true;
    }
    return false;
}

bool DataParcelReadInt64(DataParcel *parcel, int64_t *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelReadInt64 failed, invalid param");
        return false;
    }

    int64_t *ptr = (int64_t *)Pop(parcel, sizeof(*ptr));
    if (ptr != NULL) {
        *value = *ptr;
        return true;
    }
    return false;
}

bool DataParcelReadUint8(DataParcel *parcel, uint8_t *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelReadUint8 failed, invalid param");
        return false;
    }

    // WriteUint8 serializes as uint32; read back the same 4-byte slot for symmetry.
    uint32_t raw = 0;
    if (!DataParcelReadUint32(parcel, &raw)) {
        return false;
    }
    *value = (uint8_t)raw;
    return true;
}

bool DataParcelReadUint16(DataParcel *parcel, uint16_t *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelReadUint16 failed, invalid param");
        return false;
    }

    // WriteUint16 serializes as uint32; read back the same 4-byte slot for symmetry.
    uint32_t raw = 0;
    if (!DataParcelReadUint32(parcel, &raw)) {
        return false;
    }
    *value = (uint16_t)raw;
    return true;
}

bool DataParcelReadUint32(DataParcel *parcel, uint32_t *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelReadUint32 failed, invalid param");
        return false;
    }

    uint32_t *ptr = (uint32_t *)Pop(parcel, sizeof(*ptr));
    if (ptr != NULL) {
        *value = *ptr;
        return true;
    }
    return false;
}

bool DataParcelReadUint64(DataParcel *parcel, uint64_t *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelReadUint64 failed, invalid param");
        return false;
    }

    uint64_t *ptr = (uint64_t *)Pop(parcel, sizeof(*ptr));
    if (ptr != NULL) {
        *value = *ptr;
        return true;
    }
    return false;
}

bool DataParcelReadFloat(DataParcel *parcel, float *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelReadFloat failed, invalid param");
        return false;
    }

    float *ptr = (float *)Pop(parcel, sizeof(*ptr));
    if (ptr != NULL) {
        *value = *ptr;
        return true;
    }
    return false;
}

bool DataParcelReadDouble(DataParcel *parcel, double *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelReadDouble failed, invalid param");
        return false;
    }

    double *ptr = (double *)Pop(parcel, sizeof(*ptr));
    if (ptr != NULL) {
        *value = *ptr;
        return true;
    }
    return false;
}

const char *DataParcelReadString(DataParcel *parcel, size_t *len)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelReadString failed, invalid param");
        return NULL;
    }

    uint32_t strLen = 0;
    if (!DataParcelReadUint32(parcel, &strLen)) {
        LOG_ERROR("DataParcelReadString failed, read length failed");
        return NULL;
    }
    // strLen+1 includes the trailing NUL; Pop aligns internally, so compare the
    // aligned total (not raw strLen) against the remaining capacity. strLen ==
    // UINT32_MAX would overflow strLen+1, so reject it up front.
    if (strLen == UINT32_MAX || DATA_PARCEL_ALIGN(strLen + 1) > parcel->bufferLeft) {
        LOG_ERROR("DataParcelReadString failed, string too long");
        parcel->flag |= DATA_PARCEL_OVERFLOW;
        return NULL;
    }
    if (len != NULL) {
        *len = strLen;
    }
    return (const char *)Pop(parcel, strLen + 1);
}

const void *DataParcelReadBuffer(DataParcel *parcel, size_t size)
{
    if (parcel == NULL || size == 0) {
        LOG_ERROR("DataParcelReadBuffer failed, invalid param");
        return NULL;
    }
    if (size > UINT32_MAX) {
        LOG_ERROR("DataParcelReadBuffer failed, size too large");
        return NULL;
    }

    return Pop(parcel, (uint32_t)size);
}

const void *DataParcelReadRawData(DataParcel *parcel, size_t size)
{
    if (parcel == NULL || size == 0) {
        LOG_ERROR("ReadRawData failed, invalid param");
        return NULL;
    }
    if (size > UINT32_MAX) {
        LOG_ERROR("ReadRawData failed, size too large");
        return NULL;
    }

    uint32_t len;
    bool ret = DataParcelReadUint32(parcel, &len);
    if (!ret || len != (uint32_t)size) {
        LOG_ERROR("ReadRawData failed, read length failed");
        return NULL;
    }

    return DataParcelReadBuffer(parcel, (uint32_t)size);
}

const int8_t *DataParcelReadInt8Vector(DataParcel *parcel, size_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadInt8Vector failed, invalid param");
        return NULL;
    }

    uint32_t count = 0;
    if (!DataParcelReadUint32(parcel, &count)) {
        LOG_ERROR("DataParcelReadInt8Vector failed, read length failed");
        return NULL;
    }
    *size = count;

    if (*size > (SIZE_MAX / sizeof(int8_t))) {
        LOG_ERROR("DataParcelReadVector size too large");
        return NULL;
    }
    return (const int8_t *)DataParcelReadBuffer(parcel, *size * sizeof(int8_t));
}

const int16_t *DataParcelReadInt16Vector(DataParcel *parcel, size_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadInt16Vector failed, invalid param");
        return NULL;
    }

    uint32_t count = 0;
    if (!DataParcelReadUint32(parcel, &count)) {
        LOG_ERROR("DataParcelReadInt16Vector failed, read length failed");
        return NULL;
    }
    *size = count;

    if (*size > (SIZE_MAX / sizeof(int16_t))) {
        LOG_ERROR("DataParcelReadVector size too large");
        return NULL;
    }
    return (const int16_t *)DataParcelReadBuffer(parcel, *size * sizeof(int16_t));
}

const int32_t *DataParcelReadInt32Vector(DataParcel *parcel, size_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadInt32Vector failed, invalid param");
        return NULL;
    }

    uint32_t count = 0;
    if (!DataParcelReadUint32(parcel, &count)) {
        LOG_ERROR("DataParcelReadInt32Vector failed, read length failed");
        return NULL;
    }
    *size = count;

    if (*size > (SIZE_MAX / sizeof(int32_t))) {
        LOG_ERROR("DataParcelReadVector size too large");
        return NULL;
    }
    return (const int32_t *)DataParcelReadBuffer(parcel, *size * sizeof(int32_t));
}

const int64_t *DataParcelReadInt64Vector(DataParcel *parcel, size_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadInt64Vector failed, invalid param");
        return NULL;
    }

    uint32_t count = 0;
    if (!DataParcelReadUint32(parcel, &count)) {
        LOG_ERROR("DataParcelReadInt64Vector failed, read length failed");
        return NULL;
    }
    *size = count;

    if (*size > (SIZE_MAX / sizeof(int64_t))) {
        LOG_ERROR("DataParcelReadVector size too large");
        return NULL;
    }
    return (const int64_t *)DataParcelReadBuffer(parcel, *size * sizeof(int64_t));
}

const uint8_t *DataParcelReadUint8Vector(DataParcel *parcel, size_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadUInt8Vector failed, invalid param");
        return NULL;
    }

    uint32_t count = 0;
    if (!DataParcelReadUint32(parcel, &count)) {
        LOG_ERROR("DataParcelReadUInt8Vector failed, read length failed");
        return NULL;
    }
    *size = count;

    if (*size > (SIZE_MAX / sizeof(uint8_t))) {
        LOG_ERROR("DataParcelReadVector size too large");
        return NULL;
    }
    return (const uint8_t *)DataParcelReadBuffer(parcel, *size * sizeof(uint8_t));
}

const uint16_t *DataParcelReadUint16Vector(DataParcel *parcel, size_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadUInt16Vector failed, invalid param");
        return NULL;
    }

    uint32_t count = 0;
    if (!DataParcelReadUint32(parcel, &count)) {
        LOG_ERROR("DataParcelReadUInt16Vector failed, read length failed");
        return NULL;
    }
    *size = count;

    if (*size > (SIZE_MAX / sizeof(uint16_t))) {
        LOG_ERROR("DataParcelReadVector size too large");
        return NULL;
    }
    return (const uint16_t *)DataParcelReadBuffer(parcel, *size * sizeof(uint16_t));
}

const uint32_t *DataParcelReadUint32Vector(DataParcel *parcel, size_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadUInt32Vector failed, invalid param");
        return NULL;
    }

    uint32_t count = 0;
    if (!DataParcelReadUint32(parcel, &count)) {
        LOG_ERROR("DataParcelReadUInt32Vector failed, read length failed");
        return NULL;
    }
    *size = count;

    if (*size > (SIZE_MAX / sizeof(uint32_t))) {
        LOG_ERROR("DataParcelReadVector size too large");
        return NULL;
    }
    return (const uint32_t *)DataParcelReadBuffer(parcel, *size * sizeof(uint32_t));
}

const uint64_t *DataParcelReadUint64Vector(DataParcel *parcel, size_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadUInt64Vector failed, invalid param");
        return NULL;
    }

    uint32_t count = 0;
    if (!DataParcelReadUint32(parcel, &count)) {
        LOG_ERROR("DataParcelReadUInt64Vector failed, read length failed");
        return NULL;
    }
    *size = count;

    if (*size > (SIZE_MAX / sizeof(uint64_t))) {
        LOG_ERROR("DataParcelReadVector size too large");
        return NULL;
    }
    return (const uint64_t *)DataParcelReadBuffer(parcel, *size * sizeof(uint64_t));
}

const float *DataParcelReadFloatVector(DataParcel *parcel, size_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadFloatVector failed, invalid param");
        return NULL;
    }

    uint32_t count = 0;
    if (!DataParcelReadUint32(parcel, &count)) {
        LOG_ERROR("DataParcelReadFloatVector failed, read length failed");
        return NULL;
    }
    *size = count;

    if (*size > (SIZE_MAX / sizeof(float))) {
        LOG_ERROR("DataParcelReadVector size too large");
        return NULL;
    }
    return (const float *)DataParcelReadBuffer(parcel, *size * sizeof(float));
}

const double *DataParcelReadDoubleVector(DataParcel *parcel, size_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadDoubleVector failed, invalid param");
        return NULL;
    }

    uint32_t count = 0;
    if (!DataParcelReadUint32(parcel, &count)) {
        LOG_ERROR("DataParcelReadDoubleVector failed, read length failed");
        return NULL;
    }
    *size = count;

    if (*size > (SIZE_MAX / sizeof(double))) {
        LOG_ERROR("DataParcelReadVector size too large");
        return NULL;
    }
    return (const double *)DataParcelReadBuffer(parcel, *size * sizeof(double));
}
