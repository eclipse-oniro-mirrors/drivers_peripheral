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
#include <unistd.h>
#include <pthread.h>

#include "fpc_communication.h"
#include "fpc_command.h"
#include "fpc_serial_control.h"
#include "fpc_uart.h"
#include "securec.h"
#include "fingerprint_log.h"

#undef LOG_TAG
#define LOG_TAG "FPC1020_SENSOR"

static int g_serialHandle = FPC_INVALID_SERIAL_HANDLE;
static uint8_t g_srcDeviceId = FPC_DEFAULT_SRC_DEVICE_ID;
static uint8_t g_dstDeviceId = FPC_DEFAULT_DST_DEVICE_ID;
static pthread_mutex_t g_commMutex = PTHREAD_MUTEX_INITIALIZER;

int FpcGetSerialHandle(void)
{
    return g_serialHandle;
}

int RunTestConnection(void)
{
    pthread_mutex_lock(&g_commMutex);
    LOG_INFO("RunTestConnection enter, serialHandle=%" LOG_PUBLIC "d, srcDevId=%" LOG_PUBLIC "u, "
        "dstDevId=%" LOG_PUBLIC "u", g_serialHandle, g_srcDeviceId, g_dstDeviceId);
    InitCmdPacket(CMD_TEST_CONNECTION, g_srcDeviceId, g_dstDeviceId, NULL, 0);
    if (!SerialSendPacket(g_serialHandle, CMD_TEST_CONNECTION, g_srcDeviceId, g_dstDeviceId)) {
        LOG_ERROR("RunTestConnection SerialSendPacket failed, serialHandle=%" LOG_PUBLIC "d", g_serialHandle);
        pthread_mutex_unlock(&g_commMutex);
        return ERR_CONNECTION;
    }
    int ret = g_rcmPacket->retCode;
    LOG_INFO("RunTestConnection done, ret=%" LOG_PUBLIC "d", ret);
    pthread_mutex_unlock(&g_commMutex);
    return ret;
}

int RunSetParam(int paramIndex, int paramValue)
{
    pthread_mutex_lock(&g_commMutex);
    uint8_t paramData[SET_PARAM_PAYLOAD_SIZE];
    paramData[0] = (uint8_t)paramIndex;
    if (memcpy_s(&paramData[1], PARAM_VALUE_BYTE_SIZE, &paramValue, PARAM_VALUE_BYTE_SIZE) != EOK) {
        LOG_ERROR("RunSetParam memcpy_s failed");
        pthread_mutex_unlock(&g_commMutex);
        return ERR_INVALID_PARAM;
    }
    InitCmdPacket(CMD_SET_PARAM, g_srcDeviceId, g_dstDeviceId, paramData, SET_PARAM_PAYLOAD_SIZE);
    if (!SerialSendPacket(g_serialHandle, CMD_SET_PARAM, g_srcDeviceId, g_dstDeviceId)) {
        pthread_mutex_unlock(&g_commMutex);
        return ERR_CONNECTION;
    }
    int ret = g_rcmPacket->retCode;
    pthread_mutex_unlock(&g_commMutex);
    return ret;
}

int RunGetParam(int paramIndex, int *paramValue)
{
    if (paramValue == NULL) {
        return ERR_INVALID_PARAM;
    }
    pthread_mutex_lock(&g_commMutex);
    uint8_t indexByte = (uint8_t)paramIndex;
    InitCmdPacket(CMD_GET_PARAM, g_srcDeviceId, g_dstDeviceId, &indexByte, SINGLE_BYTE_PARAM_SIZE);
    if (!SerialSendPacket(g_serialHandle, CMD_GET_PARAM, g_srcDeviceId, g_dstDeviceId)) {
        pthread_mutex_unlock(&g_commMutex);
        return ERR_CONNECTION;
    }
    if (g_rcmPacket->retCode != ERR_SUCCESS) {
        int ret = g_rcmPacket->retCode;
        pthread_mutex_unlock(&g_commMutex);
        return ret;
    }
    if (memcpy_s(paramValue, PARAM_VALUE_BYTE_SIZE, g_rcmPacket->data, PARAM_VALUE_BYTE_SIZE) != EOK) {
        LOG_ERROR("RunGetParam memcpy_s failed");
        pthread_mutex_unlock(&g_commMutex);
        return ERR_INVALID_PARAM;
    }
    pthread_mutex_unlock(&g_commMutex);
    return ERR_SUCCESS;
}

static bool RunCommandNoParam(uint16_t cmd)
{
    InitCmdPacket(cmd, g_srcDeviceId, g_dstDeviceId, NULL, 0);
    return SerialSendPacket(g_serialHandle, cmd, g_srcDeviceId, g_dstDeviceId);
}

