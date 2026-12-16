/*
 * Copyright (c) 2021-2026 Huawei Device Co., Ltd.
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

#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <linux/dma-heap.h>
#include <linux/dma-buf.h>
#include <chrono>
#ifndef V4L2_MAIN_TEST
#include <algorithm>
#include "ibuffer.h"
#endif
#include "securec.h"
#include "v4l2_buffer.h"
#include "camera_dump.h"
#define NOLOG
#include "TimeOutExecutor.h"

#ifdef V4L2_EMULATOR
#include <cinttypes>
#include <sys/ioctl.h>

#define PARAM_MANAGER_DEBUG_LOG
#include "device/hmos_emulator/hardware/dcodec/include/ParamManager.h"

#define IOC_GET_CAMERA_ID _IOR('V', 105, int)
#define IOC_QUEUE_BUFFER _IOWR('V', 106, uint64_t)
#define IOC_DEQUEUE_BUFFER _IOW('V', 107, int)
#define IOC_REQUEST_BUFFER _IOR('V', 108, int)

#define CAMERA_FUN_GET_CAMERA_COUNT 1
#define CAMERA_FUN_START_STREAM 2
#define CAMERA_FUN_STOP_STREAM 3
#define CAMERA_FUN_QUEUE_BUFFER 4
#define CAMERA_FUN_QUEUE_BUFFER_HW 5
#define CAMERA_FUN_GET_PROP 6
#define CAMERA_FUN_MAXID CAMERA_FUN_GET_PROP

#define EXPRESS_CAMERA_DEVICE_ID ((uint64_t)80)
#endif

using namespace OHOS::TIMEOUTEXECUTOR;

namespace OHOS::Camera {
const std::string DMA_BUF_FILE_NAME = "/dev/dma_heap/system";

#ifndef V4L2_EMULATOR
static int64_t RequestKernelBuffers(int fd, uint32_t requested, uint32_t type, uint32_t memory, bool allowFewer)
{
    struct v4l2_requestbuffers req = {};
    req.count = requested;
    req.type = type;
    req.memory = memory;

    if (ioctl(fd, VIDIOC_REQBUFS, &req) < 0) {
        CAMERA_LOGE("VIDIOC_REQBUFS failed: %{public}s", strerror(errno));
        return -1;
    }
    if (req.count == requested) {
        return req.count;
    }
    if (allowFewer && req.count > 0 && req.count < requested) {
        CAMERA_LOGW("VIDIOC_REQBUFS granted %{public}u of %{public}u buffers", req.count, requested);
        return req.count;
    }

    CAMERA_LOGE("VIDIOC_REQBUFS requested %{public}u buffers, got %{public}u", requested, req.count);
    req.count = 0;
    if (ioctl(fd, VIDIOC_REQBUFS, &req) < 0) {
        CAMERA_LOGE("VIDIOC_REQBUFS rollback failed: %{public}s", strerror(errno));
    }
    return -1;
}

static int64_t IoctlWrapper(int fd, uint32_t requested, uint32_t type, uint32_t memory, bool allowFewer)
{
    const int64_t count = RequestKernelBuffers(fd, requested, type, memory, allowFewer);
    close(fd);
    return count;
}
#endif

#ifdef V4L2_EMULATOR
HosV4L2Buffers::HosV4L2Buffers(enum v4l2_memory memType, enum v4l2_buf_type bufferType)
    : memoryType_(memType), bufferType_(bufferType), availableBuffers_(0)
{
}
#else
HosV4L2Buffers::HosV4L2Buffers(enum v4l2_memory memType, enum v4l2_buf_type bufferType)
    : memoryType_(memType), bufferType_(bufferType)
{
}
#endif
HosV4L2Buffers::~HosV4L2Buffers() {}

RetCode HosV4L2Buffers::V4L2ReqBuffers(int fd, unsigned int buffCont)
{
    return V4L2ReqBuffers(fd, buffCont, nullptr);
}

RetCode HosV4L2Buffers::V4L2ReqBuffers(int fd, unsigned int buffCont, unsigned int* actualCount)
{
#ifdef V4L2_EMULATOR
    const unsigned int count = buffCont;
#else
    // A timed-out ioctl can outlive its caller and must own its file descriptor.
    const int requestFd = dup(fd);
    if (requestFd < 0) {
        CAMERA_LOGE("Failed to duplicate camera fd for VIDIOC_REQBUFS: %{public}s", strerror(errno));
        return RC_ERROR;
    }
    int64_t count = -1;
    TimeOutExecutor<decltype(IoctlWrapper)> executor(IoctlWrapper);
    if (executor.Execute(count, requestFd, buffCont, bufferType_, memoryType_, actualCount != nullptr) ==
        TimeOutExecutor<decltype(IoctlWrapper)>::TIMEOUT) {
        CAMERA_LOGE("request buffer timeout, max waittime: %{public}d ms", executor.GetTimeOut());
        return RC_ERROR;
    }
    if (count < 0) {
        return RC_ERROR;
    }
#endif
    if (actualCount != nullptr) {
        *actualCount = static_cast<unsigned int>(count);
    }
    return RC_OK;
}

#ifdef V4L2_EMULATOR
RetCode HosV4L2Buffers::SetAndPushBuffer(int fd, const std::shared_ptr<FrameSpec>& frameSpec, v4l2_buffer buf)
{
    uint64_t id = (uint64_t)buf.index;
    void *addr = frameSpec->buffer_->GetVirAddress();
    uint32_t len = frameSpec->buffer_->GetSize();
    frameSpec->buffer_->SetBufferStatus(CAMERA_BUFFER_STATUS_OK);

    CAMERA_LOGI("express_camera queue buffer id %" PRIx64
    " addr %p len %d framespec %p streamId %d, status %d, format %d, curformat %d",
    id, addr, len, frameSpec.get(), frameSpec->buffer_->GetStreamId(), frameSpec->buffer_->GetBufferStatus(),
    frameSpec->buffer_->GetFormat(),  frameSpec->buffer_->GetCurFormat());

    if (addr == NULL || len == 0) {
        return RC_ERROR;
    }
 
    ParamManager mgr(EXPRESS_CAMERA_DEVICE_ID, CAMERA_FUN_QUEUE_BUFFER, false);
    mgr.addParam64(id);
    mgr.addPtr(addr, len);

    constexpr int CaptureStreamId = 2;
    if (frameSpec->buffer_->GetStreamId() == CaptureStreamId) {
        constexpr int SleepTimeUs = 50000;
        usleep(SleepTimeUs); // 50ms delay
    }
    int ret = mgr.ioctl(fd, IOC_QUEUE_BUFFER);
    if (ret < 0) {
        CAMERA_LOGE("HosV4L2Buffers::V4L2QueueBuffer: IOC_QUEUE_BUFFER Failed: %d", ret);
        return RC_ERROR;
    }
    return RC_OK;
}
#endif

RetCode HosV4L2Buffers::V4L2QueueBuffer(int fd, const std::shared_ptr<FrameSpec>& frameSpec)
{
    struct v4l2_buffer buf = {};
    struct v4l2_plane planes[1] = {};
    CAMERA_LOGI("HosV4L2Buffers V4L2QueueBuffer in fd: %{public}d\n", fd);
    if (frameSpec == nullptr) {
        CAMERA_LOGE("V4L2QueueBuffer: frameSpec is NULL\n");
        return RC_ERROR;
    }
    if (bufferType_ == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
        buf.m.planes = planes;
    }

    MakeInqueueBuffer(buf, frameSpec);
#ifdef V4L2_EMULATOR
    RetCode rc = SetAndPushBuffer(fd, frameSpec, buf);
    if (rc == RC_ERROR) {
        return RC_ERROR;
    }
#endif

    // Keep the buffer mapping and queued frame in sync with the dequeue path.
    std::lock_guard<std::mutex> l(bufferLock_);
#ifdef V4L2_EMULATOR
    queuedBuffers_.push(buf.index);
#endif
    if (memoryType_ == V4L2_MEMORY_MMAP || memoryType_ == V4L2_MEMORY_DMABUF) {
        adapterBufferMap_[buf.index].userBufPtr = frameSpec->buffer_->GetVirAddress();
        adapterBufferMap_[buf.index].cameraBuffer = frameSpec->buffer_;
    }

    auto itr = queueBuffers_.find(fd);
    if (itr != queueBuffers_.end()) {
        itr->second[buf.index] = frameSpec;
        CAMERA_LOGI("insert frameMap fd = %{public}d buf.index = %{public}d\n", fd, buf.index);
    } else {
        FrameMap frameMap;
        frameMap.insert(std::make_pair(buf.index, frameSpec));
        queueBuffers_.insert(std::make_pair(fd, frameMap));
        CAMERA_LOGI("insert fd = %{public}d buf.index = %{public}d\n", fd, buf.index);
    }

    return RC_OK;
}

#ifndef V4L2_EMULATOR
static RetCode QueueKernelBuffer(int fd, struct v4l2_buffer &buf)
{
    if (ioctl(fd, VIDIOC_QBUF, &buf) < 0) {
        CAMERA_LOGE("ioctl VIDIOC_QBUF failed: %{public}s\n", strerror(errno));
        return RC_ERROR;
    }
    return RC_OK;
}

RetCode HosV4L2Buffers::V4L2PrepareBuffer(int fd, const std::shared_ptr<FrameSpec>& frameSpec)
{
    if (frameSpec == nullptr || frameSpec->buffer_ == nullptr) {
        CAMERA_LOGE("V4L2PrepareBuffer: frameSpec or buffer_ is null");
        return RC_ERROR;
    }

    struct v4l2_buffer buf = {};
    struct v4l2_plane planes[1] = {};
    buf.type = bufferType_;
    buf.memory = memoryType_;
    buf.index = frameSpec->buffer_->GetIndex();
    if (bufferType_ == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
        buf.m.planes = planes;
    }
    MakeInqueueBuffer(buf, frameSpec);
    return QueueKernelBuffer(fd, buf);
}
#endif

void HosV4L2Buffers::MakeInqueueBuffer(struct v4l2_buffer &buf, const std::shared_ptr<FrameSpec>& frameSpec)
{
    CAMERA_LOGI("HosV4L2Buffers::MakeInqueueBuffer in.");
    std::lock_guard<std::mutex> l(bufferLock_);
    buf.index = (uint32_t)frameSpec->buffer_->GetIndex();
    buf.type = bufferType_;
    buf.memory = memoryType_;

    switch (memoryType_) {
        case V4L2_MEMORY_MMAP:
            SetMmapInqueueBuffer(buf, frameSpec);
            break;
        case V4L2_MEMORY_USERPTR:
            SetInqueueBuffer(buf, frameSpec);
            break;
        case V4L2_MEMORY_OVERLAY:
            break;
        case V4L2_MEMORY_DMABUF:
            SetDmaInqueueBuffer(buf, frameSpec);
            break;
        default:
            CAMERA_LOGE("It can not be happening - incorrect memoryType\n");
            return;
    }
    return;
}

void HosV4L2Buffers::SetInqueueBuffer(struct v4l2_buffer &buf, const std::shared_ptr<FrameSpec>& frameSpec)
{
    CAMERA_LOGD("HosV4L2Buffers::SetInqueueBuffer in.");
    if (bufferType_ == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
        buf.m.planes[0].length = frameSpec->buffer_->GetSize();
        buf.m.planes[0].m.userptr = (unsigned long)frameSpec->buffer_->GetVirAddress();
        buf.length = 1;
    } else if (bufferType_ == V4L2_BUF_TYPE_VIDEO_CAPTURE) {
        buf.length = frameSpec->buffer_->GetSize();
        buf.m.userptr = (unsigned long)frameSpec->buffer_->GetVirAddress();
    }
    return;
}

void HosV4L2Buffers::SetMmapInqueueBuffer(struct v4l2_buffer &buf, const std::shared_ptr<FrameSpec>& frameSpec)
{
    CAMERA_LOGD("HosV4L2Buffers::SetMmapInqueueBuffer in.");
    if (bufferType_ == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
        buf.m.planes[0].length = adapterBufferMap_[buf.index].length;
        buf.m.planes[0].m.mem_offset = adapterBufferMap_[buf.index].offset;
        buf.length = 1;
    } else if (bufferType_ == V4L2_BUF_TYPE_VIDEO_CAPTURE) {
        buf.length = adapterBufferMap_[buf.index].length;
        buf.m.offset = adapterBufferMap_[buf.index].offset;
    }
    return;
}

void HosV4L2Buffers::SetDmaInqueueBuffer(struct v4l2_buffer &buf, const std::shared_ptr<FrameSpec>& frameSpec)
{
    CAMERA_LOGD("HosV4L2Buffers::SetDmaInqueueBuffer in.");
    if (bufferType_ == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
        buf.length = 1;
        buf.m.planes[0].length = adapterBufferMap_[buf.index].length;
        buf.m.planes[0].m.fd = adapterBufferMap_[buf.index].dmafd;
    } else if (bufferType_ == V4L2_BUF_TYPE_VIDEO_CAPTURE) {
        buf.length = adapterBufferMap_[buf.index].length;
        buf.m.fd = adapterBufferMap_[buf.index].dmafd;
    }
    return;
}

RetCode HosV4L2Buffers::GetDequeuedFrameSpec(int fd, struct v4l2_buffer &buf,
    std::shared_ptr<FrameSpec>& frameSpec)
{
    auto IterMap = queueBuffers_.find(fd);
    if (IterMap == queueBuffers_.end()) {
        CAMERA_LOGE("std::map queueBuffers_ no fd\n");
        return RC_ERROR;
    }
    auto& bufferMap = IterMap->second;
    auto Iter = bufferMap.find(buf.index);
    if (Iter == bufferMap.end()) {
        CAMERA_LOGD("V4L2DequeueBuffer buf.index == %{public}d is not find in FrameMap\n", buf.index);
#ifdef V4L2_EMULATOR
        return RC_ERROR;
#else
        return QueueKernelBuffer(fd, buf);
#endif
    }
    if (dequeueBuffer_ == nullptr) {
        CAMERA_LOGE("V4L2DequeueBuffer buf.index == %{public}d no callback\n", buf.index);
        bufferMap.erase(Iter);
        return RC_ERROR;
    }
    frameSpec = Iter->second;
    bufferMap.erase(Iter);
    return RC_OK;
}

RetCode HosV4L2Buffers::CopyDequeuedBufferToUser(struct v4l2_buffer &buf)
{
    if (memoryType_ != V4L2_MEMORY_MMAP && memoryType_ != V4L2_MEMORY_DMABUF) {
        return RC_OK;
    }
    auto entry = adapterBufferMap_.find(buf.index);
    if (entry == adapterBufferMap_.end()) {
        return RC_OK;
    }
    const auto& adapterBuffer = entry->second;
    if (!adapterBuffer.userBufPtr || !adapterBuffer.start || !adapterBuffer.cameraBuffer) {
        return RC_OK;
    }
    CAMERA_LOGD("memcpy_s buffer to user buffer, curFormat = %{public}u, bytesused = %{public}u",
        adapterBuffer.cameraBuffer->GetCurFormat(), buf.bytesused);
    uint32_t length = adapterBuffer.length;
    if (adapterBuffer.cameraBuffer->GetCurFormat() == CAMERA_FORMAT_BLOB) {
        length = buf.bytesused;
        adapterBuffer.cameraBuffer->SetEsFrameSize(length);
    }
    uint32_t copyLength = std::min({length, adapterBuffer.length, buffLong_});
    errno_t ret = memcpy_s(adapterBuffer.userBufPtr, buffLong_, adapterBuffer.start, copyLength);
    if (ret != EOK) {
        CAMERA_LOGE("memcpy_s failed with error code: %d", ret);
        return RC_ERROR;
    }
    return RC_OK;
}

RetCode HosV4L2Buffers::ProcessDequeuedBuffer(int fd, struct v4l2_buffer &buf)
{
    std::shared_ptr<FrameSpec> frameSpec;
    {
        std::lock_guard<std::mutex> l(bufferLock_);
        RetCode ret = GetDequeuedFrameSpec(fd, buf, frameSpec);
        if (ret != RC_OK || frameSpec == nullptr) {
            return ret;
        }

        ret = CopyDequeuedBufferToUser(buf);
        if (ret != RC_OK) {
            return ret;
        }
    }
    CameraDumper& dumper = CameraDumper::GetInstance();
    dumper.DumpBuffer("DQBuffer", ENABLE_DQ_BUFFER_DUMP, frameSpec->buffer_);
#ifndef V4L2_EMULATOR
    if (frameSpec->buffer_ != nullptr) {
        frameSpec->buffer_->SetEsFrameSize(buf.bytesused);
    }
    RetCode ret = QueueKernelBuffer(fd, buf);
    if (ret != RC_OK) {
        return ret;
    }
    CAMERA_LOGD("HosV4L2Buffers::V4L2DequeueBuffer bytesused:%{public}d", buf.bytesused);
#endif
    dequeueBuffer_(frameSpec);
    return RC_OK;
}

RetCode HosV4L2Buffers::V4L2DequeueBuffer(int fd)
{
    struct v4l2_buffer buf = {};
    struct v4l2_plane planes[1] = {};
    buf.type = bufferType_;
    buf.memory = memoryType_;
    if (bufferType_ == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
        buf.m.planes = planes;
        buf.length = 1;
    }
#ifdef V4L2_EMULATOR
    constexpr int SleepTimeUs = 10000;
    usleep(SleepTimeUs); // 10ms delay
    int buf_cnt = 0;
    int err = ioctl(fd, IOC_REQUEST_BUFFER, &buf_cnt);
    if (err < 0) {
        CAMERA_LOGE("IOC_REQUEST_BUFFER failed: %d\n", err);
        return RC_ERROR;
    }

    {
        std::lock_guard<std::mutex> l(bufferLock_);
        if (buf_cnt > 0) {
            availableBuffers_ += buf_cnt;
        }
        if (availableBuffers_ <= 0) {
            // host did not finish drawing the previous frame:
            // either the host is very busy, or the host camera framerate is low
            CAMERA_LOGD("no buffer to display.");
            return RC_OK;
        }
        if (queuedBuffers_.size() == 0) {
            CAMERA_LOGE("error! received buffer not in queued buffer list!");
            return RC_ERROR;
        }

        availableBuffers_ -= 1;
        buf.index = (uint32_t)queuedBuffers_.front();
        queuedBuffers_.pop();
        CAMERA_LOGI("dequeue buffer idx %u queue size %zu buf_cnt %d", buf.index, queuedBuffers_.size(), buf_cnt);
    }
#else
    CAMERA_LOGI("ioctl VIDIOC_DQBUF fd: %{public}d\n", fd);
    if (ioctl(fd, VIDIOC_DQBUF, &buf) < 0) {
        CAMERA_LOGE("ioctl VIDIOC_DQBUF failed: %{public}s\n", strerror(errno));
        return RC_ERROR;
    }
#endif
    return ProcessDequeuedBuffer(fd, buf);
}

RetCode HosV4L2Buffers::V4L2AllocBuffer(int fd, const std::shared_ptr<FrameSpec>& frameSpec)
{
    struct v4l2_buffer buf = {};
    struct v4l2_plane planes[1] = {};
    CAMERA_LOGI("V4L2AllocBuffer enter fd %{public}d\n", fd);

    if (frameSpec == nullptr) {
        CAMERA_LOGE("V4L2AllocBuffer frameSpec is NULL\n");
        return RC_ERROR;
    }
    if (frameSpec->buffer_ == nullptr) {
        CAMERA_LOGE("V4L2AllocBuffer frameSpec->buffer_ is NULL\n");
        return RC_ERROR;
    }

    buf.type = bufferType_;
    buf.memory = memoryType_;
    buf.index = (uint32_t)frameSpec->buffer_->GetIndex();
    if (bufferType_ == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
        buf.m.planes = planes;
        buf.length = 1;
    }
#ifndef V4L2_EMULATOR
    if (ioctl(fd, VIDIOC_QUERYBUF, &buf) < 0) {
        CAMERA_LOGE("error: ioctl VIDIOC_QUERYBUF failed: %{public}s\n", strerror(errno));
        return RC_ERROR;
    }
#endif
    uint32_t v4l2BufSize = buf.length;
    if (bufferType_ == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
        v4l2BufSize = buf.m.planes[0].length;
    }
    uint32_t frameworkBufSize = frameSpec->buffer_->GetSize();
    CAMERA_LOGI("V4L2 bufsize = %{public}u (mplane=%{public}d), framework size = %{public}u, buf.index = %{public}d\n",
        v4l2BufSize, (bufferType_ == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE ? 1 : 0),
        frameworkBufSize, buf.index);
    if (v4l2BufSize > frameworkBufSize) {
        CAMERA_LOGW("V4L2 buf size(%{public}u) > framework buf size(%{public}u), using min for memcpy\n",
            v4l2BufSize, frameworkBufSize);
    }
    
    {
        std::lock_guard<std::mutex> l(bufferLock_);
        buffLong_ = std::min(v4l2BufSize, frameworkBufSize);
    }
    if (memoryType_ == V4L2_MEMORY_MMAP || memoryType_ == V4L2_MEMORY_DMABUF) {
        return SetAdapterBuffer(fd, buf, frameSpec);
    }
    return RC_OK;
}

RetCode HosV4L2Buffers::SetAdapterBuffer(int fd, struct v4l2_buffer &buf, const std::shared_ptr<FrameSpec>& frameSpec)
{
    CAMERA_LOGI("HosV4L2Buffers::SetAdapterBuffer in.");
    std::lock_guard<std::mutex> l(bufferLock_);
    RetCode ret = 0;
    uint32_t index = static_cast<uint32_t>(frameSpec->buffer_->GetIndex());

    auto findIf = adapterBufferMap_.find(index);
    if (findIf == adapterBufferMap_.end()) {
        AdapterBuffer adapterBuffer = {nullptr, 0, 0, nullptr, 0, 0};
        adapterBufferMap_.insert(std::make_pair(index, adapterBuffer));
    }

    adapterBufferMap_[index].userBufPtr = frameSpec->buffer_->GetVirAddress();
    adapterBufferMap_[index].cameraBuffer = frameSpec->buffer_;

    switch (memoryType_) {
        case V4L2_MEMORY_MMAP:
            CAMERA_LOGI("HosV4L2Buffers::SetAdapterBuffer V4L2_MEMORY_MMAP.");
            if (bufferType_ == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
                adapterBufferMap_[index].length = buf.m.planes[0].length;
                adapterBufferMap_[index].offset = buf.m.planes[0].m.mem_offset;
            } else if (bufferType_ == V4L2_BUF_TYPE_VIDEO_CAPTURE) {
                adapterBufferMap_[index].length = buf.length;
                adapterBufferMap_[index].offset = buf.m.offset;
            }
            if (adapterBufferMap_[buf.index].start == nullptr) {
                adapterBufferMap_[buf.index].start = mmap(NULL, adapterBufferMap_[buf.index].length,
                    PROT_READ | PROT_WRITE, MAP_SHARED, fd, adapterBufferMap_[buf.index].offset);
                if (adapterBufferMap_[buf.index].start  == MAP_FAILED) {
                    CAMERA_LOGE("SetAdapterBuffer mmap failed.");
                    return RC_ERROR;
                }
            }
            break;
        case V4L2_MEMORY_DMABUF:
            CAMERA_LOGI("HosV4L2Buffers::SetAdapterBuffer V4L2_MEMORY_DMABUF.");
            if (bufferType_ == V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
                adapterBufferMap_[index].length = buf.m.planes[0].length;
            } else if (bufferType_ == V4L2_BUF_TYPE_VIDEO_CAPTURE) {
                adapterBufferMap_[index].length = buf.length;
            }
            ret = SetDmabufOn(buf, frameSpec);
            if (ret < 0) {
                CAMERA_LOGE("SetDmabufOn err.\n");
                return RC_ERROR;
            }
            break;
        default:
            CAMERA_LOGE("Incorrect memoryType\n");
            return RC_ERROR;
    }
    CAMERA_LOGI("HosV4L2Buffers::SetAdapterBuffer out.");
    return RC_OK;
}

RetCode HosV4L2Buffers::SetDmabufOn(struct v4l2_buffer &buf, const std::shared_ptr<FrameSpec>& frameSpec)
{
    CAMERA_LOGI("HosV4L2Buffers::SetDmabufOn in.");
    int32_t ret = 0;
    uint32_t index = static_cast<uint32_t>(frameSpec->buffer_->GetIndex());

    int heapfd = open(DMA_BUF_FILE_NAME.c_str(), O_RDONLY | O_CLOEXEC);
    if (heapfd < 0) {
        CAMERA_LOGE("heapfd open err.\n");
        return RC_ERROR;
    }
    fdsan_exchange_owner_tag(heapfd, 0, fdsan_create_owner_tag(FDSAN_OWNER_TYPE_FILE, LOG_DOMAIN));
    struct dma_heap_allocation_data data = {
        .len = buf.m.planes[0].length,
        .fd_flags = O_RDWR | O_CLOEXEC,
    };
    ret = ioctl(heapfd, DMA_HEAP_IOCTL_ALLOC, &data);
    if (ret < 0) {
        fdsan_close_with_tag(heapfd, fdsan_create_owner_tag(FDSAN_OWNER_TYPE_FILE, LOG_DOMAIN));
        CAMERA_LOGE("DMA_HEAP_IOCTL_ALLOC err.\n");
        return RC_ERROR;
    }
    adapterBufferMap_[index].heapfd = heapfd;
    adapterBufferMap_[index].dmafd = static_cast<int32_t>(data.fd);
    adapterBufferMap_[index].start = mmap(NULL, adapterBufferMap_[index].length, PROT_READ | PROT_WRITE,
        MAP_SHARED, adapterBufferMap_[index].dmafd, 0);
    if (adapterBufferMap_[index].start == MAP_FAILED) {
        fdsan_close_with_tag(
            adapterBufferMap_[index].heapfd, fdsan_create_owner_tag(FDSAN_OWNER_TYPE_FILE, LOG_DOMAIN));
        CAMERA_LOGE("SetDmabufOn dmabuf mmap err.\n");
        return RC_ERROR;
    }
    struct dma_buf_sync sync = {0};
    sync.flags = DMA_BUF_SYNC_START | DMA_BUF_SYNC_RW;
    ret = ioctl(adapterBufferMap_[buf.index].dmafd, DMA_BUF_IOCTL_SYNC, &sync);
    if (ret < 0) {
        if (munmap(adapterBufferMap_[index].start, adapterBufferMap_[index].length) < 0) {
            CAMERA_LOGE("SetDmabufOn munmap err.\n");
        }
        fdsan_close_with_tag(
            adapterBufferMap_[index].dmafd, fdsan_create_owner_tag(FDSAN_OWNER_TYPE_FILE, LOG_DOMAIN));
        fdsan_close_with_tag(
            adapterBufferMap_[index].heapfd, fdsan_create_owner_tag(FDSAN_OWNER_TYPE_FILE, LOG_DOMAIN));
        CAMERA_LOGE("DMA_BUF_IOCTL_SYNC err.\n");
        return RC_ERROR;
    }
    CAMERA_LOGI("HosV4L2Buffers::SetDmabufOn out.");
    return RC_OK;
}

RetCode HosV4L2Buffers::V4L2ReleaseBuffers(int fd)
{
    CAMERA_LOGI("HosV4L2Buffers::V4L2ReleaseBuffers in fd %{public}d\n", fd);

    std::lock_guard<std::mutex> l(bufferLock_);
    queueBuffers_.erase(fd);
#ifdef V4L2_EMULATOR
    availableBuffers_ = 0;
    queuedBuffers_ = {};
#endif

    for (auto &mem : adapterBufferMap_) {
        if (mem.second.dmafd > 0) {
            struct dma_buf_sync sync = {0};
            sync.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_RW;
            int ret = ioctl(mem.second.dmafd, DMA_BUF_IOCTL_SYNC, &sync);
            if (ret < 0) {
                return RC_ERROR;
            }
        }
        if (mem.second.start) {
            if (munmap(mem.second.start, mem.second.length) < 0) {
                return RC_ERROR;
            }
        }
        if (mem.second.dmafd > 0) {
            fdsan_close_with_tag(mem.second.dmafd, fdsan_create_owner_tag(FDSAN_OWNER_TYPE_FILE, LOG_DOMAIN));
        }
        if (mem.second.heapfd > 0) {
            fdsan_close_with_tag(mem.second.heapfd, fdsan_create_owner_tag(FDSAN_OWNER_TYPE_FILE, LOG_DOMAIN));
        }
    }
    adapterBufferMap_.clear();
    return V4L2ReqBuffers(fd, 0);
}

void HosV4L2Buffers::SetV4L2BuffersCallback(BufCallback cb)
{
    CAMERA_LOGD("SetV4L2BuffersCallback::SetCallback OK.");
    dequeueBuffer_ = cb;
}

RetCode HosV4L2Buffers::Flush(int fd)
{
    CAMERA_LOGD("HosV4L2Buffers::Flush\n");
    return RC_OK;
}
} // namespace OHOS::Camera
