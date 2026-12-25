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

#include "ree_executor.h"

#include <cstdint>
#include <cinttypes>
#include <string>

#include "fingerprint_log.h"
#include <securec.h>

namespace OHOS::HDI::FingerprintAuth {

namespace {

constexpr int32_t MAX_ENROLL_PROGRESS = 100;
constexpr uint32_t MAX_FAILED_ATTEMPTS = 5;

std::string BuildEnrollProgressJson(int32_t progress)
{
    return "{\"percentage\":" + std::to_string(progress) + "}";
}

std::string BuildAuthResultJson(ResultCode result, uint32_t remainAttempts, uint32_t lockoutDuration)
{
    int32_t coAuthResult = static_cast<int32_t>(ResultCodeToCoAuth(result));
    return "{\"result\":" + std::to_string(coAuthResult) +
        ",\"token\":{},\"remainAttempts\":" + std::to_string(remainAttempts) +
        ",\"lockoutDuration\":" + std::to_string(lockoutDuration) + "}";
}

} // namespace

ReeExecutor::ReeExecutor(FrameworkCaCallback *callback)
    : sensor_(IFingerprintSensorAdapter::Create()),
      algoAdapter_(IFingerprintAlgoAdapter::Create()),
      callback_(callback) {}

ReeExecutor::~ReeExecutor()
{
    for (auto &pair : templateStore_) {
        if (!pair.second.empty()) {
            memset_s(pair.second.data(), pair.second.size(), 0, pair.second.size());
        }
    }
    templateStore_.clear();
}

ResultCode ReeExecutor::Init()
{
    if (sensor_ == nullptr) {
        LOG_ERROR("sensor_ is null, sensor plugin not loaded");
        return RESULT_NEED_INIT;
    }
    return sensor_->Init();
}

void ReeExecutor::Release()
{
    if (sensor_ == nullptr) {
        return;
    }
    sensor_->Release();
}

ResultCode ReeExecutor::TestConnect()
{
    return sensor_->TestConnect();
}

ResultCode ReeExecutor::DetectFinger(bool &detected)
{
    int32_t result = 0;
    ResultCode ret = sensor_->DetectFinger(result);
    detected = (result == 1);
    return ret;
}

ResultCode ReeExecutor::DetectDirty(bool &dirty)
{
    return sensor_->DetectDirty(dirty);
}

ResultCode ReeExecutor::Process(const ProcessRequest &req, ProcessResult &rsp)
{
    if (sensor_ == nullptr || algoAdapter_ == nullptr) {
        LOG_ERROR("sensor_ or algoAdapter_ is null");
        return RESULT_NEED_INIT;
    }
    SensorImage image;
    std::vector<uint8_t> feature;
    ResultCode ret = sensor_->CaptureImage(image);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("REE capture failed, ret=%" LOG_PUBLIC "d", ret);
        goto cleanup;
    }

    ret = algoAdapter_->ExtractFeature(image, feature);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("ExtractFeature failed, ret=%" LOG_PUBLIC "d", ret);
        goto cleanup;
    }

    switch (req.mode) {
        case ENROLLING:
            rsp.result = DoEnroll(req.scheduleId, feature, rsp.out);
            break;
        case AUTHENTICATING:
            rsp.result = DoAuth(req.scheduleId, feature, rsp.out);
            break;
        case IDENTIFYING:
            rsp.result = DoIdentify(req.scheduleId, feature);
            break;
        default:
            LOG_ERROR("Unsupported schedule status: %" LOG_PUBLIC "d", static_cast<int32_t>(req.mode));
            ret = RESULT_BAD_PARAM;
            goto cleanup;
    }
    ret = rsp.result;

cleanup:
    if (!feature.empty()) {
        memset_s(feature.data(), feature.size(), 0, feature.size());
    }
    if (!image.data.empty()) {
        memset_s(image.data.data(), image.data.size(), 0, image.data.size());
    }
    return ret;
}

ResultCode ReeExecutor::SetIllumination(bool on)
{
    if (callback_ == nullptr) {
        return RESULT_NEED_INIT;
    }
    uint32_t cmd = on ? FRAMEWORK_CA_CMD_TURN_ON_SENSOR_ILLUMINATION :
        FRAMEWORK_CA_CMD_TURN_OFF_SENSOR_ILLUMINATION;
    std::vector<uint8_t> out;
    return callback_->sendCommand(cmd, {}, out);
}

std::vector<IFingerprintSensorAdapter::ImageFormat> ReeExecutor::GetModuleInfo()
{
    return sensor_->GetModuleInfo();
}

