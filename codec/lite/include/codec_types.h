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
 * @file codec_types.h
 *
 * @brief Internal shared state of the lite video codec HDI adapter.
 *
 * The adapter implements the passthrough HDI interfaces IVenc and IVdec
 * (ohos.hdi.codec.lite.v1_0) and forwards to the SoC codec HAL declared in
 * codec_hal_internal.h. Channel handles, attributes and callbacks are tracked in a
 * small fixed table shared by both services.
 */

#ifndef CODEC_HDI_TYPES_H
#define CODEC_HDI_TYPES_H

#include <stdint.h>
#include "v1_0/ivenc.h"
#include "v1_0/ivdec.h"
#include "v1_0/icodec_hal_callback.h"
#include "codec_hal_internal.h"

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* Maximum channels supported by the adapter-side tracking table. */
#define CODEC_HDI_MAX_CHANNEL 16

/* HDI error codes returned by the adapter, kept aligned with the IDL docs. */
#define CODEC_HDI_SUCCESS 0
/* P2 fix: named error codes (previously hardcoded -1/-2/-3 at 26 call sites). */
#define CODEC_HDI_FAILURE (-1)
#define CODEC_HDI_ERR_INVALID_PARAM (-2)
#define CODEC_HDI_ERR_NO_MEMORY (-3)

/*
 * One adapter library serves both IVenc and IVdec, and the two HAL handle spaces are
 * independent, so every channel slot is tagged with its service kind.
 */
struct CodecHdiChannel {
    bool used;                          /* channel slot is allocated */
    bool isVenc;                        /* true: IVenc channel, false: IVdec channel */
    uint32_t handle;                    /* HAL channel handle */
    struct ICodecHalCallback *callback; /* upper callback of the channel */
};

/* Returns the tracking table slot of the channel, or NULL when invalid. */
struct CodecHdiChannel *CodecHdiGetChannel(uint32_t handle, bool isVenc);
/* Initializes the channel table lock (call once before any other entry). */
int32_t CodecHdiInit(void);
/* Allocates a tracking slot for a new channel handle. */
int32_t CodecHdiAllocChannel(uint32_t handle, bool isVenc);
/* Frees the tracking slot of the channel. */
void CodecHdiFreeChannel(uint32_t handle, bool isVenc);
/* Frees every tracking slot of the kind, called by DeInit. */
void CodecHdiFreeAllChannels(bool isVenc);

/*
 * IDL <-> HAL conversions. The IDL types carry variable-length arrays (pointer + length);
 * the HAL types carry fixed inline arrays. The frame chunks are copied element-wise.
 */
void CodecHdiAttrToHal(const struct VencHalAttr *idl, CodecHalVencAttr *hal);
void CodecHdiHalToAttr(const CodecHalVencAttr *hal, struct VencHalAttr *idl);
void CodecHdiVdecAttrToHal(const struct VdecHalAttr *idl, CodecHalVdecAttr *hal);
void CodecHdiHalToVdecAttr(const CodecHalVdecAttr *hal, struct VdecHalAttr *idl);
void CodecHdiFrameToHal(const struct GraphicFrame *idl, CodecHalGraphicFrame *hal);
/* The chunks array of the IDL side is allocated with OsalMemAlloc; the caller frees it. */
int32_t CodecHdiHalToFrame(const CodecHalGraphicFrame *hal, struct GraphicFrame *idl);
int32_t CodecHdiVencFrameToHal(const struct VencHalFrame *idl, CodecHalVencFrame *hal);
int32_t CodecHdiHalToVencStream(const CodecHalVencStream *hal, struct VencHalStream *idl);
int32_t CodecHdiVdecBufferToHal(const struct VdecHalBuffer *idl, CodecHalVdecBuffer *hal);
int32_t CodecHdiHalToVdecBuffer(const CodecHalVdecBuffer *hal, struct VdecHalBuffer *idl);
void CodecHdiHalToEvent(const CodecHalEvent *hal, struct CodecHalEvent *idl);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* CODEC_HDI_TYPES_H */
