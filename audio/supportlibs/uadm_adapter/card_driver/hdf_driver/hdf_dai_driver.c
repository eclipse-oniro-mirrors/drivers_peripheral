/*
 * Copyright (c) 2026 SwanLink (Jiangsu) Technology Development Co., LTD.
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

#include "audio_core.h"
#include "audio_dai_if.h"
#include "audio_host.h"
#include "audio_parse.h"
#include "audio_sapm.h"
#include "audio_uhdf_log.h"
#include "dai_driver.h"
#include "device_common.h"

#define HDF_LOG_TAG HDF_AUDIO_DAI_DRIVER

int32_t DaiInit(struct DaiData *dai, const char *devDaiServiceName)
{
    int ret;
    struct HdfIoService *serv = NULL;
    if (dai == NULL || devDaiServiceName == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    serv = HdfIoServiceBind(devDaiServiceName);
    if (serv == NULL) {
        AUDIO_FUNC_LOGE("fail to get service %{public}s", devDaiServiceName);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&serv->object, AUDIODRV_CTL_IOCTL_INIT, NULL, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        HdfIoServiceRecycle(serv);
        return ret;
    }

    dai->daiService = serv;
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t DaiRead(const struct DaiData *dai, uint32_t reg, uint32_t *value)
{
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t DaiWrite(const struct DaiData *dai, uint32_t reg, uint32_t value)
{
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t DaiStartup(const struct DaiData *dai, enum AudioStreamType streamType)
{
    int ret;
    if (dai == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = HdfSbufObtainDefaultSize();
    if (data == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain data reply");
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    if (dai->daiService == NULL) {
        AUDIO_FUNC_LOGE("daiService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&dai->daiService->object, AUDIODRV_CTL_IOCTL_STARTUP, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t DaiHwParams(const struct DaiData *dai, const struct AudioPcmHwParams *param, enum AudioStreamType streamType)
{
    int ret;
    if (dai == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = HdfSbufObtainDefaultSize();
    if (data == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain data reply");
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }
    if (!HdfSbufWriteUint32(data, param->channels)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }
    if (!HdfSbufWriteUint32(data, param->rate)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }
    if (!HdfSbufWriteUint32(data, param->format)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }
    if (dai->daiService == NULL) {
        AUDIO_FUNC_LOGE("daiService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&dai->daiService->object, AUDIODRV_CTL_IOCTL_HARDWARE_PARAMS, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t DaiStart(const struct DaiData *dai, enum AudioStreamType streamType)
{
    int ret;
    if (dai == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = HdfSbufObtainDefaultSize();
    if (data == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain data reply");
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    if (dai->daiService == NULL) {
        AUDIO_FUNC_LOGE("daiService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&dai->daiService->object, AUDIODRV_CTL_IOCTL_START, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t DaiStop(const struct DaiData *dai, enum AudioStreamType streamType)
{
    int ret;
    if (dai == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = HdfSbufObtainDefaultSize();
    if (data == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain data reply");
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    if (dai->daiService == NULL) {
        AUDIO_FUNC_LOGE("daiService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&dai->daiService->object, AUDIODRV_CTL_IOCTL_STOP, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t DaiPause(const struct DaiData *dai, enum AudioStreamType streamType)
{
    int ret;
    if (dai == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = HdfSbufObtainDefaultSize();
    if (data == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain data reply");
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    if (dai->daiService == NULL) {
        AUDIO_FUNC_LOGE("daiService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&dai->daiService->object, AUDIODRV_CTL_IOCTL_PAUSE, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t DaiResume(const struct DaiData *dai, enum AudioStreamType streamType)
{
    int ret;
    if (dai == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = HdfSbufObtainDefaultSize();
    if (data == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain data reply");
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    if (dai->daiService == NULL) {
        AUDIO_FUNC_LOGE("daiService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&dai->daiService->object, AUDIODRV_CTL_IOCTL_RESUME, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t DaiShutdown(const struct DaiData *dai, enum AudioStreamType streamType)
{
    int ret;
    if (dai == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = HdfSbufObtainDefaultSize();
    if (data == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain data reply");
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    if (dai->daiService == NULL) {
        AUDIO_FUNC_LOGE("daiService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&dai->daiService->object, AUDIODRV_CTL_IOCTL_SHOUTDOWN, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t DaiRelease(const struct DaiData *dai)
{
    int ret;
    if (dai == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    if (dai->daiService == NULL) {
        AUDIO_FUNC_LOGE("daiService is null");
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&dai->daiService->object, AUDIODRV_CTL_IOCTL_RELEASE, NULL, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        return ret;
    }
    HdfIoServiceRecycle(dai->daiService);

    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}
