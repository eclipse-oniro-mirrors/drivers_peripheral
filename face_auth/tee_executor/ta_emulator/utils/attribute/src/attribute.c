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

#include "attribute.h"
#include "securec.h"
#include "face_log.h"
#include "memory_adapter.h"

#ifdef IAM_TEST_ENABLE
#define IAM_STATIC
#else
#define IAM_STATIC static
#endif

static AttributeKey g_attributeKeyArray[] = {
    ATTR_RESULT_CODE,
    ATTR_SIGNATURE,
    ATTR_IDENTIFY_MODE,
    ATTR_TEMPLATE_ID,
    ATTR_TEMPLATE_ID_LIST,
    ATTR_REMAIN_ATTEMPTS,
    ATTR_LOCKOUT_DURATION,
    ATTR_SCHEDULE_ID,
    ATTR_DATA,
    ATTR_PIN_SUB_TYPE,
    ATTR_SCHEDULE_MODE,
    ATTR_PROPERTY_MODE,
    ATTR_TYPE,
    ATTR_CREDENTIAL_ID,
    ATTR_CONTROLLER,
    ATTR_CALLER_UID,
    ATTR_RESULT,
    ATTR_CAPABILITY_LEVEL,
    ATTR_ALGORITHM_INFO,
    ATTR_TIME_STAMP,
    ATTR_ROOT_SECRET,
    ATTR_ROOT,
    ATTR_ATTRS,
    ATTR_EXECUTOR_INDEX,
    ATTR_PUBLIC_KEY,
    ATTR_EXECUTOR_MATCHER,
    ATTR_LOCAL_UDID,
    ATTR_PEER_UDID,
    ATTR_USER_ID,
    ATTR_TOKEN,
    ATTR_EXECUTOR_ROLE,
    ATTR_ESL,
    ATTR_VERIFIER_UDID,
    ATTR_COLLECTOR_UDID,
    ATTR_CHALLENGE,
    ATTR_EXPIRED_SYS_TIME,
};

enum {
    ATTRIBUTE_LEN = (uint32_t)(sizeof(g_attributeKeyArray) / sizeof(g_attributeKeyArray[0]))
};

typedef struct {
    Uint8Array *values[ATTRIBUTE_LEN];
} AttributeImpl;

IAM_STATIC uint32_t Ntohl32(uint32_t in)
{
    return in;
}

IAM_STATIC uint32_t Htonl32(uint32_t in)
{
    return in;
}

IAM_STATIC uint64_t Ntohl64(uint64_t in)
{
    return in;
}

IAM_STATIC uint64_t Htonl64(uint64_t in)
{
    return in;
}

IAM_STATIC void Ntohl64Array(Uint64Array *array)
{
    for (uint32_t i = 0; i < array->contentSize; i++) {
        array->data[i] = Ntohl64(array->data[i]);
    }
}

IAM_STATIC void Htonl64Array(Uint64Array *array)
{
    for (uint32_t i = 0; i < array->contentSize; i++) {
        array->data[i] = Htonl64(array->data[i]);
    }
}

IAM_STATIC ResultCode GetAttributeIndex(AttributeKey key, uint32_t *index)
{
    for (uint32_t i = 0; i < ATTRIBUTE_LEN; ++i) {
        if (g_attributeKeyArray[i] == key) {
            *index = i;
            return RESULT_SUCCESS;
        }
    }
    return RESULT_GENERAL_ERROR;
}

IAM_STATIC ResultCode ReadDataFromMsg(const Uint8Array msg, uint32_t *readIndex, Uint8Array *retData)
{
    if (msg.contentSize <= *readIndex) {
        LOG_ERROR("msg length is not enough");
        return RESULT_GENERAL_ERROR;
    }
    if (msg.contentSize - *readIndex < retData->maxSize) {
        LOG_ERROR("remain data length is not enough");
        return RESULT_GENERAL_ERROR;
    }
    if (memcpy_s(retData->data, retData->maxSize, msg.data + *readIndex, retData->maxSize) != EOK) {
        LOG_ERROR("memcpy_s fail");
        return RESULT_GENERAL_ERROR;
    }
    retData->contentSize = retData->maxSize;

    *readIndex += retData->maxSize;
    return RESULT_SUCCESS;
}

