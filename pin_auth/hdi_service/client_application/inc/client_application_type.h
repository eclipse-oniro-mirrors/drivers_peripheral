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

#ifndef PIN_CLIENT_APPLICATION_TYPE_H
#define PIN_CLIENT_APPLICATION_TYPE_H

#include <chrono>
#include <condition_variable>
#include <iostream>

namespace OHOS {
namespace UserIam {
namespace PinAuth {
constexpr uint32_t USERIAM_TEE_SEC_PACKAGE_DATA_MAX_LEN = 2048;
constexpr uint32_t DEFAULT_TIME_OUT_MS = 50;
constexpr uint8_t PACKAGE_DATA_HEADER = 0xF1;
constexpr uint8_t INVALID_PACKAGE_DATA_HEADER = 0x00;
constexpr uint8_t PACKAGE_DATA_END = 0xF2;
constexpr uint8_t UINT8_DATA_MASK = 0xFF;
constexpr uint32_t UINT8_LEN = 1;
constexpr uint32_t UINT16_LEN = 2;
constexpr uint32_t UINT8_BITS_COUNT = 8;
constexpr uint32_t MAX_IN_PACKAGE = 8192;

enum INODE_INTERACTION_COMMAND {
    CMD_ENROLL_PIN     = 0x0101,
    CMD_GENERATE_ALGOPARAMETER    = 0x0102,
    CMD_AUTH_ALLINONE     = 0x0103,
    CMD_AUTH_PIN      = 0x0104,
    CMD_QUERYPIN_INFO          = 0x0106,
    CMD_DELETE_TEMPLATE    = 0x0107,
    CMD_GET_ALLINONE_EXECUTORINFO        = 0x0108,
    CMD_GET_COLLECTOREXECUTORINFO         = 0x0109,
    CMD_GET_VERIFIEREXECUTORINFO        = 0x010A,
    CMD_SET_ALLINONEFWKPARAM                = 0x010B,
    CMD_WRITE_ANTIBRUTEINFO            = 0x010C,
    CMD_SET_COLLECTORFWKPARAM      = 0x010D,
    CMD_COLLECT     = 0x010E,
    CMD_CANCEL_COLLECT        = 0x010F,
    CMD_SEND_MESSAGETOCOLLECTOR            = 0x0110,
    CMD_SET_VERIFIERFWKPARAM       = 0x0111,
    CMD_AUTH_VERIFIER      = 0x0112,
    CMD_CANCEL_VERIFIERAUTH       = 0x0113,
    CMD_SEND_MESSAGETOVERIFIER      = 0x0114,
    CMD_SET_DATATOCOLLECTOR       = 0x0115,
    CMD_ABANDON_PIN       = 0x0116,
    CMD_RESTART_LOCKOUT_DURATION       = 0x0117,
    CMD_DO_INIT = 0x0118,
    CMD_DO_CLOSE = 0x0119,
};

enum SEC_EXCHANGE_NODE_ID {
    SEC_EXCHANGE_NODE_TTY = 0,
    SEC_EXCHANGE_NODE_INTERRUPT,
    SEC_EXCHANGE_NODE_WAKEUP,
    SEC_EXCHANGE_NODE_RESET
};

enum CHIP_STATUS {
    CHIP_STATUS_IDLE = 0,
    CHIP_STATUS_BUSY,
};

enum CA_SEC_PACKAGE_DATA_ELEMENT_INDEX {
    MAGIC_HEADER_INDEX = 0,
    MASK_INDEX         = MAGIC_HEADER_INDEX + UINT8_LEN,
    CMD_INDEX          = MASK_INDEX + UINT8_LEN,
    DATA_LENGTH_INDEX  = CMD_INDEX + UINT16_LEN,
    DATA_PTR_INDEX     = DATA_LENGTH_INDEX + UINT16_LEN,
};
} // namespace PinAuth
} // namespace UserIam
} // namespace OHOS
#endif // PIN_CLIENT_APPLICATION_TYPE_H