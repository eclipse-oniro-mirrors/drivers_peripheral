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

#include "v4_1/user_auth_interface_service.h"

#include <cinttypes>
#include <mutex>
#include <hdf_base.h>
#include "securec.h"
#include <set>
#include <string>

#include "iam_logger.h"
#include "iam_para2str.h"
#include "iam_ptr.h"
#include "useriam_common.h"
#include "user_auth_hdi.h"
#include "user_auth.h"
#include "tee_object_ex.h"
#undef LOG_TAG
#define LOG_TAG "USER_AUTH_HDI"
#include "client_application_node.h"

namespace OHOS {
namespace HDI {
namespace UserAuth {
namespace {
static std::mutex g_mutex;
static std::string g_localUdid;
const std::string SETTINGS_NAME = "settings";
constexpr uint32_t MAX_TOKEN_ALLOWABLE_DURATION = 24 * 60 * 60 * 1000;
constexpr uint32_t MAX_VALID_TYPES_BUFFER_SIZE = 256; // max auth types size (64 * 4 bytes)

enum UserAuthCallerType : int32_t {
    TOKEN_INVALID = -1,
    TOKEN_HAP = 0,
    TOKEN_NATIVE,
};
} // namespace

using namespace std;

extern "C" IUserAuthInterface *UserAuthInterfaceImplGetInstance(void)
{
    auto userAuthInterfaceService = new (std::nothrow) UserAuthInterfaceService();
    if (userAuthInterfaceService == nullptr) {
        IAM_LOGE("userAuthInterfaceService is nullptr");
        return nullptr;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    ResultCode teeRet = OHOS::HDI::UserAuth::TeeInit();
    if (teeRet != RESULT_SUCCESS) {
        IAM_LOGE("TeeInit failed, result=%{public}d", teeRet);
    }
    ResultCode initRet = DoInit();
    if (initRet != RESULT_SUCCESS) {
        IAM_LOGE("DoInit failed, result=%{public}d", initRet);
    }
    return userAuthInterfaceService;
}

int32_t UserAuthInterfaceService::Init(const std::string &deviceUdid)
{
    IAM_LOGI("start");
    std::lock_guard<std::mutex> lock(g_mutex);
    ResultCode teeRet = OHOS::HDI::UserAuth::TeeInit();
    if (teeRet != RESULT_SUCCESS) {
        IAM_LOGE("TeeInit failed, result=%{public}d", teeRet);
    }
    g_localUdid = deviceUdid;
    //Should be implemented in trusted environment.
    bool ret = DoSetLocalUdid(g_localUdid.c_str());
    IF_TRUE_LOGE_AND_RETURN_VAL(!ret, HDF_FAILURE);
    DoClose();
    return DoInit();
}

static bool CopyScheduleInfo(const CoAuthSchedule *in, HdiScheduleInfo *out)
{
    IAM_LOGI("start");
    if (in->executorSize == 0 || in->executorSize > MAX_EXECUTOR_SIZE ||
        (in->templateIds.data == NULL && in->templateIds.len != 0)) {
        IAM_LOGE("executorSize is zero");
        return false;
    }
    out->executorIndexes.clear();
    out->templateIds.clear();
    out->scheduleId = in->scheduleId;
    out->authType = static_cast<AuthType>(in->authType);
    for (uint32_t i = 0; i < in->templateIds.len; ++i) {
        out->templateIds.push_back(in->templateIds.data[i]);
    }
    out->executorMatcher = static_cast<uint32_t>(in->executors[0].executorMatcher);
    out->scheduleMode = static_cast<ScheduleMode>(in->scheduleMode);
    for (uint32_t i = 0; i < in->executorSize; ++i) {
        out->executorIndexes.push_back(in->executors[i].executorIndex);
    }
    out->executorMessages.clear();
    return true;
}

static bool CopyScheduleInfoEx(const CoAuthScheduleEx *in, HdiScheduleInfo *out)
{
    IAM_LOGI("start");
    const CoAuthSchedule *scheduleOrigin = &in->scheduleInfo;
    if (scheduleOrigin->executorSize == 0 || scheduleOrigin->executorSize > MAX_EXECUTOR_SIZE ||
        (scheduleOrigin->templateIds.data == NULL && scheduleOrigin->templateIds.len != 0)) {
        IAM_LOGE("executorSize is zero");
        return false;
    }
    out->executorIndexes.clear();
    out->templateIds.clear();
    out->scheduleId = scheduleOrigin->scheduleId;
    out->authType = static_cast<AuthType>(scheduleOrigin->authType);
    for (uint32_t i = 0; i < scheduleOrigin->templateIds.len; ++i) {
        out->templateIds.push_back(scheduleOrigin->templateIds.data[i]);
    }
    out->executorMatcher = static_cast<uint32_t>(scheduleOrigin->executors[0].executorMatcher);
    out->scheduleMode = static_cast<ScheduleMode>(scheduleOrigin->scheduleMode);
    out->executorMessages.resize(scheduleOrigin->executorSize);
    for (uint32_t i = 0; i < scheduleOrigin->executorSize; ++i) {
        out->executorIndexes.push_back(scheduleOrigin->executors[i].executorIndex);
        out->executorMessages[i].resize(MAX_EXECUTOR_MSG_LEN);
        if (memcpy_s(out->executorMessages[i].data(), MAX_EXECUTOR_MSG_LEN,
            in->executorMessages[i].data, in->executorMessages[i].len) != EOK) {
            IAM_LOGE("memcpy failed");
            out->executorMessages.clear();
            return false;
        }
        out->executorMessages[i].resize(in->executorMessages[i].len);
    }

    return true;
}

static int32_t SetBufferToAttribute(Attribute *attribute, AttributeKey key, Buffer *buf)
{
    if ((attribute == NULL) || !IsBufferValid(buf)) {
        LOG_ERROR("SetBufferToAttribute bad param!");
        return RESULT_BAD_PARAM;
    }
    Uint8Array uint8Array = {
        .data = buf->buf,
        .len = buf->contentSize,
    };
    return SetAttributeUint8Array(attribute, key, uint8Array);
}

static int32_t SetAttributeToAbandonMsg(HdiScheduleInfo &info, uint64_t scheduleId, Buffer *oldRootSecret,
    Buffer *newRootSecret)
{
    IF_TRUE_LOGE_AND_RETURN_VAL(oldRootSecret == nullptr, RESULT_GENERAL_ERROR);
    IF_TRUE_LOGE_AND_RETURN_VAL(newRootSecret == nullptr, RESULT_GENERAL_ERROR);

    Attribute *attribute = CreateEmptyAttribute();
    IF_TRUE_LOGE_AND_RETURN_VAL(attribute == nullptr, RESULT_GENERAL_ERROR);
    ResultCode ret = RESULT_GENERAL_ERROR;
    do {
        Uint64Array templateIdsIn = {info.templateIds.data(), info.templateIds.size()};
        if (SetAttributeUint64Array(attribute, ATTR_TEMPLATE_ID_LIST, templateIdsIn) != RESULT_SUCCESS) {
            IAM_LOGE("SetAttributeUint64Array templateIdsIn failed");
            break;
        }
        if (SetAttributeUint64(attribute, ATTR_SCHEDULE_ID, scheduleId) != RESULT_SUCCESS) {
            IAM_LOGE("SetAttributeUint64 scheduleId failed");
            break;
        }
        if (SetBufferToAttribute(attribute, ATTR_OLD_ROOT_SECRET, oldRootSecret) != RESULT_SUCCESS) {
            IAM_LOGE("SetAttributeUint64 old root secret failed");
            break;
        }
        if (SetBufferToAttribute(attribute, ATTR_ROOT_SECRET, newRootSecret) != RESULT_SUCCESS) {
            IAM_LOGE("SetAttributeUint64 new root secret failed");
            break;
        }
        info.executorMessages.resize(1);
        info.executorMessages[0].resize(MAX_EXECUTOR_MSG_LEN);
        Uint8Array retExtraInfo = { info.executorMessages[0].data(), MAX_EXECUTOR_MSG_LEN };
        SignParam signParam = { .needSignature = true, .keyType = KEY_TYPE_EXECUTOR };
        //Should be implemented in trusted environment.
        if (DoGetAttributeExecutorMsg(attribute, &retExtraInfo, signParam) != RESULT_SUCCESS) {
            IAM_LOGE("DoGetAttributeExecutorMsg failed");
            info.executorMessages.clear();
            break;
        }
        info.executorMessages[0].resize(retExtraInfo.len);
        ret = RESULT_SUCCESS;
    } while (0);

    FreeAttribute(&attribute);
    return ret;
}

static int32_t CopyAuthParamToHal(uint64_t contextId, const HdiAuthParamExt &param, AuthParamHal &paramHal)
{
    paramHal.contextId = contextId;
    paramHal.userId = param.baseParam.userId;
    paramHal.authType = static_cast<int32_t>(param.authType);
    paramHal.authTrustLevel = param.baseParam.authTrustLevel;
    if (!param.baseParam.challenge.empty() && memcpy_s(paramHal.challenge, CHALLENGE_LEN,
        param.baseParam.challenge.data(), param.baseParam.challenge.size()) != EOK) {
        IAM_LOGE("challenge copy failed");
        return RESULT_BAD_COPY;
    }
    paramHal.authIntent = param.authIntent;
    paramHal.isExpiredReturnSuccess = false;
    if (param.baseParam.callerType == TOKEN_HAP &&
        (param.baseParam.callerName.find(SETTINGS_NAME) != std::string::npos ||
        param.authIntent == HdiAuthIntent::UNLOCK)) {
        paramHal.isExpiredReturnSuccess = true;
    }
    if (!param.collectorUdid.empty()) {
        if (memcpy_s(paramHal.collectorUdid, sizeof(paramHal.collectorUdid),
            (uint8_t *)param.collectorUdid.c_str(), param.collectorUdid.length()) != EOK) {
            IAM_LOGE("collectorUdid copy failed");
            return RESULT_BAD_COPY;
        }
    }
    return RESULT_SUCCESS;
}

static int32_t BeginAuthenticationInner(uint64_t contextId, const HdiAuthParamExt &param,
    std::vector<HdiScheduleInfo> &infos)
{
    infos.clear();
    AuthParamHal paramHal = {};
    int32_t ret = CopyAuthParamToHal(contextId, param, paramHal);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("copy CopyAuthParamToHal failed %{public}d", ret);
        return ret;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    LinkedList *schedulesGet = nullptr;
    ret = DoGenerateSolutionFunc(paramHal, &schedulesGet);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("generate solution failed %{public}d", ret);
        return ret;
    }
    if (schedulesGet == nullptr) {
        IAM_LOGE("get null schedule");
        return RESULT_GENERAL_ERROR;
    }
    LinkedListNode *tempNode = schedulesGet->head;
    while (tempNode != nullptr) {
        if (tempNode->data == nullptr) {
            IAM_LOGE("node data is invalid");
            DestroyLinkedList(schedulesGet);
            return RESULT_UNKNOWN;
        }
        HdiScheduleInfo temp = {};
        auto coAuthSchedule = static_cast<CoAuthScheduleEx *>(tempNode->data);
        if (!CopyScheduleInfoEx(coAuthSchedule, &temp)) {
            infos.clear();
            IAM_LOGE("copy schedule info failed");
            DestroyLinkedList(schedulesGet);
            return RESULT_GENERAL_ERROR;
        }
        infos.push_back(temp);
        tempNode = tempNode->next;
    }
    DestroyLinkedList(schedulesGet);
    return ret;
}

int32_t UserAuthInterfaceService::BeginAuthentication(uint64_t contextId, const HdiAuthParam &param,
    std::vector<HdiScheduleInfo> &infos)
{
    IAM_LOGI("start");
    HdiAuthParamExt paramExt = {
        .baseParam = {
            .userId = param.baseParam.userId,
            .authTrustLevel = param.baseParam.authTrustLevel,
            .executorSensorHint = param.baseParam.executorSensorHint,
            .challenge = param.baseParam.challenge,
            .callerName = param.baseParam.callerName,
            .callerType = param.baseParam.callerType,
            .apiVersion = param.baseParam.apiVersion,
        },
        .authType = param.authType,
        .authIntent = param.authIntent,
        .isOsAccountVerified = param.isOsAccountVerified,
        .collectorUdid = param.collectorUdid,
        .credentialIdList = {},
    };
    return BeginAuthenticationInner(contextId, paramExt, infos);
}

int32_t UserAuthInterfaceService::BeginAuthenticationExt(uint64_t contextId, const HdiAuthParamExt &param,
    std::vector<HdiScheduleInfo> &infos)
{
    IAM_LOGI("start");
    return BeginAuthenticationInner(contextId, param, infos);
}

int32_t UserAuthInterfaceService::GetAllUserInfo(std::vector<UserInfo> &userInfos)
{
    IAM_LOGI("GetAllUserInfo mock start");
    static_cast<void>(userInfos);

    return RESULT_SUCCESS;
}

__attribute__((no_sanitize("unsigned-integer-overflow")))
static void LogTokenFingerprint(const char *tag, const std::vector<uint8_t> &token)
{
    uint64_t hash = 1469598103934665603ULL;
    for (uint8_t byte : token) {
        hash ^= static_cast<uint64_t>(byte);
        hash *= 1099511628211ULL;
    }
    IAM_LOGI("token fp %{public}s len=%{public}zu fnv=%{public}016llx", tag, token.size(),
        static_cast<unsigned long long>(hash));
}

static int32_t CopyAuthResult(AuthResult &infoIn, UserAuthTokenHal &authTokenIn, HdiAuthResultInfo &infoOut,
    HdiEnrolledState &enrolledStateOut)
{
    IAM_LOGI("start");
    infoOut.result = infoIn.result;
    infoOut.remainAttempts = infoIn.remainTimes;
    infoOut.lockoutDuration = infoIn.freezingTime;
    enrolledStateOut.credentialDigest = infoIn.credentialDigest;
    enrolledStateOut.credentialCount = infoIn.credentialCount;
    infoOut.pinExpiredInfo = infoIn.pinExpiredInfo;
    if (infoOut.result == RESULT_SUCCESS) {
        infoOut.userId = infoIn.userId;
        infoOut.credentialId = infoIn.credentialId;
        IAM_LOGI("matched userId: %{public}d, credentialId: %{public}s.",
            infoOut.userId, GET_MASKED_STRING(infoOut.credentialId).c_str());
        infoOut.token.resize(sizeof(UserAuthTokenHal));
        if (memcpy_s(infoOut.token.data(), infoOut.token.size(), &authTokenIn, sizeof(UserAuthTokenHal)) != EOK) {
                IAM_LOGE("copy authToken failed");
                infoOut.token.clear();
                return RESULT_BAD_COPY;
        }
        LogTokenFingerprint("auth-out", infoOut.token);
        if (IsBufferValid(infoIn.rootSecret)) {
            infoOut.rootSecret.resize(infoIn.rootSecret->contentSize);
            if (memcpy_s(infoOut.rootSecret.data(), infoOut.rootSecret.size(),
                infoIn.rootSecret->buf, infoIn.rootSecret->contentSize) != EOK) {
                IAM_LOGE("copy secret failed");
                infoOut.rootSecret.clear();
                infoOut.token.clear();
                return RESULT_BAD_COPY;
            }
        }
    }
    if (IsBufferValid(infoIn.remoteAuthResultMsg)) {
        IAM_LOGI("remoteAuthResultMsg success, contentSize: %{public}d.", infoIn.remoteAuthResultMsg->contentSize);
        infoOut.remoteAuthResultMsg.resize(infoIn.remoteAuthResultMsg->contentSize);
        if (memcpy_s(infoOut.remoteAuthResultMsg.data(), infoOut.remoteAuthResultMsg.size(),
            infoIn.remoteAuthResultMsg->buf, infoIn.remoteAuthResultMsg->contentSize) != EOK) {
            IAM_LOGE("copy remoteAuthResultMsg failed");
            infoOut.remoteAuthResultMsg.clear();
            infoOut.rootSecret.clear();
            infoOut.token.clear();
            return RESULT_BAD_COPY;
        }
    }
    infoOut.userId = infoIn.userId;
    IAM_LOGI("matched userId: %{public}d.", infoOut.userId);
    return RESULT_SUCCESS;
}

static void DestroyAuthResult1(AuthResult *authResult)
{
    if (authResult == NULL) {
        return;
    }
    DestoryBuffer(authResult->rootSecret);
    DestoryBuffer(authResult->remoteAuthResultMsg);
    (void)memset_s(authResult, sizeof(AuthResult), 0, sizeof(AuthResult));
}

static ResultCode DeserializeAuthResultInfoMsgs(const uint8_t *ptr, uint32_t remainingSize, uint32_t executorMsgCount,
    uint32_t authPropMode, HdiAuthResultInfo &info)
{
    for (uint32_t i = 0; i < executorMsgCount; i++) {
        // executorIndex
        if (remainingSize < sizeof(uint64_t)) {
            IAM_LOGE("Invalid buffer size for executorIndex");
            return RESULT_GENERAL_ERROR;
        }
        uint64_t executorIndex = 0;
        if (memcpy_s(&executorIndex, sizeof(uint64_t), ptr, sizeof(uint64_t)) != EOK) {
            IAM_LOGE("Copy executorIndex failed");
            return RESULT_BAD_COPY;
        }
        ptr += sizeof(uint64_t);
        remainingSize -= sizeof(uint64_t);

        // msgSize
        if (remainingSize < sizeof(uint32_t)) {
            IAM_LOGE("Invalid buffer size for msgSize");
            return RESULT_GENERAL_ERROR;
        }
        uint32_t msgSize = 0;
        if (memcpy_s(&msgSize, sizeof(uint32_t), ptr, sizeof(uint32_t)) != EOK) {
            IAM_LOGE("Copy msgSize failed");
            return RESULT_BAD_COPY;
        }
        ptr += sizeof(uint32_t);
        remainingSize -= sizeof(uint32_t);

        // msgData
        if (remainingSize < msgSize || msgSize == 0) {
            IAM_LOGE("Invalid buffer size for msgData");
            return RESULT_GENERAL_ERROR;
        }

        HdiExecutorSendMsg msg = {};
        msg.executorIndex = executorIndex;
        msg.commandId = authPropMode;
        msg.msg.resize(msgSize);
        if (memcpy_s(msg.msg.data(), msgSize, ptr, msgSize) != EOK) {
            IAM_LOGE("Copy msgData failed");
            msg.msg.clear();
            return RESULT_BAD_COPY;
        }
        ptr += msgSize;
        remainingSize -= msgSize;
        info.msgs.push_back(msg);
    }
    return RESULT_SUCCESS;
}

/**
 * Deserialize executor msgs Buffer HdiAuthResultInfo
 * format [authPropMode][count][executorIndex1][msgSize1][msgData1]...
 */
static ResultCode DeserializeExecutorMsg(const Buffer *executorMsgsBuffer, uint32_t executorMsgCount,
    HdiAuthResultInfo &info)
{
    if (executorMsgsBuffer == NULL || executorMsgsBuffer->contentSize == 0 || executorMsgCount == 0) {
        return RESULT_SUCCESS;
    }

    const uint8_t *ptr = executorMsgsBuffer->buf;
    uint32_t remainingSize = executorMsgsBuffer->contentSize;
    if (remainingSize < sizeof(int32_t)) {
        IAM_LOGE("Invalid buffer size for authPropMode");
        return RESULT_GENERAL_ERROR;
    }
    int32_t authPropMode = 0;
    if (memcpy_s(&authPropMode, sizeof(int32_t), ptr, sizeof(int32_t)) != EOK) {
        IAM_LOGE("Copy authPropMode failed");
        return RESULT_BAD_COPY;
    }
    ptr += sizeof(int32_t);
    remainingSize -= sizeof(int32_t);

    if (remainingSize < sizeof(uint32_t)) {
        IAM_LOGE("Invalid buffer size for count");
        return RESULT_GENERAL_ERROR;
    }
    uint32_t count = 0;
    if (memcpy_s(&count, sizeof(uint32_t), ptr, sizeof(uint32_t)) != EOK) {
        IAM_LOGE("Copy count failed");
        return RESULT_BAD_COPY;
    }
    ptr += sizeof(uint32_t);
    remainingSize -= sizeof(uint32_t);

    if (count != executorMsgCount) {
        IAM_LOGE("Count mismatch: expected %{public}u, got %{public}u", executorMsgCount, count);
        return RESULT_GENERAL_ERROR;
    }

    if (DeserializeAuthResultInfoMsgs(ptr, remainingSize, executorMsgCount, authPropMode, info) != RESULT_SUCCESS) {
        IAM_LOGE("DeserializeAuthResultInfoMsgs failed");
        return RESULT_BAD_COPY;
    }

    return RESULT_SUCCESS;
}

int32_t UserAuthInterfaceService::UpdateAuthenticationResult(uint64_t contextId,
    const std::vector<uint8_t> &scheduleResult, HdiAuthResultInfo &info, HdiEnrolledState &enrolledState)
{
    IAM_LOGI("start");
    if (scheduleResult.size() == 0) {
        IAM_LOGE("param is invalid");
        DoDestroyContextbyId(contextId);
        return RESULT_BAD_PARAM;
    }
    Buffer *scheduleResultBuffer = CreateBufferByData(&scheduleResult[0], scheduleResult.size());
    if (!IsBufferValid(scheduleResultBuffer)) {
        IAM_LOGE("scheduleTokenBuffer is invalid");
        DoDestroyContextbyId(contextId);
        return RESULT_NO_MEMORY;
    }

    UserAuthTokenHal authTokenHal = {};
    UpdateAuthResultOutParam outParam = {};
    std::lock_guard<std::mutex> lock(g_mutex);
    int32_t ret = DoUpdateAuthenticationResult(contextId, scheduleResultBuffer, &authTokenHal, &outParam);
    DestoryBuffer(scheduleResultBuffer);

    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("DoUpdateAuthenticationResult failed, ret:%{public}d", ret);
        DestroyAuthResult1(&outParam.authResult);
        Free(outParam.executorMsgsBuffer.buf);
        return ret;
    }

