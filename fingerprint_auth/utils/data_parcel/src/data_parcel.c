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

#include <stdint.h>
#include <string.h>

#include "securec.h"
#include "fingerprint_log.h"

enum {
    DATA_PARCEL_FLAG_INITIALIZED = 0x01,
    DATA_PARCEL_FLAG_OVERFLOW = 0x02,
};

enum {
    DATA_PARCEL_ALIGN_SIZE = 4,
};

static uint32_t DataParcelAlign(uint32_t size)
{
    return (size + DATA_PARCEL_ALIGN_SIZE - 1) & (~(DATA_PARCEL_ALIGN_SIZE - 1));
}

static void DataParcelMarkOverflow(DataParcel *parcel)
{
    if (parcel != NULL) {
        parcel->flag |= DATA_PARCEL_FLAG_OVERFLOW;
    }
}

static bool DataParcelCheckVectorSize(DataParcel *parcel, uint32_t size, uint32_t elemSize)
{
    if (size != 0 && elemSize != 0 && size > UINT32_MAX / elemSize) {
        LOG_ERROR("DataParcel vector size overflow, size = %" LOG_PUBLIC "u, elemSize = %" LOG_PUBLIC "u",
            size, elemSize);
        DataParcelMarkOverflow(parcel);
        return false;
    }
    return true;
}

void DataParcelInit(DataParcel *parcel, void *buffer, uint32_t bufferSize)
{
    if (parcel == NULL || buffer == NULL || bufferSize == 0 || bufferSize > DATA_PARCEL_MAX_BUF_SIZE) {
        LOG_ERROR("DataParcelInit failed, invalid param");
        return;
    }

    parcel->bufferBase = (uint8_t *)buffer;
    parcel->bufferCur = parcel->bufferBase;
    parcel->bufferLeft = bufferSize;
    parcel->flag = DATA_PARCEL_FLAG_INITIALIZED;
}

uint32_t DataParcelGetSize(const DataParcel *parcel)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelGetSize failed, invalid param");
        return 0;
    }

    if (parcel->bufferCur < parcel->bufferBase) {
        LOG_ERROR("DataParcelGetSize failed, bufferCur < bufferBase");
        return 0;
    }
    return parcel->bufferCur - parcel->bufferBase;
}

static bool DataParcelIoAvailable(DataParcel *parcel)
{
    if (parcel == NULL) {
        return false;
    }
    return (parcel->flag & DATA_PARCEL_FLAG_INITIALIZED) && !(parcel->flag & DATA_PARCEL_FLAG_OVERFLOW);
}

static void *Push(DataParcel *parcel, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("Push failed, invalid param");
        return NULL;
    }
    if (!DataParcelIoAvailable(parcel)) {
        LOG_ERROR("Push failed, io not available");
        DataParcelMarkOverflow(parcel);
        return NULL;
    }

    size = DataParcelAlign(size);
    if (size > parcel->bufferLeft) {
        DataParcelMarkOverflow(parcel);
        LOG_ERROR("Push failed, buffer overflow");
        return NULL;
    }

    void *ptr = parcel->bufferCur;
    parcel->bufferCur += size;
    parcel->bufferLeft -= size;
    return ptr;
}

