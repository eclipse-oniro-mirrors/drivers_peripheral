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

#ifndef FACE_ALGO_PLUGIN_API_H
#define FACE_ALGO_PLUGIN_API_H

#include "iface_algo_adapter.h"
#include "common_define.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Kept as macros because dlsym() requires string-literal arguments in a C-ABI context. */
#define FACE_ALGO_PLUGIN_API_VERSION_V1 1
#define FACE_ALGO_PLUGIN_INIT_SYMBOL "FaceAlgoPluginInit"
#define FACE_ALGO_PLUGIN_DESTROY_SYMBOL "FaceAlgoPluginDestroy"

/**
 * Function pointer type for creating an IFaceAlgoAdapter instance.
 * The returned instance is managed by the plugin and should not be freed by the caller.
 */
typedef OHOS::HDI::FaceAuth::IFaceAlgoAdapter* (*CreateFaceAlgoAdapterFunc)();

/**
 * Initialize the face algorithm plugin.
 *
 * This function is called by the adapter layer when the plugin is loaded via dlopen.
 * The plugin should perform any one-time initialization and register its callbacks.
 *
 * The plugin is responsible for CA-side feature extraction only.
 * Feature comparison is handled by the TA side.
 *
 * @param createFunc      Output: function pointer to create an IFaceAlgoAdapter instance
 * @return RESULT_SUCCESS on success, error code otherwise
 */
ResultCode FaceAlgoPluginInit(CreateFaceAlgoAdapterFunc *createFunc);

/**
 * Destroy the face algorithm plugin.
 *
 * This function is called by the adapter layer before unloading the plugin via dlclose.
 * The plugin should release all resources and the IFaceAlgoAdapter instance.
 *
 * @return RESULT_SUCCESS on success, error code otherwise
 */
ResultCode FaceAlgoPluginDestroy();

#ifdef __cplusplus
}
#endif

#endif /* FACE_ALGO_PLUGIN_API_H */