    ret = CopyAuthResult(outParam.authResult, authTokenHal, info, enrolledState);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("Copy auth result failed");
        DestroyAuthResult1(&outParam.authResult);
        Free(outParam.executorMsgsBuffer.buf);
        return ret;
    }

    if (outParam.executorMsgCount > 0) {
        ret = DeserializeExecutorMsg(&outParam.executorMsgsBuffer, outParam.executorMsgCount, info);
        if (ret != RESULT_SUCCESS) {
            IAM_LOGE("DeserializeExecutorMsg failed");
            DestroyAuthResult1(&outParam.authResult);
            Free(outParam.executorMsgsBuffer.buf);
            return ret;
        }
    }
    DestroyAuthResult1(&outParam.authResult);
    Free(outParam.executorMsgsBuffer.buf);
    IAM_LOGI("success");
    return RESULT_SUCCESS;
}

int32_t UserAuthInterfaceService::CancelAuthentication(uint64_t contextId)
{
    IAM_LOGI("start");
    std::lock_guard<std::mutex> lock(g_mutex);
    //Should be implemented in trusted environment.
    return DoDestroyContextbyId(contextId);
}

int32_t UserAuthInterfaceService::BeginIdentification(uint64_t contextId, int32_t authType,
    const std::vector<uint8_t> &challenge, uint32_t executorSensorHint, HdiScheduleInfo &scheduleInfo)
{
    IAM_LOGI("start");
    if (authType == PIN) {
        IAM_LOGE("param is invalid");
        return RESULT_BAD_PARAM;
    }
    IdentifyParam param = {};
    param.contextId = contextId;
    param.authType = static_cast<uint32_t>(authType);
    param.executorSensorHint = executorSensorHint;
    if (!challenge.empty() && memcpy_s(param.challenge, CHALLENGE_LEN, challenge.data(), challenge.size()) != EOK) {
        IAM_LOGE("challenge copy failed");
        return RESULT_BAD_COPY;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    LinkedList *scheduleGet = nullptr;
    //Should be implemented in trusted environment.
    int32_t ret = DoIdentifyNew(param, &scheduleGet);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("generate solution failed");
        return ret;
    }
    if (scheduleGet == nullptr) {
        IAM_LOGE("get null schedule");
        return RESULT_GENERAL_ERROR;
    }
    if (scheduleGet->head == nullptr || scheduleGet->head->data == nullptr) {
        IAM_LOGE("scheduleGet is invalid");
        DestroyLinkedList(scheduleGet);
        return RESULT_UNKNOWN;
    }
    auto data = static_cast<CoAuthSchedule *>(scheduleGet->head->data);
    if (!CopyScheduleInfo(data, &scheduleInfo)) {
        IAM_LOGE("copy schedule failed");
        ret = RESULT_BAD_COPY;
    }
    DestroyLinkedList(scheduleGet);
    return ret;
}

int32_t UserAuthInterfaceService::UpdateIdentificationResult(uint64_t contextId,
    const std::vector<uint8_t> &scheduleResult, IdentifyResultInfo &info)
{
    IAM_LOGI("start");
    if (scheduleResult.size() == 0) {
        IAM_LOGE("param is invalid");
        return RESULT_BAD_PARAM;
    }
    Buffer *scheduleResultBuffer = CreateBufferByData(&scheduleResult[0], scheduleResult.size());
    if (!IsBufferValid(scheduleResultBuffer)) {
        IAM_LOGE("scheduleTokenBuffer is invalid");
        return RESULT_NO_MEMORY;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    UserAuthTokenHal token = {};
    //Should be implemented in trusted environment.
    int32_t ret = DoUpdateIdentifyNew(contextId, scheduleResultBuffer, &info.userId, &token, &info.result);
    DestoryBuffer(scheduleResultBuffer);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("DoUpdateIdentify failed");
        return ret;
    }
    if (info.result == RESULT_SUCCESS) {
        info.token.resize(sizeof(UserAuthTokenHal));
        if (memcpy_s(info.token.data(), info.token.size(), &token, sizeof(token)) != EOK) {
            IAM_LOGE("copy authToken failed");
            info.token.clear();
            return RESULT_BAD_COPY;
        }
    }
    return RESULT_SUCCESS;
}

int32_t UserAuthInterfaceService::CancelIdentification(uint64_t contextId)
{
    IAM_LOGI("start");
    std::lock_guard<std::mutex> lock(g_mutex);
    //Should be implemented in trusted environment.
    return DoDestroyContextbyId(contextId);
}

int32_t UserAuthInterfaceService::GetAvailableStatus(int32_t userId, int32_t authType, uint32_t authTrustLevel,
    int32_t &checkResult)
{
    IAM_LOGI("start");
    std::lock_guard<std::mutex> lock(g_mutex);
    //Should be implemented in trusted environment.
    checkResult = DoGetAvailableStatusFunc(userId, authType, authTrustLevel);
    if (checkResult != RESULT_SUCCESS) {
        IAM_LOGE("GetAvailableStatusFunc failed");
    }
    return RESULT_SUCCESS;
}

int32_t UserAuthInterfaceService::GetValidSolution(int32_t userId, const std::vector<int32_t> &authTypes,
    uint32_t authTrustLevel, std::vector<int32_t> &validTypes)
{
    IAM_LOGI("start userId:%{public}d authTrustLevel:%{public}u", userId, authTrustLevel);
    validTypes.clear();

    if (authTypes.empty()) {
        IAM_LOGE("authTypes is empty");
        return RESULT_BAD_PARAM;
    }

    Buffer *authTypeBuffer = CreateBufferByData(
        reinterpret_cast<const uint8_t *>(authTypes.data()),
        authTypes.size() * sizeof(int32_t));
    if (authTypeBuffer == nullptr) {
        IAM_LOGE("create authTypeBuffer failed");
        return RESULT_NO_MEMORY;
    }

    Buffer *validTypeBuffer = CreateBufferBySize(MAX_VALID_TYPES_BUFFER_SIZE);
    if (validTypeBuffer == nullptr) {
        IAM_LOGE("create validTypeBuffer failed");
        DestoryBuffer(authTypeBuffer);
        return RESULT_NO_MEMORY;
    }

    std::lock_guard<std::mutex> lock(g_mutex);
    int32_t ret = DoGetValidSolution(userId, authTypeBuffer, authTrustLevel, validTypeBuffer);
    DestoryBuffer(authTypeBuffer);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("DoGetValidSolution failed, ret:%{public}d", ret);
        DestoryBuffer(validTypeBuffer);
        return ret;
    }

