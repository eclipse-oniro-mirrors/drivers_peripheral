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

#include "mock_fingerprint_algo_adapter.h"

#include <cstdint>
#include <algorithm>

#include "fingerprint_log.h"

namespace OHOS::HDI::FingerprintAuth {

namespace {

constexpr uint32_t MOCK_FINGERPRINT_FEATURE_SIZE = 512;
constexpr int32_t MOCK_SIMILARITY_SCORE_MAX = 100;
constexpr int32_t MOCK_MATCH_THRESHOLD = 45;
constexpr uint32_t MOCK_ENROLL_STEP_COUNT = 10;

uint32_t ComputeImageHash(const SensorImage &image)
{
    uint32_t hash = 0;
    uint32_t pixelCount = image.width * image.height;
    for (uint32_t i = 0; i < pixelCount && i < image.data.size(); ++i) {
        hash = hash * 31U + image.data[i];
    }
    return hash;
}

void FillFeatureFromImageHash(uint32_t imageHash, std::vector<uint8_t> &feature)
{
    feature.assign(MOCK_FINGERPRINT_FEATURE_SIZE, 0);
    for (uint32_t i = 0; i < MOCK_FINGERPRINT_FEATURE_SIZE; ++i) {
        feature[i] = static_cast<uint8_t>((imageHash >> ((i % sizeof(uint32_t)) * 8U)) & 0xFFU);
        if (i % sizeof(uint32_t) == (sizeof(uint32_t) - 1U)) {
            imageHash = imageHash * 1103515245U + 12345U;
        }
    }
}

} // namespace

std::unique_ptr<IFingerprintAlgoAdapter> IFingerprintAlgoAdapter::Create()
{
    LOG_INFO("Create MockFingerprintAlgoAdapter (F3: REE algo)");
    return std::make_unique<MockFingerprintAlgoAdapter>();
}

ResultCode MockFingerprintAlgoAdapter::ExtractFeature(const SensorImage &image, std::vector<uint8_t> &feature)
{
    if (image.data.empty()) {
        LOG_ERROR("ExtractFeature: invalid image data");
        return RESULT_BAD_PARAM;
    }
    if (image.width == 0 || image.height == 0 ||
        image.width > FINGERPRINT_IMG_MAX_WIDTH || image.height > FINGERPRINT_IMG_MAX_HEIGHT) {
        LOG_ERROR("ExtractFeature: invalid image size %" LOG_PUBLIC "u x %" LOG_PUBLIC "u",
            image.width, image.height);
        return RESULT_BAD_PARAM;
    }

    uint32_t pixelCount = image.width * image.height;
    if (image.data.size() < pixelCount) {
        LOG_ERROR("ExtractFeature: image data size %" LOG_PUBLIC "zu < pixel count %" LOG_PUBLIC "u",
            image.data.size(), pixelCount);
        return RESULT_BAD_PARAM;
    }

    uint64_t sum = 0;
    for (uint32_t i = 0; i < pixelCount; ++i) {
        sum += image.data[i];
    }
    if (sum < static_cast<uint64_t>(pixelCount) * 5U) {
        LOG_ERROR("ExtractFeature: image quality too low");
        return RESULT_FP_INSUFFICIENT;
    }

    uint32_t imageHash = ComputeImageHash(image);
    FillFeatureFromImageHash(imageHash, feature);
    LOG_INFO("ExtractFeature: completed, feature size %" LOG_PUBLIC "zu", feature.size());
    return RESULT_SUCCESS;
}

ResultCode MockFingerprintAlgoAdapter::CompareFeature(
    const std::vector<uint8_t> &feature1, const std::vector<uint8_t> &feature2, int32_t &score)
{
    score = 0;
    if (feature1.empty() || feature2.empty()) {
        LOG_ERROR("CompareFeature: invalid feature size");
        return RESULT_BAD_PARAM;
    }

    uint32_t minSize = static_cast<uint32_t>(std::min(feature1.size(), feature2.size()));
    uint32_t matchCount = 0;
    for (uint32_t i = 0; i < minSize; ++i) {
        if (feature1[i] == feature2[i]) {
            ++matchCount;
        }
    }

    score = static_cast<int32_t>((matchCount * MOCK_SIMILARITY_SCORE_MAX) / minSize);
    LOG_INFO("CompareFeature: score %" LOG_PUBLIC "d", score);
    return RESULT_SUCCESS;
}

ResultCode MockFingerprintAlgoAdapter::Init()
{
    LOG_INFO("MockAlgo: init");
    return RESULT_SUCCESS;
}

ResultCode MockFingerprintAlgoAdapter::Destroy()
{
    LOG_INFO("MockAlgo: destroy");
    return RESULT_SUCCESS;
}

uint32_t MockFingerprintAlgoAdapter::GetFeatureSize()
{
    return MOCK_FINGERPRINT_FEATURE_SIZE;
}

int32_t MockFingerprintAlgoAdapter::GetMatchThreshold()
{
    return MOCK_MATCH_THRESHOLD;
}

uint32_t MockFingerprintAlgoAdapter::GetEnrollStepCount()
{
    return MOCK_ENROLL_STEP_COUNT;
}

ResultCode MockFingerprintAlgoAdapter::MergeFeatures(
    const std::vector<std::vector<uint8_t>> &features, std::vector<uint8_t> &mergedFeature)
{
    if (features.empty()) {
        LOG_ERROR("MergeFeatures: no features to merge");
        return RESULT_BAD_PARAM;
    }
    /* Mock merge: use the first feature as the merged template. */
    mergedFeature = features[0];
    LOG_INFO("MergeFeatures: completed, count=%zu, size=%zu", features.size(), mergedFeature.size());
    return RESULT_SUCCESS;
}

} // namespace OHOS::HDI::FingerprintAuth
