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

#include "mock_module_proxy.h"

#include <cstdint>
#include <cinttypes>
#include <string>

#include "fingerprint_log.h"
#include "serialization.h"

#ifndef FP_MODULE_TA_STATIC
#include <dlfcn.h>
#include <glob.h>

#include "module_plugin.h"
#include "module_proxy_plugin.h"
#endif

namespace OHOS::HDI::FingerprintAuth {

namespace {

constexpr int32_t FEATURE_MATCH_SCORE_THRESHOLD = 45;
constexpr int32_t MAX_ENROLL_PROGRESS = 100;
constexpr int32_t PROGRESS_AT_ONE_STEP = 10;
constexpr uint32_t MAX_FAILED_ATTEMPTS = 5;
constexpr size_t MOCK_FEATURE_SIZE = 64;
constexpr uint32_t HASH_SEED_MULTIPLIER = 7919U;
constexpr uint32_t LCG_MULTIPLIER = 1103515245U;
constexpr uint32_t LCG_INCREMENT = 12345U;
constexpr int32_t PERCENTAGE_BASE = 100;
constexpr uint32_t PRNG_OUTPUT_SHIFT = 16;
constexpr uint32_t DEFAULT_LOCKOUT_DURATION = 0;

std::string BuildEnrollProgressJson(int32_t progress)
{
    return "{\"percentage\":" + std::to_string(progress) + "}";
}

std::string BuildAuthResultJson(ResultCode result, uint32_t remainAttempts)
{
    int32_t coAuthResult = static_cast<int32_t>(ResultCodeToCoAuth(result));
    return "{\"result\":" + std::to_string(coAuthResult) +
        ",\"token\":{},\"remainAttempts\":" + std::to_string(remainAttempts) +
        ",\"lockoutDuration\":" + std::to_string(DEFAULT_LOCKOUT_DURATION) + "}";
}

int32_t CompareFeature(const std::vector<uint8_t> &a, const std::vector<uint8_t> &b)
{
    if (a.empty() || b.empty() || a.size() != b.size()) {
        return 0;
    }
    int32_t matched = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i] == b[i]) {
            ++matched;
        }
    }
    return static_cast<int32_t>((static_cast<int64_t>(matched) * PERCENTAGE_BASE) /
        static_cast<int64_t>(a.size()));
}

} // namespace