    if (!IsBufferValid(validTypeBuffer) || validTypeBuffer->contentSize == 0) {
        IAM_LOGE("validTypeBuffer is invalid or empty");
        DestoryBuffer(validTypeBuffer);
        return RESULT_GENERAL_ERROR;
    }

    uint32_t validTypeCount = validTypeBuffer->contentSize / sizeof(int32_t);
    if (validTypeCount == 0) {
        IAM_LOGE("no auth type valid");
        DestoryBuffer(validTypeBuffer);
        return RESULT_GENERAL_ERROR;
    }

    validTypes.resize(validTypeCount);
    if (memcpy_s(validTypes.data(), validTypeBuffer->contentSize,
                 validTypeBuffer->buf, validTypeBuffer->contentSize) != EOK) {
        IAM_LOGE("validTypes copy failed");
        DestoryBuffer(validTypeBuffer);
        return RESULT_BAD_COPY;
    }

    DestoryBuffer(validTypeBuffer);
    IAM_LOGI("success, validTypes size:%{public}u", validTypeCount);
    return RESULT_SUCCESS;
}

int32_t UserAuthInterfaceService::OpenSession(int32_t userId, std::vector<uint8_t> &challenge)
{
    IAM_LOGI("start");
    std::lock_guard<std::mutex> lock(g_mutex);
    challenge.resize(CHALLENGE_LEN);
    //Should be implemented in trusted environment.
    int32_t ret = DoOpenEditSession(userId, challenge.data(), challenge.size());
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("failed to open session");
        challenge.clear();
    }
    return ret;
}

int32_t UserAuthInterfaceService::CloseSession(int32_t userId)
{
    IAM_LOGI("start");
    std::lock_guard<std::mutex> lock(g_mutex);
    //Should be implemented in trusted environment.
    int32_t ret = DoCloseEditSession();
    return ret;
}

static int32_t FillPermissionCheckParam(const std::vector<uint8_t> &authToken, const HdiEnrollParamExt &param,
    PermissionCheckParam *checkParam)
{
    IAM_LOGI("start");
    if ((authToken.size() != sizeof(UserAuthTokenHal) && authToken.size() != 0) ||
        checkParam == NULL) {
        IAM_LOGE("authToken len is invalid");
        return RESULT_BAD_PARAM;
    }
    if (authToken.size() == sizeof(UserAuthTokenHal) &&
        memcpy_s(checkParam->token, AUTH_TOKEN_LEN, &authToken[0], authToken.size()) != EOK) {
        return RESULT_BAD_COPY;
    }
    checkParam->authType = param.authType;
    checkParam->userId = param.userId;
    checkParam->executorSensorHint = param.executorSensorHint;
    checkParam->userType = param.userType;

    return RESULT_SUCCESS;
}

