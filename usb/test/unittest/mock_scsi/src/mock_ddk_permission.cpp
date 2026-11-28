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
 * Test double for DdkPermissionManager.
 *
 * The real implementation asks AccessTokenKit, which cannot grant the SCSI DDK
 * permission to a native (non HAP) test process. Compiling this file instead of
 * the production one lets the tests drive both the granted and the denied
 * branch without any dependency on the system security service.
 */

#include "usb_ddk_permission.h"

#include "mock_scsi_control.h"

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
    return mock_scsi::IsPermissionGranted();
}

void DdkPermissionManager::Reset()
{
    mock_scsi::SetPermissionGranted(true);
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
