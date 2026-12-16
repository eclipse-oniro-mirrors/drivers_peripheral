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

#include <chrono>
#include <cinttypes>
#include <optional>
#include <string>
#include <unordered_map>
#include <unistd.h>
#include <vector>

#include "algo_ca.h"
#include "common_define.h"
#include "fingerprint_config.h"
#include "fingerprint_log.h"
#include "serialization.h"

namespace OHOS::HDI::FingerprintAuth {

namespace {
    enum {
        S_TEST_DEVICE,
        S_DETECT_FINGER,
        S_PROCESS,
        S_WAIT_FINGER_UP,
        S_ON_RESULT
    };

    enum {
        E_TEST_DEVICE,
        E_DETECT_FINGER,
        E_PROCESS,
        E_WAIT_FINGER_UP,
        E_ON_RESULT
    };

    // Configuration constants from fingerprint_config.h.
    constexpr uint32_t MAX_RETRIES = FP_ALGO_MAX_RETRIES;
    constexpr uint32_t RETRY_INTERVAL_US = FP_ALGO_RETRY_INTERVAL_US;

    constexpr uint64_t ENROLL_TIMEOUT_MS = FP_ENROLL_TIMEOUT_MS;
    constexpr uint64_t AUTH_TIMEOUT_MS = FP_AUTH_TIMEOUT_MS;
    constexpr uint64_t IDENTIFY_TIMEOUT_MS = FP_IDENTIFY_TIMEOUT_MS;