static int32_t BeginEnrollmentInner(
    const std::vector<uint8_t> &authToken, const HdiEnrollParamExt &param, HdiScheduleInfo &info)
{
    PermissionCheckParam checkParam = {};
    int32_t ret = FillPermissionCheckParam(authToken, param, &checkParam);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("FillPermissionCheckParam failed, ret:%{public}d", ret);
        return ret;
    }

    CoAuthScheduleEx scheduleInfo = {};
    ret = DoBeginEnrollment(&checkParam, &scheduleInfo);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("DoBeginEnrollment failed");
        //Should be implemented in trusted environment.
        DoBreakOffCoauthSchedule();
        return ret;
    }

    if (!CopyScheduleInfoEx(&scheduleInfo, &info)) {
        IAM_LOGE("copy schedule info failed");
        //Should be implemented in trusted environment.
        DoBreakOffCoauthSchedule();
        return RESULT_BAD_COPY;
    }
    IAM_LOGI("end");
    return ret;
}

int32_t UserAuthInterfaceService::BeginEnrollment(
    const std::vector<uint8_t> &authToken, const HdiEnrollParam &param, HdiScheduleInfo &info)
{
    IAM_LOGI("start");
    HdiEnrollParamExt paramExt = {
        .authType = param.authType,
        .executorSensorHint = param.executorSensorHint,
        .callerName = param.callerName,
        .callerType = param.callerType,
        .apiVersion = param.apiVersion,
        .userId = param.userId,
        .userType = param.userType,
        .authSubType = param.authSubType,
        .additionalInfo = "",
    };
    return BeginEnrollmentInner(authToken, paramExt, info);
}

int32_t UserAuthInterfaceService::BeginEnrollmentExt(
    const std::vector<uint8_t> &authToken, const HdiEnrollParamExt &param, HdiScheduleInfo &info)
{
    IAM_LOGI("start");
    LogTokenFingerprint("enroll-in", authToken);
    return BeginEnrollmentInner(authToken, param, info);
}

int32_t UserAuthInterfaceService::CancelEnrollment(int32_t userId)
{
    IAM_LOGI("start");
    std::lock_guard<std::mutex> lock(g_mutex);
    //Should be implemented in trusted environment.
    DoBreakOffCoauthSchedule();
    return RESULT_SUCCESS;
}

static void CopyCredentialInfoEx(const CredentialInfoHalEx &in, HdiCredentialInfo &out)
{
    out.authType = static_cast<AuthType>(in.origin.authType);
    out.authSubType = in.origin.credentialType;
    out.credentialId = in.origin.credentialId;
    out.templateId = in.origin.templateId;
    out.executorMatcher = in.origin.executorMatcher;
    out.executorSensorHint = in.origin.executorSensorHint;
    out.executorIndex = in.executorIndex;
    out.isAbandoned = in.origin.isAbandoned;
    out.validityPeriod = in.validityPeriod;
}

static bool CheckUpdateCredentialOutput(const UpdateCredentialOutputEx &output)
{
    if (!IsBufferValid(output.rootSecret) || !IsBufferValid(output.oldRootSecret) ||
        !IsBufferValid(output.authToken)) {
        IAM_LOGE("update output buffer is invalid");
        return false;
    }
    if (output.rootSecret->contentSize < ROOT_SECRET_LEN ||
        output.oldRootSecret->contentSize < ROOT_SECRET_LEN ||
        output.authToken->contentSize < AUTH_TOKEN_LEN) {
        IAM_LOGE("update output buffer size is not enough");
        return false;
    }
    return true;
}

static int32_t GetUpdateResult(int32_t userId, HdiEnrollResultInfo &info, Buffer *scheduleResultBuffer)
{
    UpdateCredentialOutputEx output = {};
    //Should be implemented in trusted environment.
    int32_t ret = DoUpdateCredentialFunc(userId, scheduleResultBuffer, &output);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("DoUpdateCredentialFunc failed, ret = %{public}d", ret);
        goto EXIT;
    }
    /* Only update pin have oldRootSecret and rootSecret */
    if (!CheckUpdateCredentialOutput(output)) {
        ret = RESULT_GENERAL_ERROR;
        goto EXIT;
    }
    info.rootSecret.resize(ROOT_SECRET_LEN);
    if (memcpy_s(info.rootSecret.data(), ROOT_SECRET_LEN, output.rootSecret->buf, ROOT_SECRET_LEN) != EOK) {
        IAM_LOGE("failed to copy rootSecret");
        ret = RESULT_BAD_COPY;
        goto ERROR;
    }
    info.oldRootSecret.resize(ROOT_SECRET_LEN);
    if (memcpy_s(info.oldRootSecret.data(), ROOT_SECRET_LEN, output.oldRootSecret->buf, ROOT_SECRET_LEN) != EOK) {
        IAM_LOGE("failed to copy oldRootSecret");
        ret = RESULT_BAD_COPY;
        goto ERROR;
    }
    info.authToken.resize(AUTH_TOKEN_LEN);
    if (memcpy_s(info.authToken.data(), AUTH_TOKEN_LEN, output.authToken->buf, AUTH_TOKEN_LEN) != EOK) {
        IAM_LOGE("failed to copy authToken");
        ret = RESULT_BAD_COPY;
        goto ERROR;
    }
    info.credentialId = output.credentialId;
    CopyCredentialInfoEx(output.deletedCredential, info.oldInfo);
    goto EXIT;

ERROR:
    (void)memset_s(info.rootSecret.data(), info.rootSecret.size(), 0, info.rootSecret.size());
    info.rootSecret.clear();
    (void)memset_s(info.oldRootSecret.data(), info.oldRootSecret.size(), 0, info.oldRootSecret.size());
    info.oldRootSecret.clear();
    (void)memset_s(info.authToken.data(), info.authToken.size(), 0, info.authToken.size());
    info.authToken.clear();

EXIT:
    DestoryBuffer(output.rootSecret);
    DestoryBuffer(output.oldRootSecret);
    DestoryBuffer(output.authToken);
    return ret;
}

static int32_t GetEnrollResult(int32_t userId, HdiEnrollResultInfo &info, Buffer *scheduleResultBuffer)
{
    Buffer *authToken = nullptr;
    Buffer *rootSecret = nullptr;
    //Should be implemented in trusted environment.
    int32_t ret = DoAddCredentialFunc(userId, scheduleResultBuffer, &info.credentialId, &rootSecret, &authToken);
    if (ret == RESULT_SUCCESS) {
        /* Only enroll pin have authToken and rootSecret */
        if (IsBufferValid(authToken) && authToken->contentSize > 0) {
            info.authToken.resize(authToken->contentSize);
            if (memcpy_s(info.authToken.data(), info.authToken.size(), authToken->buf, authToken->contentSize) != EOK) {
                IAM_LOGE("failed to copy authToken");
                info.authToken.clear();
                DestoryBuffer(authToken);
                DestoryBuffer(rootSecret);
                return RESULT_BAD_COPY;
            }
        }
        if (IsBufferValid(rootSecret) && rootSecret->contentSize > 0) {
            info.rootSecret.resize(rootSecret->contentSize);
            if (memcpy_s(info.rootSecret.data(), info.rootSecret.size(), rootSecret->buf,
                rootSecret->contentSize) != EOK) {
                IAM_LOGE("failed to copy rootSecret");
                info.rootSecret.clear();
                ret = RESULT_BAD_COPY;
            }
        }
    }
    DestoryBuffer(authToken);
    DestoryBuffer(rootSecret);
    return ret;
}

int32_t UserAuthInterfaceService::UpdateEnrollmentResult(int32_t userId, const std::vector<uint8_t> &scheduleResult,
    HdiEnrollResultInfo &info)
{
    IAM_LOGI("start");
    if (scheduleResult.size() == 0) {
        IAM_LOGE("enrollToken is invalid");
        return RESULT_BAD_PARAM;
    }
    Buffer *scheduleResultBuffer = CreateBufferByData(&scheduleResult[0], scheduleResult.size());
    if (scheduleResultBuffer == nullptr) {
        IAM_LOGE("scheduleTokenBuffer is null");
        return RESULT_NO_MEMORY;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    ScheduleType scheduleType;
    //Should be implemented in trusted environment.
    int32_t ret = DoGetScheduleType(&scheduleType);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("get isUpdate failed");
        DestoryBuffer(scheduleResultBuffer);
        return ret;
    }
    if (scheduleType == SCHEDULE_TYPE_UPDATE) {
        ret = GetUpdateResult(userId, info, scheduleResultBuffer);
        if (ret != RESULT_SUCCESS) {
            IAM_LOGE("GetUpdateResult failed");
        }
    } else if (scheduleType == SCHEDULE_TYPE_ENROLL) {
        ret = GetEnrollResult(userId, info, scheduleResultBuffer);
        if (ret != RESULT_SUCCESS) {
            IAM_LOGE("GetEnrollResult failed");
        }
    }

    DestoryBuffer(scheduleResultBuffer);
    return ret;
}

static void FreeOperateResultScheduleInfo(CoAuthSchedule *schedule)
{
    if (schedule == nullptr) {
        return;
    }
    if (schedule->templateIds.data != nullptr) {
        Free(schedule->templateIds.data);
        schedule->templateIds.data = nullptr;
    }
}

