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
 * @file camera_stream.c
 *
 * @brief Implements the ICameraStream IDL interface by forwarding to the SoC
 * HAL_Camera_* functions.
 */

#include <securec.h>

#include "hdf_log.h"
#include "osal_mem.h"

#include "camera_service.h"

#define HDF_LOG_TAG camera_service_stream

static int32_t StreamRegisterStreamCallback(struct ICameraStream *self, uint32_t cameraId,
    struct ICameraStreamCallback *callbackObj)
{
    (void)self;
    if (callbackObj == NULL) {
        return CAMERA_RET_INVALID_ARG;
    }
    struct CameraServiceDevice *dev = CameraServiceAllocDevice(cameraId);
    if (dev == NULL) {
        return CAMERA_RET_NO_MEMORY;
    }
    dev->streamCallback = callbackObj;
    CameraServiceBridgeRegisterStream(cameraId);
    return CAMERA_RET_OK;
}

static int32_t StreamUnRegisterStreamCallback(struct ICameraStream *self, uint32_t cameraId)
{
    (void)self;
    struct CameraServiceDevice *dev = CameraServiceGetDevice(cameraId);
    if (dev == NULL || dev->streamCallback == NULL) {
        return CAMERA_RET_INVALID_ARG;
    }
    dev->streamCallback = NULL;
    CameraServiceBridgeUnRegisterStream(cameraId);
    return CAMERA_RET_OK;
}

static int32_t StreamCreateStreams(struct ICameraStream *self, uint32_t cameraId,
    const struct CameraStreamInfo *streamInfos, uint32_t streamInfosLen)
{
    (void)self;
    if (streamInfos == NULL || streamInfosLen == 0) {
        return CAMERA_RET_INVALID_ARG;
    }
    HalCamera_StreamInfo *halInfos = (HalCamera_StreamInfo *)OsalMemAlloc(
        sizeof(HalCamera_StreamInfo) * streamInfosLen);
    if (halInfos == NULL) {
        return CAMERA_RET_NO_MEMORY;
    }
    for (uint32_t i = 0; i < streamInfosLen; i++) {
        CameraServiceIdlToHalStreamInfo(&streamInfos[i], &halInfos[i]);
    }
    HalCamera_RetCode halRet = HAL_Camera_CreateStreams(cameraId, halInfos, streamInfosLen);
    OsalMemFree(halInfos);
    return CameraServiceHalToIdlRet(halRet);
}

static int32_t StreamReleaseStreams(struct ICameraStream *self, uint32_t cameraId,
    const int32_t *streamIds, uint32_t streamIdsLen)
{
    (void)self;
    if (streamIds == NULL || streamIdsLen == 0) {
        return CAMERA_RET_INVALID_ARG;
    }
    return CameraServiceHalToIdlRet(HAL_Camera_ReleaseStreams(cameraId, streamIds, streamIdsLen));
}

static int32_t StreamStartStreams(struct ICameraStream *self, uint32_t cameraId,
    const int32_t *streamIds, uint32_t streamIdsLen)
{
    (void)self;
    if (streamIds == NULL || streamIdsLen == 0) {
        return CAMERA_RET_INVALID_ARG;
    }
    return CameraServiceHalToIdlRet(HAL_Camera_StartStreams(cameraId, streamIds, streamIdsLen));
}

static int32_t StreamStopStreams(struct ICameraStream *self, uint32_t cameraId,
    const int32_t *streamIds, uint32_t streamIdsLen)
{
    (void)self;
    if (streamIds == NULL || streamIdsLen == 0) {
        return CAMERA_RET_INVALID_ARG;
    }
    return CameraServiceHalToIdlRet(HAL_Camera_StopStreams(cameraId, streamIds, streamIdsLen));
}

static int32_t StreamCapture(struct ICameraStream *self, uint32_t cameraId, int32_t streamId)
{
    (void)self;
    return CameraServiceHalToIdlRet(HAL_Camera_Capture(cameraId, streamId));
}

static int32_t StreamGetStreamProfileCount(struct ICameraStream *self, uint32_t cameraId,
    enum CameraStreamType streamType, uint32_t *count)
{
    (void)self;
    if (count == NULL) {
        return CAMERA_RET_INVALID_ARG;
    }
    return CameraServiceHalToIdlRet(HAL_Camera_GetStreamProfileCount(cameraId,
        CameraServiceIdlToHalStreamType(streamType), count));
}

