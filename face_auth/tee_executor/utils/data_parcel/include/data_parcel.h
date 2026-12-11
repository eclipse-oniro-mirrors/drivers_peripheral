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

#ifndef DATA_PARCEL_H
#define DATA_PARCEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t *bufferBase;
    uint8_t *bufferCur;
    uint32_t bufferLeft;
    uint32_t flag;
} DataParcel;

#define DATA_PARCEL_MAX_BUF_SIZE 8192U

void DataParcelInit(DataParcel *parcel, void *buffer, uint32_t bufferSize);

uint32_t GetDataParcelSize(const DataParcel *parcel);

bool DataParcelWriteBool(DataParcel *parcel, bool value);
bool DataParcelWriteInt8(DataParcel *parcel, int8_t value);
bool DataParcelWriteInt16(DataParcel *parcel, int16_t value);
bool DataParcelWriteInt32(DataParcel *parcel, int32_t value);
bool DataParcelWriteInt64(DataParcel *parcel, int64_t value);
bool DataParcelWriteUint8(DataParcel *parcel, uint8_t value);
bool DataParcelWriteUint16(DataParcel *parcel, uint16_t value);
bool DataParcelWriteUint32(DataParcel *parcel, uint32_t value);
bool DataParcelWriteUint64(DataParcel *parcel, uint64_t value);
bool DataParcelWriteFloat(DataParcel *parcel, float value);
bool DataParcelWriteDouble(DataParcel *parcel, double value);
bool DataParcelWriteString(DataParcel *parcel, const char *value);

bool DataParcelReadBool(DataParcel *parcel, bool *value);
bool DataParcelReadInt8(DataParcel *parcel, int8_t *value);
bool DataParcelReadInt16(DataParcel *parcel, int16_t *value);
bool DataParcelReadInt32(DataParcel *parcel, int32_t *value);
bool DataParcelReadInt64(DataParcel *parcel, int64_t *value);
bool DataParcelReadUint8(DataParcel *parcel, uint8_t *value);
bool DataParcelReadUint16(DataParcel *parcel, uint16_t *value);
bool DataParcelReadUint32(DataParcel *parcel, uint32_t *value);
bool DataParcelReadUint64(DataParcel *parcel, uint64_t *value);
bool DataParcelReadFloat(DataParcel *parcel, float *value);
bool DataParcelReadDouble(DataParcel *parcel, double *value);
const char *DataParcelReadString(DataParcel *parcel, uint32_t *len);

bool DataParcelWriteBuffer(DataParcel *parcel, const void *data, uint32_t size);
bool DataParcelWriteRawData(DataParcel *parcel, const void *data, uint32_t size);
bool DataParcelWriteInt8Vector(DataParcel *parcel, const int8_t *val, uint32_t size);
bool DataParcelWriteInt16Vector(DataParcel *parcel, const int16_t *val, uint32_t size);
bool DataParcelWriteInt32Vector(DataParcel *parcel, const int32_t *val, uint32_t size);
bool DataParcelWriteInt64Vector(DataParcel *parcel, const int64_t *val, uint32_t size);
bool DataParcelWriteUint8Vector(DataParcel *parcel, const uint8_t *val, uint32_t size);
bool DataParcelWriteUint16Vector(DataParcel *parcel, const uint16_t *val, uint32_t size);
bool DataParcelWriteUint32Vector(DataParcel *parcel, const uint32_t *val, uint32_t size);
bool DataParcelWriteUint64Vector(DataParcel *parcel, const uint64_t *val, uint32_t size);
bool DataParcelWriteFloatVector(DataParcel *parcel, const float *val, uint32_t size);
bool DataParcelWriteDoubleVector(DataParcel *parcel, const double *val, uint32_t size);

const void *DataParcelReadBuffer(DataParcel *parcel, uint32_t size);
const void *DataParcelReadRawData(DataParcel *parcel, uint32_t size);
const int8_t *DataParcelReadInt8Vector(DataParcel *parcel, uint32_t *size);
const int16_t *DataParcelReadInt16Vector(DataParcel *parcel, uint32_t *size);
const int32_t *DataParcelReadInt32Vector(DataParcel *parcel, uint32_t *size);
const int64_t *DataParcelReadInt64Vector(DataParcel *parcel, uint32_t *size);
const uint8_t *DataParcelReadUint8Vector(DataParcel *parcel, uint32_t *size);
const uint16_t *DataParcelReadUint16Vector(DataParcel *parcel, uint32_t *size);
const uint32_t *DataParcelReadUint32Vector(DataParcel *parcel, uint32_t *size);
const uint64_t *DataParcelReadUint64Vector(DataParcel *parcel, uint32_t *size);
const float *DataParcelReadFloatVector(DataParcel *parcel, uint32_t *size);
const double *DataParcelReadDoubleVector(DataParcel *parcel, uint32_t *size);

#ifdef __cplusplus
}
#endif /* __cplusplus */
#endif /* DATA_PARCEL_H */
