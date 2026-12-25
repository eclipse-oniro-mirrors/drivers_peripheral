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

#include "framework_ca.h"
#include <functional>
#include <cinttypes>
#include "securec.h"
#include <dlfcn.h>
#include "face_log.h"
#include "common_define.h"

namespace OHOS::HDI::FaceAuth {

namespace {
    constexpr const char *FRAMEWORK_CA_LIB_NAME = "libface_auth_executor_algo_ca.z.so";
    constexpr uint32_t FRAMEWORK_CA_VERSION = 1;
    constexpr uint16_t SENSOR_ID = 1;
    constexpr uint32_t EXECUTOR_TYPE = 0;
    constexpr uint64_t RESULT_SEM_WAIT_TIMEOUT_MS = 10000; // 10s
    constexpr uint64_t FINISH_SEM_WAIT_TIMEOUT_MS = 5000; // 5s

    constexpr uint32_t ENROLL_PROGRESS_START = 0;
    constexpr uint32_t ENROLL_PROGRESS_BEGIN = 10;
    constexpr uint32_t ENROLL_PROGRESS_COMPLETE = 100;
    constexpr uint32_t ENROLL_PROGRESS_PERCENTAGE_MAX = 100;
}

std::shared_ptr<IFrameworkCa> IFrameworkCa::GetInstance()
{
    static std::shared_ptr<IFrameworkCa> instance = std::make_shared<FrameworkCa>();
    return instance;
}

FrameworkCa::FrameworkCa()
{
    // All members of scheduleInfo_ are now properly initialized via member initializers
    scheduleInfo_.scheduleId = 0;
    scheduleInfo_.state = IDLE;
}

FrameworkCa::~FrameworkCa()
{
    if (initialized_.load(std::memory_order_acquire)) {
        ResultCode ret = faceCamera_->Destroy();
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to destroy face camera");
        }
        ret = frameworkTa_->Destroy();
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to destroy framework ta");
        }
        /* Because the lifecycle of algoCa_ is not managed by FrameworkCa, it may be destructed earlier than
        FrameworkCa. For example, when the program exits, so so the destroy functions of algoCa_ are not called here.
        The destruction function related to algoCa_ is handled by algoCa_ itself. */
        algoCa_ = nullptr;
        ret = UnloadAlgoCa();
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to unload algo ca, error: %" LOG_PUBLIC "d", ret);
        }
    }
}

ResultCode FrameworkCa::Init()
{
    if (IfTrueLogError(initialized_.load(std::memory_order_acquire), "already initialized")) {
        return RESULT_ALREADY_INIT;
    }

    ResultCode ret = InitAlgoCa();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to init algo ca");
        return ret;
    }
    ret = frameworkTa_->Init();
    if (ret != RESULT_SUCCESS) {
        if (ret == RESULT_ALREADY_INIT) {
            LOG_WARN("FrameworkTa already initialized");
            frameworkTaAlreadyInitialized_ = true;
        } else {
            LOG_ERROR("Failed to init framework ta");
            if (auto err = DestroyAlgoCa(); err != RESULT_SUCCESS) {
                LOG_ERROR("Failed to destroy algo ca");
            }
            return ret;
        }
    }

    std::shared_ptr<IFaceCameraCallback> callback = std::make_shared<FaceCameraCallback>(weak_from_this());
    ret = faceCamera_->Init(callback);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to init camera");
        if (!frameworkTaAlreadyInitialized_) {
            if (auto err = frameworkTa_->Destroy(); err != RESULT_SUCCESS) {
                LOG_ERROR("Failed to destroy framework ta, error code: %" LOG_PUBLIC "d", err);
            }
        }
        if (auto err = DestroyAlgoCa(); err != RESULT_SUCCESS) {
            LOG_ERROR("Failed to destroy algo ca, error code: %" LOG_PUBLIC "d", err);
        }
        return ret;
    }

    initialized_.store(true, std::memory_order_release);
    return ret;
}

ResultCode FrameworkCa::Destroy()
{
    if (IfTrueLogError(!initialized_.load(std::memory_order_acquire), "not initialized")) {
        return RESULT_NEED_INIT;
    }

    ResultCode ret = faceCamera_->Destroy();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to destroy face camera");
        return ret;
    }
    if (!frameworkTaAlreadyInitialized_) {
        ret = frameworkTa_->Destroy();
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to destroy framework ta");
            return ret;
        }
    }

    ret = DestroyAlgoCa();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to destroy algo ca");
        return ret;
    }

    initialized_.store(false, std::memory_order_release);
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::GetExecutorInfo(ExecutorInfo &executorInfo)
{
    auto ret = EnsureInitialized();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to ensure initialized")) {
        return ret;
    }

    IFrameworkTaProxy::ExecutorInfo taExecutorInfo;
    ret = frameworkTa_->GetExecutorInfo(taExecutorInfo);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to get framework ta executor info");
        return ret;
    }
    if (static_cast<int32_t>(taExecutorInfo.esl) < static_cast<int32_t>(ExecutorSecureLevel::ESL0) ||
            static_cast<int32_t>(taExecutorInfo.esl) > static_cast<int32_t>(ExecutorSecureLevel::ESL3)) {
        LOG_ERROR("Invalid executor secure level");
        return RESULT_TRUST_LEVEL_NOT_SUPPORT;
    }

    executorInfo.sensorId = SENSOR_ID;
    executorInfo.executorMatcher = EXECUTOR_TYPE;
    executorInfo.maxTemplateAcl = taExecutorInfo.maxTemplateAcl;
    executorInfo.executorRole = ExecutorRole::ALL_IN_ONE;
    executorInfo.authType = AuthType::FACE;
    executorInfo.esl = static_cast<ExecutorSecureLevel>(taExecutorInfo.esl);
    executorInfo.publicKey = std::move(taExecutorInfo.publicKey);
    executorInfo.extraInfo = {};

    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::OnRegisterFinish(const std::vector<uint64_t> &templateIdList,
    const std::vector<uint8_t> &frameworkPublicKey, const std::vector<uint8_t> &extraInfo)
{
    LOG_INFO("OnRegisterFinish start");
    auto ret = EnsureInitialized();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to ensure initialized")) {
        return ret;
    }
    return frameworkTa_->OnRegisterFinish(templateIdList, frameworkPublicKey, extraInfo);
}

