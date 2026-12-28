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

#include "blockstorage_response_parser.h"
#include <cstddef>
#include <cstdint>
using namespace OHOS::HDI::Usb::BlockstorageDdk::V1_0;
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size > 4096) {
        return 0;
    }
    const auto fields = ParseBlockStorageSense(data, size);
    uint64_t lastLba = 0;
    uint32_t blockSize = 0;
    ParseBlockStorageCapacity(data, size, false, lastLba, blockSize);
    ParseBlockStorageCapacity(data, size, true, lastLba, blockSize);
    volatile uint64_t observed = lastLba ^ blockSize ^ fields.key ^ fields.asc ^ fields.ascq;
    (void)observed;
    return 0;
}
