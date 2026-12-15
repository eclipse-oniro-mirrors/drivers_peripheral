/*
 * Copyright (c) 2026 SwanLink (Jiangsu) Technology Development Co., LTD.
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

#ifndef FAN_INFO_CONFIG_H
#define FAN_INFO_CONFIG_H

#include <string>

namespace OHOS {
namespace HDI {
namespace Thermal {
namespace V1_1 {
struct FanNodeInfo {
    std::string path;
    int32_t max {255};
};

class FanInfoConfig {
public:
    FanInfoConfig() = default;
    ~FanInfoConfig() = default;

    void SetGroupName(const std::string &groupName);
    std::string GetGroupName();

    void SetFanNodeInfo(const FanNodeInfo &nodeInfo);
    FanNodeInfo GetFanNodeInfo();

private:
    std::string groupName_;
    FanNodeInfo nodeInfo_;
};
} // V1_1
} // Thermal
} // HDI
} // OHOS
#endif // FAN_INFO_CONFIG_H