ResultCode FrameworkCa::Enroll(uint64_t scheduleId, const std::vector<uint8_t> &extraInfo,
    const sptr<IExecutorCallback> &callbackObj)
{
    LOG_INFO("Enroll start");
    auto ret = EnsureInitialized();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to ensure initialized")) {
        return ret;
    }
    if (IfTrueLogError(callbackObj == nullptr, "callbackObj is nullptr")) {
        return RESULT_BAD_PARAM;
    }

    auto scheduleCallback = CreateScheduleCallback(ENROLLING);
    if (IfTrueLogError(scheduleCallback == nullptr, "Failed to create schedule callback")) {
        return RESULT_GENERAL_ERROR;
    }

    taskQueue_.AddTask(scheduleId, [this, scheduleId, callbackObj, extraInfo, scheduleCallback] {
        scheduleInfo_.state.store(ENROLLING, std::memory_order_release);
        scheduleInfo_.scheduleId = scheduleId;
        scheduleInfo_.executorCallback = callbackObj;
        scheduleInfo_.scheduleCallback = scheduleCallback;
        scheduleInfo_.extraInfo = extraInfo;
        scheduleInfo_.timeoutMs = algoCaInitParam_.enrollTimeoutMs;
        scheduleInfo_.algoCaBeginResult.resultSem.Clear();
        scheduleInfo_.finishSem.Clear();
        PromptEnrollProgress(ENROLL_PROGRESS_START);
        Schedule();
    });
    LOG_INFO("Enroll queued");
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::Authenticate(uint64_t scheduleId, const std::vector<uint64_t> &templateIdList,
    const std::vector<uint8_t> &extraInfo, const sptr<IExecutorCallback> &callbackObj)
{
    LOG_INFO("Authenticate start");
    auto ret = EnsureInitialized();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to ensure initialized")) {
        return ret;
    }
    if (IfTrueLogError(callbackObj == nullptr, "callbackObj is nullptr")) {
        return RESULT_BAD_PARAM;
    }

    auto scheduleCallback = CreateScheduleCallback(AUTHENTICATING);
    if (IfTrueLogError(scheduleCallback == nullptr, "Failed to create schedule callback")) {
        return RESULT_GENERAL_ERROR;
    }

    taskQueue_.AddTask(scheduleId, [this, scheduleId, templateIdList, callbackObj, extraInfo, scheduleCallback] {
        scheduleInfo_.state.store(AUTHENTICATING, std::memory_order_release);
        scheduleInfo_.scheduleId = scheduleId;
        scheduleInfo_.executorCallback = callbackObj;
        scheduleInfo_.scheduleCallback = scheduleCallback;
        scheduleInfo_.extraInfo = extraInfo;
        scheduleInfo_.templateIdList = templateIdList;
        scheduleInfo_.timeoutMs = algoCaInitParam_.authTimeoutMs;
        scheduleInfo_.algoCaBeginResult.resultSem.Clear();
        scheduleInfo_.finishSem.Clear();
        Schedule();
    });
    LOG_INFO("Authenticate queued");
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::Identify(uint64_t scheduleId, const std::vector<uint8_t> &extraInfo,
    const sptr<IExecutorCallback> &callbackObj)
{
    LOG_INFO("Identify start");
    auto ret = EnsureInitialized();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to ensure initialized")) {
        return ret;
    }
    if (IfTrueLogError(callbackObj == nullptr, "callbackObj is nullptr")) {
        return RESULT_BAD_PARAM;
    }

    auto scheduleCallback = CreateScheduleCallback(IDENTIFYING);
    if (IfTrueLogError(scheduleCallback == nullptr, "Failed to create schedule callback")) {
        return RESULT_GENERAL_ERROR;
    }

    taskQueue_.AddTask(scheduleId, [this, scheduleId, callbackObj, extraInfo, scheduleCallback] {
        scheduleInfo_.state.store(IDENTIFYING, std::memory_order_release);
        scheduleInfo_.scheduleId = scheduleId;
        scheduleInfo_.executorCallback = callbackObj;
        scheduleInfo_.scheduleCallback = scheduleCallback;
        scheduleInfo_.extraInfo = extraInfo;
        scheduleInfo_.timeoutMs = algoCaInitParam_.identifyTimeoutMs;
        scheduleInfo_.algoCaBeginResult.resultSem.Clear();
        scheduleInfo_.finishSem.Clear();
        Schedule();
    });
    LOG_INFO("Identify queued");
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::Delete(const std::vector<uint64_t> &templateIdList)
{
    if (templateIdList.empty()) {
        LOG_INFO("Delete skipped because template list is empty");
        return RESULT_SUCCESS;
    }
    auto ret = EnsureInitialized();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to ensure initialized")) {
        return ret;
    }
    return frameworkTa_->Delete(templateIdList);
}

ResultCode FrameworkCa::Cancel(uint64_t scheduleId)
{
    auto ret = EnsureInitialized();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to ensure initialized")) {
        return ret;
    }

    if (scheduleInfo_.state.load(std::memory_order_acquire) == IDLE) {
        LOG_INFO("Device is idle, no need to cancel");
        if (faceCamera_->IsOpened()) { // stop camera capture if it is running
            auto ret = StopCameraCapture();
            if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to stop camera capture, error: %"
                LOG_PUBLIC "d", ret)) {
                return ret;
            }
        }
        return RESULT_SUCCESS;
    }
    if (scheduleInfo_.scheduleId == scheduleId) {
        std::vector<uint8_t> out;
        if (auto ret = algoCa_->Cancel(scheduleId, RESULT_CANCELED, {}, out); ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to cancel schedule, error: %" LOG_PUBLIC "d", ret);
        }
        scheduleInfo_.cancel_.store(true, std::memory_order_release);
    }
    taskQueue_.RemoveTask(scheduleId);
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::SendCommand(uint32_t commandId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out)
{
    auto ret = EnsureInitialized();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to ensure initialized")) {
        return ret;
    }

    if ((commandId & FRAMEWORK_TA_CMD_MASK) || (commandId & ALGO_TA_CMD_MASK)) {
        return frameworkTa_->SendCommand(commandId, in, out);
    } else if (commandId & ALGO_CA_CMD_MASK) {
        return algoCa_->SendCommand(commandId, in, out);
    } else if (commandId & FRAMEWORK_CA_CMD_MASK) {
        if (commandId == FRAMEWORK_CA_CMD_INIT_ALGORITHM) {
            return algoCa_->InitAlgo(in, out);
        }
    }
    return RESULT_OPERATION_NOT_SUPPORT;
}

