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
 * Test double for SysfsDevNode used by the USB serial DDK service tests.
 */

#include <hdf_base.h>

#include "ddk_sysfs_dev_node.h"
#include "mock_serial_control.h"

SysfsDevNode::SysfsDevNode(uint32_t busNum, uint32_t devNum, uint8_t intfNum, const std::string &prefix) noexcept
{
    (void)busNum;
    (void)devNum;
    (void)intfNum;
    (void)prefix;
}

int32_t SysfsDevNode::FindPath(std::string &devNodePath)
{
    if (!mock_serial::IsSysfsFound()) {
        return HDF_FAILURE;
    }
    devNodePath = mock_serial::GetSysfsPath();
    return HDF_SUCCESS;
}
