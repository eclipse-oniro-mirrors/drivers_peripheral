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

#include "audio_codec_base.h"
#include "audio_codec_if.h"
#include "audio_core.h"
#include "audio_host.h"
#include "audio_parse.h"
#include "audio_sapm.h"
#include "audio_uhdf_log.h"
#include "codec_driver.h"
#include "device_common.h"
#include "hcs_dm_parser.h"

#define HDF_LOG_TAG HDF_AUDIO_CODEC_DRIVER

int32_t Init(struct CodecData *codec, const char *devCodecServiceName)
{
    int ret;
    struct HdfIoService *serv;
    if (codec == NULL || devCodecServiceName == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    serv = HdfIoServiceBind(devCodecServiceName);
    if (serv == NULL) {
        AUDIO_FUNC_LOGE("fail to get service %{public}s", devCodecServiceName);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&serv->object, AUDIODRV_CTL_IOCTL_INIT, NULL, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        HdfIoServiceRecycle(serv);
        return ret;
    }

    codec->codecService = serv;
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t Read(const struct CodecData *codec, uint32_t reg, uint32_t *value)
{
    int ret;
    if (codec == NULL || value == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    /* AUDIO_NO_SAPM_REG (0xFFFF) is the SAPM no-op marker: read returns 0. */
    if (reg == AUDIO_NO_SAPM_REG) {
        *value = 0;
        return HDF_SUCCESS;
    }

    struct HdfSBuf *data = NULL;
    struct HdfSBuf *reply = NULL;
    if (!AudioSbufObtainPair(&data, &reply)) {
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, reg)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_READ, data, reply);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, reply);
        return ret;
    }
    if (!HdfSbufReadUint32(reply, value)) {
        AUDIO_FUNC_LOGE("failed to get mmap position sBuf!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    AudioFreeHdfSBufs(data, reply);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t Write(const struct CodecData *codec, uint32_t reg, uint32_t value)
{
    int ret;
    if (codec == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    /* AUDIO_NO_SAPM_REG (0xFFFF) is the SAPM no-op marker: write is ignored. */
    if (reg == AUDIO_NO_SAPM_REG) {
        return HDF_SUCCESS;
    }

    struct HdfSBuf *data = HdfSbufObtainDefaultSize();
    if (data == NULL) {
        AUDIO_FUNC_LOGE("fail to obtain data reply");
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, reg)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }
    if (!HdfSbufWriteUint32(data, value)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }
    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_WRITE, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t SceneSelect(struct CodecData *codec, enum AudioStreamType streamType, enum AudioCategory type)
{
    int ret;
    if (codec == NULL) {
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
    if (!HdfSbufWriteUint32(data, type)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }
    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_SCENESELECT, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGI("type: 0x%{public}x Success", type);
    return HDF_SUCCESS;
}

int32_t UpdateRoute(struct CodecData *codec, enum AudioStreamType streamType, enum AudioPortPin descPins)
{
    int ret;
    if (codec == NULL) {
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
    if (!HdfSbufWriteUint32(data, descPins)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }
    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_UPDATE_ROUTE, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGI("Pins: 0x%{public}x Success", descPins);
    return HDF_SUCCESS;
}

int32_t Startup(struct CodecData *codec, enum AudioStreamType streamType)
{
    int ret;
    if (codec == NULL) {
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

    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_STARTUP, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t HwParams(struct CodecData *codec, const struct AudioPcmHwParams *param, enum AudioStreamType streamType)
{
    int ret;
    if (codec == NULL || param == NULL) {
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
    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_HARDWARE_PARAMS, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t Start(struct CodecData *codec, enum AudioStreamType streamType)
{
    int ret;
    if (codec == NULL) {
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

    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_START, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t Stop(struct CodecData *codec, enum AudioStreamType streamType)
{
    int ret;
    if (codec == NULL) {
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

    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_STOP, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t Pause(struct CodecData *codec, enum AudioStreamType streamType)
{
    int ret;
    if (codec == NULL) {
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

    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_PAUSE, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t Resume(struct CodecData *codec, enum AudioStreamType streamType)
{
    int ret;
    if (codec == NULL) {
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

    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_RESUME, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t SetVolume(struct CodecData *codec, enum AudioStreamType streamType, uint32_t value)
{
    int ret;
    if (codec == NULL) {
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
    if (!HdfSbufWriteUint32(data, value)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }
    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_SET_VOLUME, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t GetVolume(struct CodecData *codec, enum AudioStreamType streamType, uint32_t *value)
{
    int ret;
    if (codec == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = NULL;
    struct HdfSBuf *reply = NULL;
    if (!AudioSbufObtainPair(&data, &reply)) {
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_GET_VOLUME, data, reply);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, reply);
        return ret;
    }
    if (!HdfSbufReadUint32(reply, value)) {
        AUDIO_FUNC_LOGE("failed to get mmap position sBuf!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    AudioFreeHdfSBufs(data, reply);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t SetMute(struct CodecData *codec, enum AudioStreamType streamType, bool value)
{
    int ret;
    if (codec == NULL) {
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
    if (!HdfSbufWriteUint32(data, value)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }
    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_SET_MUTE, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t GetMute(struct CodecData *codec, enum AudioStreamType streamType, bool *value)
{
    int ret;
    uint32_t muteState;
    if (codec == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = NULL;
    struct HdfSBuf *reply = NULL;
    if (!AudioSbufObtainPair(&data, &reply)) {
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_GET_MUTE, data, reply);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, reply);
        return ret;
    }
    if (!HdfSbufReadUint32(reply, &muteState)) {
        AUDIO_FUNC_LOGE("failed to get mmap position sBuf!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }
    *value = (bool)muteState;
    AudioFreeHdfSBufs(data, reply);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t SetGain(struct CodecData *codec, enum AudioStreamType streamType, uint32_t value)
{
    int ret;
    if (codec == NULL) {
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
    if (!HdfSbufWriteUint32(data, value)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }
    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_SET_GAIN, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t GetGain(struct CodecData *codec, enum AudioStreamType streamType, uint32_t *value)
{
    int ret;
    if (codec == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = NULL;
    struct HdfSBuf *reply = NULL;
    if (!AudioSbufObtainPair(&data, &reply)) {
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_GET_GAIN, data, reply);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, reply);
        return ret;
    }
    if (!HdfSbufReadUint32(reply, value)) {
        AUDIO_FUNC_LOGE("failed to get mmap position sBuf!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    AudioFreeHdfSBufs(data, reply);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t SetChannelMode(struct CodecData *codec, enum AudioStreamType streamType, enum AudioChannelMode value)
{
    int ret;
    if (codec == NULL) {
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
    if (!HdfSbufWriteUint32(data, value)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_SET_CHANNELMODE, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t GetChannelMode(struct CodecData *codec, enum AudioStreamType streamType, enum AudioChannelMode *value)
{
    int ret;
    if (codec == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = NULL;
    struct HdfSBuf *reply = NULL;
    if (!AudioSbufObtainPair(&data, &reply)) {
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_GET_CHANNELMODE, data, reply);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, reply);
        return ret;
    }
    if (!HdfSbufReadUint32(reply, value)) {
        AUDIO_FUNC_LOGE("failed to get mmap position sBuf!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    AudioFreeHdfSBufs(data, reply);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t GetVolumeThreshold(struct CodecData *codec, enum AudioStreamType streamType, uint32_t *min, uint32_t *max)
{
    int ret;
    if (codec == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = NULL;
    struct HdfSBuf *reply = NULL;
    if (!AudioSbufObtainPair(&data, &reply)) {
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_GET_VOLUME_THRESHOLD, data, reply);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, reply);
        return ret;
    }
    if (!HdfSbufReadUint32(reply, min)) {
        AUDIO_FUNC_LOGE("failed to get mmap position sBuf!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }
    if (!HdfSbufReadUint32(reply, max)) {
        AUDIO_FUNC_LOGE("failed to get mmap position sBuf!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }
    AudioFreeHdfSBufs(data, reply);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t GetGainThreshold(struct CodecData *codec, enum AudioStreamType streamType, uint32_t *min, uint32_t *max)
{
    int ret;
    if (codec == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    struct HdfSBuf *data = NULL;
    struct HdfSBuf *reply = NULL;
    if (!AudioSbufObtainPair(&data, &reply)) {
        ret = HDF_DEV_ERR_NO_MEMORY;
        return ret;
    }

    if (!HdfSbufWriteUint32(data, streamType)) {
        AUDIO_FUNC_LOGE("HdfSbufWriteUint32 turnStandbyStatus failed!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_GET_GAIN_THRESHOLD, data, reply);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, reply);
        return ret;
    }
    if (!HdfSbufReadUint32(reply, min)) {
        AUDIO_FUNC_LOGE("failed to get mmap position sBuf!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }
    if (!HdfSbufReadUint32(reply, max)) {
        AUDIO_FUNC_LOGE("failed to get mmap position sBuf!");
        AudioFreeHdfSBufs(data, reply);
        return HDF_FAILURE;
    }
    AudioFreeHdfSBufs(data, reply);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t ShutDown(struct CodecData *codec, enum AudioStreamType streamType)
{
    int ret;
    if (codec == NULL) {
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

    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        AudioFreeHdfSBufs(data, NULL);
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_SHOUTDOWN, data, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        AudioFreeHdfSBufs(data, NULL);
        return ret;
    }

    AudioFreeHdfSBufs(data, NULL);
    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}

int32_t Release(struct CodecData *codec)
{
    int ret;
    if (codec == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    if (codec->codecService == NULL) {
        AUDIO_FUNC_LOGE("codecService is null");
        return HDF_FAILURE;
    }

    ret = AudioServiceDispatch(&codec->codecService->object, AUDIODRV_CTL_IOCTL_RELEASE, NULL, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("fail to send service call");
        return ret;
    }
    HdfIoServiceRecycle(codec->codecService);

    AUDIO_FUNC_LOGD("Success");
    return HDF_SUCCESS;
}