int RunGetDeviceInfo(char *devInfo)
{
    pthread_mutex_lock(&g_commMutex);
    if (!RunCommandNoParam(CMD_GET_DEVICE_INFO)) {
        pthread_mutex_unlock(&g_commMutex);
        return ERR_CONNECTION;
    }
    if (g_rcmPacket->retCode != ERR_SUCCESS) {
        int ret = g_rcmPacket->retCode;
        pthread_mutex_unlock(&g_commMutex);
        return ret;
    }
    uint16_t devInfoLen = FpcMakeWord(g_rcmPacket->data[DEVICE_INFO_LEN_INDEX],
        g_rcmPacket->data[DEVICE_INFO_LEN_INDEX + 1]);
    if (!SerialReceiveDataPacket(g_serialHandle, CMD_GET_DEVICE_INFO, g_srcDeviceId, g_dstDeviceId)) {
        pthread_mutex_unlock(&g_commMutex);
        return ERR_CONNECTION;
    }
    if (g_rcmPacket->retCode != ERR_SUCCESS) {
        int ret = g_rcmPacket->retCode;
        pthread_mutex_unlock(&g_commMutex);
        return ret;
    }
    if (devInfoLen > sizeof(g_rcmPacket->data)) {
        LOG_ERROR("RunGetDeviceInfo devInfoLen too large");
        pthread_mutex_unlock(&g_commMutex);
        return ERR_INVALID_PARAM;
    }
    if (memcpy_s(devInfo, devInfoLen, g_rcmPacket->data, devInfoLen) != EOK) {
        LOG_ERROR("RunGetDeviceInfo memcpy_s failed");
        pthread_mutex_unlock(&g_commMutex);
        return ERR_INVALID_PARAM;
    }
    pthread_mutex_unlock(&g_commMutex);
    return ERR_SUCCESS;
}

int RunGetImage(void)
{
    pthread_mutex_lock(&g_commMutex);
    if (!RunCommandNoParam(CMD_GET_IMAGE)) {
        pthread_mutex_unlock(&g_commMutex);
        return ERR_CONNECTION;
    }
    int ret = g_rcmPacket->retCode;
    pthread_mutex_unlock(&g_commMutex);
    return ret;
}

int RunFingerDetect(int *detectResult)
{
    if (detectResult == NULL) {
        return ERR_INVALID_PARAM;
    }
    pthread_mutex_lock(&g_commMutex);
    if (!RunCommandNoParam(CMD_FINGER_DETECT)) {
        pthread_mutex_unlock(&g_commMutex);
        return ERR_CONNECTION;
    }
    if (g_rcmPacket->retCode != ERR_SUCCESS) {
        int ret = g_rcmPacket->retCode;
        pthread_mutex_unlock(&g_commMutex);
        return ret;
    }
    *detectResult = g_rcmPacket->data[FINGER_DETECT_RESULT_INDEX];
    pthread_mutex_unlock(&g_commMutex);
    return ERR_SUCCESS;
}

int RunAdjustSensor(void)
{
    pthread_mutex_lock(&g_commMutex);
    if (!RunCommandNoParam(CMD_ADJUST_SENSOR)) {
        pthread_mutex_unlock(&g_commMutex);
        return ERR_CONNECTION;
    }
    int ret = g_rcmPacket->retCode;
    pthread_mutex_unlock(&g_commMutex);
    return ret;
}

