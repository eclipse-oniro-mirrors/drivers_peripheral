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

#ifndef ALGO_CA_API_H
#define ALGO_CA_API_H

#include <string>
#include <vector>

#include "common_define.h"
#include "fingerprint_config.h"

namespace OHOS::HDI::FingerprintAuth {

enum OperationType { INVALID = 0, ENROLL = 1, AUTH = 2 };

/*
 * Fingerprint tip code, on default, fellowing tip code carries no extra info.
 */
enum FingerprintTipCode : int32_t {
    /**
     * Indicates that the image acquired is good.
     */
    FINGERPRINT_TIP_GOOD = 0,

    /**
     * Indicates that the fingerprint image is too noisy due to suspected or detected dirt on the sensor.
     */
    FINGERPRINT_TIP_IMAGER_DIRTY = 1,

    /**
     * Indicates that the fingerprint image is too noisy to process due to a detected condition.
     */
    FINGERPRINT_TIP_INSUFFICIENT = 2,

    /**
     * Indicates that only a partial fingerprint image is detected.
     */
    FINGERPRINT_TIP_PARTIAL = 3,

    /**
     * Indicates that the fingerprint image is incomplete due to quick motion.
     */
    FINGERPRINT_TIP_TOO_FAST = 4,

    /**
     * Indicates that the fingerprint image is unreadable due to lack of motion.
     */
    FINGERPRINT_TIP_TOO_SLOW = 5,

    /**
     * Indicates that the finger is down.
     * extraInfo, as: { "isScreenOn":true, "isInSensorArea":true }
     */
    FINGERPRINT_TIP_FINGER_DOWN = 6,

    /**
     * Indicates that the finger is up.
     */
    FINGERPRINT_TIP_FINGER_UP = 7,

    /**
     * Indicates that a single auth result.
     */
    FINGERPRINT_TIP_SINGLE_AUTH_RESULT = 8,

    /**
     * Indicates that a single press result.
     * extraInfo, {"result":12500002,"token":{},"remainAttempts":0,"lockoutDuration":0}
     */
    FINGERPRINT_TIP_SINGLE_PRESS_RESULT = 10001,

    /**
     * Indicates that the finger area of this press and last press is same.
     */
    FINGERPRINT_TIP_SAME_FINGER_AREA = 10002,

    /**
     * Indicates that the finger is already enrolled.
     */
    FINGERPRINT_TIP_FINGER_ALREADY_ENROLLED = 10003,

    /**
     * Indicates that the finger is too wet.
     */
    FINGERPRINT_TIP_FINGER_TOO_WET = 10004,

    /**
     * Indicates that the enroll progress.
     * extraInfo, {"percentage\":0}
     */
    FINGERPRINT_TIP_ENROLL_PROGRESS = 10005,

    /**
     * Indicates that trigger face auth.
     */
    FINGERPRINT_TIP_TRIGGER_FACE_AUTH = 10006,

    FINGERPRINT_TIP_NOT_DETECTED = 10007,

    FINGERPRINT_TIP_OUT_OF_BOUNDS
};

typedef struct {
    /*
     * Api version, base version and current version is 1.
     */
    uint32_t version;
    /*
     * Callback for sending tip, this callback is non-blocking
     *
     * scheduleId: operation id, used to identify an async operation
     * tip: tip code, refer FingerprintTipCode
     * extraInfo: json string, this parameter will be passed through to to js api
     *
     * return ResultCode
     */
    ResultCode (*onTip)(uint64_t scheduleId, int32_t tip, const std::vector<uint8_t> &extraInfo);

    /*
     * Callback for sending result, this callback is non-blocking
     *
     * Before this callback is called, all operations that have impact on result must be finished
     *
     * scheduleId: operation id, used to identify an async operation
     * result: result code, refer ResultCode
     * extraInfo: reserved parameter
     *
     * return ResultCode
     */
    ResultCode (*onResult)(uint64_t scheduleId, int32_t result, const std::vector<uint8_t> &extraInfo);

    /*
     * Callback for notify framework algorithm has finished process operation, this callback is non-blocking
     *
     * Before this callback is called, all operations must be finished and algorithm is ready for new operation
     *
     * scheduleId: operation id, used to identify an async operation
     * result: result code, refer ResultCode
     * extraInfo: reserved parameter
     *
     * return ResultCode
     */
    ResultCode (*onFinish)(uint64_t scheduleId, const std::vector<uint8_t> &extraInfo);

    /*
     * Reserved callback for send custom command to framework.
     *
     * commandId: reserved parameter
     * in: reserved parameter
     * out: reserved parameter
     *
     * return ResultCode
     */
    ResultCode (*sendCommand)(uint32_t commandId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out);
} FrameworkCaCallback;

/*
 * Init parameter.
 */
typedef struct {
    uint64_t enrollTimeoutMs;
    uint64_t authTimeoutMs;
    uint64_t identifyTimeoutMs;
} InitParam;

/*
 * Enroll parameter.
 */
typedef struct {
    uint8_t stareMode;
    uint32_t maxAttempts;
} EnrollParam;

/*
 * Auth parameter.
 */
typedef struct {
    uint32_t outReceiveResultTimerLenMs;
    uint8_t stareMode;
    uint8_t foldStatus;
    uint8_t maskMode;
    uint8_t gnssMode;
} AuthParam;


class AlgoCaApi {
public:
    AlgoCaApi() = default;
    virtual ~AlgoCaApi() = default;
    /*
     * Init algorithm module, this interface may be blocking
     *
     * api: framework callback, refer FrameworkCaCallback
     * outParam: init param, refer InitParam
     * in, out: reserved parameter
     *
     * return: ResultCode
     */
    virtual ResultCode Init(FrameworkCaCallback *callback, InitParam &outParam, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) = 0;
    /*
     * Destroy, this interface may be blocking
     *
     * in, out: reserved parameter
     *
     * return: ResultCode
     */
    virtual ResultCode Destroy(const std::vector<uint8_t> &in, std::vector<uint8_t> &out) = 0;

