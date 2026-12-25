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

#ifndef FPC_DEFINE_H
#define FPC_DEFINE_H

#include <stdint.h>

/* FPC1020 sensor native image dimensions */
#define FPC1020_IMG_WIDTH (188)
#define FPC1020_IMG_HEIGHT (188)

/* Output buffer dimensions after 2x upscaling */
#define FPC_IMG_MAX_WIDTH (256)
#define FPC_IMG_MAX_HEIGHT (360)

/* Connection / open error codes */
#define CONNECTION_SUCCESS 0
#define CONNECTION_FAIL 1
#define ERR_COM_OPEN_FAIL 2
#define ERR_USB_OPEN_FAIL 3

/* Packet prefix codes */
#define CMD_PREFIX_CODE 0xAA55
#define CMD_DATA_PREFIX_CODE 0xA55A
#define RCM_PREFIX_CODE 0x55AA
#define RCM_DATA_PREFIX_CODE 0x5AA5

/* System commands */
#define CMD_TEST_CONNECTION 0x0001
#define CMD_SET_PARAM 0x0002
#define CMD_GET_PARAM 0x0003
#define CMD_GET_DEVICE_INFO 0x0004

/* Sensor commands */
#define CMD_GET_IMAGE 0x0020
#define CMD_FINGER_DETECT 0x0021
#define CMD_UP_IMAGE 0x0022
#define CMD_ADJUST_SENSOR 0x0025

/* Cryptor command (referenced by CheckReceive / GetErrorMsg) */
#define CMD_ENCRYPTED_AES_COMMAND_ERROR 0x331D
#define CMD_ENCRYPTED_AES_COMMAND 0x331F

/* Parameter index for RunSetParam / RunGetParam */
#define DP_DEVICE_ID 0
#define DP_SECURITY_LEVEL 1
#define DP_DUP_CHECK 2
#define DP_BAUDRATE 3
#define DP_AUTO_LEARN 4
#define DP_DEV_PASS 5

/* Result / error codes */
#define ERR_SUCCESS 0
#define ERR_FAIL 1
#define ERR_CONNECTION 2
#define ERR_VERIFY 0x10
#define ERR_IDENTIFY 0x11
#define ERR_TMPL_EMPTY 0x12
#define ERR_TMPL_NOT_EMPTY 0x13
#define ERR_ALL_TMPL_EMPTY 0x14
#define ERR_EMPTY_ID_NOEXIST 0x15
#define ERR_BROKEN_ID_NOEXIST 0x16
#define ERR_INVALID_TMPL_DATA 0x17
#define ERR_DUPLICATION_ID 0x18
#define ERR_BAD_QUALITY 0x19
#define ERR_MERGE_FAIL 0x1A
#define ERR_NOT_AUTHORIZED 0x1B
#define ERR_MEMORY 0x1C
#define ERR_INVALID_TMPL_NO 0x1D
#define ERR_INVALID_PARAM 0x22
#define ERR_GEN_COUNT 0x25
#define ERR_INVALID_BUFFER_ID 0x26
#define ERR_INVALID_OPERATION_MODE 0x27
#define ERR_FP_NOT_DETECTED 0x28
#define ERR_INPUT_CORRECT_FP 0x30
#define ERR_MOVE_FINGER 0x31
#define ERR_LEAK_TEMPLATE_INFO 0x32
#define ERR_CRYPT_KEY_ERROR 0xF3

/* FPC1020 operational constants */
enum {
    FPC_DEFAULT_SRC_DEVICE_ID = 0,
    FPC_DEFAULT_DST_DEVICE_ID = 0,
    /* Vendor protocol: Image Type 0 = full image (242x266), 1 = quarter (121x133). */
    FPC_UP_IMAGE_TYPE_FULL = 0,
    FPC_IMAGE_CONVERT_MIRROR = 0,
    FPC_IMAGE_CONVERT_UPSCALE_2X = 1,
    FPC_IMAGE_CONVERT_FULL = 2,
    FPC_IMAGE_UPSCALE_FACTOR = 2,
    FPC_FINGER_NOT_DETECTED = 0,
    FPC_FINGER_DETECTED = 1,
    FPC_INVALID_SERIAL_HANDLE = -1,
};

enum {
    FPC_UINT8_BYTE_MASK = 0xFF,
    FPC_BITS_PER_BYTE = 8,
};

static inline uint16_t FpcMakeWord(uint8_t low, uint8_t high)
{
    return (uint16_t)((uint16_t)low | ((uint16_t)high << FPC_BITS_PER_BYTE));
}

static inline uint8_t FpcLoByte(uint16_t value)
{
    return (uint8_t)(value & FPC_UINT8_BYTE_MASK);
}

static inline uint8_t FpcHiByte(uint16_t value)
{
    return (uint8_t)(value >> FPC_BITS_PER_BYTE);
}

#endif // FPC_DEFINE_H
