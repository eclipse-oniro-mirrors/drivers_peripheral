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

#define MOCK_OPTICAL_IMG_WIDTH 256
#define MOCK_OPTICAL_IMG_HEIGHT 360
#define MOCK_OPTICAL_PIXEL_VALUE 0x80
#define MOCK_OPTICAL_DEFAULT_BRIGHTNESS 128
#define MOCK_OPTICAL_IMAGE_QUALITY 60
#define BITS_PER_PIXEL_GRAY8 8

struct FpSensorHandle {
    int initialized;
    int illuminationOn;
};

static FpSensorHandle *MockOpticalCreate(void)
{
    FpSensorHandle *handle = (FpSensorHandle *)malloc(sizeof(*handle));
    if (handle != NULL) {
        handle->initialized = 0;
        handle->illuminationOn = 0;
    }
    return handle;
}

static void MockOpticalDestroy(FpSensorHandle *handle)
{
    if (handle != NULL) {
        free(handle);
        handle = NULL;
    }
}

static int MockOpticalInit(FpSensorHandle *handle)
{
    if (handle == NULL) {
        return FP_SENSOR_RESULT_BAD_PARAM;
    }
    handle->initialized = 1;
    return FP_SENSOR_RESULT_SUCCESS;
}

static void MockOpticalRelease(FpSensorHandle *handle)
{
    if (handle != NULL) {
        handle->illuminationOn = 0;
        handle->initialized = 0;
    }
}

static int MockOpticalTestConnect(FpSensorHandle *handle)
{
    (void)handle;
    return FP_SENSOR_RESULT_SUCCESS;
}

static int MockOpticalDetectFinger(FpSensorHandle *handle, int *present)
{
    (void)handle;
    if (present == NULL) {
        return FP_SENSOR_RESULT_BAD_PARAM;
    }
    *present = 1;
    return FP_SENSOR_RESULT_SUCCESS;
}

static int MockOpticalCaptureImage(FpSensorHandle *handle, FpSensorImage *image)
{
    if (handle == NULL || image == NULL) {
        return FP_SENSOR_RESULT_BAD_PARAM;
    }
    if (!handle->initialized) {
        return FP_SENSOR_RESULT_NEED_INIT;
    }

    uint32_t width = MOCK_OPTICAL_IMG_WIDTH;
    uint32_t height = MOCK_OPTICAL_IMG_HEIGHT;
    if (width > 0 && height > 0 && width <= UINT32_MAX / height) {
        uint32_t pixelCount = width * height;
        uint8_t *data = (uint8_t *)malloc(pixelCount);
        if (data == NULL) {
            return FP_SENSOR_RESULT_GENERAL_ERROR;
        }
        for (uint32_t i = 0; i < pixelCount; ++i) {
            data[i] = MOCK_OPTICAL_PIXEL_VALUE;
        }

        image->data = data;
        image->width = MOCK_OPTICAL_IMG_WIDTH;
        image->height = MOCK_OPTICAL_IMG_HEIGHT;
        image->format = FP_PIXEL_FORMAT_GRAY8;
        image->bitsPerPixel = BITS_PER_PIXEL_GRAY8;
        image->quality = MOCK_OPTICAL_IMAGE_QUALITY;
        image->timestampUs = 0;
        image->dataLen = pixelCount;
        return FP_SENSOR_RESULT_SUCCESS;
    }
    return FP_SENSOR_RESULT_BAD_PARAM;
}

static void MockOpticalFreeImage(FpSensorHandle *handle, FpSensorImage *image)
{
    (void)handle;
    if (image != NULL && image->data != NULL && image->dataLen > 0) {
        memset_s(image->data, image->dataLen, 0, image->dataLen);
        free(image->data);
        image->data = NULL;
        image->dataLen = 0;
    }
}

static const FpSensorInfo *MockOpticalGetInfo(FpSensorHandle *handle)
{
    (void)handle;
    static const FpSensorInfo info = {
        .vendor = "mock",
        .model = "optical",
        .hardwareVersion = "1.0",
        .type = FP_SENSOR_TYPE_OPTICAL,
        .capabilities = FP_CAP_FINGER_DETECT | FP_CAP_CAPTURE_IMAGE | FP_CAP_ILLUMINATION,
        .imageWidth = MOCK_OPTICAL_IMG_WIDTH,
        .imageHeight = MOCK_OPTICAL_IMG_HEIGHT,
        .pixelFormat = FP_PIXEL_FORMAT_GRAY8,
        .bitsPerPixel = BITS_PER_PIXEL_GRAY8,
        .defaultBrightness = MOCK_OPTICAL_DEFAULT_BRIGHTNESS,
        .defaultColor = 0,
        .navCenterX = 0,
        .navCenterY = 0,
        .navRadius = 0,
    };
    return &info;
}

static int MockOpticalSetIllumination(FpSensorHandle *handle, int on)
{
    if (handle == NULL) {
        return FP_SENSOR_RESULT_BAD_PARAM;
    }
    handle->illuminationOn = on;
    return FP_SENSOR_RESULT_SUCCESS;
}

__attribute__((visibility("default"))) const FpSensorPlugin *FpSensorPluginEntry(void)
{
    static const FpSensorPlugin plugin = {
        .version = FP_SENSOR_PLUGIN_VERSION,
        .create = MockOpticalCreate,
        .destroy = MockOpticalDestroy,
        .init = MockOpticalInit,
        .release = MockOpticalRelease,
        .testConnect = MockOpticalTestConnect,
        .detectFinger = MockOpticalDetectFinger,
        .captureImage = MockOpticalCaptureImage,
        .freeImage = MockOpticalFreeImage,
        .getInfo = MockOpticalGetInfo,
        .setIllumination = MockOpticalSetIllumination,
        .detectDirty = NULL,
        .enterLowPower = NULL,
        .exitLowPower = NULL,
        .calibrate = NULL,
    };
    return &plugin;
}