int RunUpImage(int type, uint8_t *fpData, int *imgWidth, int *imgHeight)
{
    if (fpData == NULL || imgWidth == NULL || imgHeight == NULL) {
        LOG_ERROR("RunUpImage null param");
        return ERR_INVALID_PARAM;
    }

    pthread_mutex_lock(&g_commMutex);
    uint8_t typeByte = (uint8_t)type;
    InitCmdPacket(CMD_UP_IMAGE, g_srcDeviceId, g_dstDeviceId, &typeByte, SINGLE_BYTE_PARAM_SIZE);
    if (!SerialSendPacket(g_serialHandle, CMD_UP_IMAGE, g_srcDeviceId, g_dstDeviceId)) {
        pthread_mutex_unlock(&g_commMutex);
        return ERR_CONNECTION;
    }
    if (g_rcmPacket->retCode != ERR_SUCCESS) {
        int ret = g_rcmPacket->retCode;
        pthread_mutex_unlock(&g_commMutex);
        return ret;
    }

    int width = FpcMakeWord(g_rcmPacket->data[IMAGE_DIM_WIDTH_INDEX],
        g_rcmPacket->data[IMAGE_DIM_WIDTH_INDEX + 1]);
    int height = FpcMakeWord(g_rcmPacket->data[IMAGE_DIM_HEIGHT_INDEX],
        g_rcmPacket->data[IMAGE_DIM_HEIGHT_INDEX + 1]);
    if (width <= 0 || height <= 0) {
        LOG_ERROR("RunUpImage invalid image dimensions");
        pthread_mutex_unlock(&g_commMutex);
        return ERR_INVALID_PARAM;
    }
    if ((uint64_t)width * height > (uint64_t)FPC_IMG_MAX_WIDTH * FPC_IMG_MAX_HEIGHT) {
        LOG_ERROR("RunUpImage image too large");
        pthread_mutex_unlock(&g_commMutex);
        return ERR_INVALID_PARAM;
    }
    int size = width * height;
    int packetCount = size / UP_IMAGE_DATA_UNIT_SIZE;
    int remainder = size % UP_IMAGE_DATA_UNIT_SIZE;

    for (int i = 0; i < packetCount; i++) {
        if (!SerialReceiveDataPacket(g_serialHandle, CMD_UP_IMAGE, g_srcDeviceId, g_dstDeviceId)) {
            pthread_mutex_unlock(&g_commMutex);
            return ERR_CONNECTION;
        }
        if (g_rcmPacket->retCode != ERR_SUCCESS) {
            int ret = g_rcmPacket->retCode;
            pthread_mutex_unlock(&g_commMutex);
            return ret;
        }
        if (memcpy_s(&fpData[i * UP_IMAGE_DATA_UNIT_SIZE], UP_IMAGE_DATA_UNIT_SIZE,
            &g_rcmPacket->data[RCM_IMAGE_PAYLOAD_OFFSET], UP_IMAGE_DATA_UNIT_SIZE) != EOK) {
            LOG_ERROR("RunUpImage memcpy_s failed in packet loop");
            pthread_mutex_unlock(&g_commMutex);
            return ERR_INVALID_PARAM;
        }
    }

    if (remainder > 0) {
        if (!SerialReceiveDataPacket(g_serialHandle, CMD_UP_IMAGE, g_srcDeviceId, g_dstDeviceId)) {
            pthread_mutex_unlock(&g_commMutex);
            return ERR_CONNECTION;
        }
        if (g_rcmPacket->retCode != ERR_SUCCESS) {
            int ret = g_rcmPacket->retCode;
            pthread_mutex_unlock(&g_commMutex);
            return ret;
        }
        if (memcpy_s(&fpData[packetCount * UP_IMAGE_DATA_UNIT_SIZE], UP_IMAGE_DATA_UNIT_SIZE,
            &g_rcmPacket->data[RCM_IMAGE_PAYLOAD_OFFSET], remainder) != EOK) {
            LOG_ERROR("RunUpImage memcpy_s failed in remainder");
            pthread_mutex_unlock(&g_commMutex);
            return ERR_INVALID_PARAM;
        }
    }

    *imgWidth = width;
    *imgHeight = height;
    pthread_mutex_unlock(&g_commMutex);
    return ERR_SUCCESS;
}

/*
 * Image conversion:
 *   type == 0 (FPC_IMAGE_CONVERT_MIRROR):    mirror copy into output buffer
 *   type == 1 (FPC_IMAGE_CONVERT_UPSCALE_2X): 2x upscale + vertical mirror
 *   type == 2 (FPC_IMAGE_CONVERT_FULL):      full-resolution center + vertical mirror
 */
int ConvertImage(int type, const uint8_t *dataIn, int widthIn, int heightIn,
    uint8_t *dataOut, int widthOut, int heightOut)
{
    if (dataIn == NULL || dataOut == NULL) {
        return ERR_FAIL;
    }

    if (type == FPC_IMAGE_CONVERT_MIRROR) {
        int outRow = 0;
        for (int inRow = 0; inRow < heightIn; inRow++) {
            if (outRow >= heightOut) {
                break;
            }
            int copyWidth = (widthIn < widthOut) ? widthIn : widthOut;
            if (memcpy_s(&dataOut[widthOut * (heightOut - 1 - outRow)], copyWidth,
                &dataIn[inRow * widthIn], copyWidth) != EOK) {
                return ERR_FAIL;
            }
            outRow += 1;
        }
    } else if (type == FPC_IMAGE_CONVERT_UPSCALE_2X) {
        int outRow = 0;
        for (int inRow = 0; inRow < heightIn; inRow++) {
            if ((outRow + 1) >= heightOut) {
                break;
            }
            for (int col = 0; col < widthIn; col++) {
                int outCol = col * FPC_IMAGE_UPSCALE_FACTOR;
                if (outCol + FPC_IMAGE_UPSCALE_FACTOR > widthOut) {
                    break;
                }
                uint8_t pixel = dataIn[inRow * widthIn + col];
                int topRow = heightOut - 1 - outRow;
                int bottomRow = topRow - 1;
                dataOut[widthOut * topRow + outCol] = pixel;
                dataOut[widthOut * topRow + outCol + 1] = pixel;
                dataOut[widthOut * bottomRow + outCol] = pixel;
                dataOut[widthOut * bottomRow + outCol + 1] = pixel;
            }
            outRow += FPC_IMAGE_UPSCALE_FACTOR;
        }
    } else if (type == FPC_IMAGE_CONVERT_FULL) {
        int copyWidth = (widthIn < widthOut) ? widthIn : widthOut;
        int copyHeight = (heightIn < heightOut) ? heightIn : heightOut;
        int xOff = (widthOut - copyWidth) / 2;
        int yOff = (heightOut - copyHeight) / 2;
        for (int inRow = 0; inRow < copyHeight; inRow++) {
            int dstRow = heightOut - 1 - (yOff + inRow);
            if (memcpy_s(&dataOut[dstRow * widthOut + xOff], (size_t)(widthOut - xOff),
                &dataIn[inRow * widthIn], (size_t)copyWidth) != EOK) {
                return ERR_FAIL;
            }
        }
    } else {
        return ERR_FAIL;
    }

    return ERR_SUCCESS;
}

