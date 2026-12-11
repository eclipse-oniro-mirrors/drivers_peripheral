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
#endif /* __cplusplus */

typedef enum {
    TA_CMD_INIT = 0,
    TA_CMD_DESTROY,
    TA_CMD_GET_EXECUTOR_INFO,
    TA_CMD_ON_REGISTER,
    TA_CMD_BEGIN_ENROLL,
    TA_CMD_END_ENROLL,
    TA_CMD_BEGIN_AUTH,
    TA_CMD_END_AUTH,
    TA_CMD_BEGIN_IDENTIFY,
    TA_CMD_END_IDENTIFY,
    TA_CMD_DELETE,
    TA_CMD_SET_CACHED_TEMPLATES,
    TA_CMD_SEND_COMMAND,
    TA_CMD_MAX
} TaCmd;

#ifdef __cplusplus
}
#endif /* __cplusplus */
#endif /* FRAMEWORK_TA_CMD_H */