ResultCode FrameworkCa::SetBufferProducer(const sptr<BufferProducerSequenceable> &bufferProducer)
{
    LOG_INFO("SetBufferProducer start");
    auto ret = EnsureInitialized();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to ensure initialized")) {
        return ret;
    }

    std::lock_guard lock(cameraMutex_);
    if (bufferProducer == nullptr || bufferProducer->producer_ == nullptr) {
        LOG_INFO("bufferProducer is nullptr");
        appPreviewProducer_ = nullptr;
        algoCa_->SetPreviewProducer(nullptr);
        if (faceCamera_->IsOpened()) {
            ret = StopCameraCapture();
            if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to stop camera capture, error: %"
                LOG_PUBLIC "d", ret)) {
                return ret;
            }
        }
        return RESULT_SUCCESS;
    }

    /*
     * Two-stream test: keep the app producer and try preview + algo streams in one CommitStreams.
     * If the vendor HAL cannot feed two streams, StartCameraCapture falls back to the old
     * single-stream fan-out (algoCa_->SetPreviewProducer).
     */
    appPreviewProducer_ = nullptr;
    // The app preview producer reports 0x0/format 0, so the camera cannot write it directly.
    // Use the CA-mediated fan-out (explicit RequestBuffer/FlushBuffer) instead.
    algoCa_->SetPreviewProducer(bufferProducer->producer_);
    LOG_INFO("preview: single-stream fan-out restored");
    if (!faceCamera_->IsOpened() || !faceCamera_->IsReady()) {
        if (faceCamera_->IsOpened()) {
            auto closeRet = faceCamera_->CloseCamera();
            if (closeRet != RESULT_SUCCESS) {
                LOG_ERROR("Failed to close stale camera, error: %" LOG_PUBLIC "d", closeRet);
            }
        }
        ret = faceCamera_->OpenCamera();
        if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to open camera, error: %" LOG_PUBLIC "d", ret)) {
            return ret;
        }
    }

    LOG_INFO("SetBufferProducer done");
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::SetCachedTemplates(const std::vector<uint64_t> &templateIdList)
{
    auto ret = EnsureInitialized();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to ensure initialized")) {
        return ret;
    }
    ret = algoCa_->SetCachedTemplates(templateIdList);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to set cached templates")) {
        return ret;
    }
    return frameworkTa_->SetCachedTemplates(templateIdList);
}

ResultCode FrameworkCa::RegisterSaCommandCallback(const sptr<ISaCommandCallback> &callbackObj)
{
    auto ret = EnsureInitialized();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to ensure initialized")) {
        return ret;
    }
    saCommandCallback_ = callbackObj;
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::GetProperty(const std::vector<uint64_t> &templateIdList,
    const std::vector<int32_t> &propertyTypes, Property &property)
{
    auto ret = EnsureInitialized();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to ensure initialized")) {
        return ret;
    }
    for (auto type : propertyTypes) {
        switch (static_cast<GetPropertyType>(type)) {
            case GetPropertyType::AUTH_SUB_TYPE:
                property.authSubType = 0; //Face authentication does not support this attribute now
                break;
            case GetPropertyType::ENROLL_PROGRESS:
                ret = algoCa_->GetEnrollmentProgress(property.enrollmentProgress);
                break;
            case GetPropertyType::SENSOR_INFO:
                ret = algoCa_->GetSensorInfo(property.sensorInfo);
                break;
            case GetPropertyType::LOCKOUT_DURATION:
                property.lockoutDuration = 0; //Face authentication does not support this attribute now
                break;
            case GetPropertyType::REMAIN_ATTEMPTS: {
                std::vector<uint8_t> out;
                ret = frameworkTa_->SendCommand(FRAMEWORK_TA_CMD_GET_REMAIN_ATTEMPTS, {}, out);
                if (ret != RESULT_SUCCESS) {
                    LOG_ERROR("Failed to get remain attempts, error: %" LOG_PUBLIC "d", ret);
                    break;
                }
                if (out.size() != sizeof(uint32_t)) {
                    LOG_ERROR("Invalid remain attempts size, size: %" LOG_PUBLIC "d", static_cast<int32_t>(out.size()));
                    ret = RESULT_BAD_PARAM;
                    break;
                }
                uint32_t remainAttempts = 0;
                if (memcpy_s(&remainAttempts, sizeof(remainAttempts), out.data(), sizeof(remainAttempts)) != EOK) {
                    LOG_ERROR("memcpy_s failed");
                    ret = RESULT_BAD_COPY;
                    break;
                }
                property.remainAttempts = remainAttempts;
                break;
            }
        }
        if (ret != RESULT_SUCCESS) break;
    }
    return ret;
}