/*
 * FPC1020 modules may return an image with a very narrow grayscale range
 * (e.g. 148..171) inside a larger frame padded with 0xFF. VF_Process() fails
 * on such low-contrast input. Stretch the 2%..98% percentile range to 0..255.
 */
int NormalizeContrast(uint8_t *data, int width, int height)
{
    if (data == NULL || width <= 0 || height <= 0) {
        return ERR_INVALID_PARAM;
    }
    size_t total = (size_t)width * (size_t)height;
    uint32_t hist[256] = {0};
    for (size_t i = 0; i < total; i++) {
        hist[data[i]]++;
    }
    size_t lowCount = total * 2 / 100;
    size_t highCount = total * 98 / 100;
    int lo = 0;
    int hi = 255;
    size_t acc = 0;
    for (int i = 0; i < 256; i++) {
        acc += hist[i];
        if (acc >= lowCount) {
            lo = i;
            break;
        }
    }
    acc = 0;
    for (int i = 0; i < 256; i++) {
        acc += hist[i];
        if (acc >= highCount) {
            hi = i;
            break;
        }
    }
    if (hi <= lo) {
        return ERR_SUCCESS;
    }
    int range = hi - lo;
    for (size_t i = 0; i < total; i++) {
        int v = ((int)data[i] - lo) * 255 / range;
        if (v < 0) {
            v = 0;
        } else if (v > 255) {
            v = 255;
        }
        data[i] = (uint8_t)v;
    }
    return ERR_SUCCESS;
}

int InitConnection(const char *devPath, int baudRate, uint8_t srcDeviceId, uint8_t dstDeviceId)
{
    /*
    LOG_INFO("InitConnection enter, devPath=%" LOG_PUBLIC "s, baudRate=%" LOG_PUBLIC "d, "
        "srcDevId=%" LOG_PUBLIC "u, dstDevId=%" LOG_PUBLIC "u",
        devPath == NULL ? "(null)" : devPath, baudRate, srcDeviceId, dstDeviceId);
    */

    pthread_mutex_lock(&g_commMutex);
    g_srcDeviceId = srcDeviceId;
    g_dstDeviceId = dstDeviceId;
    if (g_serialHandle != FPC_INVALID_SERIAL_HANDLE) {
        LOG_INFO("InitConnection close old handle=%" LOG_PUBLIC "d", g_serialHandle);
        UartClose(g_serialHandle);
        g_serialHandle = FPC_INVALID_SERIAL_HANDLE;
    }
    if (!SerialOpen(&g_serialHandle, devPath, (unsigned int)baudRate)) {
        LOG_ERROR("InitConnection SerialOpen failed, devPath=%" LOG_PUBLIC "s, baudRate=%" LOG_PUBLIC "d",
            devPath, baudRate);
        pthread_mutex_unlock(&g_commMutex);
        return ERR_COM_OPEN_FAIL;
    }
    //LOG_INFO("InitConnection success, devPath=%" LOG_PUBLIC "s, serialHandle=%" LOG_PUBLIC "d", devPath, g_serialHandle);
    pthread_mutex_unlock(&g_commMutex);
    return CONNECTION_SUCCESS;
}

int CloseConnection(void)
{
    pthread_mutex_lock(&g_commMutex);
    if (g_serialHandle != FPC_INVALID_SERIAL_HANDLE) {
        UartClose(g_serialHandle);
        g_serialHandle = FPC_INVALID_SERIAL_HANDLE;
    }
    pthread_mutex_unlock(&g_commMutex);
    return CONNECTION_SUCCESS;
}
