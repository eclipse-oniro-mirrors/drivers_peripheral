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

#include "sensor_plugin.h"
#include "fpc_define.h"
#include "fpc_communication.h"
#include "fingerprint_log.h"

#undef LOG_TAG
#define LOG_TAG "FPC1020_SENSOR"

#include "securec.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <inttypes.h>

#define FPC1020_MAX_TTY_USB 10
#define FPC1020_BAUDRATE 921600

/* A/B result on 2026-12-09: the 3x3 median filter degraded matching
 * (rawScore 116-161 -> ~21). Keep it off; the code stays for later tuning. */
#ifndef FPC1020_NO_MEDIAN
#define FPC1020_NO_MEDIAN 1
#endif

struct FpSensorHandle {
    int initialized;
    int lastPresent;
    uint64_t downMs;
    uint32_t detectPolls;
    uint32_t detectFail;
    uint32_t captureCount;
    uint32_t captureFail;
};

static uint64_t Fpc1020NowMs(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000;
}

static void Fpc1020DumpGray(const char *path, const uint8_t *data, int width, int height)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        return;
    }
    (void)write(fd, data, (size_t)width * (size_t)height);
    (void)close(fd);
}

/* 3x3 median filter: removes sensor noise while keeping ridge edges. */
#ifndef FPC1020_NO_MEDIAN
static int Fpc1020Median3(uint8_t *data, int width, int height)
{
    if (data == NULL || width <= 2 || height <= 2) {
        return -1;
    }
    size_t total = (size_t)width * (size_t)height;
    uint8_t *tmp = (uint8_t *)malloc(total);
    if (tmp == NULL) {
        return -1;
    }
    (void)memcpy_s(tmp, total, data, total);
    for (int y = 1; y < height - 1; y++) {
        for (int x = 1; x < width - 1; x++) {
            uint8_t w[9];
            int k = 0;
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    w[k++] = tmp[(size_t)(y + dy) * (size_t)width + (size_t)(x + dx)];
                }
            }
            for (int i = 1; i < 9; i++) {
                uint8_t v = w[i];
                int j = i - 1;
                while (j >= 0 && w[j] > v) {
                    w[j + 1] = w[j];
                    j--;
                }
                w[j + 1] = v;
            }
            data[(size_t)y * (size_t)width + (size_t)x] = w[4];
        }
    }
    (void)memset_s(tmp, total, 0, total);
    free(tmp);
    return 0;
}
#endif /* FPC1020_NO_MEDIAN */

/* ----- Lifecycle ----- */

static FpSensorHandle *Fpc1020Create(void)
{
    LOG_INFO("Fpc1020Create start");
    FpSensorHandle *h = (FpSensorHandle *)malloc(sizeof(*h));
    if (h) {
        memset(h, 0, sizeof(*h));
    } else {
        LOG_ERROR("malloc failed");
    }
    return h;
}

static void Fpc1020Destroy(FpSensorHandle *h)
{
    LOG_INFO("Fpc1020Destroy start");
    if (h) {
        free(h);
    }
}

/*
 * Scan /dev/ttyUSB[0..N] and establish a verified connection to the FPC1020.
 * Returns FP_SENSOR_RESULT_SUCCESS on success, an error code otherwise.
 * On success, h->initialized is set to 1.
 *
 * 设计说明：fpc1020 是可插拔设备，硬件可能未插入。本函数封装"扫描端口 +
 * 建立连接 + 测试连接"的完整握手流程，供上层在真正需要硬件时按需调用。
 */