static void *Pop(DataParcel *parcel, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("Pop failed, invalid param");
        return NULL;
    }
    if (!DataParcelIoAvailable(parcel)) {
        LOG_ERROR("Pop failed, io not available");
        DataParcelMarkOverflow(parcel);
        return NULL;
    }

    size = DataParcelAlign(size);
    if (size > parcel->bufferLeft) {
        DataParcelMarkOverflow(parcel);
        LOG_ERROR("Pop failed, buffer overflow");
        return NULL;
    }

    void *ptr = parcel->bufferCur;
    parcel->bufferCur += size;
    parcel->bufferLeft -= size;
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
    unsigned char *str = (unsigned char *)value;
    uint32_t len = strnlen(value, parcel->bufferLeft);
    if (len == parcel->bufferLeft) {
        LOG_ERROR("DataParcelWriteString failed, string too long");
        return false;
    }
    if (!DataParcelWriteUint32(parcel, (uint32_t)len)) {
        LOG_ERROR("DataParcelWriteString failed, write length failed");
        return false;
    }

    uint8_t *ptr = (uint8_t *)Push(parcel, len + 1);
    if (ptr != NULL) {
        if (memset_s(ptr, DataParcelAlign(len + 1), 0, DataParcelAlign(len + 1)) != EOK) {
            LOG_ERROR("DataParcelWriteString failed, memset failed");
            DataParcelMarkOverflow(parcel);
            return false;
        }
        if (memcpy_s(ptr, DataParcelAlign(len + 1), str, len + 1) != EOK) {
            DataParcelMarkOverflow(parcel);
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

bool DataParcelWriteBuffer(DataParcel *parcel, const void *data, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteBuffer failed, invalid param");
        return false;
    }

    if (size == 0) {
        LOG_DEBUG("DataParcelWriteBuffer size is 0");
        return true;
    }

    if (data == NULL) {
        LOG_ERROR("DataParcelWriteBuffer failed, invalid param");
        return false;
    }

    if (size > parcel->bufferLeft) {
        LOG_ERROR("DataParcelWriteBuffer failed, size = %" LOG_PUBLIC "u, bufferLeft = %" LOG_PUBLIC "u", size,
            parcel->bufferLeft);
        return false;
    }

    uint32_t desiredCapacity = DataParcelAlign(size);
    uint8_t *ptr = (uint8_t *)Push(parcel, desiredCapacity);
    if (ptr != NULL) {
        if (memcpy_s(ptr, desiredCapacity, data, size) != EOK) {
            DataParcelMarkOverflow(parcel);
            LOG_DEBUG("DataParcelWriteBuffer memory copy data error");
            return false;
        }
        if (memset_s(ptr + size, desiredCapacity - size, 0, desiredCapacity - size) != EOK) {
            DataParcelMarkOverflow(parcel);
            return false;
        }
        return true;
    }
    return false;
}

bool DataParcelWriteRawData(DataParcel *parcel, const void *data, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteRawData failed, invalid param");
        return false;
    }

    if (size > 0 && data == NULL) {
        LOG_ERROR("invalid param, data is NULL");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteRawData failed, write length failed");
        return false;
    }

    return DataParcelWriteBuffer(parcel, data, size);
}

bool DataParcelWriteInt8Vector(DataParcel *parcel, const int8_t *val, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteInt8Vector failed, invalid param");
        return false;
    }

    if (!DataParcelCheckVectorSize(parcel, size, sizeof(int8_t))) {
        LOG_ERROR("DataParcelWriteInt8Vector failed, vector size overflow");
        return false;
    }

    if (size > 0 && val == NULL) {
        LOG_ERROR("DataParcelWriteInt8Vector failed, invalid param, val is NULL");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteInt8Vector failed, write length failed");
        return false;
    }

    return DataParcelWriteBuffer(parcel, val, size * sizeof(int8_t));
}

bool DataParcelWriteInt16Vector(DataParcel *parcel, const int16_t *val, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteInt16Vector failed, invalid param");
        return false;
    }

    if (!DataParcelCheckVectorSize(parcel, size, sizeof(int16_t))) {
        LOG_ERROR("DataParcelWriteInt16Vector failed, vector size overflow");
        return false;
    }

    if (size > 0 && val == NULL) {
        LOG_ERROR("DataParcelWriteInt16Vector failed, invalid param, val is NULL");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteInt16Vector failed, write length failed");
        return false;
    }

    return DataParcelWriteBuffer(parcel, val, size * sizeof(int16_t));
}

bool DataParcelWriteInt32Vector(DataParcel *parcel, const int32_t *val, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteInt32Vector failed, invalid param");
        return false;
    }

    if (!DataParcelCheckVectorSize(parcel, size, sizeof(int32_t))) {
        LOG_ERROR("DataParcelWriteInt32Vector failed, vector size overflow");
        return false;
    }

    if (size > 0 && val == NULL) {
        LOG_ERROR("DataParcelWriteInt32Vector failed, invalid param, val is NULL");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteInt32Vector failed, write length failed");
        return false;
    }

    return DataParcelWriteBuffer(parcel, val, size * sizeof(int32_t));
}

bool DataParcelWriteInt64Vector(DataParcel *parcel, const int64_t *val, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteInt64Vector failed, invalid param");
        return false;
    }

    if (!DataParcelCheckVectorSize(parcel, size, sizeof(int64_t))) {
        LOG_ERROR("DataParcelWriteInt64Vector failed, vector size overflow");
        return false;
    }

    if (size > 0 && val == NULL) {
        LOG_ERROR("DataParcelWriteInt64Vector failed, invalid param, val is NULL");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteInt64Vector failed, write length failed");
        return false;
    }

    return DataParcelWriteBuffer(parcel, val, size * sizeof(int64_t));
}

