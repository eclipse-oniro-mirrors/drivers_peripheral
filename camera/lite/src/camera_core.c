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
 * @file camera_core.c
 *
 * @brief Type conversion and callback registry of the lite camera HDI adapter.
 */

#include <securec.h>
#include <string.h>

#include "hdf_log.h"
#include "osal_mem.h"

#include "camera_service.h"

#define HDF_LOG_TAG camera_service

static struct CameraServiceDevice g_devices[CAMERA_SERVICE_MAX_DEVICE];
static struct ICameraStatusCallback *g_statusCallback = NULL;

/* ============================ callback registry ============================ */

struct CameraServiceDevice *CameraServiceGetDevice(uint32_t cameraId)
{
    for (uint32_t i = 0; i < CAMERA_SERVICE_MAX_DEVICE; i++) {
        if (g_devices[i].used && g_devices[i].cameraId == cameraId) {
            return &g_devices[i];
        }
    }
    return NULL;
}

struct CameraServiceDevice *CameraServiceAllocDevice(uint32_t cameraId)
{
    struct CameraServiceDevice *dev = CameraServiceGetDevice(cameraId);
    if (dev != NULL) {
        return dev;
    }
    for (uint32_t i = 0; i < CAMERA_SERVICE_MAX_DEVICE; i++) {
        if (!g_devices[i].used) {
            (void)memset_s(&g_devices[i], sizeof(g_devices[i]), 0, sizeof(g_devices[i]));
            g_devices[i].used = true;
            g_devices[i].cameraId = cameraId;
            return &g_devices[i];
        }
    }
    return NULL;
}

struct ICameraStatusCallback **CameraServiceGetStatusCallbackSlot(void)
{
    return &g_statusCallback;
}

/* ============================ RetCode mapping ============================ */

HalCamera_RetCode CameraServiceIdlToHalRet(int32_t idlRet)
{
    switch (idlRet) {
        case CAMERA_RET_OK:
            return HAL_CAMERA_RET_OK;
        case CAMERA_RET_INVALID_ARG:
            return HAL_CAMERA_RET_INVALID_ARG;
        case CAMERA_RET_BUSY:
            return HAL_CAMERA_RET_BUSY;
        case CAMERA_RET_NO_MEMORY:
            return HAL_CAMERA_RET_NO_MEMORY;
        case CAMERA_RET_CLOSED:
            return HAL_CAMERA_RET_CLOSED;
        default:
            return HAL_CAMERA_RET_DEVICE_ERROR;
    }
}

int32_t CameraServiceHalToIdlRet(HalCamera_RetCode halRet)
{
    switch (halRet) {
        case HAL_CAMERA_RET_OK:
            return CAMERA_RET_OK;
        case HAL_CAMERA_RET_INVALID_ARG:
            return CAMERA_RET_INVALID_ARG;
        case HAL_CAMERA_RET_BUSY:
            return CAMERA_RET_BUSY;
        case HAL_CAMERA_RET_NO_MEMORY:
            return CAMERA_RET_NO_MEMORY;
        case HAL_CAMERA_RET_CLOSED:
            return CAMERA_RET_CLOSED;
        default:
            return CAMERA_RET_INVALID_ARG;
    }
}

/* ============================ enum mapping ============================ */

enum CameraStatus CameraServiceHalToIdlStatus(HalCamera_Status status)
{
    switch (status) {
        case HAL_CAMERA_STATUS_AVAILABLE:
            return CAMERA_STATUS_AVAILABLE;
        default:
            return CAMERA_STATUS_UNAVAILABLE;
    }
}

enum CameraStreamType CameraServiceHalToIdlStreamType(HalCamera_StreamType type)
{
    switch (type) {
        case HAL_CAMERA_STREAM_TYPE_PREVIEW:
            return CAMERA_STREAM_PREVIEW;
        case HAL_CAMERA_STREAM_TYPE_VIDEO:
            return CAMERA_STREAM_RECORD;
        case HAL_CAMERA_STREAM_TYPE_STILL_CAPTURE:
            return CAMERA_STREAM_CAPTURE;
        default:
            return CAMERA_STREAM_PREVIEW;
    }
}