static int Fpc1020EnsureConnected(FpSensorHandle *h)
{
    if (h == NULL) {
        return FP_SENSOR_RESULT_BAD_PARAM;
    }
    if (h->initialized) {
        return FP_SENSOR_RESULT_SUCCESS;
    }

    //LOG_INFO("Fpc1020EnsureConnected start, baudRate=%" LOG_PUBLIC "d, maxScanPorts=%" LOG_PUBLIC "d",
    //    FPC1020_BAUDRATE, FPC1020_MAX_TTY_USB);

    for (int i = 0; i < FPC1020_MAX_TTY_USB; ++i) {
        char devPath[32];
        snprintf(devPath, sizeof(devPath), "/dev/ttyUSB%d", i);
        //LOG_INFO("try port[%" LOG_PUBLIC "d]: %" LOG_PUBLIC "s, baudRate=%" LOG_PUBLIC "d", i, devPath, FPC1020_BAUDRATE);
        int ret = InitConnection(devPath, FPC1020_BAUDRATE,
                                 FPC_DEFAULT_SRC_DEVICE_ID, FPC_DEFAULT_DST_DEVICE_ID);
        if (ret != CONNECTION_SUCCESS) {
            LOG_INFO("InitConnection failed for %" LOG_PUBLIC "s, ret=%" LOG_PUBLIC "d", devPath, ret);
            continue;
        }
        //LOG_INFO("InitConnection ok for %" LOG_PUBLIC "s, start TestConnection", devPath);
        ret = RunTestConnection();
        if (ret == ERR_SUCCESS) {
            /* Ask the module to auto-adjust its sensor registers for a better image.
             * The PC demo does this on open; without it light presses produce a very
             * low-contrast image and VF_Process fails. Not all modules support it. */
            int adjRet = RunAdjustSensor();
            LOG_INFO("RunAdjustSensor ret=%" LOG_PUBLIC "d", adjRet);
            h->initialized = 1;
            LOG_INFO("connect success, device=%" LOG_PUBLIC "s", devPath);
            return FP_SENSOR_RESULT_SUCCESS;
        }
        //LOG_INFO("RunTestConnection failed for %" LOG_PUBLIC "s, ret=%" LOG_PUBLIC "d", devPath, ret);
        CloseConnection();
    }
    CloseConnection();
    //LOG_WARN("no available ttyUSB device found, scanned %d ports (hot-plug may be disconnected)", FPC1020_MAX_TTY_USB);
    return FP_SENSOR_RESULT_GENERAL_ERROR;
}

/*
 * 轻量级初始化：不接触硬件，仅标记 handle 可用。
 * fpc1020 为可插拔设备，硬件握手延迟到 EnsureConnected（由 testConnect / 实际操作触发）。
 */
static int Fpc1020Init(FpSensorHandle *h)
{
    if (h == NULL) {
        LOG_ERROR("handle is null");
        return FP_SENSOR_RESULT_BAD_PARAM;
    }
    //LOG_INFO("Fpc1020Init start (deferred connect mode, hardware not touched)");
    /* initialized 保持 0，连接状态由 EnsureConnected 维护 */
    return FP_SENSOR_RESULT_SUCCESS;
}

static void Fpc1020Release(FpSensorHandle *h)
{
    if (h == NULL) {
        return;
    }
    LOG_INFO("Fpc1020Release start");
    if (h->initialized) {
        CloseConnection();
        h->initialized = 0;
    }
}

/*
 * 可插拔设备语义：即使硬件当前未连接也返回 SUCCESS，仅尝试一次连接并记录结果。
 * 真正的硬件就绪检查在 DetectFinger/CaptureImage 等实际操作前执行。
 */
static int Fpc1020TestConnect(FpSensorHandle *h)
{
    if (h == NULL) {
        LOG_ERROR("handle is null");
        return FP_SENSOR_RESULT_BAD_PARAM;
    }
    if (h->initialized) {
        LOG_DEBUG("already connected");
        return FP_SENSOR_RESULT_SUCCESS;
    }
    int ret = Fpc1020EnsureConnected(h);
    if (ret != FP_SENSOR_RESULT_SUCCESS) {
        LOG_WARN("TestConnect: hardware not ready (hot-plug), defer to capture time, ret=%" LOG_PUBLIC "d", ret);
        /* 可插拔设备：不返回失败，允许插件正常加载 */
        return FP_SENSOR_RESULT_SUCCESS;
    }
    return FP_SENSOR_RESULT_SUCCESS;
}

/* ----- Core functions ----- */

