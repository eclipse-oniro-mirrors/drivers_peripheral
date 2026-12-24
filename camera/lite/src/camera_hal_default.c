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
 * @file camera_hal_default.c
 *
 * @brief Default no-op stub of the SoC camera HAL (HAL_Camera_*).
 * Used when no SoC implementation is configured; every function returns
 * HAL_CAMERA_RET_DEVICE_ERROR. See lite_hal_config.gni for the selection rule.
 */

#include "camera_host.h"
#include "camera_device.h"
#include "camera_stream.h"

/* ===== host-level ===== */

HalCamera_RetCode HAL_Camera_RegisterStatusCallback(HalCamera_StatusCallback callback,
    void *userdata)
{
    (void)callback;
    (void)userdata;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_UnRegisterStatusCallback(HalCamera_StatusCallback callback)
{
    (void)callback;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_GetCameraCount(uint32_t *count)
{
    (void)count;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_GetCameraList(HalCamera_DeviceInfo *deviceList, uint32_t count)
{
    (void)deviceList;
    (void)count;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_Prelaunch(void)
{
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_SendVendorData(uint32_t cameraId, const void *data, uint32_t size)
{
    (void)cameraId;
    (void)data;
    (void)size;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_RegisterVendorDataCallback(uint32_t cameraId,
    HalCamera_VendorDataCallback callback, void *userdata)
{
    (void)cameraId;
    (void)callback;
    (void)userdata;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_UnRegisterVendorDataCallback(uint32_t cameraId,
    HalCamera_VendorDataCallback callback)
{
    (void)cameraId;
    (void)callback;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

/* ===== device-level ===== */

HalCamera_RetCode HAL_Camera_OpenCamera(uint32_t cameraId)
{
    (void)cameraId;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_CloseCamera(uint32_t cameraId)
{
    (void)cameraId;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_RegisterDeviceCallback(uint32_t cameraId,
    HalCamera_DeviceCallback callback, void *userdata)
{
    (void)cameraId;
    (void)callback;
    (void)userdata;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_UnRegisterDeviceCallback(uint32_t cameraId,
    HalCamera_DeviceCallback callback)
{
    (void)cameraId;
    (void)callback;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_UpdateSetting(uint32_t cameraId, HalCamera_DeviceSettingType type,
    const void *value, uint32_t size)
{
    (void)cameraId;
    (void)type;
    (void)value;
    (void)size;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_GetAbility(uint32_t cameraId, HalCamera_AbilityType type,
    void *value, uint32_t size)
{
    (void)cameraId;
    (void)type;
    (void)value;
    (void)size;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_GetActiveSetting(uint32_t cameraId, HalCamera_DeviceSettingType type,
    void *value, uint32_t size)
{
    (void)cameraId;
    (void)type;
    (void)value;
    (void)size;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

/* ===== stream-level ===== */

HalCamera_RetCode HAL_Camera_RegisterStreamCallback(uint32_t cameraId,
    HalCamera_StreamCallback callback, void *userdata)
{
    (void)cameraId;
    (void)callback;
    (void)userdata;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_UnRegisterStreamCallback(uint32_t cameraId,
    HalCamera_StreamCallback callback)
{
    (void)cameraId;
    (void)callback;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_CreateStreams(uint32_t cameraId,
    const HalCamera_StreamInfo *streamInfos, uint32_t count)
{
    (void)cameraId;
    (void)streamInfos;
    (void)count;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_ReleaseStreams(uint32_t cameraId, const int32_t *streamIds,
    uint32_t count)
{
    (void)cameraId;
    (void)streamIds;
    (void)count;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_StartStreams(uint32_t cameraId, const int32_t *streamIds,
    uint32_t streamCount)
{
    (void)cameraId;
    (void)streamIds;
    (void)streamCount;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_StopStreams(uint32_t cameraId, const int32_t *streamIds,
    uint32_t streamCount)
{
    (void)cameraId;
    (void)streamIds;
    (void)streamCount;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_Capture(uint32_t cameraId, int32_t streamId)
{
    (void)cameraId;
    (void)streamId;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_GetStreamProfileCount(uint32_t cameraId,
    HalCamera_StreamType streamType, uint32_t *count)
{
    (void)cameraId;
    (void)streamType;
    (void)count;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_GetStreamProfiles(uint32_t cameraId, HalCamera_StreamType streamType,
    uint32_t count, HalCamera_StreamProfile *profiles)
{
    (void)cameraId;
    (void)streamType;
    (void)count;
    (void)profiles;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_SetupStreamSetting(uint32_t cameraId, int32_t streamId,
    HalCamera_StreamSettingType type, const void *value, uint32_t size)
{
    (void)cameraId;
    (void)streamId;
    (void)type;
    (void)value;
    (void)size;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_UpdateStreamSetting(uint32_t cameraId, int32_t streamId,
    HalCamera_StreamSettingType type, const void *value, uint32_t size)
{
    (void)cameraId;
    (void)streamId;
    (void)type;
    (void)value;
    (void)size;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}

HalCamera_RetCode HAL_Camera_GetStreamActiveSetting(uint32_t cameraId, int32_t streamId,
    HalCamera_StreamSettingType type, void *value, uint32_t size)
{
    (void)cameraId;
    (void)streamId;
    (void)type;
    (void)value;
    (void)size;
    return HAL_CAMERA_RET_DEVICE_ERROR;
}