ResultCode FrameworkCa::SendMessage(uint64_t scheduleId, int32_t srcRole, const std::vector<uint8_t> &msg)
{
    (void)scheduleId;
    (void)srcRole;
    (void)msg;
    auto ret = EnsureInitialized();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to ensure initialized")) {
        return ret;
    }
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::LoadAlgoCa()
{
    if (algCaHandle_ = dlopen(FRAMEWORK_CA_LIB_NAME, RTLD_NOW); algCaHandle_ == nullptr) {
        LOG_ERROR("Failed to load algo ca dynamic library, error: %" LOG_PUBLIC "s", dlerror());
        return RESULT_BAD_OPEN;
    }

    ResultCode ret = RESULT_GENERAL_ERROR;
    do {
        GetVersionType getVersion = reinterpret_cast<GetVersionType>(dlsym(algCaHandle_, GET_VERSION_SYMBOL_NAME));
        if (getVersion == nullptr) {
            LOG_ERROR("Failed to get symbol %" LOG_PUBLIC "s, error: %" LOG_PUBLIC "s", GET_VERSION_SYMBOL_NAME,
                dlerror());
            break;
        }
        algoCaVersion_ = getVersion();
        LOG_INFO("Algo ca version: %" LOG_PUBLIC "d", algoCaVersion_);

        GetAlgoCaApiType getAlgoCaApi = reinterpret_cast<GetAlgoCaApiType>(dlsym(algCaHandle_,
            GET_ALGO_CA_API_SYMBOL_NAME));
        if (getAlgoCaApi == nullptr) {
            LOG_ERROR("Failed to get symbol %" LOG_PUBLIC "s, error: %" LOG_PUBLIC "s", GET_ALGO_CA_API_SYMBOL_NAME,
                dlerror());
            break;
        }
        if (algoCa_ = getAlgoCaApi(); algoCa_ == nullptr) {
            LOG_ERROR("Failed to get algo ca api");
            break;
        }
        ret = RESULT_SUCCESS;
    } while (false);
    if (ret != RESULT_SUCCESS) {
        if (dlclose(algCaHandle_) != 0) {
            LOG_ERROR("Failed to close ca dynamic library, error: %" LOG_PUBLIC "s", dlerror());
        }
        algCaHandle_ = nullptr;
    }

    return ret;
}

ResultCode FrameworkCa::UnloadAlgoCa()
{
    if (algCaHandle_ == nullptr) {
        LOG_WARN("UnloadAlgoCa: no library loaded");
        return RESULT_SUCCESS;
    }
    if (auto err = dlclose(algCaHandle_); err != 0) {
        LOG_ERROR("Failed to close ca dynamic library, error: %" LOG_PUBLIC "s", dlerror());
        return RESULT_BAD_CLOSE;
    }
    algCaHandle_ = nullptr;
    algoCa_ = nullptr;
    algoCaVersion_ = 0;
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::InitAlgoCa()
{
    auto ret = LoadAlgoCa();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to load algo ca");
        return ret;
    }

    do {
        Callback::frameworkCa_ = weak_from_this();
        frameworkCaCallback_ = {
            .version = FRAMEWORK_CA_VERSION,
            .onTip = Callback::OnTip,
            .onResult = Callback::OnResult,
            .onFinish = Callback::OnFinish,
            .updateCameraSettings = Callback::UpdateCameraSettings,
            .sendCommandToCamera = Callback::SendCommandToCamera,
            .sendCommand = Callback::SendCommand
        };
        std::vector<uint8_t> out;
        ret = algoCa_->Init(&frameworkCaCallback_, algoCaInitParam_, {}, out);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to init algo ca, error: %" LOG_PUBLIC "d", ret);
            break;
        }

        out.clear();
        ret = algoCa_->InitAlgo({}, out);
        if (ret != RESULT_SUCCESS) {
            auto err = algoCa_->Destroy({}, out);
            if (err != RESULT_SUCCESS) {
                LOG_ERROR("Failed to release algo, error: %" LOG_PUBLIC "d", err);
            }
            LOG_ERROR("Failed to init algo, error: %" LOG_PUBLIC "d", ret);
        }
    } while (false);
    if (ret != RESULT_SUCCESS) {
        if (UnloadAlgoCa() != RESULT_SUCCESS) {
            LOG_ERROR("Failed to unload algo ca");
        }
    }
    return ret;
}

ResultCode FrameworkCa::DestroyAlgoCa()
{
    std::vector<uint8_t> out;
    ResultCode ret = algoCa_->DestroyAlgo({}, out);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to release algo, error: %" LOG_PUBLIC "d", ret);
        return ret;
    }

    out.clear();
    ret = algoCa_->Destroy({}, out);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to destroy algo ca, error: %" LOG_PUBLIC "d", ret);
        return ret;
    }
    ret = UnloadAlgoCa();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to unload algo ca, error: %" LOG_PUBLIC "d", ret);
    }
    return ret;
}

ResultCode FrameworkCa::StartCameraCapture()
{
    std::lock_guard<std::recursive_mutex> lock(cameraMutex_);
    ResultCode ret = RESULT_SUCCESS;
    if (!faceCamera_->IsOpened()) {
        ret = faceCamera_->OpenCamera();
        if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to open camera, error: %" LOG_PUBLIC "d", ret)) {
            return ret;
        }
    }

    do {
        if (algoCaCameraStreamIds_.empty()) {
            ret = CreateAlgoCaCameraStreams();
            if (ret != RESULT_SUCCESS) {
                LOG_ERROR("Failed to create algo ca camera streams, error: %" LOG_PUBLIC "d", ret);
                break;
            }
        }
        ret = faceCamera_->StartCapture(algoCaCameraStreamIds_, algoCaCameraCaptureId_);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to start capture, error: %" LOG_PUBLIC "d", ret);
            break;
        }
    } while (false);
    if (ret != RESULT_SUCCESS) {
        if (auto err = faceCamera_->CloseCamera(); err != RESULT_SUCCESS) {
            LOG_ERROR("Failed to close camera, error: %" LOG_PUBLIC "d", err);
        }
    }
    return ret;
}

