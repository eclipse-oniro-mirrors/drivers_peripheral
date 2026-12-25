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
 * @file camera_host.c
 *
 * @brief Implements the ICameraHost IDL interface by forwarding to the SoC
 * HAL_Camera_* functions (the self-contained HAL contract).
 */

#include <securec.h>

#include "hdf_log.h"
#include "osal_mem.h"

#include "camera_service.h"

#define HDF_LOG_TAG camera_service_host

/* ============================ callback bridges ============================ */

/* ============================ ICameraHost ============================ */

static int32_t HostRegisterStatusCallback(struct ICameraHost *self,
    struct ICameraStatusCallback *callbackObj)
{
    (void)self;
    if (callbackObj == NULL) {
        return CAMERA_RET_INVALID_ARG;
    }
    struct ICameraStatusCallback **slot = CameraServiceGetStatusCallbackSlot();
    *slot = callbackObj;
    /* Hook the HAL event bridge (best effort, see camera_event_bridge.c). */
    CameraServiceBridgeRegisterStatus();
    return CAMERA_RET_OK;
}

static int32_t HostUnRegisterStatusCallback(struct ICameraHost *self)
{
    (void)self;
    struct ICameraStatusCallback **slot = CameraServiceGetStatusCallbackSlot();
    if (*slot == NULL) {
        return CAMERA_RET_INVALID_ARG;
    }
    *slot = NULL;
    CameraServiceBridgeUnRegisterStatus();
    return CAMERA_RET_OK;
}

static int32_t HostGetCameraCount(struct ICameraHost *self, uint32_t *count)
{
    (void)self;
    if (count == NULL) {
        return CAMERA_RET_INVALID_ARG;
    }
    return CameraServiceHalToIdlRet(HAL_Camera_GetCameraCount(count));
}

static int32_t HostGetCameraList(struct ICameraHost *self, struct CameraDeviceInfo *deviceList,
    uint32_t *deviceListLen, uint32_t *count)
{
    (void)self;
    if (deviceList == NULL || deviceListLen == NULL || count == NULL || *deviceListLen == 0) {
        return CAMERA_RET_INVALID_ARG;
    }
    uint32_t capacity = *deviceListLen;
    /* Overflow guard: the capacity comes from the caller over IPC (P2 fix). */
    if (capacity > CAMERA_SERVICE_MAX_DEVICE) {
        return CAMERA_RET_INVALID_ARG;
    }
    /* Ask the HAL for the actual device count first (P1 fix): converting
     * the full capacity would read uninitialized heap entries when the
     * caller passes a larger buffer than the actual device count. */
    uint32_t actual = 0;
    HalCamera_RetCode halRet = HAL_Camera_GetCameraCount(&actual);
    if (halRet != HAL_CAMERA_RET_OK) {
        return CameraServiceHalToIdlRet(halRet);
    }
    if (actual == 0) {
        *deviceListLen = 0;
        *count = 0;
        return CAMERA_RET_OK;
    }
    if (actual > capacity) {
        actual = capacity;
    }
    HalCamera_DeviceInfo *halList = (HalCamera_DeviceInfo *)OsalMemAlloc(
        sizeof(HalCamera_DeviceInfo) * actual);
    if (halList == NULL) {
        return CAMERA_RET_NO_MEMORY;
    }
    halRet = HAL_Camera_GetCameraList(halList, actual);
    if (halRet != HAL_CAMERA_RET_OK) {
        OsalMemFree(halList);
        return CameraServiceHalToIdlRet(halRet);
    }
    for (uint32_t i = 0; i < actual; i++) {
        int32_t ret = CameraServiceHalToIdlDeviceInfo(&halList[i], &deviceList[i]);
        if (ret != CAMERA_RET_OK) {
            for (uint32_t j = 0; j < i; j++) {
                OsalMemFree(deviceList[j].name);
                deviceList[j].name = NULL;
            }
            OsalMemFree(halList);
            return ret;
        }
    }
    OsalMemFree(halList);
    *deviceListLen = actual;
    *count = actual;
    return CAMERA_RET_OK;
}

static int32_t HostPrelaunch(struct ICameraHost *self)
{
    (void)self;
    return CameraServiceHalToIdlRet(HAL_Camera_Prelaunch());
}

static int32_t HostSendVendorData(struct ICameraHost *self, uint32_t cameraId,
    const uint8_t *data, uint32_t dataLen)
{
    (void)self;
    if (data == NULL || dataLen == 0) {
        return CAMERA_RET_INVALID_ARG;
    }
    return CameraServiceHalToIdlRet(HAL_Camera_SendVendorData(cameraId, data, dataLen));
}

static int32_t HostRegisterVendorDataCallback(struct ICameraHost *self, uint32_t cameraId,
    struct ICameraVendorDataCallback *callbackObj)
{
    (void)self;
    if (callbackObj == NULL) {
        return CAMERA_RET_INVALID_ARG;
    }
    struct CameraServiceDevice *dev = CameraServiceAllocDevice(cameraId);
    if (dev == NULL) {
        return CAMERA_RET_NO_MEMORY;
    }
    dev->vendorCallback = callbackObj;
    CameraServiceBridgeRegisterVendorData(cameraId);
    return CAMERA_RET_OK;
}

static int32_t HostUnRegisterVendorDataCallback(struct ICameraHost *self, uint32_t cameraId)
{
    (void)self;
    struct CameraServiceDevice *dev = CameraServiceGetDevice(cameraId);
    if (dev == NULL || dev->vendorCallback == NULL) {
        return CAMERA_RET_INVALID_ARG;
    }
    dev->vendorCallback = NULL;
    CameraServiceBridgeUnRegisterVendorData(cameraId);
    return CAMERA_RET_OK;
}

static int32_t HostGetVersion(struct ICameraHost *self, uint32_t *majorVer, uint32_t *minorVer)
{
    (void)self;
    if (majorVer == NULL || minorVer == NULL) {
        return CAMERA_RET_INVALID_ARG;
    }
    *majorVer = ICAMERA_HOST_MAJOR_VERSION;
    *minorVer = ICAMERA_HOST_MINOR_VERSION;
    return CAMERA_RET_OK;
}

struct ICameraHost *CameraServiceGetHost(void)
{
    static struct ICameraHost host;
    static bool inited = false;
    if (!inited) {
        host.RegisterStatusCallback = HostRegisterStatusCallback;
        host.UnRegisterStatusCallback = HostUnRegisterStatusCallback;
        host.GetCameraCount = HostGetCameraCount;
        host.GetCameraList = HostGetCameraList;
        host.Prelaunch = HostPrelaunch;
        host.SendVendorData = HostSendVendorData;
        host.RegisterVendorDataCallback = HostRegisterVendorDataCallback;
        host.UnRegisterVendorDataCallback = HostUnRegisterVendorDataCallback;
        host.GetVersion = HostGetVersion;
        inited = true;
    }
    return &host;
}