IAM_STATIC ResultCode ReadUint32FromMsg(const Uint8Array msg, uint32_t *readIndex, uint32_t *retValue)
{
    uint32_t netOrderValue;
    Uint8Array uint8Data = {.data = (uint8_t *)&netOrderValue, .contentSize = 0, .maxSize = sizeof(netOrderValue)};
    ResultCode ret = ReadDataFromMsg(msg, readIndex, &uint8Data);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("read data fail");
        return RESULT_GENERAL_ERROR;
    }
    *retValue = Ntohl32(netOrderValue);
    return RESULT_SUCCESS;
}

IAM_STATIC ResultCode WriteDataToMsg(Uint8Array *msg, uint32_t *writeIndex, const Uint8Array data)
{
    if (msg->maxSize <= *writeIndex) {
        LOG_ERROR("msg length is not enough");
        return RESULT_GENERAL_ERROR;
    }
    if (msg->maxSize - *writeIndex < data.contentSize) {
        LOG_ERROR("remain data size is not enough");
        return RESULT_GENERAL_ERROR;
    }
    if (memcpy_s(msg->data + *writeIndex, msg->maxSize - *writeIndex, data.data, data.contentSize) != EOK) {
        LOG_ERROR("memcpy_s fail");
        return RESULT_GENERAL_ERROR;
    }
    *writeIndex += data.contentSize;
    return RESULT_SUCCESS;
}

IAM_STATIC ResultCode WriteUInt32ToMsg(Uint8Array *msg, uint32_t *writeIndex, uint32_t value)
{
    uint32_t netOrderValue = Htonl32(value);
    Uint8Array data = {.data = (uint8_t *)&netOrderValue, .contentSize = sizeof(netOrderValue),
        .maxSize = sizeof(netOrderValue)};
    ResultCode ret = WriteDataToMsg(msg, writeIndex, data);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("write data fail");
        return RESULT_GENERAL_ERROR;
    }
    return RESULT_SUCCESS;
}

IAM_STATIC ResultCode ParseAttributeSerializedMsg(Attribute *attribute, const Uint8Array msg)
{
    uint32_t readIndex = 0;
    while (readIndex < msg.contentSize) {
        uint32_t type;
        ResultCode readTypeResult = ReadUint32FromMsg(msg, &readIndex, &type);
        if (IfTrueLogError(readTypeResult != RESULT_SUCCESS, "read type fail, "
            "ret:%" LOG_PUBLIC "d", readTypeResult)) {
            return RESULT_GENERAL_ERROR;
        }

        uint32_t length;
        ResultCode readLengthResult = ReadUint32FromMsg(msg, &readIndex, &length);
        if (IfTrueLogError(readLengthResult != RESULT_SUCCESS, "read length fail, "
            "ret:%" LOG_PUBLIC "d", readLengthResult)) {
            return RESULT_GENERAL_ERROR;
        }
        if (length > msg.contentSize - readIndex) {
            LOG_ERROR("length is beyond remaining msg");
            return RESULT_GENERAL_ERROR;
        }

        Uint8Array *readData = NewUint8ArrayBySize(length);
        if (IfTrueLogError(readData == NULL, "malloc readData fail")) {
            return RESULT_BAD_ALLOC;
        }
        if (length > 0) {
            ResultCode readDataResult = ReadDataFromMsg(msg, &readIndex, readData);
            if (readDataResult != RESULT_SUCCESS) {
                DeleteUint8Array(&readData);
                return RESULT_GENERAL_ERROR;
            }
        }
        uint32_t attributeIndex;
        if (GetAttributeIndex(type, &attributeIndex) != RESULT_SUCCESS) {
            LOG_INFO("attribute:%" LOG_PUBLIC "u not found, skip", type);
            DeleteUint8Array(&readData);
            continue;
        }
        ResultCode setAttrResult = SetAttributeUint8Array(attribute, type, *readData);
        DeleteUint8Array(&readData);
        if (IfTrueLogError(setAttrResult != RESULT_SUCCESS, "set attribute fail, "
            "ret:%" LOG_PUBLIC "d", setAttrResult)) {
            return RESULT_GENERAL_ERROR;
        }
    }
    return RESULT_SUCCESS;
}