#ifndef FP_MODULE_TA_STATIC
namespace {

constexpr const char *FIXED_MODULE_PLUGIN_PATH = "/vendor/lib/libfp_module_plugin.so";
constexpr const char *MODULE_PLUGIN_DIR = "/vendor/lib/fp_module_plugins";
constexpr const char *MODULE_PLUGIN_PATTERN = "libfp_module_*.so";

std::vector<std::string> GlobScanModule(const char *dir, const char *pattern)
{
    std::vector<std::string> result;
    glob_t globResult;
    std::string fullPattern = std::string(dir) + "/" + pattern;
    if (glob(fullPattern.c_str(), 0, nullptr, &globResult) == 0) {
        for (size_t i = 0; i < globResult.gl_pathc; ++i) {
            result.emplace_back(globResult.gl_pathv[i]);
        }
        globfree(&globResult);
    }
    return result;
}

bool ValidateModulePlugin(const FpModulePlugin *plugin)
{
    if (plugin == nullptr) {
        return false;
    }
    if (plugin->version != FP_MODULE_PLUGIN_VERSION) {
        LOG_ERROR("Module plugin version mismatch: got %u, expected %u",
            plugin->version, FP_MODULE_PLUGIN_VERSION);
        return false;
    }
    if (plugin->create == nullptr || plugin->destroy == nullptr || plugin->init == nullptr ||
        plugin->release == nullptr || plugin->testConnect == nullptr ||
        plugin->beginEnroll == nullptr || plugin->beginAuth == nullptr ||
        plugin->getResult == nullptr) {
        LOG_ERROR("Module plugin missing required method pointers");
        return false;
    }
    return true;
}

std::unique_ptr<IModuleProxy> LoadFromModuleHandle(void *so, const char *name)
{
    using EntryFn = const FpModulePlugin *(*)();
    auto entry = reinterpret_cast<EntryFn>(dlsym(so, FP_MODULE_PLUGIN_SYMBOL));
    if (entry == nullptr) {
        LOG_ERROR("dlsym failed for %s: %s", name, dlerror());
        dlclose(so);
        return nullptr;
    }

    const FpModulePlugin *plugin = entry();
    if (!ValidateModulePlugin(plugin)) {
        dlclose(so);
        return nullptr;
    }

    FpModuleHandle *handle = plugin->create();
    if (handle == nullptr) {
        LOG_ERROR("Module plugin create() returned null for %s", name);
        dlclose(so);
        return nullptr;
    }

    if (plugin->testConnect(handle) != FP_MODULE_RESULT_SUCCESS) {
        LOG_INFO("Module plugin testConnect failed for %s, skipping", name);
        plugin->destroy(handle);
        dlclose(so);
        return nullptr;
    }

    LOG_INFO("Loaded module plugin: %s", name);
    return std::make_unique<ModuleProxyPlugin>(so, plugin, handle);
}

std::unique_ptr<IModuleProxy> TryLoadFixedModulePlugin()
{
    void *so = dlopen(FIXED_MODULE_PLUGIN_PATH, RTLD_NOW);
    if (so == nullptr) {
        LOG_INFO("Fixed module plugin not found at %s", FIXED_MODULE_PLUGIN_PATH);
        return nullptr;
    }
    return LoadFromModuleHandle(so, FIXED_MODULE_PLUGIN_PATH);
}

std::unique_ptr<IModuleProxy> TryScanAndLoadModulePlugin()
{
    std::vector<std::string> paths = GlobScanModule(MODULE_PLUGIN_DIR, MODULE_PLUGIN_PATTERN);
    for (const auto &path : paths) {
        void *so = dlopen(path.c_str(), RTLD_NOW);
        if (so == nullptr) {
            continue;
        }
        auto proxy = LoadFromModuleHandle(so, path.c_str());
        if (proxy) {
            return proxy;
        }
    }
    return nullptr;
}

} // namespace
#endif // FP_MODULE_TA_STATIC

std::unique_ptr<IModuleProxy> IModuleProxy::Create()
{
#ifndef FP_MODULE_TA_STATIC
    /* Level 1: try the fixed-path plugin. */
    auto proxy = TryLoadFixedModulePlugin();
    if (proxy) {
        return proxy;
    }

    /* Level 2: glob-scan the plugin directory. */
    proxy = TryScanAndLoadModulePlugin();
    if (proxy) {
        return proxy;
    }
#endif

    /* Level 3: Mock fallback. */
    LOG_INFO("No module plugin found, fallback to MockModuleProxy");
    return std::make_unique<MockModuleProxy>();
}

ResultCode MockModuleProxy::Init()
{
    if (initialized_) {
        return RESULT_SUCCESS;
    }
    initialized_ = true;
    LOG_INFO("MockModuleProxy: initialized");
    return RESULT_SUCCESS;
}

ResultCode MockModuleProxy::SendCommand(const ModuleRequest &req, ModuleResponse &rsp)
{
    if (!initialized_) {
        LOG_ERROR("MockModuleProxy not initialized");
        return RESULT_NEED_INIT;
    }
    switch (req.commandId) {
        case MODULE_CMD_ENROLL_BEGIN:
            return DoEnrollBegin(rsp);
        case MODULE_CMD_ENROLL_CAPTURE:
            return DoEnrollCapture(rsp);
        case MODULE_CMD_ENROLL_FINISH:
            return DoEnrollFinish(rsp);
        case MODULE_CMD_AUTH_BEGIN:
            return DoAuthBegin(rsp);
        case MODULE_CMD_AUTH_CAPTURE:
            return DoAuthCapture(rsp);
        case MODULE_CMD_AUTH_FINISH:
            return DoAuthFinish(rsp);
        case MODULE_CMD_DELETE_TEMPLATE:
            return DoDeleteTemplate(req, rsp);
        case MODULE_CMD_GET_TEMPLATE_LIST:
            return DoGetTemplateList(rsp);
        case MODULE_CMD_GET_CAPABILITIES:
            return DoGetCapabilities(rsp);
        default:
            LOG_ERROR("MockModuleProxy: unknown commandId=%" LOG_PUBLIC "u", req.commandId);
            return RESULT_BAD_PARAM;
    }
}

