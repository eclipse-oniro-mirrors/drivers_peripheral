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

#include "surface.h"

#include "common_define.h"

namespace OHOS::HDI::FaceAuth {

enum OperationType { INVALID = 0, ENROLL = 1, AUTH = 2, Identify = 3 };

/*
 * Face tip code, on default, following tip code carries no extra info.
 */
enum FaceTipCode : int32_t {
    /*
     * Indicates that the obtained facial image is too bright due to high illumination.
     */
    FACE_AUTH_TIP_TOO_BRIGHT = 1,
    /*
     * Indicates that the obtained facial image is too dark due to low illumination.
     */
    FACE_AUTH_TIP_TOO_DARK = 2,
    /*
     * Indicates that the face is too close to the device.
     */
    FACE_AUTH_TIP_TOO_CLOSE = 3,
    /*
     * Indicates that the face is too far away from the device.
     */
    FACE_AUTH_TIP_TOO_FAR = 4,
    /*
     * Indicates that the device is too high, and that only the upper part of the face is captured.
     */
    FACE_AUTH_TIP_TOO_HIGH = 5,
    /*
     * Indicates that the device is too low, and that only the lower part of the face is captured.
     */
    FACE_AUTH_TIP_TOO_LOW = 6,
    /*
     * Indicates that the device is deviated to the right, and that only the right part of the face is captured.
     */
    FACE_AUTH_TIP_TOO_RIGHT = 7,
    /*
     * Indicates that the device is deviated to the left, and that only the left part of the face is captured.
     */
    FACE_AUTH_TIP_TOO_LEFT = 8,
    /*
     * Indicates that the face moves too much during facial information collection.
     */
    FACE_AUTH_TIP_TOO_MUCH_MOTION = 9,
    /*
     * Indicates that the user is not gazing at the device.
     */
    FACE_AUTH_TIP_POOR_GAZE = 10,
    /*
     * Indicates that no face is detected.
     */
    FACE_AUTH_TIP_NOT_DETECTED = 11,
    /*
     * Indicates that the face is not a living being.
     */
    FACE_AUTH_TIP_LIVENESS_DETECTION_FAIL = 10001,
    /*
     * Indicates that the face turn left.
     */
    FACE_AUTH_TIP_ROTATE_LEFT = 10002,
    /*
     * Indicates that the face turn upward.
     */
    FACE_AUTH_TIP_ROTATE_UPWARD = 10003,
    /*
     * Indicates that the face turn right.
     */
    FACE_AUTH_TIP_ROTATE_RIGHT = 10004,
    /*
     * Indicates that the face turn downward.
     */
    FACE_AUTH_TIP_ROTATE_DOWNWARD = 10005,
    /*
     * Indicates that multiple faces are detected.
     */
    FACE_AUTH_TIP_MULTIPLE_FACE_DETECTED = 10006,
    /*
     * Indicates that the face is half shadowed.
     */
    FACE_AUTH_TIP_HALF_SHADOWED = 10007,
    /*
     * Indicates that the face is out of bounds.
     */
    FACE_AUTH_TIP_OUT_OF_BOUNDS = 10008,
    /*
     * Indicates that the face has changed.
     */
    FACE_AUTH_TIP_FACE_CHANGED = 10009,
    /*
     * Indicates that the face detected.
     */
    FACE_AUTH_TIP_FACE_DETECTED = 10010,
    /*
     * Indicates that the face turn upper right.
     */
    FACE_AUTH_TIP_ROTATE_UPPER_RIGHT = 10011,
    /*
     * Indicates that the face turn upper left.
     */
    FACE_AUTH_TIP_ROTATE_UPPER_LEFT = 10012,
    /*
     * Indicates that the face turn lower right.
     */
    FACE_AUTH_TIP_ROTATE_LOWER_RIGHT = 10013,
    /*
     * Indicates that the face turn lower left.
     */
    FACE_AUTH_TIP_ROTATE_LOWER_LEFT = 10014,
    /*
     * Indicates that the enrollment face info.
     */
    FACE_AUTH_TIP_ENROLLMENT_FACE_INFO = 10015,
    /*
     * Indicates that the face enroll angle is correct.
     */
    FACE_AUTH_TIP_ENROLL_ANGLE_OK = 10016,
    /*
     * Indicates that the face enroll process, include extra info: {"percentage\":0}.
     */
    FACE_AUTH_TIP_ENROLL_PROGRESS = 10017,
    /*
     * Indicates that the face authentication is successful.
     */
    FACE_AUTH_TIP_AUTH_SUCCESS = 10018,
    /*
     * Indicates that the disabled by camera mute.
     */
    FACE_AUTH_TIP_DISABLED_BY_CAMERA_MUTE = 10019,
    /*
     * Indicates that the disabled by super privacy.
     */
    FACE_AUTH_TIP_DISABLED_BY_SUPER_PRIVACY = 10020,
    /*
     * Indicates that the camera is occupied.
     */
    FACE_AUTH_TIP_CAMERA_IS_OCCUPIED = 10021,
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
     * tip: tip code, refer FaceTipCode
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
     * Callback for update camera settings
     *
     * settings: settings to be passed through to ICameraDevice::UpdateSettings
     *
     * return ResultCode
     */
    ResultCode (*updateCameraSettings)(const std::vector<uint8_t> &settings);
    /*
     * Send command to camera
     *
     * settings: settings to be passed through to ICameraDevice::UpdateSettings
     *
     * return ResultCode
     */
    ResultCode (*sendCommandToCamera)(int32_t cmdId, const std::vector<uint8_t> &data);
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

/*
 * Stream info.
 */
typedef struct {
    int32_t format;
    sptr<IBufferProducer> producer;
} StreamInfo;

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
     * Set camera ability, this interface unused for now, reserved interface
     *
     * cameraAbility: camera ability
     *
     * return: ResultCode
     */
    virtual ResultCode SetCameraAbility(const std::vector<uint8_t> &cameraAbility) = 0;

