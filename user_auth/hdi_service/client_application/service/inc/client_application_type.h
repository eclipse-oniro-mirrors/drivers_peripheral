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
#ifndef USER_AUTH_CLIENT_APPLICATION_TYPE_H
#define USER_AUTH_CLIENT_APPLICATION_TYPE_H

#include <iostream>
#include <condition_variable>
#include <chrono>

namespace OHOS {
namespace HDI {
namespace UserAuth {

constexpr uint32_t HANDLE_SHAKE_MASK = 0;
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
    CMD_GET_ATTRIBUTE_EXECUTORMSG = 0x0101,     // GetAttributeExecutorMsg
    CMD_QUERY_CREDENTIAL = 0x0102,              // QueryCredential
    CMD_GENERATE_SOLUTION = 0x0103,             // GenerateSolution
    CMD_DESTORY_CONTEXTBYID = 0x0104,           // DestoryContextbyId
    CMD_IDENTIFY = 0x0105,                      // Identify
    CMD_UPDATE_IDENTIFY = 0x0106,               // UpdateIdentify
    CMD_OPEN_EDITSESSION = 0x0107,              // OpenEditSession
    CMD_CLOSE_EDITSESSION = 0x0108,             // CloseEditSession
    CMD_BREAKOFF_COAUTHSCHEDULE = 0x0109,       // BreakOffCoauthSchedule
    CMD_UPDATE_CREDENTIAL = 0x010A,             // UpdateCredentialFunc
    CMD_ADD_CREDENTIAL = 0x010B,                // AddCredentialFunc
    CMD_DELETE_CREDENTIAL = 0x010C,             // DeleteCredentialFunc
    CMD_GET_USERINFO = 0x010D,                  // GetUserInfoFunc
    CMD_GET_PUBKEY = 0x010E,                    // GetPubKey
    CMD_UNREGISTER_EXECUTOR = 0x010F,           // UnRegisterExecutor
    CMD_QUERY_ALLEXTUSERINFO = 0x0110,          // QueryAllExtUserInfoFunc
    CMD_DELE_USERINFO = 0x0111,                 // DeleteUserInfo
    CMD_SET_LOCALUDID = 0x0112,                 // SetLocalUdid
    CMD_GET_AVAILABLESTATUS = 0x0113,           // GetAvailableStatusFunc
    CMD_GET_ENROLLEDSTATE = 0x0114,             // DoGetEnrolledStateFunc
    CMD_CHECK_REUSEUNLOCKRESULT = 0x0115,       // CheckReuseUnlockResultFunc
    CMD_GENERATE_SCHEDULE = 0x0116,             // GenerateScheduleFunc
    CMD_GENERATE_AUTHRESULT = 0x0117,           // GenerateAuthResultFunc
    CMD_SET_GLOBALCONFIGPARAM = 0x0118,         // SetGlobalConfigParamFunc
    CMD_QUERY_CREDENTIALBYID = 0x0119,          // QueryCredentialByIdFunc
    CMD_GET_SCHEDULETYPE = 0x011A,              // GetScheduleType
    CMD_VERIFY_USERAUTH = 0x011B,               // VerifyUserAuth
    CMD_UPDATE_ABANDONRESULTFUNC = 0x011C,      // UpdateAbandonResultFunc
    CMD_CLEAR_UNAVAILABLECREDENTIALFUNC = 0x011D, // ClearUnavailableCredentialFunc
    CMD_GET_SIGNED_EXECUTOR_INFO =  0x011E,     // DoGetSignedExecutorInfo
    CMD_ADD_EXECUTOR =  0x011F,                 // DoAddExecutor
    CMD_DELETE_USER =  0x0120,                  // DoDeleteUser
    CMD_BEGIN_ENROLLMENT =  0x0121,             // DoBeginEnrollment
    CMD_GET_VALID_SOLUTION =  0x0122,           // DoGetValidSolution
    CMD_UPDATE_AUTHENTICATION_RESULT =  0x0123, // DoUpdateAuthenticationResult
    CMD_DO_INIT =  0x0124,                      // DoInit
    CMD_DO_CLOSE =  0x0125,                     // DoClose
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

typedef struct CaSecPackage {
    /**
    * Data for send.
    */
    uint8_t data[USERIAM_TEE_SEC_PACKAGE_DATA_MAX_LEN] = {0};

    /**
    * Index for Data.
    */
    uint32_t index = 0;

    /**
    * The cmd id used for interaction.
    */
    uint16_t cmd = 0;

    /**
    * Protocol header, always be PACKAGE_DATA_HEADER.
    */
    uint8_t magicHeader = 0;

    /**
    * Packet mask, Incremental by package order.
    */
    uint8_t mask = 0;

    /**
    * Length of data, little-endian, Low byte storage at low address.
    */
    uint16_t dataLength = 0;

    /**
    * XOR from 0 and MagicHeader to the valid content in the Data area.
    */
    uint8_t checkSum = 0;

    /**
    * Data tail, always be PACKAGE_DATA_END.
    */
    uint8_t magicTail = 0;
} SecPackage;

typedef struct ClientApplicationNodeTaskInfo {
    SecPackage* inPak;
    SecPackage* outPak;
    std::condition_variable* cvToNodify;
    bool taskIsValid;
    std::chrono::steady_clock::time_point timeOutTimePoint;
} CaNodeTaskInfo;

typedef struct ClientApplicationUartAttribute {
    int32_t baudrate;
    int32_t databits;
    int32_t stopbits;
    int32_t parity;
    int32_t flow_ctrl;
} CaUartAttribute;
} // namespace UserAuth
} // namespace HDI
} // namespace OHOS
#endif // USER_AUTH_CLIENT_APPLICATION_TYPE_H
