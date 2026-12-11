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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>

#include "fpc_define.h"
#include "fpc_command.h"
#include "securec.h"
#include "fingerprint_log.h"

#undef LOG_TAG
#define LOG_TAG "FPC1020_SENSOR"

uint32_t g_packetSize = 0;
uint8_t g_packet[PACKET_BUFFER_SIZE];
CmdPacket *g_cmdPacket = (CmdPacket *)g_packet;
RcmPacket *g_rcmPacket = (RcmPacket *)g_packet;

bool CheckReceive(uint8_t *packet, uint32_t packetLen, uint16_t prefix, uint16_t cmdCode)
{
    RcmPacket *rcmPacket = (RcmPacket *)packet;
    uint16_t checkSum;
    uint16_t calcCheckSum;

    if (packetLen < PACKET_CHECKSUM_SIZE) {
        LOG_ERROR("CheckReceive packetLen too small=%" LOG_PUBLIC "u", packetLen);
        return false;
    }

    if (prefix != rcmPacket->prefix) {
        LOG_ERROR("CheckReceive prefix mismatch, expect=0x%04X, got=0x%04X", prefix, rcmPacket->prefix);
        return false;
    }

    checkSum = FpcMakeWord(packet[packetLen - PACKET_CHECKSUM_SIZE],
        packet[packetLen - PACKET_CHECKSUM_SIZE + 1]);
    calcCheckSum = 0;
    for (uint32_t i = 0; i < packetLen - PACKET_CHECKSUM_SIZE; i++) {
        calcCheckSum = calcCheckSum + packet[i];
    }

    if (checkSum != calcCheckSum) {
        LOG_ERROR("CheckReceive checksum mismatch, expect=0x%04X, calc=0x%04X", checkSum, calcCheckSum);
        return false;
    }

    if ((cmdCode != rcmPacket->cmdCode) && (rcmPacket->cmdCode != CMD_ENCRYPTED_AES_COMMAND_ERROR)) {
        LOG_ERROR("CheckReceive cmdCode mismatch, expect=0x%04X, got=0x%04X", cmdCode, rcmPacket->cmdCode);
        return false;
    }

    return true;
}

void InitCmdPacket(uint16_t cmdCode, uint8_t srcDeviceId, uint8_t dstDeviceId,
    uint8_t *data, uint16_t dataLen)
{
    uint16_t checkSum = 0;

    //LOG_INFO("InitCmdPacket enter, cmd=0x%04X, srcDevId=%" LOG_PUBLIC "u, dstDevId=%" LOG_PUBLIC "u, "
    //    "dataLen=%" LOG_PUBLIC "u", cmdCode, srcDeviceId, dstDeviceId, dataLen);

    g_cmdPacket->prefix = CMD_PREFIX_CODE;
    g_cmdPacket->srcDeviceId = srcDeviceId;
    g_cmdPacket->dstDeviceId = dstDeviceId;
    g_cmdPacket->cmdCode = cmdCode;
    g_cmdPacket->dataLen = dataLen;

    if (dataLen != 0) {
        if (dataLen > sizeof(g_cmdPacket->data)) {
            LOG_ERROR("InitCmdPacket dataLen too large=%" LOG_PUBLIC "u", dataLen);
            return;
        }
        if (memcpy_s(g_cmdPacket->data, sizeof(g_cmdPacket->data), data, dataLen) != EOK) {
            LOG_ERROR("InitCmdPacket memcpy_s failed");
            return;
        }
    }

    for (size_t i = 0; i < sizeof(CmdPacket) - PACKET_CHECKSUM_SIZE; i++) {
        checkSum = checkSum + g_packet[i];
    }

    g_cmdPacket->checkSum = checkSum;
    g_packetSize = sizeof(CmdPacket);
    //LOG_INFO("InitCmdPacket done, packetSize=%" LOG_PUBLIC "u, checkSum=0x%04X", g_packetSize, checkSum);
}