HalCamera_StreamType CameraServiceIdlToHalStreamType(enum CameraStreamType type)
{
    switch (type) {
        case CAMERA_STREAM_PREVIEW:
            return HAL_CAMERA_STREAM_TYPE_PREVIEW;
        case CAMERA_STREAM_RECORD:
            return HAL_CAMERA_STREAM_TYPE_VIDEO;
        case CAMERA_STREAM_CAPTURE:
            return HAL_CAMERA_STREAM_TYPE_STILL_CAPTURE;
        default:
            return HAL_CAMERA_STREAM_TYPE_PREVIEW;
    }
}

enum CameraFormat CameraServiceHalToIdlFormat(HalCamera_Format format)
{
    switch (format) {
        case HAL_CAMERA_FORMAT_YUV420_SP_NV21:
            return CAMERA_FORMAT_NV21;
        case HAL_CAMERA_FORMAT_YUV420_SP_NV12:
            return CAMERA_FORMAT_NV12;
        case HAL_CAMERA_FORMAT_JPEG:
            return CAMERA_FORMAT_MAX; /* IDL has no JPEG */
        case HAL_CAMERA_FORMAT_H264:
            return CAMERA_FORMAT_MAX; /* IDL has no H264 */
        default:
            return CAMERA_FORMAT_NONE;
    }
}

HalCamera_Format CameraServiceIdlToHalFormat(enum CameraFormat format)
{
    switch (format) {
        case CAMERA_FORMAT_NV12:
            return HAL_CAMERA_FORMAT_YUV420_SP_NV12;
        case CAMERA_FORMAT_NV21:
            return HAL_CAMERA_FORMAT_YUV420_SP_NV21;
        default:
            return HAL_CAMERA_FORMAT_YUV420_SP_NV12;
    }
}

enum CameraConnection CameraServiceHalToIdlConnection(HalCamera_Connection conn)
{
    switch (conn) {
        case HAL_CAMERA_CONNECTION_BUILT_IN:
            return CAMERA_CONNECTION_BUILTIN;
        case HAL_CAMERA_CONNECTION_USB_PLUGIN:
            return CAMERA_CONNECTION_USB;
        case HAL_CAMERA_CONNECTION_REMOTE:
            return CAMERA_CONNECTION_REMOTE;
        default:
            return CAMERA_CONNECTION_BUILTIN;
    }
}

enum CameraPosition CameraServiceHalToIdlPosition(HalCamera_Position pos)
{
    switch (pos) {
        case HAL_CAMERA_POSITION_BACK:
            return CAMERA_POSITION_BACK;
        case HAL_CAMERA_POSITION_FRONT:
            return CAMERA_POSITION_FRONT;
        default:
            return CAMERA_POSITION_OTHER;
    }
}

enum CameraType CameraServiceHalToIdlType(HalCamera_CameraType type)
{
    switch (type) {
        case HAL_CAMERA_TYPE_WIDE_ANGLE:
            return CAMERA_TYPE_WIDE_ANGLE;
        case HAL_CAMERA_TYPE_ULTRA_WIDE:
            return CAMERA_TYPE_ULTRA_WIDE;
        case HAL_CAMERA_TYPE_TELEPHOTO:
            return CAMERA_TYPE_TELEPHOTO;
        default:
            return CAMERA_TYPE_UNSPECIFIED;
    }
}

enum CameraAbilityType CameraServiceHalToIdlAbility(HalCamera_AbilityType type)
{
    /* Values are aligned; direct cast works. */
    return (enum CameraAbilityType)type;
}

HalCamera_AbilityType CameraServiceIdlToHalAbility(enum CameraAbilityType type)
{
    return (HalCamera_AbilityType)type;
}

enum CameraDeviceSettingType CameraServiceHalToIdlDevSetting(HalCamera_DeviceSettingType type)
{
    return (enum CameraDeviceSettingType)type;
}

HalCamera_DeviceSettingType CameraServiceIdlToHalDevSetting(enum CameraDeviceSettingType type)
{
    return (HalCamera_DeviceSettingType)type;
}