Attribute *NewEmptyAttribute(void)
{
    AttributeImpl *attribute = Malloc(sizeof(AttributeImpl));
    if (IfTrueLogError(attribute == NULL, "malloc attribute fail")) {
        return NULL;
    }
    (void)memset_s(attribute, sizeof(AttributeImpl), 0, sizeof(AttributeImpl));
    return attribute;
}

Attribute *NewAttributeFromSerializedMsg(const Uint8Array msg)
{
    if (IfTrueLogError(IsEmptyUint8Array(&msg), "msg is empty")) {
        return NULL;
    }
    if (IfTrueLogError(!IsValidUint8Array(&msg), "msg is not valid")) {
        return NULL;
    }
    Attribute *attribute = NewEmptyAttribute();
    if (IfTrueLogError(attribute == NULL, "NewEmptyAttribute failed")) {
        return NULL;
    }

    ResultCode ret = ParseAttributeSerializedMsg(attribute, msg);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("ParseAttributeSerializedMsg failed");
        DeleteAttribute((Attribute **)&attribute);
        return NULL;
    }
    return attribute;
}

ResultCode GetAttributeSerializedMsg(const Attribute *attributePublic, Uint8Array *retMsg)
{
    if (IfTrueLogError(attributePublic == NULL, "attribute is null")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(retMsg == NULL, "retMsg is null")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(!IsValidUint8Array(retMsg), "retMsg is not valid")) {
        return RESULT_BAD_PARAM;
    }

    const AttributeImpl *attribute = (const AttributeImpl *)attributePublic;
    Uint8Array *tmpRetMsg = NewUint8ArrayBySize(MAX_EXECUTOR_MSG_LEN);
    if (IfTrueLogError(tmpRetMsg == NULL, "malloc tmpRetMsg fail")) {
        return RESULT_BAD_ALLOC;
    }
    uint32_t writeIndex = 0;
    for (uint32_t i = 0; i < ATTRIBUTE_LEN; i++) {
        Uint8Array *array = attribute->values[i];
        if (array == NULL) continue;

        ResultCode writeTypeResult = WriteUInt32ToMsg(tmpRetMsg, &writeIndex, g_attributeKeyArray[i]);
        if (IfTrueLogError(writeTypeResult != RESULT_SUCCESS, "write type fail, "
            "ret:%" LOG_PUBLIC "d", writeTypeResult)) {
            DeleteUint8Array(&tmpRetMsg);
            return RESULT_GENERAL_ERROR;
        }

        ResultCode writeLengthResult = WriteUInt32ToMsg(tmpRetMsg, &writeIndex, array->contentSize);
        if (IfTrueLogError(writeLengthResult != RESULT_SUCCESS, "write length fail, "
            "ret:%" LOG_PUBLIC "d", writeLengthResult)) {
            DeleteUint8Array(&tmpRetMsg);
            return RESULT_GENERAL_ERROR;
        }

        if (array->contentSize == 0) continue;

        ResultCode writeDataResult = WriteDataToMsg(tmpRetMsg, &writeIndex, *array);
        if (IfTrueLogError(writeDataResult != RESULT_SUCCESS, "write data fail, "
            "ret:%" LOG_PUBLIC "d", writeDataResult)) {
            DeleteUint8Array(&tmpRetMsg);
            return RESULT_GENERAL_ERROR;
        }
    }
    tmpRetMsg->contentSize = writeIndex;
    if (IfTrueLogError(!MoveUint8Array(tmpRetMsg, retMsg), "move tmpRetMsg to retMsg fail")) {
        DeleteUint8Array(&tmpRetMsg);
        return RESULT_GENERAL_ERROR;
    }
    DeleteUint8Array(&tmpRetMsg);
    return RESULT_SUCCESS;
}

