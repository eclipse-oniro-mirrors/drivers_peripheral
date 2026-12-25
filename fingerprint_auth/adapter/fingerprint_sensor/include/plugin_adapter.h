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

#ifndef PLUGIN_ADAPTER_H
#define PLUGIN_ADAPTER_H

#include <string>
#include <vector>

#include "ifingerprint_sensor_adapter.h"
#include "sensor_plugin.h"

namespace OHOS::HDI::FingerprintAuth {

/*
 * PluginAdapter wraps a C-ABI FpSensorPlugin into the C++
 * IFingerprintSensorAdapter interface.  It owns the dlopen handle,
 * the plugin struct, and the per-instance FpSensorHandle.
 */
class PluginAdapter final : public IFingerprintSensorAdapter {
public:
    PluginAdapter(void *soHandle, const FpSensorPlugin *plugin, FpSensorHandle *handle);
    ~PluginAdapter() override;

    PluginAdapter(const PluginAdapter &) = delete;
    PluginAdapter &operator=(const PluginAdapter &) = delete;
    PluginAdapter(PluginAdapter &&) = delete;
    PluginAdapter &operator=(PluginAdapter &&) = delete;

    /* ISensorCapture */
    ResultCode Init() override;
    void Release() override;
    ResultCode TestConnect() override;
    ResultCode DetectFinger(int32_t &result) override;
    ResultCode CaptureImage(SensorImage &image) override;
    SensorCapabilities GetCapabilities() const override;
    ResultCode SetIllumination(bool on) override;
    ResultCode DetectDirty(bool &dirty) override;
    ResultCode EnterLowPower() override;
    ResultCode ExitLowPower() override;
    ResultCode Calibrate() override;

    /* IFingerprintSensorAdapter */
    std::vector<ImageFormat> GetModuleInfo() const override;
    std::string GetVendorName() const override;
    std::string GetModelName() const override;
    std::string GetHardwareVersion() const override;

private:
    void *soHandle_;
    const FpSensorPlugin *plugin_;
    FpSensorHandle *handle_;

    static ResultCode MapResult(int pluginResult);
    static SensorType MapSensorType(uint32_t pluginType);
    static PixelFormat MapPixelFormat(uint32_t pluginFormat);
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // PLUGIN_ADAPTER_H
