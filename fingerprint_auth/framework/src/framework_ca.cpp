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

#include <functional>
#include <cinttypes>
#include <dlfcn.h>

#include "framework_ca.h"
#include "common_define.h"
#include "fingerprint_auth_hdi.h"
#include "fingerprint_config.h"
#include "fingerprint_log.h"
#include "securec.h"
#include "serialization.h"

namespace OHOS::HDI::FingerprintAuth {

namespace {
// Timeout constants aligned with fingerprint_config.h.
constexpr uint64_t RESULT_SEM_WAIT_TIMEOUT_MS = FP_RESULT_SEM_WAIT_TIMEOUT_MS;
constexpr uint64_t FINISH_SEM_WAIT_TIMEOUT_MS = FP_FINISH_SEM_WAIT_TIMEOUT_MS;
// Extra time granted to a schedule before the watchdog treats it as stuck.
constexpr uint64_t STUCK_SCHEDULE_GRACE_MS = 10000;
} // namespace

std::shared_ptr<IFrameworkCa> IFrameworkCa::GetInstance()
{
    LOG_INFO("IFrameworkCa::GetInstance enter");
    static std::shared_ptr<IFrameworkCa> instance = std::make_shared<FrameworkCa>();
    return instance;
}

FrameworkCa::FrameworkCa()
{
    LOG_INFO("FrameworkCa enter");
    scheduleInfo_.scheduleId = 0;
    scheduleInfo_.status = IDLE;

    threadPool_.Start(1);
}

ResultCode FrameworkCa::Init()
{
    if (initialized_.load(std::memory_order_acquire)) {
        LOG_WARN("Framework ca is already initialized");
        return RESULT_SUCCESS;
    }

    std::lock_guard<std::mutex> lock(initMutex_);
    if (initialized_.load(std::memory_order_acquire)) {
        LOG_WARN("Framework ca is already initialized");
        return RESULT_SUCCESS;
    }

    ResultCode ret;
    LOG_INFO("Init start");
    if (ret = InitAlgoCa(); ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to init algo ca");
        return ret;
    }

    if (ret = frameworkTa_->Init(); ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to init framework ta");
        if (auto err = DestroyAlgoCa(); err != RESULT_SUCCESS) {
            LOG_ERROR("Failed to destroy algo ca");
        }
        return ret;
    }

    initialized_ = true;
    LOG_INFO("Init done");
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::Destroy()
{
    LOG_INFO("Enter Destroy");
    if (!initialized_.load(std::memory_order_acquire)) {
        LOG_WARN("Framework ca is not initialized");
        return RESULT_SUCCESS;
    }
    ResultCode ret = RESULT_SUCCESS;

    if (auto taRet = frameworkTa_->Destroy(); taRet != RESULT_SUCCESS) {
        LOG_ERROR("Failed to destroy framework ta");
        ret = taRet;
    }

    if (auto algoRet = DestroyAlgoCa(); algoRet != RESULT_SUCCESS) {
        LOG_ERROR("Failed to destroy algo ca");
        if (ret == RESULT_SUCCESS) {
            ret = algoRet;
        }
    }

    initialized_ = false;
    LOG_INFO("Destroy done");
    return ret;
}

ResultCode FrameworkCa::GetExecutorInfo(ExecutorInfo &executorInfo)
{
    LOG_INFO("Enter GetExecutorInfo");

    auto ret = EnsureInitialized();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to ensure initialized");
        return ret;
    }

    IFrameworkTaProxy::ExecutorInfo taExecutorInfo;
    if (auto taRet = frameworkTa_->GetExecutorInfo(taExecutorInfo); taRet != RESULT_SUCCESS) {
        LOG_ERROR("Failed to get framework ta executor info");
        return taRet;
    }
    if (static_cast<int32_t>(taExecutorInfo.esl) < static_cast<int32_t>(ExecutorSecureLevel::ESL0) ||
        static_cast<int32_t>(taExecutorInfo.esl) > static_cast<int32_t>(ExecutorSecureLevel::ESL3)) {
        LOG_ERROR("Invalid executor secure level");
        return RESULT_TRUST_LEVEL_NOT_SUPPORT;
    }

    executorInfo.sensorId = FP_DEFAULT_SENSOR_ID;
    executorInfo.executorMatcher = FP_DEFAULT_EXECUTOR_TYPE;
    executorInfo.maxTemplateAcl = taExecutorInfo.maxTemplateAcl;
    executorInfo.executorRole = ExecutorRole::ALL_IN_ONE;
    executorInfo.authType = AuthType::FINGERPRINT;
    executorInfo.esl = static_cast<ExecutorSecureLevel>(taExecutorInfo.esl);
    executorInfo.publicKey = std::move(taExecutorInfo.publicKey);
    executorInfo.extraInfo = {};

    LOG_INFO("GetExecutorInfo done");
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::OnRegisterFinish(const std::vector<uint64_t> &templateIdList,
                                         const std::vector<uint8_t> &frameworkPublicKey,
                                         const std::vector<uint8_t> &extraInfo)
{
    LOG_INFO("FrameworkCa::OnRegisterFinish start");
    auto ret = EnsureInitialized();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to ensure initialized");
        return ret;
    }
    return frameworkTa_->OnRegisterFinish(templateIdList, frameworkPublicKey, extraInfo);
}

ResultCode FrameworkCa::Enroll(uint64_t scheduleId, const std::vector<uint8_t> &extraInfo,
                               const sptr<IExecutorCallback> &callbackObj)
{
    LOG_INFO("Enroll: scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
    auto ret = EnsureInitialized();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to ensure initialized");
        return ret;
    }
    if (callbackObj == nullptr) {
        LOG_ERROR("callbackObj is nullptr");
        return RESULT_BAD_PARAM;
    }

    auto scheduleCallback = CreateScheduleCallback(ENROLLING);
    if (scheduleCallback == nullptr) {
        LOG_ERROR("Failed to create schedule callback");
        return RESULT_GENERAL_ERROR;
    }

    auto beginRet = BeginSchedule(ENROLLING);
    if (beginRet != RESULT_SUCCESS) {
        return beginRet;
    }

    uint64_t generation = 0;
    {
        std::lock_guard<std::mutex> lock(scheduleMutex_);
        scheduleInfo_.scheduleId = scheduleId;
        scheduleInfo_.executorCallback = callbackObj;
        scheduleInfo_.scheduleCallback = scheduleCallback;
        scheduleInfo_.extraInfo = extraInfo;
        scheduleInfo_.timeoutMs = algoCaInitParam_.enrollTimeoutMs;
        generation = scheduleGeneration_.load(std::memory_order_acquire);
    }
    scheduleInfo_.algoCaBeginResult.resultSem.Clear();
    scheduleInfo_.finishSem.Clear();

    auto self = shared_from_this();
    threadPool_.AddTask([self, generation] { self->Schedule(generation); });

    LOG_INFO("FrameworkCa Enroll end.");
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::Authenticate(uint64_t scheduleId, const std::vector<uint64_t> &templateIdList,
                                     bool endAfterFirstFail, const std::vector<uint8_t> &extraInfo,
                                     const sptr<IExecutorCallback> &callbackObj)
{
    LOG_INFO("Authenticate: scheduleId = %" LOG_PUBLIC PRIu64 ", endAfterFirstFail = %" LOG_PUBLIC "d", scheduleId,
             static_cast<int>(endAfterFirstFail));
    auto ret = EnsureInitialized();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to ensure initialized");
        return ret;
    }
    if (callbackObj == nullptr) {
        LOG_ERROR("callbackObj is nullptr");
        return RESULT_BAD_PARAM;
    }
    auto scheduleCallback = CreateScheduleCallback(AUTHENTICATING);
    if (scheduleCallback == nullptr) {
        LOG_ERROR("Failed to create schedule callback");
        return RESULT_GENERAL_ERROR;
    }
    auto beginRet = BeginSchedule(AUTHENTICATING);
    if (beginRet != RESULT_SUCCESS) {
        return beginRet;
    }

    uint64_t generation = 0;
    {
        std::lock_guard<std::mutex> lock(scheduleMutex_);
        scheduleInfo_.scheduleId = scheduleId;
        scheduleInfo_.executorCallback = callbackObj;
        scheduleInfo_.scheduleCallback = scheduleCallback;
        scheduleInfo_.extraInfo = extraInfo;
        scheduleInfo_.timeoutMs = algoCaInitParam_.authTimeoutMs;
        scheduleInfo_.templateIdList = templateIdList;
        scheduleInfo_.endAfterFirstFail = endAfterFirstFail;
        generation = scheduleGeneration_.load(std::memory_order_acquire);
    }
    scheduleInfo_.algoCaBeginResult.resultSem.Clear();
    scheduleInfo_.finishSem.Clear();

    auto self = shared_from_this();
    threadPool_.AddTask([self, generation] { self->Schedule(generation); });

    LOG_INFO("FrameworkCa Authenticate end.");
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::Identify(uint64_t scheduleId, const std::vector<uint8_t> &extraInfo,
                                 const sptr<IExecutorCallback> &callbackObj)
{
    LOG_INFO("Identify start: scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
    auto ret = EnsureInitialized();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to ensure initialized");
        return ret;
    }
    if (callbackObj == nullptr) {
        LOG_ERROR("callbackObj is nullptr");
        return RESULT_BAD_PARAM;
    }
    auto scheduleCallback = CreateScheduleCallback(IDENTIFYING);
    if (scheduleCallback == nullptr) {
        LOG_ERROR("Failed to create schedule callback");
        return RESULT_GENERAL_ERROR;
    }
    auto beginRet = BeginSchedule(IDENTIFYING);
    if (beginRet != RESULT_SUCCESS) {
        return beginRet;
    }

    uint64_t generation = 0;
    {
        std::lock_guard<std::mutex> lock(scheduleMutex_);
        scheduleInfo_.scheduleId = scheduleId;
        scheduleInfo_.executorCallback = callbackObj;
        scheduleInfo_.scheduleCallback = scheduleCallback;
        scheduleInfo_.extraInfo = extraInfo;
        scheduleInfo_.timeoutMs = algoCaInitParam_.identifyTimeoutMs;
        generation = scheduleGeneration_.load(std::memory_order_acquire);
    }
    scheduleInfo_.algoCaBeginResult.resultSem.Clear();
    scheduleInfo_.finishSem.Clear();

    auto self = shared_from_this();
    threadPool_.AddTask([self, generation] { self->Schedule(generation); });
    LOG_INFO("Identify end.");
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::Delete(const std::vector<uint64_t> &templateIdList)
{
    auto ret = EnsureInitialized();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to ensure initialized");
        return ret;
    }
    {
        std::lock_guard<std::mutex> lock(scheduleMutex_);
        if (scheduleInfo_.status.load(std::memory_order_acquire) != IDLE) {
            LOG_ERROR("Device is busy, status: %" LOG_PUBLIC "d", static_cast<int>(scheduleInfo_.status));
            return RESULT_BUSY;
        }
    }

    return frameworkTa_->Delete(templateIdList);
}

ResultCode FrameworkCa::Cancel(uint64_t scheduleId)
{
    LOG_INFO("FrameworkCa Cancel: scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
    auto ret = EnsureInitialized();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to ensure initialized");
        return ret;
    }
    if (algoCa_ == nullptr) {
        LOG_ERROR("algo ca is not loaded");
        return RESULT_NEED_INIT;
    }
    {
        std::lock_guard<std::mutex> lock(scheduleMutex_);
        if (scheduleInfo_.status.load(std::memory_order_acquire) == IDLE) {
            LOG_INFO("Device is idle, cancel is no-op");
            return RESULT_SUCCESS;
        }
        if (scheduleInfo_.status.load(std::memory_order_acquire) == END) {
            // The worker has already finished the algorithm phase; still release the
            // remaining TA/CA state below so an immediate retry does not get stuck.
            LOG_WARN("Schedule is already in END state, forcing cleanup");
        }
        if (scheduleInfo_.scheduleId != scheduleId) {
            LOG_ERROR("Schedule id is not match, scheduleId: %" LOG_PUBLIC PRIu64 ", expected: %" LOG_PUBLIC PRIu64 "",
                      scheduleInfo_.scheduleId, scheduleId);
            return RESULT_GENERAL_ERROR;
        }
    }

    std::vector<uint8_t> out;
    auto cancelRet = algoCa_->Cancel(scheduleId, RESULT_CANCELED, {}, out);
    LOG_INFO("Cancel end: scheduleId = %" LOG_PUBLIC PRIu64 ", ret = %" LOG_PUBLIC "d", scheduleId, cancelRet);

    // Cancel must release all schedule state synchronously. Otherwise a client that cancels and
    // immediately retries sees the old AUTHENTICATING/ENROLLING state and gets RESULT_BUSY until
    // the original worker times out.
    algoCa_->ForceReset();
    {
        std::lock_guard<std::mutex> lock(scheduleMutex_);
        scheduleGeneration_.fetch_add(1, std::memory_order_acq_rel);
        scheduleInfo_.scheduleId = 0;
        scheduleInfo_.scheduleCallback = nullptr;
        scheduleInfo_.executorCallback = nullptr;
        scheduleInfo_.timeoutMs = 0;
        scheduleInfo_.finishSem.Clear();
        scheduleInfo_.algoCaBeginResult.resultSem.Clear();
        scheduleInfo_.status.store(IDLE, std::memory_order_release);
        // Wake a worker still blocked on the schedule semaphores; it will see the generation
        // change and return without touching the next schedule.
        scheduleInfo_.finishSem.Post();
        scheduleInfo_.algoCaBeginResult.resultSem.Post();
    }

    // Also release the TA side schedule, otherwise a cancelled REE schedule can leave the TA
    // in AUTHENTICATING/ENROLLING and every later Begin* fails with RESULT_BUSY.
    std::vector<uint8_t> resetOut;
    if (auto resetRet = frameworkTa_->SendCommand(FRAMEWORK_TA_CMD_RESET_SCHEDULE, {}, resetOut);
        resetRet != RESULT_SUCCESS) {
        LOG_WARN("Failed to reset TA schedule on cancel, error: %" LOG_PUBLIC "d", resetRet);
    }
    // The schedule state has been fully released locally, so report success to the client
    // even when the algorithm had already reached END and Cancel() returned RESULT_BUSY.
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::SendCommand(uint32_t commandId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out)
{
    LOG_INFO("FrameworkCa::SendCommand start, commandId = 0x%" LOG_PUBLIC "#x", commandId);

    if (commandId == FRAMEWORK_CA_CMD_TURN_ON_SENSOR_ILLUMINATION ||
        commandId == FRAMEWORK_CA_CMD_TURN_OFF_SENSOR_ILLUMINATION) {
        return InvokeSaIllumination(commandId == FRAMEWORK_CA_CMD_TURN_ON_SENSOR_ILLUMINATION);
    }

    if ((commandId & FRAMEWORK_TA_CMD_MASK) || (commandId & ALGO_TA_CMD_MASK)) {
        auto ret = EnsureInitialized();
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to ensure initialized");
            return ret;
        }
        return frameworkTa_->SendCommand(commandId, in, out);
    }

    auto ret = EnsureInitialized();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to ensure initialized");
        return ret;
    }

    if (commandId & ALGO_CA_CMD_MASK) {
        if (algoCa_ == nullptr) {
            LOG_ERROR("algoCa_ is nullptr");
            return RESULT_NEED_INIT;
        }
        return algoCa_->SendCommand(commandId, in, out);
    }

    if (commandId & FRAMEWORK_CA_CMD_MASK) {
        if (commandId == FRAMEWORK_CA_CMD_INIT_ALGORITHM) {
            if (algoCa_ == nullptr) {
                LOG_ERROR("algoCa_ is nullptr");
                return RESULT_NEED_INIT;
            }
            return algoCa_->InitAlgo(in, out);
        }
    }

    LOG_INFO("FrameworkCa::SendCommand end");
    return RESULT_OPERATION_NOT_SUPPORT;
}

ResultCode FrameworkCa::SetCachedTemplates(const std::vector<uint64_t> &templateIdList)
{
    auto ret = EnsureInitialized();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to ensure initialized");
        return ret;
    }