enum CameraStreamSettingType CameraServiceHalToIdlStreamSetting(HalCamera_StreamSettingType type)
{
    return (enum CameraStreamSettingType)type;
}

HalCamera_StreamSettingType CameraServiceIdlToHalStreamSetting(enum CameraStreamSettingType type)
{
    return (HalCamera_StreamSettingType)type;
}

/* ============================ struct conversion ============================ */

int32_t CameraServiceHalToIdlDeviceInfo(const HalCamera_DeviceInfo *hal,
    struct CameraDeviceInfo *idl)
{
    if (hal == NULL || idl == NULL) {
        return CAMERA_RET_INVALID_ARG;
    }
    idl->cameraId = hal->cameraId;
    size_t nameLen = 0;
    while (nameLen < sizeof(hal->name) && hal->name[nameLen] != '\0') {
        nameLen++;
    }
    idl->name = (char *)OsalMemAlloc(nameLen + 1);
    if (idl->name == NULL) {
        return CAMERA_RET_NO_MEMORY;
    }
    if (memcpy_s(idl->name, nameLen + 1, hal->name, nameLen) != EOK) {
        OsalMemFree(idl->name);
        idl->name = NULL;
        return CAMERA_RET_INVALID_ARG;
    }
    idl->name[nameLen] = '\0';
    idl->connection = CameraServiceHalToIdlConnection(hal->connection);
    idl->position = CameraServiceHalToIdlPosition(hal->position);
    idl->type = CameraServiceHalToIdlType(hal->type);
    idl->sensorWidth = hal->sensorWidth;
    idl->sensorHeight = hal->sensorHeight;
    idl->sensorOrientation = hal->sensorOrientation;
    return CAMERA_RET_OK;
}

void CameraServiceIdlToHalDeviceInfo(const struct CameraDeviceInfo *idl,
    HalCamera_DeviceInfo *hal)
{
    if (idl == NULL || hal == NULL) {
        return;
    }
    hal->cameraId = idl->cameraId;
    if (idl->name != NULL) {
        size_t nameLen = strlen(idl->name);
        if (nameLen >= sizeof(hal->name)) {
            nameLen = sizeof(hal->name) - 1;
        }
        (void)memcpy_s(hal->name, sizeof(hal->name), idl->name, nameLen);
        hal->name[nameLen] = '\0';
    } else {
        hal->name[0] = '\0';
    }
    hal->connection = HAL_CAMERA_CONNECTION_BUILT_IN;
    hal->position = HAL_CAMERA_POSITION_UNSPECIFIED;
    hal->type = HAL_CAMERA_TYPE_DEFAULT;
    hal->sensorWidth = idl->sensorWidth;
    hal->sensorHeight = idl->sensorHeight;
    hal->sensorOrientation = idl->sensorOrientation;
}

void CameraServiceHalToIdlStreamProfile(const HalCamera_StreamProfile *hal,
    struct CameraStreamProfile *idl)
{
    if (hal == NULL || idl == NULL) {
        return;
    }
    idl->format = CameraServiceHalToIdlFormat(hal->format);
    idl->width = (uint32_t)hal->width;
    idl->height = (uint32_t)hal->height;
    idl->fps = (uint32_t)hal->maxFps;
}

void CameraServiceIdlToHalStreamInfo(const struct CameraStreamInfo *idl,
    HalCamera_StreamInfo *hal)
{
    if (idl == NULL || hal == NULL) {
        return;
    }
    (void)memset_s(hal, sizeof(HalCamera_StreamInfo), 0, sizeof(HalCamera_StreamInfo));
    hal->streamId = idl->streamId;
    hal->profile.width = (int32_t)idl->profile.width;
    hal->profile.height = (int32_t)idl->profile.height;
    hal->profile.format = CameraServiceIdlToHalFormat(idl->profile.format);
    hal->profile.minFps = 0;
    hal->profile.maxFps = (uint16_t)idl->profile.fps;
    hal->profile.streamType = HAL_CAMERA_STREAM_TYPE_PREVIEW; /* caller sets the real type */
    hal->surfaceId = idl->surfaceId;
    hal->thumbnailSurfaceId = 0; /* IDL has no thumbnail field */
}
