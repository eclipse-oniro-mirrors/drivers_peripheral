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

#include "audio_linux_adapter_internal.h"
#include <cstddef>
#include <cstdint>
using namespace OHOS::HDI::Usb::AudioDdk::V1_0;
using namespace OHOS::HDI::Usb::AudioDdk::V1_0::AudioAdapterInternal;
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 1 || size > 4096) {
        return 0;
    }
    for (auto version : { UacVersion::UAC_1_0, UacVersion::UAC_2_0 }) {
        AudioDeviceContext context {};
        context.uacVersion = version;
        libusb_interface_descriptor descriptor {};
        descriptor.extra = data;
        descriptor.extra_length = static_cast<int>(size);
        descriptor.bInterfaceProtocol = version == UacVersion::UAC_2_0 ? 0x20 : 0;
        descriptor.bInterfaceSubClass = 1;
        ParseAcInterfaceEntities(&context, &descriptor);
        descriptor.bInterfaceSubClass = 2;
        AsParseState state {};
        bool malformed = false;
        ParseAsDescriptors(&context, &descriptor, state, malformed);
    }
    return 0;
}