    /*
     * Template cache path: SA -> FwkCA -> FwkTA -> AlgTA (TEE).
     * REE AlgCA SetCachedTemplates is intentionally empty; cache is loaded via GET_PARAM at schedule begin.
     */
    if (algoCa_ == nullptr) {
        LOG_ERROR("algoCa_ is nullptr");
        return RESULT_NEED_INIT;
    }
    auto algoRet = algoCa_->SetCachedTemplates(templateIdList);
    if (algoRet != RESULT_SUCCESS) {
        LOG_ERROR("Failed to set cached templates");
        return algoRet;
    }
    return frameworkTa_->SetCachedTemplates(templateIdList);
}

ResultCode FrameworkCa::RegisterSaCommandCallback(const sptr<ISaCommandCallback> &callbackObj)
{
    saCommandCallback_ = callbackObj;
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::GetRemainAttempts(Property &property)
{
    std::vector<uint8_t> out;
    auto ret = frameworkTa_->SendCommand(FRAMEWORK_TA_CMD_GET_REMAIN_ATTEMPTS, {}, out);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to get remain attempts, error: %" LOG_PUBLIC "d", ret);
        return ret;
    }
    if (out.size() != sizeof(uint32_t)) {
        LOG_ERROR("Invalid remain attempts size, size: %" LOG_PUBLIC "u", static_cast<uint32_t>(out.size()));
        return RESULT_BAD_PARAM;
    }
    property.remainAttempts = DeserializeUint32(out.data());
    LOG_INFO("GetProperty: remainAttempts = %" LOG_PUBLIC "d", property.remainAttempts);
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::GetPropertyByType(int32_t type, Property &property)
{
    ResultCode ret = RESULT_SUCCESS;
    switch (type) {
        case GetPropertyType::AUTH_SUB_TYPE:
            property.authSubType = 0;
            break;
        case GetPropertyType::ENROLL_PROGRESS:
            ret = algoCa_->GetEnrollmentProgress(property.enrollmentProgress);
            break;
        case GetPropertyType::SENSOR_INFO:
            ret = algoCa_->GetSensorInfo(property.sensorInfo);
            break;
        case GetPropertyType::LOCKOUT_DURATION:
            property.lockoutDuration = 0;
            break;
        case GetPropertyType::REMAIN_ATTEMPTS:
            ret = GetRemainAttempts(property);
            break;
        default:
            LOG_ERROR("Unsupported property type: %" LOG_PUBLIC "d", type);
            ret = RESULT_BAD_PARAM;
            break;
    }
    return ret;
}

ResultCode FrameworkCa::GetProperty(const std::vector<uint64_t> &templateIdList,
                                    const std::vector<int32_t> &propertyTypes, Property &property)
{
    auto initRet = EnsureInitialized();
    if (initRet != RESULT_SUCCESS) {
        LOG_ERROR("Failed to ensure initialized");
        return initRet;
    }

    if (algoCa_ == nullptr) {
        LOG_ERROR("algoCa_ is nullptr");
        return RESULT_NEED_INIT;
    }

    for (auto type : propertyTypes) {
        LOG_INFO("GetProperty: type = %" LOG_PUBLIC "d", type);
        auto ret = GetPropertyByType(type, property);
        if (ret != RESULT_SUCCESS) {
            return ret;
        }
    }
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::LoadAlgoCa()
{
    ResultCode ret = RESULT_GENERAL_ERROR;
    if (algoCaHandle_ = dlopen(FP_ALGORITHM_LIB_NAME, RTLD_NOW); algoCaHandle_ == nullptr) {
        LOG_ERROR("load algorithmCa dynamic library failed, error: %" LOG_PUBLIC "s", dlerror());
        return RESULT_BAD_OPEN;
    }

    do {
        GetVersionType getVersion = reinterpret_cast<GetVersionType>(dlsym(algoCaHandle_, FP_GET_VERSION_SYMBOL));
        if (getVersion == nullptr) {
            LOG_ERROR("Failed to get symbol %" LOG_PUBLIC "s, error: %" LOG_PUBLIC "s", FP_GET_VERSION_SYMBOL,
                      dlerror());
            break;
        }
        algoCaVersion_ = getVersion();
        GetAlgoCaApiV1Type getAlgoCaApiV1 =
            reinterpret_cast<GetAlgoCaApiV1Type>(dlsym(algoCaHandle_, FP_GET_ALGO_CA_API_SYMBOL));
        if (getAlgoCaApiV1 == nullptr) {
            LOG_ERROR("Failed to get symbol %" LOG_PUBLIC "s, error: %" LOG_PUBLIC "s", FP_GET_ALGO_CA_API_SYMBOL,
                      dlerror());
            break;
        }
        if (algoCa_ = getAlgoCaApiV1(); algoCa_ == nullptr) {
            LOG_ERROR("Failed to get algo ca api");
            break;
        }
        ret = RESULT_SUCCESS;
    } while (false);

    if (ret != RESULT_SUCCESS) {
        if (dlclose(algoCaHandle_) != 0) {
            LOG_ERROR("Failed to close ca dynamic library, error: %" LOG_PUBLIC "s", dlerror());
        }
        algoCaHandle_ = nullptr;
    }

    return ret;
}

ResultCode FrameworkCa::UnloadAlgoCa()
{
    LOG_INFO("UnloadAlgoCa begin");
    if (algoCaHandle_ == nullptr) {
        LOG_WARN("UnloadAlgoCa, algoCaHandle_ is nullptr");
        return RESULT_SUCCESS;
    }

    if (auto err = dlclose(algoCaHandle_); err != 0) {
        LOG_ERROR("Failed to close ca dynamic library, error: %" LOG_PUBLIC "s", dlerror());
        return RESULT_BAD_CLOSE;
    }
    algoCaHandle_ = nullptr;
    algoCa_ = nullptr;
    algoCaVersion_ = 0;

    LOG_INFO("UnloadAlgoCa end");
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
        frameworkCaCallback_ = {.version = FP_FRAMEWORK_CA_VERSION,
                                .onTip = Callback::OnTip,
                                .onResult = Callback::OnResult,
                                .onFinish = Callback::OnFinish,
                                .sendCommand = Callback::SendCommand};

        std::vector<uint8_t> out;
        if (ret = algoCa_->Init(&frameworkCaCallback_, algoCaInitParam_, {}, out); ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to init algo ca, error: %" LOG_PUBLIC "d", ret);
            break;
        }

        out.clear();
        if (ret = algoCa_->InitAlgo({}, out); ret != RESULT_SUCCESS) {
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
    LOG_INFO("DestroyAlgoCa begin");
    std::vector<uint8_t> out;
    ResultCode ret = RESULT_SUCCESS;

    if (auto r = algoCa_->DestroyAlgo({}, out); r != RESULT_SUCCESS) {
        LOG_ERROR("Failed to release algo, error: %" LOG_PUBLIC "d", r);
        ret = r;
    }

    out.clear();
    if (auto r = algoCa_->Destroy({}, out); r != RESULT_SUCCESS) {
        LOG_ERROR("Failed to destroy algo ca, error: %" LOG_PUBLIC "d", r);
        if (ret == RESULT_SUCCESS) {
            ret = r;
        }
    }

    if (auto r = UnloadAlgoCa(); r != RESULT_SUCCESS) {
        LOG_ERROR("Failed to unload algo ca, error: %" LOG_PUBLIC "d", r);
        if (ret == RESULT_SUCCESS) {
            ret = r;
        }
    }

    LOG_INFO("DestroyAlgoCa end");
    return ret;
}

ResultCode FrameworkCa::EnsureInitialized()
{
    if (initialized_.load(std::memory_order_acquire)) {
        return RESULT_SUCCESS;
    }
    LOG_INFO("FrameworkCa not initialized, try to initialize");
    return Init();
}

void FrameworkCa::BuildEnrollScheduleCallback(std::shared_ptr<ScheduleCallback> &scheduleCallback)
{
    auto self = shared_from_this();
    scheduleCallback->algoCaBegin = [self](const std::vector<uint8_t> &in, std::vector<uint8_t> &out) {
        EnrollParam param = {};
        return self->algoCa_->BeginEnroll(self->scheduleInfo_.scheduleId, param, in, out);
    };
    scheduleCallback->algoCaEnd = [self](const std::vector<uint8_t> &in, std::vector<uint8_t> &out) {
        return self->algoCa_->EndEnroll(self->scheduleInfo_.scheduleId, in, out);
    };
    scheduleCallback->frameworkTaBegin = [self](const std::vector<uint8_t> &in, std::vector<uint8_t> &out) {
        return self->frameworkTa_->BeginEnroll(self->scheduleInfo_.scheduleId, in, out);
    };
    scheduleCallback->frameworkTaEnd = [self](ResultCode reason, const std::vector<uint8_t> &in,
                                              std::vector<uint8_t> &out) {
        return self->frameworkTa_->EndEnroll(self->scheduleInfo_.scheduleId, reason, in, out);
    };
}

void FrameworkCa::BuildAuthScheduleCallback(std::shared_ptr<ScheduleCallback> &scheduleCallback)
{
    auto self = shared_from_this();
    scheduleCallback->algoCaBegin = [self](const std::vector<uint8_t> &in, std::vector<uint8_t> &out) {
        AuthParam param = {};
        std::vector<uint8_t> authIn;
        SerializeUint8(self->scheduleInfo_.endAfterFirstFail ? 1 : 0, authIn);
        return self->algoCa_->BeginAuth(self->scheduleInfo_.scheduleId, param, authIn, out);
    };
    scheduleCallback->algoCaEnd = [self](const std::vector<uint8_t> &in, std::vector<uint8_t> &out) {
        return self->algoCa_->EndAuth(self->scheduleInfo_.scheduleId, in, out);
    };
    scheduleCallback->frameworkTaBegin = [self](const std::vector<uint8_t> &in, std::vector<uint8_t> &out) {
        return self->frameworkTa_->BeginAuth(self->scheduleInfo_.scheduleId, self->scheduleInfo_.templateIdList, in,
                                             out);
    };
    scheduleCallback->frameworkTaEnd = [self](ResultCode reason, const std::vector<uint8_t> &in,
                                              std::vector<uint8_t> &out) {
        return self->frameworkTa_->EndAuth(self->scheduleInfo_.scheduleId, reason, in, out);
    };
}

void FrameworkCa::BuildIdentifyScheduleCallback(std::shared_ptr<ScheduleCallback> &scheduleCallback)
{
    auto self = shared_from_this();
    scheduleCallback->algoCaBegin = [self](const std::vector<uint8_t> &in, std::vector<uint8_t> &out) {
        return self->algoCa_->BeginIdentify(self->scheduleInfo_.scheduleId, in, out);
    };
    scheduleCallback->algoCaEnd = [self](const std::vector<uint8_t> &in, std::vector<uint8_t> &out) {
        return self->algoCa_->EndIdentify(self->scheduleInfo_.scheduleId, in, out);
    };
    scheduleCallback->frameworkTaBegin = [self](const std::vector<uint8_t> &in, std::vector<uint8_t> &out) {
        return self->frameworkTa_->BeginIdentify(self->scheduleInfo_.scheduleId, in, out);
    };
    scheduleCallback->frameworkTaEnd = [self](ResultCode reason, const std::vector<uint8_t> &in,
                                              std::vector<uint8_t> &out) {
        return self->frameworkTa_->EndIdentify(self->scheduleInfo_.scheduleId, reason, in, out);
    };
}

ResultCode FrameworkCa::FrameworkTaBegin()
{
    LOG_INFO("FrameworkTaBegin entry.");
    if (scheduleInfo_.scheduleCallback == nullptr) {
        LOG_ERROR("schedule callback is nullptr");
        return RESULT_GENERAL_ERROR;
    }
    std::vector<uint8_t> out;
    auto ret = scheduleInfo_.scheduleCallback->frameworkTaBegin({}, out);
    if (ret == RESULT_BUSY) {
        // The TA can be left in a non-IDLE schedule when its matching End* command never
        // arrives (for example, the REE schedule was cancelled between Begin and End).
        // Ask the TA to drop that stale schedule, then retry once.
        LOG_WARN("Framework TA is busy, resetting stale TA schedule and retrying");
        std::vector<uint8_t> cmdOut;
        auto resetRet = frameworkTa_->SendCommand(FRAMEWORK_TA_CMD_RESET_SCHEDULE, {}, cmdOut);
        if (resetRet != RESULT_SUCCESS) {
            LOG_ERROR("Failed to reset TA schedule, error: %" LOG_PUBLIC "d", resetRet);
        } else {
            out.clear();
            ret = scheduleInfo_.scheduleCallback->frameworkTaBegin({}, out);
            LOG_INFO("Retry FrameworkTaBegin result: %" LOG_PUBLIC "d", ret);
        }
    }
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to call framework ta begin func, error: %" LOG_PUBLIC "d", ret);
        if (auto executorCallback = SnapshotExecutorCallback(); executorCallback != nullptr) {
            if (auto err = executorCallback->OnResult(ResultCodeToCoAuth(ret), {}); err != RESULT_SUCCESS) {
                LOG_ERROR("Failed to notify callback, error: %" LOG_PUBLIC "d", err);
            }
        }
    }
    LOG_INFO("FrameworkTaBegin end result: %" LOG_PUBLIC "d", ret);
    return ret;
}

void FrameworkCa::FrameworkTaEnd()
{
    if (scheduleInfo_.scheduleCallback == nullptr) {
        LOG_ERROR("schedule callback is nullptr");
        return;
    }
    std::vector<uint8_t> out;
    auto ret = scheduleInfo_.scheduleCallback->frameworkTaEnd(scheduleInfo_.frameworkTaEndParam.reason,
                                                              scheduleInfo_.frameworkTaEndParam.extraInfo, out);
    if (auto executorCallback = SnapshotExecutorCallback(); executorCallback != nullptr) {
        if (auto err = executorCallback->OnResult(ResultCodeToCoAuth(ret), out); err != RESULT_SUCCESS) {
            LOG_ERROR("Failed to call executor on result, error: %" LOG_PUBLIC "d", err);
        }
    }

    ret = algoCa_->SendCommand(ALGO_CA_CMD_FINISH, {}, out);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to send command to algo ca, error: %" LOG_PUBLIC "d", ret);
    }
}

ResultCode FrameworkCa::AlgoCaBegin()
{
    ResultCode ret;
    std::vector<uint8_t> out;

    LOG_INFO("AlgoCaBegin start");
    if (scheduleInfo_.scheduleCallback == nullptr) {
        LOG_ERROR("schedule callback is nullptr");
        return RESULT_GENERAL_ERROR;
    }
    if (ret = scheduleInfo_.scheduleCallback->algoCaBegin({}, out); ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to call algo ca begin callback, error: %" LOG_PUBLIC "d", ret);
        if (ret == RESULT_BUSY && algoCa_ != nullptr) {
            // CA may be idle while AlgoCa still holds a stale schedule (for example a
            // cancelled auth whose state machine has not fully unwound). Drop it and retry.
            LOG_WARN("AlgoCa is busy while framework CA is idle, force reset and retry");
            algoCa_->ForceReset();
            out.clear();
            ret = scheduleInfo_.scheduleCallback->algoCaBegin({}, out);
            LOG_INFO("Retry algo ca begin result: %" LOG_PUBLIC "d", ret);
        }
        if (ret != RESULT_SUCCESS) {
            return ret;
        }
    }
    if (scheduleInfo_.algoCaBeginResult.resultSem.Wait(scheduleInfo_.timeoutMs) != SyncSemaphore::OK) {
        LOG_ERROR("Failed to wait for algo ca begin result, forcing cancel");
        if (auto cancelRet = algoCa_->Cancel(scheduleInfo_.scheduleId, RESULT_TIMEOUT, {}, out);
            cancelRet != RESULT_SUCCESS) {
            LOG_ERROR("Failed to cancel schedule, error: %" LOG_PUBLIC "d, forcing reset", cancelRet);
            algoCa_->ForceReset();
            SetAlgoCaBeginResult(RESULT_TIMEOUT);
        } else if (scheduleInfo_.algoCaBeginResult.resultSem.Wait(RESULT_SEM_WAIT_TIMEOUT_MS) != SyncSemaphore::OK) {
            LOG_ERROR("Failed to wait for algo ca begin result after cancel, forcing reset");
            algoCa_->ForceReset();
            SetAlgoCaBeginResult(RESULT_TIMEOUT);
        }
    }

    {
        std::lock_guard<std::mutex> lock(scheduleMutex_);
        scheduleInfo_.frameworkTaEndParam.reason = scheduleInfo_.algoCaBeginResult.result;
        scheduleInfo_.frameworkTaEndParam.extraInfo = scheduleInfo_.algoCaBeginResult.extraInfo;
    }

    LOG_INFO("AlgoCaBegin end, scheduleId: %" LOG_PUBLIC PRIu64 ", algo ca result: %" LOG_PUBLIC "d",
             scheduleInfo_.scheduleId, ret);
    return ret;
}

void FrameworkCa::AlgoCaEnd()
{
    LOG_INFO("AlgoCaEnd start");
    if (scheduleInfo_.finishSem.Wait(FINISH_SEM_WAIT_TIMEOUT_MS) != SyncSemaphore::OK) {
        LOG_ERROR("Failed to wait for finish sem");
    }
    if (scheduleInfo_.scheduleCallback == nullptr) {
        LOG_ERROR("schedule callback is nullptr");
        return;
    }

    std::vector<uint8_t> out;
    if (auto ret = scheduleInfo_.scheduleCallback->algoCaEnd({}, out); ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to call algo ca end callback, error: %" LOG_PUBLIC "d", ret);
    }

    LOG_INFO("AlgoCaEnd end");
}

sptr<IExecutorCallback> FrameworkCa::SnapshotExecutorCallback()
{
    std::lock_guard<std::mutex> lock(scheduleMutex_);
    return scheduleInfo_.executorCallback;
}

void FrameworkCa::SetAlgoCaBeginResult(ResultCode result)
{
    std::lock_guard<std::mutex> lock(scheduleMutex_);
    scheduleInfo_.algoCaBeginResult.result = result;
    scheduleInfo_.algoCaBeginResult.extraInfo.clear();
}

bool FrameworkCa::IsCurrentSchedule(uint64_t generation)
{
    return scheduleGeneration_.load(std::memory_order_acquire) == generation;
}

bool FrameworkCa::IsScheduleStuckLocked(ScheduleStatus status)
{
    const auto now = std::chrono::steady_clock::now();
    const auto start = scheduleInfo_.phaseStartTime;
    if (start.time_since_epoch().count() == 0) {
        LOG_WARN("Schedule status %" LOG_PUBLIC "d has no start time, treat as stuck", static_cast<int>(status));
        return true;
    }

    const uint64_t elapsedMs =
        static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now - start).count());
    uint64_t timeoutMs = scheduleInfo_.timeoutMs;
    if (status == END) {
        timeoutMs = FINISH_SEM_WAIT_TIMEOUT_MS;
    } else if (timeoutMs == 0) {
        timeoutMs = FP_AUTH_TIMEOUT_MS;
    }
    const uint64_t limitMs = timeoutMs + STUCK_SCHEDULE_GRACE_MS;
    if (elapsedMs <= limitMs) {
        LOG_ERROR("Device is busy, status: %" LOG_PUBLIC "d, elapsed: %" LOG_PUBLIC PRIu64
                  " ms, limit: %" LOG_PUBLIC PRIu64 " ms", static_cast<int>(status), elapsedMs, limitMs);
        return false;
    }
    LOG_WARN("Schedule stuck, status: %" LOG_PUBLIC "d, elapsed: %" LOG_PUBLIC PRIu64
             " ms, limit: %" LOG_PUBLIC PRIu64 " ms", static_cast<int>(status), elapsedMs, limitMs);
    return true;
}