ResultCode FrameworkCa::StopCameraCapture()
{
    std::lock_guard lock(cameraMutex_);
    ResultCode ret = RESULT_SUCCESS;
    // Because not closing the camera may cause the camera to malfunction, even if the stop capture and release stream
    // fail, the camera should still be closed.
    if (previewCaptureId_ != IFaceCamera::INVALID_CAPTURER_ID) {
        ret = faceCamera_->StopCapture(previewCaptureId_);
        previewCaptureId_ = IFaceCamera::INVALID_CAPTURER_ID;
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to stop preview capture, error: %" LOG_PUBLIC "d", ret);
        }
    }
    if (algoCaCameraCaptureId_ != IFaceCamera::INVALID_CAPTURER_ID) {
        ret = faceCamera_->StopCapture(algoCaCameraCaptureId_);
        algoCaCameraCaptureId_ = IFaceCamera::INVALID_CAPTURER_ID;
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to stop algo ca capture, error: %" LOG_PUBLIC "d", ret);
        }
    }

    if (!previewStreamIds_.empty()) {
        ret = faceCamera_->ReleaseStreams(previewStreamIds_);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to release preview streams, error: %" LOG_PUBLIC "d", ret);
        }
        previewStreamIds_.clear();
    }
    if (!algoCaCameraStreamIds_.empty()) {
        ret = faceCamera_->ReleaseStreams(algoCaCameraStreamIds_);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to release algo ca streams, error: %" LOG_PUBLIC "d", ret);
        }
        algoCaCameraStreamIds_.clear();
    }

    ret = faceCamera_->CloseCamera();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to close camera, error: %" LOG_PUBLIC "d", ret);
    }
    return ret;
}

ResultCode FrameworkCa::CreateAlgoCaCameraStreams()
{
    std::vector<StreamInfo> streamInfos;
    auto ret = algoCa_->GetStreamInfos(streamInfos);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to get stream param, error: %" LOG_PUBLIC "d", ret);
        return ret;
    }
    if (streamInfos.empty()) {
        LOG_ERROR("No stream param found");
        return RESULT_BAD_PARAM;
    }

    int32_t imageEncodeType = IMAGE_ENCODE_TYPE_NULL;
    uint8_t *imageEncodeTypePtr = reinterpret_cast<uint8_t*>(&imageEncodeType);
    std::vector<uint8_t> in(imageEncodeTypePtr, imageEncodeTypePtr + sizeof(imageEncodeType));
    std::vector<uint8_t> out;
    ret = algoCa_->SendCommand(ALGO_CA_CMD_SET_IMAGE_ENCODE_TYPE, in, out);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to set image encode type, error: %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    std::vector<IFaceCamera::CameraStream> cameraStreams(streamInfos.size());
    for (size_t i = 0; i < streamInfos.size(); ++i) {
        cameraStreams[i].pixelFormat = streamInfos[i].format;
        cameraStreams[i].producer = streamInfos[i].producer;
        cameraStreams[i].streamIntent = IFaceCamera::CameraStreamIntent::PREVIEW;
        cameraStreams[i].encodeType = IMAGE_ENCODE_TYPE_NULL;
    }
    return faceCamera_->CreateStreams(cameraStreams, algoCaCameraStreamIds_);
}

ResultCode FrameworkCa::CreateCameraStream(const sptr<IBufferProducer> &producer)
{
    /*
     * Camera MPI reference flow: commit preview and algo streams together (one CommitStreams),
     * then issue one Capture per stream. Committing them separately leaves the second stream
     * without a pipeline and Capture fails with DEVICE_ERROR.
     */
    std::vector<StreamInfo> algoStreamInfos;
    auto ret = algoCa_->GetStreamInfos(algoStreamInfos);
    if (IfTrueLogError(ret != RESULT_SUCCESS || algoStreamInfos.empty(),
        "Failed to get algo stream infos, error: %" LOG_PUBLIC "d", ret)) {
        return (ret != RESULT_SUCCESS) ? ret : RESULT_BAD_PARAM;
    }

    int32_t imageEncodeType = IMAGE_ENCODE_TYPE_NULL;
    uint8_t *imageEncodeTypePtr = reinterpret_cast<uint8_t*>(&imageEncodeType);
    std::vector<uint8_t> in(imageEncodeTypePtr, imageEncodeTypePtr + sizeof(imageEncodeType));
    std::vector<uint8_t> out;
    ret = algoCa_->SendCommand(ALGO_CA_CMD_SET_IMAGE_ENCODE_TYPE, in, out);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to set image encode type, error: %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    std::vector<IFaceCamera::CameraStream> cameraStreams;
    IFaceCamera::CameraStream previewStream;
    previewStream.producer = producer;
    previewStream.pixelFormat = GRAPHIC_PIXEL_FMT_YCRCB_420_SP;
    previewStream.streamIntent = IFaceCamera::CameraStreamIntent::PREVIEW;
    previewStream.encodeType = IMAGE_ENCODE_TYPE_NULL;
    cameraStreams.push_back(previewStream);

    for (const auto &streamInfo : algoStreamInfos) {
        IFaceCamera::CameraStream algoStream;
        algoStream.producer = streamInfo.producer;
        algoStream.pixelFormat = streamInfo.format;
        // Two-stream test: try a normal PREVIEW stream with no JPEG encoding.
        algoStream.streamIntent = IFaceCamera::CameraStreamIntent::PREVIEW;
        algoStream.encodeType = IMAGE_ENCODE_TYPE_NULL;
        cameraStreams.push_back(algoStream);
    }

    std::vector<int32_t> streamIds;
    ret = faceCamera_->CreateStreams(cameraStreams, streamIds);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to create streams, error: %" LOG_PUBLIC "d", ret)) {
        return ret;
    }
    if (streamIds.size() != cameraStreams.size()) {
        LOG_ERROR("unexpected stream id count: %" LOG_PUBLIC "zu", streamIds.size());
        faceCamera_->ReleaseStreams(streamIds);
        return RESULT_GENERAL_ERROR;
    }

    previewStreamIds_.assign(streamIds.begin(), streamIds.begin() + 1);
    algoCaCameraStreamIds_.assign(streamIds.begin() + 1, streamIds.end());

    ret = faceCamera_->StartCapture(previewStreamIds_, previewCaptureId_);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to start preview capture, error: %" LOG_PUBLIC "d", ret)) {
        faceCamera_->ReleaseStreams(streamIds);
        previewStreamIds_.clear();
        algoCaCameraStreamIds_.clear();
        return ret;
    }
    return RESULT_SUCCESS;
}

