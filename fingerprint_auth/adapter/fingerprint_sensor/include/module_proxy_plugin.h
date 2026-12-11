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

#ifndef MODULE_PROXY_PLUGIN_H
#define MODULE_PROXY_PLUGIN_H

#include "imodule_proxy.h"
#include "module_plugin.h"

namespace OHOS::HDI::FingerprintAuth {

/*
 * ModuleProxyPlugin wraps a C-ABI FpModulePlugin into the C++
 * IModuleProxy interface. It owns the dlopen handle, the plugin struct,
 * and the per-instance FpModuleHandle.
 */
class ModuleProxyPlugin final : public IModuleProxy {
public:
    ModuleProxyPlugin(void *soHandle, const FpModulePlugin *plugin, FpModuleHandle *handle);
    ~ModuleProxyPlugin() override;

    ModuleProxyPlugin(const ModuleProxyPlugin &) = delete;
    ModuleProxyPlugin &operator=(const ModuleProxyPlugin &) = delete;
    ModuleProxyPlugin(ModuleProxyPlugin &&) = delete;
    ModuleProxyPlugin &operator=(ModuleProxyPlugin &&) = delete;

    ResultCode Init() override;
    ResultCode SendCommand(const ModuleRequest &req, ModuleResponse &rsp) override;
    ResultCode GetCapabilities(SensorCapabilities &caps) override;

private:
    void *soHandle_;
    const FpModulePlugin *plugin_;
    FpModuleHandle *handle_;

    static ResultCode MapResult(int pluginResult);
    static SensorType MapSensorType(uint32_t pluginType);
    void MapModuleResult(const FpModuleResult &result, ModuleResponse &rsp) const;

    ResultCode HandleEnrollBegin(const ModuleRequest &req);
    ResultCode HandleCapture(ModuleResponse &rsp);
    ResultCode HandleAuthBegin(const ModuleRequest &req);
    ResultCode HandleGetCapabilities(ModuleResponse &rsp);
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // MODULE_PROXY_PLUGIN_H