static void CopyCredentialOpeateResultEx(OperateResultEx &in, HdiCredentialOperateResult &out)
{
    out.operateType = static_cast<HdiCredentialOperateType>(in.operateType);
    if (in.operateType == DELETE_CREDENTIAL) {
        for (uint32_t index = 0; index < in.credentialCount && index < MAX_CREDENTIAL_NUM_OF_ENROLL; index++) {
            HdiCredentialInfo credentialInfo = {};
            CopyCredentialInfoEx(in.credentialInfos[index], credentialInfo);
            out.credentialInfos.push_back(credentialInfo);
        }
    } else if (in.operateType == ABANDON_CREDENTIAL) {
        CopyScheduleInfo(&(in.scheduleInfo), &(out.scheduleInfo));
    }
}
int32_t UserAuthInterfaceService::DeleteCredential(int32_t userId, uint64_t credentialId,
    const std::vector<uint8_t> &authToken, HdiCredentialOperateResult &hdiOperateResult)
{
    IAM_LOGI("start");
    if (authToken.size() != sizeof(UserAuthTokenHal)) {
        IAM_LOGE("authToken len is invalid");
        return RESULT_BAD_PARAM;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    CredentialDeleteParam param = {};
    if (memcpy_s(param.token, AUTH_TOKEN_LEN, &authToken[0], authToken.size()) != EOK) {
        IAM_LOGE("param token copy failed");
        return RESULT_BAD_COPY;
    }
    param.userId = userId;
    param.credentialId = credentialId;

    OperateResultEx operateResult = {};
    //Should be implemented in trusted environment.
    int32_t ret = DoDeleteCredentialFunc(param, &operateResult);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("delete credential failed");
        //Should be implemented in trusted environment.
        DoBreakOffCoauthSchedule();
        DestoryBuffer(operateResult.oldRootSecret);
        DestoryBuffer(operateResult.newRootSecret);
        FreeOperateResultScheduleInfo(&operateResult.scheduleInfo);
        return ret;
    }

    CopyCredentialOpeateResultEx(operateResult, hdiOperateResult);
    if (operateResult.operateType == ABANDON_CREDENTIAL) {
        ret = SetAttributeToAbandonMsg(hdiOperateResult.scheduleInfo,
            hdiOperateResult.scheduleInfo.scheduleId, operateResult.oldRootSecret, operateResult.newRootSecret);
        if (ret != RESULT_SUCCESS) {
            IAM_LOGE("SetAttributeToAbandonMsg failed");
            //Should be implemented in trusted environment.
            DoBreakOffCoauthSchedule();
            DestoryBuffer(operateResult.oldRootSecret);
            DestoryBuffer(operateResult.newRootSecret);
            FreeOperateResultScheduleInfo(&operateResult.scheduleInfo);
            return ret;
        }
    }
    DestoryBuffer(operateResult.oldRootSecret);
    DestoryBuffer(operateResult.newRootSecret);
    FreeOperateResultScheduleInfo(&operateResult.scheduleInfo);
    return RESULT_SUCCESS;
}

int32_t UserAuthInterfaceService::GetCredential(int32_t userId, int32_t authType, std::vector<CredentialInfo> &infos)
{
    IAM_LOGI("start");
    std::lock_guard<std::mutex> lock(g_mutex);
    LinkedList *credList = nullptr;
    //Should be implemented in trusted environment.
    int32_t ret = DoQueryCredentialFunc(userId, authType, &credList);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("query credential failed");
        return ret;
    }
    if (credList == nullptr) {
        IAM_LOGE("credList is null");
        return RESULT_GENERAL_ERROR;
    }
    infos.reserve(credList->getSize(credList));
    LinkedListNode *temp = credList->head;
    CredentialInfo abandonCredential = {};
    bool hasAbandonedCredential = false;
    while (temp != nullptr) {
        if (temp->data == nullptr) {
            IAM_LOGE("list node is invalid");
            DestroyLinkedList(credList);
            return RESULT_UNKNOWN;
        }
        auto credentialHal = static_cast<CredentialInfoHalEx *>(temp->data);
        if (credentialHal->origin.isAbandoned) {
            if (!hasAbandonedCredential) {
                CopyCredentialInfoEx(*credentialHal, abandonCredential);
                hasAbandonedCredential = true;
            } else {
                IAM_LOGE("abandoned credential exceed limit");
                DestroyLinkedList(credList);
                return RESULT_GENERAL_ERROR;
            }
        } else {
            CredentialInfo credentialInfo = {};
            CopyCredentialInfoEx(*credentialHal, credentialInfo);
            infos.push_back(credentialInfo);
        }
        temp = temp->next;
    }
    if (hasAbandonedCredential) {
        infos.push_back(abandonCredential);
    }
    DestroyLinkedList(credList);
    return RESULT_SUCCESS;
}

int32_t UserAuthInterfaceService::GetUserInfo(int32_t userId, uint64_t &secureUid, int32_t &pinSubType,
    std::vector<EnrolledInfo> &infos)
{
    IAM_LOGI("start");
    std::lock_guard<std::mutex> lock(g_mutex);
    EnrolledInfoHal *enrolledInfoHals = nullptr;
    uint32_t num = 0;
    uint64_t pinSubTypeGet;
    //Should be implemented in trusted environment.
    int32_t ret = DoGetUserInfoFunc(userId, &secureUid, &pinSubTypeGet, &enrolledInfoHals, &num);
    if (ret == RESULT_NOT_FOUND) {
        IAM_LOGE("user not found");
        return RESULT_SUCCESS;
    }
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("get user info failed");
        return ret;
    }
    pinSubType = static_cast<PinSubType>(pinSubTypeGet);
    for (uint32_t i = 0; i < num; ++i) {
        EnrolledInfo enrolledInfo = {};
        enrolledInfo.authType = static_cast<AuthType>(enrolledInfoHals[i].authType);
        enrolledInfo.enrolledId = enrolledInfoHals[i].enrolledId;
        infos.push_back(enrolledInfo);
    }
    Free(enrolledInfoHals);
    return RESULT_SUCCESS;
}

static int32_t CopyCredentialInfoVectorFromLinklist(std::vector<V4_0::CredentialInfo> &credentialInfos,
    LinkedList *credList)
{
    if (!credList) {
        IAM_LOGE("list is null");
        return RESULT_UNKNOWN;
    }
    LinkedListNode *temp = credList->head;
    while (temp != nullptr) {
        if (temp->data == nullptr) {
            IAM_LOGE("list node is invalid");
            return RESULT_UNKNOWN;
        }
        auto credentialHal = static_cast<CredentialInfoHalEx *>(temp->data);
        V4_0::CredentialInfo credentialInfo = {};
        CopyCredentialInfoEx(*credentialHal, credentialInfo);
        credentialInfos.push_back(credentialInfo);
        temp = temp->next;
    }
    return RESULT_SUCCESS;
}

int32_t UserAuthInterfaceService::DeleteUser(int32_t userId, const std::vector<uint8_t> &authToken,
    std::vector<CredentialInfo> &deletedInfos, std::vector<uint8_t> &rootSecret)
{
    IAM_LOGI("start");
    if (authToken.size() != sizeof(UserAuthTokenHal)) {
        IAM_LOGE("authToken is invalid");
        return RESULT_VERIFY_TOKEN_FAIL;
    }
    UserAuthTokenHal authTokenStruct = {};
    if (memcpy_s(&authTokenStruct, sizeof(UserAuthTokenHal), &authToken[0], authToken.size()) != EOK) {
        IAM_LOGE("authTokenStruct copy failed");
        return RESULT_BAD_COPY;
    }

    LinkedList *credList = nullptr;
    Buffer *rootSecretBuff = (Buffer *)Malloc(sizeof(Buffer));
    if (rootSecretBuff == nullptr) {
        IAM_LOGE("rootSecretBuff malloc failed");
        return RESULT_NO_MEMORY;
    }
    int32_t ret = DoDeleteUser(userId, &authTokenStruct, &credList, rootSecretBuff);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("failed to delete user");
        DestoryBuffer(rootSecretBuff);
        return ret;
    }
    if (CopyCredentialInfoVectorFromLinklist(deletedInfos, credList)) {
        DestroyLinkedList(credList);
        DestoryBuffer(rootSecretBuff);
        return RESULT_UNKNOWN;
    }
    DestroyLinkedList(credList);

    // Validate the buffer before using contentSize as the copy bound.
    if (IsBufferValid(rootSecretBuff) && rootSecretBuff->contentSize > 0) {
        rootSecret.resize(rootSecretBuff->contentSize);
        if (memcpy_s(rootSecret.data(), rootSecret.size(), rootSecretBuff->buf,
            rootSecretBuff->contentSize) != EOK) {
            IAM_LOGE("rootSecret copy failed");
            ret = RESULT_BAD_COPY;
        }
    }
    DestoryBuffer(rootSecretBuff);
    return ret;
}

int32_t UserAuthInterfaceService::EnforceDeleteUser(int32_t userId, std::vector<CredentialInfo> &deletedInfos)
{
    IAM_LOGI("start");
    std::lock_guard<std::mutex> lock(g_mutex);
    LinkedList *credList = nullptr;
    //Should be implemented in trusted environment.
    int32_t ret = DoDeleteUserInfo(userId, &credList);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("query credential failed");
        return ret;
    }
    if (CopyCredentialInfoVectorFromLinklist(deletedInfos, credList)) {
        DestroyLinkedList(credList);
        return RESULT_UNKNOWN;
    }

    DestroyLinkedList(credList);
    return RESULT_SUCCESS;
}

static bool CopyExecutorInfo(const HdiExecutorRegisterInfo &in, ExecutorInfoHal &out)
{
    out.authType = in.authType;
    out.executorMatcher = in.executorMatcher;
    out.esl = in.esl;
    out.maxTemplateAcl = in.maxTemplateAcl;
    out.executorRole = in.executorRole;
    out.executorSensorHint = in.executorSensorHint;
    if (memcpy_s(out.pubKey, PUBLIC_KEY_LEN, &in.publicKey[0], in.publicKey.size()) != EOK) {
        IAM_LOGE("memcpy failed");
        return false;
    }

    std::string deviceUdid = in.deviceUdid;
    if (deviceUdid.empty()) {
        deviceUdid = g_localUdid;
    }

    if (memcpy_s(out.deviceUdid, sizeof(out.deviceUdid), deviceUdid.c_str(), deviceUdid.length()) != EOK) {
        IAM_LOGE("memcpy failed");
        return false;
    }

    return true;
}
static bool CopyBufferToUint8Vector(Buffer *from, std::vector<uint8_t> &to, uint32_t maxVectorSize)
{
    if (!IsBufferValid(from)) {
        IAM_LOGE("invalid buffer");
        return false;
    }
    to.resize(maxVectorSize);
    if (memcpy_s(&to[0], to.size(), from->buf, from->contentSize) != EOK) {
        IAM_LOGE("copy public key failed");
        to.clear();
        return false;
    }
    return true;
}

static bool CopyArrayToUint64Vector(Uint64Array& from, std::vector<uint64_t> &to)
{
    if (IS_ARRAY_NULL(from)) {
        IAM_LOGE("invalid Uint64Array");
        return false;
    }
    for (uint32_t i = 0; i < from.len; i++) {
        to.emplace_back(from.data[i]);
    }
    return true;
}

