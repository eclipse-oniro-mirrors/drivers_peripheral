/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

/**
 * @file camera_device.c
 *
 * @brief Implements the ICameraDevice IDL interface by forwarding to the SoC
 * HAL_Camera_* functions.
 */

#include "hdf_log.h"

#include "camera_service.h"

#define HDF_LOG_TAG camera_service_device

static int32_t DeviceOpenCamera(struct ICameraDevice *self, uint32_t cameraId)
{
    (void)self;
    return CameraServiceHalToIdlRet(HAL_Camera_OpenCamera(cameraId));
}

static int32_t DeviceCloseCamera(struct ICameraDevice *self, uint32_t cameraId)
{
    (void)self;
    return CameraServiceHalToIdlRet(HAL_Camera_CloseCamera(cameraId));
}

static int32_t DeviceRegisterDeviceCallback(struct ICameraDevice *self, uint32_t cameraId,
    struct ICameraDeviceCallback *callbackObj)
{
    (void)self;
    if (callbackObj == NULL) {
        return CAMERA_RET_INVALID_ARG;
    }
    struct CameraServiceDevice *dev = CameraServiceAllocDevice(cameraId);
    if (dev == NULL) {
        return CAMERA_RET_NO_MEMORY;
    }
    dev->deviceCallback = callbackObj;
    CameraServiceBridgeRegisterDevice(cameraId);
    return CAMERA_RET_OK;
}

static int32_t DeviceUnRegisterDeviceCallback(struct ICameraDevice *self, uint32_t cameraId)
{
    (void)self;
    struct CameraServiceDevice *dev = CameraServiceGetDevice(cameraId);
    if (dev == NULL || dev->deviceCallback == NULL) {
        return CAMERA_RET_INVALID_ARG;
    }
    dev->deviceCallback = NULL;
    CameraServiceBridgeUnRegisterDevice(cameraId);
    return CAMERA_RET_OK;
}

static int32_t DeviceUpdateSetting(struct ICameraDevice *self, uint32_t cameraId,
    enum CameraDeviceSettingType type, const uint8_t *value, uint32_t valueLen)
{
    (void)self;
    if (value == NULL || valueLen == 0) {
        return CAMERA_RET_INVALID_ARG;
    }
    return CameraServiceHalToIdlRet(HAL_Camera_UpdateSetting(cameraId,
        CameraServiceIdlToHalDevSetting(type), value, valueLen));
}

static int32_t DeviceGetAbility(struct ICameraDevice *self, uint32_t cameraId,
    enum CameraAbilityType type, uint8_t *value, uint32_t *valueLen)
{
    (void)self;
    if (value == NULL || valueLen == NULL || *valueLen == 0) {
        return CAMERA_RET_INVALID_ARG;
    }
    return CameraServiceHalToIdlRet(HAL_Camera_GetAbility(cameraId,
        CameraServiceIdlToHalAbility(type), value, *valueLen));
}

static int32_t DeviceGetActiveSetting(struct ICameraDevice *self, uint32_t cameraId,
    enum CameraDeviceSettingType type, uint8_t *value, uint32_t *valueLen)
{
    (void)self;
    if (value == NULL || valueLen == NULL || *valueLen == 0) {
        return CAMERA_RET_INVALID_ARG;
    }
    return CameraServiceHalToIdlRet(HAL_Camera_GetActiveSetting(cameraId,
        CameraServiceIdlToHalDevSetting(type), value, *valueLen));
}

static int32_t DeviceGetVersion(struct ICameraDevice *self, uint32_t *majorVer, uint32_t *minorVer)
{
    (void)self;
    if (majorVer == NULL || minorVer == NULL) {
        return CAMERA_RET_INVALID_ARG;
    }
    *majorVer = ICAMERA_DEVICE_MAJOR_VERSION;
    *minorVer = ICAMERA_DEVICE_MINOR_VERSION;
    return CAMERA_RET_OK;
}

struct ICameraDevice *CameraServiceGetDeviceIface(void)
{
    static struct ICameraDevice device;
    static bool inited = false;
    if (!inited) {
        device.OpenCamera = DeviceOpenCamera;
        device.CloseCamera = DeviceCloseCamera;
        device.RegisterDeviceCallback = DeviceRegisterDeviceCallback;
        device.UnRegisterDeviceCallback = DeviceUnRegisterDeviceCallback;
        device.UpdateSetting = DeviceUpdateSetting;
        device.GetAbility = DeviceGetAbility;
        device.GetActiveSetting = DeviceGetActiveSetting;
        device.GetVersion = DeviceGetVersion;
        inited = true;
    }
    return &device;
}
