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

#ifndef IFINGERPRINT_ALGO_ADAPTER_H
#define IFINGERPRINT_ALGO_ADAPTER_H

#include <memory>
#include <vector>

#include "common_define.h"
#include "sensor_image.h"

namespace OHOS::HDI::FingerprintAuth {

/* Max fingerprint image dimensions supported by the mock algorithm. */
constexpr uint32_t FINGERPRINT_IMG_MAX_WIDTH = 256;
constexpr uint32_t FINGERPRINT_IMG_MAX_HEIGHT = 360;

/*
 * REE-side fingerprint algorithm adapter interface.
 *
 * Mirrors the TEE-side FingerprintAlgoAdapter vtable, providing feature
 * extraction, comparison, and algorithm metadata. The F3 executor
 * (ReeExecutor) uses this interface to run the algorithm locally on REE
 * without forwarding images to TEE.
 *
 * Vendor onboarding:
 *   1. Implement this interface in a .cpp file under adapter/fingerprint_algo/<vendor>/
 *   2. Add your source to BUILD.gn sources list
 *   3. Set fingerprint_algo="<vendor>" in fingerprint_auth.gni
 */
class IFingerprintAlgoAdapter {
public:
    static std::unique_ptr<IFingerprintAlgoAdapter> Create();
    virtual ~IFingerprintAlgoAdapter() = default;

    /* Initialize algorithm engine. Called once at startup. */
    virtual ResultCode Init() = 0;

    /* Release algorithm resources. Called at shutdown. */
    virtual ResultCode Destroy() = 0;

    /* Return the feature size in bytes for this algorithm. */
    virtual uint32_t GetFeatureSize() = 0;

    /* Return the match similarity threshold (0-100). */
    virtual int32_t GetMatchThreshold() = 0;

    /* Return the number of enrollment steps. Default is 10. */
    virtual uint32_t GetEnrollStepCount() = 0;

    /*
     * Extract a fingerprint feature from the given image.
     *
     * @param image  Captured fingerprint image (pixels + dimensions).
     * @param feature Output buffer for extracted feature bytes.
     * @return RESULT_SUCCESS on success, RESULT_FP_INSUFFICIENT if image
     *         quality is too low, otherwise an error code.
     */
    virtual ResultCode ExtractFeature(const SensorImage &image, std::vector<uint8_t> &feature) = 0;

    /*
     * Compare two fingerprint features and return a similarity score.
     *
     * @param feature1 First feature buffer.
     * @param feature2 Second feature buffer.
     * @param score    Output similarity score (0-100).
     * @return RESULT_SUCCESS on success, otherwise an error code.
     */
    virtual ResultCode CompareFeature(const std::vector<uint8_t> &feature1,
        const std::vector<uint8_t> &feature2, int32_t &score) = 0;

    /*
     * Merge multiple feature samples into a single consolidated template.
     * Called after all enrollment steps are collected.
     *
     * @param features      Array of feature buffers.
     * @param mergedFeature Output merged template.
     * @return RESULT_SUCCESS on success.
     */
    virtual ResultCode MergeFeatures(const std::vector<std::vector<uint8_t>> &features,
        std::vector<uint8_t> &mergedFeature) = 0;
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // IFINGERPRINT_ALGO_ADAPTER_H
