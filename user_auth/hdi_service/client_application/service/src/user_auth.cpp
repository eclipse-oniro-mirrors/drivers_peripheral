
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

#include "user_auth.h"
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <sys/stat.h>
#include <time.h>
#include <vector>
#include <unistd.h>
#include "data_parcel_object.h"
#include "pthread.h"
#include "securec.h"

#undef LOG_TAG
#define LOG_TAG "USER_AUTH_HDI"

namespace OHOS {
namespace HDI {
namespace UserAuth {

struct SecureParcelBufDeleter {
    void operator()(uint8_t *p) const
    {
        if (p != nullptr) {
            (void)memset_s(p, DATA_PARCEL_MAX_BUF_SIZE, 0, DATA_PARCEL_MAX_BUF_SIZE);
            delete[] p;
        }
    }
};
using SecureParcelBufPtr = std::unique_ptr<uint8_t[], SecureParcelBufDeleter>;

static ResultCode AllocParcelBuffers(SecureParcelBufPtr &inBuf,
                                     SecureParcelBufPtr &outBuf)
{
    inBuf.reset(new (std::nothrow) uint8_t[DATA_PARCEL_MAX_BUF_SIZE]());
    outBuf.reset(new (std::nothrow) uint8_t[DATA_PARCEL_MAX_BUF_SIZE]());
    if (!inBuf || !outBuf) {
        IAM_LOGE("Failed to allocate parcel buffers");
        return RESULT_NO_MEMORY;
    }
    return RESULT_SUCCESS;
}

static ResultCode InitParcelBuffers(SecureParcelBufPtr &inBuf,
                                    SecureParcelBufPtr &outBuf,
                                    DataParcel &requestParcel,
                                    DataParcel &responseParcel)
{
    ResultCode ret = AllocParcelBuffers(inBuf, outBuf);
    IF_TRUE_LOGE_AND_RETURN_VAL(ret != RESULT_SUCCESS, ret);
    DataParcelInit(&requestParcel, inBuf.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcelInit(&responseParcel, outBuf.get(), DATA_PARCEL_MAX_BUF_SIZE);
    return RESULT_SUCCESS;
}

static ResultCode MapCaTaResultCode(int32_t resultCode)
{
    switch (resultCode) {
        case INNER_RESULT_ERR_WRITE_FAILED:
        case INNER_RESULT_ERR_READ_FAILED:
        case INNER_RESULT_ERR_TA_FAILED:
        case INNER_RESULT_ERR_CONVERT:
        case INNER_RESULT_ERR_CREATE_LINKLIST:
            IAM_LOGE("ca/ta result code %{public}d mapped to GENERAL_ERROR", resultCode);
            return RESULT_GENERAL_ERROR;
        default:
            return static_cast<ResultCode>(resultCode);
    }
}

static void WriteCaTime(uint8_t *buf)
{
    struct timespec ts = {0};
    uint64_t reeTimeMs = 0;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        reeTimeMs = static_cast<uint64_t>(ts.tv_sec) * 1000 + static_cast<uint64_t>(ts.tv_nsec) / 1000000;
    }
    if (memcpy_s(buf + MAX_IN_PACKAGE - sizeof(reeTimeMs), sizeof(reeTimeMs),
        &reeTimeMs, sizeof(reeTimeMs)) != EOK) {
        IAM_LOGE("Write ca time failed");
    }
}

template<typename WriteRequestFunc, typename ReadResponseFunc>
static ResultCode ExecuteTaCommand(uint32_t cmd,
                                   WriteRequestFunc writeRequest,
                                   ReadResponseFunc readResponse)
{
    SecureParcelBufPtr inbuffer;
    SecureParcelBufPtr outbuffer;
    ResultCode ret = AllocParcelBuffers(inbuffer, outbuffer);
    IF_TRUE_LOGE_AND_RETURN_VAL(ret != RESULT_SUCCESS, ret);

    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);

    if (!DataParcelWriteUint32(&requestParcel, cmd)) {
        IAM_LOGE("Write cmd failed, cmd=%{public}u", cmd);
        return RESULT_ERR_WRITE_FAILED;
    }

    ret = writeRequest(&requestParcel);
    IF_TRUE_LOGE_AND_RETURN_VAL(ret != RESULT_SUCCESS, ret);
    WriteCaTime(inbuffer.get());

    ResultCode teeRet = TeeInit();
    IF_TRUE_LOGE_AND_RETURN_VAL(teeRet != RESULT_SUCCESS, teeRet);

    uint32_t outlen = 0;
    ret = ClientApplicationNodeWriteAndRead(cmd, inbuffer.get(),
                                            MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed, cmd=%{public}u", cmd);
        return RESULT_ERR_TA_FAILED;
    }

