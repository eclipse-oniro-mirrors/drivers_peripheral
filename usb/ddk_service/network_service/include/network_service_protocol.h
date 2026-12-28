/*
 * Copyright (C) 2026 HiHope Open Source Organization .
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef NETWORK_SERVICE_PROTOCOL_H
#define NETWORK_SERVICE_PROTOCOL_H

#include "network_service_common.h"

namespace OHOS {
namespace HDI {
namespace Usb {
namespace NetworkDdk {
namespace V1_0 {
// 按字节顺序编解码小端整数，支持协议缓冲中的未对齐字段。
template <class Integer> static Integer ReadLittleEndian(const uint8_t* data)
{
    Integer value = 0;
    for (size_t index = 0; index < sizeof(Integer); ++index) {
        value |= static_cast<Integer>(data[index]) << (index * BITS_PER_BYTE);
    }
    return value;
}

template <class Integer> static void WriteLittleEndian(uint8_t* data, Integer value)
{
    for (size_t index = 0; index < sizeof(Integer); ++index) {
        data[index] = static_cast<uint8_t>(value >> (index * BITS_PER_BYTE));
    }
}

static inline uint16_t ReadU16LE(const uint8_t* data)
{
    return ReadLittleEndian<uint16_t>(data);
}

static inline uint32_t ReadU32LE(const uint8_t* data)
{
    return ReadLittleEndian<uint32_t>(data);
}

static inline void WriteU16LE(uint8_t* data, uint16_t value)
{
    WriteLittleEndian(data, value);
}

static inline void WriteU32LE(uint8_t* data, uint32_t value)
{
    WriteLittleEndian(data, value);
}

// 按 NDP 条目顺序交付有效帧并核对终止条目。
template <class Sink>
static bool VisitNdpFrames(const uint8_t* data,
                           uint32_t size,
                           uint32_t rxMax,
                           uint32_t frameMax,
                           const uint8_t* ndp,
                           uint32_t tableLength,
                           Sink& sink)
{
    bool valid = true;
    for (uint32_t pos = NDP16_HEADER_LENGTH; pos + NDP16_ENTRY_LENGTH < tableLength; pos += NDP16_ENTRY_LENGTH) {
        uint32_t frameOffset = ReadU16LE(ndp + pos), length = ReadU16LE(ndp + pos + NDP_DATAGRAM_LENGTH_OFFSET);
        if (!frameOffset || !length) {
            break;
        }
        if (frameOffset > size || length > size - frameOffset || length > rxMax || length > frameMax ||
            length < ETHERNET_HEADER_LENGTH) {
            valid = false;
            break;
        }
        sink(data + frameOffset, length);
    }
    if (ReadU16LE(ndp + tableLength - NDP16_ENTRY_LENGTH) ||
        ReadU16LE(ndp + tableLength - NDP_DATAGRAM_LENGTH_OFFSET)) {
        valid = false;
    }
    return valid;
}

/**
 * @brief 遍历 NTB16 的 NDP 链，逐帧交付仍处于安全边界内的有效数据。
 * 保留已交付的有效帧，返回值说明本次解析是否完整通过。
 * @param data 本次实际收到的 NTB 缓冲起点。
 * @param size 实际可访问的接收字节数。
 * @param rxMax 本次允许的 IN NTB 工作上限。
 * @param sink 每个有效帧的接收函数。
 * @param frameMax 可交付的完整帧长度上限。
 */
template <class Sink>
static bool
VisitNcmFrames(const uint8_t* data, uint32_t size, uint32_t rxMax, Sink sink, uint32_t frameMax = NCM_MAX_BLOCK_LENGTH)
{
    if (!data || size < NCM_MIN_TRANSFER_LENGTH || ReadU32LE(data) != NTH16_SIGNATURE ||
        ReadU16LE(data + NTH_BLOCK_LENGTH_OFFSET) > rxMax) {
        return false;
    }
    uint32_t offset = ReadU16LE(data + NTH_NDP_OFFSET);
    std::array<uint8_t, NCM_VISITED_BYTES> visited{};
    bool valid = true;
    while (offset) {
        if (offset > size || size - offset < NDP16_HEADER_LENGTH ||
            (visited[offset / BITS_PER_BYTE] & (1u << (offset % BITS_PER_BYTE)))) {
            return false;
        }
        visited[offset / BITS_PER_BYTE] |= static_cast<uint8_t>(1u << (offset % BITS_PER_BYTE));
        const uint8_t* ndp = data + offset;
        uint32_t tableLength = ReadU16LE(ndp + NDP_LENGTH_OFFSET);
        if (tableLength < NDP16_MIN_TABLE_LENGTH || tableLength > size - offset || tableLength % NDP16_ENTRY_LENGTH) {
            return false;
        }
        uint32_t next = ReadU16LE(ndp + NDP_NEXT_OFFSET);
        if (ReadU32LE(ndp) != NDP16_SIGNATURE) {
            valid = false;
            offset = next;
            continue;
        }
        if (!VisitNdpFrames(data, size, rxMax, frameMax, ndp, tableLength, sink)) {
            valid = false;
        }
        offset = next;
    }
    return valid;
}


/**
 * @brief 顺序解析 Bulk IN 中的 RNDIS 数据消息，逐帧交付有效以太网帧。
 */