SensorCapabilities ReeExecutor::GetCapabilities()
{
    return sensor_->GetCapabilities();
}

std::string ReeExecutor::GetVendorName()
{
    return sensor_->GetVendorName();
}

std::string ReeExecutor::GetModelName()
{
    return sensor_->GetModelName();
}

bool ReeExecutor::FindSimilarFeature(const std::vector<uint8_t> &feature, uint64_t &matchedTemplateId)
{
    for (const auto &entry : templateStore_) {
        int32_t score = 0;
        ResultCode ret = algoAdapter_->CompareFeature(feature, entry.second, score);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("CompareFeature failed, ret=%" LOG_PUBLIC "d", ret);
            continue;
        }
        if (score >= algoAdapter_->GetMatchThreshold()) {
            matchedTemplateId = entry.first;
            return true;
        }
    }
    return false;
}

ResultCode ReeExecutor::DoEnroll(uint64_t scheduleId, const std::vector<uint8_t> &feature,
    std::vector<uint8_t> &out)
{
    if (enrollSession_.scheduleId != scheduleId) {
        enrollSession_ = {};
        enrollSession_.scheduleId = scheduleId;
    }

    if (enrollSession_.isFirstEnroll) {
        uint64_t matchedId = 0;
        if (FindSimilarFeature(feature, matchedId)) {
            enrollSession_ = {};
            return RESULT_ALREADY_ENROLLED;
        }
        enrollSession_.isFirstEnroll = false;
    }

    if (enrollSession_.templateId == 0) {
        enrollSession_.templateId = nextTemplateId_++;
    }
    templateStore_[enrollSession_.templateId] = feature;

    uint32_t enrollStepCount = algoAdapter_->GetEnrollStepCount();
    if (enrollStepCount == 0) {
        LOG_ERROR("GetEnrollStepCount returns 0");
        enrollSession_ = {};
        return RESULT_BAD_PARAM;
    }
    uint32_t stepProgress = MAX_ENROLL_PROGRESS / enrollStepCount;
    if (stepProgress == 0) {
        stepProgress = 1;
    }
    enrollSession_.enrollProgress += stepProgress;
    if (enrollSession_.enrollProgress >= MAX_ENROLL_PROGRESS) {
        enrollSession_ = {};
        return RESULT_SUCCESS;
    }

    std::string json = BuildEnrollProgressJson(enrollSession_.enrollProgress);
    out.assign(json.begin(), json.end());
    return RESULT_ENROLL_PROGRESS;
}

ResultCode ReeExecutor::DoAuth(uint64_t scheduleId, const std::vector<uint8_t> &feature,
    std::vector<uint8_t> &out)
{
    if (templateStore_.empty()) {
        LOG_ERROR("No templates enrolled for auth");
        return RESULT_NOT_ENROLLED;
    }

    uint64_t matchedId = 0;
    if (FindSimilarFeature(feature, matchedId)) {
        authFailedAttempts_ = 0;
        LOG_INFO("Auth success, scheduleId=%" LOG_PUBLIC PRIu64 ", templateId=%" LOG_PUBLIC PRIu64,
            scheduleId, matchedId);
        return RESULT_SUCCESS;
    }

    ++authFailedAttempts_;
    if (authFailedAttempts_ >= MAX_FAILED_ATTEMPTS) {
        authFailedAttempts_ = 0;
        std::string json = BuildAuthResultJson(RESULT_LOCKED, 0, 0);
        out.assign(json.begin(), json.end());
        return RESULT_LOCKED;
    }

    uint32_t remainAttempts = MAX_FAILED_ATTEMPTS - authFailedAttempts_;
    std::string json = BuildAuthResultJson(RESULT_COMPARE_FAIL, remainAttempts, 0);
    out.assign(json.begin(), json.end());
    return RESULT_FP_SINGLE_AUTH_RESULT;
}

ResultCode ReeExecutor::DoIdentify(uint64_t scheduleId, const std::vector<uint8_t> &feature)
{
    if (templateStore_.empty()) {
        LOG_ERROR("No templates enrolled for identify");
        return RESULT_NOT_ENROLLED;
    }

    uint64_t matchedId = 0;
    if (FindSimilarFeature(feature, matchedId)) {
        LOG_INFO("Identify success, scheduleId=%" LOG_PUBLIC PRIu64 ", templateId=%" LOG_PUBLIC PRIu64,
            scheduleId, matchedId);
        return RESULT_SUCCESS;
    }

    return RESULT_COMPARE_FAIL;
}

} // namespace OHOS::HDI::FingerprintAuth