void DeleteAttribute(Attribute **attribute)
{
    if (IfTrueLogError(attribute == NULL, "attribute is null")) {
        return;
    }
    if (IfTrueLogError(*attribute == NULL, "*attribute is null")) {
        return;
    }
    AttributeImpl *impl = (AttributeImpl *)*attribute;
    for (uint32_t i = 0; i < ATTRIBUTE_LEN; ++i) {
        DeleteUint8Array(&impl->values[i]);
    }
    FreeAndSetNull((void **)&(*attribute));
}

ResultCode GetAttributeUint32(const Attribute *attribute, AttributeKey key, uint32_t *value)
{
    if (IfTrueLogError(attribute == NULL, "attribute is null")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(value == NULL, "value is null")) {
        return RESULT_BAD_PARAM;
    }

    uint32_t netOrderValue;
    Uint8Array uint32Data = {.data = (uint8_t *)&netOrderValue, .contentSize = 0, .maxSize = sizeof(netOrderValue)};
    ResultCode getAttrResult = GetAttributeUint8Array(attribute, key, &uint32Data);
    if (IfTrueLogError(getAttrResult != RESULT_SUCCESS, "get attribute fail, "
        "ret:%" LOG_PUBLIC "d", getAttrResult)) {
        return RESULT_GENERAL_ERROR;
    }
    if (IfTrueLogError(uint32Data.contentSize != sizeof(netOrderValue), "data size not match")) {
        return RESULT_GENERAL_ERROR;
    }

    *value = Ntohl32(netOrderValue);
    return RESULT_SUCCESS;
}

ResultCode SetAttributeUint32(Attribute *attribute, AttributeKey key, const uint32_t value)
{
    if (IfTrueLogError(attribute == NULL, "attribute is null")) {
        return RESULT_BAD_PARAM;
    }

    uint32_t netOrderValue = Htonl32(value);
    Uint8Array data = {.data = (uint8_t *)&netOrderValue, .contentSize = sizeof(netOrderValue),
        .maxSize = sizeof(netOrderValue)};
    ResultCode ret = SetAttributeUint8Array(attribute, key, data);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "set attribute fail, "
        "ret:%" LOG_PUBLIC "d", ret)) {
        return RESULT_GENERAL_ERROR;
    }
    return ret;
}

ResultCode GetAttributeInt32(const Attribute *attribute, AttributeKey key, int32_t *retValue)
{
    if (IfTrueLogError(attribute == NULL, "attribute is null")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(retValue == NULL, "retValue is null")) {
        return RESULT_BAD_PARAM;
    }
    return GetAttributeUint32(attribute, key, (uint32_t *)retValue);
}

ResultCode SetAttributeInt32(Attribute *attribute, AttributeKey key, const int32_t value)
{
    if (IfTrueLogError(attribute == NULL, "attribute is null")) {
        return RESULT_BAD_PARAM;
    }
    return SetAttributeUint32(attribute, key, (uint32_t)value);
}

ResultCode GetAttributeUint64(const Attribute *attribute, AttributeKey key, uint64_t *retValue)
{
    if (IfTrueLogError(attribute == NULL, "attribute is null")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(retValue == NULL, "retValue is null")) {
        return RESULT_BAD_PARAM;
    }
    uint64_t netOrderValue;
    Uint8Array uint64Data = {.data = (uint8_t *)&netOrderValue, .contentSize = 0, .maxSize = sizeof(netOrderValue)};
    ResultCode getAttrResult = GetAttributeUint8Array(attribute, key, &uint64Data);
    if (IfTrueLogError(getAttrResult != RESULT_SUCCESS, "get attribute fail, "
        "ret:%" LOG_PUBLIC "d", getAttrResult)) {
        return RESULT_GENERAL_ERROR;
    }
    if (IfTrueLogError(uint64Data.contentSize != sizeof(netOrderValue), "data size not match")) {
        return RESULT_GENERAL_ERROR;
    }

    *retValue = Ntohl64(netOrderValue);
    return RESULT_SUCCESS;
}