ResultCode FrameworkCa::BeginSchedule(ScheduleStatus target)
{
    std::unique_lock<std::mutex> lock(scheduleMutex_);
    ScheduleStatus expected = IDLE;
    if (scheduleInfo_.status.compare_exchange_strong(expected, target,
        std::memory_order_acq_rel, std::memory_order_acquire)) {
        scheduleInfo_.phaseStartTime = std::chrono::steady_clock::now();
        scheduleGeneration_.fetch_add(1, std::memory_order_acq_rel);
        return RESULT_SUCCESS;
    }

    if (!IsScheduleStuckLocked(expected)) {
        return RESULT_BUSY;
    }

    // ForceReset may block while cancelling the algorithm state machine, and that state machine
    // can call back into this class (which needs scheduleMutex_). Release the lock first.
    const uint64_t staleGeneration = scheduleGeneration_.load(std::memory_order_acquire);
    lock.unlock();
    LOG_WARN("Wedged schedule detected (status: %" LOG_PUBLIC "d), forcing reset", static_cast<int>(expected));
    if (algoCa_ != nullptr) {
        algoCa_->ForceReset();
    }
    lock.lock();
    if (scheduleGeneration_.load(std::memory_order_acquire) != staleGeneration) {
        LOG_WARN("Schedule was already recovered by another request");
        return RESULT_BUSY;
    }

    // Invalidate the stale worker before starting over, so its late callbacks are ignored.
    scheduleGeneration_.fetch_add(1, std::memory_order_acq_rel);
    scheduleInfo_.scheduleId = 0;
    scheduleInfo_.scheduleCallback = nullptr;
    scheduleInfo_.executorCallback = nullptr;
    scheduleInfo_.timeoutMs = 0;
    scheduleInfo_.finishSem.Clear();
    scheduleInfo_.algoCaBeginResult.resultSem.Clear();
    scheduleInfo_.status.store(IDLE, std::memory_order_release);

    // Wake a worker that is still blocked waiting for these semaphores; it will observe the
    // generation change and return without touching the new schedule.
    scheduleInfo_.finishSem.Post();
    scheduleInfo_.algoCaBeginResult.resultSem.Post();

    expected = IDLE;
    if (!scheduleInfo_.status.compare_exchange_strong(expected, target,
        std::memory_order_acq_rel, std::memory_order_acquire)) {
        LOG_ERROR("Device is still busy after reset, status: %" LOG_PUBLIC "d", static_cast<int>(expected));
        return RESULT_BUSY;
    }
    scheduleInfo_.phaseStartTime = std::chrono::steady_clock::now();
    scheduleGeneration_.fetch_add(1, std::memory_order_acq_rel);
    LOG_INFO("Wedged schedule recovered, new status: %" LOG_PUBLIC "d", static_cast<int>(target));
    return RESULT_SUCCESS;
}