void InitCmdDataPacket(uint16_t cmdCode, uint8_t srcDeviceId, uint8_t dstDeviceId,
    uint8_t *data, uint16_t dataLen)
{
    if (dataLen > PACKET_BUFFER_SIZE - CMD_DATA_PACKET_FRAME_OVERHEAD) {
        return;
    }
    uint16_t checkSum = 0;

    g_cmdPacket->prefix = CMD_DATA_PREFIX_CODE;
    g_cmdPacket->srcDeviceId = srcDeviceId;
    g_cmdPacket->dstDeviceId = dstDeviceId;
    g_cmdPacket->cmdCode = cmdCode;
    g_cmdPacket->dataLen = dataLen;

    if (memcpy_s(&g_cmdPacket->data[0], dataLen, data, dataLen) != EOK) {
        LOG_ERROR("InitCmdDataPacket memcpy_s failed");
        return;
    }

    for (uint16_t i = 0; i < (dataLen + CMD_DATA_PACKET_HEADER_SIZE); i++) {
        checkSum = checkSum + g_packet[i];
    }

    g_packet[dataLen + CMD_DATA_PACKET_HEADER_SIZE] = FpcLoByte(checkSum);
    g_packet[dataLen + CMD_DATA_PACKET_HEADER_SIZE + 1] = FpcHiByte(checkSum);
    g_packetSize = dataLen + CMD_DATA_PACKET_FRAME_OVERHEAD;
}

typedef struct {
    uint8_t code;
    const char *message;
} ErrorMessageEntry;

static const ErrorMessageEntry ERROR_MESSAGE_TABLE[] = {
    { ERR_SUCCESS, "Success" },
    { ERR_VERIFY, "Verify NG" },
    { ERR_IDENTIFY, "Identify NG" },
    { ERR_EMPTY_ID_NOEXIST, "Empty Template no Exist" },
    { ERR_BROKEN_ID_NOEXIST, "Broken Template no Exist" },
    { ERR_TMPL_NOT_EMPTY, "Template of this ID Already Exist" },
    { ERR_TMPL_EMPTY, "This Template is Already Empty" },
    { ERR_INVALID_TMPL_NO, "Invalid Template No" },
    { ERR_ALL_TMPL_EMPTY, "All Templates are Empty" },
    { ERR_INVALID_TMPL_DATA, "Invalid Template Data" },
    { ERR_DUPLICATION_ID, "Duplicated ID : " },
    { ERR_BAD_QUALITY, "Bad Quality Image" },
    { ERR_MERGE_FAIL, "Merge failed" },
    { ERR_NOT_AUTHORIZED, "Device not authorized." },
    { ERR_MEMORY, "Memory Error " },
    { ERR_INVALID_PARAM, "Invalid Parameter" },
    { ERR_GEN_COUNT, "Generation Count is invalid" },
    { ERR_INVALID_BUFFER_ID, "Ram Buffer ID is invalid." },
    { ERR_INVALID_OPERATION_MODE, "Invalid Operation Mode!" },
    { ERR_FP_NOT_DETECTED, "Finger is not detected." },
    { ERR_INPUT_CORRECT_FP, "Finger rolled too much" },
    { ERR_MOVE_FINGER, "Press other side of finger" },
    { ERR_LEAK_TEMPLATE_INFO, "Template Information Leak" },
    { ERR_CRYPT_KEY_ERROR, "AES Crypt Key is incorrect" },
};

static const char *GetDefaultErrorMsg(void)
{
    if ((g_rcmPacket->cmdCode == CMD_ENCRYPTED_AES_COMMAND_ERROR) ||
        (g_rcmPacket->cmdCode == CMD_ENCRYPTED_AES_COMMAND)) {
        return "AES Crypt Key is incorrect";
    }
    return "Please check error code";
}

const char *GetErrorMsg(unsigned int errorCode)
{
    uint8_t code = FpcLoByte((uint16_t)errorCode);
    for (size_t i = 0; i < sizeof(ERROR_MESSAGE_TABLE) / sizeof(ERROR_MESSAGE_TABLE[0]); i++) {
        if (ERROR_MESSAGE_TABLE[i].code == code) {
            return ERROR_MESSAGE_TABLE[i].message;
        }
    }
    return GetDefaultErrorMsg();
}