    int32_t resultCode = 0;
    if (!DataParcelReadInt32(&responseParcel, &resultCode)) {
        IAM_LOGE("Read result code failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (resultCode != RESULT_SUCCESS) {
        IAM_LOGE("TA result code is %{public}d", resultCode);
        return MapCaTaResultCode(resultCode);
    }

    ret = readResponse(&responseParcel);
    IF_TRUE_LOGE_AND_RETURN_VAL(ret != RESULT_SUCCESS, ret);

    return RESULT_SUCCESS;
}

static void DestroyScheduleNode(void *scheduleNode)
{
    if (scheduleNode == nullptr) {
        IAM_LOGE("scheduleNodes is null");
        return;
    }

    CoAuthSchedule *node = reinterpret_cast<CoAuthSchedule *>(scheduleNode);
    if (node == nullptr) {
        IAM_LOGE("scheduleNodes is invalid");
        return;
    }
    Uint64Array *templateIds = &node->templateIds;
    if (templateIds && templateIds->data) {
        uint32_t arraySize = sizeof(uint64_t) * templateIds->len;
        (void)memset_s(templateIds->data, arraySize, 0, arraySize);
        IAM_FREE_AND_SET_NULL(templateIds->data);
    }

    Free(node);
}

static void FreeSchedulesListForError(LinkedList **schedules)
{
    if (schedules && *schedules) {
        DestroyLinkedList(*schedules);
        *schedules = nullptr;
    }
}

static ResultCode CreateLinkedListFromCoAuthScheduleData(DataParcel& parcel, size_t totalSize, LinkedList **schedules)
{
    IAM_LOGI("start");
    if (totalSize == 0 || schedules == NULL) {
        IAM_LOGE("Invalid input data or size");
        return RESULT_BAD_PARAM;
    }
    // totalSize originates from the TA; bound it before the allocation loop.
    if (totalSize > AUTH_MAX_SCHEDULING_NUM) {
        IAM_LOGE("schedule count %{public}zu exceeds max %{public}d", totalSize, AUTH_MAX_SCHEDULING_NUM);
        return RESULT_BAD_PARAM;
    }

    *schedules = CreateLinkedList(DestroyScheduleNode);
    if (*schedules == nullptr) {
        IAM_LOGE("schedules list create failed");
        return RESULT_ERR_CREATE_LINKLIST;
    }

    for (size_t i = 0; i < totalSize; i++) {
        CoAuthSchedule *newSchedule = static_cast<CoAuthSchedule *>(Malloc(sizeof(CoAuthSchedule)));
        if (newSchedule == NULL) {
            IAM_LOGE("Failed to allocate memory for new CoAuthSchedule");
            FreeSchedulesListForError(schedules);
            return RESULT_ERR_CONVERT_FAILED;
        }
        if (!DataParcelReadCoAuthSchedule(&parcel, newSchedule)) {
            FreeCoAuthSchedule(newSchedule);
            FreeSchedulesListForError(schedules);
            return RESULT_ERR_CONVERT_FAILED;
        }

        if ((*schedules)->insert(*schedules, newSchedule) != RESULT_SUCCESS) {
            FreeCoAuthSchedule(newSchedule);
            FreeSchedulesListForError(schedules);
            return RESULT_ERR_CONVERT_FAILED;
        }
    }
    IAM_LOGI("end");
    return RESULT_SUCCESS;
}

static void DestroyCredentialNode(void *credential)
{
    if (credential == nullptr) {
        IAM_LOGE("credential is null");
        return;
    }
    Free(credential);
}

static NewAttribute *TransformAttributeToNewAttribute(const Attribute *attribute, uint32_t *newAttrTotalSize)
{
    const AttributeImpl *attrImpl = reinterpret_cast<const AttributeImpl *>(attribute);
    int32_t attributeLen = GetAttributeLen();
    uint32_t totalDataSize = 0;
    for (int32_t i = 0; i < attributeLen; i++) {
        if (attrImpl->values[i] != nullptr) {
            uint32_t len = attrImpl->values[i]->len;
            if (len > UINT32_MAX - totalDataSize) {
                IAM_LOGE("attribute totalDataSize overflow");
                return nullptr;
            }
            totalDataSize += len;
        }
    }

    if (static_cast<size_t>(totalDataSize) > (SIZE_MAX - sizeof(NewAttribute))) {
        IAM_LOGE("NewAttribute allocation size overflow");
        return nullptr;
    }
    NewAttribute *newAttr = static_cast<NewAttribute*>(Malloc(sizeof(NewAttribute) + totalDataSize));
    if (newAttr == nullptr) {
        IAM_LOGE("Failed to allocate memory for new NewAttribute");
        return nullptr;
    }
    newAttr->count = attributeLen;
    // The data region starts right after the count/size/seek arrays; the extra
    // totalDataSize bytes belong to the same allocation, so derive the write pointer
    // from the allocation base instead of the fixed-size data[] array (avoids
    // out-of-bounds pointer arithmetic on data[] once totalDataSize > 128).
    uint8_t *dataRegion = reinterpret_cast<uint8_t *>(newAttr) + offsetof(NewAttribute, data);
    uint32_t currentSeek = 0;
    for (int32_t i = 0; i < attributeLen; ++i) {
        if (attrImpl->values[i] != nullptr) {
            newAttr->size[i] = attrImpl->values[i]->len;
            newAttr->seek[i] = currentSeek;
            if (memcpy_s(dataRegion + currentSeek, totalDataSize - currentSeek,
                attrImpl->values[i]->data, attrImpl->values[i]->len) != EOK) {
                IAM_LOGE("memcpy_s newAttr data failed");
                (void)memset_s(newAttr, sizeof(NewAttribute) + totalDataSize, 0,
                    sizeof(NewAttribute) + totalDataSize);
                Free(newAttr);
                return nullptr;
            }
            currentSeek += attrImpl->values[i]->len;
        } else {
            newAttr->size[i] = 0;
            newAttr->seek[i] = currentSeek;
        }
    }

    *newAttrTotalSize = sizeof(NewAttribute) + totalDataSize;
    return newAttr;
}

static bool DataParcelWriteSignParam(DataParcel *requestParcel, SignParam &signParam)
{
    if (requestParcel == nullptr) {
        IAM_LOGE("requestParcel is null");
        return false;
    }
    if (!DataParcelWriteBool(requestParcel, signParam.needSignature)) {
        IAM_LOGE("Write needSignature failed");
        return false;
    }
    if (!DataParcelWriteUint32(requestParcel, signParam.keyType)) {
        IAM_LOGE("Write keyType failed");
        return false;
    }
    if (!DataParcelWriteUint32(requestParcel, signParam.peerUdid.len)) {
        IAM_LOGE("Write peerUdidlen failed");
        return false;
    }
    if (signParam.peerUdid.len != 0) {
        if (!DataParcelWriteRawData(requestParcel, signParam.peerUdid.data, signParam.peerUdid.len)) {
            IAM_LOGE("Write peerUdidData failed");
            return false;
        }
    }
    return true;
}

static ResultCode ReadAttributeExecutorMsgResponse(DataParcel *responseParcel, Uint8Array *retMsg)
{
    uint32_t msgCapacity = retMsg->len; // trusted caller buffer capacity on entry
    uint32_t wireMsgLen = 0;
    if (!DataParcelReadUint32(responseParcel, &wireMsgLen)) {
        IAM_LOGE("Read retMsg->len failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (wireMsgLen > msgCapacity) {
        IAM_LOGE("retMsg len %{public}u exceeds capacity %{public}u", wireMsgLen, msgCapacity);
        return RESULT_BAD_PARAM;
    }
    retMsg->len = wireMsgLen;
    const void *retMsgData = DataParcelReadRawData(responseParcel, wireMsgLen);
    if (retMsgData == nullptr) {
        IAM_LOGE("Read retMsg->data failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (memcpy_s(retMsg->data, msgCapacity, retMsgData, wireMsgLen) != EOK) {
        IAM_LOGE("Failed to copy retMsg data");
        return RESULT_BAD_COPY;
    }
    return RESULT_SUCCESS;
}

ResultCode DoGetAttributeExecutorMsg(const Attribute *attribute, Uint8Array *retMsg, SignParam signParam)
{
    if (attribute == nullptr || retMsg == nullptr || retMsg->len == 0) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    uint32_t newAttrTotalSize = 0;
    NewAttribute *newAttr = TransformAttributeToNewAttribute(attribute, &newAttrTotalSize);
    if (newAttr == nullptr) {
        return RESULT_NO_MEMORY;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_GET_ATTRIBUTE_EXECUTORMSG,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteUint32(requestParcel, newAttrTotalSize)) {
                IAM_LOGE("Write newAttrSize failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteRawData(requestParcel, reinterpret_cast<uint8_t*>(newAttr), newAttrTotalSize)) {
                IAM_LOGE("Write newAttr failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteSignParam(requestParcel, signParam)) {
                IAM_LOGE("Write signParam failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteUint32(requestParcel, retMsg->len)) {
                IAM_LOGE("Write retMsglen failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            return ReadAttributeExecutorMsgResponse(responseParcel, retMsg);
        });
    (void)memset_s(newAttr, newAttrTotalSize, 0, newAttrTotalSize);
    Free(newAttr);
    return ret;
}

ResultCode DoQueryCredentialFunc(int32_t userId, uint32_t authType, LinkedList **creds)
{
    IAM_LOGI("start");
    if (creds == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_QUERY_CREDENTIAL,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteInt32(requestParcel, userId)) {
                IAM_LOGE("Write userId failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteUint32(requestParcel, authType)) {
                IAM_LOGE("Write authType failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            return static_cast<ResultCode>(DataParcelReadCredInfoList(responseParcel, creds));
        });
    IAM_LOGI("end");
    return ret;
}

static ResultCode ReadScheduleExNode(DataParcel *responseParcel, LinkedList *schedules)
{
    CoAuthScheduleEx *scheduleInfo = static_cast<CoAuthScheduleEx *>(Malloc(sizeof(CoAuthScheduleEx)));
    if (scheduleInfo == nullptr) {
        IAM_LOGE("Malloc scheduleInfo failed");
        return RESULT_NO_MEMORY;
    }
    if (!DataParcelReadCoAuthScheduleEx(responseParcel, scheduleInfo)) {
        IAM_LOGE("Read schedules failed");
        Free(scheduleInfo);
        return RESULT_ERR_READ_FAILED;
    }
    ResultCode insertRet = schedules->insert(schedules, scheduleInfo);
    if (insertRet != RESULT_SUCCESS) {
        IAM_LOGE("insert failed");
        Free(scheduleInfo);
        return insertRet;
    }
    return RESULT_SUCCESS;
}

static ResultCode CreateLinkedExListFromParcel(DataParcel *responseParcel, LinkedList **schedules)
{
    if (schedules == nullptr || responseParcel == nullptr) {
        return RESULT_BAD_PARAM;
    }
    *schedules = CreateLinkedList(DestroyCredentialNode);
    if (*schedules == nullptr) {
        IAM_LOGE("schedules is null");
        return RESULT_ERR_CREATE_LINKLIST;
    }
    uint32_t singleSchedulesSize = 0;
    if (!DataParcelReadUint32(responseParcel, &singleSchedulesSize)) {
        IAM_LOGE("Read schedulesSize failed");
        DestroyLinkedList(*schedules);
        *schedules = nullptr;
        return RESULT_ERR_READ_FAILED;
    }
    if (singleSchedulesSize == 0) {
        IAM_LOGI("no schedules");
        return RESULT_SUCCESS;
    }
    // singleSchedulesSize originates from the TA; bound it before the allocation loop.
    if (singleSchedulesSize > AUTH_MAX_SCHEDULING_NUM) {
        IAM_LOGE("schedule count %{public}u exceeds max %{public}d", singleSchedulesSize, AUTH_MAX_SCHEDULING_NUM);
        DestroyLinkedList(*schedules);
        *schedules = nullptr;
        return RESULT_BAD_PARAM;
    }
    IAM_LOGI("has schedules, size = %{public}d", singleSchedulesSize);
    for (uint32_t i = 0; i < singleSchedulesSize; ++i) {
        ResultCode ret = ReadScheduleExNode(responseParcel, *schedules);
        if (ret != RESULT_SUCCESS) {
            DestroyLinkedList(*schedules);
            *schedules = nullptr;
            return ret;
        }
    }
    return RESULT_SUCCESS;
}

ResultCode DoGenerateSolutionFunc(AuthParamHal param, LinkedList **schedules)
{
    IAM_LOGI("start");
    if (schedules == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_GENERATE_SOLUTION,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteAuthParamHal(requestParcel, &param)) {
                IAM_LOGE("Write param failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            return CreateLinkedExListFromParcel(responseParcel, schedules);
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoDestroyContextbyId(uint64_t contextId)
{
    IAM_LOGI("start");
    ResultCode ret = ExecuteTaCommand(
        CMD_DESTORY_CONTEXTBYID,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteUint64(requestParcel, contextId)) {
                IAM_LOGE("Write contextId failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            (void)responseParcel;
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoIdentifyNew(const IdentifyParam param, LinkedList **schedule)
{
    IAM_LOGI("start");
    if (schedule == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_IDENTIFY,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteIdentifyParam(requestParcel, &param)) {
                IAM_LOGE("Write param failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            uint32_t schedulesSize = 0;
            if (!DataParcelReadUint32(responseParcel, &schedulesSize)) {
                IAM_LOGE("Read schedulesSize failed");
                return RESULT_ERR_READ_FAILED;
            }
            return CreateLinkedListFromCoAuthScheduleData(*responseParcel, schedulesSize, schedule);
        });
    IAM_LOGI("end");
    return ret;
}

static ResultCode ReadUpdateIdentifyResponse(DataParcel *responseParcel, int32_t *userId,
    UserAuthTokenHal *token, int32_t *result)
{
    if (!DataParcelReadInt32(responseParcel, userId)) {
        IAM_LOGE("Read userId failed");
        return RESULT_ERR_READ_FAILED;
    }
    uint32_t tokenSize = 0;
    if (!DataParcelReadUint32(responseParcel, &tokenSize)) {
        IAM_LOGE("Read tokenSize failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (tokenSize > sizeof(UserAuthTokenHal)) {
        IAM_LOGE("tokenSize %{public}u exceeds UserAuthTokenHal size", tokenSize);
        return RESULT_BAD_PARAM;
    }
    const void *tokenData = DataParcelReadRawData(responseParcel, tokenSize);
    if (tokenData == nullptr) {
        IAM_LOGE("Read tokenData failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (memcpy_s(token, sizeof(UserAuthTokenHal), tokenData, tokenSize) != EOK) {
        IAM_LOGE("memcpy_s failed");
        return RESULT_BAD_COPY;
    }
    if (!DataParcelReadInt32(responseParcel, result)) {
        IAM_LOGE("Read result failed");
        return RESULT_ERR_READ_FAILED;
    }
    return RESULT_SUCCESS;
}

ResultCode DoUpdateIdentifyNew(uint64_t contextId, const Buffer *scheduleResult, int32_t *userId,
    UserAuthTokenHal *token, int32_t *result)
{
    IAM_LOGI("start");
    if (scheduleResult == nullptr || userId == nullptr || token == nullptr || result == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_UPDATE_IDENTIFY,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteUint64(requestParcel, contextId)) {
                IAM_LOGE("Write contextId failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteBufferObj(requestParcel, scheduleResult)) {
                IAM_LOGE("Write scheduleResult failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            return ReadUpdateIdentifyResponse(responseParcel, userId, token, result);
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoOpenEditSession(int32_t userId, uint8_t *challenge, uint32_t challengeLen)
{
    IAM_LOGI("start");
    if (challenge == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_OPEN_EDITSESSION,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteUint32(requestParcel, userId)) {
                IAM_LOGE("Write userId failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteUint32(requestParcel, challengeLen)) {
                IAM_LOGE("Write challengeLen failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            const void* challengeData = DataParcelReadRawData(responseParcel, challengeLen);
            if (challengeData == nullptr) {
                IAM_LOGE("Read challenge failed");
                return RESULT_ERR_READ_FAILED;
            }
            if (memcpy_s(challenge, challengeLen, challengeData, challengeLen) != EOK) {
                IAM_LOGE("memcpy_s failed");
                return RESULT_BAD_COPY;
            }
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoCloseEditSession(void)
{
    IAM_LOGI("start");
    ResultCode ret = ExecuteTaCommand(
        CMD_CLOSE_EDITSESSION,
        [&](DataParcel *requestParcel) -> ResultCode {
            (void)requestParcel;
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            (void)responseParcel;
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

void DoBreakOffCoauthSchedule(void)
{
    IAM_LOGI("start");
    SecureParcelBufPtr inbuffer;
    SecureParcelBufPtr outbuffer;
    DataParcel requestParcel;
    DataParcel responseParcel;
    if (InitParcelBuffers(inbuffer, outbuffer, requestParcel, responseParcel) != RESULT_SUCCESS) {
        return;
    }
    if (!DataParcelWriteUint32(&requestParcel, CMD_BREAKOFF_COAUTHSCHEDULE)) {
        IAM_LOGE("Write cmd failed");
        return;
    }
    WriteCaTime(inbuffer.get());
    uint32_t outlen = 0;
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_BREAKOFF_COAUTHSCHEDULE,
        inbuffer.get(), MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead is failed");
        return;
    }
    IAM_LOGI("end");
}

ResultCode DoUpdateCredentialFunc(int32_t userId, const Buffer *scheduleResult, UpdateCredentialOutputEx *output)
{
    IAM_LOGI("start");
    if (scheduleResult == nullptr || output == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_UPDATE_CREDENTIAL,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteUint32(requestParcel, userId)) {
                IAM_LOGE("Write userId failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteBufferObj(requestParcel, scheduleResult)) {
                IAM_LOGE("Write scheduleResult failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            if (!DataParcelReadUpdateCredentialOutputEx(responseParcel, output)) {
                IAM_LOGE("Read output failed");
                return RESULT_ERR_READ_FAILED;
            }
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoAddCredentialFunc(int32_t userId, const Buffer *scheduleResult, uint64_t *credentialId,
    Buffer **rootSecret, Buffer **authToken)
{
    IAM_LOGI("start");
    if (credentialId == nullptr || rootSecret == nullptr || authToken == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_ADD_CREDENTIAL,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteInt32(requestParcel, userId)) {
                IAM_LOGE("Write userId failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteBufferObj(requestParcel, scheduleResult)) {
                IAM_LOGE("Write scheduleResult failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            if (!DataParcelReadUint64(responseParcel, credentialId)) {
                IAM_LOGE("Read credentialId failed");
                return RESULT_ERR_READ_FAILED;
            }
            *rootSecret = static_cast<Buffer *>(Malloc(sizeof(Buffer)));
            if (*rootSecret == nullptr || !DataParcelReadBufferObj(responseParcel, *rootSecret)) {
                IAM_LOGE("malloc buffer or read buffer failed");
                DestoryBuffer(*rootSecret);
                *rootSecret = nullptr;
                return RESULT_ERR_READ_FAILED;
            }
            *authToken = static_cast<Buffer *>(Malloc(sizeof(Buffer)));
            if (*authToken == nullptr || !DataParcelReadBufferObj(responseParcel, *authToken)) {
                DestoryBuffer(*rootSecret);
                *rootSecret = nullptr;
                DestoryBuffer(*authToken);
                *authToken = nullptr;
                IAM_LOGE("malloc buffer or read buffer failed");
                return RESULT_ERR_READ_FAILED;
            }
            return RESULT_SUCCESS;
        });
    return ret;
}

ResultCode DoDeleteCredentialFunc(CredentialDeleteParam param, OperateResultEx *operateResult)
{
    IAM_LOGI("start");
    if (operateResult == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_DELETE_CREDENTIAL,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteCredentialDeleteParam(requestParcel, &param)) {
                IAM_LOGE("Write param failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            if (!DataParcelReadOperateResultEx(responseParcel, operateResult)) {
                IAM_LOGE("Read operate result failed");
                return RESULT_ERR_READ_FAILED;
            }
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

static ResultCode ReadUserInfoResponse(DataParcel *responseParcel, uint64_t *secureUid, uint64_t *pinSubType,
    EnrolledInfoHal **enrolledInfoArray, uint32_t *enrolledNum)
{
    if (!DataParcelReadUint64(responseParcel, secureUid)) {
        IAM_LOGE("Read secureUid failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (!DataParcelReadUint64(responseParcel, pinSubType)) {
        IAM_LOGE("Read pinSubType failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (!DataParcelReadUint32(responseParcel, enrolledNum)) {
        IAM_LOGE("Read enrolledNum failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (*enrolledNum == 0) {
        IAM_LOGI("enrolledNum is 0");
        return RESULT_SUCCESS;
    }
    if (*enrolledNum > MAX_ENROLL_OUTPUT) {
        IAM_LOGE("enrolledNum %{public}u exceeds max %{public}d", *enrolledNum, MAX_ENROLL_OUTPUT);
        return RESULT_BAD_PARAM;
    }
    *enrolledInfoArray = static_cast<EnrolledInfoHal*>(Malloc(*enrolledNum * sizeof(EnrolledInfoHal)));
    if (*enrolledInfoArray == nullptr) {
        IAM_LOGE("Failed to allocate memory for enrolledInfoArray");
        return RESULT_NO_MEMORY;
    }
    for (uint32_t i = 0; i < *enrolledNum; i++) {
        if (!DataParcelReadEnrolledInfoHal(responseParcel, &(*enrolledInfoArray)[i])) {
            IAM_LOGE("Read enrolledInfoData failed");
            Free(*enrolledInfoArray);
            *enrolledInfoArray = nullptr;
            return RESULT_ERR_READ_FAILED;
        }
    }
    return RESULT_SUCCESS;
}

ResultCode DoGetUserInfoFunc(int32_t userId, uint64_t *secureUid, uint64_t *pinSubType,
    EnrolledInfoHal **enrolledInfoArray, uint32_t *enrolledNum)
{
    IAM_LOGI("start");
    if (secureUid == nullptr || pinSubType == nullptr || enrolledInfoArray == nullptr || enrolledNum == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_GET_USERINFO,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteUint32(requestParcel, userId)) {
                IAM_LOGE("Write userId failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            return ReadUserInfoResponse(responseParcel, secureUid, pinSubType, enrolledInfoArray, enrolledNum);
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoUnRegisterExecutor(uint64_t executorIndex)
{
    IAM_LOGI("start");
    ResultCode ret = ExecuteTaCommand(
        CMD_UNREGISTER_EXECUTOR,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteUint64(requestParcel, executorIndex)) {
                IAM_LOGE("Write executorIndex failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            (void)responseParcel;
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoQueryAllExtUserInfoFunc(UserInfoResult *userInfos, uint32_t userInfolen, uint32_t *userInfoCount)
{
    IAM_LOGI("start");
    if (userInfos == nullptr || userInfoCount == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_QUERY_ALLEXTUSERINFO,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteUint32(requestParcel, userInfolen)) {
                IAM_LOGE("Write userInfolen failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            if (!DataParcelReadUint32(responseParcel, userInfoCount)) {
                IAM_LOGE("Read userInfoCount failed");
                return RESULT_ERR_READ_FAILED;
            }
            if (*userInfoCount > userInfolen) {
                *userInfoCount = userInfolen;
            }
            for (uint32_t i = 0; i < *userInfoCount; i++) {
                if (!DataParcelReadUserInfoResult(responseParcel, &userInfos[i])) {
                    IAM_LOGE("Read userInfoCount failed");
                    return RESULT_ERR_READ_FAILED;
                }
            }
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoDeleteUserInfo(int32_t userId, LinkedList **creds)
{
    IAM_LOGI("start");
    if (creds == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_DELE_USERINFO,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteInt32(requestParcel, userId)) {
                IAM_LOGE("Write userId failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            return static_cast<ResultCode>(DataParcelReadCredInfoList(responseParcel, creds));
        });
    IAM_LOGI("end");
    return ret;
}

bool DoSetLocalUdid(const char *udid)
{
    IAM_LOGI("start");
    if (udid == nullptr) {
        IAM_LOGE("invalid parameter");
        return false;
    }

    SecureParcelBufPtr inbuffer;
    SecureParcelBufPtr outbuffer;
    DataParcel requestParcel;
    DataParcel responseParcel;
    if (InitParcelBuffers(inbuffer, outbuffer, requestParcel, responseParcel) != RESULT_SUCCESS) {
        return false;
    }

    if (!DataParcelWriteUint32(&requestParcel, CMD_SET_LOCALUDID)) {
        IAM_LOGE("Write cmd failed");
        return false;
    }
    size_t len = strnlen(udid, UDID_LEN);
    if (len == 0) {
        IAM_LOGE("Write udid failed");
        return false;
    }
    if (!DataParcelWriteUint32(&requestParcel, len)) {
        IAM_LOGE("Write cmd len failed");
        return false;
    }
    if (!DataParcelWriteRawData(&requestParcel, reinterpret_cast<const uint8_t*>(udid), len)) {
        IAM_LOGE("Write udid failed");
        return false;
    }
    WriteCaTime(inbuffer.get());

    uint32_t outlen = 0;
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_SET_LOCALUDID,
        inbuffer.get(), MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead is failed");
        return false;
    }

    bool result = false;
    if (!DataParcelReadBool(&responseParcel, &result) || !result) {
        IAM_LOGE("Read result code failed");
        return false;
    }
    IAM_LOGI("end");
    return true;
}

ResultCode DoGetAvailableStatusFunc(int32_t userId, int32_t authType, uint32_t authTrustLevel)
{
    IAM_LOGI("start");
    ResultCode ret = ExecuteTaCommand(
        CMD_GET_AVAILABLESTATUS,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteInt32(requestParcel, userId)) {
                IAM_LOGE("Write userId failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteInt32(requestParcel, authType)) {
                IAM_LOGE("Write authType failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteUint32(requestParcel, authTrustLevel)) {
                IAM_LOGE("Write authTrustLevel failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            (void)responseParcel;
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoGetEnrolledStateFunc(int32_t userId, uint32_t authType, EnrolledStateHal *enrolledStateHal)
{
    IAM_LOGI("start");
    if (enrolledStateHal == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_GET_ENROLLEDSTATE,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteUint32(requestParcel, userId)) {
                IAM_LOGE("Write userId failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteUint32(requestParcel, authType)) {
                IAM_LOGE("Write authType failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            if (!DataParcelReadEnrolledStateHal(responseParcel, enrolledStateHal)) {
                IAM_LOGE("Read enrolledStateHalData failed");
                return RESULT_ERR_READ_FAILED;
            }
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoCheckReuseUnlockResultFunc(const ReuseUnlockParamHal *info, ReuseUnlockResult *reuseResult)
{
    IAM_LOGI("start");
    if (info == nullptr || reuseResult == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_CHECK_REUSEUNLOCKRESULT,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteReuseUnlockParamHal(requestParcel, info)) {
                IAM_LOGE("Write userId failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            if (!DataParcelReadReuseUnlockResult(responseParcel, reuseResult)) {
                IAM_LOGE("Read reuseResultData failed");
                return RESULT_ERR_READ_FAILED;
            }
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoGenerateScheduleFunc(const Buffer *tlv, Uint8Array remoteUdid, ScheduleInfoParam *scheduleInfo)
{
    IAM_LOGI("start");
    if (tlv == nullptr || scheduleInfo == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_GENERATE_SCHEDULE,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteBufferObj(requestParcel, tlv)) {
                IAM_LOGE("Write tlv failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteUint32(requestParcel, remoteUdid.len)) {
                IAM_LOGE("Write remoteUdidlen failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteRawData(requestParcel, remoteUdid.data, remoteUdid.len)) {
                IAM_LOGE("Write remoteUdidData failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteScheduleInfoParam(requestParcel, scheduleInfo)) {
                IAM_LOGE("Write scheduleInfo failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            if (!DataParcelReadScheduleInfoParam(responseParcel, scheduleInfo)) {
                IAM_LOGE("Read scheduleInfo failed");
                return RESULT_ERR_READ_FAILED;
            }
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoGenerateAuthResultFunc(const Buffer *tlv, AuthResultParam *authResultInfo)
{
    IAM_LOGI("start");
    if (tlv == nullptr || authResultInfo == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_GENERATE_AUTHRESULT,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteBufferObj(requestParcel, tlv)) {
                IAM_LOGE("Write tlvData failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteAuthResultParam(requestParcel, authResultInfo)) {
                IAM_LOGE("Write authResultInfo failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            if (!DataParcelReadAuthResultParam(responseParcel, authResultInfo)) {
                IAM_LOGE("Read authResultInfo failed");
                return RESULT_ERR_READ_FAILED;
            }
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoSetGlobalConfigParamFunc(GlobalConfigParamHal *param)
{
    IAM_LOGI("start");
    if (param == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_SET_GLOBALCONFIGPARAM,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteGlobalConfigParamHal(requestParcel, param)) {
                IAM_LOGE("Write param failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            (void)responseParcel;
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoQueryCredentialExByIdFunc(uint64_t credentialId, LinkedList **creds)
{
    IAM_LOGI("start");
    if (creds == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_QUERY_CREDENTIALBYID,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteUint64(requestParcel, credentialId)) {
                IAM_LOGE("Write credentialId failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            return static_cast<ResultCode>(DataParcelReadCredInfoList(responseParcel, creds));
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoGetScheduleType(ScheduleType *scheduleType)
{
    IAM_LOGI("start");
    if (scheduleType == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_GET_SCHEDULETYPE,
        [&](DataParcel *requestParcel) -> ResultCode {
            (void)requestParcel;
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            uint32_t scheduleTypeValue = 0;
            if (!DataParcelReadUint32(responseParcel, &scheduleTypeValue)) {
                IAM_LOGE("Read scheduleType failed");
                return RESULT_ERR_READ_FAILED;
            }
            *scheduleType = static_cast<ScheduleType>(scheduleTypeValue);
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoUserAuthTokenVerify(const UserAuthTokenHal *userAuthToken, uint64_t allowableDuration,
    UserAuthTokenPlainHalEx *tokenPlain, Buffer *rootSecret)
{
    IAM_LOGI("start");
    if (!userAuthToken || !tokenPlain || !rootSecret) {
        IAM_LOGE("param is invalid");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_VERIFY_USERAUTH,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteRawData(requestParcel, reinterpret_cast<const uint8_t*>(userAuthToken),
                sizeof(UserAuthTokenHal))) {
                IAM_LOGE("Write userAuthToken failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteUint64(requestParcel, allowableDuration)) {
                IAM_LOGE("Write allowableDuration failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            const void *tokenPlainData = DataParcelReadRawData(responseParcel, sizeof(UserAuthTokenPlainHal));
            if (tokenPlainData == nullptr) {
                IAM_LOGE("Read tokenPlainData failed %{public}zu", sizeof(UserAuthTokenPlainHal));
                return RESULT_ERR_READ_FAILED;
            }
            if (memcpy_s(&tokenPlain->userAuthTokenPlain, sizeof(UserAuthTokenPlainHal),
                         tokenPlainData, sizeof(UserAuthTokenPlainHal)) != EOK) {
                IAM_LOGE("memcpy_s tokenPlain failed");
                return RESULT_BAD_COPY;
            }
            if (!DataParcelReadUint64(responseParcel, &tokenPlain->timeInterval)) {
                IAM_LOGE("Read timeInterval failed");
                return RESULT_ERR_READ_FAILED;
            }
            if (!DataParcelReadBufferObj(responseParcel, rootSecret)) {
                IAM_LOGE("Read rootSecret failed");
                return RESULT_ERR_READ_FAILED;
            }
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoUpdateAbandonResultFunc(int32_t userId, const Buffer *scheduleResult,
    bool *isDelete, CredentialInfoHalEx *credentialInfo)
{
    IAM_LOGI("start");
    if (scheduleResult == nullptr || isDelete == nullptr || credentialInfo == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_UPDATE_ABANDONRESULTFUNC,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteInt32(requestParcel, userId)) {
                IAM_LOGE("Write userId failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteBufferObj(requestParcel, scheduleResult)) {
                IAM_LOGE("Write scheduleResult failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            if (!DataParcelReadBool(responseParcel, isDelete)) {
                IAM_LOGE("Read isDelete failed");
                return RESULT_ERR_READ_FAILED;
            }
            if (!DataParcelReadCredentialInfoHalEx(responseParcel, credentialInfo)) {
                IAM_LOGE("Read credentialInfo failed");
                return RESULT_ERR_READ_FAILED;
            }
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoClearUnavailableCredentialFunc(int32_t userId, CredentialInfoHalEx *credentialInfo)
{
    IAM_LOGI("start");
    if (credentialInfo == nullptr) {
        IAM_LOGE("invalid parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_CLEAR_UNAVAILABLECREDENTIALFUNC,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteInt32(requestParcel, userId)) {
                IAM_LOGE("Write userId failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            if (!DataParcelReadCredentialInfoHalEx(responseParcel, credentialInfo)) {
                IAM_LOGE("Read credentialInfo failed");
                return RESULT_ERR_READ_FAILED;
            }
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoGetSignedExecutorInfo(const Buffer *authTypeBuff, int32_t executorRole,
    Uint8Array remoteUdid, Buffer *signedExecutorInfo)
{
    IAM_LOGI("start");
    if (!authTypeBuff || !signedExecutorInfo) {
        IAM_LOGE("Params invalid");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_GET_SIGNED_EXECUTOR_INFO,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteBufferObj(requestParcel, authTypeBuff)) {
                IAM_LOGE("Write authType failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteUint32(requestParcel, executorRole)) {
                IAM_LOGE("Write executorRole failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteUint8Array(requestParcel, &remoteUdid)) {
                IAM_LOGE("Write remoteUdid failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            if (!DataParcelReadBufferObj(responseParcel, signedExecutorInfo)) {
                IAM_LOGE("Read signedExecutorInfo failed");
                return RESULT_ERR_READ_FAILED;
            }
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoAddExecutor(ExecutorInfoHal *executor, Buffer *execInfoMsg, uint64_t *index,
    Buffer *PubKeyBuff, Uint64Array *templateIdArray)
{
    IAM_LOGI("start");
    if (!executor || !index || !PubKeyBuff || !templateIdArray || !execInfoMsg) {
        IAM_LOGE("Params invalid");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_ADD_EXECUTOR,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteExecutorInfoHal(requestParcel, executor)) {
                IAM_LOGE("Write authType failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteBufferObj(requestParcel, execInfoMsg)) {
                IAM_LOGE("Write execInfoMsg failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            if (!DataParcelReadUint64(responseParcel, index)) {
                IAM_LOGE("Read index failed");
                return RESULT_ERR_READ_FAILED;
            }
            if (!DataParcelReadBufferObj(responseParcel, PubKeyBuff)) {
                IAM_LOGE("Read PubKey failed");
                return RESULT_ERR_READ_FAILED;
            }
            if (!DataParcelReadUint64Array(responseParcel, templateIdArray)) {
                IAM_LOGE("Read templateIdArray failed");
                return RESULT_ERR_READ_FAILED;
            }
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoDeleteUser(int32_t userId, UserAuthTokenHal *authTokenStruct, LinkedList **credList, Buffer *rootSecret)
{
    IAM_LOGI("start");
    if (!authTokenStruct || !credList || !rootSecret) {
        IAM_LOGE("Params invalid");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_DELETE_USER,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteInt32(requestParcel, userId)) {
                IAM_LOGE("Write userId failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteRawData(requestParcel, reinterpret_cast<uint8_t*>(authTokenStruct),
                sizeof(UserAuthTokenHal))) {
                IAM_LOGE("Write userAuthToken failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            if (DataParcelReadCredInfoList(responseParcel, credList) != RESULT_SUCCESS) {
                IAM_LOGE("Read CredInfoList failed");
                return RESULT_ERR_READ_FAILED;
            }
            if (!DataParcelReadBufferObj(responseParcel, rootSecret)) {
                IAM_LOGE("Read rootSecret failed");
                return RESULT_ERR_READ_FAILED;
            }
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoBeginEnrollment(PermissionCheckParam *param, CoAuthScheduleEx *scheduleResult)
{
    IAM_LOGI("start");
    if (!param || !scheduleResult) {
        IAM_LOGE("Params invalid");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_BEGIN_ENROLLMENT,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWritePermissionCheckParam(requestParcel, param)) {
                IAM_LOGE("Write param failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            if (!DataParcelReadCoAuthScheduleEx(responseParcel, scheduleResult)) {
                IAM_LOGE("Read CoAuthScheduleEx failed");
                return RESULT_ERR_READ_FAILED;
            }
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoGetValidSolution(int32_t userId, const Buffer *authTypeBuffer,
    uint32_t authTrustLevel, Buffer *validTypeBuffer)
{
    IAM_LOGI("start userId:%{public}d authTrustLevel:%{public}u", userId, authTrustLevel);
    if (!authTypeBuffer || !validTypeBuffer) {
        IAM_LOGE("Params invalid");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_GET_VALID_SOLUTION,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteInt32(requestParcel, userId)) {
                IAM_LOGE("Write userId failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteBufferObj(requestParcel, authTypeBuffer)) {
                IAM_LOGE("Write authTypeBuffer failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteUint32(requestParcel, authTrustLevel)) {
                IAM_LOGE("Write authTrustLevel failed");

                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            if (!DataParcelReadBufferObj(responseParcel, validTypeBuffer)) {
                IAM_LOGE("Read validTypeBuffer failed");
                return RESULT_ERR_READ_FAILED;
            }
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoUpdateAuthenticationResult(uint64_t contextId, const Buffer *scheduleResultBuffer,
    UserAuthTokenHal *authToken, UpdateAuthResultOutParam *outParam)
{
    IAM_LOGI("start");
    if (!scheduleResultBuffer || !authToken || !outParam) {
        IAM_LOGE("Params invalid");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = ExecuteTaCommand(
        CMD_UPDATE_AUTHENTICATION_RESULT,
        [&](DataParcel *requestParcel) -> ResultCode {
            if (!DataParcelWriteUint64(requestParcel, contextId)) {
                IAM_LOGE("Write contextId failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            if (!DataParcelWriteBufferObj(requestParcel, scheduleResultBuffer)) {
                IAM_LOGE("Write scheduleResultBuffer failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            struct timespec ts = {0};
            uint64_t reeTimeMs = 0;
            if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
                reeTimeMs = static_cast<uint64_t>(ts.tv_sec) * 1000 + static_cast<uint64_t>(ts.tv_nsec) / 1000000;
            }
            if (!DataParcelWriteUint64(requestParcel, reeTimeMs)) {
                IAM_LOGE("Write reeTimeMs failed");
                return RESULT_ERR_WRITE_FAILED;
            }
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            if (!DataParcelReadInt32(responseParcel, &outParam->authIntent)) {
                IAM_LOGE("Read authIntent failed");
                return RESULT_ERR_READ_FAILED;
            }
            if (!DataParcelReadUint32(responseParcel, &outParam->executorMsgCount)) {
                IAM_LOGE("Read executorMsgCount failed");
                return RESULT_ERR_READ_FAILED;
            }
            const void* tokenData = DataParcelReadRawData(responseParcel, sizeof(UserAuthTokenHal));
            if (tokenData == nullptr) {
                IAM_LOGE("Read UserAuthTokenHal failed");
                return RESULT_ERR_READ_FAILED;
            }
            if (memcpy_s(authToken, sizeof(UserAuthTokenHal), tokenData, sizeof(UserAuthTokenHal)) != EOK) {
                IAM_LOGE("memcpy_s failed");
                return RESULT_BAD_COPY;
            }
            if (!DataParcelReadAuthResult(responseParcel, &outParam->authResult)) {
                IAM_LOGE("Read authResult failed");
                return RESULT_ERR_READ_FAILED;
            }
            if (!DataParcelReadBufferObj(responseParcel, &outParam->executorMsgsBuffer)) {
                IAM_LOGE("Read executorMsgsBuffer failed");
                return RESULT_ERR_READ_FAILED;
            }
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoInit()
{
    IAM_LOGI("start");
    ResultCode ret = ExecuteTaCommand(
        CMD_DO_INIT,
        [&](DataParcel *requestParcel) -> ResultCode {
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}

ResultCode DoClose()
{
    IAM_LOGI("start");
    ResultCode ret = ExecuteTaCommand(
        CMD_DO_CLOSE,
        [&](DataParcel *requestParcel) -> ResultCode {
            return RESULT_SUCCESS;
        },
        [&](DataParcel *responseParcel) -> ResultCode {
            return RESULT_SUCCESS;
        });
    IAM_LOGI("end");
    return ret;
}
} // namespace UserAuth
} // namespace HDI
} // namespace OHOS