static int Fpc1020DetectFinger(FpSensorHandle *h, int *present)
{
    if (h == NULL || present == NULL) {
        LOG_ERROR("invalid param, h=%" LOG_PUBLIC "p, present=%" LOG_PUBLIC "p", h, present);
        return FP_SENSOR_RESULT_BAD_PARAM;
    }
    /* 实际操作前必须确保硬件已连接，否则报告错误 */
    int connRet = Fpc1020EnsureConnected(h);
    if (connRet != FP_SENSOR_RESULT_SUCCESS) {
        LOG_ERROR("DetectFinger: device not connected, ret=%" LOG_PUBLIC "d", connRet);
        return FP_SENSOR_RESULT_NEED_INIT;
    }
    int detectResult = 0;
    uint64_t t0 = Fpc1020NowMs();
    int ret = RunFingerDetect(&detectResult);
    uint64_t dt = Fpc1020NowMs() - t0;
    h->detectPolls++;
    if (ret != ERR_SUCCESS) {
        h->detectFail++;
        LOG_ERROR("DETECT fail ret=%" LOG_PUBLIC "d dt=%" LOG_PUBLIC PRIu64
                  "ms polls=%" LOG_PUBLIC "u fails=%" LOG_PUBLIC "u",
                  ret, dt, h->detectPolls, h->detectFail);
        return FP_SENSOR_RESULT_NOT_DETECTED;
    }
    if (detectResult != h->lastPresent) {
        if (detectResult != 0) {
            h->downMs = Fpc1020NowMs();
            LOG_INFO("FINGER_DOWN poll=%" LOG_PUBLIC "u dt=%" LOG_PUBLIC PRIu64 "ms",
                     h->detectPolls, dt);
        } else {
            LOG_INFO("FINGER_UP hold=%" LOG_PUBLIC PRIu64 "ms polls=%" LOG_PUBLIC "u",
                     Fpc1020NowMs() - h->downMs, h->detectPolls);
        }
        h->lastPresent = detectResult;
    } else if (dt >= 150) {
        LOG_INFO("DETECT present=%" LOG_PUBLIC "d dt=%" LOG_PUBLIC PRIu64
                 "ms poll=%" LOG_PUBLIC "u", detectResult, dt, h->detectPolls);
    }
    *present = detectResult;
    return FP_SENSOR_RESULT_SUCCESS;
}

