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

#ifndef FRAMEWORK_CA_H
#define FRAMEWORK_CA_H

#include <atomic>
#include <memory>
#include <string_view>
#include "common_define.h"
#include "algo_ca_api.h"
#include "iface_camera.h"
#include "iframework_ca.h"
#include "iframework_ta_proxy.h"
#include "sync_semaphore.h"
#include "task_queue.h"

namespace OHOS::HDI::FaceAuth {

class FrameworkCa : public IFrameworkCa, public std::enable_shared_from_this<FrameworkCa> {
public:
    FrameworkCa();
    ~FrameworkCa() override;

    ResultCode Init() override;
    ResultCode Destroy() override;
    ResultCode GetExecutorInfo(ExecutorInfo &executorInfo) override;
    ResultCode OnRegisterFinish(const std::vector<uint64_t> &templateIdList,
        const std::vector<uint8_t> &frameworkPublicKey, const std::vector<uint8_t> &extraInfo) override;
    ResultCode Enroll(uint64_t scheduleId, const std::vector<uint8_t> &extraInfo,
        const sptr<IExecutorCallback> &callbackObj) override;
    ResultCode Authenticate(uint64_t scheduleId, const std::vector<uint64_t> &templateIdList,
        const std::vector<uint8_t> &extraInfo, const sptr<IExecutorCallback> &callbackObj) override;
    ResultCode Identify(uint64_t scheduleId, const std::vector<uint8_t> &extraInfo,
        const sptr<IExecutorCallback> &callbackObj) override;
    ResultCode Delete(const std::vector<uint64_t> &templateIdList) override;
    ResultCode Cancel(uint64_t scheduleId) override;
    ResultCode SendCommand(uint32_t commandId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;
    ResultCode SetBufferProducer(const sptr<BufferProducerSequenceable> &bufferProducer) override;
    ResultCode SetCachedTemplates(const std::vector<uint64_t> &templateIdList) override;
    ResultCode RegisterSaCommandCallback(const sptr<ISaCommandCallback> &callbackObj) override;
    ResultCode GetProperty(const std::vector<uint64_t> &templateIdList,
        const std::vector<int32_t> &propertyTypes, Property &property) override;
    ResultCode SendMessage(uint64_t scheduleId, int32_t srcRole, const std::vector<uint8_t>& msg) override;

private:
    class Callback {
    public:
        static ResultCode OnTip(uint64_t scheduleId, int32_t tip, const std::vector<uint8_t> &extraInfo);
        static ResultCode OnResult(uint64_t scheduleId, int32_t result, const std::vector<uint8_t> &extraInfo);
        static ResultCode OnFinish(uint64_t scheduleId, const std::vector<uint8_t> &extraInfo);
        static ResultCode UpdateCameraSettings(const std::vector<uint8_t> &settings);
        static ResultCode SendCommandToCamera(int32_t cmdId, const std::vector<uint8_t> &data);
        static ResultCode SendCommand(uint32_t commandId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out);
        inline static std::weak_ptr<FrameworkCa> frameworkCa_;
    };

    class FaceCameraCallback : public IFaceCameraCallback {
    public:
        explicit FaceCameraCallback(std::weak_ptr<FrameworkCa> frameworkCa) : frameworkCa_(frameworkCa) {}
        void OnResult(uint64_t timestamp, const std::vector<uint8_t> &data) override;
        void OnError(ResultCode errCode) override;
    private:
        std::weak_ptr<FrameworkCa> frameworkCa_;
    };

    using AlgoCaBeginFunc = std::function<ResultCode(const std::vector<uint8_t> &, std::vector<uint8_t> &)>;
    using AlgoCaEndFunc = std::function<ResultCode(const std::vector<uint8_t> &, std::vector<uint8_t> &)>;
    using FrameworkTaBeginFunc = std::function<ResultCode(const std::vector<uint8_t> &, std::vector<uint8_t> &)>;
    using FrameworkTaEndFunc =  std::function<ResultCode(ResultCode, const std::vector<uint8_t> &,
        std::vector<uint8_t> &)>;
    struct ScheduleCallback {
        AlgoCaBeginFunc algoCaBegin;
        AlgoCaEndFunc algoCaEnd;
        FrameworkTaBeginFunc frameworkTaBegin;
        FrameworkTaEndFunc frameworkTaEnd;
    };

    struct AlgoCaBeginResult {
        ResultCode result;
        std::vector<uint8_t> extraInfo;
        SyncSemaphore resultSem;
    };

    struct FrameworkTaEndParam {
        ResultCode reason;
        std::vector<uint8_t> extraInfo;
    };

    struct ScheduleInfo {
        std::atomic<ScheduleState> state{IDLE};
        uint64_t scheduleId = 0;
        std::vector<uint64_t> templateIdList;
        std::vector<uint8_t> extraInfo;
        sptr<IExecutorCallback> executorCallback = nullptr;
        std::shared_ptr<ScheduleCallback> scheduleCallback = nullptr;
        uint64_t timeoutMs = 0;
        AlgoCaBeginResult algoCaBeginResult{RESULT_SUCCESS, {}, SyncSemaphore()};
        FrameworkTaEndParam frameworkTaEndParam{RESULT_SUCCESS, {}};
        SyncSemaphore finishSem;
        std::atomic_bool cancel_{false};
    };

    ResultCode LoadAlgoCa();
    ResultCode UnloadAlgoCa();
    ResultCode InitAlgoCa();
    ResultCode DestroyAlgoCa();
    ResultCode StartCameraCapture();
    ResultCode StopCameraCapture();
    ResultCode CreateAlgoCaCameraStreams();
    ResultCode CreateCameraStream(const sptr<IBufferProducer> &producer);

    void BuildEnrollScheduleCallback(std::shared_ptr<ScheduleCallback> &scheduleCallback);
    void BuildAuthScheduleCallback(std::shared_ptr<ScheduleCallback> &scheduleCallback);
    void BuildIdentifyScheduleCallback(std::shared_ptr<ScheduleCallback> &scheduleCallback);
    ResultCode FrameworkTaBegin();
    void FrameworkTaEnd();
    ResultCode AlgoCaBegin();
    void AlgoCaEnd();
    void Schedule();
    std::shared_ptr<ScheduleCallback> CreateScheduleCallback(ScheduleState state);
    void ClearScheduleInfo();
    std::vector <uint8_t> StringToVector(std::string_view str);
    void PromptEnrollProgress(uint32_t percentage);
    ResultCode EnsureInitialized();

    void *algCaHandle_ = nullptr;
    uint32_t algoCaVersion_ = 0;
    AlgoCaApi *algoCa_ = nullptr;
    FrameworkCaCallback frameworkCaCallback_;
    InitParam algoCaInitParam_;
    std::atomic_bool initialized_ = false;
    std::unique_ptr<IFrameworkTaProxy> frameworkTa_ = IFrameworkTaProxy::Create();
    ScheduleInfo scheduleInfo_;
    TaskQueue taskQueue_;
    bool frameworkTaAlreadyInitialized_ = false;

    std::shared_ptr<IFaceCamera> faceCamera_ = IFaceCamera::GetInstance();
    sptr<IBufferProducer> appPreviewProducer_;
    std::vector<int32_t> previewStreamIds_;
    int32_t previewCaptureId_ = IFaceCamera::INVALID_CAPTURER_ID;
    std::vector<int32_t> algoCaCameraStreamIds_;
    int32_t algoCaCameraCaptureId_ = IFaceCamera::INVALID_CAPTURER_ID;
    std::recursive_mutex cameraMutex_;

    sptr<ISaCommandCallback> saCommandCallback_;
};
} // namespace OHOS::HDI::FaceAuth
#endif /* FRAMEWORK_CA_H */
