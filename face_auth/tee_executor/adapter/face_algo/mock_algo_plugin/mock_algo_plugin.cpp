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

#include "face_algo_plugin_api.h"
#include "mock_algo_adapter.h"
#include "face_log.h"

#include <memory>

namespace {
std::unique_ptr<OHOS::HDI::FaceAuth::MockAlgoAdapter> g_mockAlgoAdapter;

OHOS::HDI::FaceAuth::IFaceAlgoAdapter *CreateMockAlgoAdapter()
{
    if (!g_mockAlgoAdapter) {
        g_mockAlgoAdapter = std::make_unique<OHOS::HDI::FaceAuth::MockAlgoAdapter>();
    }
    return g_mockAlgoAdapter.get();
}
} // anonymous namespace

extern "C" {
ResultCode FaceAlgoPluginInit(CreateFaceAlgoAdapterFunc *createFunc)
{
    if (createFunc == nullptr) {
        return RESULT_BAD_PARAM;
    }
    *createFunc = CreateMockAlgoAdapter;
    LOG_INFO("Mock algo plugin initialized");
    return RESULT_SUCCESS;
}

ResultCode FaceAlgoPluginDestroy()
{
    g_mockAlgoAdapter.reset();
    LOG_INFO("Mock algo plugin destroyed");
    return RESULT_SUCCESS;
}

} // extern "C"
