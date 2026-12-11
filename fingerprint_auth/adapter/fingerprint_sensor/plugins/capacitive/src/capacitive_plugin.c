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

#include "sensor_plugin.h"

#include <stdint.h>
#include <stdlib.h>
#include "securec.h"

#define MOCK_CAPACITIVE_IMG_WIDTH 160
#define MOCK_CAPACITIVE_IMG_HEIGHT 160
#define MOCK_CAPACITIVE_PIXEL_VALUE 0x80
#define MOCK_CAPACITIVE_IMAGE_QUALITY 50
#define BITS_PER_PIXEL_GRAY8 8

struct FpSensorHandle {
    int initialized;
};

static FpSensorHandle *MockCapacitiveCreate(void)
{
    FpSensorHandle *handle = (FpSensorHandle *)malloc(sizeof(*handle));
    if (handle != NULL) {
        handle->initialized = 0;
    }
    return handle;
}

static void MockCapacitiveDestroy(FpSensorHandle *handle)
{
    if (handle != NULL) {
        free(handle);
        handle = NULL;
    }
}

static int MockCapacitiveInit(FpSensorHandle *handle)
{
    if (handle == NULL) {
        return FP_SENSOR_RESULT_BAD_PARAM;
    }
    handle->initialized = 1;
    return FP_SENSOR_RESULT_SUCCESS;
}

static void MockCapacitiveRelease(FpSensorHandle *handle)
{
    if (handle != NULL) {
        handle->initialized = 0;
    }
}

static int MockCapacitiveTestConnect(FpSensorHandle *handle)
{
    (void)handle;
    return FP_SENSOR_RESULT_SUCCESS;
}

static int MockCapacitiveDetectFinger(FpSensorHandle *handle, int *present)
{
    (void)handle;
    if (present == NULL) {
        return FP_SENSOR_RESULT_BAD_PARAM;
    }
    *present = 1;
    return FP_SENSOR_RESULT_SUCCESS;
}

static int MockCapacitiveCaptureImage(FpSensorHandle *handle, FpSensorImage *image)
{
    if (handle == NULL || image == NULL) {
        return FP_SENSOR_RESULT_BAD_PARAM;
    }
    if (!handle->initialized) {
        return FP_SENSOR_RESULT_NEED_INIT;
    }

    uint32_t width = MOCK_CAPACITIVE_IMG_WIDTH;
    uint32_t height = MOCK_CAPACITIVE_IMG_HEIGHT;
    if (width > 0 && height > 0 && width <= UINT32_MAX / height) {
        uint32_t pixelCount = width * height;
        uint8_t *data = (uint8_t *)malloc(pixelCount);
        if (data == NULL) {
            return FP_SENSOR_RESULT_GENERAL_ERROR;
        }
        for (uint32_t i = 0; i < pixelCount; ++i) {
            data[i] = MOCK_CAPACITIVE_PIXEL_VALUE;
        }

        image->data = data;
        image->width = MOCK_CAPACITIVE_IMG_WIDTH;
        image->height = MOCK_CAPACITIVE_IMG_HEIGHT;
        image->format = FP_PIXEL_FORMAT_GRAY8;
        image->bitsPerPixel = BITS_PER_PIXEL_GRAY8;
        image->quality = MOCK_CAPACITIVE_IMAGE_QUALITY;
        image->timestampUs = 0;
        image->dataLen = pixelCount;
        return FP_SENSOR_RESULT_SUCCESS;
    }
    return FP_SENSOR_RESULT_BAD_PARAM;
}

static void MockCapacitiveFreeImage(FpSensorHandle *handle, FpSensorImage *image)
{
    (void)handle;
    if (image != NULL && image->data != NULL && image->dataLen > 0) {
        memset_s(image->data, image->dataLen, 0, image->dataLen);
        free(image->data);
        image->data = NULL;
        image->dataLen = 0;
    }
}

static const FpSensorInfo *MockCapacitiveGetInfo(FpSensorHandle *handle)
{
    (void)handle;
    static const FpSensorInfo info = {
        .vendor = "mock",
        .model = "capacitive",
        .hardwareVersion = "1.0",
        .type = FP_SENSOR_TYPE_CAPACITIVE,
        .capabilities = FP_CAP_FINGER_DETECT | FP_CAP_CAPTURE_IMAGE,
        .imageWidth = MOCK_CAPACITIVE_IMG_WIDTH,
        .imageHeight = MOCK_CAPACITIVE_IMG_HEIGHT,
        .pixelFormat = FP_PIXEL_FORMAT_GRAY8,
        .bitsPerPixel = BITS_PER_PIXEL_GRAY8,
        .defaultBrightness = 0,
        .defaultColor = 0,
        .navCenterX = 0,
        .navCenterY = 0,
        .navRadius = 0,
    };
    return &info;
}

__attribute__((visibility("default"))) const FpSensorPlugin *FpSensorPluginEntry(void)
{
    static const FpSensorPlugin plugin = {
        .version = FP_SENSOR_PLUGIN_VERSION,
        .create = MockCapacitiveCreate,
        .destroy = MockCapacitiveDestroy,
        .init = MockCapacitiveInit,
        .release = MockCapacitiveRelease,
        .testConnect = MockCapacitiveTestConnect,
        .detectFinger = MockCapacitiveDetectFinger,
        .captureImage = MockCapacitiveCaptureImage,
        .freeImage = MockCapacitiveFreeImage,
        .getInfo = MockCapacitiveGetInfo,
        .setIllumination = NULL,
        .detectDirty = NULL,
        .enterLowPower = NULL,
        .exitLowPower = NULL,
        .calibrate = NULL,
    };
    return &plugin;
}
