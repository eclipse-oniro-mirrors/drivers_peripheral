/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

/*
 * Test double for DdkPermissionManager used by the USB serial DDK service
 * tests. The real implementation depends on AccessTokenKit, which cannot grant
 * the USB serial DDK permission to a native test process.
 */

#include "usb_ddk_permission.h"

#include "mock_serial_control.h"

namespace {
constexpr int32_t MOCK_HAP_API_VERSION = 20;
} // namespace

namespace OHOS {
namespace HDI {
namespace Usb {
namespace Ddk {

bool DdkPermissionManager::VerifyPermission(const std::string &permissionName)
{
    (void)permissionName;
    return mock_serial::IsPermissionGranted();
}

void DdkPermissionManager::Reset()
{
    mock_serial::SetPermissionGranted(true);
}

int32_t DdkPermissionManager::GetHapApiVersion(int32_t &apiVersion)
{
    apiVersion = MOCK_HAP_API_VERSION;
    return 0;
}

} // namespace Ddk
} // namespace Usb
} // namespace HDI
} // namespace OHOS
