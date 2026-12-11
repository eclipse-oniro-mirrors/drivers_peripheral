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

#ifndef SENSOR_PLUGIN_H
#define SENSOR_PLUGIN_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FP_SENSOR_PLUGIN_VERSION 2

/* Result codes aligned with framework ResultCode */
#define FP_SENSOR_RESULT_SUCCESS       0
#define FP_SENSOR_RESULT_GENERAL_ERROR 1
#define FP_SENSOR_RESULT_BAD_PARAM     2
#define FP_SENSOR_RESULT_NEED_INIT     6
#define FP_SENSOR_RESULT_BUSY         19
#define FP_SENSOR_RESULT_NOT_SUPPORT  20
#define FP_SENSOR_RESULT_NOT_DETECTED 21
#define FP_SENSOR_RESULT_TIMEOUT      25

/* Sensor types */
#define FP_SENSOR_TYPE_UNKNOWN     0
#define FP_SENSOR_TYPE_CAPACITIVE  1
#define FP_SENSOR_TYPE_OPTICAL     2
#define FP_SENSOR_TYPE_ULTRASONIC  3

/* Pixel formats */
#define FP_PIXEL_FORMAT_UNKNOWN 0
#define FP_PIXEL_FORMAT_GRAY8   1
#define FP_PIXEL_FORMAT_RAW8    2
#define FP_PIXEL_FORMAT_RAW16   3
#define FP_PIXEL_FORMAT_Y8      4

/* Capability bits */
#define FP_CAP_NONE             0
#define FP_CAP_FINGER_DETECT    (1U << 0)
#define FP_CAP_CAPTURE_IMAGE    (1U << 1)
#define FP_CAP_ILLUMINATION     (1U << 2)
#define FP_CAP_DIRTY_DETECT     (1U << 3)
#define FP_CAP_IMAGE_QUALITY    (1U << 4)
#define FP_CAP_NAVIGATION       (1U << 5)
#define FP_CAP_LOW_POWER_DETECT (1U << 8)

typedef struct {
    const char *vendor;
    const char *model;
    const char *hardwareVersion;
    uint32_t type;
    uint32_t capabilities;
    uint32_t imageWidth;
    uint32_t imageHeight;
    uint32_t pixelFormat;
    uint8_t bitsPerPixel;
    uint8_t defaultBrightness;
    uint32_t defaultColor;
    uint16_t navCenterX;
    uint16_t navCenterY;
    uint16_t navRadius;
} FpSensorInfo;

typedef struct {
    uint8_t *data;
    uint32_t width;
    uint32_t height;
    uint32_t format;
    uint8_t bitsPerPixel;
    uint8_t quality;
    uint64_t timestampUs;
    uint32_t dataLen;
} FpSensorImage;

typedef struct FpSensorHandle FpSensorHandle;

typedef struct {
    uint32_t version;

    /* Lifecycle (required) */
    FpSensorHandle *(*create)(void);
    void (*destroy)(FpSensorHandle *);
    int (*init)(FpSensorHandle *);
    void (*release)(FpSensorHandle *);
    int (*testConnect)(FpSensorHandle *);

    /* Core functions (required) */
    int (*detectFinger)(FpSensorHandle *, int *present);
    int (*captureImage)(FpSensorHandle *, FpSensorImage *image);
    void (*freeImage)(FpSensorHandle *, FpSensorImage *image);
    const FpSensorInfo *(*getInfo)(FpSensorHandle *);

    /* Optional functions (NULL = not supported) */
    int (*setIllumination)(FpSensorHandle *, int on);
    int (*detectDirty)(FpSensorHandle *, int *dirty);
    int (*enterLowPower)(FpSensorHandle *);
    int (*exitLowPower)(FpSensorHandle *);
    int (*calibrate)(FpSensorHandle *);
} FpSensorPlugin;

#define FP_SENSOR_PLUGIN_SYMBOL "FpSensorPluginEntry"

#ifdef __cplusplus
}
#endif

