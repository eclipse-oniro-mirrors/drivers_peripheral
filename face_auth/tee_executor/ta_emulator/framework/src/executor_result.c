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

#include "executor_result.h"

#include "attribute.h"
#include "crypto_adapter.h"

/* Face authentication does not use PIN sub type, set to 0 */
#define PIN_SUB_TYPE_NONE 0
/* If the face authentication is incorrect, directly switch to PIN authentication and set this attribute to 0 */
#define LOCKOUT_DURATION_NONE 0

static ResultCode SetResultDataInfo(Attribute *attribute, const ExecutorResult *executorResult)
{
    ResultCode ret = SetAttributeInt32(attribute, ATTR_RESULT_CODE, ResultCodeToCoAuth(executorResult->result));
    if (IfTrueLogError(ret != RESULT_SUCCESS, "set result code fail, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    ret = SetAttributeUint64(attribute, ATTR_SCHEDULE_ID, executorResult->scheduleId);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "set schedule id fail, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    ret = SetAttributeUint64(attribute, ATTR_TEMPLATE_ID, executorResult->templateId);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "set template id fail, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    // Face authentication does not use this attribute
    ret = SetAttributeUint64(attribute, ATTR_PIN_SUB_TYPE, PIN_SUB_TYPE_NONE);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "set pin sub type fail, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    ret = SetAttributeInt32(attribute, ATTR_REMAIN_ATTEMPTS, executorResult->remainAttempts);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "set remain times fail, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    // If the face authentication is incorrect, directly switch to PIN authentication and set this attribute to 0
    ret = SetAttributeInt32(attribute, ATTR_LOCKOUT_DURATION, LOCKOUT_DURATION_NONE);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "set lockout duration fail, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    ret = SetAttributeUint32(attribute, ATTR_CAPABILITY_LEVEL, (uint32_t)executorResult->acl);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "set acl fail, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    return RESULT_SUCCESS;
}

static ResultCode GetRootMsg(const Attribute *data, const KeyPair *keyPair, Uint8Array *rootMsg)
{
    Uint8Array dataMsg = EMPTY_ARRAY;
    ResultCode ret = GetAttributeSerializedMsg(data, &dataMsg);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "get data msg fail")) {
        return ret;
    }

    Uint8Array signature = EMPTY_ARRAY;
    ret = Ed25519Sign(keyPair, dataMsg, &signature);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Ed25519Sign fail!");
        ClearUint8Array(&dataMsg);
        return ret;
    }

    Attribute *attribute = NULL;
    do {
        attribute = NewEmptyAttribute();
        if (attribute == NULL) {
            LOG_ERROR("create empty attribute fail!");
            break;
        }
        ret = SetAttributeUint8Array(attribute, ATTR_DATA, dataMsg);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("set data fail!");
            break;
        }
        ret = SetAttributeUint8Array(attribute, ATTR_SIGNATURE, signature);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("set signature fail!");
            break;
        }
        ret = GetAttributeSerializedMsg(attribute, rootMsg);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("get serialized root fail!");
            break;
        }
    } while (0);

    ClearUint8Array(&dataMsg);
    ClearUint8Array(&signature);
    DeleteAttribute(&attribute);

    return ret;
}

static ResultCode FormatTlvMsg(const Attribute *attribute, const KeyPair *keyPair, Uint8Array *msg)
{
    Uint8Array rootMsg = EMPTY_ARRAY;
    ResultCode ret = GetRootMsg(attribute, keyPair, &rootMsg);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "get root msg fail, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    Attribute *rootAttribute = NewEmptyAttribute();
    if (rootAttribute == NULL) {
        LOG_ERROR("create empty attribute fail!");
        ClearUint8Array(&rootMsg);
        return RESULT_BAD_ALLOC;
    }
    ret = SetAttributeUint8Array(rootAttribute, ATTR_ROOT, rootMsg);
    ClearUint8Array(&rootMsg);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("set root msg fail, ret = %d", ret);
        DeleteAttribute(&rootAttribute);
        return ret;
    }
    ret = GetAttributeSerializedMsg(rootAttribute, msg);
    DeleteAttribute(&rootAttribute);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("get serialized msg fail, ret = %d", ret);
    }
    return ret;
}

ResultCode GenerateExecutorResultTlv(const ExecutorResult *executorResult, Uint8Array *resultTlv)
{
    Attribute *attribute = NewEmptyAttribute();
    if (IfTrueLogError(attribute == NULL, "create empty attribute fail!")) {
        return RESULT_BAD_ALLOC;
    }

    ResultCode ret = SetResultDataInfo(attribute, executorResult);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("set result data info fail, ret = %d", ret);
        DeleteAttribute(&attribute);
        return ret;
    }

    ret = FormatTlvMsg(attribute, executorResult->keyPair, resultTlv);
    DeleteAttribute(&attribute);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("format tlv msg fail, ret = %d", ret);
    }
    return ret;
}