void FrameworkCa::Schedule(uint64_t generation)
{
    ResultCode ret = RESULT_SUCCESS;
    bool isFrameworkTaBeginSuccess = false;
    bool isAlgoCaBeginSuccess = false;

    do {
        if (!IsCurrentSchedule(generation)) {
            LOG_WARN("Schedule generation %" LOG_PUBLIC PRIu64 " is stale, skip begin", generation);
            return;
        }
        if (ret = FrameworkTaBegin(); ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to call framework ta begin func, error: %" LOG_PUBLIC "d", ret);
            break;
        }
        isFrameworkTaBeginSuccess = true;
        if (!IsCurrentSchedule(generation)) {
            LOG_WARN("Schedule generation %" LOG_PUBLIC PRIu64 " is stale after ta begin, skip cleanup", generation);
            return;
        }

        LOG_INFO("Schedule: scheduleId = %" LOG_PUBLIC PRIu64 ", loop begin", scheduleInfo_.scheduleId);
        if (ret = AlgoCaBegin(); ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to call algo begin func, error: %" LOG_PUBLIC "d", ret);
            SetAlgoCaBeginResult(ret);
        } else {
            isAlgoCaBeginSuccess = true;
        }
    } while (false);

    {
        std::lock_guard<std::mutex> lock(scheduleMutex_);
        if (!IsCurrentSchedule(generation)) {
            LOG_WARN("Schedule generation %" LOG_PUBLIC PRIu64 " is stale, skip cleanup", generation);
            return;
        }
        scheduleInfo_.status.store(END, std::memory_order_release);
        scheduleInfo_.phaseStartTime = std::chrono::steady_clock::now();
    }

    if (isFrameworkTaBeginSuccess) {
        FrameworkTaEnd();
    }
    if (isAlgoCaBeginSuccess) {
        AlgoCaEnd();
    }

    ClearScheduleInfo(generation);
}

