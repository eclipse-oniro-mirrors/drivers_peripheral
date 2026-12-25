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

#include "plugin_manager.h"

#include <dlfcn.h>
#include <glob.h>
#include <string>
#include <vector>

#include "fingerprint_log.h"
#include "plugin_adapter.h"
#include "sensor_plugin.h"

namespace OHOS::HDI::FingerprintAuth {

namespace {

constexpr const char *FIXED_PLUGIN_PATH = "/vendor/lib64/libfp_sensor_plugin.z.so";
constexpr const char *PLUGIN_DIR = "/vendor/lib64";
constexpr const char *PLUGIN_PATTERN = "libfp_sensor_plugin*.so";

std::vector<std::string> GlobScan(const char *dir, const char *pattern)
{
    std::vector<std::string> result;

    // 验证路径不包含"..", 防止路径遍历攻击
    std::string dirStr(dir);
    if (dirStr.find("..") != std::string::npos) {
        LOG_ERROR("Invalid directory path: contains '..'");
        return result;
    }

    glob_t globResult;
    std::string fullPattern = std::string(dir) + "/" + pattern;
    if (glob(fullPattern.c_str(), 0, nullptr, &globResult) == 0) {
        // 限制glob结果数量，防止DoS攻击
        const size_t maxPlugins = 100;
        if (globResult.gl_pathc > maxPlugins) {
            LOG_ERROR("Too many plugins found: %zu, max allowed: %zu", globResult.gl_pathc, maxPlugins);
            globfree(&globResult);
            return result;
        }

        for (size_t i = 0; i < globResult.gl_pathc; ++i) {
            result.emplace_back(globResult.gl_pathv[i]);
        }
        globfree(&globResult);
    }
    return result;
}

bool ValidatePlugin(const FpSensorPlugin *plugin)
{
    if (plugin == nullptr) {
        return false;
    }
    if (plugin->version != FP_SENSOR_PLUGIN_VERSION) {
        LOG_ERROR("Plugin version mismatch: got %" LOG_PUBLIC "u, expected %" LOG_PUBLIC "u",
            plugin->version, FP_SENSOR_PLUGIN_VERSION);
        return false;
    }
    if (plugin->create == nullptr || plugin->destroy == nullptr || plugin->init == nullptr ||
        plugin->release == nullptr || plugin->testConnect == nullptr || plugin->detectFinger == nullptr ||
        plugin->captureImage == nullptr || plugin->freeImage == nullptr || plugin->getInfo == nullptr) {
        LOG_ERROR("Plugin missing required method pointers");
        return false;
    }
    return true;
}

const char *SensorResultToString(int code)
{
    switch (code) {
        case FP_SENSOR_RESULT_SUCCESS:
            return "SUCCESS";
        case FP_SENSOR_RESULT_GENERAL_ERROR:
            return "GENERAL_ERROR";
        case FP_SENSOR_RESULT_BAD_PARAM:
            return "BAD_PARAM";
        case FP_SENSOR_RESULT_NEED_INIT:
            return "NEED_INIT";
        case FP_SENSOR_RESULT_BUSY:
            return "BUSY";
        case FP_SENSOR_RESULT_NOT_SUPPORT:
            return "NOT_SUPPORT";
        case FP_SENSOR_RESULT_NOT_DETECTED:
            return "NOT_DETECTED";
        case FP_SENSOR_RESULT_TIMEOUT:
            return "TIMEOUT";
        default:
            return "UNKNOWN";
    }
}

// Raw resources backing a loaded plugin (vtable, instance, shared object). Bundled so
// failure handling can tear the plugin down without a long parameter list.
struct PluginResources {
    const FpSensorPlugin *plugin;
    FpSensorHandle *handle;
    void *so;
};

// Handles a plugin step (init/testConnect) failure. In deferred-connect builds the
// failure is non-fatal: a warning is logged and false is returned so loading can
// continue. Otherwise the plugin is torn down and true is returned to abort loading.
bool HandleStepFailure(const PluginResources &res, const char *name, const char *step,
    int ret, bool releaseHandle)
{
#ifdef FP_SENSOR_DEFERRED_CONNECT
    LOG_WARN("FP_SENSOR_DEFERRED_CONNECT: hardware %" LOG_PUBLIC "s failed "
        "[ret=%" LOG_PUBLIC "d(%" LOG_PUBLIC "s)], plugin will be loaded in deferred mode, "
        "connection retried at capture time", step, ret, SensorResultToString(ret));
    return false;
#else
    LOG_ERROR("Plugin %" LOG_PUBLIC "s failed, aborting load for %" LOG_PUBLIC "s "
        "(FP_SENSOR_DEFERRED_CONNECT not enabled)", step, name);
    if (releaseHandle) {
        res.plugin->release(res.handle);
    }
    res.plugin->destroy(res.handle);
    dlclose(res.so);
    return true;
#endif
}

std::unique_ptr<IFingerprintSensorAdapter> LoadFromHandle(void *so, const char *name)
{
    using EntryFn = const FpSensorPlugin *(*)();
    auto entry = reinterpret_cast<EntryFn>(dlsym(so, FP_SENSOR_PLUGIN_SYMBOL));
    if (entry == nullptr) {
        LOG_ERROR("dlsym failed for %" LOG_PUBLIC "s: %" LOG_PUBLIC "s", name, dlerror());
        dlclose(so);
        return nullptr;
    }

    const FpSensorPlugin *plugin = entry();
    if (!ValidatePlugin(plugin)) {
        dlclose(so);
        return nullptr;
    }

    FpSensorHandle *handle = plugin->create();
    if (handle == nullptr) {
        LOG_ERROR("Plugin create() returned null for %" LOG_PUBLIC "s", name);
        dlclose(so);
        return nullptr;
    }

    PluginResources resources{plugin, handle, so};
    /* Init first, then testConnect - follows lifecycle contract. */
    int initRet = plugin->init(handle);
    if (initRet != FP_SENSOR_RESULT_SUCCESS) {
        LOG_ERROR("Plugin init() failed for %" LOG_PUBLIC "s: ret=%" LOG_PUBLIC "d(%" LOG_PUBLIC "s), "
            "expected=%" LOG_PUBLIC "d(SUCCESS)", name, initRet, SensorResultToString(initRet),
            FP_SENSOR_RESULT_SUCCESS);
        if (HandleStepFailure(resources, name, "init", initRet, false)) {
            return nullptr;
        }
    }

    int connectRet = plugin->testConnect(handle);
    if (connectRet != FP_SENSOR_RESULT_SUCCESS) {
        LOG_INFO("Plugin testConnect() failed for %" LOG_PUBLIC "s: ret=%" LOG_PUBLIC "d(%" LOG_PUBLIC "s), "
            "expected=%" LOG_PUBLIC "d(SUCCESS)", name, connectRet, SensorResultToString(connectRet),
            FP_SENSOR_RESULT_SUCCESS);
        if (HandleStepFailure(resources, name, "testConnect", connectRet, true)) {
            return nullptr;
        }
    }

    LOG_INFO("Loaded sensor plugin: %" LOG_PUBLIC "s", name);
    return std::make_unique<PluginAdapter>(so, plugin, handle);
}

std::unique_ptr<IFingerprintSensorAdapter> TryLoadFixedPlugin()
{
    void *so = dlopen(FIXED_PLUGIN_PATH, RTLD_NOW);
    if (so == nullptr) {
        LOG_INFO("Fixed plugin not found at %" LOG_PUBLIC "s", FIXED_PLUGIN_PATH);
        return nullptr;
    }
    return LoadFromHandle(so, FIXED_PLUGIN_PATH);
}

std::unique_ptr<IFingerprintSensorAdapter> TryScanAndLoad()
{
    std::vector<std::string> paths = GlobScan(PLUGIN_DIR, PLUGIN_PATTERN);
    for (const auto &path : paths) {
        void *so = dlopen(path.c_str(), RTLD_NOW);
        if (so == nullptr) {
            continue;
        }
        auto adapter = LoadFromHandle(so, path.c_str());
        if (adapter) {
            return adapter;
        }
    }
    return nullptr;
}

} // namespace

std::unique_ptr<IFingerprintSensorAdapter> PluginManager::Load()
{
    auto adapter = TryLoadFixedPlugin();
    if (adapter) {
        return adapter;
    }

    adapter = TryScanAndLoad();
    if (adapter) {
        return adapter;
    }

    LOG_ERROR("No sensor plugin found at %" LOG_PUBLIC "s or %" LOG_PUBLIC "s/%" LOG_PUBLIC "s, "
        "fingerprint auth will not function", FIXED_PLUGIN_PATH, PLUGIN_DIR, PLUGIN_PATTERN);
    return nullptr;
}

} // namespace OHOS::HDI::FingerprintAuth
