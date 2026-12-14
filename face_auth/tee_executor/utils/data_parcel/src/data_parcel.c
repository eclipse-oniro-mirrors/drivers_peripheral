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
#include "securec.h"
#include "face_log.h"

enum {
    DATA_PARCEL_INITIALIZED = 0x01,
    DATA_PARCEL_OVERFLOW = 0x02,
    ALIGN_SZ = 4
};

static uint32_t DataParcelAlign(uint32_t size)
{
    return (size + ALIGN_SZ - 1) & (~(ALIGN_SZ - 1));
}

static bool DataParcelCheckFailed(DataParcel *parcel, bool ok)
{
    if (ok) {
        return false;
    }
    LOG_ERROR("DATA_PARCEL CHECK failed");
    if (parcel != NULL) {
        parcel->flag |= DATA_PARCEL_OVERFLOW;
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
    parcel->flag = DATA_PARCEL_INITIALIZED;
}

uint32_t GetDataParcelSize(const DataParcel *parcel)
{
    if (parcel == NULL) {
        LOG_ERROR("GetDataParcelSize failed, invalid param");
        return 0;
    }
    if (parcel->bufferCur < parcel->bufferBase) {
        LOG_ERROR("GetDataParcelSize failed, bufferCur < bufferBase");
        return 0;
    }
    return parcel->bufferCur - parcel->bufferBase;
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
    if (DataParcelCheckFailed(parcel, parcel != NULL)) {
        return NULL;
    }
    if (DataParcelCheckFailed(parcel, DataParcelIoAvailable(parcel))) {
        return NULL;
    }
    size = DataParcelAlign(size);
    if (size > parcel->bufferLeft) {
        parcel->flag |= DATA_PARCEL_OVERFLOW;
        LOG_ERROR("PushData DATA_PARCEL_OVERFLOW.");
        return NULL;
    } else {
        void *ptr = parcel->bufferCur;
        parcel->bufferCur += size;
        parcel->bufferLeft -= size;
        return ptr;
    }
}

static void *Pop(DataParcel *parcel, uint32_t size)
{
    if (DataParcelCheckFailed(parcel, parcel != NULL)) {
        return NULL;
    }
    if (DataParcelCheckFailed(parcel, DataParcelIoAvailable(parcel))) {
        return NULL;
    }
    size = DataParcelAlign(size);
    if (parcel->bufferLeft < size) {
        parcel->bufferLeft = 0;
        parcel->flag |= DATA_PARCEL_OVERFLOW;
        LOG_ERROR("PopData DATA_PARCEL_OVERFLOW.");
        return NULL;
    } else {
        void *ptr = parcel->bufferCur;
        parcel->bufferLeft -= size;
        if (parcel->bufferLeft > 0) {
            parcel->bufferCur += size;
        }
        return ptr;
    }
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
            parcel->flag |= DATA_PARCEL_OVERFLOW;
            return false;
        }
        if (memcpy_s(ptr, DataParcelAlign(len + 1), str, len + 1) != EOK) {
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

bool DataParcelWriteBuffer(DataParcel *parcel, const void *data, uint32_t size)
{
    if (size == 0) {
        LOG_DEBUG("DataParcelWriteBuffer size is 0");
        return true;
    }

    if (parcel == NULL || data == NULL) {
        LOG_ERROR("DataParcelWriteBuffer failed, invalid param");
        return false;
    }

    if (size > parcel->bufferLeft) {
        LOG_ERROR("DataParcelWriteBuffer failed, size = %" LOG_PUBLIC "zu, bufferLeft = %" LOG_PUBLIC "zu",
                (size_t)size, (size_t)parcel->bufferLeft);
        return false;
    }

    uint32_t desireCapacity = DataParcelAlign(size);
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

bool DataParcelWriteRawData(DataParcel *parcel, const void *data, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteRawData failed, invalid param");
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
        LOG_ERROR("WriteInt64Vector failed, invalid param");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("WriteInt64Vector failed, write length failed");
        return false;
    }
    return DataParcelWriteBuffer(parcel, val, size * sizeof(int64_t));
}

bool DataParcelWriteUint8Vector(DataParcel *parcel, const uint8_t *val, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteUInt8Vector failed, invalid param");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteUInt8Vector failed, write length failed");
        return false;
    }
    return DataParcelWriteBuffer(parcel, val, size * sizeof(uint8_t));
}

bool DataParcelWriteUint16Vector(DataParcel *parcel, const uint16_t *val, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteUInt16Vector failed, invalid param");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteUInt16Vector failed, write length failed");
        return false;
    }
    return DataParcelWriteBuffer(parcel, val, size * sizeof(uint16_t));
}

