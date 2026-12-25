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

#include "mock_algo_adapter.h"
#include "face_log.h"

namespace OHOS::HDI::FaceAuth {

namespace {
// Mock feature size: 128 floats (512 bytes), matching typical face recognition feature vectors
constexpr uint32_t MOCK_FEATURE_FLOAT_COUNT = 128;
constexpr uint32_t MOCK_FEATURE_BYTE_SIZE = MOCK_FEATURE_FLOAT_COUNT * sizeof(float);
// Fixed mock feature value: normalized unit vector for consistent cosine similarity
constexpr float MOCK_FEATURE_VALUE = 0.0883883f; // ≈ 1/sqrt(128)
} // namespace

ResultCode MockAlgoAdapter::Init()
{
    LOG_INFO("MockAlgoAdapter initialized");
    return RESULT_SUCCESS;
}

ResultCode MockAlgoAdapter::Release()
{
    LOG_INFO("MockAlgoAdapter released");
    return RESULT_SUCCESS;
}

IFaceAlgoAdapter::TipCode MockAlgoAdapter::ComputeFeature(const Image &image, std::vector<uint8_t> &feature)
{
    MarkParameterUnused(&image);
    if (image.data.empty()) {
        LOG_ERROR("MockAlgoAdapter: image data is empty");
        return TipCode::FAIL;
    }

    // Generate a deterministic mock feature vector (normalized unit vector)
    feature.resize(MOCK_FEATURE_BYTE_SIZE);
    float *featureData = reinterpret_cast<float *>(feature.data());
    for (uint32_t i = 0; i < MOCK_FEATURE_FLOAT_COUNT; ++i) {
        featureData[i] = MOCK_FEATURE_VALUE;
    }

    LOG_INFO("MockAlgoAdapter: mock feature computed, size=%{public}u", MOCK_FEATURE_BYTE_SIZE);
    return TipCode::OK;
}

IFaceAlgoAdapter::TipCode MockAlgoAdapter::GetRotationDirection(const Image &image, RotationDirection &direction)
{
    MarkParameterUnused(&image);
    direction = RotationDirection::NONE;
    return TipCode::OK;
}

} // namespace OHOS::HDI::FaceAuth
