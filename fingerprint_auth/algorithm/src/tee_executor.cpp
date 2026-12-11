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

#include "tee_executor.h"

#include "fingerprint_log.h"
#include "serialization.h"

namespace OHOS::HDI::FingerprintAuth {

TeeExecutor::TeeExecutor(FrameworkCaCallback *callback)
    : callback_(callback) {}

ResultCode TeeExecutor::Init()
{
    /* No REE-side sensor to initialize; TEE sensor adapter initializes in TEE. */
    return RESULT_SUCCESS;
}

void TeeExecutor::Release()
{
    /* No REE-side sensor resources to release. */
}

ResultCode TeeExecutor::TestConnect()
{
    /*
     * F2: sensor is in TEE. REE assumes connectivity - actual test happens
     * when TEE processes the ALGO_TA_CMD_PROCESS trigger.
     */
    return RESULT_SUCCESS;
}

ResultCode TeeExecutor::DetectFinger(bool &detected)
{
    /*
     * F2: finger detection happens in TEE during image capture.
     * Return true so the state machine advances to S_PROCESS, where the
     * trigger is sent and TEE handles detection + capture + algorithm.
     */
    detected = true;
    return RESULT_SUCCESS;
}

ResultCode TeeExecutor::DetectDirty(bool &dirty)
{
    /* F2: dirty detection happens in TEE if supported. */
    dirty = false;
    return RESULT_OPERATION_NOT_SUPPORT;
}

ResultCode TeeExecutor::Process(const ProcessRequest &req, ProcessResult &rsp)
{
    /*
     * F2: send trigger payload (scheduleId + mode only, no image data).
     * TEE's OnProcessCommand detects the short payload and sets
     * captureSite=TEE, then TeeAlgoBackend captures via ITeeSensorAdapter.
     */
    if (callback_ == nullptr) {
        return RESULT_NEED_INIT;
    }
    std::vector<uint8_t> in;
    SerializeUint64(req.scheduleId, in);                      // 8 bytes
    SerializeUint32(static_cast<uint32_t>(req.mode), in);     // 4 bytes
    /* No width/height/image - trigger only */
    return callback_->sendCommand(ALGO_TA_CMD_PROCESS, in, rsp.out);
}

ResultCode TeeExecutor::SetIllumination(bool on)
{
    if (callback_ == nullptr) {
        return RESULT_NEED_INIT;
    }
    uint32_t cmd = on ? FRAMEWORK_CA_CMD_TURN_ON_SENSOR_ILLUMINATION :
        FRAMEWORK_CA_CMD_TURN_OFF_SENSOR_ILLUMINATION;
    std::vector<uint8_t> out;
    return callback_->sendCommand(cmd, {}, out);
}

std::vector<IFingerprintSensorAdapter::ImageFormat> TeeExecutor::GetModuleInfo()
{
    /* F2: sensor metadata is managed in TEE. Return a default format. */
    return { { 256, 360, PixelFormat::GRAY8 } };
}

SensorCapabilities TeeExecutor::GetCapabilities()
{
    /* F2: sensor capabilities are in TEE. Return defaults for state machine. */
    SensorCapabilities caps;
    caps.type = SensorType::CAPACITIVE;
    caps.capabilityBits = SensorCapability::CAP_FINGER_DETECT | SensorCapability::CAP_CAPTURE_IMAGE;
    return caps;
}

std::string TeeExecutor::GetVendorName()
{
    return "tee";
}

std::string TeeExecutor::GetModelName()
{
    return "tee_sensor";
}

} // namespace OHOS::HDI::FingerprintAuth