static int Fpc1020CaptureImage(FpSensorHandle *h, FpSensorImage *image)
{
    if (h == NULL || image == NULL) {
        LOG_ERROR("invalid param, h=%" LOG_PUBLIC "p, image=%" LOG_PUBLIC "p", h, image);
        return FP_SENSOR_RESULT_BAD_PARAM;
    }
    /* 实际操作前必须确保硬件已连接，否则报告错误 */
    int connRet = Fpc1020EnsureConnected(h);
    if (connRet != FP_SENSOR_RESULT_SUCCESS) {
        LOG_ERROR("CaptureImage: device not connected, ret=%" LOG_PUBLIC "d", connRet);
        return FP_SENSOR_RESULT_NEED_INIT;
    }

    uint64_t capStart = Fpc1020NowMs();
    int ret = RunGetImage();
    uint64_t t1 = Fpc1020NowMs();
    LOG_INFO("CAPTURE getImage ret=%" LOG_PUBLIC "d dt=%" LOG_PUBLIC PRIu64 "ms",
             ret, t1 - capStart);
    if (ret != ERR_SUCCESS) {
        h->captureFail++;
        LOG_ERROR("RunGetImage failed, ret=%" LOG_PUBLIC "d fails=%" LOG_PUBLIC "u",
                  ret, h->captureFail);
        return FP_SENSOR_RESULT_BUSY;
    }

    uint32_t rawBufSize = FPC_IMG_MAX_WIDTH * FPC_IMG_MAX_HEIGHT;
    uint8_t *rawBuf = (uint8_t *)malloc(rawBufSize);
    if (rawBuf == NULL) {
        LOG_ERROR("rawBuf malloc failed");
        return FP_SENSOR_RESULT_GENERAL_ERROR;
    }

    int actualWidth = 0;
    int actualHeight = 0;
    ret = RunUpImage(FPC_UP_IMAGE_TYPE_FULL, rawBuf, &actualWidth, &actualHeight);
    uint64_t t2 = Fpc1020NowMs();
    LOG_INFO("CAPTURE upImage ret=%" LOG_PUBLIC "d dt=%" LOG_PUBLIC PRIu64
             "ms size=%dx%d", ret, t2 - t1, actualWidth, actualHeight);
    if (ret != ERR_SUCCESS) {
        h->captureFail++;
        LOG_ERROR("RunUpImage failed, ret=%" LOG_PUBLIC "d fails=%" LOG_PUBLIC "u",
                  ret, h->captureFail);
        (void)memset_s(rawBuf, rawBufSize, 0, rawBufSize);
        free(rawBuf);
        return FP_SENSOR_RESULT_GENERAL_ERROR;
    }
    LOG_DEBUG("RunUpImage success, actualW=%" LOG_PUBLIC "d, actualH=%" LOG_PUBLIC "d",
        actualWidth, actualHeight);
    {
        char dumpPath[96];
        (void)snprintf(dumpPath, sizeof(dumpPath), "/data/local/tmp/fpdump/fp_native_%dx%d.gray",
            actualWidth, actualHeight);
        Fpc1020DumpGray(dumpPath, rawBuf, actualWidth, actualHeight);
    }

    /*
     * The module reports a 242x266 frame but only the top-left area is the real
     * sensor image; the rest is padded with 0xFF. Crop that active area and
     * normalize its contrast before handing it to the algorithm.
     */
    int minX = actualWidth;
    int minY = actualHeight;
    int maxX = -1;
    int maxY = -1;
    for (int y = 0; y < actualHeight; y++) {
        const uint8_t *row = rawBuf + (size_t)y * (size_t)actualWidth;
        for (int x = 0; x < actualWidth; x++) {
            if (row[x] < 250) {
                if (x < minX) {
                    minX = x;
                }
                if (x > maxX) {
                    maxX = x;
                }
                if (y < minY) {
                    minY = y;
                }
                if (y > maxY) {
                    maxY = y;
                }
            }
        }
    }
    int activeX = 0;
    int activeY = 0;
    int activeW = actualWidth;
    int activeH = actualHeight;
    if (maxX >= minX && maxY >= minY) {
        activeX = minX;
        activeY = minY;
        activeW = maxX - minX + 1;
        activeH = maxY - minY + 1;
    }
    LOG_INFO("active area: x=%d y=%d w=%d h=%d", activeX, activeY, activeW, activeH);

    size_t cropSize = (size_t)activeW * (size_t)activeH;
    uint8_t *cropBuf = (uint8_t *)malloc(cropSize);
    if (cropBuf == NULL) {
        LOG_ERROR("cropBuf malloc failed");
        (void)memset_s(rawBuf, rawBufSize, 0, rawBufSize);
        free(rawBuf);
        return FP_SENSOR_RESULT_GENERAL_ERROR;
    }
    for (int y = 0; y < activeH; y++) {
        (void)memcpy_s(cropBuf + (size_t)y * (size_t)activeW, (size_t)activeW,
            rawBuf + (size_t)(activeY + y) * (size_t)actualWidth + activeX, (size_t)activeW);
    }

#ifndef FPC1020_RAW_IMAGE
    (void)NormalizeContrast(cropBuf, activeW, activeH);
#endif
#ifndef FPC1020_NO_MEDIAN
    (void)Fpc1020Median3(cropBuf, activeW, activeH);
#endif
    {
        char dumpPath[96];
        (void)snprintf(dumpPath, sizeof(dumpPath), "/data/local/tmp/fpdump/fp_crop_%dx%d.gray",
            activeW, activeH);
        Fpc1020DumpGray(dumpPath, cropBuf, activeW, activeH);
    }

    /*
     * Send the native active area directly instead of padding it into a
     * 256x360 canvas. The TEE algorithm then processes ~2.5x fewer pixels and
     * the DataParcel shrinks from 92KB to 36KB. Keep the vertical mirror used
     * by the previous pipeline so the feature orientation stays consistent.
     */
    uint8_t *outBuf = (uint8_t *)malloc(cropSize);
    if (outBuf == NULL) {
        LOG_ERROR("outBuf malloc failed");
        (void)memset_s(cropBuf, cropSize, 0, cropSize);
        free(cropBuf);
        (void)memset_s(rawBuf, rawBufSize, 0, rawBufSize);
        free(rawBuf);
        return FP_SENSOR_RESULT_GENERAL_ERROR;
    }
    for (int y = 0; y < activeH; y++) {
        if (memcpy_s(outBuf + (size_t)y * (size_t)activeW, (size_t)activeW,
            cropBuf + (size_t)(activeH - 1 - y) * (size_t)activeW, (size_t)activeW) != EOK) {
            LOG_ERROR("mirror copy failed");
            (void)memset_s(outBuf, cropSize, 0, cropSize);
            free(outBuf);
            (void)memset_s(cropBuf, cropSize, 0, cropSize);
            free(cropBuf);
            (void)memset_s(rawBuf, rawBufSize, 0, rawBufSize);
            free(rawBuf);
            return FP_SENSOR_RESULT_GENERAL_ERROR;
        }
    }
    (void)memset_s(cropBuf, cropSize, 0, cropSize);
    free(cropBuf);
    (void)memset_s(rawBuf, rawBufSize, 0, rawBufSize);
    free(rawBuf);

    {
        char dumpPath[96];
        (void)snprintf(dumpPath, sizeof(dumpPath), "/data/local/tmp/fpdump/fp_out_%dx%d.gray",
            activeW, activeH);
        Fpc1020DumpGray(dumpPath, outBuf, activeW, activeH);
    }

    image->data = outBuf;
    image->width = (uint32_t)activeW;
    image->height = (uint32_t)activeH;
    image->format = FP_PIXEL_FORMAT_GRAY8;
    image->bitsPerPixel = 8;
    image->quality = 0;
    image->timestampUs = 0;
    image->dataLen = (uint32_t)cropSize;
    h->captureCount++;
    LOG_INFO("CAPTURE done total=%" LOG_PUBLIC PRIu64 "ms captures=%" LOG_PUBLIC
             "u fails=%" LOG_PUBLIC "u",
             Fpc1020NowMs() - capStart, h->captureCount, h->captureFail);
    LOG_INFO("capture success, %ux%u, dataLen=%" LOG_PUBLIC "u",
        image->width, image->height, image->dataLen);
    return FP_SENSOR_RESULT_SUCCESS;
}