std::shared_ptr<FrameworkCa::ScheduleCallback> FrameworkCa::CreateScheduleCallback(ScheduleStatus status)
{
    auto callback = std::make_shared<ScheduleCallback>();
    switch (status) {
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
            LOG_ERROR("Unsupported schedule status: %" LOG_PUBLIC "d", static_cast<int>(status));
            return nullptr;
    }
    return callback;
}

void FrameworkCa::ClearScheduleInfo(uint64_t generation)
{
    std::lock_guard<std::mutex> lock(scheduleMutex_);
    if (!IsCurrentSchedule(generation)) {
        LOG_WARN("Schedule generation %" LOG_PUBLIC PRIu64 " is stale, skip clearing state", generation);
        return;
    }
    scheduleInfo_.scheduleCallback = nullptr;
    scheduleInfo_.executorCallback = nullptr;
    scheduleInfo_.finishSem.Clear();
    scheduleInfo_.algoCaBeginResult.resultSem.Clear();
    scheduleInfo_.algoCaBeginResult.result = RESULT_SUCCESS;
    if (!scheduleInfo_.algoCaBeginResult.extraInfo.empty()) {
        memset_s(scheduleInfo_.algoCaBeginResult.extraInfo.data(),
                 scheduleInfo_.algoCaBeginResult.extraInfo.size(), 0,
                 scheduleInfo_.algoCaBeginResult.extraInfo.size());
    }
    scheduleInfo_.algoCaBeginResult.extraInfo.clear();
    scheduleInfo_.timeoutMs = 0;
    scheduleInfo_.frameworkTaEndParam.reason = RESULT_SUCCESS;
    if (!scheduleInfo_.frameworkTaEndParam.extraInfo.empty()) {
        memset_s(scheduleInfo_.frameworkTaEndParam.extraInfo.data(),
                 scheduleInfo_.frameworkTaEndParam.extraInfo.size(), 0,
                 scheduleInfo_.frameworkTaEndParam.extraInfo.size());
    }
    scheduleInfo_.frameworkTaEndParam.extraInfo.clear();
    if (!scheduleInfo_.templateIdList.empty()) {
        memset_s(scheduleInfo_.templateIdList.data(),
                 scheduleInfo_.templateIdList.size() * sizeof(uint64_t), 0,
                 scheduleInfo_.templateIdList.size() * sizeof(uint64_t));
    }
    scheduleInfo_.templateIdList.clear();
    if (!scheduleInfo_.extraInfo.empty()) {
        memset_s(scheduleInfo_.extraInfo.data(), scheduleInfo_.extraInfo.size(), 0,
                 scheduleInfo_.extraInfo.size());
    }
    scheduleInfo_.extraInfo.clear();
    scheduleInfo_.endAfterFirstFail = false;
    scheduleInfo_.scheduleId = 0;
    scheduleInfo_.status.store(IDLE, std::memory_order_release);
}