    uint64_t NowMs()
    {
        return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
    }
}

AlgoCa::AlgoCa()
{
    scheduleInfo_.status.store(IDLE, std::memory_order_release);
}

ResultCode AlgoCa::Init(FrameworkCaCallback *callback, InitParam &outParam,
    [[maybe_unused]] const std::vector<uint8_t> &in, [[maybe_unused]] std::vector<uint8_t> &out)
{
    LOG_INFO("AlgoCa: Init start");
    if (callback == nullptr) {
        LOG_ERROR("api is nullptr");
        return RESULT_BAD_PARAM;
    }

    frameworkCaCallback_ = callback;
    executor_ = IExecutor::Create(callback);
    if (executor_ == nullptr) {
        LOG_ERROR("Failed to create executor (sensor plugin not found)");
        frameworkCaCallback_ = nullptr;
        return RESULT_GENERAL_ERROR;
    }

    outParam.enrollTimeoutMs = ENROLL_TIMEOUT_MS;
    outParam.authTimeoutMs = AUTH_TIMEOUT_MS;
    outParam.identifyTimeoutMs = IDENTIFY_TIMEOUT_MS;

    LOG_INFO("AlgoCa: Init end");
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::Destroy([[maybe_unused]] const std::vector<uint8_t> &in,
    [[maybe_unused]] std::vector<uint8_t> &out)
{
    LOG_INFO("destroy");
    if (scheduleInfo_.stateMachine != nullptr && scheduleInfo_.stateMachine->IsRunning()) {
        // Cancel is asynchronous; the state machine may still invoke callbacks
        // (OnResultAction, HandleProcessResult, etc.) after this call returns.
        // frameworkCaCallback_ null checks in those handlers guard against use-after-free.
        LOG_ERROR("state machine is still running, cancelling before destroy");
        scheduleInfo_.stateMachine->Cancel(RESULT_CANCELED);
    }
    scheduleInfo_.stateMachine.reset();
    scheduleInfo_.status.store(IDLE, std::memory_order_release);
    frameworkCaCallback_ = nullptr;
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::BeginEnroll(
    uint64_t scheduleId, [[maybe_unused]] EnrollParam &param, [[maybe_unused]] const std::vector<uint8_t> &in,
    [[maybe_unused]] std::vector<uint8_t> &out)
{
    LOG_DEBUG("BeginEnroll: scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
    ScheduleStatus expectedStatus = IDLE;
    ScheduleStatus desiredStatus = ENROLLING;

    if (!scheduleInfo_.status.compare_exchange_strong(expectedStatus, desiredStatus)) {
        LOG_ERROR("schedule is not idle, scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
        return RESULT_BUSY;
    }
    LOG_DEBUG("BeginEnroll: scheduleId = %" LOG_PUBLIC PRIu64 ", StartSchedule.", scheduleId);
    return StartSchedule(scheduleId);
}

ResultCode AlgoCa::EndEnroll(uint64_t scheduleId, [[maybe_unused]] const std::vector<uint8_t> &in,
    [[maybe_unused]] std::vector<uint8_t> &out)
{
    LOG_DEBUG("EndEnroll, stop scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
    return StopSchedule(scheduleId);
}

ResultCode AlgoCa::BeginAuth(uint64_t scheduleId, [[maybe_unused]] AuthParam &param,
    const std::vector<uint8_t> &in, [[maybe_unused]] std::vector<uint8_t> &out)
{
    LOG_DEBUG("beginAuth, scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
    ScheduleStatus expectedStatus = IDLE;
    ScheduleStatus desiredStatus = AUTHENTICATING;
    if (!scheduleInfo_.status.compare_exchange_strong(expectedStatus, desiredStatus)) {
        LOG_ERROR("schedule is not idle, scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
        return RESULT_BUSY;
    }

    scheduleInfo_.endAfterFirstFail = !in.empty() && DeserializeUint8(in.data()) != 0;
    return StartSchedule(scheduleId);
}

ResultCode AlgoCa::EndAuth(uint64_t scheduleId, [[maybe_unused]] const std::vector<uint8_t> &in,
    [[maybe_unused]] std::vector<uint8_t> &out)
{
    LOG_DEBUG("endAuth, stop scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
    return StopSchedule(scheduleId);
}

ResultCode AlgoCa::BeginIdentify(uint64_t scheduleId, [[maybe_unused]] const std::vector<uint8_t> &in,
    [[maybe_unused]] std::vector<uint8_t> &out)
{
    LOG_DEBUG("beginIdentify enter, scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
    ScheduleStatus expectedStatus = IDLE;
    ScheduleStatus desiredStatus = IDENTIFYING;
    if (!scheduleInfo_.status.compare_exchange_strong(expectedStatus, desiredStatus)) {
        LOG_ERROR("schedule is not idle, scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
        return RESULT_BUSY;
    }

    return StartSchedule(scheduleId);
}

ResultCode AlgoCa::EndIdentify(uint64_t scheduleId, [[maybe_unused]] const std::vector<uint8_t> &in,
    [[maybe_unused]] std::vector<uint8_t> &out)
{
    return StopSchedule(scheduleId);
}

ResultCode AlgoCa::Cancel(uint64_t scheduleId, ResultCode reason, [[maybe_unused]] const std::vector<uint8_t> &in,
    [[maybe_unused]] std::vector<uint8_t> &out)
{
    LOG_DEBUG("cancel start");
    if (scheduleInfo_.status.load(std::memory_order_acquire) == END) {
        LOG_ERROR("already end state, scheduleId = %" LOG_PUBLIC PRIu64 ", can't cancel", scheduleId);
        return RESULT_BUSY;
    }
    if (scheduleInfo_.status.load(std::memory_order_acquire) == IDLE) {
        LOG_INFO("schedule is idle, scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
        return RESULT_SUCCESS;
    }

    std::shared_ptr<StateMachine> stateMachine;
    {
        std::lock_guard<std::mutex> lock(scheduleInfoMutex_);
        if (scheduleInfo_.stateMachine == nullptr || !scheduleInfo_.stateMachine->IsRunning()) {
            LOG_ERROR("state machine is not running, scheduleId is %" LOG_PUBLIC PRIu64, scheduleInfo_.scheduleId);
            return RESULT_GENERAL_ERROR;
        }
        stateMachine = scheduleInfo_.stateMachine;
    }
    stateMachine->Cancel(reason);

    LOG_DEBUG("cancel end");
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::BeginUpgradeTemplate([[maybe_unused]] uint64_t scheduleId,
    [[maybe_unused]] const std::vector<uint64_t> &templateIdList,
    [[maybe_unused]] const std::vector<uint8_t> &in, [[maybe_unused]] std::vector<uint8_t> &out)
{
    LOG_ERROR("BeginUpgradeTemplate is not supported");

    return RESULT_OPERATION_NOT_SUPPORT;
}

ResultCode AlgoCa::EndUpgradeTemplate([[maybe_unused]] uint64_t scheduleId,
    [[maybe_unused]] const std::vector<uint8_t> &in,
    [[maybe_unused]] std::vector<uint8_t> &out)
{
    return RESULT_OPERATION_NOT_SUPPORT;
}

ResultCode AlgoCa::InitAlgo([[maybe_unused]] const std::vector<uint8_t> &in, [[maybe_unused]] std::vector<uint8_t> &out)
{
    LOG_DEBUG("InitAlgo");
    if (executor_ == nullptr) {
        LOG_ERROR("executor_ is null");
        return RESULT_NEED_INIT;
    }

    ResultCode ret = executor_->Init();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("executor init failed, ret=%" LOG_PUBLIC "d", ret);
        return ret;
    }

    return RESULT_SUCCESS;
}

ResultCode AlgoCa::DestroyAlgo([[maybe_unused]] const std::vector<uint8_t> &in,
    [[maybe_unused]] std::vector<uint8_t> &out)
{
    if (executor_ == nullptr) {
        return RESULT_SUCCESS;
    }
    executor_->Release();
    return RESULT_SUCCESS;
}

void AlgoCa::AppendFormatsJson(std::string &json,
    const std::vector<IFingerprintSensorAdapter::ImageFormat> &formats)
{
    for (size_t i = 0; i < formats.size(); ++i) {
        if (i > 0) {
            json.append(",");
        }
        json.append("{\"width\":")
            .append(std::to_string(formats[i].width))
            .append(",\"height\":")
            .append(std::to_string(formats[i].height))
            .append("}");
    }
}

ResultCode AlgoCa::GetSensorInfo(std::string &outSensorInfo)
{
    if (executor_ == nullptr) {
        LOG_ERROR("executor is unavailable");
        outSensorInfo.clear();
        return RESULT_GENERAL_ERROR;
    }

    auto formats = executor_->GetModuleInfo();
    SensorCapabilities caps = executor_->GetCapabilities();
    outSensorInfo = "{\"formats\":[";
    AppendFormatsJson(outSensorInfo, formats);
    outSensorInfo.append("],");
    outSensorInfo.append("\"vendor\":\"").append(executor_->GetVendorName()).append("\",");
    outSensorInfo.append("\"model\":\"").append(executor_->GetModelName()).append("\",");
    // Settings' isFingerPrintSupport() requires the sensorType string.
    outSensorInfo.append("\"sensorType\":\"OUT_OF_SCREEN_SENSOR\",");
    outSensorInfo.append("\"type\":").append(std::to_string(static_cast<uint32_t>(caps.type))).append(",");
    outSensorInfo.append("\"capabilities\":").append(std::to_string(caps.capabilityBits)).append("}");
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::GetEnrollmentProgress(std::string &outEnrollmentProgress)
{
    std::lock_guard<std::mutex> lock(scheduleInfoMutex_);
    outEnrollmentProgress = scheduleInfo_.enrollmentProgress;
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::SetCachedTemplates([[maybe_unused]] const std::vector<uint64_t> &cachedTemplateIdList)
{
    /*
     * Intentionally empty on REE AlgCA. Template cache is managed in TEE via
     * FwkCA -> FwkTA -> AlgTA (GET_PARAM / SET_CACHED_TEMPLATES).
     */
    LOG_INFO("Set cached templates on AlgCA is intentionally no-op");
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::SendCommand(uint32_t commandId, [[maybe_unused]] const std::vector<uint8_t> &in,
    [[maybe_unused]] std::vector<uint8_t> &out)
{
    LOG_INFO("SendCommand commandId: %" LOG_PUBLIC "d", commandId);
    switch (commandId) {
        case ALGO_CA_CMD_FINISH:
            LOG_DEBUG("enter finish command");
            return OnFinishCommand(in, out);
        default:
            LOG_ERROR("unsupported commandId %" LOG_PUBLIC "d", commandId);
            break;
    }

    return RESULT_OPERATION_NOT_SUPPORT;
}

ResultCode AlgoCa::SendGetParamCmd()
{
    if (frameworkCaCallback_ == nullptr) {
        LOG_ERROR("frameworkCaCallback_ is null");
        return RESULT_GENERAL_ERROR;
    }
    std::vector<uint8_t> in;
    SerializeUint64(scheduleInfo_.scheduleId, in);
    int32_t scheduleStatus = scheduleInfo_.status.load(std::memory_order_relaxed);
    SerializeUint32(static_cast<uint32_t>(scheduleStatus), in);

    std::vector<uint8_t> out;
    return frameworkCaCallback_->sendCommand(ALGO_TA_CMD_GET_PARAM, in, out);
}

void AlgoCa::CheckDeviceConnect(std::shared_ptr<StateMachine::Context> context)
{
    LOG_INFO("CheckDeviceConnect ++");
    if (executor_ == nullptr) {
        LOG_ERROR("executor_ is null");
        context->result = RESULT_NEED_INIT;
        context->event = E_ON_RESULT;
        return;
    }
    ResultCode ret = executor_->TestConnect();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Test device connect failed, re-init");
        context->result = RESULT_NEED_INIT;
        context->event = E_ON_RESULT;
        LOG_ERROR("CheckDeviceConnect --");
        return;
    }
    context->result = RESULT_SUCCESS;
    context->event = E_TEST_DEVICE;
    LOG_INFO("CheckDeviceConnect --");
}

ResultCode AlgoCa::TryDetectFinger(bool &detected, bool &canceled)
{
    canceled = false;
    detectLoops_.fetch_add(1, std::memory_order_relaxed);
    uint64_t loopStart = NowMs();
    for (uint32_t i = 0; i < MAX_RETRIES; ++i) {
        if (scheduleInfo_.stateMachine != nullptr && !scheduleInfo_.stateMachine->IsRunning()) {
            LOG_INFO("State machine stopped, aborting finger detection");
            canceled = true;
            return RESULT_CANCELED;
        }
        uint64_t t0 = NowMs();
        ResultCode ret = executor_->DetectFinger(detected);
        uint64_t dt = NowMs() - t0;
        detectPolls_.fetch_add(1, std::memory_order_relaxed);
        if (dt >= 100) {
            LOG_INFO("TRY_DETECT poll=%" LOG_PUBLIC "u dt=%" LOG_PUBLIC PRIu64
                     "ms ret=%" LOG_PUBLIC "d detected=%" LOG_PUBLIC "d",
                     i + 1, dt, ret, static_cast<int>(detected));
        }
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Finger detection failed, ret=%" LOG_PUBLIC "d", ret);
            return ret;
        }
        if (detected) {
            LOG_INFO("TRY_DETECT detected poll=%" LOG_PUBLIC "u total=%" LOG_PUBLIC PRIu64
                     "ms loops=%" LOG_PUBLIC "u", i + 1, NowMs() - loopStart,
                     detectLoops_.load(std::memory_order_relaxed));
            return RESULT_SUCCESS;
        }
        if (i < MAX_RETRIES - 1) {
            usleep(RETRY_INTERVAL_US);
        }
    }
    LOG_INFO("TRY_DETECT no-finger polls=%" LOG_PUBLIC "u total=%" LOG_PUBLIC PRIu64
             "ms loops=%" LOG_PUBLIC "u", MAX_RETRIES, NowMs() - loopStart,
             detectLoops_.load(std::memory_order_relaxed));
    return RESULT_SUCCESS;
}

void AlgoCa::HandleFingerDetected(std::shared_ptr<StateMachine::Context> context)
{
    bool dirty = false;
    SensorCapabilities caps = executor_->GetCapabilities();
    if (HasCapability(caps, SensorCapability::CAP_DIRTY_DETECT) &&
        executor_->DetectDirty(dirty) == RESULT_SUCCESS && dirty) {
        LOG_INFO("Finger detected but sensor dirty");
        context->event = E_DETECT_FINGER;
        if (frameworkCaCallback_ != nullptr) {
            frameworkCaCallback_->onTip(context->scheduleId, FINGERPRINT_TIP_IMAGER_DIRTY, {});
        }
        return;
    }
    LOG_INFO("Finger detected, triggering image acquisition");
    context->event = E_PROCESS;
    std::vector<uint8_t> extraInfo;
    const std::string jsonStr = "{\"isInSensorArea\":true}";
    extraInfo.assign(jsonStr.begin(), jsonStr.end());
    if (frameworkCaCallback_ != nullptr) {
        frameworkCaCallback_->onTip(context->scheduleId, FINGERPRINT_TIP_FINGER_DOWN, extraInfo);
    }
}

void AlgoCa::DetectFingerAction(std::shared_ptr<StateMachine::Context> context)
{
    LOG_INFO("Detecting finger action start++");
    context->data.clear();

    bool detected = false;
    bool canceled = false;
    ResultCode ret = TryDetectFinger(detected, canceled);
    if (canceled) {
        context->event = E_ON_RESULT;
        context->result = RESULT_CANCELED;
        return;
    }
    if (ret != RESULT_SUCCESS) {
        context->event = E_ON_RESULT;
        context->result = ret;
        return;
    }
    context->result = ret;
    if (!detected) {
        LOG_ERROR("No finger detected");
        context->event = E_DETECT_FINGER;
        if (frameworkCaCallback_ != nullptr) {
            frameworkCaCallback_->onTip(context->scheduleId, FINGERPRINT_TIP_FINGER_UP, {});
        }
    } else {
        HandleFingerDetected(context);
    }
    LOG_INFO("DetectFingerAction end --");
}

void AlgoCa::WaitFingerUpAction(std::shared_ptr<StateMachine::Context> context)
{
    if (executor_ == nullptr) {
        context->result = RESULT_NEED_INIT;
        context->event = E_ON_RESULT;
        return;
    }

    bool detected = false;
    ResultCode ret = executor_->DetectFinger(detected);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("WaitFingerUp: DetectFinger failed, ret=%" LOG_PUBLIC "d", ret);
        context->result = ret;
        context->event = E_ON_RESULT;
        return;
    }
    if (!detected) {
        /* Require two consecutive absent polls to ignore sensor glitches. */
        context->retryCount++;
        if (context->retryCount >= 2) {
            LOG_INFO("WaitFingerUp: finger lifted, ready for next press");
            context->retryCount = 0;
            context->event = E_DETECT_FINGER;
            return;
        }
    } else {
        context->retryCount = 0;
    }
    usleep(RETRY_INTERVAL_US);
    context->event = E_WAIT_FINGER_UP;
    LOG_INFO("WaitFingerUp: waiting for finger lift, detected=%" LOG_PUBLIC "d", static_cast<int>(detected));
}

void AlgoCa::HandleProcessResult(std::shared_ptr<StateMachine::Context> context, ResultCode ret,
    const ProcessResult &rsp)
{
    LOG_INFO("Process: scheduleId = %" LOG_PUBLIC PRIu64 ", status = %" LOG_PUBLIC "d, ret = %" LOG_PUBLIC "d",
        context->scheduleId, context->scheduleStatus, ret);
    if (ret != RESULT_SUCCESS && ret != RESULT_ENROLL_PROGRESS &&
        ret != RESULT_FP_SINGLE_AUTH_RESULT) {
        processFails_.fetch_add(1, std::memory_order_relaxed);
    }

    if (ret == RESULT_FP_SINGLE_AUTH_RESULT && !context->endAfterFirstFail) {
        /* A qualified frame was compared and failed: wait for a real finger
         * lift before capturing the next frame, so one hold only consumes
         * one failure attempt. */
        context->event = E_WAIT_FINGER_UP;
    } else if (ret == RESULT_ALREADY_ENROLLED || ret == RESULT_ENROLL_PROGRESS || ret == RESULT_FP_INSUFFICIENT ||
        ret == RESULT_FP_SINGLE_AUTH_RESULT) {
        if (ret == RESULT_FP_SINGLE_AUTH_RESULT && context->endAfterFirstFail) {
            context->event = E_ON_RESULT;
            context->result = RESULT_COMPARE_FAIL;
        } else {
            context->event = E_DETECT_FINGER;
        }
    } else {
        context->event = E_ON_RESULT;
    }

    if (ret == RESULT_ENROLL_PROGRESS && !rsp.out.empty()) {
        std::lock_guard<std::mutex> lock(scheduleInfoMutex_);
        scheduleInfo_.enrollmentProgress.assign(rsp.out.begin(), rsp.out.end());
    }

    context->data = rsp.out;

    if (auto tipCodeOption = ConvertTipCode(ret); tipCodeOption.has_value()) {
        if (frameworkCaCallback_ != nullptr) {
            ResultCode tipRet = frameworkCaCallback_->onTip(context->scheduleId, tipCodeOption.value(), rsp.out);
            if (tipRet != RESULT_SUCCESS) {
                LOG_ERROR("onTip failed, ret = %" LOG_PUBLIC "d", tipRet);
            }
        }
    }
    if (!(ret == RESULT_FP_SINGLE_AUTH_RESULT && context->endAfterFirstFail)) {
        context->result = ret;
    }
    if (ret != RESULT_SUCCESS && ret != RESULT_ENROLL_PROGRESS) {
        LOG_ERROR("Process failed, ret = %" LOG_PUBLIC "d", ret);
    }
}

void AlgoCa::ProcessAction(std::shared_ptr<StateMachine::Context> context)
{
    LOG_INFO("ProcessAction start");

    if (executor_ == nullptr) {
        LOG_ERROR("executor_ is null");
        context->event = E_ON_RESULT;
        context->result = RESULT_NEED_INIT;
        return;
    }

    SensorCapabilities caps = executor_->GetCapabilities();
    bool needIllumination = HasCapability(caps, SensorCapability::CAP_ILLUMINATION);
    if (needIllumination) {
        (void)executor_->SetIllumination(true);
    }

    ProcessRequest req;
    req.scheduleId = context->scheduleId;
    req.mode = static_cast<ScheduleStatus>(context->scheduleStatus);
    ProcessResult rsp;
    uint64_t processStart = NowMs();
    ResultCode ret = executor_->Process(req, rsp);
    uint64_t processDt = NowMs() - processStart;
    captureAttempts_.fetch_add(1, std::memory_order_relaxed);
    if (ret != RESULT_SUCCESS && ret != RESULT_ENROLL_PROGRESS &&
        ret != RESULT_FP_SINGLE_AUTH_RESULT) {
        captureFails_.fetch_add(1, std::memory_order_relaxed);
    }
    LOG_INFO("PROCESS ret=%" LOG_PUBLIC "d dt=%" LOG_PUBLIC PRIu64
             "ms attempts=%" LOG_PUBLIC "u fails=%" LOG_PUBLIC "u",
             ret, processDt, captureAttempts_.load(std::memory_order_relaxed),
             captureFails_.load(std::memory_order_relaxed));

    if (needIllumination) {
        (void)executor_->SetIllumination(false);
    }

    context->data.clear();
    if (ret == RESULT_BUSY) {
        context->result = ret;
        context->event = E_DETECT_FINGER;
        return;
    }

    /* Retry transient capture failures (e.g. UART read timeout, sensor glitch)
     * instead of terminating the entire enrollment on a single blip. */
    if (IsTransientCaptureError(ret) && context->retryCount < MAX_CAPTURE_RETRIES) {
        context->retryCount++;
        LOG_WARN("Capture failed (ret=%" LOG_PUBLIC "d), retrying %u/%u",
            ret, context->retryCount, MAX_CAPTURE_RETRIES);
        context->event = E_DETECT_FINGER;
        return;
    }

    /* Reset retry counter on any non-transient result so the limit
     * applies per-finger-press, not across the entire enrollment session. */
    context->retryCount = 0;
    HandleProcessResult(context, ret, rsp);
    LOG_INFO("ProcessAction end");
}

void AlgoCa::OnResultAction(std::shared_ptr<StateMachine::Context> context)
{
    LOG_INFO("OnResult: scheduleId = %" LOG_PUBLIC PRIu64 ", result = %" LOG_PUBLIC "d",
        context->scheduleId, context->result);
    LOG_INFO("SESSION detectLoops=%" LOG_PUBLIC "u detectPolls=%" LOG_PUBLIC "u captures=%"
             LOG_PUBLIC "u captureFails=%" LOG_PUBLIC "u processFails=%" LOG_PUBLIC "u",
             detectLoops_.load(std::memory_order_relaxed),
             detectPolls_.load(std::memory_order_relaxed),
             captureAttempts_.load(std::memory_order_relaxed),
             captureFails_.load(std::memory_order_relaxed),
             processFails_.load(std::memory_order_relaxed));
    {
        std::lock_guard<std::mutex> lock(scheduleInfoMutex_);
        if (scheduleInfo_.scheduleId == context->scheduleId) {
            scheduleInfo_.status.store(END, std::memory_order_release);
        } else {
            LOG_WARN("Ignore stale OnResult, scheduleId: %" LOG_PUBLIC PRIu64
                     ", current: %" LOG_PUBLIC PRIu64, context->scheduleId, scheduleInfo_.scheduleId);
        }
    }
    context->finished = true;

    if (frameworkCaCallback_ == nullptr) {
        LOG_ERROR("frameworkCaCallback_ is null, state machine may be shutting down");
        return;
    }
    auto ret = frameworkCaCallback_->onResult(context->scheduleId, context->result, context->data);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("onResult failed, ret = %" LOG_PUBLIC "d", ret);
    }
}

std::shared_ptr<StateMachine> AlgoCa::CreateSchedulerStateMachine()
{
    auto stateMachine = StateMachine::Create(S_TEST_DEVICE);

    auto ok = stateMachine->MakeTransition(S_TEST_DEVICE, E_TEST_DEVICE, S_DETECT_FINGER)
        ->MakeTransition(S_DETECT_FINGER, E_PROCESS, S_PROCESS)
        ->MakeTransition(S_PROCESS, E_WAIT_FINGER_UP, S_WAIT_FINGER_UP)
        ->MakeTransition(S_WAIT_FINGER_UP, E_WAIT_FINGER_UP, S_WAIT_FINGER_UP)
        ->MakeTransition(S_WAIT_FINGER_UP, E_DETECT_FINGER, S_DETECT_FINGER)
        ->MakeTransition({S_TEST_DEVICE, S_DETECT_FINGER, S_PROCESS}, E_DETECT_FINGER, S_DETECT_FINGER)
        ->MakeTransition({S_TEST_DEVICE, S_DETECT_FINGER, S_PROCESS, S_WAIT_FINGER_UP}, E_ON_RESULT, S_ON_RESULT)
        ->MakeOnState(S_TEST_DEVICE, [this](std::shared_ptr<StateMachine::Context> context) {
            CheckDeviceConnect(context);
        })
        ->MakeOnState(S_DETECT_FINGER, [this](std::shared_ptr<StateMachine::Context> context) {
            DetectFingerAction(context);
        })
        ->MakeOnState(S_WAIT_FINGER_UP, [this](std::shared_ptr<StateMachine::Context> context) {
            WaitFingerUpAction(context);
        })
        ->MakeOnState(S_PROCESS, [this](std::shared_ptr<StateMachine::Context> context) {
            ProcessAction(context);
        })
        ->MakeOnState(S_ON_RESULT, [this](std::shared_ptr<StateMachine::Context> context) {
            OnResultAction(context);
        })
        ->MakeCancelTransition({S_TEST_DEVICE, S_DETECT_FINGER, S_PROCESS, S_WAIT_FINGER_UP}, S_ON_RESULT)
        ->Commit();
    if (!ok) {
        LOG_ERROR("StateMachine commit failed");
        return nullptr;
    }
    return stateMachine;
}

ResultCode AlgoCa::StartSchedule(uint64_t scheduleId)
{
    LOG_DEBUG("AlgoCa: StartSchedule ++");
    detectLoops_.store(0, std::memory_order_release);
    detectPolls_.store(0, std::memory_order_release);
    captureAttempts_.store(0, std::memory_order_release);
    captureFails_.store(0, std::memory_order_release);
    processFails_.store(0, std::memory_order_release);
    auto stateMachine = CreateSchedulerStateMachine();
    if (stateMachine == nullptr) {
        LOG_ERROR("create state machine failed, scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
        scheduleInfo_.status.store(IDLE, std::memory_order_release);
        return RESULT_GENERAL_ERROR;
    }
    stateMachine->SetScheduleContext(scheduleId,
        static_cast<uint32_t>(scheduleInfo_.status.load(std::memory_order_relaxed)),
        scheduleInfo_.endAfterFirstFail);
    {
        std::lock_guard<std::mutex> lock(scheduleInfoMutex_);
        scheduleInfo_.scheduleId = scheduleId;
        scheduleInfo_.stateMachine = stateMachine;
    }

    auto ret = SendGetParamCmd();
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("send get param cmd to algo ta failed, ret = %" LOG_PUBLIC "d, scheduleId = %" LOG_PUBLIC PRIu64,
            ret, scheduleId);
        {
            std::lock_guard<std::mutex> lock(scheduleInfoMutex_);
            scheduleInfo_.stateMachine.reset();
        }
        scheduleInfo_.status.store(IDLE, std::memory_order_release);
        return ret;
    }

    stateMachine->Schedule();

    LOG_DEBUG("AlgoCa: StartSchedule --");
    return RESULT_SUCCESS;
}

ResultCode AlgoCa::StopSchedule(uint64_t scheduleId)
{
    uint64_t currentScheduleId = 0;
    {
        std::lock_guard<std::mutex> lock(scheduleInfoMutex_);
        currentScheduleId = scheduleInfo_.scheduleId;
    }
    if (currentScheduleId != scheduleId) {
        LOG_ERROR("scheduleId is not match, scheduleId = %" LOG_PUBLIC PRIu64, scheduleId);
        return RESULT_BUSY;
    }

    if (scheduleInfo_.status.load(std::memory_order_acquire) != END) {
        LOG_ERROR("schedule is not end state, cannot stop");
        return RESULT_BUSY;
    }

    {
        std::lock_guard<std::mutex> lock(scheduleInfoMutex_);
        scheduleInfo_.stateMachine.reset();
        scheduleInfo_.enrollmentProgress.clear();
        scheduleInfo_.endAfterFirstFail = false;
    }
    scheduleInfo_.status.store(IDLE, std::memory_order_release);

    return RESULT_SUCCESS;
}

void AlgoCa::ForceReset()
{
    LOG_WARN("ForceReset: forcing schedule state to IDLE for cleanup");
    std::shared_ptr<StateMachine> stateMachine;
    {
        std::lock_guard<std::mutex> lock(scheduleInfoMutex_);
        stateMachine = scheduleInfo_.stateMachine;
        scheduleInfo_.stateMachine.reset();
        scheduleInfo_.enrollmentProgress.clear();
        scheduleInfo_.endAfterFirstFail = false;
        /* The stuck schedule is discarded here, so return to IDLE immediately.
         * A later End* call from the stale worker is rejected harmlessly by StopSchedule. */
        scheduleInfo_.status.store(IDLE, std::memory_order_release);
    }
    if (stateMachine != nullptr && stateMachine->IsRunning()) {
        stateMachine->Cancel(RESULT_CANCELED);
    }
}

bool AlgoCa::IsTransientCaptureError(ResultCode code)
{
    switch (code) {
        case RESULT_BAD_READ:
        case RESULT_BAD_WRITE:
        case RESULT_BAD_PARAM:
        case RESULT_GENERAL_ERROR:
            return true;
        default:
            return false;
    }
}

ResultCode AlgoCa::OnFinishCommand([[maybe_unused]] const std::vector<uint8_t> &in,
    [[maybe_unused]] std::vector<uint8_t> &out)
{
    if (frameworkCaCallback_ == nullptr) {
        LOG_ERROR("frameworkCaCallback_ is null");
        return RESULT_GENERAL_ERROR;
    }
    auto ret = frameworkCaCallback_->onFinish(scheduleInfo_.scheduleId, {});
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("OnFinishCommand failed with ret = %" LOG_PUBLIC "d", ret);
    }
    return RESULT_SUCCESS;
}


std::optional<FingerprintTipCode> AlgoCa::ConvertTipCode(ResultCode code)
{
    static const std::unordered_map<ResultCode, FingerprintTipCode> fingerprintTipCodeMap = {
        { RESULT_FP_INSUFFICIENT, FINGERPRINT_TIP_INSUFFICIENT },
        { RESULT_ALREADY_ENROLLED, FINGERPRINT_TIP_FINGER_ALREADY_ENROLLED },
        { RESULT_ENROLL_PROGRESS, FINGERPRINT_TIP_ENROLL_PROGRESS },
        /* Standard single-auth-result tip (8): the fingerprint_auth SA maps it
         * to UserAuth::USER_AUTH_TIP_SINGLE_AUTH_RESULT (9999), which is the
         * only tip the user_auth framework parses. The vendor 10001
         * (SINGLE_PRESS_RESULT) was ignored and produced a wrong UI prompt. */
        { RESULT_FP_SINGLE_AUTH_RESULT, FINGERPRINT_TIP_SINGLE_AUTH_RESULT },
    };

    if (auto iter = fingerprintTipCodeMap.find(code); iter != fingerprintTipCodeMap.cend()) {
        return iter->second;
    }
    return std::nullopt;
}
} // namespace OHOS::HDI::FingerprintAuth

uint32_t GetVersion()
{
    return ALGO_CA_API_VERSION_V1;
}

AlgoCaApi *GetAlgoCaApi()
{
    static OHOS::HDI::FingerprintAuth::AlgoCa instance;
    return &instance;
}
