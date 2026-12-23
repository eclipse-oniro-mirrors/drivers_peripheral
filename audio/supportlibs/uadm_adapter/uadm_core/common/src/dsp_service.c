/*
 * Copyright (c) 2026 SwanLink (Jiangsu) Technology Development Co., LTD.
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

#include "audio_dsp_if.h"

#define HDF_LOG_TAG HDF_AUDIO_HAL_HOST

int32_t AudioDspInit(const struct AudioCard *audioCard, struct DspDevice *device)
{
    return HDF_SUCCESS;
}

int32_t AudioDspRelease(struct AudioCard *audioCard, struct DspDevice *device)
{
    return HDF_SUCCESS;
}
