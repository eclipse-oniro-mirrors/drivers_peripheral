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

#ifndef MOCK_SENSOR_ADAPTER_H
#define MOCK_SENSOR_ADAPTER_H

#include <string>
#include <vector>

#include "ifingerprint_sensor_adapter.h"

namespace OHOS::HDI::FingerprintAuth {

constexpr uint32_t DEFAULT_MOCK_IMG_WIDTH = 160;
constexpr uint32_t DEFAULT_MOCK_IMG_HEIGHT = 160;

/* Mock sensor adapter for build/test environments without physical hardware. */
class MockSensorAdapter final : public IFingerprintSensorAdapter {
public:
    explicit MockSensorAdapter(SensorType type = SensorType::CAPACITIVE, std::string modelName = "capacitive",
        uint32_t imageWidth = DEFAULT_MOCK_IMG_WIDTH, uint32_t imageHeight = DEFAULT_MOCK_IMG_HEIGHT);

    MockSensorAdapter(const MockSensorAdapter &) = delete;
    MockSensorAdapter &operator=(const MockSensorAdapter &) = delete;
    MockSensorAdapter(MockSensorAdapter &&) = delete;
    MockSensorAdapter &operator=(MockSensorAdapter &&) = delete;

    ResultCode Init() override;
    void Release() override;
    ResultCode TestConnect() override;
    ResultCode DetectFinger(int32_t &result) override;
    ResultCode CaptureImage(SensorImage &image) override;

    std::vector<ImageFormat> GetModuleInfo() const override;
    SensorCapabilities GetCapabilities() const override;
    std::string GetVendorName() const override;
    std::string GetModelName() const override;

private:
    SensorType type_ = SensorType::CAPACITIVE;
    std::string modelName_;
    uint32_t imageWidth_ = DEFAULT_MOCK_IMG_WIDTH;
    uint32_t imageHeight_ = DEFAULT_MOCK_IMG_HEIGHT;
    bool initialized_ = false;
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // MOCK_SENSOR_ADAPTER_H