/*
 * ==========================================================================
 * REE Sensor Plugin Interface Contract (P2-2)
 * ==========================================================================
 * The following sections define the behavioral contract between the sensor
 * plugin (loaded via FP_SENSOR_PLUGIN_SYMBOL) and the fingerprint_auth
 * framework. Plugin implementations MUST comply with these rules.
 *
 * 1. Image Format Negotiation
 *    - The plugin declares its native output pixel format via
 *      FpSensorInfo.pixelFormat (returned by getInfo()).
 *    - Each captured image's FpSensorImage.format MUST match
 *      FpSensorInfo.pixelFormat declared by the same plugin.
 *    - The fingerprint algorithm expects a specific input format (typically
 *      FP_PIXEL_FORMAT_GRAY8). During init(), the framework calls getInfo()
 *      and compares the plugin's pixelFormat against the algorithm's
 *      expected format.
 *    - If the formats match, images are passed through to the algorithm
 *      without conversion.
 *    - If the formats do NOT match, the framework rejects the plugin and
 *      logs a format-mismatch error (including both the sensor format and
 *      the algorithm expected format). The framework does NOT perform
 *      runtime pixel-format conversion; compatibility is a load-time
 *      requirement.
 *    - The plugin MUST NOT change its pixelFormat value after init()
 *      succeeds; the format reported by getInfo() is immutable for the
 *      lifetime of the handle.
 *
 * 2. Error Recovery Contract (captureImage)
 *    - On captureImage() failure (return value != FP_SENSOR_RESULT_SUCCESS):
 *        a) The framework does NOT auto-retry. The error code is propagated
 *           directly to the upper layer (fingerprint auth service).
 *        b) The sensor hardware remains in a usable state; no re-init is
 *           required. The caller MAY retry captureImage() explicitly.
 *        c) The contents of the FpSensorImage output buffer are undefined
 *           on failure; the caller MUST NOT read image->data when the
 *           return code indicates an error.
 *    - FP_SENSOR_RESULT_BUSY: a capture is already in progress. The caller
 *      should wait for the previous capture to complete before retrying.
 *    - FP_SENSOR_RESULT_TIMEOUT: no finger detected within the capture
 *      window or the sensor is unresponsive. The caller should fall back
 *      to detectFinger() polling before re-attempting captureImage().
 *    - FP_SENSOR_RESULT_NEED_INIT: init() was not called or release() was
 *      called previously. The caller must re-init the sensor.
 *
 * 3. Plugin Version Backward Compatibility
 *    - FpSensorPlugin.version MUST equal FP_SENSOR_PLUGIN_VERSION
 *      (currently 2) at the time of plugin loading.
 *    - The framework checks the version field immediately after dlopen()/
 *      symbol lookup, BEFORE invoking any lifecycle function:
 *        - If plugin.version < FP_SENSOR_PLUGIN_VERSION: the framework
 *          refuses to load the plugin and logs an error recording both
 *          the expected version and the plugin's reported version.
 *        - If plugin.version > FP_SENSOR_PLUGIN_VERSION: same refusal
 *          behavior (forward incompatibility).
 *        - Only an exact version match (plugin.version == FP_SENSOR_PLUGIN_VERSION)
 *          is accepted.
 *    - The version field is a breaking-change sentinel. Bumping it signals
 *      that the ABI layout or behavioral semantics of FpSensorPlugin has
 *      changed in an incompatible way (e.g., reordered fields, changed
 *      signatures, removed mandatory functions).
 *    - Additive, backward-compatible changes (e.g., appending new optional
 *      function pointers at the end of FpSensorPlugin) do NOT require a
 *      version bump, because trailing NULL pointers are tolerated by the
 *      framework via NULL checks before invocation.
 *
 * 4. Lifecycle Call Ordering
 *    The framework enforces the following mandatory call sequence:
 *
 *      create() → init() → [detectFinger() → captureImage() → freeImage()]* → release() → destroy()
 *
 *    - create(): allocates the FpSensorHandle. No hardware I/O is performed.
 *    - init(): initializes sensor hardware and brings it to a ready state.
 *      Must be called before any core/optional function.
 *      Calling detectFinger()/captureImage() before init() returns
 *      FP_SENSOR_RESULT_NEED_INIT.
 *    - detectFinger(): SHOULD be called before captureImage(). Calling
 *      captureImage() without a prior successful detectFinger() (finger
 *      present == 1) returns FP_SENSOR_RESULT_NOT_DETECTED.
 *    - captureImage() → freeImage(): every successful captureImage() MUST
 *      be paired with a subsequent freeImage() to release the image buffer.
 *      Calling freeImage() on an uninitialized or already-freed image is
 *      a safe no-op (plugin should handle gracefully).
 *    - release(): de-initializes the sensor hardware. After release(),
 *      only init() (to re-initialize) or destroy() may be called. Calling
 *      captureImage() after release() (without re-init) returns
 *      FP_SENSOR_RESULT_NEED_INIT.
 *    - destroy(): frees the FpSensorHandle. The handle MUST NOT be used
 *      after destroy() returns.
 *    - init() idempotency: calling init() when already initialized returns
 *      FP_SENSOR_RESULT_SUCCESS without re-initializing hardware.
 *    - Outstanding image cleanup: if release() is called while an image
 *      from a previous captureImage() has not been freed, the framework
 *      calls freeImage() on that image before invoking release().
 * ==========================================================================
 */

#endif /* SENSOR_PLUGIN_H */