static void Fpc1020FreeImage(FpSensorHandle *h, FpSensorImage *image)
{
    (void)h;
    if (image && image->data) {
        LOG_DEBUG("free image, dataLen=%" LOG_PUBLIC "u", image->dataLen);
        (void)memset_s(image->data, image->dataLen, 0, image->dataLen);
        free(image->data);
        image->data = NULL;
        image->dataLen = 0;
    }
}

static const FpSensorInfo *Fpc1020GetInfo(FpSensorHandle *h)
{
    (void)h;
    static const FpSensorInfo info = {
        .vendor = "fpc",
        .model = "fpc1020",
        .hardwareVersion = "1.0",
        .type = FP_SENSOR_TYPE_CAPACITIVE,
        .capabilities = FP_CAP_FINGER_DETECT | FP_CAP_CAPTURE_IMAGE,
        .imageWidth = FPC1020_IMG_WIDTH,
        .imageHeight = FPC1020_IMG_HEIGHT,
        .pixelFormat = FP_PIXEL_FORMAT_GRAY8,
        .bitsPerPixel = 8,
        .defaultBrightness = 0,
        .defaultColor = 0,
        .navCenterX = 0,
        .navCenterY = 0,
        .navRadius = 0,
    };
    return &info;
}

/* ----- Plugin entry ----- */

__attribute__((visibility("default")))
const FpSensorPlugin *FpSensorPluginEntry(void)
{
    LOG_INFO("FpSensorPluginEntry start, plugin version=%" LOG_PUBLIC "u", FP_SENSOR_PLUGIN_VERSION);
    static const FpSensorPlugin plugin = {
        .version = FP_SENSOR_PLUGIN_VERSION,
        .create = Fpc1020Create,
        .destroy = Fpc1020Destroy,
        .init = Fpc1020Init,
        .release = Fpc1020Release,
        .testConnect = Fpc1020TestConnect,
        .detectFinger = Fpc1020DetectFinger,
        .captureImage = Fpc1020CaptureImage,
        .freeImage = Fpc1020FreeImage,
        .getInfo = Fpc1020GetInfo,
        .setIllumination = NULL,
        .detectDirty = NULL,
        .enterLowPower = NULL,
        .exitLowPower = NULL,
        .calibrate = NULL,
    };
    return &plugin;
}