ResultCode FrameworkCa::InvokeSaIllumination(bool turnOn)
{
    if (saCommandCallback_ == nullptr) {
        return RESULT_SUCCESS;
    }

    SaCommand command;
    command.id = turnOn ? SaCommandId::TURN_ON_SENSOR_ILLUMINATION : SaCommandId::TURN_OFF_SENSOR_ILLUMINATION;
    command.param.none = {};

    if (auto err = saCommandCallback_->OnSaCommands({command}); err != RESULT_SUCCESS) {
        LOG_ERROR("OnSaCommands failed, error: %" LOG_PUBLIC "d", err);
        return static_cast<ResultCode>(err);
    }
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::Callback::OnTip(uint64_t scheduleId, int32_t tip, const std::vector<uint8_t> &extraInfo)
{
    auto frameworkCa = frameworkCa_.lock();
    if (!frameworkCa) {
        LOG_ERROR("Failed to promote fingerprint framework CA");
        return RESULT_GENERAL_ERROR;
    }
    sptr<IExecutorCallback> executorCallback;
    {
        std::lock_guard<std::mutex> lock(frameworkCa->scheduleMutex_);
        if (frameworkCa->scheduleInfo_.status.load(std::memory_order_acquire) == IDLE) {
            LOG_ERROR("Failed to receive result, schedule is idle");
            return RESULT_GENERAL_ERROR;
        }
        if (scheduleId != frameworkCa->scheduleInfo_.scheduleId) {
            LOG_WARN("Ignore stale tip, scheduleId: %" LOG_PUBLIC PRIu64 ", expected: %" LOG_PUBLIC PRIu64,
                     scheduleId, frameworkCa->scheduleInfo_.scheduleId);
            return RESULT_BUSY;
        }

        if (frameworkCa->scheduleInfo_.executorCallback == nullptr) {
            LOG_ERROR("executor callback is nullptr");
            return RESULT_GENERAL_ERROR;
        }
        executorCallback = frameworkCa->scheduleInfo_.executorCallback;
    }

    if (auto err = executorCallback->OnTip(tip, extraInfo); err != RESULT_SUCCESS) {
        LOG_ERROR("Failed to notify callback, error: %" LOG_PUBLIC "d", err);
    }
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::Callback::OnResult(uint64_t scheduleId, int32_t result, const std::vector<uint8_t> &extraInfo)
{
    auto frameworkCa = frameworkCa_.lock();
    if (!frameworkCa) {
        LOG_ERROR("Failed to promote fingerprint framework ca");
        return RESULT_GENERAL_ERROR;
    }
    std::lock_guard<std::mutex> lock(frameworkCa->scheduleMutex_);
    if (frameworkCa->scheduleInfo_.status.load(std::memory_order_acquire) == IDLE) {
        LOG_ERROR("Failed to receive result, schedule is idle");
        return RESULT_GENERAL_ERROR;
    }
    if (scheduleId != frameworkCa->scheduleInfo_.scheduleId) {
        LOG_ERROR("Failed to receive result, schedule id not match");
        return RESULT_BUSY;
    }
    LOG_INFO("OnResult scheduleId: %" LOG_PUBLIC PRIu64 ", result: %" LOG_PUBLIC "d, extraInfo size: %" LOG_PUBLIC "zu",
             scheduleId, result, extraInfo.size());

    frameworkCa->scheduleInfo_.algoCaBeginResult.result = static_cast<ResultCode>(result);
    frameworkCa->scheduleInfo_.algoCaBeginResult.extraInfo = extraInfo;
    frameworkCa->scheduleInfo_.algoCaBeginResult.resultSem.Post();
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::Callback::OnFinish(uint64_t scheduleId, const std::vector<uint8_t> &extraInfo)
{
    auto frameworkCa = frameworkCa_.lock();
    if (!frameworkCa) {
        LOG_ERROR("Failed to promote fingerprint framework ca");
        return RESULT_GENERAL_ERROR;
    }

    std::lock_guard<std::mutex> lock(frameworkCa->scheduleMutex_);
    if (frameworkCa->scheduleInfo_.status.load(std::memory_order_acquire) == IDLE) {
        LOG_ERROR("Failed to receive result, schedule is idle");
        return RESULT_GENERAL_ERROR;
    }
    if (scheduleId != frameworkCa->scheduleInfo_.scheduleId) {
        LOG_WARN("Ignore stale finish, scheduleId: %" LOG_PUBLIC PRIu64 ", expected: %" LOG_PUBLIC PRIu64,
                 scheduleId, frameworkCa->scheduleInfo_.scheduleId);
        return RESULT_BUSY;
    }

    frameworkCa->scheduleInfo_.finishSem.Post();
    return RESULT_SUCCESS;
}

ResultCode FrameworkCa::Callback::SendCommand(uint32_t commandId, const std::vector<uint8_t> &in,
                                              std::vector<uint8_t> &out)
{
    ResultCode ret = RESULT_SUCCESS;
    auto frameworkCa = frameworkCa_.lock();
    if (!frameworkCa) {
        LOG_ERROR("Failed to promote fingerprint framework ca");
        return RESULT_GENERAL_ERROR;
    }
    ret = frameworkCa->SendCommand(commandId, in, out);

    return ret;
}

} // namespace OHOS::HDI::FingerprintAuth
