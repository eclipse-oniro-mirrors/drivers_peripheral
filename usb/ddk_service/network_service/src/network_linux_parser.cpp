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


#include "network_linux_adapter_state.h"
namespace OHOS {
namespace HDI {
namespace Usb {
namespace NetworkDdk {
namespace V1_0 {
namespace {


struct InterfaceBlock {
    size_t begin;
    size_t end;
    uint8_t number;
    uint8_t alt;
    uint8_t deviceClass;
    uint8_t subclass;
    uint8_t protocol;
};

// 在所属控制接口范围解析 Union、功能描述符和可选通知端点。
bool ParseControlFunction(
    const uint8_t* d, const InterfaceBlock& control, EcmLayout& layout, bool& hasUnion, bool& hasEthernet)
{
    if (d[2] == CDC_UNION_SUBTYPE) {
        if (d[0] < CDC_UNION_MIN_SIZE || d[CDC_CONTROL_INDEX_OFFSET] != control.number || hasUnion) {
            return false;
        }
        layout.dataInterface = d[CDC_UNION_DATA_INDEX_OFFSET];
        hasUnion = true;
    } else if (d[2] == CDC_NCM_SUBTYPE) {
        if (d[0] < NCM_DESC_MIN_SIZE || layout.hasNcmDescriptor) {
            return false;
        }
        layout.hasNcmDescriptor = true;
        layout.ncmCapabilities = d[CDC_NCM_CAPABILITIES_OFFSET];
    } else if (d[2] == CDC_ETHERNET_SUBTYPE) {
        if (d[0] < ETHER_DESC_MIN_SIZE || hasEthernet) {
            return false;
        }
        layout.macStringIndex = d[CDC_CONTROL_INDEX_OFFSET];
        layout.statisticsBitmap =
            static_cast<uint32_t>(ReadLe16(d + CDC_ETHERNET_STATISTICS_OFFSET)) |
            (static_cast<uint32_t>(ReadLe16(d + CDC_ETHERNET_STATISTICS_OFFSET + sizeof(uint16_t))) << 16);
        layout.maxFrameSize = ReadLe16(d + CDC_ETHERNET_FRAME_SIZE_OFFSET);
        uint16_t filters = ReadLe16(d + CDC_ETHERNET_MULTICAST_OFFSET);
        layout.multicastCapacity = filters & CDC_MULTICAST_COUNT_MASK;
        layout.imperfectMulticast = (filters & CDC_MULTICAST_IMPERFECT_MASK) != 0;
        hasEthernet = true;
    }
    return true;
}

// 核对通知端点的方向、容量和调度间隔。
bool ParseNotificationEndpoint(const uint8_t* d, bool highSpeed, EcmLayout& layout, uint8_t& endpoints)
{
    if (d[0] < USB_ENDPOINT_DESCRIPTOR_SIZE) {
        return false;
    }
    ++endpoints;
    if ((d[USB_ENDPOINT_ATTRIBUTES_OFFSET] & USB_TRANSFER_TYPE_MASK) != USB_TRANSFER_INTERRUPT) {
        return false;
    }
    {
        uint16_t packet = ReadLe16(d + USB_ENDPOINT_PACKET_OFFSET) & USB_MAX_PACKET_MASK;
        if (!(d[USB_ENDPOINT_ADDRESS_OFFSET] & USB_ENDPOINT_IN_MASK) ||
            !(d[USB_ENDPOINT_ADDRESS_OFFSET] & USB_ENDPOINT_NUMBER_MASK) || packet < USB_INTERRUPT_MIN_PACKET ||
            !d[USB_ENDPOINT_INTERVAL_OFFSET] ||
            (highSpeed && d[USB_ENDPOINT_INTERVAL_OFFSET] > USB_HIGH_SPEED_MAX_INTERVAL) ||
            layout.notifyEndpoint != 0) {
            return false;
        }
        layout.notifyEndpoint = d[USB_ENDPOINT_ADDRESS_OFFSET];
        layout.notifyMaxPacket = packet;
        layout.notifyInterval = d[USB_ENDPOINT_INTERVAL_OFFSET];
    }
    return true;
}

bool ParseControl(
    const uint8_t* data, const InterfaceBlock& control, bool highSpeed, EcmLayout& layout, bool rndis = false)
{
    uint8_t endpoints = 0;
    bool hasUnion = false;
    bool hasEthernet = false;
    for (size_t pos = control.begin + data[control.begin]; pos < control.end; pos += data[pos]) {
        const auto* d = data + pos;
        if (d[1] == USB_DESC_CSINTERFACE && d[0] >= CDC_FUNCTION_HEADER_SIZE) {
            if (!ParseControlFunction(d, control, layout, hasUnion, hasEthernet)) {
                return false;
            }
        } else if (d[1] == USB_ENDPOINT_DESCRIPTOR_TYPE) {
            if (!ParseNotificationEndpoint(d, highSpeed, layout, endpoints)) {
                return false;
            }
        }
    }
    return endpoints == data[control.begin + 4] && hasUnion &&
           (rndis || (hasEthernet && layout.macStringIndex != 0 && layout.maxFrameSize > ETHERNET_HEADER_SIZE)) &&
           layout.dataInterface != layout.controlInterface;
}

// 只接受关联数据接口同一备用设置内完整且合法的 Bulk IN/OUT 对。
bool ParseData(const uint8_t* data, const std::vector<InterfaceBlock>& interfaces, EcmLayout& layout)
{
    for (const auto& block : interfaces) {
        if (block.number != layout.dataInterface || block.deviceClass != USB_CDC_DATA_CLASS) {
            continue;
        }
        uint8_t in = 0;
        uint8_t out = 0;
        uint16_t inPacket = 0;
        uint16_t outPacket = 0;
        for (size_t pos = block.begin + data[block.begin]; pos < block.end; pos += data[pos]) {
            const auto* d = data + pos;
            if (d[1] != USB_ENDPOINT_DESCRIPTOR_TYPE) {
                continue;
            }
            if (d[0] < USB_ENDPOINT_DESCRIPTOR_SIZE) {
                return false;
            }
            if ((d[USB_ENDPOINT_ATTRIBUTES_OFFSET] & USB_TRANSFER_TYPE_MASK) != USB_TRANSFER_BULK ||
                !(d[USB_ENDPOINT_ADDRESS_OFFSET] & USB_ENDPOINT_NUMBER_MASK)) {
                continue;
            }
            uint16_t packet = ReadLe16(d + USB_ENDPOINT_PACKET_OFFSET) & USB_MAX_PACKET_MASK;
            if (!packet) {
                return false;
            }
            if ((d[USB_ENDPOINT_ADDRESS_OFFSET] & USB_ENDPOINT_IN_MASK) && !in) {
                in = d[USB_ENDPOINT_ADDRESS_OFFSET];
                inPacket = packet;
            } else if (!(d[USB_ENDPOINT_ADDRESS_OFFSET] & USB_ENDPOINT_IN_MASK) && !out) {
                out = d[USB_ENDPOINT_ADDRESS_OFFSET];
                outPacket = packet;
            }
        }
        if (in && out) {
            layout.dataAlt = block.alt;
            layout.epIn = in;
            layout.epOut = out;
            layout.inMaxPacket = inPacket;
            layout.outMaxPacket = outPacket;
            return true;
        }
    }
    return false;
}
}

// 定位活动配置范围，并保持描述符边界检查。
EcmParseResult
FindActiveConfiguration(const uint8_t* data, size_t size, uint8_t activeConfiguration, size_t& begin, size_t& end)
{
    for (size_t pos = 0; pos + USB_DESCRIPTOR_HEADER_SIZE <= size;) {
        uint8_t length = data[pos];
        if (length < USB_DESCRIPTOR_HEADER_SIZE || length > size - pos) {
            return EcmParseResult::INVALID;
        }
        if (data[pos + 1] == USB_CONFIG_DESCRIPTOR_TYPE) {
            if (length < USB_INTERFACE_DESCRIPTOR_SIZE) {
                return EcmParseResult::INVALID;
            }
            size_t total = ReadLe16(data + pos + USB_DESCRIPTOR_HEADER_SIZE);
            if (total < length || total > size - pos) {
                return EcmParseResult::INVALID;
            }
            if (data[pos + USB_CONFIGURATION_VALUE_OFFSET] == activeConfiguration) {
                begin = pos + length;
                end = pos + total;
                break;
            }
            pos += total;
        } else {
            pos += length;
        }
    }
    return EcmParseResult::VALID;
}

// 按接口描述符划分当前配置中的接口范围。
bool CollectConfigurationInterfaces(const uint8_t* data,
                                    size_t begin,
                                    size_t end,
                                    std::vector<InterfaceBlock>& interfaces)
{
    for (size_t pos = begin; pos < end; pos += data[pos]) {
        if (end - pos < USB_DESCRIPTOR_HEADER_SIZE || data[pos] < USB_DESCRIPTOR_HEADER_SIZE || data[pos] > end - pos) {
            return false;
        }
        if (data[pos + 1] == USB_INTERFACE_DESCRIPTOR_TYPE) {
            if (data[pos] < USB_INTERFACE_DESCRIPTOR_SIZE) {
                return false;
            }
            if (!interfaces.empty()) {
                interfaces.back().end = pos;
            }
            interfaces.push_back({pos,
                                  end,
                                  data[pos + USB_INTERFACE_NUMBER_OFFSET],
                                  data[pos + USB_INTERFACE_ALT_OFFSET],
                                  data[pos + USB_INTERFACE_CLASS_OFFSET],
                                  data[pos + USB_INTERFACE_SUBCLASS_OFFSET],
                                  data[pos + USB_INTERFACE_PROTOCOL_OFFSET]});
        }
    }
    return true;
}

// 按协议类别选取唯一的控制接口。
bool FindControlInterface(const std::vector<InterfaceBlock>& interfaces,
                          uint8_t subclass,
                          const InterfaceBlock*& control)
{
    for (const auto& block : interfaces) {
        if ((subclass == 0xff && block.deviceClass == 0xe0 && block.subclass == 1 && block.protocol == 3) ||
            (subclass != 0xff && block.deviceClass == 2 && block.subclass == subclass && block.protocol == 0)) {
            if (control && block.number != control->number) {
                return false;
            }
            if (!control) {
                control = &block;
            }
        }
    }
    return true;
}

EcmParseResult ParseEcmConfiguration(
    const uint8_t* data, size_t size, uint8_t activeConfiguration, bool highSpeed, EcmLayout& layout, uint8_t subclass)
{
    layout = {};
    if (!data || size < 2) {
        return EcmParseResult::INVALID;
    }
    size_t begin = size;
    size_t end = size;
    if (FindActiveConfiguration(data, size, activeConfiguration, begin, end) == EcmParseResult::INVALID) {
        return EcmParseResult::INVALID;
    }
    if (begin == size) {
        return EcmParseResult::NOT_ECM;
    }
    std::vector<InterfaceBlock> interfaces;
    if (!CollectConfigurationInterfaces(data, begin, end, interfaces)) {
        return EcmParseResult::INVALID;
    }
    const InterfaceBlock* control = nullptr;
    if (!FindControlInterface(interfaces, subclass, control)) {
        return EcmParseResult::INVALID;
    }
    if (!control) {
        return EcmParseResult::NOT_ECM;
    }
    layout.controlInterface = control->number;
    if (!ParseControl(data, *control, highSpeed, layout, subclass == 0xff) || !ParseData(data, interfaces, layout)) {
        return EcmParseResult::INVALID;
    }
    if (subclass == 0x0d && (!layout.hasNcmDescriptor || !layout.notifyEndpoint)) {
        return EcmParseResult::INVALID;
    }
    return EcmParseResult::VALID;
}

// 检查 NTB 除数、余数和 NDP 对齐值是否满足设备容量约束。
static bool IsValidNcmAlignment(uint16_t divisor, uint16_t remainder, uint16_t align, uint32_t limit)
{
    return divisor >= NCM_MIN_ALIGNMENT && !(divisor & (divisor - 1)) && divisor < limit && remainder < divisor &&
           align >= NCM_MIN_ALIGNMENT && !(align & (align - 1)) && align < limit;
}

// 将偏移推进到指定除数和余数对应的位置。
static uint32_t AlignNcmOffset(uint32_t value, uint32_t divisor, uint32_t remainder)
{
    return value + (remainder + divisor - value % divisor) % divisor;
}

// 分别计算 NDP 前置和后置布局，返回可容纳完整帧的最小接收容量。
static uint32_t MinimumNcmRxSize(uint32_t frameSize, uint16_t inDiv, uint16_t inRem, uint16_t inAlign)
{
    uint32_t ndpFirst =
        AlignNcmOffset(
            AlignNcmOffset(NCM_NTH16_SIZE, inAlign, 0) + NCM_SINGLE_NDP16_SIZE + ETHERNET_HEADER_SIZE, inDiv, inRem) -
        ETHERNET_HEADER_SIZE + frameSize;
    uint32_t frameEnd =
        AlignNcmOffset(NCM_NTH16_SIZE + ETHERNET_HEADER_SIZE, inDiv, inRem) - ETHERNET_HEADER_SIZE + frameSize;
    uint32_t ndpLast = AlignNcmOffset(frameEnd, inAlign, 0) + NCM_SINGLE_NDP16_SIZE;
    // 按设备提供的 NDP 索引定位帧，支持 NDP 位于数据之前或之后。
    uint32_t inMinimum = std::min(ndpFirst, ndpLast);
    return inMinimum;
}

bool ParseNcmParameters(const uint8_t* raw, size_t size, uint32_t frameSize, uint16_t outPacket, NcmParameters& params)
{
    if (!raw || size < NCM_PARAMETER_SIZE || ReadLe16(raw) < NCM_PARAMETER_SIZE ||
        !(ReadLe16(raw + NCM_PARAMETER_FORMATS_OFFSET) & 1) || frameSize <= ETHERNET_HEADER_SIZE || !outPacket) {
        return false;
    }
    auto read32 = [&](size_t off) {
        return static_cast<uint32_t>(ReadLe16(raw + off)) |
               (static_cast<uint32_t>(ReadLe16(raw + off + sizeof(uint16_t))) << (BITS_PER_BYTE * sizeof(uint16_t)));
    };
    uint32_t inMax = read32(NCM_PARAMETER_IN_MAX_OFFSET), outMax = read32(NCM_PARAMETER_OUT_MAX_OFFSET);
    // 设备声明的 NTB 小于 2048 字节时，按实际容量检查完整帧布局。
    // 布局使用设备声明上限，容量不足时返回协议错误。
    uint16_t inDiv = ReadLe16(raw + NCM_PARAMETER_IN_DIVISOR_OFFSET),
             inRem = ReadLe16(raw + NCM_PARAMETER_IN_REMAINDER_OFFSET),
             inAlign = ReadLe16(raw + NCM_PARAMETER_IN_ALIGNMENT_OFFSET);
    uint16_t outDiv = ReadLe16(raw + NCM_PARAMETER_OUT_DIVISOR_OFFSET),
             outRem = ReadLe16(raw + NCM_PARAMETER_OUT_REMAINDER_OFFSET),
             outAlign = ReadLe16(raw + NCM_PARAMETER_OUT_ALIGNMENT_OFFSET);
    if (!IsValidNcmAlignment(inDiv, inRem, inAlign, inMax) || !IsValidNcmAlignment(outDiv, outRem, outAlign, outMax)) {
        return false;
    }
    uint16_t count = ReadLe16(raw + NCM_PARAMETER_OUT_DATAGRAMS_OFFSET);
    count = count ? std::min<uint16_t>(count, NCM_DATAGRAM_LIMIT) : NCM_DATAGRAM_LIMIT;
    uint32_t inMinimum = MinimumNcmRxSize(frameSize, inDiv, inRem, inAlign);
    uint32_t outMinimum = AlignNcmOffset(AlignNcmOffset(NCM_NTH16_SIZE, outAlign, 0) + NCM_NDP16_HEADER_SIZE +
                                             NCM_NDP16_ENTRY_SIZE * (count + 1) + ETHERNET_HEADER_SIZE,
                                         outDiv,
                                         outRem) -
                          ETHERNET_HEADER_SIZE + frameSize;
    if (outMinimum % outPacket == 0 && outMinimum < outMax) {
        ++outMinimum;
    }
    if (inMinimum > std::min<uint32_t>(inMax, USB_CONFIGURATION_MAX_SIZE) ||
        outMinimum > std::min<uint32_t>(outMax, USB_CONFIGURATION_MAX_SIZE)) {
        return false;
    }
    params.deviceInMaxSize = inMax;
    params.rxMaxSize = std::max(inMinimum, std::min<uint32_t>(inMax, NCM_DEFAULT_WORK_CAPACITY));
    params.txMaxSize = std::max(outMinimum, std::min<uint32_t>(outMax, NCM_DEFAULT_WORK_CAPACITY));
    params.deviceOutMaxSize = outMax;
    params.outDivisor = outDiv;
    params.outRemainder = outRem;
    params.outAlignment = outAlign;
    params.maxDatagrams = count;
    params.outPacket = outPacket;
    return true;
}

bool DecodeEcmMacString(const uint8_t* descriptor, size_t size, uint8_t mac[6])
{
    if (!descriptor || !mac || size < 26 || descriptor[0] != 26 || descriptor[1] != 3) {
        return false;
    }
    uint8_t decoded[6] = {};
    for (size_t i = 0; i < 12; ++i) {
        uint8_t ch = descriptor[2 + i * 2];
        if (descriptor[3 + i * 2]) {
            return false;
        }
        int digit = ch >= '0' && ch <= '9' ?
                        ch - '0' :
                        (ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : (ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1));
        if (digit < 0) {
            return false;
        }
        decoded[i / 2] = static_cast<uint8_t>((decoded[i / 2] << 4) | digit);
    }
    std::copy(decoded, decoded + 6, mac);
    return true;
}

int EcmNotificationParser::Consume(const uint8_t* data, size_t size)
{
    if (!data) {
        return -1;
    }
    size_t offset = std::min(size, remainingSpeedBytes_);
    remainingSpeedBytes_ -= offset;
    int state = -1;
    while (size - offset >= CDC_NOTIFICATION_HEADER_SIZE) {
        const auto* header = data + offset;
        // 从所选功能的通知端点读取消息，并解析其中的通知类型与状态。
        if (header[CDC_NOTIFY_REQUEST_OFFSET] != CDC_NOTIFY_REQUEST_TYPE) {
            break;
        }
        uint16_t length = ReadLe16(header + CDC_NOTIFY_LENGTH_OFFSET);
        offset += CDC_NOTIFICATION_HEADER_SIZE;
        if (header[CDC_NOTIFY_TYPE_OFFSET] == CDC_NOTIFY_CONNECTION && length == 0) {
            state = ReadLe16(header + CDC_NOTIFY_VALUE_OFFSET) ? 1 : 0;
        } else if (header[CDC_NOTIFY_TYPE_OFFSET] == CDC_NOTIFY_SPEED && length == CDC_SPEED_PAYLOAD_SIZE) {
            size_t consumed = std::min<size_t>(CDC_SPEED_PAYLOAD_SIZE, size - offset);
            remainingSpeedBytes_ = CDC_SPEED_PAYLOAD_SIZE - consumed;
            offset += consumed;
        } else {
            break;
        }
    }
    return state;
}

}
}
}
}
}
