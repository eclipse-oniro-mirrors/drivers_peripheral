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

#include "pinauth_ca.h"

#include <memory>
#include "buffer.h"
#include "defines.h"
#include "client_application_node.h"
#include "client_application_type.h"
#include "data_parcel.h"
#include "iam_logger.h"
#include "securec.h"

#undef LOG_TAG
#define LOG_TAG "PIN_AUTH_IMPL_C"

namespace OHOS {
namespace UserIam {
namespace PinAuth {

static bool ReadResultCodeFromParcel(DataParcel *parcel, ResultCode &result)
{
    int32_t raw = 0;
    if (!DataParcelReadInt32(parcel, &raw)) {
        return false;
    }
    result = static_cast<ResultCode>(raw);
    return true;
}

static ResultCode WriteBufferToParcel(DataParcel *parcel, Buffer *buffer)
{
    if (!buffer || !parcel) {
        return RESULT_BAD_PARAM;
    }
    // add contentSize
    if (!DataParcelWriteUint32(parcel, buffer->contentSize)) {
        IAM_LOGE("Write contentSize failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    // add maxSize
    if (!DataParcelWriteUint32(parcel, buffer->maxSize)) {
        IAM_LOGE("Write maxSize failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    // add content
    if (!DataParcelWriteRawData(parcel, buffer->buf, buffer->contentSize)) {
        IAM_LOGE("Write content failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    return RESULT_SUCCESS;
}

static ResultCode ReadBufferFromParcel(DataParcel *parcel, Buffer *buffer)
{
    if (!buffer || !parcel || !buffer->buf) {
        return RESULT_BAD_PARAM;
    }
    // buffer->maxSize is the trusted allocation capacity; never trust wire-supplied
    // length fields as the copy bound (TA defect/compromise could overflow the heap).
    uint32_t contentSize = 0;
    if (!DataParcelReadUint32(parcel, &contentSize)) {
        IAM_LOGE("Read contentSize failed");
        return RESULT_ERR_READ_FAILED;
    }
    uint32_t wireMaxSize = 0;
    if (!DataParcelReadUint32(parcel, &wireMaxSize)) {
        IAM_LOGE("Read maxSize failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (contentSize > buffer->maxSize) {
        IAM_LOGE("contentSize %{public}u exceeds buffer capacity %{public}u", contentSize, buffer->maxSize);
        return RESULT_BAD_PARAM;
    }
    buffer->contentSize = contentSize;
    const void *contentData = DataParcelReadRawData(parcel, contentSize);
    if (contentData == nullptr) {
        IAM_LOGE("Read data failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (memcpy_s(buffer->buf, buffer->maxSize, contentData, contentSize) != EOK) {
        IAM_LOGE("copy content failed");
        return RESULT_BAD_COPY;
    }
    return RESULT_SUCCESS;
}

struct SecureMemDeleter {
    void operator()(uint8_t *p) const
    {
        if (p != nullptr) {
            (void)memset_s(p, DATA_PARCEL_MAX_BUF_SIZE, 0, DATA_PARCEL_MAX_BUF_SIZE);
            delete[] p;
        }
    }
};
using SecureMemPtr = std::unique_ptr<uint8_t[], SecureMemDeleter>;

static bool AllocParcelBuffers(SecureMemPtr &inbuffer, SecureMemPtr &outbuffer)
{
    inbuffer.reset(new (std::nothrow) uint8_t[DATA_PARCEL_MAX_BUF_SIZE]());
    outbuffer.reset(new (std::nothrow) uint8_t[DATA_PARCEL_MAX_BUF_SIZE]());
    if (!inbuffer || !outbuffer) {
        IAM_LOGE("memory allocation failed");
        return false;
    }
    return true;
}

static ResultCode InitRequestResponseParcels(SecureMemPtr &inbuffer, SecureMemPtr &outbuffer,
    DataParcel *requestParcel, DataParcel *responseParcel)
{
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    DataParcelInit(requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcelInit(responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    return RESULT_SUCCESS;
}

static ResultCode WriteEnrollPinRequest(DataParcel *requestParcel, const PinEnrollParam *pinEnrollParam)
{
    if (!DataParcelWriteUint32(requestParcel, CMD_ENROLL_PIN)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_BAD_PARAM;
    }
    if (!DataParcelWriteRawData(requestParcel, (uint8_t *)pinEnrollParam, sizeof(PinEnrollParam))) {
        IAM_LOGE("Write pinEnrollParam failed");
        return RESULT_BAD_PARAM;
    }
    return RESULT_SUCCESS;
}

static ResultCode ReadEnrollPinResponse(DataParcel *responseParcel, Buffer *retTlv)
{
    uint32_t retTlvContentSize = 0;
    if (!DataParcelReadUint32(responseParcel, &retTlvContentSize)) {
        IAM_LOGE("Read retTlv contentSize failed");
        return RESULT_ERR_READ_FAILED;
    }
    uint32_t retTlvWireMaxSize = 0;
    if (!DataParcelReadUint32(responseParcel, &retTlvWireMaxSize)) {
        IAM_LOGE("Read retTlv maxSize failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (retTlvContentSize > retTlv->maxSize) {
        IAM_LOGE("retTlv contentSize %{public}u exceeds capacity %{public}u", retTlvContentSize, retTlv->maxSize);
        return RESULT_BAD_PARAM;
    }
    retTlv->contentSize = retTlvContentSize;
    const void *retTlvData = DataParcelReadRawData(responseParcel, retTlvContentSize);
    if (retTlvData == nullptr) {
        IAM_LOGE("Read retTlv data failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (memcpy_s(retTlv->buf, retTlv->maxSize, retTlvData, retTlvContentSize) != EOK) {
        IAM_LOGE("copy retTlv failed");
        return RESULT_BAD_COPY;
    }
    return RESULT_SUCCESS;
}

ResultCode DoEnrollPin(PinEnrollParam *pinEnrollParam, Buffer *retTlv)
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    DataParcel requestParcel;
    DataParcel responseParcel;
    ResultCode ret = InitRequestResponseParcels(inbuffer, outbuffer, &requestParcel, &responseParcel);
    if (ret != RESULT_SUCCESS) {
        return ret;
    }
    ret = WriteEnrollPinRequest(&requestParcel, pinEnrollParam);
    if (ret != RESULT_SUCCESS) {
        return ret;
    }
    uint32_t outlen = 0;
    ret = ClientApplicationNodeWriteAndRead(CMD_ENROLL_PIN, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return ret;
    }
    return ReadEnrollPinResponse(&responseParcel, retTlv);
}

static ResultCode WriteGenerateAlgoParameterRequest(DataParcel *requestParcel,
    const uint8_t *localDeviceId, uint32_t deviceUuidLength)
{
    if (!DataParcelWriteUint32(requestParcel, CMD_GENERATE_ALGOPARAMETER)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_BAD_PARAM;
    }
    if (!DataParcelWriteUint32(requestParcel, deviceUuidLength)) {
        IAM_LOGE("Write deviceUuidLength failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    if (!DataParcelWriteRawData(requestParcel, localDeviceId, deviceUuidLength)) {
        IAM_LOGE("Write localDeviceId failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    return RESULT_SUCCESS;
}

static ResultCode ReadGenerateAlgoParameterResponse(DataParcel *responseParcel,
    uint8_t *algoParameter, uint32_t *algoParameterLength, uint32_t *algoVersion)
{
    uint32_t algoCapacity = *algoParameterLength;
    uint32_t wireAlgoLen = 0;
    if (!DataParcelReadUint32(responseParcel, &wireAlgoLen)) {
        IAM_LOGE("Read algoParameterLength failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (wireAlgoLen > algoCapacity) {
        IAM_LOGE("algoParameterLength %{public}u exceeds capacity %{public}u", wireAlgoLen, algoCapacity);
        return RESULT_BAD_PARAM;
    }
    *algoParameterLength = wireAlgoLen;
    const void *algoParameterData = DataParcelReadRawData(responseParcel, wireAlgoLen);
    if (algoParameterData == nullptr ||
        (memcpy_s(algoParameter, algoCapacity, algoParameterData, wireAlgoLen) != EOK)) {
        IAM_LOGE("Read algoParameter or copy algoParameter failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (!DataParcelReadUint32(responseParcel, algoVersion)) {
        IAM_LOGE("Read algoVersion failed");
        return RESULT_ERR_READ_FAILED;
    }
    return RESULT_SUCCESS;
}

int32_t DoGenerateAlgoParameter(uint8_t *algoParameter, uint32_t *algoParameterLength, uint32_t *algoVersion,
    uint8_t *localDeviceId, uint32_t deviceUuidLength)
{
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    DataParcel requestParcel;
    DataParcel responseParcel;
    ResultCode ret = InitRequestResponseParcels(inbuffer, outbuffer, &requestParcel, &responseParcel);
    if (ret != RESULT_SUCCESS) {
        return static_cast<int32_t>(ret);
    }
    ret = WriteGenerateAlgoParameterRequest(&requestParcel, localDeviceId, deviceUuidLength);
    if (ret != RESULT_SUCCESS) {
        return static_cast<int32_t>(ret);
    }
    uint32_t outlen = 0;
    ret = ClientApplicationNodeWriteAndRead(CMD_GENERATE_ALGOPARAMETER, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return static_cast<int32_t>(ret);
    }
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return static_cast<int32_t>(ret);
    }
    return static_cast<int32_t>(ReadGenerateAlgoParameterResponse(&responseParcel,
        algoParameter, algoParameterLength, algoVersion));
}

static bool ReadAlgoParamOutFromParcel(DataParcel *parcel, AlgoParamOut *algoParam)
{
    if (parcel == nullptr || algoParam == nullptr) {
        return false;
    }
    if (!DataParcelReadUint32(parcel, &algoParam->algoVersion)) {
        IAM_LOGE("Read algoVersion failed");
        return false;
    }
    if (!DataParcelReadUint64(parcel, &algoParam->subType)) {
        IAM_LOGE("Read subType failed");
        return false;
    }
    const void *algoParameterData = DataParcelReadRawData(parcel, CONST_SALT_LEN);
    if (algoParameterData == nullptr) {
        IAM_LOGE("Read algoParameter failed");
        return false;
    }
    if (memcpy_s(algoParam->algoParameter, CONST_SALT_LEN, algoParameterData, CONST_SALT_LEN) != EOK) {
        IAM_LOGE("copy algoParameter failed");
        return false;
    }
    const void *challengeData = DataParcelReadRawData(parcel, CONST_CHALLENGE_LEN);
    if (challengeData == nullptr) {
        IAM_LOGE("Read challenge failed");
        return false;
    }
    if (memcpy_s(algoParam->challenge, CONST_CHALLENGE_LEN, challengeData, CONST_CHALLENGE_LEN) != EOK) {
        IAM_LOGE("copy challenge failed");
        return false;
    }
    return true;
}

ResultCode DoAllInOneAuth(uint64_t scheduleId, uint64_t templateId,
    const uint8_t *extraInfo, uint32_t extraInfoSize, AlgoParamOut *algoParam)
{
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    if (!DataParcelWriteUint32(&requestParcel, CMD_AUTH_ALLINONE)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    if (!DataParcelWriteUint64(&requestParcel, scheduleId)) {
        IAM_LOGE("Write scheduleId failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    if (!DataParcelWriteUint64(&requestParcel, templateId)) {
        IAM_LOGE("Write templateId failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    if (!DataParcelWriteUint32(&requestParcel, extraInfoSize)) {
        IAM_LOGE("Write extraInfoSize failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    if (!DataParcelWriteRawData(&requestParcel, extraInfo, extraInfoSize)) {
        IAM_LOGE("Write extraInfo failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_AUTH_ALLINONE, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return ret;
    }
    if (!ReadAlgoParamOutFromParcel(&responseParcel, algoParam)) {
        IAM_LOGE("Read algoParam failed");
        return RESULT_ERR_READ_FAILED;
    }
    return RESULT_SUCCESS;
}

ResultCode DoAuthPin(PinAuthParam *pinAuthParam, Buffer *extra, Buffer *retTlv, ResultCode *compareRet)
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    if (!DataParcelWriteUint32(&requestParcel, CMD_AUTH_PIN)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    if (!DataParcelWriteRawData(&requestParcel, (uint8_t *)pinAuthParam, sizeof(PinAuthParam))) {
        IAM_LOGE("Write pinAuthParam failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    if (WriteBufferToParcel(&requestParcel, extra) != RESULT_SUCCESS) {
        IAM_LOGE("Write extra failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_AUTH_PIN, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    // get ret
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return ret;
    }
    if (ReadBufferFromParcel(&responseParcel, retTlv) != RESULT_SUCCESS) {
        IAM_LOGE("Read retTlv failed");
        return RESULT_ERR_READ_FAILED;
    }
    // get compareRet
    int32_t compareRetTemp = 0;
    if (!DataParcelReadInt32(&responseParcel, &compareRetTemp)) {
        IAM_LOGE("Read compareRet failed");
        return RESULT_ERR_READ_FAILED;
    }
    *compareRet = static_cast<ResultCode>(compareRetTemp);
    return RESULT_SUCCESS;
}

int32_t DoQueryPinInfo(uint64_t templateId, PinCredentialInfos *pinCredentialInfo)
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    // add cmd
    if (!DataParcelWriteUint32(&requestParcel, CMD_QUERYPIN_INFO)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    // add templateId
    if (!DataParcelWriteUint64(&requestParcel, templateId)) {
        IAM_LOGE("Write templateId failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_QUERYPIN_INFO, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    // get ret
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return static_cast<int32_t>(ret);
    }
    // get pinCredentialInfo
    const void *pinCredentialInfoData = DataParcelReadRawData(&responseParcel, sizeof(PinCredentialInfos));
    if (pinCredentialInfoData == nullptr) {
        IAM_LOGE("Read pinCredentialInfo failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (memcpy_s(pinCredentialInfo, sizeof(PinCredentialInfos),
        pinCredentialInfoData, sizeof(PinCredentialInfos)) != EOK) {
        IAM_LOGE("copy pinCredentialInfo failed");
        return RESULT_BAD_COPY;
    }
    return RESULT_SUCCESS;
}

ResultCode DoDeleteTemplate(uint64_t templateId)
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    // add cmd
    if (!DataParcelWriteUint32(&requestParcel, CMD_DELETE_TEMPLATE)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    // add templateId
    if (!DataParcelWriteUint64(&requestParcel, templateId)) {
        IAM_LOGE("Write templateId failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_DELETE_TEMPLATE, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    // get ret
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return ret;
    }
    return RESULT_SUCCESS;
}

ResultCode DoGetAllInOneExecutorInfo(PinExecutorInfo *pinExecutorInfo)
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    // add cmd
    if (!DataParcelWriteUint32(&requestParcel, CMD_GET_ALLINONE_EXECUTORINFO)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_GET_ALLINONE_EXECUTORINFO, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    // get ret
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return ret;
    }
    // get pinExecutorInfo
    const void *pinExecutorInfoData = DataParcelReadRawData(&responseParcel, sizeof(PinExecutorInfo));
    if (pinExecutorInfoData == nullptr) {
        IAM_LOGE("Read pinExecutorInfo failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (memcpy_s(pinExecutorInfo, sizeof(PinExecutorInfo), pinExecutorInfoData, sizeof(PinExecutorInfo)) != EOK) {
        IAM_LOGE("copy pinExecutorInfo failed");
        return RESULT_BAD_COPY;
    }
    return RESULT_SUCCESS;
}

int32_t DoGetCollectorExecutorInfo(PinExecutorInfo *pinExecutorInfo)
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    // add cmd
    if (!DataParcelWriteUint32(&requestParcel, CMD_GET_COLLECTOREXECUTORINFO)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_GET_COLLECTOREXECUTORINFO, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    // get ret
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return static_cast<int32_t>(ret);
    }
    // get pinExecutorInfo
    const void *pinExecutorInfoData = DataParcelReadRawData(&responseParcel, sizeof(PinExecutorInfo));
    if (pinExecutorInfoData == nullptr) {
        IAM_LOGE("Read pinExecutorInfo failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (memcpy_s(pinExecutorInfo, sizeof(PinExecutorInfo), pinExecutorInfoData, sizeof(PinExecutorInfo)) != EOK) {
        IAM_LOGE("copy pinExecutorInfo failed");
        return RESULT_BAD_COPY;
    }
    return RESULT_SUCCESS;
}

ResultCode DoGetVerifierExecutorInfo(PinExecutorInfo *pinExecutorInfo)
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    // add cmd
    if (!DataParcelWriteUint32(&requestParcel, CMD_GET_VERIFIEREXECUTORINFO)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_GET_VERIFIEREXECUTORINFO, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    // get ret
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return ret;
    }
    // get pinExecutorInfo
    const void *pinExecutorInfoData = DataParcelReadRawData(&responseParcel, sizeof(PinExecutorInfo));
    if (pinExecutorInfoData == nullptr) {
        IAM_LOGE("Read pinExecutorInfo failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (memcpy_s(pinExecutorInfo, sizeof(PinExecutorInfo), pinExecutorInfoData, sizeof(PinExecutorInfo)) != EOK) {
        IAM_LOGE("copy pinExecutorInfo failed");
        return RESULT_BAD_COPY;
    }
    return RESULT_SUCCESS;
}

ResultCode DoSetAllInOneFwkParam(const uint64_t *templateIdList, uint32_t templateIdListLen,
    const uint8_t *fwkPubKey, uint32_t fwkPubKeySize)
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    // add cmd
    if (!DataParcelWriteUint32(&requestParcel, CMD_SET_ALLINONEFWKPARAM)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    // add templateIdListLen
    if (!DataParcelWriteUint32(&requestParcel, templateIdListLen)) {
        IAM_LOGE("Write templateIdListLen failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    if (templateIdListLen != 0) {
        for (uint32_t i = 0; i < templateIdListLen; i++) {
            // add templateIdList
            if (!DataParcelWriteUint64(&requestParcel, templateIdList[i])) {
                IAM_LOGE("Write templateIdList failed");
                return RESULT_ERR_WRITE_FAILED;
            }
        }
    }
    // add fwkPubKeySize
    if (!DataParcelWriteUint32(&requestParcel, fwkPubKeySize)) {
        IAM_LOGE("Write fwkPubKeySize failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    for (uint32_t i = 0; i < fwkPubKeySize; i++) {
        if (!DataParcelWriteUint8(&requestParcel, fwkPubKey[i])) {
            IAM_LOGE("Write fwkPubKey failed");
            return RESULT_ERR_WRITE_FAILED;
        }
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_SET_ALLINONEFWKPARAM, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead is failed");
        return RESULT_ERR_CA_FAILED;
    }
    // get ret
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return ret;
    }
    return RESULT_SUCCESS;
}

// for collector executor
ResultCode DoWriteAntiBruteInfoToFile(uint64_t templateId)
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    // add cmd
    if (!DataParcelWriteUint32(&requestParcel, CMD_WRITE_ANTIBRUTEINFO)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    // add templateId
    if (!DataParcelWriteUint64(&requestParcel, templateId)) {
        IAM_LOGE("Write templateId failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_WRITE_ANTIBRUTEINFO, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    // get ret
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return ret;
    }
    return RESULT_SUCCESS;
}

int32_t DoSetCollectorFwkParam(const uint8_t *fwkPubKey, uint32_t fwkPubKeySize)
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    // add cmd
    if (!DataParcelWriteUint32(&requestParcel, CMD_SET_COLLECTORFWKPARAM)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    // add fwkPubKeySize
    if (!DataParcelWriteUint32(&requestParcel, fwkPubKeySize)) {
        IAM_LOGE("Write fwkPubKeySize failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    // add fwkPubKey
    if (!DataParcelWriteRawData(&requestParcel, fwkPubKey, fwkPubKeySize)) {
        IAM_LOGE("Write fwkPubKey failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_SET_COLLECTORFWKPARAM, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    // get ret
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return static_cast<int32_t>(ret);
    }
    return RESULT_SUCCESS;
}

static ResultCode WriteCollectRequest(DataParcel *requestParcel, uint64_t scheduleId,
    const uint8_t *extraInfo, uint32_t extraInfoSize)
{
    if (!DataParcelWriteUint32(requestParcel, CMD_COLLECT)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    if (!DataParcelWriteUint64(requestParcel, scheduleId)) {
        IAM_LOGE("Write scheduleId failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    if (!DataParcelWriteUint32(requestParcel, extraInfoSize)) {
        IAM_LOGE("Write extraInfoSize failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    if (!DataParcelWriteRawData(requestParcel, extraInfo, extraInfoSize)) {
        IAM_LOGE("Write extraInfo failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    return RESULT_SUCCESS;
}

static ResultCode ReadMsgResponse(DataParcel *responseParcel, uint8_t *msg, uint32_t *msgSize)
{
    // *msgSize carries the trusted capacity on entry; do not let the wire value act as the copy bound.
    uint32_t msgCapacity = *msgSize;
    uint32_t wireMsgSize = 0;
    if (!DataParcelReadUint32(responseParcel, &wireMsgSize)) {
        IAM_LOGE("Read msgSize failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (wireMsgSize > msgCapacity) {
        IAM_LOGE("msgSize %{public}u exceeds capacity %{public}u", wireMsgSize, msgCapacity);
        return RESULT_BAD_PARAM;
    }
    *msgSize = wireMsgSize;
    const void *msgData = DataParcelReadRawData(responseParcel, wireMsgSize);
    if (msgData == nullptr || (memcpy_s(msg, msgCapacity, msgData, wireMsgSize) != EOK)) {
        IAM_LOGE("Read msgdata or copy msgdata failed");
        return RESULT_ERR_READ_FAILED;
    }
    return RESULT_SUCCESS;
}

int32_t DoCollect(uint64_t scheduleId, const uint8_t *extraInfo, uint32_t extraInfoSize,
    uint8_t *msg, uint32_t *msgSize)
{
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    DataParcel requestParcel;
    DataParcel responseParcel;
    ResultCode ret = InitRequestResponseParcels(inbuffer, outbuffer, &requestParcel, &responseParcel);
    if (ret != RESULT_SUCCESS) {
        return static_cast<int32_t>(ret);
    }
    ret = WriteCollectRequest(&requestParcel, scheduleId, extraInfo, extraInfoSize);
    if (ret != RESULT_SUCCESS) {
        return static_cast<int32_t>(ret);
    }
    uint32_t outlen = 0;
    ret = ClientApplicationNodeWriteAndRead(CMD_COLLECT, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return static_cast<int32_t>(ret);
    }
    return static_cast<int32_t>(ReadMsgResponse(&responseParcel, msg, msgSize));
}

int32_t DoCancelCollect()
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    // add cmd
    if (!DataParcelWriteUint32(&requestParcel, CMD_CANCEL_COLLECT)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_CANCEL_COLLECT, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    // get ret
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return static_cast<int32_t>(ret);
    }
    return RESULT_SUCCESS;
}

int32_t DoSendMessageToCollector(uint64_t scheduleId, const uint8_t *msg, uint32_t msgSize, AlgoParamOut *algoParam)
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    // add cmd
    if (!DataParcelWriteUint32(&requestParcel, CMD_SEND_MESSAGETOCOLLECTOR)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    // add scheduleId
    if (!DataParcelWriteUint64(&requestParcel, scheduleId)) {
        IAM_LOGE("Write scheduleId failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    // add msgSize
    if (!DataParcelWriteUint32(&requestParcel, msgSize)) {
        IAM_LOGE("Write msgSize failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    // add msg
    if (!DataParcelWriteRawData(&requestParcel, msg, msgSize)) {
        IAM_LOGE("Write msg failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_SEND_MESSAGETOCOLLECTOR, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    // get ret
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return static_cast<int32_t>(ret);
    }
    // get algoParamData
    const void *algoParamData = DataParcelReadRawData(&responseParcel, sizeof(AlgoParamOut));
    if (algoParamData == nullptr) {
        IAM_LOGE("Read algoParamData failed");
        return RESULT_ERR_READ_FAILED;
    }
    if (memcpy_s(algoParam, sizeof(AlgoParamOut), algoParamData, sizeof(AlgoParamOut)) != EOK) {
        IAM_LOGE("copy algoParam failed");
        return RESULT_BAD_COPY;
    }
    return RESULT_SUCCESS;
}

// for collector executor
static ResultCode WriteSetDataToCollectorRequest(DataParcel *requestParcel, uint64_t scheduleId,
    const uint8_t *pinData, uint32_t pinDataSize)
{
    if (!DataParcelWriteUint32(requestParcel, CMD_SET_DATATOCOLLECTOR)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    if (!DataParcelWriteUint64(requestParcel, scheduleId)) {
        IAM_LOGE("Write scheduleId failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    if (!DataParcelWriteUint32(requestParcel, pinDataSize)) {
        IAM_LOGE("Write pinDataSize failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    if (!DataParcelWriteRawData(requestParcel, pinData, pinDataSize)) {
        IAM_LOGE("Write pinData failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    return RESULT_SUCCESS;
}

int32_t DoSetDataToCollector(uint64_t scheduleId, uint8_t *pinData, uint32_t pinDataSize,
    uint8_t *msg, uint32_t *msgSize)
{
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    DataParcel requestParcel;
    DataParcel responseParcel;
    ResultCode ret = InitRequestResponseParcels(inbuffer, outbuffer, &requestParcel, &responseParcel);
    if (ret != RESULT_SUCCESS) {
        return static_cast<int32_t>(ret);
    }
    ret = WriteSetDataToCollectorRequest(&requestParcel, scheduleId, pinData, pinDataSize);
    if (ret != RESULT_SUCCESS) {
        return static_cast<int32_t>(ret);
    }
    uint32_t outlen = 0;
    ret = ClientApplicationNodeWriteAndRead(CMD_SET_DATATOCOLLECTOR, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return static_cast<int32_t>(ret);
    }
    return static_cast<int32_t>(ReadMsgResponse(&responseParcel, msg, msgSize));
}

int32_t DoSetVerifierFwkParam(const uint8_t *fwkPubKey, uint32_t fwkPubKeySize)
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    // add cmd
    if (!DataParcelWriteUint32(&requestParcel, CMD_SET_VERIFIERFWKPARAM)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    // add fwkPubKeySize
    if (!DataParcelWriteUint32(&requestParcel, fwkPubKeySize)) {
        IAM_LOGE("Write fwkPubKeySize failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    // add fwkPubKey
    if (!DataParcelWriteRawData(&requestParcel, fwkPubKey, fwkPubKeySize)) {
        IAM_LOGE("Write fwkPubKey failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_SET_VERIFIERFWKPARAM, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    // get ret
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return static_cast<int32_t>(ret);
    }
    return RESULT_SUCCESS;
}

static bool WriteVerifierMsgToParcel(DataParcel *parcel, VerifierMsg *verifierMsg)
{
    IAM_LOGI("start");
    if (verifierMsg == nullptr || parcel == nullptr) {
        IAM_LOGE("verifierMsg or parcel is nullptr");
        return false;
    }
    // add msgInSize
    if (!DataParcelWriteUint32(parcel, verifierMsg->msgInSize)) {
        IAM_LOGE("Write msgInSize failed");
        return false;
    }
    // add msgIn
    if (!DataParcelWriteRawData(parcel, verifierMsg->msgIn, verifierMsg->msgInSize)) {
        IAM_LOGE("Write msgIn failed");
        return false;
    }
    // add isAuthEnd
    if (!DataParcelWriteBool(parcel, verifierMsg->isAuthEnd)) {
        IAM_LOGE("Write isAuthEnd failed");
        return false;
    }
    // add authResult
    if (!DataParcelWriteInt32(parcel, verifierMsg->authResult)) {
        IAM_LOGE("Write authResult failed");
        return false;
    }
    return true;
}

static bool ReadVerifierMsgFromParcel(DataParcel *parcel, VerifierMsg *verifierMsg)
{
    IAM_LOGI("start");
    if (verifierMsg == nullptr || parcel == nullptr) {
        IAM_LOGE("verifierMsg or parcel is nullptr");
        return false;
    }
    uint32_t msgRepSize = 0;
    if (!DataParcelReadUint32(parcel, &msgRepSize)) {
        LOG_ERROR("Read msgRepSize failed");
        return false;
    }
    if (msgRepSize != 0) {
        if (verifierMsg->msgOutSize < msgRepSize) {
            IAM_LOGE("msgOutSize is not enough");
            return false;
        }
        verifierMsg->msgOutSize = msgRepSize;
        // get msgOut
        const void *msgOutData = DataParcelReadRawData(parcel, verifierMsg->msgOutSize);
        if (msgOutData == nullptr) {
            IAM_LOGE("Read msgOut failed");
            return false;
        }
        if (memcpy_s(verifierMsg->msgOut, verifierMsg->msgOutSize, msgOutData, verifierMsg->msgOutSize) != EOK) {
            IAM_LOGE("copy msgOut failed");
            return false;
        }
    }

    // get isAuthEnd
    if (!DataParcelReadBool(parcel, &verifierMsg->isAuthEnd)) {
        IAM_LOGE("Read isAuthEnd failed");
        return false;
    }
    // get authResult
    if (!DataParcelReadInt32(parcel, &verifierMsg->authResult)) {
        IAM_LOGE("Read authResult failed");
        return false;
    }
    return true;
}

int32_t DoVerifierAuth(uint64_t scheduleId, uint64_t templateId, VerifierMsg *verifierMsg)
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    // add cmd
    if (!DataParcelWriteUint32(&requestParcel, CMD_AUTH_VERIFIER)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    // add scheduleId
    if (!DataParcelWriteUint64(&requestParcel, scheduleId)) {
        IAM_LOGE("Write scheduleId failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    // add templateId
    if (!DataParcelWriteUint64(&requestParcel, templateId)) {
        IAM_LOGE("Write templateId failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    // add verifierMsg
    if (!WriteVerifierMsgToParcel(&requestParcel, verifierMsg)) {
        IAM_LOGE("Write verifierMsg failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_AUTH_VERIFIER, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    // get ret
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return static_cast<int32_t>(ret);
    }
    // get verifierMsg
    if (!ReadVerifierMsgFromParcel(&responseParcel, verifierMsg)) {
        IAM_LOGE("Read verifierMsg failed");
        return RESULT_ERR_READ_FAILED;
    }
    return RESULT_SUCCESS;
}

int32_t DoCancelVerifierAuth()
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    // add cmd
    if (!DataParcelWriteUint32(&requestParcel, CMD_CANCEL_VERIFIERAUTH)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_CANCEL_VERIFIERAUTH, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    // get ret
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return static_cast<int32_t>(ret);
    }
    return RESULT_SUCCESS;
}

int32_t DoSendMessageToVerifier(uint64_t scheduleId, VerifierMsg *verifierMsg)
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    // add cmd
    if (!DataParcelWriteUint32(&requestParcel, CMD_SEND_MESSAGETOVERIFIER)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    // add scheduleId
    if (!DataParcelWriteUint64(&requestParcel, scheduleId)) {
        IAM_LOGE("Write scheduleId failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    // add verifierMsg
    if (!WriteVerifierMsgToParcel(&requestParcel, verifierMsg)) {
        IAM_LOGE("Write verifierMsg failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_SEND_MESSAGETOVERIFIER, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    // get ret
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return static_cast<int32_t>(ret);
    }
    // get verifierMsg
    if (!ReadVerifierMsgFromParcel(&responseParcel, verifierMsg)) {
        IAM_LOGE("Read verifierMsg failed");
        return RESULT_ERR_READ_FAILED;
    }
    return RESULT_SUCCESS;
}

ResultCode DoAbandonPin(PinAbandonParam *pinAbandonParam, Buffer *extraInfo, Buffer *retTlv)
{
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    if (!DataParcelWriteUint32(&requestParcel, CMD_ABANDON_PIN)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    if (!DataParcelWriteRawData(&requestParcel, (uint8_t *)pinAbandonParam, sizeof(PinAbandonParam))) {
        IAM_LOGE("Write pinAbandonParam failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    if (WriteBufferToParcel(&requestParcel, extraInfo) != RESULT_SUCCESS) {
        IAM_LOGE("Write extraInfo failed");
        return RESULT_ERR_WRITE_FAILED;
    }

    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_ABANDON_PIN, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    if (!ReadResultCodeFromParcel(&responseParcel, ret) || ret != RESULT_SUCCESS) {
        IAM_LOGE("Read ret failed");
        return ret;
    }
    if (ReadBufferFromParcel(&responseParcel, retTlv) != RESULT_SUCCESS) {
        IAM_LOGE("Read retTlv failed");
        return RESULT_ERR_CA_FAILED;
    }
    return ret;
}

ResultCode DoRestartLockoutDuration(int32_t userId)
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    if (!DataParcelWriteUint32(&requestParcel, CMD_RESTART_LOCKOUT_DURATION)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    if (!DataParcelWriteInt32(&requestParcel, userId)) {
        IAM_LOGE("Write userId failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_RESTART_LOCKOUT_DURATION, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    if (!ReadResultCodeFromParcel(&responseParcel, ret)) {
        IAM_LOGE("Read ret failed");
        return RESULT_ERR_READ_FAILED;
    }
    return ret;
}

ResultCode DoInit()
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    // add cmd
    if (!DataParcelWriteUint32(&requestParcel, CMD_DO_INIT)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_DO_INIT, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    // get ret
    if (!ReadResultCodeFromParcel(&responseParcel, ret)) {
        IAM_LOGE("Read ret failed");
        return RESULT_ERR_READ_FAILED;
    }
    return ret;
}

ResultCode DoClose()
{
    IAM_LOGI("start");
    SecureMemPtr inbuffer;
    SecureMemPtr outbuffer;
    if (!AllocParcelBuffers(inbuffer, outbuffer)) {
        return RESULT_NO_MEMORY;
    }
    uint32_t outlen = 0;
    DataParcel requestParcel;
    DataParcelInit(&requestParcel, inbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    DataParcel responseParcel;
    DataParcelInit(&responseParcel, outbuffer.get(), DATA_PARCEL_MAX_BUF_SIZE);
    // add cmd
    if (!DataParcelWriteUint32(&requestParcel, CMD_DO_CLOSE)) {
        IAM_LOGE("Write cmd failed");
        return RESULT_ERR_WRITE_FAILED;
    }
    ResultCode ret = ClientApplicationNodeWriteAndRead(CMD_DO_CLOSE, inbuffer.get(),
        MAX_IN_PACKAGE, outbuffer.get(), &outlen);
    if (ret != RESULT_SUCCESS) {
        IAM_LOGE("ClientApplicationNodeWriteAndRead failed");
        return RESULT_ERR_CA_FAILED;
    }
    // get ret
    if (!ReadResultCodeFromParcel(&responseParcel, ret)) {
        IAM_LOGE("Read ret failed");
        return RESULT_ERR_READ_FAILED;
    }
    return ret;
}

ResultCode DestroyAllInOneKeyPair()
{
    return RESULT_SUCCESS;
}

} // PinAuth
} // HDI
} // OHOS
