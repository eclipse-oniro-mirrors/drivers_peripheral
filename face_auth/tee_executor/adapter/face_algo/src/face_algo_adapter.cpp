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

#include "iface_algo_adapter.h"
#include "face_algo_plugin_api.h"
#include "face_log.h"

#include <dlfcn.h>
#include <cstdlib>

namespace OHOS::HDI::FaceAuth {

namespace {
    void *g_pluginHandle = nullptr;
    CreateFaceAlgoAdapterFunc g_createFunc = nullptr;

    ResultCode LoadPlugin()
    {
        const char *libName = nullptr;
#ifdef FACE_ALGO_PLUGIN_LIB_NAME
        libName = FACE_ALGO_PLUGIN_LIB_NAME;
#else
        LOG_ERROR("FACE_ALGO_PLUGIN_LIB_NAME is not defined, please check build configuration");
        return RESULT_GENERAL_ERROR;
#endif
        g_pluginHandle = dlopen(libName, RTLD_NOW);
        if (g_pluginHandle == nullptr) {
            LOG_ERROR("Failed to load face algo plugin '%" LOG_PUBLIC "s': %" LOG_PUBLIC "s", libName, dlerror());
            return RESULT_GENERAL_ERROR;
        }

        using PluginInitFunc = ResultCode (*)(CreateFaceAlgoAdapterFunc *);
        auto initFunc = reinterpret_cast<PluginInitFunc>(dlsym(g_pluginHandle, FACE_ALGO_PLUGIN_INIT_SYMBOL));
        if (initFunc == nullptr) {
            LOG_ERROR("Failed to get symbol '%" LOG_PUBLIC "s': %" LOG_PUBLIC "s", FACE_ALGO_PLUGIN_INIT_SYMBOL,
                dlerror());
            dlclose(g_pluginHandle);
            g_pluginHandle = nullptr;
            return RESULT_GENERAL_ERROR;
        }

        auto ret = initFunc(&g_createFunc);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("FaceAlgoPluginInit failed, ret = %" LOG_PUBLIC "d", ret);
            dlclose(g_pluginHandle);
            g_pluginHandle = nullptr;
            return ret;
        }

        LOG_INFO("Face algo plugin '%" LOG_PUBLIC "s' loaded successfully", libName);
        return RESULT_SUCCESS;
    }

    ResultCode UnloadPlugin()
    {
        if (g_pluginHandle == nullptr) {
            LOG_WARN("No plugin loaded, nothing to unload");
            return RESULT_SUCCESS;
        }

        using PluginDestroyFunc = ResultCode (*)();
        auto destroyFunc = reinterpret_cast<PluginDestroyFunc>(
            dlsym(g_pluginHandle, FACE_ALGO_PLUGIN_DESTROY_SYMBOL));
        if (destroyFunc != nullptr) {
            destroyFunc();
        }

        if (dlclose(g_pluginHandle) != 0) {
            LOG_ERROR("Failed to close plugin: %s", dlerror());
            g_pluginHandle = nullptr;
            return RESULT_BAD_CLOSE;
        }

        g_pluginHandle = nullptr;
        g_createFunc = nullptr;
        LOG_INFO("Face algo plugin unloaded successfully");
        return RESULT_SUCCESS;
    }
} // anonymous namespace

std::unique_ptr<IFaceAlgoAdapter, NoOpDeleter> IFaceAlgoAdapter::Create()
{
    if (g_createFunc == nullptr) {
        if (auto ret = LoadPlugin(); ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to load face algo plugin");
            return nullptr;
        }
    }

    IFaceAlgoAdapter *rawPtr = g_createFunc();
    if (rawPtr == nullptr) {
        LOG_ERROR("Plugin CreateFaceAlgoAdapterFunc returned nullptr");
        UnloadPlugin();
        return nullptr;
    }

    // Return a non-owning unique_ptr. The adapter instance lifecycle is managed by the plugin.
    return std::unique_ptr<IFaceAlgoAdapter, NoOpDeleter>(rawPtr, NoOpDeleter{});
}

} // namespace OHOS::HDI::FaceAuth