void FrameworkCa::BuildEnrollScheduleCallback(std::shared_ptr<ScheduleCallback> &scheduleCallback)
{
    scheduleCallback->algoCaBegin = [this](const std::vector<uint8_t> &in, std::vector<uint8_t> &out) {
        EnrollParam param;
        return algoCa_->BeginEnroll(scheduleInfo_.scheduleId, param, in, out);
    };
    scheduleCallback->algoCaEnd = [this](const std::vector<uint8_t> &in, std::vector<uint8_t> &out) {
        return algoCa_->EndEnroll(scheduleInfo_.scheduleId, in, out);
    };
    scheduleCallback->frameworkTaBegin = [this](const std::vector<uint8_t> &in, std::vector<uint8_t> &out) {
        auto ret = frameworkTa_->BeginEnroll(scheduleInfo_.scheduleId, in, out);
        if (ret == RESULT_SUCCESS) {
            PromptEnrollProgress(ENROLL_PROGRESS_BEGIN);
        }
        return ret;
    };
    scheduleCallback->frameworkTaEnd = [this](ResultCode reason, const std::vector<uint8_t> &in,
            std::vector<uint8_t> &out) {
        auto ret = frameworkTa_->EndEnroll(scheduleInfo_.scheduleId, reason, in, out);
        if (ret == RESULT_SUCCESS) {
            PromptEnrollProgress(ENROLL_PROGRESS_COMPLETE);
        }
        return ret;
    };
}

void FrameworkCa::BuildAuthScheduleCallback(std::shared_ptr<ScheduleCallback> &scheduleCallback)
{
    scheduleCallback->algoCaBegin = [this](const std::vector<uint8_t> &in, std::vector<uint8_t> &out) {
        AuthParam param;
        return algoCa_->BeginAuth(scheduleInfo_.scheduleId, param, in, out);
    };
    scheduleCallback->algoCaEnd = [this](const std::vector<uint8_t> &in, std::vector<uint8_t> &out) {
        return algoCa_->EndAuth(scheduleInfo_.scheduleId, in, out);
    };
    scheduleCallback->frameworkTaBegin = [this](const std::vector<uint8_t> &in, std::vector<uint8_t> &out) {
        return frameworkTa_->BeginAuth(scheduleInfo_.scheduleId, scheduleInfo_.templateIdList, in, out);
    };
    scheduleCallback->frameworkTaEnd = [this](ResultCode reason, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) {
        auto ret = frameworkTa_->EndAuth(scheduleInfo_.scheduleId, reason, in, out);
        if (ret == RESULT_SUCCESS) {
            if (auto err = scheduleInfo_.executorCallback->OnTip(FACE_AUTH_TIP_AUTH_SUCCESS, {}); err != SUCCESS) {
                LOG_ERROR("Failed to notify callback, error: %" LOG_PUBLIC "d", err);
            }
        }
        return ret;
    };
}

void FrameworkCa::BuildIdentifyScheduleCallback(std::shared_ptr<ScheduleCallback> &scheduleCallback)
{
    scheduleCallback->algoCaBegin = [this](const std::vector<uint8_t> &in, std::vector<uint8_t> &out) {
        return algoCa_->BeginIdentify(scheduleInfo_.scheduleId, in, out);
    };
    scheduleCallback->algoCaEnd = [this](const std::vector<uint8_t> &in, std::vector<uint8_t> &out) {
        return algoCa_->EndIdentify(scheduleInfo_.scheduleId, in, out);
    };
    scheduleCallback->frameworkTaBegin = [this](const std::vector<uint8_t> &in, std::vector<uint8_t> &out) {
        return frameworkTa_->BeginIdentify(scheduleInfo_.scheduleId, in, out);
    };
    scheduleCallback->frameworkTaEnd = [this](ResultCode reason, const std::vector<uint8_t> &in,
            std::vector<uint8_t> &out) {
        return frameworkTa_->EndIdentify(scheduleInfo_.scheduleId, reason, in, out);
    };
}

ResultCode FrameworkCa::FrameworkTaBegin()
{
    std::vector<uint8_t> out;
    auto ret = scheduleInfo_.scheduleCallback->frameworkTaBegin({}, out);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to call framework ta begin func, error: %" LOG_PUBLIC "d", ret);
        if (auto err = scheduleInfo_.executorCallback->OnResult(ResultCodeToCoAuth(ret), {}); err != SUCCESS) {
            LOG_ERROR("Failed to notify callback, error: %" LOG_PUBLIC "d", err);
        }
    }
    return ret;
}

void FrameworkCa::FrameworkTaEnd()
{
    std::vector<uint8_t> out;
    auto ret = scheduleInfo_.scheduleCallback->frameworkTaEnd(scheduleInfo_.frameworkTaEndParam.reason,
        scheduleInfo_.frameworkTaEndParam.extraInfo, out);
    if (auto err = scheduleInfo_.executorCallback->OnResult(ResultCodeToCoAuth(ret), out); err != SUCCESS) {
        LOG_ERROR("Failed to call executor on result, error: %" LOG_PUBLIC "d", err);
    }

    scheduleInfo_.state.store(END, std::memory_order_release);
    if (auto err = algoCa_->SendCommand(ALGO_CA_CMD_FINISH, {}, out); err != RESULT_SUCCESS) {
        LOG_ERROR("Failed to send finish command to algo ca, error: %" LOG_PUBLIC "d", err);
    }
}