ResultCode SetAttributeUint64(Attribute *attribute, AttributeKey key, const uint64_t value)
{
    if (IfTrueLogError(attribute == NULL, "attribute is null")) {
        return RESULT_BAD_PARAM;
    }
    uint64_t netOrderValue = Htonl64(value);
    Uint8Array data = {.data = (uint8_t *)&netOrderValue, .contentSize = sizeof(netOrderValue),
        .maxSize = sizeof(netOrderValue)};
    ResultCode setAttrResult = SetAttributeUint8Array(attribute, key, data);
    if (IfTrueLogError(setAttrResult != RESULT_SUCCESS, "set attribute fail, "
        "ret:%" LOG_PUBLIC "d", setAttrResult)) {
        return RESULT_GENERAL_ERROR;
    }
    return RESULT_SUCCESS;
}

ResultCode GetAttributeLength(const Attribute *attribute, AttributeKey key, uint32_t *len)
{
    if (IfTrueLogError(attribute == NULL, "attribute is null")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(len == NULL, "len is null")) {
        return RESULT_BAD_PARAM;
    }

    const AttributeImpl *attributePri = (const AttributeImpl *)attribute;
    uint32_t attributeIndex;
    ResultCode getAttrIndexResult = GetAttributeIndex(key, &attributeIndex);
    if (IfTrueLogError(getAttrIndexResult != RESULT_SUCCESS, "get attribute index fail, "
        "ret:%" LOG_PUBLIC "d", getAttrIndexResult)) {
        return RESULT_GENERAL_ERROR;
    }

    if (attributePri->values[attributeIndex] == NULL) {
        LOG_ERROR("data is not set");
        return RESULT_GENERAL_ERROR;
    }
    *len = attributePri->values[attributeIndex]->contentSize;
    return RESULT_SUCCESS;
}

ResultCode GetAttributeUint8Array(const Attribute *attributePub, AttributeKey key, Uint8Array *retData)
{
    if (IfTrueLogError(attributePub == NULL, "attribute is null")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(retData == NULL, "retData is null")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(!IsValidUint8Array(retData), "retData is not valid")) {
        return RESULT_BAD_PARAM;
    }

    const AttributeImpl *attribute = (const AttributeImpl *)attributePub;
    uint32_t attributeIndex;
    ResultCode getAttrIndexResult = GetAttributeIndex(key, &attributeIndex);
    if (IfTrueLogError(getAttrIndexResult != RESULT_SUCCESS, "get attribute index fail, "
        "ret:%" LOG_PUBLIC "d", getAttrIndexResult)) {
        return RESULT_GENERAL_ERROR;
    }

    if (attribute->values[attributeIndex] == NULL) {
        LOG_ERROR("data is not set");
        return RESULT_GENERAL_ERROR;
    }
    if (attribute->values[attributeIndex]->data != NULL && attribute->values[attributeIndex]->contentSize != 0) {
        if (IfTrueLogError(!CopyUint8Array(*attribute->values[attributeIndex], retData), "CopyUint8Array fail")) {
            return RESULT_BAD_COPY;
        }
    } else {
        LOG_INFO("the current data is an empty array");
        retData->contentSize = 0;
    }
    return RESULT_SUCCESS;
}

