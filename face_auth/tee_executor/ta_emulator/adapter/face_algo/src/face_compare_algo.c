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

#include "face_compare_algo_adapter.h"
#include "face_log.h"
#include "securec.h"

/**
 * The feature values calculated using the Lightweight face recognition model (face_recognizer_light.csta) of
 * SeetaFace6 have an officially recommended similarity of successful matching of 0.55
 */
#define FEATURE_MATCH_SUCCESS_SIMILARITY 0.55f

/* Number of Newton-Raphson iterations; sufficient for single-precision float. */
#define NEWTON_ITERATION_ROUNDS 5

/* Local sqrtf implementation to keep behavior identical to the real TEE TA. */
static float LocalSqrtf(float x)
{
    if (x <= 0.0f) {
        return 0.0f;
    }
    float result = x;
    for (int i = 0; i < NEWTON_ITERATION_ROUNDS; ++i) {
        result = 0.5f * (result + x / result);
    }
    return result;
}

static ResultCode ReadFloatAtOffset(const Uint8Array feature, uint32_t index, float *value)
{
    if (value == NULL || feature.data == NULL) {
        return RESULT_BAD_PARAM;
    }
    if (index > (feature.contentSize - sizeof(float)) / sizeof(float)) {
        LOG_ERROR("index out of bounds");
        return RESULT_BAD_PARAM;
    }
    if (memcpy_s(value, sizeof(*value), feature.data + index * sizeof(float), sizeof(float)) != EOK) {
        LOG_ERROR("memcpy_s failed when reading float value");
        return RESULT_BAD_COPY;
    }
    return RESULT_SUCCESS;
}

static ResultCode CheckCompareFaceFeatureParam(const Uint8Array feature1, const Uint8Array feature2, bool *isMatch)
{
    if (IfTrueLogError(isMatch == NULL, "isMatch is null")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(IsEmptyUint8Array(&feature1), "feature1 data is empty")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(IsEmptyUint8Array(&feature2), "feature2 data is empty")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(feature1.contentSize != feature2.contentSize,
        "feature1 and feature2 size not equal, %" LOG_PUBLIC "u vs %" LOG_PUBLIC "u",
        feature1.contentSize, feature2.contentSize)) {
        return RESULT_BAD_PARAM;
    }
    if (feature1.contentSize > feature1.maxSize || feature2.contentSize > feature2.maxSize) {
        LOG_ERROR("contentSize exceeds maxSize");
        return RESULT_BAD_PARAM;
    }
    if (feature1.contentSize % sizeof(float) != 0) {
        LOG_ERROR("feature size is not aligned to float");
        return RESULT_BAD_PARAM;
    }
    return RESULT_SUCCESS;
}

static ResultCode CalcFeatureSimilarity(const Uint8Array feature1, const Uint8Array feature2, float *similarity)
{
    if (similarity == NULL) {
        return RESULT_BAD_PARAM;
    }
    *similarity = 0.0f;

    uint32_t size = feature1.contentSize / sizeof(float);
    float norm1 = 0.0f;
    float norm2 = 0.0f;
    float dotProduct = 0.0f;
    for (uint32_t i = 0; i < size; ++i) {
        float f1 = 0.0f;
        float f2 = 0.0f;
        ResultCode ret = ReadFloatAtOffset(feature1, i, &f1);
        if (ret != RESULT_SUCCESS) {
            return ret;
        }
        ret = ReadFloatAtOffset(feature2, i, &f2);
        if (ret != RESULT_SUCCESS) {
            return ret;
        }
        dotProduct += f1 * f2;
        norm1 += f1 * f1;
        norm2 += f2 * f2;
    }
    if (norm1 <= 0.0f || norm2 <= 0.0f) {
        LOG_ERROR("feature vector norm is zero, cannot normalize");
        return RESULT_SUCCESS;
    }

    *similarity = dotProduct / (LocalSqrtf(norm1) * LocalSqrtf(norm2));
    return RESULT_SUCCESS;
}

ResultCode CompareFaceFeature(const Uint8Array feature1, const Uint8Array feature2, bool *isMatch)
{
    ResultCode ret = CheckCompareFaceFeatureParam(feature1, feature2, isMatch);
    if (ret != RESULT_SUCCESS) {
        return ret;
    }

    float similarity = 0.0f;
    ret = CalcFeatureSimilarity(feature1, feature2, &similarity);
    if (ret != RESULT_SUCCESS) {
        return ret;
    }
    *isMatch = similarity > FEATURE_MATCH_SUCCESS_SIMILARITY;

    return RESULT_SUCCESS;
}
