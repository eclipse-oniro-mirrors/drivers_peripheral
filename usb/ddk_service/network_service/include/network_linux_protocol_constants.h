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


#ifndef NETWORK_LINUX_PROTOCOL_CONSTANTS_H
#define NETWORK_LINUX_PROTOCOL_CONSTANTS_H
#include <cstdint>

// USB、CDC 和 RNDIS 线上字段、容量及时间预算。
constexpr uint32_t ETHERNET_HEADER_SIZE = 14;
constexpr uint32_t USB_CONFIGURATION_MAX_SIZE = 65535;
constexpr uint8_t USB_DESCRIPTOR_HEADER_SIZE = 2;
constexpr uint8_t USB_INTERFACE_DESCRIPTOR_SIZE = 9;
constexpr uint8_t USB_ENDPOINT_DESCRIPTOR_SIZE = 7;
constexpr uint8_t USB_ENDPOINT_DESCRIPTOR_TYPE = 5;
constexpr uint8_t USB_INTERFACE_DESCRIPTOR_TYPE = 4;
constexpr uint8_t USB_CONFIG_DESCRIPTOR_TYPE = 2;
constexpr uint8_t USB_ENDPOINT_IN_MASK = 0x80;
constexpr uint8_t USB_ENDPOINT_NUMBER_MASK = 0x0f;
constexpr uint8_t USB_TRANSFER_TYPE_MASK = 3;
constexpr uint8_t USB_TRANSFER_BULK = 2;
constexpr uint8_t USB_TRANSFER_INTERRUPT = 3;
constexpr uint16_t USB_MAX_PACKET_MASK = 0x7ff;
constexpr uint16_t CDC_MULTICAST_COUNT_MASK = 0x7fff;
constexpr uint16_t CDC_MULTICAST_IMPERFECT_MASK = 0x8000;
constexpr uint8_t CDC_NOTIFICATION_HEADER_SIZE = 8;
constexpr uint8_t CDC_NOTIFY_REQUEST_TYPE = 0xa1;
constexpr uint8_t CDC_NOTIFY_CONNECTION = 0;
constexpr uint8_t CDC_NOTIFY_SPEED = 0x2a;
constexpr uint8_t CDC_SPEED_PAYLOAD_SIZE = 8;
constexpr uint32_t USB_HIGH_SPEED_MBPS = 480;
constexpr uint32_t USB_SUPER_SPEED_MBPS = 5000;
constexpr uint32_t RNDIS_FULL_SPEED_RX_CAPACITY = 16384;
constexpr uint32_t RNDIS_RESPONSE_CAPACITY = 1024;
constexpr uint32_t RNDIS_PACKET_HEADER_SIZE = 44;
constexpr uint32_t RNDIS_PACKET_DATA_OFFSET = 36;
constexpr uint32_t RNDIS_INITIALIZE_SIZE = 24;
constexpr uint32_t RNDIS_QUERY_HEADER_SIZE = 28;
constexpr uint32_t RNDIS_COMMON_HEADER_SIZE = 8;
constexpr uint32_t RNDIS_REQUEST_HEADER_SIZE = 12;
constexpr uint32_t RNDIS_STATUS_HEADER_SIZE = 16;
constexpr uint32_t RNDIS_INITIALIZE_CMPLT_SIZE = 52;
constexpr uint32_t RNDIS_QUERY_CMPLT_SIZE = 24;
constexpr uint32_t RNDIS_INDICATE_HEADER_SIZE = 20;
constexpr uint32_t RNDIS_MESSAGE_LENGTH_OFFSET = 4;
constexpr uint32_t RNDIS_REQUEST_ID_OFFSET = 8;
constexpr uint32_t RNDIS_STATUS_OFFSET = 12;
constexpr uint32_t RNDIS_OID_OFFSET = 12;
constexpr uint32_t RNDIS_INFO_LENGTH_OFFSET = 16;
constexpr uint32_t RNDIS_INFO_OFFSET_OFFSET = 20;
constexpr uint32_t RNDIS_MESSAGE_PACKET = 1;
constexpr uint32_t RNDIS_MESSAGE_INITIALIZE = 2;
constexpr uint32_t RNDIS_MESSAGE_HALT = 3;
constexpr uint32_t RNDIS_MESSAGE_QUERY = 4;
constexpr uint32_t RNDIS_MESSAGE_INDICATE = 7;
constexpr uint32_t RNDIS_MESSAGE_KEEPALIVE = 8;
constexpr uint32_t RNDIS_INITIALIZE_CMPLT = 0x80000002;
constexpr uint32_t RNDIS_QUERY_CMPLT = 0x80000004;
constexpr uint32_t RNDIS_KEEPALIVE_CMPLT = 0x80000008;
constexpr uint32_t RNDIS_STATUS_NOT_SUPPORTED = 0xc00000bb;
constexpr uint32_t RNDIS_STATUS_INVALID_LENGTH = 0xc0010014;
constexpr uint32_t RNDIS_STATUS_INVALID_DATA = 0xc0010015;
constexpr uint32_t RNDIS_STATUS_INVALID_PARAMETER = 0xc000000d;
constexpr uint32_t RNDIS_STATUS_MEDIA_CONNECTED = 0x4001000b;
constexpr uint32_t RNDIS_STATUS_MEDIA_DISCONNECTED = 0x4001000c;
constexpr uint32_t RNDIS_OID_MAXIMUM_FRAME_SIZE = 0x00010106;
constexpr uint32_t RNDIS_OID_MULTICAST_CAPACITY = 0x01010104;
constexpr uint32_t RNDIS_OID_CURRENT_ADDRESS = 0x01010102;
constexpr uint32_t RNDIS_OID_MEDIA_STATUS = 0x00010114;
constexpr uint32_t RNDIS_COMMAND_TIMEOUT_SECONDS = 10;
constexpr uint32_t RNDIS_TRANSFER_TIMEOUT_SECONDS = 3;
constexpr uint32_t RNDIS_CLOSE_TIMEOUT_SECONDS = 12;
constexpr uint32_t RNDIS_RESPONSE_TIMEOUT_MS = 10000;
constexpr uint32_t NCM_PARAMETER_SIZE = 28;
constexpr uint8_t NCM_CAP_PACKET_FILTER = 0x01;
constexpr uint8_t NCM_CAP_NETWORK_ADDRESS = 0x02;
constexpr uint8_t NCM_CAP_MAX_DATAGRAM_SIZE = 0x08;
constexpr uint8_t NCM_CAP_CRC_MODE = 0x10;
constexpr uint8_t NCM_GET_NTB_PARAMETERS = 0x80;
constexpr uint8_t NCM_GET_NET_ADDRESS = 0x81;
constexpr uint8_t NCM_SET_NET_ADDRESS = 0x82;
constexpr uint8_t NCM_SET_NTB_FORMAT = 0x84;
constexpr uint8_t NCM_SET_NTB_INPUT_SIZE = 0x86;
constexpr uint8_t NCM_GET_MAX_DATAGRAM_SIZE = 0x87;
constexpr uint8_t NCM_SET_MAX_DATAGRAM_SIZE = 0x88;
constexpr uint8_t NCM_SET_CRC_MODE = 0x8a;

