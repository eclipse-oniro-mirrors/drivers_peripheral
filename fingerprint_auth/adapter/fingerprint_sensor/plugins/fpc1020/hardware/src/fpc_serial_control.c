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

#include "fpc_define.h"
#include "fpc_command.h"
#include "fpc_serial_control.h"
#include "fpc_uart.h"
#include "fingerprint_log.h"

#undef LOG_TAG
#define LOG_TAG "FPC1020_SENSOR"

enum {
    TEST_CONNECTION_TIMEOUT_MS = 2000,
    ADJUST_SENSOR_TIMEOUT_MS = 30000,
    SERIAL_READ_INTERVAL_MS = 100,
    ACK_RECEIVE_MAX_RETRY = 3,
};

static bool SerialReadDataN(int serialHandle, unsigned char *data, int len, unsigned int timeOut);

bool SerialOpen(int *serialHandle, const char *serialName, unsigned int baudRate)
{
    int ret;
    int fd;

    //LOG_INFO("SerialOpen enter, serialName=%" LOG_PUBLIC "s, baudRate=%" LOG_PUBLIC "u", serialName == NULL ? "(null)" : serialName, baudRate);
    if ((serialHandle == NULL) || (serialName == NULL) || (baudRate == 0)) {
        //LOG_ERROR("SerialOpen invalid param, serialHandle=%" LOG_PUBLIC "p, serialName=%" LOG_PUBLIC "p, "
        //    "baudRate=%" LOG_PUBLIC "u", serialHandle, serialName, baudRate);
        return false;
    }

    ret = UartOpen((char *)serialName);
    if (ret < 0) {
        //LOG_ERROR("SerialOpen UartOpen failed, ret=%" LOG_PUBLIC "d", ret);
        return false;
    }
    fd = ret;

    ret = UartSetConfig(fd, baudRate, UART_DATA_BITS_8, UART_PARITY_NONE, UART_STOP_BITS_1);
    if (ret < 0) {
        LOG_ERROR("SerialOpen UartSetConfig failed, ret=%" LOG_PUBLIC "d", ret);
        UartClose(fd);
        return false;
    }

    UartFlush(fd);
    *serialHandle = fd;
    LOG_INFO("SerialOpen success, serialName=%" LOG_PUBLIC "s, fd=%" LOG_PUBLIC "d", serialName, fd);
    return true;
}

bool SerialClose(int serialHandle)
{
    UartClose(serialHandle);
    return true;
}

bool SerialSendPacket(int serialHandle, unsigned short cmd, unsigned char srcDevId,
    unsigned char dstDevId)
{
    int ret;

    //LOG_INFO("SerialSendPacket enter, fd=%" LOG_PUBLIC "d, cmd=0x%04X, srcDevId=%" LOG_PUBLIC "u, "
    //    "dstDevId=%" LOG_PUBLIC "u, packetSize=%" LOG_PUBLIC "u",
    //    serialHandle, cmd, srcDevId, dstDevId, g_packetSize);
    ret = UartWrite(serialHandle, (unsigned char *)g_packet, g_packetSize);
    if ((ret < 0) || (ret != (int)g_packetSize)) {
        LOG_ERROR("SerialSendPacket UartWrite failed, ret=%" LOG_PUBLIC "d, packetSize=%" LOG_PUBLIC "u", ret, g_packetSize);
        return false;
    }

    return SerialReceiveAck(serialHandle, cmd, srcDevId, dstDevId);
}

