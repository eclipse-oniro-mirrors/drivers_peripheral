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

#ifndef ALGO_CA_H
#define ALGO_CA_H

#include "iconsumer_surface.h"
#include "surface.h"
#include "ibuffer_consumer_listener.h"

#include <memory>
#include <atomic>
#include <optional>
#include <chrono>
#include <deque>
#include <thread>
#include <mutex>

#include "common_define.h"
#include "algo_ca_api.h"
#include "sync_semaphore.h"
#include "iface_algo_adapter.h"
#include "state_machine.h"

namespace OHOS::HDI::FaceAuth {

class AlgoCa : public AlgoCaApi {
public:
    AlgoCa();
    ~AlgoCa() override;

    ResultCode Init(FrameworkCaCallback *callback, InitParam &outParam, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) override;
    ResultCode Destroy(const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;

    ResultCode SetCameraAbility(const std::vector<uint8_t> &cameraAbility) override;
    ResultCode GetStreamInfos(std::vector<StreamInfo> &streamInfos) override;
    void SetPreviewProducer(const sptr<IBufferProducer> &producer) override;
    ResultCode GetCaptureSetting(OperationType operationType, uint8_t gnssMode,
        std::vector<uint8_t> &outCaptureSetting) override;
    int32_t OnCameraResult(uint64_t timestamp, const std::vector<uint8_t> &data) override;

    ResultCode BeginEnroll(uint64_t scheduleId, EnrollParam &param, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) override;
    ResultCode EndEnroll(uint64_t scheduleId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;

    ResultCode BeginAuth(uint64_t scheduleId, AuthParam &param, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) override;
    ResultCode EndAuth(uint64_t scheduleId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;

    ResultCode BeginIdentify(uint64_t scheduleId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;
    ResultCode EndIdentify(uint64_t scheduleId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;

    ResultCode BeginUpgradeTemplate(uint64_t scheduleId, const std::vector<uint64_t> &templateIdList,
        const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;
    ResultCode EndUpgradeTemplate(uint64_t scheduleId, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) override;

    ResultCode Cancel(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) override;

    ResultCode InitAlgo(const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;
    ResultCode DestroyAlgo(const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;

    ResultCode GetSensorInfo(std::string &outSensorInfo) override;
    ResultCode GetEnrollmentProgress(std::string &outEnrollmentProgress) override;

    ResultCode SetCachedTemplates(const std::vector<uint64_t> &cachedTemplateIdList) override;

    ResultCode SendCommand(uint32_t commandId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out) override;

private:
    class BufferConsumerListener : public IBufferConsumerListener {
    public:
        explicit BufferConsumerListener(AlgoCa *algoCa) : algoCa_(algoCa) {}
        void OnBufferAvailable() override;

    private:
        AlgoCa *algoCa_;
    };

    struct PendingBuffer {
        std::vector<uint8_t> data;
        uint32_t width = 0;
        uint32_t height = 0;
    };
    void OnImageBufferAvailable();

    struct ScheduleInfo {
        std::atomic<ScheduleState> state;
        uint64_t scheduleId;
        std::shared_ptr<StateMachine> stateMachine;
    };

    ResultCode SendGetParamCmd();

    ResultCode AcquireImage(int32_t &format, uint32_t &width, uint32_t &height, std::vector<uint8_t> &imageData);
    void AcquireImageAction(std::shared_ptr<StateMachine::Context> context);

    ResultCode CheckRotation(const IFaceAlgoAdapter::Image &image, FaceTipCode &faceTipCode, bool &isDone);
    ResultCode ComputeEnrollFeature(FaceTipCode &faceTipCode, bool &isDone);
    void ComputeFeatureAction(std::shared_ptr<StateMachine::Context> context);

    void SendFeatureAction(std::shared_ptr<StateMachine::Context> context);
    void OnResultAction(std::shared_ptr<StateMachine::Context> context);
    std::shared_ptr<StateMachine> CreateSchedulerStateMachine();

    ResultCode StartSchedule(uint64_t scheduleId);
    ResultCode StopSchedule(uint64_t scheduleId);

    std::optional<FaceTipCode> ConvertTipCode(IFaceAlgoAdapter::TipCode code);
    void SetEnrollProgress(uint32_t percentage, bool isOnTip = true);

    ResultCode OnFinishCommand(const std::vector<uint8_t> &in, std::vector<uint8_t> &out);
    ResultCode OnSetImageEncodeTypeCommand(const std::vector<uint8_t> &in, std::vector<uint8_t> &out);

    std::unique_ptr<IFaceAlgoAdapter, NoOpDeleter> faceAlgoAdapter_;
    std::shared_ptr<SyncSemaphore> imageBufferSem_ = std::make_shared<SyncSemaphore>();
    std::mutex bufferMutex_;
    std::deque<PendingBuffer> pendingBuffers_;
    std::chrono::steady_clock::time_point lastAlgoPushTime_{};
    void ConsumerLoop();
    void StartConsumerLoop();
    void StopConsumerLoop();
    void ForwardPreview(const std::vector<uint8_t> &rgba, uint32_t width, uint32_t height);
    void ForwardPreviewYuv(const uint8_t *src, size_t srcSize, uint32_t width, uint32_t height,
        uint32_t stride, int32_t format);
    void DrainPendingBuffers();
    std::thread consumerLoopThread_;
    std::atomic<bool> consumerRunning_ {false};
    ScheduleInfo scheduleInfo_;
    FrameworkCaCallback frameworkCaCallback_;

    sptr<Surface> consumerSurface_;
    sptr<IBufferConsumerListener> consumerListener_;
    uint64_t frameCount_ = 0;
    uint64_t previewReqFail_ = 0;
    uint64_t previewReqOk_ = 0;
    uint64_t previewMapFail_ = 0;
    uint64_t previewDiag_ = 0;
    uint64_t previewFlushFail_ = 0;
    uint64_t previewOk_ = 0;
    int32_t frameLogFormat_ = -1;
    uint32_t frameLogStride_ = 0;
    std::mutex previewMutex_;
    sptr<Surface> previewSurface_;
    uint64_t previewYuvDiag_ = 0;
    std::vector<StreamInfo> streamInfos_;

    IFaceAlgoAdapter::Image image_;
    bool getRotationDirectionFlag_ = false;
    std::vector<uint8_t> feature_;
    IFaceAlgoAdapter::RotationDirection expectRotationDirection_ = IFaceAlgoAdapter::RotationDirection::NONE;
    std::string enrollmentProgress_;
    ImageEncodeType imageEncodeType_ = IMAGE_ENCODE_TYPE_NULL;

    std::atomic_bool algoInitialized_ = false;
};
} // namespace OHOS::HDI::FaceAuth

using AlgoCaApi = OHOS::HDI::FaceAuth::AlgoCaApi;

#ifdef __cplusplus
extern "C" {
#endif
uint32_t GetVersion();
AlgoCaApi *GetAlgoCaApi();
#ifdef __cplusplus
}
#endif /* __cplusplus */
#endif /* ALGO_CA_H */

