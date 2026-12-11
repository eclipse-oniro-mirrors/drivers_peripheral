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

#include <cstdint>
#include <memory>
#include <string>

#include "fingerprint_log.h"
#include "ifingerprint_sensor_adapter.h"
#include "mock_sensor_adapter.h"

#undef LOG_TAG
#define LOG_TAG "FP_MULTI_TYPE_TEST"

namespace OHOS::HDI::FingerprintAuth {

constexpr uint8_t MIN_PIXEL_SUM_FACTOR = 5;
constexpr uint32_t MOCK_CAPACITIVE_IMG_WIDTH = 160;
constexpr uint32_t MOCK_CAPACITIVE_IMG_HEIGHT = 160;
constexpr uint32_t MOCK_OPTICAL_IMG_WIDTH = 256;
constexpr uint32_t MOCK_OPTICAL_IMG_HEIGHT = 360;

bool CheckImageQuality(const SensorImage &image)
{
    if (image.width == 0 || image.height == 0 || image.data.empty()) {
        LOG_ERROR("Image quality check failed: invalid dimensions or empty data");
        return false;
    }

    uint64_t sum = 0;
    for (uint8_t pixel : image.data) {
        sum += pixel;
    }
    uint64_t minSum = static_cast<uint64_t>(image.data.size()) * MIN_PIXEL_SUM_FACTOR;
    if (sum < minSum) {
        LOG_ERROR("Image quality check failed: sum=%lu, min=%lu", sum, minSum);
        return false;
    }
    LOG_INFO("Image quality OK: %" LOG_PUBLIC "ux%" LOG_PUBLIC "u, sum=%" LOG_PUBLIC "lu", image.width,
        image.height, sum);
    return true;
}

bool CheckAdapterMetadata(const IFingerprintSensorAdapter &adapter, const std::string &modelName)
{
    if (adapter.GetVendorName() != "mock") {
        LOG_ERROR("Unexpected vendor name: %s", adapter.GetVendorName().c_str());
        return false;
    }
    if (adapter.GetModelName() != modelName) {
        LOG_ERROR("Unexpected model name: %s", adapter.GetModelName().c_str());
        return false;
    }
    return true;
}

bool CheckAdapterCapabilities(const IFingerprintSensorAdapter &adapter, SensorType type)
{
    SensorCapabilities caps = adapter.GetCapabilities();
    if (caps.type != type) {
        LOG_ERROR("Unexpected sensor type");
        return false;
    }
    if ((caps.capabilityBits & CAP_FINGER_DETECT) == 0) {
        LOG_ERROR("Missing CAP_FINGER_DETECT");
        return false;
    }
    if ((caps.capabilityBits & CAP_CAPTURE_IMAGE) == 0) {
        LOG_ERROR("Missing CAP_CAPTURE_IMAGE");
        return false;
    }
    return true;
}

bool CheckAdapterModuleInfo(const IFingerprintSensorAdapter &adapter, uint32_t width, uint32_t height)
{
    auto moduleInfo = adapter.GetModuleInfo();
    if (moduleInfo.empty()) {
        LOG_ERROR("Empty module info");
        return false;
    }
    if (moduleInfo[0].width != width || moduleInfo[0].height != height) {
        LOG_ERROR("Unexpected image dimensions");
        return false;
    }
    if (moduleInfo[0].format != PixelFormat::GRAY8) {
        LOG_ERROR("Unexpected pixel format");
        return false;
    }
    return true;
}

bool CheckAdapterCapture(IFingerprintSensorAdapter &adapter, uint32_t width, uint32_t height,
    const std::string &modelName)
{
    int32_t result = 0;
    if (adapter.DetectFinger(result) != RESULT_SUCCESS) {
        LOG_ERROR("DetectFinger failed for %s", modelName.c_str());
        return false;
    }
    if (result != 1) {
        LOG_ERROR("DetectFinger returned unexpected result: %d", result);
        return false;
    }

    SensorImage image;
    if (adapter.CaptureImage(image) != RESULT_SUCCESS) {
        LOG_ERROR("CaptureImage failed for %s", modelName.c_str());
        return false;
    }
    if (image.width != width || image.height != height) {
        LOG_ERROR("Unexpected captured image dimensions");
        return false;
    }
    if (image.format != PixelFormat::GRAY8) {
        LOG_ERROR("Unexpected captured pixel format");
        return false;
    }
    if (!CheckImageQuality(image)) {
        LOG_ERROR("Image quality check failed for %s", modelName.c_str());
        return false;
    }
    return true;
}

bool TestMockAdapter(SensorType type, const std::string &modelName, uint32_t width, uint32_t height)
{
    auto adapter = std::make_unique<MockSensorAdapter>(type, modelName, width, height);
    if (adapter == nullptr) {
        LOG_ERROR("Failed to create MockSensorAdapter for %s", modelName.c_str());
        return false;
    }

    if (!CheckAdapterMetadata(*adapter, modelName)) {
        return false;
    }
    if (!CheckAdapterCapabilities(*adapter, type)) {
        return false;
    }
    if (!CheckAdapterModuleInfo(*adapter, width, height)) {
        return false;
    }

    if (adapter->Init() != RESULT_SUCCESS) {
        LOG_ERROR("Init failed for %s", modelName.c_str());
        return false;
    }

    if (!CheckAdapterCapture(*adapter, width, height, modelName)) {
        return false;
    }

    adapter->Release();
    LOG_INFO("Mock %" LOG_PUBLIC "s adapter test passed", modelName.c_str());
    return true;
}

} // namespace OHOS::HDI::FingerprintAuth

int main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    LOG_INFO("=== Multi-type mock probe test started ===");

    using OHOS::HDI::FingerprintAuth::SensorType;
    using OHOS::HDI::FingerprintAuth::TestMockAdapter;

    if (!TestMockAdapter(SensorType::CAPACITIVE, "capacitive",
        MOCK_CAPACITIVE_IMG_WIDTH, MOCK_CAPACITIVE_IMG_HEIGHT)) {
        LOG_ERROR("Capacitive adapter test failed");
        return 1;
    }
    if (!TestMockAdapter(SensorType::OPTICAL, "optical",
        MOCK_OPTICAL_IMG_WIDTH, MOCK_OPTICAL_IMG_HEIGHT)) {
        LOG_ERROR("Optical adapter test failed");
        return 1;
    }
    if (!TestMockAdapter(SensorType::CAPACITIVE, "module",
        MOCK_CAPACITIVE_IMG_WIDTH, MOCK_CAPACITIVE_IMG_HEIGHT)) {
        LOG_ERROR("Module adapter test failed");
        return 1;
    }

    LOG_INFO("=== All multi-type mock probe tests passed ===");
    return 0;
}