// 逐条读取 RNDIS 消息；短帧仅影响自身，损坏边界结束剩余解析。
template <class Visitor> static bool VisitRndisFrames(const uint8_t* data, uint32_t length, Visitor visit)
{
    uint32_t at = 0;
    bool valid = true;
    while (at < length) {
        const uint8_t* message = data + at;
        uint32_t remaining = length - at;
        if (at != 0 && std::all_of(message, message + remaining, [](uint8_t v) { return v == 0; })) {
            return valid;
        }
        if (remaining < RNDIS_PACKET_HEADER_LENGTH || ReadU32LE(message) != RNDIS_PACKET_MESSAGE) {
            return false;
        }
        uint32_t size = ReadU32LE(message + MESSAGE_LENGTH_OFFSET);
        uint64_t offset = uint64_t(ReadU32LE(message + RNDIS_DATA_OFFSET)) + RNDIS_DATA_OFFSET;
        uint32_t frameLength = ReadU32LE(message + RNDIS_DATA_LENGTH_OFFSET);
        if (size < RNDIS_PACKET_HEADER_LENGTH || size > remaining || offset < RNDIS_PACKET_HEADER_LENGTH ||
            offset > size || frameLength > size - offset) {
            return false;
        }
        if (frameLength < ETHERNET_HEADER_LENGTH) {
            valid = false;
        } else {
            visit(message + offset, frameLength);
        }
        at += size;
    }
    return valid;
}


// 按设备声明的除数和余数计算下一可用位置。
static uint32_t NcmAlign(uint32_t offset, uint32_t divisor, uint32_t remainder)
{
    return offset + (remainder + divisor - offset % divisor) % divisor;
}

// 以以太网载荷起点满足 NCM 对齐约束。
static uint32_t NcmFrameStart(const NetworkServiceImpl& impl, uint32_t offset)
{
    return NcmAlign(offset + ETHERNET_HEADER_LENGTH, impl.ntbOutDivisor, impl.ntbOutRemainder) - ETHERNET_HEADER_LENGTH;
}

// 按设备对齐及容量约束构造一个 NTB16，返回本次装入的帧数。
static inline std::pair<std::vector<uint8_t>, size_t> EncapsulateNtb(const std::vector<std::vector<uint8_t>>& frames,
                                                                     const std::shared_ptr<NetworkServiceImpl>& impl)
{
    if (frames.empty() || !impl->ntbOutMaxSize || !impl->ntbOutDivisor || !impl->ntbOutAlignment) {
        return {};
    }
    uint32_t ndpOffset = NcmAlign(NTH16_HEADER_LENGTH, impl->ntbOutAlignment, 0);
    uint32_t length = ndpOffset + NDP16_HEADER_LENGTH + NDP16_ENTRY_LENGTH * (impl->ntbMaxDatagrams + 1);
    std::array<uint32_t, NCM_MAX_DATAGRAMS> offsets{};
    size_t count = 0;
    for (const auto& frame : frames) {
        if (count == impl->ntbMaxDatagrams || count == offsets.size()) {
            break;
        }
        uint32_t at = NcmFrameStart(*impl, length);
        if (frame.empty() || at > impl->ntbOutMaxSize || frame.size() > impl->ntbOutMaxSize - at) {
            break;
        }
        offsets[count++] = at;
        length = at + static_cast<uint32_t>(frame.size());
    }
    if (!count || length > NCM_MAX_BLOCK_LENGTH) {
        return {};
    }
    std::vector<uint8_t> result;
    result.swap(impl->txWorkBuffer);
    result.assign(length, 0);
    WriteU32LE(result.data(), NTH16_SIGNATURE);
    WriteU16LE(result.data() + NTH_HEADER_LENGTH_OFFSET, NTH16_HEADER_LENGTH);
    WriteU16LE(result.data() + NTH_SEQUENCE_OFFSET, impl->ntbSequence++);
    WriteU16LE(result.data() + NTH_BLOCK_LENGTH_OFFSET, static_cast<uint16_t>(length));
    WriteU16LE(result.data() + NTH_NDP_OFFSET, static_cast<uint16_t>(ndpOffset));
    uint8_t* ndp = result.data() + ndpOffset;
    WriteU32LE(ndp, NDP16_SIGNATURE);
    WriteU16LE(ndp + NDP_LENGTH_OFFSET, static_cast<uint16_t>(NDP16_HEADER_LENGTH + NDP16_ENTRY_LENGTH * (count + 1)));
    for (size_t i = 0; i < count; ++i) {
        WriteU16LE(ndp + NDP16_HEADER_LENGTH + i * NDP16_ENTRY_LENGTH, static_cast<uint16_t>(offsets[i]));
        WriteU16LE(ndp + NDP16_HEADER_LENGTH + NDP_DATAGRAM_LENGTH_OFFSET + i * NDP16_ENTRY_LENGTH,
                   static_cast<uint16_t>(frames[i].size()));
        std::memcpy(result.data() + offsets[i], frames[i].data(), frames[i].size());
    }
    return {std::move(result), count};
}


} // 命名空间 V1_0
} // 命名空间 NetworkDdk
} // 命名空间 Usb
} // 命名空间 HDI
} // 命名空间 OHOS

#endif