constexpr uint8_t USB_CDC_DATA_CLASS = 0x0a;
constexpr uint8_t CDC_UNION_SUBTYPE = 0x06;
constexpr uint8_t CDC_NCM_SUBTYPE = 0x1a;
constexpr uint8_t CDC_ETHERNET_SUBTYPE = 0x0f;
constexpr uint8_t CDC_UNION_MIN_SIZE = 5;
constexpr uint8_t CDC_FUNCTION_HEADER_SIZE = 3;
constexpr uint8_t USB_INTERRUPT_MIN_PACKET = 8;
constexpr uint8_t USB_HIGH_SPEED_MAX_INTERVAL = 16;
constexpr uint8_t CDC_CONTROL_INDEX_OFFSET = 3;
constexpr uint8_t CDC_UNION_DATA_INDEX_OFFSET = 4;
constexpr uint8_t CDC_ETHERNET_STATISTICS_OFFSET = 4;
constexpr uint8_t CDC_ETHERNET_FRAME_SIZE_OFFSET = 8;
constexpr uint8_t CDC_ETHERNET_MULTICAST_OFFSET = 10;
constexpr uint8_t CDC_NCM_CAPABILITIES_OFFSET = 5;
constexpr uint8_t USB_ENDPOINT_ADDRESS_OFFSET = 2;
constexpr uint8_t USB_ENDPOINT_ATTRIBUTES_OFFSET = 3;
constexpr uint8_t USB_ENDPOINT_PACKET_OFFSET = 4;
constexpr uint8_t USB_ENDPOINT_INTERVAL_OFFSET = 6;
constexpr uint8_t USB_INTERFACE_NUMBER_OFFSET = 2;
constexpr uint8_t USB_INTERFACE_ALT_OFFSET = 3;
constexpr uint8_t USB_INTERFACE_CLASS_OFFSET = 5;
constexpr uint8_t USB_INTERFACE_SUBCLASS_OFFSET = 6;
constexpr uint8_t USB_INTERFACE_PROTOCOL_OFFSET = 7;
constexpr uint8_t USB_INTERFACE_ENDPOINT_COUNT_OFFSET = 4;
constexpr uint8_t USB_CONFIGURATION_VALUE_OFFSET = 5;
constexpr uint8_t NCM_PARAMETER_FORMATS_OFFSET = 2;
constexpr uint8_t NCM_PARAMETER_IN_MAX_OFFSET = 4;
constexpr uint8_t NCM_PARAMETER_IN_DIVISOR_OFFSET = 8;
constexpr uint8_t NCM_PARAMETER_IN_REMAINDER_OFFSET = 10;
constexpr uint8_t NCM_PARAMETER_IN_ALIGNMENT_OFFSET = 12;
constexpr uint8_t NCM_PARAMETER_OUT_MAX_OFFSET = 16;
constexpr uint8_t NCM_PARAMETER_OUT_DIVISOR_OFFSET = 20;
constexpr uint8_t NCM_PARAMETER_OUT_REMAINDER_OFFSET = 22;
constexpr uint8_t NCM_PARAMETER_OUT_ALIGNMENT_OFFSET = 24;
constexpr uint8_t NCM_PARAMETER_OUT_DATAGRAMS_OFFSET = 26;
constexpr uint8_t NCM_NTH16_SIZE = 12;
constexpr uint8_t NCM_NDP16_HEADER_SIZE = 8;
constexpr uint8_t NCM_NDP16_ENTRY_SIZE = 4;
constexpr uint8_t NCM_SINGLE_NDP16_SIZE = 16;
constexpr uint16_t NCM_MIN_ALIGNMENT = 4;
constexpr uint16_t NCM_DATAGRAM_LIMIT = 40;
constexpr uint32_t NCM_DEFAULT_WORK_CAPACITY = 16384;
constexpr uint32_t RNDIS_INIT_MAJOR_VERSION_OFFSET = 16;
constexpr uint32_t RNDIS_INIT_MINOR_VERSION_OFFSET = 20;
constexpr uint32_t RNDIS_INIT_DEVICE_FLAGS_OFFSET = 24;
constexpr uint32_t RNDIS_INIT_MEDIUM_OFFSET = 28;
constexpr uint32_t RNDIS_INIT_MAX_PACKETS_OFFSET = 32;
constexpr uint32_t RNDIS_INIT_MAX_TRANSFER_OFFSET = 36;
constexpr uint32_t RNDIS_INIT_AF_OFFSET_OFFSET = 44;
constexpr uint32_t RNDIS_INIT_AF_SIZE_OFFSET = 48;
constexpr uint32_t RNDIS_FULL_SPEED_TX_SLOTS = 4;
constexpr uint32_t RNDIS_HIGH_SPEED_TX_BUDGET = 91080;
constexpr uint32_t RNDIS_SUPER_SPEED_TX_BUDGET = 455400;
constexpr uint32_t RNDIS_MULTICAST_LIMIT = 64;

constexpr uint8_t CDC_NOTIFY_REQUEST_OFFSET = 0;
constexpr uint8_t CDC_NOTIFY_TYPE_OFFSET = 1;
constexpr uint8_t CDC_NOTIFY_VALUE_OFFSET = 2;
constexpr uint8_t CDC_NOTIFY_LENGTH_OFFSET = 6;
constexpr uint32_t DEVICE_LINK_DISCONNECTED = 0;
constexpr uint32_t DEVICE_LINK_CONNECTED = 1;
constexpr uint32_t DEVICE_MONITOR_FAILED = 1;
constexpr uint32_t TX_TERMINATION_PADDING = 0;
constexpr uint32_t TX_TERMINATION_ZLP = 1;
constexpr uint32_t RNDIS_MEDIA_CONNECTED = 0;
constexpr uint32_t RNDIS_MEDIA_DISCONNECTED = 1;
constexpr uint32_t BITS_PER_BYTE = 8;
#endif
