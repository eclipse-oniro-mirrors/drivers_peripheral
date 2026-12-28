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
 * @file camera_service.h
 *
 * @brief Internal type conversion and service objects of the lite camera HDI adapter.
 *
 * The HAL public API (interfaces/include/camera_hal_*.h, HalCamera_* types) is
 * self-contained and independent of the IDL. The IDL types (generated from
 * CameraTypes.idl) have DIFFERENT enum values and struct layouts. This header
 * declares the conversion functions between the two type sets, plus the callback
 * registry shared by the interface implementations.
 *
 * SoC contract: the HAL headers ARE the SoC contract; the chip team implements
 * the HAL_Camera_* functions declared there.
 */

#ifndef CAMERA_SERVICE_H
#define CAMERA_SERVICE_H

#include <stdbool.h>
#include <stdint.h>

#include "v1_0/icamera_host.h"
#include "v1_0/icamera_device.h"
#include "v1_0/icamera_stream.h"
#include "v1_0/icamera_status_callback.h"
#include "v1_0/icamera_device_callback.h"
#include "v1_0/icamera_stream_callback.h"
#include "v1_0/icamera_vendor_data_callback.h"

#include "camera_hal_types.h"
#include "camera_host.h"
#include "camera_device.h"
#include "camera_stream.h"

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* Camera devices tracked by the callback registry. */
#define CAMERA_SERVICE_MAX_DEVICE 8

/* ===== enum value mapping: HAL <-> IDL ===== */

HalCamera_RetCode CameraServiceIdlToHalRet(int32_t idlRet);
int32_t CameraServiceHalToIdlRet(HalCamera_RetCode halRet);
enum CameraStatus CameraServiceHalToIdlStatus(HalCamera_Status status);
enum CameraStreamType CameraServiceHalToIdlStreamType(HalCamera_StreamType type);
HalCamera_StreamType CameraServiceIdlToHalStreamType(enum CameraStreamType type);
enum CameraFormat CameraServiceHalToIdlFormat(HalCamera_Format format);
HalCamera_Format CameraServiceIdlToHalFormat(enum CameraFormat format);
enum CameraConnection CameraServiceHalToIdlConnection(HalCamera_Connection conn);
enum CameraPosition CameraServiceHalToIdlPosition(HalCamera_Position pos);
enum CameraType CameraServiceHalToIdlType(HalCamera_CameraType type);
enum CameraAbilityType CameraServiceHalToIdlAbility(HalCamera_AbilityType type);
HalCamera_AbilityType CameraServiceIdlToHalAbility(enum CameraAbilityType type);
enum CameraDeviceSettingType CameraServiceHalToIdlDevSetting(HalCamera_DeviceSettingType type);
HalCamera_DeviceSettingType CameraServiceIdlToHalDevSetting(enum CameraDeviceSettingType type);
enum CameraStreamSettingType CameraServiceHalToIdlStreamSetting(HalCamera_StreamSettingType type);
HalCamera_StreamSettingType CameraServiceIdlToHalStreamSetting(enum CameraStreamSettingType type);

/* ===== struct conversion: HAL <-> IDL ===== */

/* HalCamera name[32] -> IDL String (allocated, caller frees with OsalMemFree) */
int32_t CameraServiceHalToIdlDeviceInfo(const HalCamera_DeviceInfo *hal,
    struct CameraDeviceInfo *idl);
/* IDL String -> HalCamera name[32] (truncated at 31) */
void CameraServiceIdlToHalDeviceInfo(const struct CameraDeviceInfo *idl,
    HalCamera_DeviceInfo *hal);
void CameraServiceHalToIdlStreamProfile(const HalCamera_StreamProfile *hal,
    struct CameraStreamProfile *idl);
void CameraServiceIdlToHalStreamInfo(const struct CameraStreamInfo *idl,
    HalCamera_StreamInfo *hal);

/* ===== callback registry ===== */

struct CameraServiceDevice {
    bool used;
    uint32_t cameraId;
    struct ICameraDeviceCallback *deviceCallback;
    struct ICameraStreamCallback *streamCallback;
    struct ICameraVendorDataCallback *vendorCallback;
};

struct CameraServiceDevice *CameraServiceGetDevice(uint32_t cameraId);
struct CameraServiceDevice *CameraServiceAllocDevice(uint32_t cameraId);
struct ICameraStatusCallback **CameraServiceGetStatusCallbackSlot(void);

/* ---- HAL event bridge (camera_event_bridge.c) ----
 * The bridge forwards the SoC HAL events (status / device / stream / vendor
 * data) onto the client callbacks stored by the IDL register methods. The
 * register linkage helpers are best effort: a stub SoC rejects the HAL
 * registration without failing the IDL semantics. */
void CameraServiceBridgeOnStatus(uint32_t cameraId, HalCamera_Status status, void *userdata);
void CameraServiceBridgeOnDeviceEvent(uint32_t cameraId, HalCamera_DeviceEvent event, void *userdata);
void CameraServiceBridgeOnStreamEvent(uint32_t cameraId, int32_t streamId, HalCamera_StreamEvent event,
    void *userdata);
void CameraServiceBridgeOnVendorData(uint32_t cameraId, const void *data, uint32_t size, void *userdata);
void CameraServiceBridgeRegisterStatus(void);
void CameraServiceBridgeUnRegisterStatus(void);
void CameraServiceBridgeRegisterDevice(uint32_t cameraId);
void CameraServiceBridgeUnRegisterDevice(uint32_t cameraId);
void CameraServiceBridgeRegisterStream(uint32_t cameraId);
void CameraServiceBridgeUnRegisterStream(uint32_t cameraId);
void CameraServiceBridgeRegisterVendorData(uint32_t cameraId);
void CameraServiceBridgeUnRegisterVendorData(uint32_t cameraId);

/* ===== interface object singletons ===== */

struct ICameraHost *CameraServiceGetHost(void);
struct ICameraDevice *CameraServiceGetDeviceIface(void);
struct ICameraStream *CameraServiceGetStreamIface(void);

/* dlopen entry symbols (defined in the src/camera_*_entry.c files). */
struct ICameraHost *CameraHostImplGetInstance(void);
void CameraHostImplRelease(struct ICameraHost *instance);
struct ICameraDevice *CameraDeviceImplGetInstance(void);
void CameraDeviceImplRelease(struct ICameraDevice *instance);
struct ICameraStream *CameraStreamImplGetInstance(void);
void CameraStreamImplRelease(struct ICameraStream *instance);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* CAMERA_SERVICE_H */