bool DataParcelWriteUint8Vector(DataParcel *parcel, const uint8_t *val, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteUint8Vector failed, invalid param");
        return false;
    }

    if (!DataParcelCheckVectorSize(parcel, size, sizeof(uint8_t))) {
        LOG_ERROR("DataParcelWriteUint8Vector failed, vector size overflow");
        return false;
    }

    if (size > 0 && val == NULL) {
        LOG_ERROR("DataParcelWriteUint8Vector failed, invalid param, val is NULL");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteUint8Vector failed, write length failed");
        return false;
    }

    return DataParcelWriteBuffer(parcel, val, size * sizeof(uint8_t));
}

bool DataParcelWriteUint16Vector(DataParcel *parcel, const uint16_t *val, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteUint16Vector failed, invalid param");
        return false;
    }

    if (!DataParcelCheckVectorSize(parcel, size, sizeof(uint16_t))) {
        LOG_ERROR("DataParcelWriteUint16Vector failed, vector size overflow");
        return false;
    }

    if (size > 0 && val == NULL) {
        LOG_ERROR("DataParcelWriteUint16Vector failed, invalid param, val is NULL");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteUint16Vector failed, write length failed");
        return false;
    }

    return DataParcelWriteBuffer(parcel, val, size * sizeof(uint16_t));
}

bool DataParcelWriteUint32Vector(DataParcel *parcel, const uint32_t *val, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteUint32Vector failed, invalid param");
        return false;
    }

    if (!DataParcelCheckVectorSize(parcel, size, sizeof(uint32_t))) {
        LOG_ERROR("DataParcelWriteUint32Vector failed, vector size overflow");
        return false;
    }

    if (size > 0 && val == NULL) {
        LOG_ERROR("DataParcelWriteUint32Vector failed, invalid param, val is NULL");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteUint32Vector failed, write length failed");
        return false;
    }

    return DataParcelWriteBuffer(parcel, val, size * sizeof(uint32_t));
}

bool DataParcelWriteUint64Vector(DataParcel *parcel, const uint64_t *val, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteUint64Vector failed, invalid param");
        return false;
    }

    if (!DataParcelCheckVectorSize(parcel, size, sizeof(uint64_t))) {
        LOG_ERROR("DataParcelWriteUint64Vector failed, vector size overflow");
        return false;
    }

    if (size > 0 && val == NULL) {
        LOG_ERROR("DataParcelWriteUint64Vector failed, invalid param, val is NULL");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteUint64Vector failed, write length failed");
        return false;
    }

    return DataParcelWriteBuffer(parcel, val, size * sizeof(uint64_t));
}

bool DataParcelWriteFloatVector(DataParcel *parcel, const float *val, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteFloatVector failed, invalid param");
        return false;
    }

    if (!DataParcelCheckVectorSize(parcel, size, sizeof(float))) {
        LOG_ERROR("DataParcelWriteFloatVector failed, vector size overflow");
        return false;
    }

    if (size > 0 && val == NULL) {
        LOG_ERROR("DataParcelWriteFloatVector failed, invalid param, val is NULL");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteFloatVector failed, write length failed");
        return false;
    }

    return DataParcelWriteBuffer(parcel, val, size * sizeof(float));
}

bool DataParcelWriteDoubleVector(DataParcel *parcel, const double *val, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteDoubleVector failed, invalid param");
        return false;
    }

    if (!DataParcelCheckVectorSize(parcel, size, sizeof(double))) {
        LOG_ERROR("DataParcelWriteDoubleVector failed, vector size overflow");
        return false;
    }

    if (size > 0 && val == NULL) {
        LOG_ERROR("DataParcelWriteDoubleVector failed, invalid param, val is NULL");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteDoubleVector failed, write length failed");
        return false;
    }

    return DataParcelWriteBuffer(parcel, val, size * sizeof(double));
}

bool DataParcelReadBool(DataParcel *parcel, bool *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelReadBool failed, invalid param");
        return false;
    }

    int32_t *ptr = (int32_t *)Pop(parcel, sizeof(int32_t));
    if (ptr == NULL) {
        return false;
    }
    *value = (bool)*ptr;
    return true;
}

bool DataParcelReadInt8(DataParcel *parcel, int8_t *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelReadInt8 failed, invalid param");
        return false;
    }

    int32_t *ptr = (int32_t *)Pop(parcel, sizeof(int32_t));
    if (ptr == NULL) {
        return false;
    }
    *value = (int8_t)*ptr;
    return true;
}

bool DataParcelReadInt16(DataParcel *parcel, int16_t *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelReadInt16 failed, invalid param");
        return false;
    }

    int32_t *ptr = (int32_t *)Pop(parcel, sizeof(int32_t));
    if (ptr == NULL) {
        return false;
    }
    *value = (int16_t)*ptr;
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

    uint8_t *ptr = (uint8_t *)Pop(parcel, sizeof(*ptr));
    if (ptr != NULL) {
        *value = *ptr;
        return true;
    }
    return false;
}