static Buffer *CreateExecInfoMsg(const ExecutorInfoHal &executorInfoHal, const HdiExecutorRegisterInfo &info,
    const std::string &localUdid)
{
    Buffer *execInfoMsg = static_cast<Buffer *>(Malloc(sizeof(Buffer)));
    // deviceUdid is fixed at UDID_LEN; bound the comparison to its size to avoid
    // an out-of-bounds read when localUdid is longer.
    size_t udidCompareLen = localUdid.size();
    if (udidCompareLen > sizeof(executorInfoHal.deviceUdid)) {
        udidCompareLen = sizeof(executorInfoHal.deviceUdid);
    }
    if (memcmp(&executorInfoHal.deviceUdid[0], localUdid.c_str(), udidCompareLen)) {
        Free(execInfoMsg);
        if (info.signedRemoteExecutorInfo.empty()) {
            IAM_LOGE("signedRemoteExecutorInfo is empty");
            return nullptr;
        }
        execInfoMsg = CreateBufferByData(info.signedRemoteExecutorInfo.data(), info.signedRemoteExecutorInfo.size());
    }
    return execInfoMsg;
}

static int32_t AddExecutorCore(ExecutorInfoHal *executorInfoHal, Buffer *execInfoMsg, uint64_t *index,
    std::vector<uint8_t> &publicKey, Uint64Array *templateIdArray)
{
    Buffer *PubKeyBuff = static_cast<Buffer *>(Malloc(sizeof(Buffer)));
    if (!PubKeyBuff) {
        IAM_LOGE("PubKeyBuff malloc failed");
        DestoryBuffer(execInfoMsg);
        return RESULT_BAD_PARAM;
    }
    int32_t ret = DoAddExecutor(executorInfoHal, execInfoMsg, index, PubKeyBuff, templateIdArray);
    DestoryBuffer(execInfoMsg);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("add executor failed");
        DestoryBuffer(PubKeyBuff);
        return ret;
    }
    if (!CopyBufferToUint8Vector(PubKeyBuff, publicKey, PUBLIC_KEY_LEN)) {
        IAM_LOGE("get public key failed");
        DestoryBuffer(PubKeyBuff);
        return RESULT_UNKNOWN;
    }
    DestoryBuffer(PubKeyBuff);
    return RESULT_SUCCESS;
}

int32_t UserAuthInterfaceService::AddExecutor(const HdiExecutorRegisterInfo &info, uint64_t &index,
    std::vector<uint8_t> &publicKey, std::vector<uint64_t> &templateIds)
{
    IAM_LOGI("start");
    if (info.publicKey.size() != PUBLIC_KEY_LEN) {
        IAM_LOGE("invalid info");
        return RESULT_BAD_PARAM;
    }
    templateIds.clear();

    std::lock_guard<std::mutex> lock(g_mutex);
    ExecutorInfoHal executorInfoHal = {};
    if (!CopyExecutorInfo(info, executorInfoHal)) {
        IAM_LOGE("copy executor info failed");
        return RESULT_UNKNOWN;
    }

    Buffer *execInfoMsg = CreateExecInfoMsg(executorInfoHal, info, g_localUdid);
    if (execInfoMsg == nullptr) {
        IAM_LOGE("execInfoMsg malloc failed");
        return RESULT_BAD_PARAM;
    }

    Uint64Array templateIdArray = {};
    int32_t ret = AddExecutorCore(&executorInfoHal, execInfoMsg, &index, publicKey, &templateIdArray);
    if (ret != RESULT_SUCCESS) {
        return ret;
    }
    if ((info.executorRole == ALL_IN_ONE) && !CopyArrayToUint64Vector(templateIdArray, templateIds)) {
        IAM_LOGW("get templateId failed");
    }
    return RESULT_SUCCESS;
}

int32_t UserAuthInterfaceService::DeleteExecutor(uint64_t index)
{
    IAM_LOGI("start");
    std::lock_guard<std::mutex> lock(g_mutex);
    //Should be implemented in trusted environment.
    return DoUnRegisterExecutor(index);
}

int32_t UserAuthInterfaceService::GetAllExtUserInfo(std::vector<ExtUserInfo> &userInfos)
{
    IAM_LOGI("start");
    UserInfoResult *userInfoResult = (UserInfoResult *)Malloc(sizeof(UserInfoResult) * MAX_USER);
    if (userInfoResult == NULL) {
        IAM_LOGE("malloc failed");
        return RESULT_GENERAL_ERROR;
    }
    uint32_t userInfoCount = 0;
    //Should be implemented in trusted environment.
    ResultCode ret = DoQueryAllExtUserInfoFunc(userInfoResult, MAX_USER, &userInfoCount);
    if (ret != RESULT_SUCCESS) {
        Free(userInfoResult);
        IAM_LOGE("QueryAllExtUserInfoFunc failed");
        return RESULT_GENERAL_ERROR;
    }

    for (uint32_t i = 0; i < userInfoCount; i++) {
        ExtUserInfo info = {};
        info.userId = userInfoResult[i].userId;
        info.userInfo.secureUid = userInfoResult[i].secUid;
        info.userInfo.pinSubType = static_cast<PinSubType>(userInfoResult[i].pinSubType);
        for (uint32_t j = 0; j < userInfoResult[i].enrollNum && j < MAX_ENROLL_OUTPUT; j++) {
            EnrolledInfo enrolledInfo = {};
            enrolledInfo.authType = static_cast<AuthType>(userInfoResult[i].enrolledInfo[j].authType);
            enrolledInfo.enrolledId = userInfoResult[i].enrolledInfo[j].enrolledId;
            info.userInfo.enrolledInfos.push_back(enrolledInfo);
        }
        userInfos.push_back(info);
    }

    Free(userInfoResult);
    return RESULT_SUCCESS;
}

int32_t UserAuthInterfaceService::GetEnrolledState(int32_t userId, int32_t authType, HdiEnrolledState &enrolledState)
{
    IAM_LOGI("start");
    EnrolledStateHal *enrolledStateHal = (EnrolledStateHal *) Malloc(sizeof(EnrolledStateHal));
    if (enrolledStateHal == NULL) {
        IAM_LOGE("malloc failed");
        return RESULT_GENERAL_ERROR;
    }
    //Should be implemented in trusted environment.
    int32_t ret = DoGetEnrolledStateFunc(userId, authType, enrolledStateHal);
    if (ret != RESULT_SUCCESS) {
        Free(enrolledStateHal);
        IAM_LOGE("GetEnrolledState failed");
        return ret;
    }
    enrolledState.credentialDigest = enrolledStateHal->credentialDigest;
    enrolledState.credentialCount = enrolledStateHal->credentialCount;

    Free(enrolledStateHal);
    return RESULT_SUCCESS;
}

int32_t UserAuthInterfaceService::CheckReuseUnlockResult(const ReuseUnlockParam& param,
    ReuseUnlockInfo& info)
{
    IAM_LOGI("start reuseMode: %{public}u, reuseDuration: %{public}" PRIu64 ".", param.reuseUnlockResultMode,
        param.reuseUnlockResultDuration);
    if (param.authTypes.empty() || param.authTypes.size() > MAX_AUTH_TYPE_LEN ||
        param.reuseUnlockResultDuration == 0 || param.reuseUnlockResultDuration > REUSED_UNLOCK_TOKEN_PERIOD ||
        (param.reuseUnlockResultMode != AUTH_TYPE_RELEVANT && param.reuseUnlockResultMode != AUTH_TYPE_IRRELEVANT &&
        param.reuseUnlockResultMode != CALLER_IRRELEVANT_AUTH_TYPE_RELEVANT &&
        param.reuseUnlockResultMode != CALLER_IRRELEVANT_AUTH_TYPE_IRRELEVANT)) {
        IAM_LOGE("checkReuseUnlockResult bad param");
        return RESULT_BAD_PARAM;
    }
    ReuseUnlockParamHal paramHal = {};
    paramHal.userId = param.baseParam.userId;
    paramHal.authTrustLevel = param.baseParam.authTrustLevel;
    paramHal.reuseUnlockResultDuration = param.reuseUnlockResultDuration;
    paramHal.reuseUnlockResultMode = param.reuseUnlockResultMode;
    if (!param.baseParam.challenge.empty() &&
        memcpy_s(paramHal.challenge, CHALLENGE_LEN,
            param.baseParam.challenge.data(), param.baseParam.challenge.size()) != EOK) {
        IAM_LOGE("challenge copy failed");
        return RESULT_BAD_COPY;
    }
    paramHal.authTypeSize = param.authTypes.size();
    for (uint32_t i = 0; i < param.authTypes.size(); i++) {
        paramHal.authTypes[i] = static_cast<uint32_t>(param.authTypes[i]);
    }
    ReuseUnlockResult reuseResult = {};
    //Should be implemented in trusted environment.
    int32_t ret = DoCheckReuseUnlockResultFunc(&paramHal, &reuseResult);
    if (ret != RESULT_SUCCESS) {
        info.token.clear();
        IAM_LOGE("check reuse unlock result failed, ret:%{public}d", ret);
        return ret;
    }
    info.authType = reuseResult.authType;
    info.enrolledState.credentialDigest = reuseResult.enrolledState.credentialDigest;
    info.enrolledState.credentialCount = reuseResult.enrolledState.credentialCount;
    info.token.resize(AUTH_TOKEN_LEN);
    if (memcpy_s(info.token.data(), info.token.size(), reuseResult.token, AUTH_TOKEN_LEN) != EOK) {
        IAM_LOGE("copy authToken failed");
        info.token.clear();
        return RESULT_BAD_COPY;
    }
    IAM_LOGI("check reuse unlock result finish success");
    return RESULT_SUCCESS;
}

int32_t UserAuthInterfaceService::SendMessage(uint64_t scheduleId, int32_t srcRole, const std::vector<uint8_t>& msg)
{
    static_cast<void>(scheduleId);
    static_cast<void>(srcRole);
    static_cast<void>(msg);
    return HDF_SUCCESS;
}

int32_t UserAuthInterfaceService::RegisterMessageCallback(const sptr<IMessageCallback>& messageCallback)
{
    static_cast<void>(messageCallback);
    return HDF_SUCCESS;
}

int32_t UserAuthInterfaceService::PrepareRemoteAuth(const std::string &remoteUdid)
{
    IAM_LOGI("PrepareRemoteAuth");
    return RESULT_SUCCESS;
}