ResultCode FrameworkCa::AlgoCaBegin()
{
    ResultCode ret = RESULT_SUCCESS;
    std::vector<uint8_t> out;

    if (scheduleInfo_.cancel_.load(std::memory_order_acquire)) {
        LOG_INFO("AlgoCaBegin canceled");
        scheduleInfo_.frameworkTaEndParam.reason = RESULT_CANCELED;
        return RESULT_CANCELED;
    }
    do {
        ret = scheduleInfo_.scheduleCallback->algoCaBegin({}, out);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to call algo ca begin callback, error: %" LOG_PUBLIC "d", ret);
            scheduleInfo_.algoCaBeginResult.result = ret;
            scheduleInfo_.algoCaBeginResult.extraInfo.clear();
            break;
        }
        if (scheduleInfo_.algoCaBeginResult.resultSem.Wait(scheduleInfo_.timeoutMs) == SyncSemaphore::TIMEOUT) {
            LOG_ERROR("Failed to wait for algo ca begin result, timeout");
            if (auto err = algoCa_->Cancel(scheduleInfo_.scheduleId, RESULT_TIMEOUT, {}, out); err != RESULT_SUCCESS) {
                LOG_ERROR("Failed to cancel schedule, error: %" LOG_PUBLIC "d", err);
                scheduleInfo_.algoCaBeginResult.result = err;
                scheduleInfo_.algoCaBeginResult.extraInfo.clear();
                ret = err;
                break;
            }
            if (scheduleInfo_.algoCaBeginResult.resultSem.Wait(RESULT_SEM_WAIT_TIMEOUT_MS) == SyncSemaphore::TIMEOUT) {
                LOG_ERROR("Failed to wait for algo ca begin result, timeout");
                scheduleInfo_.algoCaBeginResult.result = RESULT_TIMEOUT;
                scheduleInfo_.algoCaBeginResult.extraInfo.clear();
                ret = RESULT_TIMEOUT;
                break;
            }
        }
    } while (false);

    scheduleInfo_.frameworkTaEndParam.reason = scheduleInfo_.algoCaBeginResult.result;
    scheduleInfo_.frameworkTaEndParam.extraInfo = scheduleInfo_.algoCaBeginResult.extraInfo;
    LOG_DEBUG("AlgoCaBegin result: %" LOG_PUBLIC "d", ret);
    return ret;
}

void FrameworkCa::AlgoCaEnd()
{
    if (scheduleInfo_.finishSem.Wait(FINISH_SEM_WAIT_TIMEOUT_MS) == SyncSemaphore::TIMEOUT) {
        LOG_ERROR("Failed to wait for finish sem, timeout");
    }
    std::vector<uint8_t> out;
    if (auto ret = scheduleInfo_.scheduleCallback->algoCaEnd({}, out); ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to call algo ca end callback, error: %" LOG_PUBLIC "d", ret);
    }
}

void FrameworkCa::Schedule()
{
    LOG_INFO("Schedule begin, scheduleId=%" LOG_PUBLIC PRIu64 ", state=%" LOG_PUBLIC "d",
        scheduleInfo_.scheduleId, static_cast<int>(scheduleInfo_.state));
    ResultCode ret = StartCameraCapture();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to start camera capture, error: %" LOG_PUBLIC "d", ret);
        if (auto err =  scheduleInfo_.executorCallback->OnResult(ResultCodeToCoAuth(ret), {}); err != SUCCESS) {
            LOG_ERROR("Failed to notify callback, error: %" LOG_PUBLIC "d", err);
        }
        ClearScheduleInfo();
        return;
    }

    bool isFrameworkTaBeginSuccess = false;
    bool isAlgoCaBeginSuccess = false;
    do {
        ret = FrameworkTaBegin();
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to call framework ta begin func, error: %" LOG_PUBLIC "d", ret);
            break;
        }
        isFrameworkTaBeginSuccess = true;
        ret = AlgoCaBegin();
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to call algo begin func, error: %" LOG_PUBLIC "d", ret);
            scheduleInfo_.algoCaBeginResult.result = ret;
            scheduleInfo_.algoCaBeginResult.extraInfo.clear();
        } else {
            isAlgoCaBeginSuccess = true;
        }
    } while (false);

    if (isFrameworkTaBeginSuccess) {
        LOG_INFO("FrameworkTaEnd begin");
        FrameworkTaEnd();
        LOG_INFO("FrameworkTaEnd done");
    }
    if (isAlgoCaBeginSuccess) {
        LOG_INFO("AlgoCaEnd begin");
        AlgoCaEnd();
        LOG_INFO("AlgoCaEnd done");
    }
    ret = StopCameraCapture();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to stop camera capture, error: %" LOG_PUBLIC "d", ret);
    }
    LOG_INFO("Schedule end, scheduleId=%" LOG_PUBLIC PRIu64, scheduleInfo_.scheduleId);
    ClearScheduleInfo();
}

std::shared_ptr<FrameworkCa::ScheduleCallback> FrameworkCa::CreateScheduleCallback(ScheduleState state)
{
    auto callback = std::make_shared<ScheduleCallback>();
    switch (state) {
        case ENROLLING:
            BuildEnrollScheduleCallback(callback);
            break;
        case AUTHENTICATING:
            BuildAuthScheduleCallback(callback);
            break;
        case IDENTIFYING:
            BuildIdentifyScheduleCallback(callback);
            break;
        default:
            return nullptr;
    }
    return callback;
}

void FrameworkCa::ClearScheduleInfo()
{
    scheduleInfo_.scheduleCallback = nullptr;
    scheduleInfo_.executorCallback = nullptr;
    scheduleInfo_.finishSem.Clear();
    scheduleInfo_.algoCaBeginResult.resultSem.Clear();
    scheduleInfo_.timeoutMs = 0;
    scheduleInfo_.algoCaBeginResult.result = RESULT_SUCCESS;
    scheduleInfo_.algoCaBeginResult.extraInfo.clear();
    scheduleInfo_.frameworkTaEndParam.reason = RESULT_SUCCESS;
    scheduleInfo_.frameworkTaEndParam.extraInfo.clear();
    scheduleInfo_.templateIdList.clear();
    scheduleInfo_.extraInfo.clear();
    scheduleInfo_.scheduleId = 0;
    scheduleInfo_.state.store(IDLE, std::memory_order_release);
    scheduleInfo_.cancel_.store(false, std::memory_order_release);
}

std::vector<uint8_t> FrameworkCa::StringToVector(std::string_view str)
{
    const uint8_t *data = reinterpret_cast<const uint8_t *>(str.data());
    return std::vector<uint8_t>(data, data + str.size());
}

