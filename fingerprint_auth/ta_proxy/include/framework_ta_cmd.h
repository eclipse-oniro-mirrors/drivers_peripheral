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

#ifndef FRAMEWORK_TA_CMD_H
#define FRAMEWORK_TA_CMD_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    TA_CMD_INIT = 100,
    TA_CMD_DESTROY = 101,
    TA_CMD_GET_EXECUTOR_INFO = 102,
    TA_CMD_ON_REGISTER = 103,
    TA_CMD_BEGIN_ENROLL = 104,
    TA_CMD_END_ENROLL = 105,
    TA_CMD_BEGIN_AUTH = 106,
    TA_CMD_END_AUTH = 107,
    TA_CMD_BEGIN_IDENTIFY = 108,
    TA_CMD_END_IDENTIFY = 109,
    TA_CMD_DELETE = 110,
    TA_CMD_SET_CACHED_TEMPLATES = 111,
    TA_CMD_SEND_COMMAND = 112,
    TA_CMD_MAX
} TaCmd;

#ifdef __cplusplus
}
#endif

#endif // FRAMEWORK_TA_CMD_H