bool DataParcelWriteUint32Vector(DataParcel *parcel, const uint32_t *val, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteUInt32Vector failed, invalid param");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteUInt32Vector failed, write length failed");
        return false;
    }
    return DataParcelWriteBuffer(parcel, val, size * sizeof(uint32_t));
}

bool DataParcelWriteUint64Vector(DataParcel *parcel, const uint64_t *val, uint32_t size)
{
    if (parcel == NULL) {
        LOG_ERROR("DataParcelWriteUInt64Vector failed, invalid param");
        return false;
    }

    bool ret = DataParcelWriteUint32(parcel, (uint32_t)size);
    if (!ret) {
        LOG_ERROR("DataParcelWriteUInt64Vector failed, write length failed");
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

    bool *ptr = (bool *)Pop(parcel, sizeof(*ptr));
    if (ptr != NULL) {
        *value = *ptr;
        return true;
    }
    return false;
}

bool DataParcelReadInt8(DataParcel *parcel, int8_t *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelReadInt8 failed, invalid param");
        return false;
    }

    int8_t *ptr = (int8_t *)Pop(parcel, sizeof(*ptr));
    if (ptr != NULL) {
        *value = *ptr;
        return true;
    }
    return false;
}

bool DataParcelReadInt16(DataParcel *parcel, int16_t *value)
{
    if (parcel == NULL || value == NULL) {
        LOG_ERROR("DataParcelReadInt16 failed, invalid param");
        return false;
    }

    int16_t *ptr = (int16_t *)Pop(parcel, sizeof(*ptr));
    if (ptr != NULL) {
        *value = *ptr;
        return true;
    }
    return false;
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
            return NULL;
        }
        if (len != NULL) {
            *len = strLen;
        }
    } else {
        LOG_ERROR("DataParcelReadString failed, read length failed");
        return NULL;
    }

    return (const char *)Pop(parcel, strLen + 1);
}

const void *DataParcelReadBuffer(DataParcel *parcel, uint32_t size)
{
    if (size == 0) {
        LOG_INFO("DataParcelReadBuffer size is 0");
        return NULL;
    }

    if (parcel == NULL) {
        LOG_ERROR("DataParcelReadBuffer failed, invalid param");
        return NULL;
    }

    return Pop(parcel, size);
}

const void *DataParcelReadRawData(DataParcel *parcel, uint32_t size)
{
    if (parcel == NULL || size == 0) {
        LOG_ERROR("ReadRawData failed, invalid param");
        return NULL;
    }

    uint32_t len;
    bool ret = DataParcelReadUint32(parcel, &len);
    if (!ret || len != (uint32_t)size) {
        LOG_ERROR("ReadRawData failed, read length failed");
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

    return (const int64_t *)DataParcelReadBuffer(parcel, *size * sizeof(int64_t));
}

const uint8_t *DataParcelReadUint8Vector(DataParcel *parcel, uint32_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadUInt8Vector failed, invalid param");
        return NULL;
    }

    bool ret = DataParcelReadUint32(parcel, (uint32_t *)size);
    if (!ret) {
        LOG_ERROR("DataParcelReadUInt8Vector failed, read length failed");
        return NULL;
    }

    return (const uint8_t *)DataParcelReadBuffer(parcel, *size * sizeof(uint8_t));
}

const uint16_t *DataParcelReadUint16Vector(DataParcel *parcel, uint32_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadUInt16Vector failed, invalid param");
        return NULL;
    }

    bool ret = DataParcelReadUint32(parcel, (uint32_t *)size);
    if (!ret) {
        LOG_ERROR("DataParcelReadUInt16Vector failed, read length failed");
        return NULL;
    }

    return (const uint16_t *)DataParcelReadBuffer(parcel, *size * sizeof(uint16_t));
}

const uint32_t *DataParcelReadUint32Vector(DataParcel *parcel, uint32_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadUInt32Vector failed, invalid param");
        return NULL;
    }

    bool ret = DataParcelReadUint32(parcel, (uint32_t *)size);
    if (!ret) {
        LOG_ERROR("DataParcelReadUInt32Vector failed, read length failed");
        return NULL;
    }

    return (const uint32_t *)DataParcelReadBuffer(parcel, *size * sizeof(uint32_t));
}

const uint64_t *DataParcelReadUint64Vector(DataParcel *parcel, uint32_t *size)
{
    if (parcel == NULL || size == NULL) {
        LOG_ERROR("DataParcelReadUInt64Vector failed, invalid param");
        return NULL;
    }

    bool ret = DataParcelReadUint32(parcel, (uint32_t *)size);
    if (!ret) {
        LOG_ERROR("DataParcelReadUInt64Vector failed, read length failed");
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
    return (const double *)DataParcelReadBuffer(parcel, *size * sizeof(double));
}
