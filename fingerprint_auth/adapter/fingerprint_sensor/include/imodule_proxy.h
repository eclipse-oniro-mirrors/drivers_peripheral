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

#ifndef IMODULE_PROXY_H
#define IMODULE_PROXY_H

#include <cstdint>
#include <memory>
#include <vector>

#include "common_define.h"
#include "sensor_capabilities.h"

namespace OHOS::HDI::FingerprintAuth {

/*
 * Commands sent to an independent security module (F4: Windows Hello style).
 * The module owns capture + feature extraction + comparison + template storage;
 * REE/TEE only issues commands and collects results.
 */
enum ModuleCommandId : uint32_t {
    MODULE_CMD_ENROLL_BEGIN = 0,
    MODULE_CMD_ENROLL_CAPTURE,
    MODULE_CMD_ENROLL_FINISH,
    MODULE_CMD_AUTH_BEGIN,
    MODULE_CMD_AUTH_CAPTURE,
    MODULE_CMD_AUTH_FINISH,
    MODULE_CMD_DELETE_TEMPLATE,
    MODULE_CMD_GET_TEMPLATE_LIST,
    MODULE_CMD_GET_CAPABILITIES,
};

struct ModuleRequest {
    uint32_t commandId = MODULE_CMD_ENROLL_BEGIN;
    std::vector<uint8_t> in;
};

struct ModuleResponse {
    ResultCode result = RESULT_SUCCESS;
    uint64_t templateId = 0;
    int32_t score = 0;
    int32_t remainAttempts = 0;
    std::vector<uint8_t> extraInfo;
};

/*
 * Proxy to an independent security module (F4 deployment).
 *
 * The module integrates MCU/SE and performs image capture, feature extraction,
 * comparison and template storage internally. The host (REE or TEE) only sends
 * commands and receives results — pixel data and biometric features never leave
 * the module.
 *
 * Thread-safety: implementations are not required to be thread-safe; the caller
 * (AlgCA state machine) invokes Process serially within a single schedule.
 */
class IModuleProxy {
public:
    /*
     * Factory: select a module-vendor implementation according to gni config.
     * Returns a mock implementation when no vendor is configured.
     */
    static std::unique_ptr<IModuleProxy> Create();

    virtual ~IModuleProxy() = default;

    /* Initialize the module connection. Must be called before SendCommand. */
    virtual ResultCode Init() = 0;

    /*
     * Send a command to the module and synchronously collect the response.
     * Returns RESULT_SUCCESS when the transport succeeds; the module's own
     * outcome is reported via ModuleResponse::result.
     */
    virtual ResultCode SendCommand(const ModuleRequest &req, ModuleResponse &rsp) = 0;

    /* Query the module's sensor capabilities for state-machine dispatch. */
    virtual ResultCode GetCapabilities(SensorCapabilities &caps) = 0;
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // IMODULE_PROXY_H
