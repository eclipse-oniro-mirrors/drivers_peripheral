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

#ifndef MOCK_ALGO_ADAPTER_H
#define MOCK_ALGO_ADAPTER_H

#include "iface_algo_adapter.h"

namespace OHOS::HDI::FaceAuth {

class MockAlgoAdapter final : public IFaceAlgoAdapter {
public:
    ResultCode Init() override;
    ResultCode Release() override;

    TipCode ComputeFeature(const Image &image, std::vector<uint8_t> &feature) override;
    TipCode GetRotationDirection(const Image &image, RotationDirection &direction) override;
};

} // namespace OHOS::HDI::FaceAuth

#endif // MOCK_ALGO_ADAPTER_H