    /*
     * Single-stream fan-out: set the app preview producer that receives converted RGBA frames.
     */
    virtual void SetPreviewProducer(const sptr<IBufferProducer> &producer) { (void)producer; }
    /*
     * Get stream info list, this interface must be non-blocking and unused for now, reserved interface
     *
     * cachedTemplateIdList: templates to be cached
     *
     * return: ResultCode
     */
    virtual ResultCode GetStreamInfos(std::vector<StreamInfo> &streamInfos) = 0;
    /*
     * Get capture setting, this interface must be non-blocking
     *
     * operationType: operation type
     * gnssMode: gnss mode
     * outCaptureSetting: output capture setting
     *
     * return: ResultCode
     */
    virtual ResultCode GetCaptureSetting(OperationType operationType, uint8_t gnssMode,
        std::vector<uint8_t> &outCaptureSetting) = 0;
    /*
     * framework pass ICameraDeviceCallback::OnResult callback to algorithm, blocking status should meet requirement of
     * camera
     *
     * timestamp, data: refer ICameraDeviceCallback::OnResult
     *
     * return: ResultCode
     */
    virtual int32_t OnCameraResult(uint64_t timestamp, const std::vector<uint8_t> &data) = 0;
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
};
#define ALGO_CA_API_VERSION_V1 1

/*
 * Get algo ca api version.
 */
#define GET_VERSION_SYMBOL_NAME "GetVersion"
typedef uint32_t (*GetVersionType)();

/*
 * Get algo ca api.
 *
 * return: AlgoCaApi
 */
#define GET_ALGO_CA_API_SYMBOL_NAME "GetAlgoCaApi"
typedef AlgoCaApi *(*GetAlgoCaApiType)();
} // namespace OHOS::HDI::FaceAuth

#endif /* ALGO_CA_API_H */