ResultCode MockModuleProxy::GetCapabilities(SensorCapabilities &caps)
{
    caps.type = SensorType::CAPACITIVE;
    caps.capabilityBits = SensorCapability::CAP_FINGER_DETECT | SensorCapability::CAP_CAPTURE_IMAGE;
    return RESULT_SUCCESS;
}

std::vector<uint8_t> MockModuleProxy::GenerateMockFeature()
{
    /*
     * Generate a deterministic mock feature so that repeated captures of the
     * same "finger" produce similar features (needed for auth matching) while
     * different enrollees differ. A simple hash seeded by templateId counter
     * provides sufficient variation for testing.
     */
    std::vector<uint8_t> feature(MOCK_FEATURE_SIZE);
    uint32_t state = prngState_ + static_cast<uint32_t>(nextTemplateId_) * HASH_SEED_MULTIPLIER;
    for (size_t i = 0; i < feature.size(); ++i) {
        state = state * LCG_MULTIPLIER + LCG_INCREMENT;
        feature[i] = static_cast<uint8_t>((state >> PRNG_OUTPUT_SHIFT) & UINT8_BYTE_MASK);
    }
    prngState_ = state;
    return feature;
}

bool MockModuleProxy::FindSimilarFeature(const std::vector<uint8_t> &feature, uint64_t &matchedTemplateId)
{
    for (const auto &entry : templateStore_) {
        int32_t score = CompareFeature(feature, entry.second);
        if (score >= FEATURE_MATCH_SCORE_THRESHOLD) {
            matchedTemplateId = entry.first;
            return true;
        }
    }
    return false;
}

ResultCode MockModuleProxy::DoEnrollBegin(ModuleResponse &rsp)
{
    enrollSession_ = {};
    enrollSession_.active = true;
    rsp.result = RESULT_SUCCESS;
    LOG_INFO("MockModuleProxy: enroll begin");
    return RESULT_SUCCESS;
}

ResultCode MockModuleProxy::DoEnrollCapture(ModuleResponse &rsp)
{
    if (!enrollSession_.active) {
        LOG_ERROR("MockModuleProxy: enroll capture without begin");
        return RESULT_BAD_PARAM;
    }

    std::vector<uint8_t> feature = GenerateMockFeature();
    if (enrollSession_.templateId == 0) {
        uint64_t matchedId = 0;
        if (FindSimilarFeature(feature, matchedId)) {
            enrollSession_ = {};
            rsp.result = RESULT_ALREADY_ENROLLED;
            rsp.templateId = matchedId;
            return RESULT_ALREADY_ENROLLED;
        }
        enrollSession_.templateId = nextTemplateId_++;
    }
    templateStore_[enrollSession_.templateId] = feature;

    enrollSession_.enrollProgress += PROGRESS_AT_ONE_STEP;
    if (enrollSession_.enrollProgress >= MAX_ENROLL_PROGRESS) {
        enrollSession_ = {};
        rsp.result = RESULT_SUCCESS;
        rsp.templateId = 0;
        return RESULT_SUCCESS;
    }

    rsp.result = RESULT_ENROLL_PROGRESS;
    rsp.templateId = enrollSession_.templateId;
    std::string json = BuildEnrollProgressJson(enrollSession_.enrollProgress);
    rsp.extraInfo.assign(json.begin(), json.end());
    return RESULT_ENROLL_PROGRESS;
}

ResultCode MockModuleProxy::DoEnrollFinish(ModuleResponse &rsp)
{
    enrollSession_ = {};
    rsp.result = RESULT_SUCCESS;
    LOG_INFO("MockModuleProxy: enroll finish");
    return RESULT_SUCCESS;
}

ResultCode MockModuleProxy::DoAuthBegin(ModuleResponse &rsp)
{
    authFailedAttempts_ = 0;
    rsp.result = RESULT_SUCCESS;
    LOG_INFO("MockModuleProxy: auth begin");
    return RESULT_SUCCESS;
}

