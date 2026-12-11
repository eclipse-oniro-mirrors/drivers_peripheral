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

#ifndef PLUGIN_MANAGER_H
#define PLUGIN_MANAGER_H

#include <memory>

#include "ifingerprint_sensor_adapter.h"

namespace OHOS::HDI::FingerprintAuth {

/*
 * PluginManager loads the sensor plugin shared library at runtime.
 *
 * dlopen the fixed-path plugin, then glob-scan the plugin directory.
 * Returns nullptr if no plugin is found.
 */
class PluginManager {
public:
    PluginManager() = delete;

    static std::unique_ptr<IFingerprintSensorAdapter> Load();
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // PLUGIN_MANAGER_H
