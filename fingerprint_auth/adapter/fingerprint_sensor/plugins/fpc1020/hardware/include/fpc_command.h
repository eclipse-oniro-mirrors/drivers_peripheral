/*
 * Copyright (c) 2024-2026 Huawei Device Co., Ltd.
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

#ifndef FPC_COMMAND_H
#define FPC_COMMAND_H

#include <stdbool.h>
#include <stdint.h>

#include "fpc_define.h"

enum {
    COMM_TIMEOUT_MS = 5000,
    PACKET_BUFFER_SIZE = 1024 * 64,
    PACKET_CHECKSUM_SIZE = 2,
    CMD_DATA_PACKET_HEADER_SIZE = 8,
    CMD_DATA_PACKET_FRAME_OVERHEAD = 10,
    RCM_DATA_PACKET_HEADER_SIZE = 8,
    RCM_DATA_PACKET_FRAME_OVERHEAD = 10,
    PARAM_VALUE_BYTE_SIZE = 4,
    SET_PARAM_PAYLOAD_SIZE = 5,
    SINGLE_BYTE_PARAM_SIZE = 1,
    IMAGE_DIM_WIDTH_INDEX = 0,
    IMAGE_DIM_HEIGHT_INDEX = 2,
    RCM_IMAGE_PAYLOAD_OFFSET = 2,
    FINGER_DETECT_RESULT_INDEX = 0,
    DEVICE_INFO_LEN_INDEX = 0,
    UP_IMAGE_DATA_UNIT_SIZE = 496,
};

typedef struct {
    uint16_t prefix;
    uint8_t srcDeviceId;
    uint8_t dstDeviceId;
    uint16_t cmdCode;
    uint16_t dataLen;
    uint8_t data[16];
    uint16_t checkSum;
} __attribute__((packed)) CmdPacket;

typedef struct {
    uint16_t prefix;
    uint8_t srcDeviceId;
    uint8_t dstDeviceId;
    uint16_t cmdCode;
    uint16_t dataLen;
    uint16_t retCode;
    uint8_t data[14];
    uint16_t checkSum;
} __attribute__((packed)) RcmPacket;

#define CMD_PACKET_LEN (sizeof(CmdPacket))
#define DATA_PACKET_LEN (sizeof(RcmPacket))

extern uint8_t g_packet[PACKET_BUFFER_SIZE];
extern uint32_t g_packetSize;
extern CmdPacket *g_cmdPacket;
extern RcmPacket *g_rcmPacket;

#ifdef __cplusplus
extern "C" {
#endif

bool CheckReceive(uint8_t *packet, uint32_t packetLen, uint16_t prefix, uint16_t cmdCode);
void InitCmdPacket(uint16_t cmdCode, uint8_t srcDeviceId, uint8_t dstDeviceId,
    uint8_t *data, uint16_t dataLen);
void InitCmdDataPacket(uint16_t cmdCode, uint8_t srcDeviceId, uint8_t dstDeviceId,
    uint8_t *data, uint16_t dataLen);
const char *GetErrorMsg(unsigned int errorCode);

#ifdef __cplusplus
}
#endif

#endif // FPC_COMMAND_H
