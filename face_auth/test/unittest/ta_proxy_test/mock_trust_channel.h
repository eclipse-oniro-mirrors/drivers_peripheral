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

#ifndef MOCK_TRUST_CHANNEL_H
#define MOCK_TRUST_CHANNEL_H

#include <vector>
#include "common_define.h"
#include "itrust_channel.h"
#include "data_parcel.h"
#include "framework_ta_cmd.h"

namespace OHOS::HDI::FaceAuth {

// Build a TA success reply for the given command (default mock behaviour).
// Defined in mock_trust_channel.cpp: kept out of the header so we neither define
// a static symbol in a header (G.INC.10-CPP) nor ship an overly long inline
// function (G.FUD.06).
std::vector<uint8_t> BuildTaSuccessReply(uint32_t cmd);

class MockTrustChannel : public ITrustChannel {
public:
    MockTrustChannel() = default;
    ~MockTrustChannel() override = default;

    ResultCode Open() override
    {
        openCalled_ = true;
        return openResult_;
    }

    ResultCode Close() override
    {
        closeCalled_ = true;
        return closeResult_;
    }

    ResultCode SendRequest(uint32_t cmd, const std::vector<uint8_t> &data, std::vector<uint8_t> &reply) override
    {
        lastCmd_ = cmd;
        lastData_ = data;
        if (sendResult_ != RESULT_SUCCESS) {
            return sendResult_;
        }
        if (!reply_.empty()) {
            reply = reply_;  // explicit reply takes precedence
        } else {
            reply = BuildTaSuccessReply(cmd);  // default: auto-construct a TA success reply
        }
        return RESULT_SUCCESS;
    }

    ResultCode openResult_ = RESULT_SUCCESS;
    ResultCode closeResult_ = RESULT_SUCCESS;
    ResultCode sendResult_ = RESULT_SUCCESS;
    std::vector<uint8_t> reply_;
    uint32_t lastCmd_ = 0;
    std::vector<uint8_t> lastData_;
    bool openCalled_ = false;
    bool closeCalled_ = false;
};

} // namespace OHOS::HDI::FaceAuth

#endif // MOCK_TRUST_CHANNEL_H
