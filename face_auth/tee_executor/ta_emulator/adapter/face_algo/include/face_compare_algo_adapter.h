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

#ifndef TA_EMULATOR_FACE_COMPARE_ALGO_ADAPTER_H
#define TA_EMULATOR_FACE_COMPARE_ALGO_ADAPTER_H

#include "common_define.h"
#include "c_array.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Compare two face features using cosine similarity.
 * This is the TA-side comparison logic used by the TA emulator.
 * The implementation mirrors the real TEE TA's CompareFaceFeature.
 */
ResultCode CompareFaceFeature(const Uint8Array feature1, const Uint8Array feature2, bool *isMatch);

#ifdef __cplusplus
}
#endif

#endif /* TA_EMULATOR_FACE_COMPARE_ALGO_ADAPTER_H */
