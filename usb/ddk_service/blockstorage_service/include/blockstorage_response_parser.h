/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

#ifndef BLOCKSTORAGE_RESPONSE_PARSER_H
#define BLOCKSTORAGE_RESPONSE_PARSER_H
#include <cstddef>
#include <cstdint>
namespace OHOS::HDI::Usb::BlockstorageDdk::V1_0 {
struct BlockStorageSenseFields {
    uint8_t key = 0;
    uint8_t asc = 0;
    uint8_t ascq = 0;
};
// Preserve fixed-format extraction, including truncated responses.
inline BlockStorageSenseFields ParseBlockStorageSense(const uint8_t* data, size_t size)
{
    BlockStorageSenseFields result {};
    if (size > 2) {
        result.key = data[2] & 0x0F;
    }
    if (size >= 14) {
        result.asc = data[12];
        result.ascq = data[13];
    }
    return result;
}
inline uint64_t ReadBlockStorageBigEndian(const uint8_t* data, uint32_t width)
{
    uint64_t value = 0;
    for (uint32_t i = 0; i < width; ++i) {
        value = (value << 8) | data[i];
    }
    return value;
}
inline bool ParseBlockStorageCapacity(
    const uint8_t* data, size_t size, bool extended, uint64_t& lastLba, uint32_t& blockSize)
{
    const uint32_t width = extended ? 8 : 4;
    if (size < width + 4) {
        return false;
    }
    lastLba = ReadBlockStorageBigEndian(data, width);
    blockSize = static_cast<uint32_t>(ReadBlockStorageBigEndian(data + width, 4));
    return true;
}
}
#endif
