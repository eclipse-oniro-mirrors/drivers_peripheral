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
#include "face_algo_plugin_api.h"
#include "face_log.h"

#ifdef __cplusplus
extern "C" {
#endif

ResultCode CompareFaceFeature(const Uint8Array feature1, const Uint8Array feature2, bool *isMatch)
{
    CompareFaceFeatureFunc compareFunc = GetCompareFunc();
    if (compareFunc == NULL) {
        LOG_ERROR("CompareFaceFeature failed: face algo plugin not loaded");
        return RESULT_NEED_INIT;
    }
    return compareFunc(feature1, feature2, isMatch);
}

#ifdef __cplusplus
}
#endif