static int32_t StreamGetStreamProfiles(struct ICameraStream *self, uint32_t cameraId,
    enum CameraStreamType streamType, struct CameraStreamProfile *profiles,
    uint32_t *profilesLen, uint32_t *count)
{
    (void)self;
    if (profiles == NULL || profilesLen == NULL || count == NULL || *profilesLen == 0) {
        return CAMERA_RET_INVALID_ARG;
    }
    uint32_t capacity = *profilesLen;
    /* Overflow guard: the capacity comes from the caller over IPC (P2 fix). */
    if (capacity > CAMERA_SERVICE_MAX_DEVICE) {
        return CAMERA_RET_INVALID_ARG;
    }
    /* Ask the HAL for the actual profile count first (P2 fix): converting
     * the full capacity would read uninitialized heap entries when the
     * caller passes a larger buffer than the actual profile count. */
    uint32_t actual = 0;
    HalCamera_RetCode halRet = HAL_Camera_GetStreamProfileCount(cameraId,
        CameraServiceIdlToHalStreamType(streamType), &actual);
    if (halRet != HAL_CAMERA_RET_OK) {
        return CameraServiceHalToIdlRet(halRet);
    }
    if (actual == 0) {
        *profilesLen = 0;
        *count = 0;
        return CAMERA_RET_OK;
    }
    if (actual > capacity) {
        actual = capacity;
    }
    HalCamera_StreamProfile *halProfiles = (HalCamera_StreamProfile *)OsalMemAlloc(
        sizeof(HalCamera_StreamProfile) * actual);
    if (halProfiles == NULL) {
        return CAMERA_RET_NO_MEMORY;
    }
    halRet = HAL_Camera_GetStreamProfiles(cameraId,
        CameraServiceIdlToHalStreamType(streamType), actual, halProfiles);
    if (halRet != HAL_CAMERA_RET_OK) {
        OsalMemFree(halProfiles);
        return CameraServiceHalToIdlRet(halRet);
    }
    /* Convert only the actual entries the HAL filled. */
    for (uint32_t i = 0; i < actual; i++) {
        CameraServiceHalToIdlStreamProfile(&halProfiles[i], &profiles[i]);
    }
    OsalMemFree(halProfiles);
    *profilesLen = actual;
    *count = actual;
    return CAMERA_RET_OK;
}

static int32_t StreamSetupStreamSetting(struct ICameraStream *self, uint32_t cameraId,
    int32_t streamId, enum CameraStreamSettingType type, const uint8_t *value, uint32_t valueLen)
{
    (void)self;
    if (value == NULL || valueLen == 0) {
        return CAMERA_RET_INVALID_ARG;
    }
    return CameraServiceHalToIdlRet(HAL_Camera_SetupStreamSetting(cameraId, streamId,
        CameraServiceIdlToHalStreamSetting(type), value, valueLen));
}

static int32_t StreamUpdateStreamSetting(struct ICameraStream *self, uint32_t cameraId,
    int32_t streamId, enum CameraStreamSettingType type, const uint8_t *value, uint32_t valueLen)
{
    (void)self;
    if (value == NULL || valueLen == 0) {
        return CAMERA_RET_INVALID_ARG;
    }
    return CameraServiceHalToIdlRet(HAL_Camera_UpdateStreamSetting(cameraId, streamId,
        CameraServiceIdlToHalStreamSetting(type), value, valueLen));
}

static int32_t StreamGetStreamActiveSetting(struct ICameraStream *self, uint32_t cameraId,
    int32_t streamId, enum CameraStreamSettingType type, uint8_t *value, uint32_t *valueLen)
{
    (void)self;
    if (value == NULL || valueLen == NULL || *valueLen == 0) {
        return CAMERA_RET_INVALID_ARG;
    }
    return CameraServiceHalToIdlRet(HAL_Camera_GetStreamActiveSetting(cameraId, streamId,
        CameraServiceIdlToHalStreamSetting(type), value, *valueLen));
}

static int32_t StreamGetVersion(struct ICameraStream *self, uint32_t *majorVer, uint32_t *minorVer)
{
    (void)self;
    if (majorVer == NULL || minorVer == NULL) {
        return CAMERA_RET_INVALID_ARG;
    }
    *majorVer = ICAMERA_STREAM_MAJOR_VERSION;
    *minorVer = ICAMERA_STREAM_MINOR_VERSION;
    return CAMERA_RET_OK;
}

struct ICameraStream *CameraServiceGetStreamIface(void)
{
    static struct ICameraStream stream;
    static bool inited = false;
    if (!inited) {
        stream.RegisterStreamCallback = StreamRegisterStreamCallback;
        stream.UnRegisterStreamCallback = StreamUnRegisterStreamCallback;
        stream.CreateStreams = StreamCreateStreams;
        stream.ReleaseStreams = StreamReleaseStreams;
        stream.StartStreams = StreamStartStreams;
        stream.StopStreams = StreamStopStreams;
        stream.Capture = StreamCapture;
        stream.GetStreamProfileCount = StreamGetStreamProfileCount;
        stream.GetStreamProfiles = StreamGetStreamProfiles;
        stream.SetupStreamSetting = StreamSetupStreamSetting;
        stream.UpdateStreamSetting = StreamUpdateStreamSetting;
        stream.GetStreamActiveSetting = StreamGetStreamActiveSetting;
        stream.GetVersion = StreamGetVersion;
        inited = true;
    }
    return &stream;
}
