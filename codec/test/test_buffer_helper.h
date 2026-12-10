/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
 
#ifndef TEST_BUFFER_HELPER_H
#define TEST_BUFFER_HELPER_H
 
#include <unistd.h>
#include "surface_buffer.h"
#include "dmabuf_alloc.h"
#include "parcelable_buffer.h"
#include "buffer_handle.h"
#include "buffer_util.h"
#include "codec_log_wrapper.h"
 
namespace OHOS::HDI::Codec::Zcodec {

inline constexpr char KEY_BUFFER_TYPE[] = "bufferType";
inline constexpr char VALUE_OUTPUT_BUFFER[] = "outputBuffer";

/**
 * Allocate a real DMA buffer via /dev/dma_heap/system_heap and wrap as ParcelableBuffer.
 * Mimics ZBuffer::CreateDmaBuffer(capacity, isCached) at the HDI test layer.
 * The returned ParcelableBuffer is non-image (IsImage() == false).
 */
inline OHOS::sptr<OHOS::HDI::Codec::ParcelableBuffer> TestCreateStreamBuffer (
    uint32_t capacity, bool isCached = false)
{
    int heapFd = DmabufHeapOpen("system_heap");
    if (heapFd < 0) {
        CODEC_LOGE("TestCreateDmaBuffer: DmabufHeapOpen failed, errno=%d", errno);
        return nullptr;
    }
    DmabufHeapBuffer info = {
        .fd = -1,
        .size = capacity,
        .heapFlags = isCached ? 1 : 0,  // DMA_HEAP_FLAG_CACHED = 1
    };
    int ret = DmabufHeapBufferAlloc(heapFd, &info);
    DmabufHeapClose(heapFd);
    if (ret != 0 || info.fd < 0) {
        CODEC_LOGE("TestCreateDmaBuffer: DmabufHeapBufferAlloc failed, ret=%d", ret);
        return nullptr;
    }
    // transferOwnership=true: ParcelableBuffer takes ownership of fd, do NOT close it
    auto buf = OHOS::HDI::Codec::ParcelableBuffer::CreateStreamBuffer(info.fd, capacity, true);
    return buf;
}
 
/**
 * Allocate a real image buffer via SurfaceBuffer::Create + Alloc, then wrap as ParcelableBuffer.
 * Mimics ZBuffer::CreateImageBuffer(width, height, format, usage) at the HDI test layer.
 * Uses SurfaceBuffer::Alloc to get a properly allocated image buffer with valid BufferHandle,
 * then constructs NativeBuffer + ParcelableBuffer (same pattern as TypeConverter.cpp).
 * The returned ParcelableBuffer is image (IsImage() == true), with valid BufferHandle.
 * The caller must keep surfaceBuf alive for the lifetime of the returned buffer.
 */
inline OHOS::sptr<OHOS::HDI::Codec::ParcelableBuffer> TestCreateImageBuffer(
    uint32_t width, uint32_t height, OHOS::sptr<OHOS::SurfaceBuffer>& surfaceBuf,
    int format = OHOS::GRAPHIC_PIXEL_FMT_YCBCR_420_SP,
    uint64_t usage = OHOS::BUFFER_USAGE_CPU_READ | OHOS::BUFFER_USAGE_CPU_WRITE | OHOS::BUFFER_USAGE_MEM_DMA)
{
    // Same as ZBuffer::CreateImageBuffer: SurfaceBuffer::Create + Alloc
    OHOS::BufferRequestConfig cfg {
        .width = width,
        .height = height,
        .strideAlignment = 32,
        .format = format,
        .usage = usage,
        .timeout = 0,
    };
    surfaceBuf = OHOS::SurfaceBuffer::Create();
    if (surfaceBuf == nullptr) {
        CODEC_LOGE("TestCreateImageBuffer: SurfaceBuffer::Create failed");
        return nullptr;
    }
    OHOS::GSError err = surfaceBuf->Alloc(cfg);
    if (err != OHOS::GSERROR_OK) {
        CODEC_LOGE("TestCreateImageBuffer: SurfaceBuffer::Alloc failed, err=%d", err);
        return nullptr;
    }
    // Get BufferHandle from SurfaceBuffer, clone it for NativeBuffer ownership.
    // NativeBuffer(isOwner=true) will own the cloned handle and free it on destruction.
    // The original handle remains owned by SurfaceBuffer.
    BufferHandle* handle = surfaceBuf->GetBufferHandle();
    if (handle == nullptr) {
        CODEC_LOGE("TestCreateImageBuffer: GetBufferHandle failed");
        return nullptr;
    }
    BufferHandle* clonedHandle = CloneNativeBufferHandle(handle);
    if (clonedHandle == nullptr) {
        CODEC_LOGE("TestCreateImageBuffer: CloneNativeBufferHandle failed");
        return nullptr;
    }
    auto nativeBuf = OHOS::sptr<OHOS::HDI::Base::NativeBuffer>::MakeSptr(clonedHandle);
    if (nativeBuf == nullptr) {
        FreeNativeBufferHandle(clonedHandle);
        CODEC_LOGE("TestCreateImageBuffer: NativeBuffer::MakeSptr failed");
        return nullptr;
    }
    nativeBuf->SetBufferHandle(clonedHandle, true);
    return OHOS::HDI::Codec::ParcelableBuffer::CreateImageBuffer(nativeBuf);
}
 
/**
 * Overload without surfaceBuf output parameter.
 * The ParcelableBuffer owns a cloned BufferHandle (via CloneNativeBufferHandle),
 * independent of the temporary SurfaceBuffer's lifetime.
 */
inline OHOS::sptr<OHOS::HDI::Codec::ParcelableBuffer> TestCreateImageBuffer(
    uint32_t width, uint32_t height,
    int format = OHOS::GRAPHIC_PIXEL_FMT_YCBCR_420_SP,
    uint64_t usage = OHOS::BUFFER_USAGE_CPU_READ | OHOS::BUFFER_USAGE_CPU_WRITE | OHOS::BUFFER_USAGE_MEM_DMA)
{
    OHOS::sptr<OHOS::SurfaceBuffer> surfaceBuf;
    return TestCreateImageBuffer(width, height, surfaceBuf, format, usage);
}
 
}  // namespace OHOS::HDI::Codec::Zcodec
 
#endif  // TEST_BUFFER_HELPER_H