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

#include "mock_trust_channel.h"

namespace OHOS::HDI::FaceAuth {

// Build a TA success reply for the given command (default mock behaviour).
std::vector<uint8_t> BuildTaSuccessReply(uint32_t cmd)
{
    std::vector<uint8_t> buf(DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel parcel;
    DataParcelInit(&parcel, buf.data(), buf.size());
    DataParcelWriteInt32(&parcel, RESULT_SUCCESS);
    if (cmd == TA_CMD_GET_EXECUTOR_INFO) {
        DataParcelWriteUint32(&parcel, ESL2);
        DataParcelWriteUint32(&parcel, ACL3);
        static const uint8_t pubKey[] = {0x01, 0x02, 0x03, 0x04};
        DataParcelWriteUint8Vector(&parcel, pubKey, sizeof(pubKey));
    } else if (cmd == TA_CMD_BEGIN_ENROLL || cmd == TA_CMD_END_ENROLL || cmd == TA_CMD_BEGIN_AUTH ||
        cmd == TA_CMD_END_AUTH || cmd == TA_CMD_BEGIN_IDENTIFY || cmd == TA_CMD_END_IDENTIFY ||
        cmd == TA_CMD_SEND_COMMAND) {
        DataParcelWriteUint8Vector(&parcel, nullptr, 0);
    }
    buf.resize(GetDataParcelSize(&parcel));
    return buf;
}

} // namespace OHOS::HDI::FaceAuth