static bool CopyHdiScheduleInfo(const ScheduleInfoParam *in, HdiScheduleInfo *out)
{
    IAM_LOGI("CopyHdiScheduleInfo start");
    out->executorIndexes.clear();
    out->templateIds.clear();
    out->executorMessages.clear();
    out->scheduleId = in->scheduleId;
    out->authType = static_cast<AuthType>(in->authType);
    out->executorMatcher = static_cast<uint32_t>(in->executorMatcher);
    out->scheduleMode = static_cast<ScheduleMode>(in->scheduleMode);
    out->executorIndexes.push_back(in->executorIndex);
    out->executorMessages.resize(1);
    if (in->executorMessages != nullptr && in->executorMessages->contentSize > 0) {
        out->executorMessages[0].resize(in->executorMessages->contentSize);
        if (memcpy_s(out->executorMessages[0].data(), out->executorMessages[0].size(),
            in->executorMessages->buf, in->executorMessages->contentSize) != EOK) {
            IAM_LOGE("copy executorMessages failed");
            out->executorMessages.clear();
            out->executorIndexes.clear();
            return false;
        }
    } else {
        out->executorMessages[0].clear();
    }
    return true;
}

static void DestroyScheduleInfoParam(ScheduleInfoParam *result)
{
    if (result == NULL) {
        return;
    }
    if (result->executorMessages != NULL) {
        DestoryBuffer(result->executorMessages);
    }
    Free(result);
}

int32_t UserAuthInterfaceService::GetLocalScheduleFromMessage(const std::string &remoteUdid,
    const std::vector<uint8_t> &message, HdiScheduleInfo& scheduleInfo)
{
    IAM_LOGI("GetLocalScheduleFromMessage start");
    if ((g_localUdid.empty()) || (remoteUdid.empty()) || (message.size() == 0)) {
        IAM_LOGE("param is invalid");
        return RESULT_BAD_PARAM;
    }
    Buffer *messageBuffer = CreateBufferByData(&message[0], message.size());
    if (!IsBufferValid(messageBuffer)) {
        IAM_LOGE("messageBuffer is invalid");
        return RESULT_NO_MEMORY;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    ScheduleInfoParam *scheduleParam = (ScheduleInfoParam *)Malloc(sizeof(ScheduleInfoParam));
    if (scheduleParam == NULL) {
        IAM_LOGE("schedule is null");
        DestoryBuffer(messageBuffer);
        return RESULT_GENERAL_ERROR;
    }

    int32_t funcRet = RESULT_GENERAL_ERROR;
    int32_t ret = RESULT_GENERAL_ERROR;
    Uint8Array remoteUdidArray = {};
    if (memcpy_s(scheduleParam->localUdid, sizeof(scheduleParam->localUdid), g_localUdid.c_str(),
        g_localUdid.length()) != EOK) {
        IAM_LOGE("localUdid copy failed");
        goto FAIL;
    }

    if (memcpy_s(scheduleParam->remoteUdid, sizeof(scheduleParam->remoteUdid), remoteUdid.c_str(),
        remoteUdid.length()) != EOK) {
        IAM_LOGE("remoteUdid copy failed");
        goto FAIL;
    }

    remoteUdidArray = { scheduleParam->remoteUdid, sizeof(scheduleParam->remoteUdid) };
    //Should be implemented in trusted environment.
    ret = DoGenerateScheduleFunc(messageBuffer, remoteUdidArray, scheduleParam);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("GenerateScheduleFunc failed");
        goto FAIL;
    }
    if (!CopyHdiScheduleInfo(scheduleParam, &scheduleInfo)) {
        IAM_LOGE("copy schedule info failed");
        goto FAIL;
    }

    funcRet = RESULT_SUCCESS;
FAIL:
    DestoryBuffer(messageBuffer);
    DestroyScheduleInfoParam(scheduleParam);
    return funcRet;
}

int32_t UserAuthInterfaceService::GetSignedExecutorInfo(const std::vector<int32_t>& authTypes, int32_t executorRole,
    const std::string& remoteUdid, std::vector<uint8_t>& signedExecutorInfo)
{
    IAM_LOGI("GetSignedExecutorInfo start");
    if ((g_localUdid.empty()) || (remoteUdid.empty()) || (authTypes.size() == 0) ||
        (authTypes.size() > MAX_AUTH_TYPE_LEN)) {
        IAM_LOGE("param is invalid");
        return RESULT_BAD_PARAM;
    }
    ResultCode result = RESULT_GENERAL_ERROR;
    Buffer *signedExecutorBuff = (Buffer *)Malloc(sizeof(Buffer));
    if (!signedExecutorBuff) {
        IAM_LOGE("signedExecutorBuff alloc failed");
        return RESULT_NO_MEMORY;
    }
    Buffer *authTypeBuff = CreateBufferByData((uint8_t *)authTypes.data(), authTypes.size() * sizeof(int32_t));
    if (!authTypeBuff) {
        IAM_LOGE("create authTypeBuff failed");
        DestoryBuffer(signedExecutorBuff);
        return RESULT_NO_MEMORY;
    }

    uint8_t remoteUdidData[UDID_LEN] = {};
    if (memcpy_s(remoteUdidData, UDID_LEN, remoteUdid.c_str(), remoteUdid.length()) != EOK) {
        IAM_LOGE("remoteUdidData copy failed");
        DestoryBuffer(authTypeBuff);
        DestoryBuffer(signedExecutorBuff);
        return RESULT_BAD_COPY;
    }

    std::lock_guard<std::mutex> lock(g_mutex);
    Uint8Array remoteUdidArray = { remoteUdidData, sizeof(remoteUdidData) };
    result = DoGetSignedExecutorInfo(authTypeBuff, executorRole, remoteUdidArray, signedExecutorBuff);
    DestoryBuffer(authTypeBuff);
    if (result != RESULT_SUCCESS) {
        IAM_LOGE("DoGetSignedExecutorInfo failed");
        DestoryBuffer(signedExecutorBuff);
        return result;
    }

    if (!IsBufferValid(signedExecutorBuff)) {
        IAM_LOGE("signedExecutorBuff is invalid");
        DestoryBuffer(signedExecutorBuff);
        return RESULT_NO_MEMORY;
    }
    signedExecutorInfo.resize(signedExecutorBuff->contentSize);
    if (memcpy_s(&signedExecutorInfo[0], signedExecutorInfo.size(), signedExecutorBuff->buf,
        signedExecutorBuff->contentSize) != EOK) {
        IAM_LOGE("sign copy failed");
        result = RESULT_BAD_COPY;
    }
    DestoryBuffer(signedExecutorBuff);
    return result;
}

static bool CopyHdiAuthResultInfo(const AuthResultParam *in, HdiAuthResultInfo *out,
    const std::vector<uint8_t>& message)
{
    IAM_LOGI("CopyHdiAuthResultInfo start");
    out->token.clear();
    out->rootSecret.clear();
    out->remoteAuthResultMsg.clear();
    out->result = in->result;
    out->lockoutDuration = in->lockoutDuration;
    out->remainAttempts = in->remainAttempts;
    out->userId = in->userId;

    if (in->token != nullptr && in->token->contentSize > 0) {
        out->token.resize(in->token->contentSize);
        if (memcpy_s(out->token.data(), out->token.size(), in->token->buf, in->token->contentSize) != EOK) {
            IAM_LOGE("copy token failed");
            return false;
        }
    } else {
        out->token.clear();
    }

    out->remoteAuthResultMsg.resize(message.size());
    if (memcpy_s(out->remoteAuthResultMsg.data(), out->remoteAuthResultMsg.size(),
        message.data(), message.size()) != EOK) {
        IAM_LOGE("copy remoteAuthResultMsg failed");
        return false;
    }
    return true;
}

static void DestroyAuthResultParam(AuthResultParam *result)
{
    if (result == NULL) {
        return;
    }
    if (result->token != NULL) {
        DestoryBuffer(result->token);
    }
    if (result->remoteAuthResultMsg != NULL) {
        DestoryBuffer(result->remoteAuthResultMsg);
    }
    Free(result);
}

int32_t UserAuthInterfaceService::GetAuthResultFromMessage(const std::string& remoteUdid,
    const std::vector<uint8_t>& message, HdiAuthResultInfo& authResultInfo)
{
    IAM_LOGI("GetAuthResultFromMessage start");
    if ((g_localUdid.empty()) || (remoteUdid.empty()) || (message.size() == 0)) {
        IAM_LOGE("param is invalid");
        return RESULT_BAD_PARAM;
    }
    Buffer *messageBuffer = CreateBufferByData(&message[0], message.size());
    if (!IsBufferValid(messageBuffer)) {
        IAM_LOGE("messageBuffer is invalid");
        return RESULT_NO_MEMORY;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    AuthResultParam *authResultParam = (AuthResultParam *)Malloc(sizeof(AuthResultParam));
    if (authResultParam == NULL) {
        IAM_LOGE("authResultParam is null");
        DestoryBuffer(messageBuffer);
        return RESULT_GENERAL_ERROR;
    }

    int32_t ret = RESULT_GENERAL_ERROR;
    if (memcpy_s(authResultParam->localUdid, sizeof(authResultParam->localUdid), g_localUdid.c_str(),
        g_localUdid.length()) != EOK) {
        IAM_LOGE("localUdid copy failed");
        goto FAIL;
    }

    if (memcpy_s(authResultParam->remoteUdid, sizeof(authResultParam->remoteUdid), remoteUdid.c_str(),
        remoteUdid.length()) != EOK) {
        IAM_LOGE("remoteUdid copy failed");
        goto FAIL;
    }
    //Should be implemented in trusted environment.
    ret = DoGenerateAuthResultFunc(messageBuffer, authResultParam);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("GenerateAuthResultFunc failed");
        goto FAIL;
    }
    if (!CopyHdiAuthResultInfo(authResultParam, &authResultInfo, message)) {
        IAM_LOGE("copy authResult info failed");
        goto FAIL;
    }

FAIL:
    DestoryBuffer(messageBuffer);
    DestroyAuthResultParam(authResultParam);
    return ret;
}

