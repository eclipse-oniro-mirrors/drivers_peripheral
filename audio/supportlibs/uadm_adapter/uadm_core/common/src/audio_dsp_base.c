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

#include "audio_dsp_base.h"
#include "audio_dsp_if.h"
#include "audio_uhdf_log.h"

#define HDF_LOG_TAG HDF_AUDIO_UADM

int32_t AudioDspStartup(struct DspDevice *dsp, enum AudioStreamType streamType)
{
    if (dsp != NULL && dsp->devData != NULL && dsp->devData->ops != NULL && dsp->devData->ops->Startup != NULL) {
        return dsp->devData->ops->Startup(dsp->devData, streamType);
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioDspHwParams(struct DspDevice *dsp, const struct AudioPcmHwParams *param, enum AudioStreamType streamType)
{
    if (dsp != NULL && dsp->devData != NULL && dsp->devData->ops != NULL && dsp->devData->ops->HwParams != NULL) {
        return dsp->devData->ops->HwParams(dsp->devData, param, streamType);
    }

    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioDspStart(struct DspDevice *dsp, enum AudioStreamType streamType)
{
    if (dsp != NULL && dsp->devData != NULL && dsp->devData->ops != NULL && dsp->devData->ops->Start != NULL) {
        return dsp->devData->ops->Start(dsp->devData, streamType);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioDspPause(struct DspDevice *dsp, enum AudioStreamType streamType)
{
    if (dsp != NULL && dsp->devData != NULL && dsp->devData->ops != NULL && dsp->devData->ops->Pause != NULL) {
        return dsp->devData->ops->Pause(dsp->devData, streamType);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioDspResume(struct DspDevice *dsp, enum AudioStreamType streamType)
{
    if (dsp != NULL && dsp->devData != NULL && dsp->devData->ops != NULL && dsp->devData->ops->Resume != NULL) {
        return dsp->devData->ops->Resume(dsp->devData, streamType);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioDspStop(struct DspDevice *dsp, enum AudioStreamType streamType)
{
    if (dsp != NULL && dsp->devData != NULL && dsp->devData->ops != NULL && dsp->devData->ops->Stop != NULL) {
        return dsp->devData->ops->Stop(dsp->devData, streamType);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}

int32_t AudioDspShutDown(struct DspDevice *dsp, enum AudioStreamType streamType)
{
    if (dsp != NULL && dsp->devData != NULL && dsp->devData->ops != NULL && dsp->devData->ops->Shutdown != NULL) {
        return dsp->devData->ops->Shutdown(dsp->devData, streamType);
    }
    AUDIO_FUNC_LOGI("Success");
    return HDF_SUCCESS;
}
