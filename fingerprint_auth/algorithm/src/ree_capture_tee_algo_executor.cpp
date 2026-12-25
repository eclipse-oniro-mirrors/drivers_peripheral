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

#include "ree_capture_tee_algo_executor.h"

#include <chrono>
#include <cinttypes>

#include "fingerprint_log.h"
#include "serialization.h"

#ifdef FP_ALGO_SITE_REE
#include "ree_executor.h"
#endif

#ifdef FP_CAPTURE_SITE_TEE
#include "tee_executor.h"
#endif

#ifdef FP_MODULE_SITE
#include "module_executor.h"
#endif

namespace OHOS::HDI::FingerprintAuth {

namespace {
uint64_t NowMs()
{
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}
}

ReeCaptureTeeAlgoExecutor::ReeCaptureTeeAlgoExecutor(FrameworkCaCallback *callback)
    : sensor_(IFingerprintSensorAdapter::Create()), callback_(callback) {}

std::unique_ptr<IExecutor> IExecutor::Create(FrameworkCaCallback *callback)
{
#ifdef FP_MODULE_SITE
    LOG_INFO("Create ModuleExecutor (F4: module capture + module algo)");
    return std::make_unique<ModuleExecutor>(callback);
#elif defined(FP_ALGO_SITE_REE)
    LOG_INFO("Create ReeExecutor (F3: REE capture + REE algo)");
    return std::make_unique<ReeExecutor>(callback);
#elif defined(FP_CAPTURE_SITE_TEE)
    LOG_INFO("Create TeeExecutor (F2: TEE capture + TEE algo)");
    return std::make_unique<TeeExecutor>(callback);
#else
    LOG_INFO("Create ReeCaptureTeeAlgoExecutor (F1: REE capture + TEE algo)");
    return std::make_unique<ReeCaptureTeeAlgoExecutor>(callback);
#endif
}

ResultCode ReeCaptureTeeAlgoExecutor::Init()
{
    if (sensor_ == nullptr) {
        LOG_ERROR("sensor_ is null, sensor plugin not loaded");
        return RESULT_NEED_INIT;
    }
    return sensor_->Init();
}

void ReeCaptureTeeAlgoExecutor::Release()
{
    if (sensor_ == nullptr) {
        return;
    }
    sensor_->Release();
}

ResultCode ReeCaptureTeeAlgoExecutor::TestConnect()
{
    return sensor_->TestConnect();
}

ResultCode ReeCaptureTeeAlgoExecutor::DetectFinger(bool &detected)
{
    int32_t result = 0;
    ResultCode ret = sensor_->DetectFinger(result);
    detected = (result == 1);
    return ret;
}

ResultCode ReeCaptureTeeAlgoExecutor::DetectDirty(bool &dirty)
{
    return sensor_->DetectDirty(dirty);
}

ResultCode ReeCaptureTeeAlgoExecutor::Process(const ProcessRequest &req, ProcessResult &rsp)
{
    if (callback_ == nullptr) {
        LOG_ERROR("callback_ is null, not initialized");
        return RESULT_NEED_INIT;
    }
    if (sensor_ == nullptr) {
        LOG_ERROR("sensor_ is null, sensor plugin not loaded");
        return RESULT_NEED_INIT;
    }

#ifdef FP_SENSOR_DEFERRED_CONNECT
    /* Re-check hardware connection before capture; hardware may have been
     * absent at plugin load time. Try to (re-)initialize if disconnected. */
    ResultCode connectRet = sensor_->TestConnect();
    if (connectRet != RESULT_SUCCESS) {
        LOG_WARN("Sensor not connected (ret=%" LOG_PUBLIC "d), attempting re-init", connectRet);
        ResultCode initRet = sensor_->Init();
        if (initRet != RESULT_SUCCESS) {
            LOG_ERROR("Sensor re-init failed, ret=%" LOG_PUBLIC "d, aborting capture", initRet);
            return RESULT_NEED_INIT;
        }
    }
#endif

    SensorImage image;
    uint64_t capStart = NowMs();
    ResultCode ret = sensor_->CaptureImage(image);
    uint64_t capDt = NowMs() - capStart;
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("REE capture failed, ret=%" LOG_PUBLIC "d, dt=%" LOG_PUBLIC PRIu64 "ms",
                  ret, capDt);
        return ret;
    }
    std::vector<uint8_t> in;
    SerializeUint64(req.scheduleId, in);
    SerializeUint32(static_cast<uint32_t>(req.mode), in);
    SerializeUint32(image.width, in);
    SerializeUint32(image.height, in);
    SerializeUint32(static_cast<uint32_t>(image.format), in);
    SerializeUint32(image.bitsPerPixel, in);
    in.insert(in.cend(), image.data.begin(), image.data.end());
    uint64_t teeStart = NowMs();
    ResultCode teeRet = callback_->sendCommand(ALGO_TA_CMD_PROCESS, in, rsp.out);
    uint64_t teeDt = NowMs() - teeStart;
    LOG_INFO("PROCESS split: capture=%" LOG_PUBLIC PRIu64 "ms tee=%" LOG_PUBLIC PRIu64
             "ms in=%" LOG_PUBLIC "zu image=%" LOG_PUBLIC "ux%" LOG_PUBLIC "u ret=%" LOG_PUBLIC "d",
             capDt, teeDt, in.size(), image.width, image.height, teeRet);
    return teeRet;
}

ResultCode ReeCaptureTeeAlgoExecutor::SetIllumination(bool on)
{
    if (callback_ == nullptr) {
        return RESULT_NEED_INIT;
    }
    uint32_t cmd = on ? FRAMEWORK_CA_CMD_TURN_ON_SENSOR_ILLUMINATION :
        FRAMEWORK_CA_CMD_TURN_OFF_SENSOR_ILLUMINATION;
    std::vector<uint8_t> out;
    return callback_->sendCommand(cmd, {}, out);
}

std::vector<IFingerprintSensorAdapter::ImageFormat> ReeCaptureTeeAlgoExecutor::GetModuleInfo()
{
    return sensor_->GetModuleInfo();
}

SensorCapabilities ReeCaptureTeeAlgoExecutor::GetCapabilities()
{
    return sensor_->GetCapabilities();
}

std::string ReeCaptureTeeAlgoExecutor::GetVendorName()
{
    return sensor_->GetVendorName();
}

std::string ReeCaptureTeeAlgoExecutor::GetModelName()
{
    return sensor_->GetModelName();
}

} // namespace OHOS::HDI::FingerprintAuth
