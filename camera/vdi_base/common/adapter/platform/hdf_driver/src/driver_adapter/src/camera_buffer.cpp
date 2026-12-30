/*
 * Copyright (c) 2022 Huawei Device Co., Ltd.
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

#include "camera_buffer.h"
#include "securec.h"
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <sys/mman.h>

namespace OHOS::Camera {

CameraBuffer::CameraBuffer(enum CameraMemType memType)
    : memoryType_(memType)
{
}

CameraBuffer::~CameraBuffer()
{
    CloseMemDev();
}

void CameraBuffer::CloseMemDev(void)
{
    if (memFd_ >= 0) {
        close(memFd_);
        memFd_ = -1;
    }
    queuePtr_ = 0;
    boundQueuePtr_ = 0;
}

RetCode CameraBuffer::EnsureMemDevBound(int *errNo)
{
    if (errNo != nullptr) {
        *errNo = 0;
    }
    if (queuePtr_ == 0) {
        CAMERA_LOGE("error: invalid queuePtr before MemDev bind\n");
        return RC_ERROR;
    }
    if (memFd_ >= 0 && boundQueuePtr_ == queuePtr_) {
        return RC_OK;
    }
    if (memFd_ >= 0) {
        close(memFd_);
        memFd_ = -1;
        boundQueuePtr_ = 0;
    }

    uint64_t targetQueuePtr = queuePtr_;
    int fd = open("/dev/MemDev", O_RDWR);
    if (fd < 0) {
        int err = errno;
        if (errNo != nullptr) {
            *errNo = err;
        }
        CAMERA_LOGE("error: open /dev/MemDev failed: %{public}s, queuePtr=%{public}llu\n",
            strerror(err), static_cast<unsigned long long>(targetQueuePtr));
        return RC_ERROR;
    }
    memFd_ = fd;
    uint64_t bindQueuePtr = targetQueuePtr;
    if (ioctl(memFd_, MEMDEV_IOC_BIND, &bindQueuePtr) < 0) {
        int err = errno;
        if (errNo != nullptr) {
            *errNo = err;
        }
        CAMERA_LOGE("error: MEMDEV_IOC_BIND failed: %{public}s, queuePtr=%{public}llu\n",
            strerror(err), static_cast<unsigned long long>(targetQueuePtr));
        close(memFd_);
        memFd_ = -1;
        queuePtr_ = 0;
        boundQueuePtr_ = 0;
        return RC_ERROR;
    }
    boundQueuePtr_ = targetQueuePtr;
    return RC_OK;
}

RetCode CameraBuffer::CameraInitMemory(struct CameraFeature feature)
{
    int32_t ret;

    struct HdfSBuf *reqData = HdfSbufObtainDefaultSize();
    CHECK_SBUF_RET(reqData);

    struct HdfSBuf *respData = HdfSbufObtainDefaultSize();
    CHECK_SBUF_RET(respData);

    ret = SendDeviceInfo(reqData, feature, true);
    CHECK_RETURN_RESULT(ret);

    ret = SendCameraCmd(CMD_QUEUE_INIT, reqData, respData);
    HdfSbufRecycle(reqData);
    if (ret != RC_OK) {
        CAMERA_LOGE("error: CMD_QUEUE_INIT failed, ret = %{public}d", ret);
        return RC_ERROR;
    }

    return ret;
}

RetCode CameraBuffer::CameraReqMemory(struct CameraFeature feature, int unsigned buffCont)
{
    int32_t ret;
    bool isFailed = false;
    uint32_t capabilities = 0;

    struct HdfSBuf *reqData = HdfSbufObtainDefaultSize();
    CHECK_SBUF_RET(reqData);

    struct HdfSBuf *respData = HdfSbufObtainDefaultSize();
    CHECK_SBUF_RET(respData);

    {
        std::lock_guard<std::recursive_mutex> l(bufferMapMutex_);
        mmapArray_.resize(buffCont);
        offArray_.resize(buffCont);
        lengthArray_.resize(buffCont);
    }

    ret = SendDeviceInfo(reqData, feature, true);
    CHECK_RETURN_RESULT(ret);

    isFailed |= !HdfSbufWriteUint32(reqData, buffCont);
    isFailed |= !HdfSbufWriteUint32(reqData, memoryType_);
    isFailed |= !HdfSbufWriteUint32(reqData, capabilities);
    CHECK_RETURN_RESULT(isFailed);

    ret = SendCameraCmd(CMD_REQ_MEMORY, reqData, respData);
    HdfSbufRecycle(reqData);
    if (ret != RC_OK) {
        CAMERA_LOGE("error: CMD_REQ_MEMORY failed, ret = %{public}d", ret);
        return RC_ERROR;
    }

    return ret;
}

RetCode CameraBuffer::CameraQueryMemory(struct CameraFeature feature,
    struct UserCameraBuffer &userBuffer, enum CameraQueryMemeryFlags flag)
{
    int32_t ret;
    bool isFailed = false;
    uint64_t queuePtr = 0;

    struct HdfSBuf *reqData = HdfSbufObtainDefaultSize();
    CHECK_SBUF_RET(reqData);
    struct HdfSBuf *respData = HdfSbufObtainDefaultSize();
    CHECK_SBUF_RET(respData);

    ret = SendDeviceInfo(reqData, feature, true);
    CHECK_RETURN_RESULT(ret);

    isFailed |= !HdfSbufWriteUint32(reqData, userBuffer.memType);
    isFailed |= !HdfSbufWriteUint32(reqData, userBuffer.id);
    isFailed |= !HdfSbufWriteUint32(reqData, userBuffer.planeCount);
    isFailed |= !HdfSbufWriteUint32(reqData, flag);
    CHECK_RETURN_RESULT(isFailed);
    ret = SendCameraCmd(CMD_QUERY_MEMORY, reqData, respData);
    HdfSbufRecycle(reqData);
    if (ret != RC_OK) {
        CAMERA_LOGE("error: CMD_QUERY_MEMORY failed, ret = %{public}d", ret);
        return RC_ERROR;
    }
    if (memoryType_ == MEMTYPE_MMAP) {
        if (!HdfSbufReadUint32(respData, &userBuffer.planes[0].memory.offset)) {
            CAMERA_LOGE("fail to read offset!");
            return RC_ERROR;
        }
        if (!HdfSbufReadUint32(respData, &userBuffer.planes[0].length)) {
            CAMERA_LOGE("fail to read length!");
            return RC_ERROR;
        }
        if (!HdfSbufReadUint64(respData, &queuePtr)) {
            CAMERA_LOGE("fail to read queuePtr!");
            return RC_ERROR;
        }
        if (flag != RELEASE_FLAG) {
            queuePtr_ = queuePtr;
        }
    } else if (memoryType_ == MEMTYPE_USERPTR) {
        if (!HdfSbufReadUint32(respData, &userBuffer.planeCount)) {
            CAMERA_LOGE("fail to read planeCount!");
            return RC_ERROR;
        }
    } else if (memoryType_ == MEMTYPE_DMABUF) {
        if (!HdfSbufReadUint32(respData, &userBuffer.planes[0].length)) {
            CAMERA_LOGE("fail to read length!");
            return RC_ERROR;
        }
    }

    return ret;
}

RetCode CameraBuffer::CameraAllocBuffer(struct CameraFeature feature, const std::shared_ptr<FrameSpec>& frameSpec)
{
    struct UserCameraBuffer buf = {};
    struct UserCameraPlane planes[planeCount_] = {};
    uint32_t bufferId = frameSpec->buffer_->GetIndex();

    buf.memType = memoryType_;
    buf.id = bufferId;
    buf.planes = planes;
    buf.planeCount = planeCount_;
    if (CameraQueryMemory(feature, buf, ALLOC_FLAG) != 0) {
        CAMERA_LOGE("error: MEMTYPE[%{public}d] CameraQueryMemory failed: %{public}s\n", memoryType_, strerror(errno));
        return RC_ERROR;
    }
    std::lock_guard<std::recursive_mutex> l(bufferMapMutex_);
    switch (memoryType_) {
        case MEMTYPE_MMAP: {
            int bindErr = 0;
            if (EnsureMemDevBound(&bindErr) != RC_OK) {
                if (bindErr != EINVAL && bindErr != ENODEV) {
                    return RC_ERROR;
                }
                CAMERA_LOGW("MemDev bind failed with errno=%{public}d, requery queuePtr and retry once\n",
                    bindErr);
                std::memset(planes, 0, sizeof(planes));
                if (CameraQueryMemory(feature, buf, ALLOC_FLAG) != RC_OK ||
                    EnsureMemDevBound(&bindErr) != RC_OK) {
                    CAMERA_LOGE("MemDev bind retry failed, errno=%{public}d\n", bindErr);
                    return RC_ERROR;
                }
            }
            lengthArray_[bufferId] = buf.planes[0].length;
            offArray_[bufferId] = buf.planes[0].memory.offset;
            mmapArray_[bufferId] = mmap(NULL, buf.planes[0].length, PROT_READ | PROT_WRITE, MAP_SHARED,
                memFd_, offArray_[bufferId]);
            if (mmapArray_[bufferId] == MAP_FAILED) {
                CAMERA_LOGE("error: mmap failed: %{public}s\n", strerror(errno));
                mmapArray_[bufferId] = nullptr;
                CloseMemDev();
                return RC_ERROR;
            }
            break;
        }
        case MEMTYPE_USERPTR:
            if (buf.planeCount > frameSpec->buffer_->GetSize()) {
                CAMERA_LOGE("user buff < buf.planeCount < frameSpec->buffer_->GetSize()\n");
                return RC_ERROR;
            }
            break;
        case MEMTYPE_DMABUF:
            lengthArray_[bufferId] = buf.planes[0].length;
            mmapArray_[bufferId] = mmap(NULL, lengthArray_[bufferId], PROT_READ | PROT_WRITE, MAP_SHARED,
                frameSpec->buffer_->GetFileDescriptor(), 0);
            break;
        default:
            CAMERA_LOGE("It can not be happening - incorrect memory type\n");
            return RC_ERROR;
    }

    return RC_OK;
}

RetCode CameraBuffer::CameraStreamQueue(struct CameraFeature feature, const std::shared_ptr<FrameSpec>& frameSpec)
{
    int32_t ret;
    bool isFailed = false;

    struct HdfSBuf *reqData = HdfSbufObtainDefaultSize();
    CHECK_SBUF_RET(reqData);

    struct HdfSBuf *respData = HdfSbufObtainDefaultSize();
    CHECK_SBUF_RET(respData);

    ret = SendDeviceInfo(reqData, feature, true);
    CHECK_RETURN_RESULT(ret);

    isFailed |= !HdfSbufWriteUint32(reqData, memoryType_);
    isFailed |= !HdfSbufWriteUint32(reqData, frameSpec->buffer_->GetIndex());
    isFailed |= !HdfSbufWriteUint32(reqData, planeCount_);
    isFailed |= !HdfSbufWriteUint32(reqData, frameSpec->buffer_->GetSize());
    if (memoryType_ == MEMTYPE_USERPTR) {
        isFailed |= !HdfSbufWriteUint64(reqData, (uint64_t)frameSpec->buffer_->GetVirAddress());
    } else if (memoryType_ == MEMTYPE_MMAP) {
        isFailed |= !HdfSbufWriteUint32(reqData, offArray_[frameSpec->buffer_->GetIndex()]);
    } else if (memoryType_ == MEMTYPE_DMABUF) {
        isFailed |= !HdfSbufWriteUint32(reqData, frameSpec->buffer_->GetFileDescriptor());
    }
    CHECK_RETURN_RESULT(isFailed);
    ret = SendCameraCmd(CMD_STREAM_QUEUE, reqData, respData);
    HdfSbufRecycle(reqData);
    if (ret != RC_OK) {
        CAMERA_LOGE("error: CMD_STREAM_QUEUE failed, ret = %{public}d", ret);
        return RC_ERROR;
    }
    {
        std::lock_guard<std::recursive_mutex> l(bufferMapMutex_);
        bufferMap[frameSpec->buffer_->GetIndex()] = frameSpec;
    }

    return ret;
}

RetCode CameraBuffer::CameraStreamDequeue(struct CameraFeature feature)
{
    int32_t ret;
    uint32_t id = 0;
    bool isFailed = false;

    struct HdfSBuf *reqData = HdfSbufObtainDefaultSize();
    CHECK_SBUF_RET(reqData);

    struct HdfSBuf *respData = HdfSbufObtainDefaultSize();
    CHECK_SBUF_RET(respData);

    ret = SendDeviceInfo(reqData, feature, true);
    CHECK_RETURN_RESULT(ret);

    isFailed |= !HdfSbufWriteUint32(reqData, memoryType_);
    isFailed |= !HdfSbufWriteUint32(reqData, planeCount_);
    isFailed |= !HdfSbufWriteUint32(reqData, USER_BUFFER_BLOCKING);
    CHECK_RETURN_RESULT(isFailed);

    ret = SendCameraCmd(CMD_STREAM_DEQUEUE, reqData, respData);
    HdfSbufRecycle(reqData);
    if (ret != RC_OK) {
        CAMERA_LOGE("error: CMD_STREAM_DEQUEUE failed, ret = %{public}d", ret);
        return RC_ERROR;
    }

    if (!HdfSbufReadUint32(respData, &id)) {
        CAMERA_LOGE("fail to read Uint32 value!");
        HdfSbufRecycle(respData);
        return RC_ERROR;
    }
    HdfSbufRecycle(respData);

    std::shared_ptr<FrameSpec> frameSpec = nullptr;
    {
        std::lock_guard<std::recursive_mutex> l(bufferMapMutex_);
        if (id >= mmapArray_.size() || mmapArray_[id] == nullptr) {
            CAMERA_LOGE("invalid buffer id:%{public}u or mmapArray_ entry is null", id);
            return RC_ERROR;
        }
        if (bufferMap.count(id) == 0 || bufferMap[id] == nullptr || bufferMap[id]->buffer_ == nullptr) {
            CAMERA_LOGE("bufferMap entry missing or null for id:%{public}u", id);
            return RC_ERROR;
        }

        frameSpec = bufferMap[id];
        auto buffer = frameSpec->buffer_;
        uint32_t kernelLen = lengthArray_[id];
        uint32_t dstSize = buffer->GetSize();
        errno_t memRet = memcpy_s(buffer->GetVirAddress(), dstSize, mmapArray_[id], kernelLen);
        if (memRet != EOK) {
            CAMERA_LOGE("CameraStreamDequeue memcpy_s failed, id=%{public}u dstSize=%{public}u kernelLen=%{public}u ret=%{public}d",
                id, dstSize, kernelLen, memRet);
            return RC_ERROR;
        }
        buffer->SetBufferStatus(CAMERA_BUFFER_STATUS_OK);
    }

    {
        std::lock_guard<std::mutex> l(callbackMutex_);
        if (dequeueBuffer_ != nullptr) {
            dequeueBuffer_(frameSpec);
        }
    }

    return RC_OK;
}

RetCode CameraBuffer::CameraReleaseBuffers(struct CameraFeature feature)
{
    struct UserCameraBuffer buf = {};
    struct UserCameraPlane planes[planeCount_] = {};
    RetCode result = RC_OK;

    std::lock_guard<std::recursive_mutex> l(bufferMapMutex_);
    for (int32_t i = 0; i < static_cast<int32_t>(mmapArray_.size()); ++i) {
        std::memset(planes, 0, sizeof(planes));
        buf.memType = memoryType_;
        buf.id = static_cast<uint32_t>(i);
        buf.planes = planes;
        buf.planeCount = planeCount_;

        bool queryOk = (CameraQueryMemory(feature, buf, RELEASE_FLAG) == 0);
        if (!queryOk) {
            CAMERA_LOGE("error: CameraQueryMemory failed, id=%{public}d: %{public}s\n", i, strerror(errno));
            result = RC_ERROR;
        }
        if (memoryType_ == MEMTYPE_MMAP && mmapArray_[i] != nullptr && mmapArray_[i] != MAP_FAILED) {
            uint32_t length = queryOk ? buf.planes[0].length : 0;
            if (length == 0 && i < static_cast<int32_t>(lengthArray_.size())) {
                length = lengthArray_[i];
            }
            if (length > 0 && munmap(mmapArray_[i], length) < 0) {
                CAMERA_LOGE("munmap is fail, id=%{public}d: %{public}s\n", i, strerror(errno));
                result = RC_ERROR;
            }
            mmapArray_[i] = nullptr;
        }
    }

    CloseMemDev();
    if (CameraReqMemory(feature, 0) != RC_OK) {
        CAMERA_LOGE("error: CameraReqMemory release failed\n");
        result = RC_ERROR;
    }
    return result;
}

void CameraBuffer::SetCameraBufferCallback(BufCallback cb)
{
    CAMERA_LOGD("SetCallback OK.");
    std::lock_guard<std::mutex> l(callbackMutex_);
    dequeueBuffer_ = cb;
}

RetCode CameraBuffer::Flush(char *deviceName)
{
    CAMERA_LOGD("Flush\n");

    if (deviceName == nullptr) {
        CAMERA_LOGE("Flush deviceName ptr is nullptr, line: %{public}d", __LINE__);
        return RC_ERROR;
    }
    return RC_OK;
}

} // namespace OHOS::Camera
