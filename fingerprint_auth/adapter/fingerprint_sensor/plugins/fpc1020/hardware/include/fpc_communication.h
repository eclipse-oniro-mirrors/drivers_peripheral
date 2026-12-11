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

#ifndef FPC_COMMUNICATION_H
#define FPC_COMMUNICATION_H

#include <stdint.h>

#include "fpc_define.h"

#ifdef __cplusplus
extern "C" {
#endif

int InitConnection(const char *devPath, int baudRate, uint8_t srcDeviceId, uint8_t dstDeviceId);
int CloseConnection(void);
int FpcGetSerialHandle(void);
int RunTestConnection(void);
int RunSetParam(int paramIndex, int paramValue);
int RunGetParam(int paramIndex, int *paramValue);
int RunGetDeviceInfo(char *devInfo);
int RunGetImage(void);
int RunFingerDetect(int *detectResult);
int RunAdjustSensor(void);
int RunUpImage(int type, uint8_t *data, int *imgWidth, int *imgHeight);
int ConvertImage(int type, const uint8_t *dataIn, int widthIn, int heightIn,
    uint8_t *dataOut, int widthOut, int heightOut);
int NormalizeContrast(uint8_t *data, int width, int height);

#ifdef __cplusplus
}
#endif

#endif // FPC_COMMUNICATION_H
