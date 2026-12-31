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
 * @file camera_event_bridge.c
 *
 * @brief Implements the HAL event bridge of the lite camera HDI adapter.
 *
 * The four event source entries of the SoC HAL contract
 * (HAL_Camera_Register{Status,Device,Stream,VendorData}Callback) deliver the
 * device / stream events into the adapter; the bridge functions below map
 * the HAL payloads onto the IDL event structures and forward them to the
 * client callbacks stored by the IDL register methods. The payloads stay
 * valid only inside the callback (both contracts); the client must copy.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "securec.h"

#include "camera_device.h"
#include "camera_host.h"
#include "camera_service.h"
#include "camera_stream.h"

static enum CameraDeviceEventType MapHalDeviceEventType(HalCamera_DeviceEventType type)
{
    switch (type) {
        case HAL_CAMERA_DEVICE_EVENT_ERROR:
            return CAMERA_DEVICE_EVENT_ERROR;
        default:
            return CAMERA_DEVICE_EVENT_ERROR;
    }
}

static enum CameraStreamEventType MapHalStreamEventType(HalCamera_StreamEventType type)
{
    switch (type) {
        case HAL_CAMERA_STREAM_CB_FRAME_START:
            return CAMERA_STREAM_CB_FRAME_START;
        case HAL_CAMERA_STREAM_CB_FRAME_END:
            return CAMERA_STREAM_CB_FRAME_END;
        case HAL_CAMERA_STREAM_CB_ERROR:
            return CAMERA_STREAM_CB_ERROR;
        case HAL_CAMERA_STREAM_CB_FRAME_SHUTTER:
            return CAMERA_STREAM_CB_FRAME_SHUTTER;
        case HAL_CAMERA_STREAM_CB_CAPTURE_READY:
            return CAMERA_STREAM_CB_CAPTURE_READY;
        default:
            return CAMERA_STREAM_CB_ERROR;
    }
}

static enum CameraErrorType MapHalErrorType(int32_t halError)
{
    switch (halError) {
        case HAL_CAMERA_ERROR_REQUEST_TIMEOUT:
            return CAMERA_ERROR_REQ_TIMEOUT;
        case HAL_CAMERA_ERROR_DRIVER:
            return CAMERA_ERROR_DEVICE;
        case HAL_CAMERA_ERROR_DEVICE_DISCONNECT:
            return CAMERA_ERROR_ESHUTDOWN;
        case HAL_CAMERA_ERROR_FATAL:
        default:
            return CAMERA_ERROR_UNKNOWN;
    }
}

/* The HAL error code rides the event data by value: read, map and refill. */
static uint32_t RemapErrorPayload(const void *data, uint32_t dataLen, uint8_t *out, uint32_t outSize)
{
    if (data == NULL || dataLen != sizeof(int32_t) || out == NULL || outSize < sizeof(int32_t)) {
        return 0;
    }
    int32_t halError;
    (void)memcpy_s(&halError, sizeof(halError), data, sizeof(int32_t));
    int32_t idlError = (int32_t)MapHalErrorType(halError);
    (void)memcpy_s(out, outSize, &idlError, sizeof(int32_t));
    return sizeof(int32_t);
}

void CameraServiceBridgeOnStatus(uint32_t cameraId, HalCamera_Status status, void *userdata)
{
    (void)userdata;
    struct ICameraStatusCallback **slot = CameraServiceGetStatusCallbackSlot();
    if (*slot == NULL || (*slot)->OnCameraStatus == NULL) {
        return;
    }
    (void)(*slot)->OnCameraStatus(*slot, cameraId, CameraServiceHalToIdlStatus(status));
}

void CameraServiceBridgeOnDeviceEvent(uint32_t cameraId, HalCamera_DeviceEvent event, void *userdata)
{
    (void)userdata;
    struct CameraServiceDevice *dev = CameraServiceGetDevice(cameraId);
    if (dev == NULL || dev->deviceCallback == NULL || dev->deviceCallback->OnDeviceEvent == NULL) {
        return;
    }
    uint8_t payload[sizeof(int32_t)] = {0};
    struct CameraDeviceEvent idlEvent;
    idlEvent.type = MapHalDeviceEventType(event.type);
    idlEvent.data = payload;
    idlEvent.dataLen = RemapErrorPayload(event.data, event.dataLen, payload, sizeof(payload));
    (void)dev->deviceCallback->OnDeviceEvent(dev->deviceCallback, cameraId, &idlEvent);
}

void CameraServiceBridgeOnStreamEvent(uint32_t cameraId, int32_t streamId, HalCamera_StreamEvent event,
    void *userdata)
{
    (void)userdata;
    struct CameraServiceDevice *dev = CameraServiceGetDevice(cameraId);
    if (dev == NULL || dev->streamCallback == NULL || dev->streamCallback->OnStreamEvent == NULL) {
        return;
    }
    uint8_t payload[sizeof(int32_t)] = {0};
    struct CameraStreamEvent idlEvent;
    idlEvent.type = MapHalStreamEventType(event.type);
    idlEvent.data = payload;
    idlEvent.dataLen = RemapErrorPayload(event.data, event.dataLen, payload, sizeof(payload));
    (void)dev->streamCallback->OnStreamEvent(dev->streamCallback, cameraId, streamId, &idlEvent);
}

void CameraServiceBridgeOnVendorData(uint32_t cameraId, const void *data, uint32_t size, void *userdata)
{
    (void)userdata;
    struct CameraServiceDevice *dev = CameraServiceGetDevice(cameraId);
    if (dev == NULL || dev->vendorCallback == NULL || dev->vendorCallback->OnVendorData == NULL) {
        return;
    }
    const uint8_t *payload = (const uint8_t *)data;
    (void)dev->vendorCallback->OnVendorData(dev->vendorCallback, cameraId, payload, size);
}

/* Register linkage: hook the bridge onto the HAL after a successful IDL
 * registration (best effort: the stub SoC rejects it, the IDL semantics and
 * the stored callback stay untouched; events flow once the SoC arrives). */
void CameraServiceBridgeRegisterStatus(void)
{
    (void)HAL_Camera_RegisterStatusCallback(CameraServiceBridgeOnStatus, NULL);
}

void CameraServiceBridgeUnRegisterStatus(void)
{
    (void)HAL_Camera_UnRegisterStatusCallback(CameraServiceBridgeOnStatus);
}

void CameraServiceBridgeRegisterDevice(uint32_t cameraId)
{
    (void)HAL_Camera_RegisterDeviceCallback(cameraId, CameraServiceBridgeOnDeviceEvent, NULL);
}

void CameraServiceBridgeUnRegisterDevice(uint32_t cameraId)
{
    (void)HAL_Camera_UnRegisterDeviceCallback(cameraId, CameraServiceBridgeOnDeviceEvent);
}

void CameraServiceBridgeRegisterStream(uint32_t cameraId)
{
    (void)HAL_Camera_RegisterStreamCallback(cameraId, CameraServiceBridgeOnStreamEvent, NULL);
}

void CameraServiceBridgeUnRegisterStream(uint32_t cameraId)
{
    (void)HAL_Camera_UnRegisterStreamCallback(cameraId, CameraServiceBridgeOnStreamEvent);
}

void CameraServiceBridgeRegisterVendorData(uint32_t cameraId)
{
    (void)HAL_Camera_RegisterVendorDataCallback(cameraId, CameraServiceBridgeOnVendorData, NULL);
}

void CameraServiceBridgeUnRegisterVendorData(uint32_t cameraId)
{
    (void)HAL_Camera_UnRegisterVendorDataCallback(cameraId, CameraServiceBridgeOnVendorData);
}
