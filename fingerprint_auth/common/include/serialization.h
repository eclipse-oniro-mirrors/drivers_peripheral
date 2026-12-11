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

#ifndef SERIALIZATION_H
#define SERIALIZATION_H

#include <cstddef>
#include <cstdint>
#include <vector>

/* Little-endian serialization helpers for integer types. */

constexpr uint8_t UINT8_BYTE_MASK = 0xFF;
constexpr unsigned int BITS_PER_BYTE = 8;
constexpr size_t UINT64_SERIALIZED_SIZE = sizeof(uint64_t);
constexpr size_t UINT32_SERIALIZED_SIZE = sizeof(uint32_t);
constexpr size_t UINT16_SERIALIZED_SIZE = sizeof(uint16_t);

static inline unsigned int SerializationByteShift(unsigned int byteIndex)
{
    return byteIndex * BITS_PER_BYTE;
}

static inline uint8_t ExtractSerializedByte(uint64_t value, unsigned int byteIndex)
{
    return static_cast<uint8_t>((value >> SerializationByteShift(byteIndex)) & UINT8_BYTE_MASK);
}

static inline void SerializeIntegerBytes(uint64_t value, size_t byteCount, std::vector<uint8_t> &out)
{
    for (size_t i = 0; i < byteCount; ++i) {
        out.push_back(ExtractSerializedByte(value, static_cast<unsigned int>(i)));
    }
}

static inline uint64_t DeserializeIntegerBytes(const uint8_t *data, size_t byteCount)
{
    if (data == NULL) {
        return 0;
    }
    uint64_t value = 0;
    for (size_t i = 0; i < byteCount; ++i) {
        value |= static_cast<uint64_t>(data[i]) << SerializationByteShift(static_cast<unsigned int>(i));
    }
    return value;
}

static inline void SerializeIntegerBytesAt(uint8_t *buffer, size_t offset, uint64_t value, size_t byteCount)
{
    if (buffer == NULL) {
        return;
    }
    for (size_t i = 0; i < byteCount; ++i) {
        buffer[offset + i] = ExtractSerializedByte(value, static_cast<unsigned int>(i));
    }
}

static inline void SerializeUint64(uint64_t value, std::vector<uint8_t> &out)
{
    SerializeIntegerBytes(value, UINT64_SERIALIZED_SIZE, out);
}

static inline void SerializeUint32(uint32_t value, std::vector<uint8_t> &out)
{
    SerializeIntegerBytes(value, UINT32_SERIALIZED_SIZE, out);
}

static inline void SerializeUint16(uint16_t value, std::vector<uint8_t> &out)
{
    SerializeIntegerBytes(value, UINT16_SERIALIZED_SIZE, out);
}

static inline void SerializeUint8(uint8_t value, std::vector<uint8_t> &out)
{
    out.push_back(value);
}

static inline uint64_t DeserializeUint64(const uint8_t *data)
{
    return DeserializeIntegerBytes(data, UINT64_SERIALIZED_SIZE);
}

static inline uint32_t DeserializeUint32(const uint8_t *data)
{
    return static_cast<uint32_t>(DeserializeIntegerBytes(data, UINT32_SERIALIZED_SIZE));
}

static inline uint16_t DeserializeUint16(const uint8_t *data)
{
    return static_cast<uint16_t>(DeserializeIntegerBytes(data, UINT16_SERIALIZED_SIZE));
}

static inline uint8_t DeserializeUint8(const uint8_t *data)
{
    if (data == NULL) {
        return 0;
    }
    return data[0];
}

static inline void SerializeUint64At(uint8_t *buffer, size_t offset, uint64_t value)
{
    SerializeIntegerBytesAt(buffer, offset, value, UINT64_SERIALIZED_SIZE);
}

static inline void SerializeUint32At(uint8_t *buffer, size_t offset, uint32_t value)
{
    SerializeIntegerBytesAt(buffer, offset, value, UINT32_SERIALIZED_SIZE);
}

#endif // SERIALIZATION_H