ResultCode SetAttributeUint8Array(Attribute *attributePub, AttributeKey key, const Uint8Array data)
{
    if (IfTrueLogError(attributePub == NULL, "attribute is null")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(!IsValidUint8Array(&data), "data is not valid")) {
        return RESULT_BAD_PARAM;
    }

    AttributeImpl *attribute = (AttributeImpl *)attributePub;
    uint32_t attributeIndex;
    ResultCode getAttrIndexResult = GetAttributeIndex(key, &attributeIndex);
    if (IfTrueLogError(getAttrIndexResult != RESULT_SUCCESS, "get attribute index fail, "
        "ret:%" LOG_PUBLIC "d", getAttrIndexResult)) {
        return RESULT_GENERAL_ERROR;
    }

    DeleteUint8Array(&attribute->values[attributeIndex]);
    attribute->values[attributeIndex] = NewUint8ArrayByData(data.data, data.contentSize);
    if (IfTrueLogError(attribute->values[attributeIndex] == NULL, "malloc data fail")) {
        return RESULT_BAD_ALLOC;
    }
    return RESULT_SUCCESS;
}

ResultCode GetAttributeUint64Array(const Attribute *attribute, AttributeKey key, Uint64Array *retData)
{
    if (IfTrueLogError(attribute == NULL, "attribute is null")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(retData == NULL, "retData is null")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(!IsValidUint64Array(retData), "retData is not valid")) {
        return RESULT_BAD_PARAM;
    }

    Uint8Array uint64ArrayData = EMPTY_ARRAY;
    ResultCode getAttrResult = GetAttributeUint8Array(attribute, key, &uint64ArrayData);
    if (IfTrueLogError(getAttrResult != RESULT_SUCCESS, "get attribute fail, "
        "ret:%" LOG_PUBLIC "d", getAttrResult)) {
        return RESULT_GENERAL_ERROR;
    }
    if (uint64ArrayData.contentSize % sizeof(uint64_t) != 0) {
        LOG_ERROR("uint8 length %u is incorrect", uint64ArrayData.contentSize);
        ClearUint8Array(&uint64ArrayData);
        return RESULT_GENERAL_ERROR;
    }
    if (uint64ArrayData.contentSize == 0) {
        ClearUint8Array(&uint64ArrayData);
        retData->contentSize = 0;
        return RESULT_SUCCESS;
    }

    uint32_t contentSize = uint64ArrayData.contentSize / sizeof(uint64_t);
    Uint64Array tmpRetData = {.data = (uint64_t *)uint64ArrayData.data, .contentSize = contentSize,
        .maxSize = contentSize};
    bool ok = MoveUint64Array(&tmpRetData, retData);
    if (!ok) {
        LOG_ERROR("MoveUint64Array fail");
        return RESULT_GENERAL_ERROR;
    }
    Ntohl64Array(retData);
    return RESULT_SUCCESS;
}

ResultCode SetAttributeUint64Array(Attribute *attribute, AttributeKey key, const Uint64Array data)
{
    if (IfTrueLogError(attribute == NULL, "attribute is null")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(!IsValidUint64Array(&data), "data is not valid")) {
        return RESULT_BAD_PARAM;
    }

    Uint64Array *netOrderData = NewUint64ArrayByData(data.data, data.contentSize);
    if (IfTrueLogError(netOrderData == NULL, "malloc netOrderData fail")) {
        return RESULT_GENERAL_ERROR;
    }

    ResultCode ret = RESULT_GENERAL_ERROR;
    do {
        Htonl64Array(netOrderData);
        if (netOrderData->contentSize > UINT32_MAX / sizeof(uint64_t)) {
            LOG_ERROR("netOrderData->len is invalid");
            break;
        }
        uint32_t uint64ArrayDataSize = netOrderData->contentSize * sizeof(uint64_t);
        Uint8Array uint64ArrayData = {.data = (uint8_t *)netOrderData->data, .contentSize = uint64ArrayDataSize,
            .maxSize = uint64ArrayDataSize};
        ret = SetAttributeUint8Array(attribute, key, uint64ArrayData);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("SetAttributeUint8Array fail");
            break;
        }
    } while (0);

    DeleteUint64Array(&netOrderData);
    return ret;
}
