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

#ifndef MOCK_FINGERPRINT_ALGO_ADAPTER_H
#define MOCK_FINGERPRINT_ALGO_ADAPTER_H

#include "ifingerprint_algo_adapter.h"

namespace OHOS::HDI::FingerprintAuth {

/*
 * Mock implementation of IFingerprintAlgoAdapter for F3 (REE algo) test scenarios.
 *
 * Feature extraction: computes a hash over image pixels and fills a 512-byte
 * feature buffer (ported from TEE-side fingerprint_algo_adapter.c).
 * Comparison: byte-wise match count → score 0-100.
 */
class MockFingerprintAlgoAdapter final : public IFingerprintAlgoAdapter {
public:
    MockFingerprintAlgoAdapter() = default;
    ~MockFingerprintAlgoAdapter() override = default;

    ResultCode Init() override;
    ResultCode Destroy() override;
    uint32_t GetFeatureSize() override;
    int32_t GetMatchThreshold() override;
    uint32_t GetEnrollStepCount() override;
    ResultCode ExtractFeature(const SensorImage &image, std::vector<uint8_t> &feature) override;
    ResultCode CompareFeature(const std::vector<uint8_t> &feature1, const std::vector<uint8_t> &feature2,
                              int32_t &score) override;
    ResultCode MergeFeatures(const std::vector<std::vector<uint8_t>> &features,
                             std::vector<uint8_t> &mergedFeature) override;
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // MOCK_FINGERPRINT_ALGO_ADAPTER_H