bool DataParcelReadUint16(DataParcel *parcel, uint16_t *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelReadUint16 failed, invalid param");
        return false;
    }
    uint16_t *ptr = (uint16_t *)Pop(parcel, sizeof(*ptr));
    if (ptr != NULL) {
        *value = *ptr;
        return true;
    }
    return false;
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

const char *DataParcelReadString(DataParcel *parcel, uint32_t *len)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelReadString failed, invalid param");
        return NULL;
    }

    uint32_t strLen;
    bool ret = DataParcelReadUint32(parcel, &strLen);
    if (ret) {
        if (strLen > parcel->bufferLeft) {
            LOG_ERROR("DataParcelReadString failed, string too long");
            DataParcelMarkOverflow(parcel);
            return NULL;
        }
        if (len != NULL) {
            *len = strLen;
        }
    } else {
        LOG_ERROR("DataParcelReadString failed, read length failed");
        return NULL;
    }

    const char *ptr = (const char *)Pop(parcel, strLen + 1);
    if (ptr == NULL) {
        return NULL;
    }
    if (ptr[strLen] != '\0') {
        LOG_ERROR("DataParcelReadString failed, string not null-terminated");
        DataParcelMarkOverflow(parcel);
        return NULL;
    }
    return ptr;
}

const void *DataParcelReadBuffer(DataParcel *parcel, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelReadBuffer failed, invalid param");
        return NULL;
    }

    if (size == 0) {
        LOG_INFO("DataParcelReadBuffer size is 0");
        return NULL;
    }

    return Pop(parcel, size);
}

const void *DataParcelReadRawData(DataParcel *parcel, uint32_t size)
{
    if (parcel == NULL || size == 0) {
        LOG_ERROR("DataParcelReadRawData failed, invalid param");
        return NULL;
    }

    uint32_t len = 0;
    bool ret = DataParcelReadUint32(parcel, &len);
    if (!ret) {
        LOG_ERROR("DataParcelReadRawData failed, read length failed");
        return NULL;
    }
    if (len != size) {
        LOG_ERROR("DataParcelReadRawData failed, read length failed");
        DataParcelMarkOverflow(parcel);
        return NULL;
    }

    return DataParcelReadBuffer(parcel, size);
}

const int8_t *DataParcelReadInt8Vector(DataParcel *parcel, uint32_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadInt8Vector failed, invalid param");
        return NULL;
    }

    bool ret = DataParcelReadUint32(parcel, (uint32_t *)size);
    if (!ret) {
        LOG_ERROR("DataParcelReadInt8Vector failed, read length failed");
        return NULL;
    }

    if (!DataParcelCheckVectorSize(parcel, *size, sizeof(int8_t))) {
        LOG_ERROR("DataParcelReadInt8Vector failed, vector size overflow");
        return NULL;
    }

    return (const int8_t *)DataParcelReadBuffer(parcel, *size * sizeof(int8_t));
}

const int16_t *DataParcelReadInt16Vector(DataParcel *parcel, uint32_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadInt16Vector failed, invalid param");
        return NULL;
    }

    bool ret = DataParcelReadUint32(parcel, (uint32_t *)size);
    if (!ret) {
        LOG_ERROR("DataParcelReadInt16Vector failed, read length failed");
        return NULL;
    }

    if (!DataParcelCheckVectorSize(parcel, *size, sizeof(int16_t))) {
        LOG_ERROR("DataParcelReadInt16Vector failed, vector size overflow");
        return NULL;
    }

    return (const int16_t *)DataParcelReadBuffer(parcel, *size * sizeof(int16_t));
}

const int32_t *DataParcelReadInt32Vector(DataParcel *parcel, uint32_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadInt32Vector failed, invalid param");
        return NULL;
    }

    bool ret = DataParcelReadUint32(parcel, (uint32_t *)size);
    if (!ret) {
        LOG_ERROR("DataParcelReadInt32Vector failed, read length failed");
        return NULL;
    }

    if (!DataParcelCheckVectorSize(parcel, *size, sizeof(int32_t))) {
        LOG_ERROR("DataParcelReadInt32Vector failed, vector size overflow");
        return NULL;
    }

    return (const int32_t *)DataParcelReadBuffer(parcel, *size * sizeof(int32_t));
}

