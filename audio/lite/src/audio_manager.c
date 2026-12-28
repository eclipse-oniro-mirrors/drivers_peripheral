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
 * @file audio_manager.c
 *
 * @brief Implements the IAudioManager interface of the lite audio HDI
 *        (IDL generated contract, ohos.hdi.audio.v6_2.lite.v1_0).
 *
 * The manager enumerates the fixed "primary" adapter and tracks the global
 * loaded state. The passthrough loader obtains the object through
 * AudioManagerImplGetInstance().
 */

#include <string.h>
#include <securec.h>

#include "hdf_log.h"

#include "audio_service.h"

#define HDF_LOG_TAG audio_hdi_manager

#define ADAPTER_NAME_PRIMARY "primary"
#define PORT_NAME_SPEAKER   "speaker"
#define PORT_NAME_MIC        "mic"

/* The generated AudioAdapterDescriptor carries the ports as a pointer +
 * length; static storage keeps the enumeration allocation free. */
static struct AudioPort g_primaryPorts[2] = {
    { PORT_OUT, 0, PORT_NAME_SPEAKER },
    { PORT_IN, 1, PORT_NAME_MIC },
};

static struct AudioHdiState *GetState(void)
{
    return AudioHdiGetState();
}

static int32_t ManagerGetAllAdapters(struct IAudioManager *self, struct AudioAdapterDescriptor *descs,
    uint32_t *descsLen)
{
    (void)self;
    if (descs == NULL || descsLen == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (*descsLen < 1) {
        /* Capacity too small: report the required count and fail. */
        *descsLen = 1;
        return HDI_FAILURE;
    }
    descs[0].adapterName = ADAPTER_NAME_PRIMARY;
    descs[0].ports = g_primaryPorts;
    descs[0].portsLen = 2;
    *descsLen = 1;
    return HDI_SUCCESS;
}

static int32_t ManagerLoadAdapter(struct IAudioManager *self, const struct AudioAdapterDescriptor *desc,
    struct IAudioAdapter **adapter)
{
    (void)self;
    if (desc == NULL || desc->adapterName == NULL || adapter == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    struct AudioHdiState *state = GetState();
    if (strcmp(desc->adapterName, ADAPTER_NAME_PRIMARY) != 0) {
        HDF_LOGE("%{public}s: unknown adapter %{public}s", __func__, desc->adapterName);
        return HDI_ERR_INVALID_PARAM;
    }
    if (state->loaded) {
        return HDI_ERR_BUSY;
    }
    /* Initialize the global state of the adapter. */
    (void)memset_s(state, sizeof(struct AudioHdiState), 0, sizeof(struct AudioHdiState));
    state->loaded = true;
    state->mode = HDI_AUDIO_MODE_NORMAL;
    *adapter = AudioAdapterImplGetInstance();
    return HDI_SUCCESS;
}

static int32_t ManagerUnloadAdapter(struct IAudioManager *self, const char *adapterName)
{
    (void)self;
    if (adapterName == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    struct AudioHdiState *state = GetState();
    if (strcmp(adapterName, ADAPTER_NAME_PRIMARY) != 0) {
        return HDI_ERR_INVALID_PARAM;
    }
    if (!state->loaded) {
        return HDI_SUCCESS;
    }
    AudioHdiCleanupAll();
    state->loaded = false;
    return HDI_SUCCESS;
}

static int32_t ManagerGetVersion(struct IAudioManager *self, uint32_t *majorVer, uint32_t *minorVer)
{
    (void)self;
    if (majorVer == NULL || minorVer == NULL) {
        return HDI_ERR_INVALID_PARAM;
    }
    *majorVer = IAUDIO_MANAGER_MAJOR_VERSION;
    *minorVer = IAUDIO_MANAGER_MINOR_VERSION;
    return HDI_SUCCESS;
}

struct IAudioManager *AudioHdiGetManager(void)
{
    static struct IAudioManager manager;
    static bool inited = false;
    if (!inited) {
        manager.GetAllAdapters = ManagerGetAllAdapters;
        manager.LoadAdapter = ManagerLoadAdapter;
        manager.UnloadAdapter = ManagerUnloadAdapter;
        manager.GetVersion = ManagerGetVersion;
        inited = true;
    }
    return &manager;
}

struct IAudioManager *AudioManagerImplGetInstance(void)
{
    return AudioHdiGetManager();
}

void AudioManagerImplRelease(struct IAudioManager *instance)
{
    (void)instance;
}