static int32_t CopyGlobalConfigParam(const HdiGlobalConfigParam &param, GlobalConfigParamHal &paramHal)
{
    const int32_t pinAlgoAes = 3;
    const int32_t pinAlgoSM4 = 4;
    switch (param.type) {
        case PIN_EXPIRED_PERIOD:
            paramHal.value.pinExpiredPeriod = NO_CHECK_PIN_EXPIRED_PERIOD;
            if (param.value.pinExpiredPeriod > 0) {
                paramHal.value.pinExpiredPeriod = param.value.pinExpiredPeriod;
            }
            break;
        case ENABLE_STATUS:
            paramHal.value.enableStatus = param.value.enableStatus;
            break;
        case pinAlgoAes:
            paramHal.value.pinAlgoType = 0;
            break;
        case pinAlgoSM4:
            paramHal.value.pinAlgoType = 1;
            break;
        default:
            IAM_LOGE("bad global config type");
            return RESULT_BAD_PARAM;
    }
    if (param.type == pinAlgoAes || param.type == pinAlgoSM4) {
        paramHal.type = GlobalConfigTypeHal::PIN_ALGO_TYPE;
    } else {
        paramHal.type = static_cast<GlobalConfigTypeHal>(param.type);
    }

    for (uint32_t i = 0; i < param.userIds.size(); i++) {
        paramHal.userIds[i] = param.userIds[i];
    }
    paramHal.userIdNum = param.userIds.size();
    for (uint32_t i = 0; i < param.authTypes.size(); i++) {
        paramHal.authTypes[i] = static_cast<uint32_t>(param.authTypes[i]);
    }
    paramHal.authTypeNum = param.authTypes.size();
    return RESULT_SUCCESS;
}

int32_t UserAuthInterfaceService::SetGlobalConfigParam(const HdiGlobalConfigParam &param)
{
    IAM_LOGI("start, global config type is %{public}d, userIds size %{public}zu, authTypes size %{public}zu",
        param.type, param.userIds.size(), param.authTypes.size());
    if (param.authTypes.size() > MAX_AUTH_TYPE_LEN || param.authTypes.size() == 0 ||
        param.userIds.size() > MAX_USER) {
        IAM_LOGE("SetGlobalConfigParam bad param");
        return RESULT_BAD_PARAM;
    }
    GlobalConfigParamHal paramHal = {};
    int32_t ret = CopyGlobalConfigParam(param, paramHal);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("CopyGlobalConfigParam failed");
        return ret;
    }
    //Should be implemented in trusted environment.
    ret = DoSetGlobalConfigParamFunc(&paramHal);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("SetGlobalConfigParamFunc failed");
    }
    return ret;
}

int32_t UserAuthInterfaceService::GetCredentialById(uint64_t credentialId, HdiCredentialInfo &info)
{
    IAM_LOGI("start");
    std::lock_guard<std::mutex> lock(g_mutex);
    LinkedList *credList = nullptr;
    //Should be implemented in trusted environment.
    int32_t ret = DoQueryCredentialExByIdFunc(credentialId, &credList);
    if (ret != RESULT_SUCCESS || credList == NULL) {
        IAM_LOGE("query credential failed");
        return RESULT_GENERAL_ERROR;
    }
    if (credList->head == NULL || credList->head->data == NULL) {
        IAM_LOGE("credential is null");
        DestroyLinkedList(credList);
        return RESULT_NOT_ENROLLED;
    }
    auto credentialHal = static_cast<CredentialInfoHalEx *>(credList->head->data);
    CopyCredentialInfoEx(*credentialHal, info);
    DestroyLinkedList(credList);
    return RESULT_SUCCESS;
}

static int32_t CopyAuthTokenPlainHal(const UserAuthTokenPlainHalEx &tokenInEx, HdiUserAuthTokenPlain &tokenOut)
{
    const UserAuthTokenPlainHal &tokenIn = tokenInEx.userAuthTokenPlain;
    tokenOut.userId = tokenIn.tokenDataToEncrypt.userId;
    tokenOut.challenge.resize(CHALLENGE_LEN);
    if (tokenOut.challenge.size() != 0 && memcpy_s(tokenOut.challenge.data(), CHALLENGE_LEN,
        tokenIn.tokenDataPlain.challenge, CHALLENGE_LEN) != EOK) {
        IAM_LOGE("copy challenge fail");
        return RESULT_BAD_COPY;
    }

    tokenOut.timeInterval = tokenInEx.timeInterval;
    tokenOut.authTrustLevel = tokenIn.tokenDataPlain.authTrustLevel;
    tokenOut.authType = tokenIn.tokenDataPlain.authType;
    tokenOut.authMode = tokenIn.tokenDataPlain.authMode;
    tokenOut.securityLevel = tokenIn.tokenDataPlain.securityLevel;
    tokenOut.tokenType = tokenIn.tokenDataPlain.tokenType;
    tokenOut.secureUid = tokenIn.tokenDataToEncrypt.secureUid;
    tokenOut.enrolledId = tokenIn.tokenDataToEncrypt.enrolledId;
    tokenOut.credentialId = tokenIn.tokenDataToEncrypt.credentialId;
    tokenOut.collectorUdid.resize(UDID_LEN);
    if (tokenOut.collectorUdid.length() != 0 && memcpy_s(tokenOut.collectorUdid.data(), UDID_LEN,
        tokenIn.tokenDataToEncrypt.collectorUdid, UDID_LEN) != EOK) {
        IAM_LOGE("copy collectorUdid fail");
        return RESULT_BAD_COPY;
    }
    tokenOut.verifierUdid.resize(UDID_LEN);
    if (tokenOut.verifierUdid.length() != 0 && memcpy_s(tokenOut.verifierUdid.data(), UDID_LEN,
        tokenIn.tokenDataToEncrypt.verifierUdid, UDID_LEN) != EOK) {
        IAM_LOGE("copy verifierUdid fail");
        return RESULT_BAD_COPY;
    }
    return RESULT_SUCCESS;
}

static int32_t ConvertResultCode(const int32_t in)
{
    static const std::map<ResultCode, InnerKitResultCode> data = {
        {ResultCode::RESULT_TOKEN_TIMEOUT, InnerKitResultCode::INNER_RESULT_AUTH_TOKEN_EXPIRED},
        {ResultCode::RESULT_VERIFY_TOKEN_FAIL, InnerKitResultCode::INNER_RESULT_AUTH_TOKEN_CHECK_FAILED},
    };
    auto iter = data.find(static_cast<ResultCode>(in));
    if (iter != data.end()) {
        return iter->second;
    }
    return in;
}

int32_t UserAuthInterfaceService::VerifyAuthToken(const std::vector<uint8_t> &tokenIn, uint64_t allowableDuration,
    HdiUserAuthTokenPlain &tokenPlainOut, std::vector<uint8_t> &rootSecret)
{
    IAM_LOGI("start, allowableDuration:%{public}" PRIu64, allowableDuration);
    if (tokenIn.size() != sizeof(UserAuthTokenHal) || tokenIn.data() == NULL ||
        allowableDuration > MAX_TOKEN_ALLOWABLE_DURATION) {
        IAM_LOGE("bad param");
        return RESULT_BAD_PARAM;
    }
    UserAuthTokenPlainHalEx tokenPlain = {};
    //Should be implemented in trusted environment.
    Buffer *rootSecretBuf = (Buffer *)Malloc(sizeof(Buffer));
    if (!rootSecretBuf) {
        IAM_LOGE("rootSecretBuf alloc failed");
        return RESULT_BAD_PARAM;
    }
    int32_t result = DoUserAuthTokenVerify((UserAuthTokenHal *)(tokenIn.data()),
        allowableDuration, &tokenPlain, rootSecretBuf);
    if (result != RESULT_SUCCESS) {
        IAM_LOGE("UserAuthTokenVerify failed");
        DestoryBuffer(rootSecretBuf);
        return ConvertResultCode(result);
    }

    if (!CopyBufferToUint8Vector(rootSecretBuf, rootSecret, ROOT_SECRET_LEN)) {
        IAM_LOGE("copy root secret failed");
        DestoryBuffer(rootSecretBuf);
        return RESULT_GENERAL_ERROR;
    }
    DestoryBuffer(rootSecretBuf);

    result = CopyAuthTokenPlainHal(tokenPlain, tokenPlainOut);
    if (result != RESULT_SUCCESS) {
        IAM_LOGE("CopyAuthTokenPlainHal failed");
        return result;
    }
    return result;
}

int32_t UserAuthInterfaceService::UpdateAbandonResult(int32_t userId, const std::vector<uint8_t> &scheduleResult,
    std::vector<HdiCredentialInfo> &infos)
{
    IAM_LOGI("start");
    if (scheduleResult.size() == 0) {
        IAM_LOGE("enrollToken is invalid");
        return RESULT_BAD_PARAM;
    }
    Buffer *scheduleResultBuffer = CreateBufferByData(&scheduleResult[0], scheduleResult.size());
    if (scheduleResultBuffer == nullptr) {
        IAM_LOGE("scheduleTokenBuffer is null");
        return RESULT_NO_MEMORY;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    bool isDelete = false;
    CredentialInfoHalEx credentialInfo = {};
    //Should be implemented in trusted environment.
    int32_t ret = DoUpdateAbandonResultFunc(userId, scheduleResultBuffer, &isDelete, &credentialInfo);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("UpdateAbandonResultFunc fail");
        goto EXIT;
    }

    if (isDelete) {
        HdiCredentialInfo hdiCredentialInfo = {};
        CopyCredentialInfoEx(credentialInfo, hdiCredentialInfo);
        infos.push_back(hdiCredentialInfo);
    }

EXIT:
    DestoryBuffer(scheduleResultBuffer);
    return ret;
}

int32_t UserAuthInterfaceService::ClearUnavailableCredential(const std::vector<int32_t> &userIds,
    std::vector<HdiCredentialInfo> &infos)
{
    IAM_LOGI("start");
    std::lock_guard<std::mutex> lock(g_mutex);
    for (auto &iter : userIds) {
        CredentialInfoHalEx credentialInfo = {};
        //Should be implemented in trusted environment.
        int32_t ret = DoClearUnavailableCredentialFunc(iter, &credentialInfo);
        if (ret != RESULT_SUCCESS) {
            IAM_LOGE("ClearUnavailableCredentialFunc fail");
            continue;
        }

        HdiCredentialInfo hdiCredentialInfo = {};
        CopyCredentialInfoEx(credentialInfo, hdiCredentialInfo);
        infos.push_back(hdiCredentialInfo);
    }

    return RESULT_SUCCESS;
}
} // Userauth
} // HDI
} // OHOS