const int64_t *DataParcelReadInt64Vector(DataParcel *parcel, uint32_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadInt64Vector failed, invalid param");
        return NULL;
    }

    bool ret = DataParcelReadUint32(parcel, (uint32_t *)size);
    if (!ret) {
        LOG_ERROR("DataParcelReadInt64Vector failed, read length failed");
        return NULL;
    }

    if (!DataParcelCheckVectorSize(parcel, *size, sizeof(int64_t))) {
        LOG_ERROR("DataParcelReadInt64Vector failed, vector size overflow");
        return NULL;
    }

    return (const int64_t *)DataParcelReadBuffer(parcel, *size * sizeof(int64_t));
}

const uint8_t *DataParcelReadUint8Vector(DataParcel *parcel, uint32_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadUint8Vector failed, invalid param");
        return NULL;
    }

    bool ret = DataParcelReadUint32(parcel, (uint32_t *)size);
    if (!ret) {
        LOG_ERROR("DataParcelReadUint8Vector failed, read length failed");
        return NULL;
    }

    if (!DataParcelCheckVectorSize(parcel, *size, sizeof(uint8_t))) {
        LOG_ERROR("DataParcelReadUint8Vector failed, vector size overflow");
        return NULL;
    }

    return (const uint8_t *)DataParcelReadBuffer(parcel, *size * sizeof(uint8_t));
}

const uint16_t *DataParcelReadUint16Vector(DataParcel *parcel, uint32_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadUint16Vector failed, invalid param");
        return NULL;
    }

    bool ret = DataParcelReadUint32(parcel, (uint32_t *)size);
    if (!ret) {
        LOG_ERROR("DataParcelReadUint16Vector failed, read length failed");
        return NULL;
    }

    if (!DataParcelCheckVectorSize(parcel, *size, sizeof(uint16_t))) {
        LOG_ERROR("DataParcelReadUint16Vector failed, vector size overflow");
        return NULL;
    }

    return (const uint16_t *)DataParcelReadBuffer(parcel, *size * sizeof(uint16_t));
}

const uint32_t *DataParcelReadUint32Vector(DataParcel *parcel, uint32_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadUint32Vector failed, invalid param");
        return NULL;
    }

    bool ret = DataParcelReadUint32(parcel, (uint32_t *)size);
    if (!ret) {
        LOG_ERROR("DataParcelReadUint32Vector failed, read length failed");
        return NULL;
    }

    if (!DataParcelCheckVectorSize(parcel, *size, sizeof(uint32_t))) {
        LOG_ERROR("DataParcelReadUint32Vector failed, vector size overflow");
        return NULL;
    }

    return (const uint32_t *)DataParcelReadBuffer(parcel, *size * sizeof(uint32_t));
}

const uint64_t *DataParcelReadUint64Vector(DataParcel *parcel, uint32_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadUint64Vector failed, invalid param");
        return NULL;
    }

    bool ret = DataParcelReadUint32(parcel, (uint32_t *)size);
    if (!ret) {
        LOG_ERROR("DataParcelReadUint64Vector failed, read length failed");
        return NULL;
    }

    if (!DataParcelCheckVectorSize(parcel, *size, sizeof(uint64_t))) {
        LOG_ERROR("DataParcelReadUint64Vector failed, vector size overflow");
        return NULL;
    }

    return (const uint64_t *)DataParcelReadBuffer(parcel, *size * sizeof(uint64_t));
}

const float *DataParcelReadFloatVector(DataParcel *parcel, uint32_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadFloatVector failed, invalid param");
        return NULL;
    }

    bool ret = DataParcelReadUint32(parcel, (uint32_t *)size);
    if (!ret) {
        LOG_ERROR("DataParcelReadFloatVector failed, read length failed");
        return NULL;
    }

    if (!DataParcelCheckVectorSize(parcel, *size, sizeof(float))) {
        LOG_ERROR("DataParcelReadFloatVector failed, vector size overflow");
        return NULL;
    }

    return (const float *)DataParcelReadBuffer(parcel, *size * sizeof(float));
}

const double *DataParcelReadDoubleVector(DataParcel *parcel, uint32_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadDoubleVector failed, invalid param");
        return NULL;
    }

    bool ret = DataParcelReadUint32(parcel, (uint32_t *)size);
    if (!ret) {
        LOG_ERROR("DataParcelReadDoubleVector failed, read length failed");
        return NULL;
    }

    if (!DataParcelCheckVectorSize(parcel, *size, sizeof(double))) {
        LOG_ERROR("DataParcelReadDoubleVector failed, vector size overflow");
        return NULL;
    }

    return (const double *)DataParcelReadBuffer(parcel, *size * sizeof(double));
}