    /*
     * Begin enroll, this interface must be non-blocking
     *
     * scheduleId: operation id, used to identify an async operation
     * param: enroll param, refer EnrollParam
     * in, out: reserved parameter
     *
     * return: ResultCode
     */
    virtual ResultCode BeginEnroll(uint64_t scheduleId, EnrollParam &param, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) = 0;

    /*
     * End enroll, this interface must be non-blocking
     *
     * scheduleId: operation id, used to identify an async operation
     * in, out: reserved parameter
     *
     * return: ResultCode
     */
    virtual ResultCode EndEnroll(uint64_t scheduleId, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) = 0;

    /*
     * Begin auth, this interface must be non-blocking
     *
     * scheduleId: operation id, used to identify an async operation
     * param: auth param, refer AuthParam
     * in, out: reserved parameter
     *
     * return: ResultCode
     */
    virtual ResultCode BeginAuth(uint64_t scheduleId, AuthParam &param, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) = 0;

    /*
     * End auth, this interface must be non-blocking
     *
     * scheduleId: operation id, used to identify an async operation
     * in, out: reserved parameter
     *
     * return: ResultCode
     */
    virtual ResultCode EndAuth(uint64_t scheduleId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out) = 0;

    /*
     * Begin identify, reserved interface
     *
     * scheduleId: operation id, used to identify an async operation
     * in, out: reserved parameter
     *
     * return: ResultCode
     */
    virtual ResultCode BeginIdentify(uint64_t scheduleId, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) = 0;

    /*
     * End identify, reserved interface
     *
     * scheduleId: operation id, used to identify an async operation
     * in, out: reserved parameter
     *
     * return: ResultCode
     */
    virtual ResultCode EndIdentify(uint64_t scheduleId, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) = 0;

    /*
     * Begin upgrade template version, this interface must be non-blocking
     *
     * scheduleId: operation id, used to identify an async operation
     * in, out: reserved parameter
     *
     * return: ResultCode
     */
    virtual ResultCode BeginUpgradeTemplate(uint64_t scheduleId, const std::vector<uint64_t> &templateIdList,
        const std::vector<uint8_t> &in, std::vector<uint8_t> &out) = 0;

    /*
     * End upgrade template version, this interface must be non-blocking
     *
     * scheduleId: operation id, used to identify an async operation
     * in, out: reserved parameter
     *
     * return: ResultCode
     */
    virtual ResultCode EndUpgradeTemplate(uint64_t scheduleId, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) = 0;

    /*
     * Cancel operation, this interface must be non-blocking
     *
     * scheduleId: operation id, used to identify an async operation
     * reason: cancel reason
     * in, out: reserved parameter
     *
     * return: ResultCode
     */
    virtual ResultCode Cancel(uint64_t scheduleId, ResultCode reason, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) = 0;

    /*
     * Init algorithm, this interface may be blocking
     *
     * in, out: reserved parameter
     *
     * return: ResultCode
     */
    virtual ResultCode InitAlgo(const std::vector<uint8_t> &in, std::vector<uint8_t> &out) = 0;

    /*
     * Release algorithm, this interface may be blocking
     *
     * in, out: reserved parameter
     *
     * return: ResultCode
     */
    virtual ResultCode DestroyAlgo(const std::vector<uint8_t> &in, std::vector<uint8_t> &out) = 0;

    /*
     * Get sensor info, this interface must be non-blocking
     *
     * sensorInfo: json string, refer doc for detail
     *
     * return: ResultCode
     */
    virtual ResultCode GetSensorInfo(std::string &outSensorInfo) = 0;

    /*
     * Get enrollment progress, this interface must be non-blocking
     *
     * enrollmentProgress: json string, refer doc for detail
     *
     * return: ResultCode
     */
    virtual ResultCode GetEnrollmentProgress(std::string &outEnrollmentProgress) = 0;

    /*
     * Set cached templates, this interface must be non-blocking
     *
     * cachedTemplateIdList: templates to be cached
     *
     * return: ResultCode
     */
    virtual ResultCode SetCachedTemplates(const std::vector<uint64_t> &cachedTemplateIdList) = 0;

    /*
     * Send custom command, reserved interface
     *
     * commandId: command id
     * in, out: reserved parameter
     *
     * return: ResultCode
     */
    virtual ResultCode SendCommand(uint32_t commandId, const std::vector<uint8_t> &in,
        std::vector<uint8_t> &out) = 0;

    /*
     * Force reset schedule state without waiting for state machine completion.
     * Used as a last-resort recovery when Cancel fails and the schedule is stuck.
     * This interface may be blocking.
     */
    virtual void ForceReset() = 0;
};
#define ALGO_CA_API_VERSION_V1 1

typedef uint32_t (*GetVersionType)();
typedef AlgoCaApi *(*GetAlgoCaApiV1Type)();
} // namespace OHOS::HDI::FingerprintAuth

#endif // ALGO_CA_API_H