bool SerialReceiveAck(int serialHandle, unsigned short cmd, unsigned char srcDevId,
    unsigned char dstDevId)
{
    unsigned int timeOut = COMM_TIMEOUT_MS;
    (void)dstDevId;

    if (cmd == CMD_TEST_CONNECTION) {
        timeOut = TEST_CONNECTION_TIMEOUT_MS;
    } else if (cmd == CMD_ADJUST_SENSOR) {
        timeOut = ADJUST_SENSOR_TIMEOUT_MS;
    }
    //LOG_INFO("SerialReceiveAck enter, fd=%" LOG_PUBLIC "d, cmd=0x%04X, srcDevId=%" LOG_PUBLIC "u, "
    //    "timeOut=%" LOG_PUBLIC "u", serialHandle, cmd, srcDevId, timeOut);

    for (int retry = 0; retry < ACK_RECEIVE_MAX_RETRY; ++retry) {
        if (!SerialReadDataN(serialHandle, g_packet, sizeof(RcmPacket), timeOut)) {
            //LOG_ERROR("SerialReceiveAck SerialReadDataN failed, retry=%" LOG_PUBLIC "d, " "expectLen=%" LOG_PUBLIC "u", retry, (unsigned int)sizeof(RcmPacket));
            return false;
        }
        g_packetSize = sizeof(RcmPacket);
        if (!CheckReceive(g_packet, sizeof(RcmPacket), RCM_PREFIX_CODE, cmd)) {
            //LOG_ERROR("SerialReceiveAck CheckReceive failed, retry=%" LOG_PUBLIC "d, "
            //    "rcmPrefix=0x%04X, rcmCmd=0x%04X, rcmRet=%" LOG_PUBLIC "u",
            //    retry, g_rcmPacket->prefix, g_rcmPacket->cmdCode, g_rcmPacket->retCode);
            return false;
        }
        if (g_cmdPacket->dstDeviceId == srcDevId) {
            //LOG_INFO("SerialReceiveAck success, cmd=0x%04X, rcmRet=%" LOG_PUBLIC "u", cmd, g_rcmPacket->retCode);
            return true;
        }
        //LOG_WARN("SerialReceiveAck dstDeviceId mismatch, expect=%" LOG_PUBLIC "u, got=%" LOG_PUBLIC "u, retry=%" LOG_PUBLIC "d", srcDevId, g_cmdPacket->dstDeviceId, retry);
        /* Device ID mismatch — discard this packet and wait for the next valid one. */
    }

    //LOG_ERROR("SerialReceiveAck exceeded max retries=%" LOG_PUBLIC "d", ACK_RECEIVE_MAX_RETRY);
    return false;
}

bool SerialReceiveDataAck(int serialHandle, unsigned short cmd, unsigned char srcDevId,
    unsigned char dstDevId)
{
    unsigned int timeOut = COMM_TIMEOUT_MS;

    //LOG_INFO("SerialReceiveDataAck enter, fd=%" LOG_PUBLIC "d, cmd=0x%04X, timeOut=%" LOG_PUBLIC "u", serialHandle, cmd, timeOut);
    if (!SerialReadDataN(serialHandle, g_packet, RCM_DATA_PACKET_HEADER_SIZE, timeOut)) {
        LOG_ERROR("SerialReceiveDataAck read header failed, headerSize=%" LOG_PUBLIC "u", (unsigned int)RCM_DATA_PACKET_HEADER_SIZE);
        return false;
    }

    if (g_rcmPacket->dataLen > PACKET_BUFFER_SIZE - RCM_DATA_PACKET_HEADER_SIZE - PACKET_CHECKSUM_SIZE) {
        LOG_ERROR("SerialReceiveDataAck dataLen too large: %" LOG_PUBLIC "u", g_rcmPacket->dataLen);
        return false;
    }

    if (!SerialReadDataN(serialHandle, g_packet + RCM_DATA_PACKET_HEADER_SIZE,
        g_rcmPacket->dataLen + PACKET_CHECKSUM_SIZE, timeOut)) {
        LOG_ERROR("SerialReceiveDataAck read payload failed, dataLen=%" LOG_PUBLIC "u", g_rcmPacket->dataLen);
        return false;
    }

    bool ok = CheckReceive(g_packet, g_rcmPacket->dataLen + RCM_DATA_PACKET_FRAME_OVERHEAD,
        RCM_DATA_PREFIX_CODE, cmd);
    if (!ok) {
        LOG_ERROR("SerialReceiveDataAck CheckReceive failed, cmd=0x%04X, dataLen=%" LOG_PUBLIC "u", cmd, g_rcmPacket->dataLen);
    }
    return ok;
}

bool SerialSendDataPacket(int serialHandle, unsigned short cmd, unsigned char srcDevId,
    unsigned char dstDevId)
{
    int ret;

    ret = UartWrite(serialHandle, (unsigned char *)g_packet, g_packetSize);
    if ((ret < 0) || (ret != (int)g_packetSize)) {
        return false;
    }

    return SerialReceiveDataAck(serialHandle, cmd, srcDevId, dstDevId);
}

bool SerialReceiveDataPacket(int serialHandle, unsigned short cmd, unsigned char srcDevId,
    unsigned char dstDevId)
{
    return SerialReceiveDataAck(serialHandle, cmd, srcDevId, dstDevId);
}

bool SerialReadDataN(int serialHandle, unsigned char *data, int len, unsigned int timeOut)
{
    int ret;

    ret = UartRead(serialHandle, &data[0], len, timeOut, SERIAL_READ_INTERVAL_MS);
    if ((ret < 0) || (ret != len)) {
        //LOG_ERROR("SerialReadDataN failed, fd=%" LOG_PUBLIC "d, ret=%" LOG_PUBLIC "d, " "expectLen=%" LOG_PUBLIC "d, timeOut=%" LOG_PUBLIC "u", serialHandle, ret, len, timeOut);
        return false;
    }

    return true;
}
