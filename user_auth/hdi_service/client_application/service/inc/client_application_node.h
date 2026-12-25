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
#ifndef USER_AUTH_CLIENT_APPLICATION_NODE_H
#define USER_AUTH_CLIENT_APPLICATION_NODE_H

#include <cstdint>
#include "defines.h"
namespace OHOS {
namespace HDI {
namespace UserAuth {

ResultCode TeeInit();
void TeeClose();
ResultCode TeeInitForHats();
ResultCode ClientApplicationNodeWriteAndRead(uint16_t cmd, uint8_t *inbuffer,
    uint32_t len, uint8_t *outbuffer, uint32_t *outlen);
}
}
}
#endif // USER_AUTH_CLIENT_APPLICATION_NODE_H