ResultCode MockModuleProxy::DoAuthCapture(ModuleResponse &rsp)
{
    if (templateStore_.empty()) {
        LOG_ERROR("MockModuleProxy: no templates for auth");
        rsp.result = RESULT_NOT_ENROLLED;
        return RESULT_NOT_ENROLLED;
    }

    std::vector<uint8_t> feature = GenerateMockFeature();
    uint64_t matchedId = 0;
    if (FindSimilarFeature(feature, matchedId)) {
        authFailedAttempts_ = 0;
        rsp.result = RESULT_SUCCESS;
        rsp.templateId = matchedId;
        rsp.score = FEATURE_MATCH_SCORE_THRESHOLD;
        LOG_INFO("MockModuleProxy: auth success, templateId=%" LOG_PUBLIC PRIu64, matchedId);
        return RESULT_SUCCESS;
    }

    ++authFailedAttempts_;
    if (authFailedAttempts_ >= MAX_FAILED_ATTEMPTS) {
        authFailedAttempts_ = 0;
        rsp.result = RESULT_LOCKED;
        rsp.remainAttempts = 0;
        std::string json = BuildAuthResultJson(RESULT_LOCKED, 0);
        rsp.extraInfo.assign(json.begin(), json.end());
        return RESULT_LOCKED;
    }

    uint32_t remainAttempts = MAX_FAILED_ATTEMPTS - authFailedAttempts_;
    rsp.result = RESULT_FP_SINGLE_AUTH_RESULT;
    rsp.remainAttempts = static_cast<int32_t>(remainAttempts);
    rsp.score = 0;
    std::string json = BuildAuthResultJson(RESULT_COMPARE_FAIL, remainAttempts);
    rsp.extraInfo.assign(json.begin(), json.end());
    return RESULT_FP_SINGLE_AUTH_RESULT;
}

ResultCode MockModuleProxy::DoAuthFinish(ModuleResponse &rsp)
{
    rsp.result = RESULT_SUCCESS;
    LOG_INFO("MockModuleProxy: auth finish");
    return RESULT_SUCCESS;
}

ResultCode MockModuleProxy::DoDeleteTemplate(const ModuleRequest &req, ModuleResponse &rsp)
{
    if (req.in.size() < sizeof(uint64_t)) {
        LOG_ERROR("MockModuleProxy: delete template requires %" LOG_PUBLIC "zu-byte templateId", sizeof(uint64_t));
        rsp.result = RESULT_BAD_PARAM;
        return RESULT_BAD_PARAM;
    }
    uint64_t templateId = DeserializeUint64(req.in.data());
    auto it = templateStore_.find(templateId);
    if (it == templateStore_.end()) {
        rsp.result = RESULT_NOT_FOUND;
        return RESULT_NOT_FOUND;
    }
    templateStore_.erase(it);
    rsp.result = RESULT_SUCCESS;
    LOG_INFO("MockModuleProxy: deleted templateId=%" LOG_PUBLIC PRIu64, templateId);
    return RESULT_SUCCESS;
}

ResultCode MockModuleProxy::DoGetTemplateList(ModuleResponse &rsp)
{
    rsp.result = RESULT_SUCCESS;
    /* Serialize template IDs as little-endian uint64_t array into extraInfo. */
    for (const auto &entry : templateStore_) {
        SerializeUint64(entry.first, rsp.extraInfo);
    }
    return RESULT_SUCCESS;
}

ResultCode MockModuleProxy::DoGetCapabilities(ModuleResponse &rsp)
{
    rsp.result = RESULT_SUCCESS;
    /* Return a JSON capability descriptor for diagnostics. */
    uint32_t capBits = SensorCapability::CAP_FINGER_DETECT | SensorCapability::CAP_CAPTURE_IMAGE;
    std::string json = "{\"sensorType\":\"capacitive\",\"capabilities\":" + std::to_string(capBits) + "}";
    rsp.extraInfo.assign(json.begin(), json.end());
    return RESULT_SUCCESS;
}

} // namespace OHOS::HDI::FingerprintAuth
