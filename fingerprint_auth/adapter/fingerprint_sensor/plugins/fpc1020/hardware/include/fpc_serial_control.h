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

#ifndef FPC_SERIAL_CONTROL_H
#define FPC_SERIAL_CONTROL_H

#include <stdbool.h>

#include "fpc_define.h"
#include "fpc_command.h"

#ifdef __cplusplus
extern "C" {
#endif

bool SerialOpen(int *serialHandle, const char *serialName, unsigned int baudRate);
bool SerialClose(int serialHandle);
bool SerialSendPacket(int serialHandle, unsigned short cmd, unsigned char srcDevId,
    unsigned char dstDevId);
bool SerialReceiveAck(int serialHandle, unsigned short cmd, unsigned char srcDevId,
    unsigned char dstDevId);
bool SerialReceiveDataAck(int serialHandle, unsigned short cmd, unsigned char srcDevId,
    unsigned char dstDevId);
bool SerialSendDataPacket(int serialHandle, unsigned short cmd, unsigned char srcDevId,
    unsigned char dstDevId);
bool SerialReceiveDataPacket(int serialHandle, unsigned short cmd, unsigned char srcDevId,
    unsigned char dstDevId);

#ifdef __cplusplus
}
#endif

#endif // FPC_SERIAL_CONTROL_H