void FrameworkCa::PromptEnrollProgress(uint32_t percentage)
{
    if (scheduleInfo_.state.load(std::memory_order_acquire) != ENROLLING) {
        LOG_ERROR("Failed to prompt enrollment progress, schedule is not enrolling");
        return;
    }
    std::string enrollmentProgress = R"({"percentage":")" +
        std::to_string(percentage > ENROLL_PROGRESS_PERCENTAGE_MAX ? ENROLL_PROGRESS_PERCENTAGE_MAX : percentage)
        + R"("})";
    if (scheduleInfo_.executorCallback == nullptr) {
        LOG_ERROR("Failed to prompt enrollment progress, executor callback is nullptr");
        return;
    }

    const uint8_t *data = reinterpret_cast<const uint8_t *>(enrollmentProgress.data());
    std::vector<uint8_t> vec(data, data + enrollmentProgress.size());
    if (auto err = scheduleInfo_.executorCallback->OnTip(FACE_AUTH_TIP_ENROLL_PROGRESS, vec);
        err != RESULT_SUCCESS) {
        LOG_ERROR("OnTip failed, err = %" LOG_PUBLIC "d", err);
    }
}

ResultCode FrameworkCa::EnsureInitialized()
{
    if (!initialized_.load(std::memory_order_acquire)) {
        LOG_INFO("FrameworkCa is not initialized, try to initialize");
        return Init();
    }
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::Callback::OnTip(uint64_t scheduleId, int32_t tip, const std::vector<uint8_t> &extraInfo)
{
    auto frameworkCa = frameworkCa_.lock();
    if (!frameworkCa) {
        LOG_ERROR("Failed to promote face framework ca");
        return RESULT_GENERAL_ERROR;
    }
    if (frameworkCa->scheduleInfo_.state.load(std::memory_order_acquire) == IDLE) {
        LOG_ERROR("Failed to receive result, schedule is idle");
        return RESULT_GENERAL_ERROR;
    }

    if (auto err = frameworkCa->scheduleInfo_.executorCallback->OnTip(tip, extraInfo); err != SUCCESS) {
        LOG_ERROR("Failed to notify callback, error: %" LOG_PUBLIC "d", err);
    }
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::Callback::OnResult(uint64_t scheduleId, int32_t result, const std::vector<uint8_t> &extraInfo)
{
    auto frameworkCa = frameworkCa_.lock();
    if (!frameworkCa) {
        LOG_ERROR("Failed to promote face framework ca");
        return RESULT_GENERAL_ERROR;
    }
    if (frameworkCa->scheduleInfo_.state.load(std::memory_order_acquire) == IDLE) {
        LOG_ERROR("Failed to receive result, schedule is idle");
        return RESULT_GENERAL_ERROR;
    }
    if (scheduleId != frameworkCa->scheduleInfo_.scheduleId) {
        LOG_ERROR("Failed to receive result, schedule id not match");
        return RESULT_BUSY;
    }
    LOG_INFO("OnResult received, result: %" LOG_PUBLIC "d, extraInfo size: %" LOG_PUBLIC "zu",
        result, extraInfo.size());

    frameworkCa->scheduleInfo_.algoCaBeginResult.result = static_cast<ResultCode>(result);
    frameworkCa->scheduleInfo_.algoCaBeginResult.extraInfo = extraInfo;
    frameworkCa->scheduleInfo_.algoCaBeginResult.resultSem.Post();
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::Callback::OnFinish(uint64_t scheduleId, const std::vector<uint8_t> &extraInfo)
{
    auto frameworkCa = frameworkCa_.lock();
    if (!frameworkCa) {
        LOG_ERROR("Failed to promote face framework ca");
        return RESULT_GENERAL_ERROR;
    }
    if (frameworkCa->scheduleInfo_.state.load(std::memory_order_acquire) == IDLE) {
        LOG_ERROR("Failed to receive result, schedule is idle");
        return RESULT_GENERAL_ERROR;
    }

    frameworkCa->scheduleInfo_.finishSem.Post();
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::Callback::UpdateCameraSettings(const std::vector<uint8_t> &settings)
{
    auto frameworkCa = frameworkCa_.lock();
    if (!frameworkCa) {
        LOG_ERROR("Failed to promote face framework ca");
        return RESULT_GENERAL_ERROR;
    }
    return frameworkCa->faceCamera_->UpdateCameraSettings(settings);
}

ResultCode FrameworkCa::Callback::SendCommandToCamera(int32_t cmdId, const std::vector<uint8_t> &data)
{
    (void)cmdId;
    (void)data;
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::Callback::SendCommand(uint32_t commandId, const std::vector<uint8_t> &in,
    std::vector<uint8_t> &out)
{
    auto frameworkCa = frameworkCa_.lock();
    if (!frameworkCa) {
        LOG_ERROR("Failed to promote face framework ca");
        return RESULT_GENERAL_ERROR;
    }
    return frameworkCa->SendCommand(commandId, in, out);
}

void FrameworkCa::FaceCameraCallback::OnResult(uint64_t timestamp, const std::vector<uint8_t> &data)
{
    auto frameworkCa = frameworkCa_.lock();
    if (!frameworkCa) {
        LOG_ERROR("Failed to promote face framework ca");
        return;
    }

    if (auto ret = frameworkCa->algoCa_->OnCameraResult(timestamp, data); ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to call algo ca on camera result, error: %" LOG_PUBLIC "d", ret);
    }
}

void FrameworkCa::FaceCameraCallback::OnError(ResultCode errCode)
{
    auto frameworkCa = frameworkCa_.lock();
    if (!frameworkCa) {
        LOG_ERROR("Failed to promote face framework ca");
        return;
    }
    if (frameworkCa->scheduleInfo_.state.load(std::memory_order_acquire) != IDLE) {
        if (errCode != RESULT_SUCCESS) {
            std::vector<uint8_t> out;
            if (auto ret = frameworkCa->algoCa_->Cancel(frameworkCa->scheduleInfo_.scheduleId, errCode, {}, out);
                    ret != RESULT_SUCCESS) {
                LOG_ERROR("Failed to cancel schedule, error: %" LOG_PUBLIC "d", ret);
            }
        }
    }
}
} // namespace OHOS::HDI::FaceAuth
