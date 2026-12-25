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

#include "algo_ca.h"

#include <chrono>
#include <unistd.h>

#include <cinttypes>
#include "securec.h"

#include "face_log.h"
#include "common_define.h"

namespace OHOS::HDI::FaceAuth {

namespace {
/*
 * A consumer listener must be registered even though frames are drained by ConsumerLoop: the
 * buffer queue rejects producer RequestBuffer calls when no listener is registered.
 */
class AlgoCaConsumerListener : public IBufferConsumerListener {
public:
    void OnBufferAvailable() override {}
};
}

namespace {

enum {
    S_ACQUIRE_IMAGE,
    S_COMPUTE_FEATURE,
    S_SEND_FEATURE,
    S_ON_RESULT
};

enum {
    E_ACQUIRE_IMAGE,
    E_COMPUTE_FEATURE,
    E_SEND_FEATURE,
    E_ON_RESULT
};

constexpr uint64_t ACQUIRE_IMAGE_TIMEOUT_MS = 8000;
constexpr size_t MAX_PENDING_FRAMES = 1;
constexpr int64_t ALGO_SAMPLE_INTERVAL_MS = 100; // sample ~10fps for the algorithm
constexpr uint64_t ENROLL_TIMEOUT_MS = 30000;
constexpr uint64_t AUTH_TIMEOUT_MS = 10000;
constexpr uint64_t IDENTIFY_TIMEOUT_MS = 10000;

constexpr uint32_t ENROLL_PROGRESS_START = 0;
constexpr uint32_t ENROLL_PROGRESS_ACQUIRE_IMAGE = 30;
constexpr uint32_t ENROLL_PROGRESS_COMPUTE_FEATURE = 60;
constexpr uint32_t ENROLL_PROGRESS_SEND_FEATURE = 80;
constexpr uint32_t ENROLL_PROGRESS_NEAR_COMPLETE = 90;
constexpr uint32_t ENROLL_PROGRESS_COMPLETE = 100;
constexpr uint32_t ENROLL_PROGRESS_PERCENTAGE_MAX = 100;
#define ENROLL_PROGRESS_JSON_PREFIX R"({"percentage":")"
#define ENROLL_PROGRESS_JSON_SUFFIX R"("})"

// Invalid fence descriptor for Graphics buffer operations
#define INVALID_FENCE_FD (-1)
}

AlgoCa::AlgoCa()
{
    scheduleInfo_.state.store(IDLE, std::memory_order_relaxed);
}

AlgoCa::~AlgoCa()
{
    LOG_DEBUG("algo ca is destroyed");
    if (algoInitialized_.load(std::memory_order_acquire)) {
        std::vector<uint8_t> out;
        auto ret = DestroyAlgo({}, out);
        if (IfTrueLogError(ret != RESULT_SUCCESS, "destroy algo failed, ret = %" LOG_PUBLIC "d", ret)) {
            return;
        }
    }
    if (!feature_.empty()) {
        (void)memset_s(feature_.data(), feature_.size(), 0, feature_.size());
    }
    if (!image_.data.empty()) {
        (void)memset_s(image_.data.data(), image_.data.size(), 0, image_.data.size());
    }
}

ResultCode AlgoCa::Init(FrameworkCaCallback *callback, InitParam &outParam,
    const std::vector<uint8_t> &in, std::vector<uint8_t> &out)
{
    (void)in;
    (void)out;
    LOG_DEBUG("enter init");
    if (callback == nullptr) {
        LOG_ERROR("api is nullptr");
        return RESULT_BAD_PARAM;
    }

    if (consumerSurface_ = Surface::CreateSurfaceAsConsumer(); consumerSurface_ == nullptr) {
        LOG_ERROR("create consumer failed");
        return RESULT_GENERAL_ERROR;
    }
    // Match the camera MPI reference consumer exactly: no default geometry/usage/format is set,
    // otherwise the camera producer's RequestBuffer can come back with a null buffer.
    if (auto producer = consumerSurface_->GetProducer(); producer != nullptr) {
        producer->SetQueueSize(8);
    }
    consumerListener_ = sptr<AlgoCaConsumerListener>::MakeSptr();
    if (consumerSurface_->RegisterConsumerListener(consumerListener_) != GSERROR_OK) {
        LOG_ERROR("register consumer listener failed");
        return RESULT_GENERAL_ERROR;
    }
    frameworkCaCallback_ = *callback;
    outParam.enrollTimeoutMs = ENROLL_TIMEOUT_MS;
    outParam.authTimeoutMs = AUTH_TIMEOUT_MS;
    outParam.identifyTimeoutMs = IDENTIFY_TIMEOUT_MS;
    LOG_DEBUG("leave init");
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::Destroy(const std::vector<uint8_t> &in, std::vector<uint8_t> &out)
{
    (void)in;
    (void)out;
    LOG_DEBUG("destroy");
    StopConsumerLoop();
    DrainPendingBuffers();
    consumerSurface_ = nullptr;
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::SetCameraAbility(const std::vector<uint8_t> &cameraAbility)
{
    LOG_DEBUG("set camera ability");
    return frameworkCaCallback_.updateCameraSettings(cameraAbility);
}

ResultCode AlgoCa::GetStreamInfos(std::vector<StreamInfo> &streamInfos)
{
    auto producer = consumerSurface_->GetProducer();
    if (producer == nullptr) {
        LOG_ERROR("get buffer producer failed");
        return RESULT_GENERAL_ERROR;
    }

    StreamInfo streamInfo;
    // The P7885 vendor camera only advertises YUV420SP (NV21/NV12) stream configs; requesting
    // RGBA makes the HAL accept the stream but never deliver a frame (and can crash the ISP AWB).
    streamInfo.format = GRAPHIC_PIXEL_FMT_YCRCB_420_SP;
    streamInfo.producer = producer;
    streamInfos.emplace_back(streamInfo);

    return RESULT_SUCCESS;
}

ResultCode AlgoCa::GetCaptureSetting(OperationType operationType, uint8_t gnssMode,
    std::vector<uint8_t> &outCaptureSetting)
{
    (void)operationType;
    (void)gnssMode;
    (void)outCaptureSetting;
    return RESULT_OPERATION_NOT_SUPPORT;
}

int32_t AlgoCa::OnCameraResult(uint64_t timestamp, const std::vector<uint8_t> &data)
{
    (void)timestamp;
    (void)data;
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::BeginEnroll(uint64_t scheduleId, EnrollParam &param,
    const std::vector<uint8_t> &in, std::vector<uint8_t> &out)
{
    (void)param;
    (void)in;
    (void)out;
    LOG_DEBUG("enter beginEnroll");
    ScheduleState expectedState = IDLE;
    ScheduleState desiredState = ENROLLING;
    if (scheduleInfo_.state.compare_exchange_strong(expectedState, desiredState) != true) {
        LOG_ERROR("schedule is not idle, scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
        return RESULT_BUSY;
    }
    expectRotationDirection_ = IFaceAlgoAdapter::RotationDirection::NONE;
    getRotationDirectionFlag_ = false;
    SetEnrollProgress(ENROLL_PROGRESS_START, false);
    return StartSchedule(scheduleId);
}

ResultCode AlgoCa::EndEnroll(uint64_t scheduleId, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    (void)in;
    (void)out;
    LOG_DEBUG("enter endEnroll");
    auto ret = StopSchedule(scheduleId);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("stop schedule failed, scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
        SetEnrollProgress(ENROLL_PROGRESS_START, false);
        return ret;
    }
    SetEnrollProgress(ENROLL_PROGRESS_COMPLETE, false);
    LOG_DEBUG("exit endEnroll");
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::BeginAuth(uint64_t scheduleId, AuthParam &param,
    const std::vector<uint8_t> &in, std::vector<uint8_t> &out)
{
    (void)param;
    (void)in;
    (void)out;
    LOG_DEBUG("enter beginAuth");
    ScheduleState expectedState = IDLE;
    ScheduleState desiredState = AUTHENTICATING;
    if (scheduleInfo_.state.compare_exchange_strong(expectedState, desiredState) != true) {
        LOG_ERROR("schedule is not idle, scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
        return RESULT_BUSY;
    }

    return StartSchedule(scheduleId);
}

ResultCode AlgoCa::EndAuth(uint64_t scheduleId, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    (void)in;
    (void)out;
    LOG_DEBUG("enter endAuth");
    return StopSchedule(scheduleId);
}

ResultCode AlgoCa::BeginIdentify(uint64_t scheduleId, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    (void)in;
    (void)out;
    LOG_DEBUG("enter beginIdentify");
    ScheduleState expectedState = IDLE;
    ScheduleState desiredState = IDENTIFYING;
    if (scheduleInfo_.state.compare_exchange_strong(expectedState, desiredState) != true) {
        LOG_ERROR("schedule is not idle, scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
        return RESULT_BUSY;
    }

    return StartSchedule(scheduleId);
}

ResultCode AlgoCa::EndIdentify(uint64_t scheduleId, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    (void)in;
    (void)out;
    LOG_DEBUG("enter endIdentify");
    return StopSchedule(scheduleId);
}

ResultCode AlgoCa::Cancel(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    (void)in;
    (void)out;
    LOG_DEBUG("enter cancel");
    if (scheduleInfo_.state.load(std::memory_order_acquire) == END ||
        scheduleInfo_.state.load(std::memory_order_acquire) == IDLE) {
        LOG_INFO("schedule is idle or end, scheduleId = %" LOG_PUBLIC PRIu64 " cancel", scheduleId);
        if (scheduleInfo_.stateMachine != nullptr) {
            LOG_INFO("end state cancel");
            scheduleInfo_.stateMachine->Cancel(reason);
        }
        return RESULT_SUCCESS;
    }
    if (scheduleInfo_.scheduleId != scheduleId) {
        LOG_ERROR("scheduleId is not match, scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
        return RESULT_BUSY;
    }

    if (scheduleInfo_.stateMachine != nullptr) {
        scheduleInfo_.stateMachine->Cancel(reason);
    } else {
        scheduleInfo_.state.store(IDLE, std::memory_order_release);
    }

    LOG_DEBUG("leave cancel");
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::BeginUpgradeTemplate(uint64_t scheduleId,
    const std::vector<uint64_t> &templateIdList,
    const std::vector<uint8_t> &in, std::vector<uint8_t> &out)
{
    (void)scheduleId;
    (void)templateIdList;
    (void)in;
    (void)out;
    LOG_ERROR("BeginUpgradeTemplate is not supported");

    return RESULT_OPERATION_NOT_SUPPORT;
}

ResultCode AlgoCa::EndUpgradeTemplate(uint64_t scheduleId, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    (void)scheduleId;
    (void)in;
    (void)out;
    return RESULT_OPERATION_NOT_SUPPORT;
}

ResultCode AlgoCa::InitAlgo(const std::vector<uint8_t> &in, std::vector<uint8_t> &out)
{
    (void)in;
    (void)out;
    LOG_DEBUG("enter initAlgo");
    if (algoInitialized_.load(std::memory_order_acquire)) {
        LOG_WARN("algo is already initialized");
        return RESULT_SUCCESS;
    }
    if (faceAlgoAdapter_ == nullptr) {
        faceAlgoAdapter_ = IFaceAlgoAdapter::Create();
        if (faceAlgoAdapter_ == nullptr) {
            LOG_ERROR("face algo adapter is null, plugin may not be loaded");
            return RESULT_GENERAL_ERROR;
        }
    }
    auto ret = faceAlgoAdapter_->Init();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "init algo failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }
    algoInitialized_.store(true, std::memory_order_release);
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::DestroyAlgo(const std::vector<uint8_t> &in, std::vector<uint8_t> &out)
{
    (void)in;
    (void)out;
    LOG_DEBUG("enter destroyAlgo");
    if (IfTrueLogError(!algoInitialized_.load(std::memory_order_acquire), "algo is not initialized")) {
        return RESULT_NEED_INIT;
    }
    if (faceAlgoAdapter_ == nullptr) {
        LOG_ERROR("faceAlgoAdapter_ is null");
        return RESULT_BAD_PARAM;
    }
    auto ret = faceAlgoAdapter_->Release();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "release algo failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }
    algoInitialized_.store(false, std::memory_order_release);
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::GetSensorInfo(std::string &outSensorInfo)
{
    LOG_DEBUG("Obtain the sensor information. Now return null");
    outSensorInfo.clear();
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::GetEnrollmentProgress(std::string &outEnrollmentProgress)
{
    LOG_DEBUG("Obtain the input progress");
    outEnrollmentProgress = enrollmentProgress_;
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::SetCachedTemplates(const std::vector<uint64_t> &cachedTemplateIdList)
{
    (void)cachedTemplateIdList;
    // Set cached templates. algo ca does not do anything in this version.
    LOG_DEBUG("Set cached templates. algo ca do nothing");
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::SendCommand(uint32_t commandId, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    LOG_DEBUG("enter sendCommand");
    switch (commandId) {
        case ALGO_CA_CMD_FINISH:
            LOG_DEBUG("enter finish command");
            return OnFinishCommand(in, out);
        case ALGO_CA_CMD_SET_IMAGE_ENCODE_TYPE:
            LOG_DEBUG("enter set image encode type command");
            return OnSetImageEncodeTypeCommand(in, out);
        default:
            LOG_ERROR("unsupported commandId %" LOG_PUBLIC "d", commandId);
            break;
    }

    return RESULT_OPERATION_NOT_SUPPORT;
}

ResultCode AlgoCa::SendGetParamCmd()
{
    std::vector<uint8_t> in;
    auto tmpPtr = reinterpret_cast<uint8_t*>(&scheduleInfo_.scheduleId);
    in.insert(in.cend(), tmpPtr, tmpPtr + sizeof(scheduleInfo_.scheduleId));
    int32_t scheduleState = scheduleInfo_.state.load(std::memory_order_relaxed);
    tmpPtr = reinterpret_cast<uint8_t*>(&scheduleState);
    in.insert(in.cend(), tmpPtr, tmpPtr + sizeof(scheduleState));

    std::vector<uint8_t> out;
    return frameworkCaCallback_.sendCommand(ALGO_TA_CMD_GET_PARAM, in, out);
}

void AlgoCa::BufferConsumerListener::OnBufferAvailable()
{
    if (algoCa_ != nullptr) {
        algoCa_->OnImageBufferAvailable();
    }
}

static bool Yuv420spToRgba(const uint8_t *src, size_t srcSize, uint32_t width, uint32_t height,
    uint32_t stride, int32_t format, std::vector<uint8_t> &dst);
static bool ScaleYuv420sp(const uint8_t *src, uint32_t srcW, uint32_t srcH, uint32_t srcStride,
    uint8_t *dst, uint32_t dstW, uint32_t dstH, uint32_t dstStride);
static void RotateRgba90CW(const uint8_t *src, uint32_t width, uint32_t height, std::vector<uint8_t> &dst);
static void FlipRgbaHorizontal(uint8_t *data, uint32_t width, uint32_t height);

void AlgoCa::StartConsumerLoop()
{
    if (consumerRunning_.exchange(true, std::memory_order_acq_rel)) {
        return;
    }
    if (consumerLoopThread_.joinable()) {
        consumerLoopThread_.join();
    }
    consumerLoopThread_ = std::thread([this]() { ConsumerLoop(); });
}

void AlgoCa::StopConsumerLoop()
{
    consumerRunning_.store(false, std::memory_order_release);
    if (consumerLoopThread_.joinable()) {
        consumerLoopThread_.join();
    }
}

void AlgoCa::ConsumerLoop()
{
    while (consumerRunning_.load(std::memory_order_acquire)) {
        auto tLoopStart = std::chrono::steady_clock::now();
        sptr<SurfaceBuffer> buffer = nullptr;
        int32_t fence = -1;
        int64_t timestamp = 0;
        Rect damage = {};
        auto gsErr = consumerSurface_->AcquireBuffer(buffer, fence, timestamp, damage);
        if (gsErr != GSERROR_OK || buffer == nullptr) {
            usleep(2000);
            continue;
        }
        auto tAcq = std::chrono::steady_clock::now();
        auto bufferAddr = static_cast<uint8_t*>(buffer->GetVirAddr());
        auto bufferSize = static_cast<uint32_t>(buffer->GetSize());
        int32_t format = buffer->GetFormat();
        uint32_t width = static_cast<uint32_t>(buffer->GetWidth());
        uint32_t height = static_cast<uint32_t>(buffer->GetHeight());
        int32_t strideValue = buffer->GetStride();
        uint32_t stride = strideValue > 0 ? static_cast<uint32_t>(strideValue) : width;
        if (frameLogFormat_ != format || frameLogStride_ != stride) {
            LOG_INFO("camera frame format=%" LOG_PUBLIC "d %" LOG_PUBLIC "ux%" LOG_PUBLIC "u stride=%"
                LOG_PUBLIC "u size=%" LOG_PUBLIC "u", format, width, height, stride, bufferSize);
            frameLogFormat_ = format;
            frameLogStride_ = stride;
        }
        ++frameCount_;
        if (frameCount_ % 60 == 0) {
            LOG_INFO("camera frames received: %" LOG_PUBLIC PRIu64 ", last %" LOG_PUBLIC "ux%" LOG_PUBLIC
                "u stride=%" LOG_PUBLIC "u pending=%" LOG_PUBLIC "zu", frameCount_, width, height, stride,
                pendingBuffers_.size());
        }
        auto tConvStart = std::chrono::steady_clock::now();
        std::vector<uint8_t> rgba;
        bool converted = false;
        const uint8_t *convSrc = bufferAddr;
        size_t convSize = bufferSize;
        uint32_t convWidth = width;
        uint32_t convHeight = height;
        uint32_t convStride = stride;
        std::vector<uint8_t> yuvSmall;
        if ((format == GRAPHIC_PIXEL_FMT_YCRCB_420_SP || format == GRAPHIC_PIXEL_FMT_YCBCR_420_SP) &&
            bufferAddr != nullptr && width >= 640 && height >= 480) {
            // Selected: 1/2 scale (1280x960 -> 640x480) for 30fps preview.
            uint32_t sw = width / 2;
            uint32_t sh = height / 2;
            yuvSmall.resize(static_cast<size_t>(sw) * sh * 3 / 2);
            if (ScaleYuv420sp(bufferAddr, width, height, stride, yuvSmall.data(), sw, sh, sw)) {
                convSrc = yuvSmall.data();
                convSize = yuvSmall.size();
                convWidth = sw;
                convHeight = sh;
                convStride = sw;
            }
        }
        if (convSrc != nullptr && convSize > 0) {
            if (format == GRAPHIC_PIXEL_FMT_YCRCB_420_SP || format == GRAPHIC_PIXEL_FMT_YCBCR_420_SP) {
                converted = Yuv420spToRgba(convSrc, convSize, convWidth, convHeight, convStride, format, rgba);
                if (converted) {
                    width = convWidth;
                    height = convHeight;
                }
            } else if (format == GRAPHIC_PIXEL_FMT_RGBA_8888) {
                rgba.assign(convSrc, convSrc + convSize);
                converted = true;
            }
        }
        auto tConvEnd = std::chrono::steady_clock::now();
        consumerSurface_->ReleaseBuffer(buffer, fence);
        if (!converted) {
            LOG_ERROR("unsupported frame format %" LOG_PUBLIC "d %" LOG_PUBLIC "ux%" LOG_PUBLIC "u", format, width, height);
            continue;
        }
        // The camera sensor is mounted rotated; rotate the frame upright so both the
        // preview and the face algorithm see a normal (portrait) face.
        {
            std::vector<uint8_t> rotated;
            RotateRgba90CW(rgba.data(), width, height, rotated);
            if (!rotated.empty()) {
                rgba.swap(rotated);
                std::swap(width, height);
            }
        }
        auto tPrevStart = std::chrono::steady_clock::now();
        ForwardPreview(rgba, width, height);
        auto tPrevEnd = std::chrono::steady_clock::now();
        if (frameCount_ % 30 == 0) {
            auto ms = [](auto a, auto b) {
                return std::chrono::duration_cast<std::chrono::milliseconds>(b - a).count();
            };
            LOG_INFO("perf: acq=%" LOG_PUBLIC "lld conv=%" LOG_PUBLIC "lld prev=%" LOG_PUBLIC "lld",
                static_cast<long long>(ms(tLoopStart, tAcq)),
                static_cast<long long>(ms(tConvStart, tConvEnd)),
                static_cast<long long>(ms(tPrevStart, tPrevEnd)));
        }
        auto now = std::chrono::steady_clock::now();
        bool shouldSample = (lastAlgoPushTime_.time_since_epoch().count() == 0) ||
            (now - lastAlgoPushTime_ >= std::chrono::milliseconds(ALGO_SAMPLE_INTERVAL_MS));
        if (shouldSample) {
            lastAlgoPushTime_ = now;
            // Preview stays as the camera mirror view, but the algorithm must see the
            // opposite left/right (un-mirrored) so the turn guidance matches real life.
            FlipRgbaHorizontal(rgba.data(), width, height);
            {
                std::lock_guard<std::mutex> lock(bufferMutex_);
                PendingBuffer pending;
                pending.data = std::move(rgba);
                pending.width = width;
                pending.height = height;
                pendingBuffers_.push_back(std::move(pending));
                while (pendingBuffers_.size() > MAX_PENDING_FRAMES) {
                    pendingBuffers_.pop_front();
                }
            }
            imageBufferSem_->Post();
        }
    }
}

static bool ScaleRgbaToBuffer(const std::vector<uint8_t> &src, uint32_t srcWidth, uint32_t srcHeight,
    uint8_t *dst, uint32_t dstWidth, uint32_t dstHeight, uint32_t dstStride)
{
    if (src.empty() || dst == nullptr || srcWidth == 0 || srcHeight == 0 || dstWidth == 0 || dstHeight == 0) {
        return false;
    }
    if (dstStride < dstWidth * 4) {
        return false;
    }
    if (src.size() < static_cast<size_t>(srcWidth) * srcHeight * 4) {
        return false;
    }
    // Center-crop the camera frame to a square first, then scale it to the preview surface size.
    uint32_t cropSize = srcWidth < srcHeight ? srcWidth : srcHeight;
    uint32_t cropX = (srcWidth - cropSize) / 2;
    uint32_t cropY = (srcHeight - cropSize) / 2;
    for (uint32_t y = 0; y < dstHeight; ++y) {
        uint32_t srcY = cropY + static_cast<uint32_t>(static_cast<uint64_t>(y) * cropSize / dstHeight);
        const uint8_t *srcRow = src.data() + (static_cast<size_t>(srcY) * srcWidth + cropX) * 4;
        uint8_t *dstRow = dst + static_cast<size_t>(y) * dstStride;
        for (uint32_t x = 0; x < dstWidth; ++x) {
            uint32_t srcX = static_cast<uint32_t>(static_cast<uint64_t>(x) * cropSize / dstWidth);
            const uint8_t *srcPixel = srcRow + static_cast<size_t>(srcX) * 4;
            dstRow[x * 4] = srcPixel[0];
            dstRow[x * 4 + 1] = srcPixel[1];
            dstRow[x * 4 + 2] = srcPixel[2];
            dstRow[x * 4 + 3] = 0xFF;
        }
    }
    return true;
}

void AlgoCa::ForwardPreview(const std::vector<uint8_t> &rgba, uint32_t width, uint32_t height)
{
    sptr<Surface> preview;
    {
        std::lock_guard<std::mutex> lock(previewMutex_);
        preview = previewSurface_;
    }
    if (preview == nullptr || rgba.empty() || width == 0 || height == 0) {
        return;
    }
    int32_t defaultWidth = preview->GetDefaultWidth();
    int32_t defaultHeight = preview->GetDefaultHeight();
    uint32_t targetWidth = defaultWidth > 0 ? static_cast<uint32_t>(defaultWidth) : width;
    uint32_t targetHeight = defaultHeight > 0 ? static_cast<uint32_t>(defaultHeight) : height;
    BufferRequestConfig config = {};
    config.width = static_cast<int32_t>(targetWidth);
    config.height = static_cast<int32_t>(targetHeight);
    config.strideAlignment = 0;
    config.format = GRAPHIC_PIXEL_FMT_RGBA_8888;
    config.usage = preview->GetDefaultUsage();
    config.timeout = 0;
    if (previewDiag_ < 10) {
        LOG_INFO("preview diag #%" LOG_PUBLIC PRIu64 ": uid=%" LOG_PUBLIC PRIu64 ", default %"
            LOG_PUBLIC "dx%" LOG_PUBLIC "d usage=%" LOG_PUBLIC PRIu64 " queue=%" LOG_PUBLIC "u frame=%"
            LOG_PUBLIC "ux%" LOG_PUBLIC "u target=%" LOG_PUBLIC "ux%" LOG_PUBLIC "u", previewDiag_,
            preview->GetUniqueId(), defaultWidth, defaultHeight, preview->GetDefaultUsage(),
            preview->GetQueueSize(), width, height, targetWidth, targetHeight);
    }
    ++previewDiag_;

    sptr<SurfaceBuffer> buffer = nullptr;
    int32_t fence = -1;
    auto tReqStart = std::chrono::steady_clock::now();
    auto reqRet = preview->RequestBuffer(buffer, fence, config);
    auto tReqEnd = std::chrono::steady_clock::now();
    bool firstDiag = (previewReqOk_ + previewReqFail_) < 10;
    if (reqRet == GSERROR_BINDER) {
        auto cleanRet = preview->CleanCache(false);
        auto retryRet = preview->RequestBuffer(buffer, fence, config);
        LOG_ERROR("preview reuse retry: binder, CleanCache ret=%" LOG_PUBLIC "d, retry ret=%" LOG_PUBLIC
            "d, seq=%" LOG_PUBLIC "u", cleanRet, retryRet, buffer == nullptr ? 0 : buffer->GetSeqNum());
        reqRet = retryRet;
    }
    if (reqRet != GSERROR_OK || buffer == nullptr) {
        if (firstDiag || previewReqFail_ % 120 == 0) {
            LOG_ERROR("preview RequestBuffer failed, uid=%" LOG_PUBLIC PRIu64 ", ret=%" LOG_PUBLIC
                "d, req=%" LOG_PUBLIC "dx%" LOG_PUBLIC "d, fails=%" LOG_PUBLIC PRIu64 ", queue=%"
                LOG_PUBLIC "u", preview->GetUniqueId(), reqRet, config.width, config.height,
                previewReqFail_, preview->GetQueueSize());
        }
        ++previewReqFail_;
        return;
    }
    ++previewReqOk_;
    if (firstDiag || previewReqOk_ % 120 == 0) {
        LOG_INFO("preview buffer got: uid=%" LOG_PUBLIC PRIu64 ", seq=%" LOG_PUBLIC "u usage=%"
            LOG_PUBLIC PRIu64 ", fmt=%" LOG_PUBLIC "d, %" LOG_PUBLIC "dx%" LOG_PUBLIC "d stride=%"
            LOG_PUBLIC "d size=%" LOG_PUBLIC "d", preview->GetUniqueId(), buffer->GetSeqNum(),
            buffer->GetUsage(), buffer->GetFormat(), buffer->GetWidth(), buffer->GetHeight(),
            buffer->GetStride(), buffer->GetSize());
    }
    auto mapRet = buffer->Map();
    auto addr = static_cast<uint8_t*>(buffer->GetVirAddr());
    if (firstDiag) {
        LOG_INFO("preview buffer map: seq=%" LOG_PUBLIC "u mapRet=%" LOG_PUBLIC "d mapped=%"
            LOG_PUBLIC "d", buffer->GetSeqNum(), mapRet, addr != nullptr ? 1 : 0);
    }
    if (addr == nullptr) {
        if (firstDiag || previewMapFail_ % 120 == 0) {
            LOG_ERROR("preview buffer unmappable: mapRet=%" LOG_PUBLIC "d, usage=%" LOG_PUBLIC PRIu64
                ", fmt=%" LOG_PUBLIC "d, %" LOG_PUBLIC "dx%" LOG_PUBLIC "d stride=%" LOG_PUBLIC
                "d size=%" LOG_PUBLIC "d, fails=%" LOG_PUBLIC PRIu64, mapRet, buffer->GetUsage(),
                buffer->GetFormat(), buffer->GetWidth(), buffer->GetHeight(), buffer->GetStride(),
                buffer->GetSize(), previewMapFail_);
        }
        ++previewMapFail_;
        (void)preview->CancelBuffer(buffer);
        return;
    }
    auto dstWidth = static_cast<uint32_t>(buffer->GetWidth());
    auto dstHeight = static_cast<uint32_t>(buffer->GetHeight());
    auto dstStride = static_cast<uint32_t>(buffer->GetStride());
    size_t dstSize = static_cast<size_t>(dstStride) * dstHeight;
    auto tScaleStart = std::chrono::steady_clock::now();
    if (dstWidth == width && dstHeight == height && dstStride == dstWidth * 4) {
        // Most common case: no scaling. Avoid the per-pixel scalar loop.
        if (memcpy_s(addr, dstSize, rgba.data(), rgba.size()) != EOK) {
            LOG_ERROR("preview memcpy failed: seq=%" LOG_PUBLIC "u size=%" LOG_PUBLIC "zu",
                buffer->GetSeqNum(), rgba.size());
            (void)preview->CancelBuffer(buffer);
            return;
        }
    } else if (!ScaleRgbaToBuffer(rgba, width, height, addr, dstWidth, dstHeight, dstStride)) {
        LOG_ERROR("preview scale failed: seq=%" LOG_PUBLIC "u src=%" LOG_PUBLIC "ux%" LOG_PUBLIC
            "u dst=%" LOG_PUBLIC "ux%" LOG_PUBLIC "u stride=%" LOG_PUBLIC "u", buffer->GetSeqNum(),
            width, height, dstWidth, dstHeight, dstStride);
        (void)preview->CancelBuffer(buffer);
        return;
    }
    auto tScaleEnd = std::chrono::steady_clock::now();
    BufferFlushConfig flushConfig = {};
    flushConfig.damage = {0, 0, buffer->GetWidth(), buffer->GetHeight()};
    auto tFlushStart = std::chrono::steady_clock::now();
    auto flushRet = preview->FlushBuffer(buffer, -1, flushConfig);
    auto tFlushEnd = std::chrono::steady_clock::now();
    if (flushRet != GSERROR_OK) {
        if (firstDiag || previewFlushFail_ % 120 == 0) {
            LOG_ERROR("preview FlushBuffer failed, ret=%" LOG_PUBLIC "d, seq=%" LOG_PUBLIC "u, buf=%"
                LOG_PUBLIC "dx%" LOG_PUBLIC "d, fails=%" LOG_PUBLIC PRIu64, flushRet,
                buffer->GetSeqNum(), buffer->GetWidth(), buffer->GetHeight(), previewFlushFail_);
        }
        ++previewFlushFail_;
        (void)preview->CancelBuffer(buffer);
        return;
    }
    ++previewOk_;
    if (firstDiag || previewOk_ % 120 == 0) {
        LOG_INFO("preview frames flushed: %" LOG_PUBLIC PRIu64, previewOk_);
    }
    if (previewOk_ % 30 == 0) {
        auto ms = [](auto a, auto b) {
            return std::chrono::duration_cast<std::chrono::milliseconds>(b - a).count();
        };
        LOG_INFO("perf preview: req=%" LOG_PUBLIC "lld scale=%" LOG_PUBLIC "lld flush=%" LOG_PUBLIC "lld",
            static_cast<long long>(ms(tReqStart, tReqEnd)),
            static_cast<long long>(ms(tScaleStart, tScaleEnd)),
            static_cast<long long>(ms(tFlushStart, tFlushEnd)));
    }
}



static void FlipRgbaHorizontal(uint8_t *data, uint32_t width, uint32_t height)
{
    if (data == nullptr || width < 2 || height == 0) {
        return;
    }
    uint32_t *pix = reinterpret_cast<uint32_t *>(data);
    for (uint32_t y = 0; y < height; ++y) {
        uint32_t *row = pix + static_cast<size_t>(y) * width;
        for (uint32_t x = 0; x < width / 2; ++x) {
            std::swap(row[x], row[width - 1 - x]);
        }
    }
}

static void RotateRgba90CW(const uint8_t *src, uint32_t width, uint32_t height, std::vector<uint8_t> &dst)
{
    if (src == nullptr || width == 0 || height == 0) {
        return;
    }
    dst.resize(static_cast<size_t>(width) * height * 4);
    const uint32_t *srcPix = reinterpret_cast<const uint32_t *>(src);
    uint32_t *dstPix = reinterpret_cast<uint32_t *>(dst.data());
    // dst is height x width; source (x,y) -> dst (height-1-y, x)
    for (uint32_t y = 0; y < height; ++y) {
        const uint32_t *srcRow = srcPix + static_cast<size_t>(y) * width;
        for (uint32_t x = 0; x < width; ++x) {
            dstPix[static_cast<size_t>(x) * height + (height - 1 - y)] = srcRow[x];
        }
    }
}

static bool ScaleYuv420sp(const uint8_t *src, uint32_t srcW, uint32_t srcH, uint32_t srcStride,
    uint8_t *dst, uint32_t dstW, uint32_t dstH, uint32_t dstStride)
{
    if (src == nullptr || dst == nullptr || srcW == 0 || srcH == 0 || dstW == 0 || dstH == 0) {
        return false;
    }
    uint32_t cropW = srcW;
    uint32_t cropH = srcH;
    uint32_t cropX = 0;
    uint32_t cropY = 0;
    if (static_cast<uint64_t>(dstW) * srcH > static_cast<uint64_t>(srcW) * dstH) {
        cropH = static_cast<uint32_t>(static_cast<uint64_t>(srcW) * dstH / dstW);
        cropY = (srcH - cropH) / 2;
    } else {
        cropW = static_cast<uint32_t>(static_cast<uint64_t>(srcH) * dstW / dstH);
        cropX = (srcW - cropW) / 2;
    }
    cropX &= ~1u;
    cropY &= ~1u;
    cropW &= ~1u;
    cropH &= ~1u;
    if (cropW == 0 || cropH == 0) {
        return false;
    }
    for (uint32_t y = 0; y < dstH; ++y) {
        uint32_t sy = cropY + static_cast<uint32_t>(static_cast<uint64_t>(y) * cropH / dstH);
        const uint8_t *srcRow = src + static_cast<size_t>(sy) * srcStride + cropX;
        uint8_t *dstRow = dst + static_cast<size_t>(y) * dstStride;
        for (uint32_t x = 0; x < dstW; ++x) {
            uint32_t sx = static_cast<uint32_t>(static_cast<uint64_t>(x) * cropW / dstW);
            dstRow[x] = srcRow[sx];
        }
    }
    const uint8_t *srcUV = src + static_cast<size_t>(srcStride) * srcH;
    uint8_t *dstUV = dst + static_cast<size_t>(dstStride) * dstH;
    uint32_t dstUW = dstW / 2;
    uint32_t dstUH = dstH / 2;
    uint32_t cropUW = cropW / 2;
    uint32_t cropUH = cropH / 2;
    uint32_t cropUX = cropX / 2;
    uint32_t cropUY = cropY / 2;
    for (uint32_t y = 0; y < dstUH; ++y) {
        uint32_t sy = cropUY + static_cast<uint32_t>(static_cast<uint64_t>(y) * cropUH / dstUH);
        const uint8_t *srcRow = srcUV + static_cast<size_t>(sy) * srcStride + cropUX * 2;
        uint8_t *dstRow = dstUV + static_cast<size_t>(y) * dstStride;
        for (uint32_t x = 0; x < dstUW; ++x) {
            uint32_t sx = static_cast<uint32_t>(static_cast<uint64_t>(x) * cropUW / dstUW);
            dstRow[2 * x] = srcRow[2 * sx];
            dstRow[2 * x + 1] = srcRow[2 * sx + 1];
        }
    }
    return true;
}

void AlgoCa::ForwardPreviewYuv(const uint8_t *src, size_t srcSize, uint32_t width, uint32_t height,
    uint32_t stride, int32_t format)
{
    sptr<Surface> preview;
    {
        std::lock_guard<std::mutex> lock(previewMutex_);
        preview = previewSurface_;
    }
    if (preview == nullptr || src == nullptr || srcSize == 0) {
        return;
    }
    int32_t defaultWidth = preview->GetDefaultWidth();
    int32_t defaultHeight = preview->GetDefaultHeight();
    uint32_t targetWidth = defaultWidth > 0 ? static_cast<uint32_t>(defaultWidth) : width;
    uint32_t targetHeight = defaultHeight > 0 ? static_cast<uint32_t>(defaultHeight) : height;
    BufferRequestConfig config = {};
    config.width = static_cast<int32_t>(targetWidth);
    config.height = static_cast<int32_t>(targetHeight);
    config.strideAlignment = 0;
    config.format = format;
    config.usage = preview->GetDefaultUsage();
    config.timeout = 0;
    sptr<SurfaceBuffer> buffer = nullptr;
    int32_t fence = -1;
    auto reqRet = preview->RequestBuffer(buffer, fence, config);
    if (reqRet != GSERROR_OK || buffer == nullptr) {
        if (previewYuvDiag_ < 5) {
            LOG_ERROR("previewYuv RequestBuffer failed ret=%" LOG_PUBLIC "d src=%" LOG_PUBLIC "ux%"
                LOG_PUBLIC "u fmt=%" LOG_PUBLIC "d", reqRet, width, height, format);
        }
        ++previewYuvDiag_;
        return;
    }
    (void)buffer->Map();
    auto dst = static_cast<uint8_t *>(buffer->GetVirAddr());
    auto dstSize = static_cast<size_t>(buffer->GetSize());
    uint32_t dstW = static_cast<uint32_t>(buffer->GetWidth());
    uint32_t dstH = static_cast<uint32_t>(buffer->GetHeight());
    int32_t dstFormat = buffer->GetFormat();
    int32_t dstStrideValue = buffer->GetStride();
    uint32_t dstStride = dstStrideValue > 0 ? static_cast<uint32_t>(dstStrideValue) : dstW;
    if (dst == nullptr) {
        LOG_ERROR("previewYuv dst null: dstSize=%" LOG_PUBLIC "zu srcSize=%" LOG_PUBLIC "zu",
            dstSize, srcSize);
        (void)preview->CancelBuffer(buffer);
        return;
    }
    bool ok = false;
    if (dstW == width && dstH == height && dstStride >= width) {
        ok = (memcpy_s(dst, dstSize, src, srcSize) == EOK);
    } else if (dstFormat == format && dstStride >= dstW) {
        ok = ScaleYuv420sp(src, width, height, stride, dst, dstW, dstH, dstStride);
    }
    if (!ok) {
        LOG_ERROR("previewYuv copy failed: src=%" LOG_PUBLIC "ux%" LOG_PUBLIC "u stride=%" LOG_PUBLIC
            "u fmt=%" LOG_PUBLIC "d srcSize=%" LOG_PUBLIC "zu; dst=%" LOG_PUBLIC "ux%" LOG_PUBLIC
            "u stride=%" LOG_PUBLIC "u fmt=%" LOG_PUBLIC "d dstSize=%" LOG_PUBLIC "zu",
            width, height, stride, format, srcSize, dstW, dstH, dstStride, dstFormat, dstSize);
        (void)preview->CancelBuffer(buffer);
        return;
    }
    BufferFlushConfig flushConfig = {};
    flushConfig.damage = {0, 0, buffer->GetWidth(), buffer->GetHeight()};
    auto flushRet = preview->FlushBuffer(buffer, -1, flushConfig);
    if (previewYuvDiag_ < 5) {
        LOG_INFO("previewYuv frame: src=%" LOG_PUBLIC "ux%" LOG_PUBLIC "u strict=%" LOG_PUBLIC "u "
            "dst=%" LOG_PUBLIC "dx%" LOG_PUBLIC "d dstStride=%" LOG_PUBLIC "d flush=%" LOG_PUBLIC "d",
            width, height, stride, buffer->GetWidth(), buffer->GetHeight(), buffer->GetStride(), flushRet);
    }
    if (previewYuvDiag_ < UINT64_MAX) {
        ++previewYuvDiag_;
    }
}

void AlgoCa::SetPreviewProducer(const sptr<IBufferProducer> &producer)
{
    std::lock_guard<std::mutex> lock(previewMutex_);
    if (producer == nullptr) {
        previewSurface_ = nullptr;
        return;
    }
    sptr<IBufferProducer> tmp = producer;
    previewSurface_ = Surface::CreateSurfaceAsProducer(tmp);
    if (previewSurface_ != nullptr) {
        auto qsRet = previewSurface_->SetQueueSize(24);
        LOG_INFO("preview SetQueueSize(24) ret=%" LOG_PUBLIC "d queue=%" LOG_PUBLIC "u", qsRet,
            previewSurface_->GetQueueSize());
        LOG_INFO("preview producer ready, uid=%" LOG_PUBLIC PRIu64 ", producerId=%" LOG_PUBLIC PRIu64
            ", default %" LOG_PUBLIC "dx%" LOG_PUBLIC "d usage=%" LOG_PUBLIC PRIu64 " queue=%" LOG_PUBLIC "u",
            previewSurface_->GetUniqueId(), tmp->GetUniqueId(), previewSurface_->GetDefaultWidth(),
            previewSurface_->GetDefaultHeight(), previewSurface_->GetDefaultUsage(),
            previewSurface_->GetQueueSize());
    } else {
        LOG_INFO("preview producer create failed");
    }
}

void AlgoCa::DrainPendingBuffers()
{
    std::lock_guard<std::mutex> lock(bufferMutex_);
    pendingBuffers_.clear();
}

void AlgoCa::OnImageBufferAvailable()
{
    // unused: frames are consumed by ConsumerLoop
}

ResultCode AlgoCa::AcquireImage(int32_t &format, uint32_t &width, uint32_t &height, std::vector<uint8_t> &imageData)
{
    LOG_DEBUG("Enter AcquireImage");
    std::vector<uint8_t> rgba;
    {
        auto waitStart = std::chrono::steady_clock::now();
        while (true) {
            {
                std::lock_guard<std::mutex> lock(bufferMutex_);
                if (!pendingBuffers_.empty()) {
                    auto pending = std::move(pendingBuffers_.back());
                    pendingBuffers_.pop_back();
                    rgba = std::move(pending.data);
                    width = pending.width;
                    height = pending.height;
                    break;
                }
            }
            auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - waitStart).count();
            if (elapsedMs >= ACQUIRE_IMAGE_TIMEOUT_MS) {
                LOG_ERROR("AcquireImage timeout");
                return RESULT_TIMEOUT;
            }
            usleep(2000);
        }
    }
    if (rgba.empty()) {
        LOG_ERROR("AcquireImage got empty frame");
        return RESULT_GENERAL_ERROR;
    }
    format = GRAPHIC_PIXEL_FMT_RGBA_8888;
    imageData = std::move(rgba);
    LOG_DEBUG("AcquireImage end");
    return RESULT_SUCCESS;
}

static uint8_t ClampToByte(int32_t value)
{
    if (value < 0) {
        return 0;
    }
    if (value > 255) {
        return 255;
    }
    return static_cast<uint8_t>(value);
}

/*
 * Convert a YUV420SP (NV21/NV12) frame from the vendor camera into RGBA_8888, which is what the
 * face algo adapter expects. The P7885 camera only supports YUV streams, so the conversion has to
 * happen here before the frame is handed to the TA.
 */
static bool Yuv420spToRgba(const uint8_t *src, size_t srcSize, uint32_t width, uint32_t height,
    uint32_t stride, int32_t format, std::vector<uint8_t> &dst)
{
    if (src == nullptr || width == 0 || height == 0 || (width & 1) != 0 || (height & 1) != 0) {
        return false;
    }
    if (stride < width) {
        stride = width;
    }
    size_t ySize = static_cast<size_t>(stride) * height;
    if (srcSize < ySize + ySize / 2) {
        return false;
    }
    dst.resize(static_cast<size_t>(width) * height * 4);
    bool isNv21 = (format == GRAPHIC_PIXEL_FMT_YCRCB_420_SP);
    const uint8_t *yPlane = src;
    const uint8_t *uvPlane = src + ySize;
    for (uint32_t j = 0; j < height; ++j) {
        for (uint32_t i = 0; i < width; ++i) {
            int32_t yValue = yPlane[j * stride + i];
            size_t uvIndex = static_cast<size_t>(j / 2) * stride + (i & ~1U);
            uint8_t v = isNv21 ? uvPlane[uvIndex] : uvPlane[uvIndex + 1];
            uint8_t u = isNv21 ? uvPlane[uvIndex + 1] : uvPlane[uvIndex];
            int32_t c = yValue - 16;
            int32_t d = u - 128;
            int32_t e = v - 128;
            size_t outIndex = (static_cast<size_t>(j) * width + i) * 4;
            dst[outIndex] = ClampToByte((298 * c + 409 * e + 128) >> 8);
            dst[outIndex + 1] = ClampToByte((298 * c - 100 * d - 208 * e + 128) >> 8);
            dst[outIndex + 2] = ClampToByte((298 * c + 516 * d + 128) >> 8);
            dst[outIndex + 3] = 0xFF;
        }
    }
    return true;
}

void AlgoCa::AcquireImageAction(std::shared_ptr<StateMachine::Context> context)
{
    int32_t format = 0;
    context->data.clear();
    if (auto ret = AcquireImage(format, image_.imageFormat.width,  image_.imageFormat.height,
        image_.data); ret != RESULT_SUCCESS) {
        LOG_ERROR("AcquireImage failed, ret = %" LOG_PUBLIC "d", ret);
        context->result = ret;
        context->event = E_ON_RESULT;
        return;
    }
    if (imageEncodeType_ == IMAGE_ENCODE_TYPE_JPEG) {
        // Vendor still stream delivers JPEG frames; the algo adapter decodes them itself.
        image_.imageFormat.format = IFaceAlgoAdapter::Format::JPEG;
        context->event = E_COMPUTE_FEATURE;
        return;
    }
    if (format == GRAPHIC_PIXEL_FMT_YCRCB_420_SP || format == GRAPHIC_PIXEL_FMT_YCBCR_420_SP) {
        std::vector<uint8_t> rgba;
        if (!Yuv420spToRgba(image_.data.data(), image_.data.size(), image_.imageFormat.width,
            image_.imageFormat.height, image_.imageFormat.width, format, rgba)) {
            LOG_ERROR("convert yuv to rgba failed, format = %" LOG_PUBLIC "d %" LOG_PUBLIC "ux%" LOG_PUBLIC "u",
                format, image_.imageFormat.width, image_.imageFormat.height);
            context->result = RESULT_GENERAL_ERROR;
            context->event = E_ON_RESULT;
            return;
        }
        image_.data.swap(rgba);
        format = GRAPHIC_PIXEL_FMT_RGBA_8888;
    }
    if (format != GRAPHIC_PIXEL_FMT_RGBA_8888) {
        LOG_ERROR("unsupported format, format = %" LOG_PUBLIC "d", format);
        context->result = RESULT_TYPE_NOT_SUPPORT;
        context->event = E_ON_RESULT;
        return;
    }
    image_.imageFormat.format = imageEncodeType_ == IMAGE_ENCODE_TYPE_JPEG ? IFaceAlgoAdapter::Format::JPEG :
        IFaceAlgoAdapter::Format::RGBA_8888;
    context->event = E_COMPUTE_FEATURE;
}

ResultCode AlgoCa::CheckRotation(const IFaceAlgoAdapter::Image &image, FaceTipCode &faceTipCode, bool &isDone)
{
    isDone = false;
    IFaceAlgoAdapter::RotationDirection direction = IFaceAlgoAdapter::RotationDirection::NONE;
    if (auto tipCode = faceAlgoAdapter_->GetRotationDirection(image, direction);
        tipCode != IFaceAlgoAdapter::TipCode::OK) {
        LOG_ERROR("GetRotationDirection failed, tipCode = %" LOG_PUBLIC "d", static_cast<int32_t>(tipCode));
        if (auto tipOption = ConvertTipCode(tipCode); !tipOption.has_value()) {
            LOG_ERROR("unsupported tipCode, tipCode = %" LOG_PUBLIC "d", static_cast<int32_t>(tipCode));
            return RESULT_TYPE_NOT_SUPPORT;
        } else {
            faceTipCode = tipOption.value();
            return RESULT_SUCCESS;
        }
    }
    if (direction == expectRotationDirection_) {
        if (expectRotationDirection_ == IFaceAlgoAdapter::RotationDirection::LEFT) {
            expectRotationDirection_ = IFaceAlgoAdapter::RotationDirection::RIGHT;
            faceTipCode = FACE_AUTH_TIP_ROTATE_RIGHT;
            SetEnrollProgress(ENROLL_PROGRESS_COMPUTE_FEATURE);
        } else if (expectRotationDirection_ == IFaceAlgoAdapter::RotationDirection::RIGHT) {
            expectRotationDirection_ = IFaceAlgoAdapter::RotationDirection::NONE;
            SetEnrollProgress(ENROLL_PROGRESS_SEND_FEATURE);
            isDone = true;
        }
    } else {
        faceTipCode = expectRotationDirection_ == IFaceAlgoAdapter::RotationDirection::LEFT ?
            FACE_AUTH_TIP_ROTATE_LEFT : FACE_AUTH_TIP_ROTATE_RIGHT;
    }
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::ComputeEnrollFeature(FaceTipCode &faceTipCode, bool &isDone)
{
    isDone = false;
    if (!getRotationDirectionFlag_) {
        if (auto tipCode = faceAlgoAdapter_->ComputeFeature(image_, feature_);
            tipCode != IFaceAlgoAdapter::TipCode::OK) {
            if (auto tipOption = ConvertTipCode(tipCode); !tipOption.has_value()) {
                LOG_ERROR("unsupported tipCode, tipCode = %" LOG_PUBLIC "d", static_cast<int32_t>(tipCode));
                return RESULT_TYPE_NOT_SUPPORT;
            } else {
                faceTipCode = tipOption.value();
                return RESULT_SUCCESS;
            }
        }
        getRotationDirectionFlag_ = true;
        LOG_DEBUG("Enter getRotationDirectionFlag judge");
        expectRotationDirection_ = IFaceAlgoAdapter::RotationDirection::LEFT;
        faceTipCode = FACE_AUTH_TIP_ROTATE_LEFT;
        SetEnrollProgress(ENROLL_PROGRESS_ACQUIRE_IMAGE);
    } else {
        return CheckRotation(image_, faceTipCode, isDone);
    }
    return RESULT_SUCCESS;
}

void AlgoCa::ComputeFeatureAction(std::shared_ptr<StateMachine::Context> context)
{
    std::optional<FaceTipCode> faceTipCodeOption;
    bool isDone = false;
    if (scheduleInfo_.state.load(std::memory_order_relaxed) == ENROLLING) {
        FaceTipCode faceTipcCode = FACE_AUTH_TIP_ENROLL_ANGLE_OK;
        if (auto ret = ComputeEnrollFeature(faceTipcCode, isDone); ret == RESULT_SUCCESS) {
            faceTipCodeOption = faceTipcCode;
        }
    } else {
        auto tipCode = faceAlgoAdapter_->ComputeFeature(image_, feature_);
        faceTipCodeOption = ConvertTipCode(tipCode);
        if (tipCode == IFaceAlgoAdapter::TipCode::OK) {
            isDone = true;
        }
    }

    if (faceTipCodeOption.has_value()) {
        if (auto ret = frameworkCaCallback_.onTip(scheduleInfo_.scheduleId, faceTipCodeOption.value(), {});
            ret != RESULT_SUCCESS) {
            LOG_ERROR("onTip failed, ret = %" LOG_PUBLIC "d", ret);
        }
    } else if (!isDone) {
        LOG_ERROR("unsupported tipCode");
        context->result = RESULT_TYPE_NOT_SUPPORT;
        context->event = E_ON_RESULT;
        return;
    }

    if (!isDone) {
        context->event = E_ACQUIRE_IMAGE;
    } else {
        imageBufferSem_->Clear();
        context->event = E_SEND_FEATURE;
        context->data = std::move(feature_);
    }
}

void AlgoCa::SendFeatureAction(std::shared_ptr<StateMachine::Context> context)
{
    std::vector<uint8_t> in;
    auto tmpPtr = reinterpret_cast<uint8_t*>(&scheduleInfo_.scheduleId);
    in.insert(in.cend(), tmpPtr, tmpPtr + sizeof(scheduleInfo_.scheduleId));
    int32_t scheduleState = scheduleInfo_.state.load(std::memory_order_relaxed);
    tmpPtr = reinterpret_cast<uint8_t*>(&scheduleState);
    in.insert(in.cend(), tmpPtr, tmpPtr + sizeof(scheduleState));
    in.insert(in.cend(), context->data.begin(), context->data.end());
    context->data.clear();

    std::vector<uint8_t> out;
    auto ret = frameworkCaCallback_.sendCommand(ALGO_TA_CMD_SET_FEATURE, in, out);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("sendCommand failed, ret = %" LOG_PUBLIC "d", ret);
    } else {
        if (scheduleInfo_.state.load(std::memory_order_relaxed) == ENROLLING) {
            SetEnrollProgress(ENROLL_PROGRESS_NEAR_COMPLETE);
        }
    }

    context->event = E_ON_RESULT;
    context->result = ret;
}

void AlgoCa::OnResultAction(std::shared_ptr<StateMachine::Context> context)
{
    scheduleInfo_.state.store(END, std::memory_order_release);
    context->finished = true;
    auto ret = frameworkCaCallback_.onResult(scheduleInfo_.scheduleId, context->result, context->data);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("onResult failed, ret = %" LOG_PUBLIC "d", ret);
    }
}

std::shared_ptr<StateMachine> AlgoCa::CreateSchedulerStateMachine()
{
    auto stateMachine = std::make_shared<StateMachine>(S_ACQUIRE_IMAGE);
    auto ok = stateMachine->MakeTransition(S_ACQUIRE_IMAGE, E_COMPUTE_FEATURE, S_COMPUTE_FEATURE)
    ->MakeTransition(S_COMPUTE_FEATURE, E_SEND_FEATURE, S_SEND_FEATURE)
    ->MakeTransition({S_ACQUIRE_IMAGE, S_COMPUTE_FEATURE, S_SEND_FEATURE}, E_ON_RESULT, S_ON_RESULT)
    ->MakeTransition(E_COMPUTE_FEATURE, E_ACQUIRE_IMAGE, S_ACQUIRE_IMAGE)
    ->MakeOnState(S_ACQUIRE_IMAGE, [this](std::shared_ptr<StateMachine::Context> context) {
        AcquireImageAction(context);
    })->MakeOnState(S_COMPUTE_FEATURE, [this](std::shared_ptr<StateMachine::Context> context) {
        ComputeFeatureAction(context);
    })->MakeOnState(S_SEND_FEATURE, [this](std::shared_ptr<StateMachine::Context> context) {
        SendFeatureAction(context);
    })->MakeOnState(S_ON_RESULT, [this](std::shared_ptr<StateMachine::Context> context) {
        OnResultAction(context);
    })->MakeCancelTransition({S_ACQUIRE_IMAGE, E_COMPUTE_FEATURE}, S_ON_RESULT)
    ->Commit();
    if (!ok) {
        LOG_ERROR("StateMachine commit failed");
        return nullptr;
    }
    return stateMachine;
}

ResultCode AlgoCa::StartSchedule(uint64_t scheduleId)
{
    LOG_DEBUG("enter StartSchedule, scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
    auto stateMachine = CreateSchedulerStateMachine();
    if (stateMachine == nullptr) {
        LOG_ERROR("create state machine failed, scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
        scheduleInfo_.state.store(IDLE, std::memory_order_release);
        return RESULT_GENERAL_ERROR;
    }
    scheduleInfo_.scheduleId = scheduleId;
    scheduleInfo_.stateMachine = stateMachine;

    auto ret = SendGetParamCmd();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("send get param cmd to algo ta failed, ret = %" LOG_PUBLIC "d, scheduleId = %" LOG_PUBLIC PRIu64, ret,
            scheduleId);
        scheduleInfo_.stateMachine.reset();
        scheduleInfo_.scheduleId = 0;
        scheduleInfo_.state.store(IDLE, std::memory_order_release);
        return ret;
    }
    // Do not clear the image semaphore here: the camera capture is started before this
    // callback runs, and the first frames may already be queued. Clearing would drop their
    // wakeups and AcquireImage would time out with the buffer queue full.
    StartConsumerLoop();
    scheduleInfo_.stateMachine->Schedule();
    LOG_DEBUG("leave StartSchedule");
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::StopSchedule(uint64_t scheduleId)
{
    LOG_DEBUG("enter StopSchedule, scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
    if (scheduleInfo_.scheduleId != scheduleId) {
        LOG_ERROR("scheduleId is not match, scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
        return RESULT_BUSY;
    }

    if (scheduleInfo_.state.load(std::memory_order_acquire) != END) {
        LOG_ERROR("schedule is not end state, cannot stop");
        return RESULT_BUSY;
    }

    StopConsumerLoop();
    scheduleInfo_.stateMachine.reset();
    DrainPendingBuffers();
    imageBufferSem_->Clear();
    scheduleInfo_.state.store(IDLE, std::memory_order_release);
    LOG_DEBUG("leave StopSchedule");
    return RESULT_SUCCESS;
}

std::optional<FaceTipCode> AlgoCa::ConvertTipCode(IFaceAlgoAdapter::TipCode code)
{
    static const std::unordered_map<IFaceAlgoAdapter::TipCode, FaceTipCode> faceTipCodeMap = {
        {IFaceAlgoAdapter::TipCode::TOO_BRIGHT, FACE_AUTH_TIP_TOO_BRIGHT},
        {IFaceAlgoAdapter::TipCode::TOO_DARK, FACE_AUTH_TIP_TOO_DARK},
        {IFaceAlgoAdapter::TipCode::NOT_DETECTED, FACE_AUTH_TIP_NOT_DETECTED},
        {IFaceAlgoAdapter::TipCode::MULTIPLE_FACE_DETECTED, FACE_AUTH_TIP_MULTIPLE_FACE_DETECTED},
        {IFaceAlgoAdapter::TipCode::HALF_SHADOWED, FACE_AUTH_TIP_HALF_SHADOWED},
        {IFaceAlgoAdapter::TipCode::OUT_OF_BOUNDS, FACE_AUTH_TIP_OUT_OF_BOUNDS},
        {IFaceAlgoAdapter::TipCode::POOR_GAZE, FACE_AUTH_TIP_POOR_GAZE},
        {IFaceAlgoAdapter::TipCode::LIVENESS_DETECTION_FAIL, FACE_AUTH_TIP_LIVENESS_DETECTION_FAIL}
    };

    if (auto iter = faceTipCodeMap.find(code); iter != faceTipCodeMap.cend()) {
        return iter->second;
    }
    return std::nullopt;
}

void AlgoCa::SetEnrollProgress(uint32_t percentage, bool isOnTip)
{
    enrollmentProgress_ = ENROLL_PROGRESS_JSON_PREFIX +
        std::to_string(percentage > ENROLL_PROGRESS_PERCENTAGE_MAX ? ENROLL_PROGRESS_PERCENTAGE_MAX : percentage) +
        ENROLL_PROGRESS_JSON_SUFFIX;
    if (!isOnTip) {
        return;
    }
    const uint8_t *data = reinterpret_cast<const uint8_t *>(enrollmentProgress_.data());
    std::vector<uint8_t> vec(data, data + enrollmentProgress_.size());
    if (auto err = frameworkCaCallback_.onTip(scheduleInfo_.scheduleId, FACE_AUTH_TIP_ENROLL_PROGRESS, vec);
        err != RESULT_SUCCESS) {
        LOG_ERROR("onTip failed, err = %" LOG_PUBLIC "d", err);
    }
    LOG_DEBUG("set enrollment progress, percentage = %" LOG_PUBLIC "s", enrollmentProgress_.c_str());
}

ResultCode AlgoCa::OnFinishCommand(const std::vector<uint8_t> &in, std::vector<uint8_t> &out)
{
    (void)in;
    (void)out;
    auto ret = frameworkCaCallback_.onFinish(scheduleInfo_.scheduleId, {});
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("onFinished failed, ret = %" LOG_PUBLIC "d", ret);
    }
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::OnSetImageEncodeTypeCommand(const std::vector<uint8_t> &in, std::vector<uint8_t> &out)
{
    if (in.size() != sizeof(int32_t)) {
        LOG_ERROR("imageEncodeType size is not match, size = %" LOG_PUBLIC "u", static_cast<uint32_t>(in.size()));
        return RESULT_BAD_PARAM;
    }
    int32_t imageEncodeType = 0;
    if (memcpy_s(&imageEncodeType, sizeof(imageEncodeType), in.data(), sizeof(imageEncodeType)) != EOK) {
        LOG_ERROR("memcpy_s failed");
        return RESULT_BAD_COPY;
    }
    if (imageEncodeType != IMAGE_ENCODE_TYPE_NULL && imageEncodeType != IMAGE_ENCODE_TYPE_JPEG) {
        LOG_ERROR("imageEncodeType is not match, imageEncodeType = %" LOG_PUBLIC "d", imageEncodeType);
        return RESULT_BAD_PARAM;
    }
    imageEncodeType_ = static_cast<ImageEncodeType>(imageEncodeType);
    return RESULT_SUCCESS;
}

} // namespace OHOS::HDI::FaceAuth

uint32_t GetVersion()
{
    return ALGO_CA_API_VERSION_V1;
}

AlgoCaApi *GetAlgoCaApi()
{
    static OHOS::HDI::FaceAuth::AlgoCa instance;
    return &instance;
}

