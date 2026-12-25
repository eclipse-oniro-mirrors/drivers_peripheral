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

#include "algo_ta_api.h"

#include <inttypes.h>

#include "securec.h"

#include "face_log.h"
#include "crypto_adapter.h"
#include "face_compare_algo_adapter.h"
#include "template_cache.h"

#define FACE_CAPABILITY_LEVEL ACL3

static const uint32_t SCHEDULE_ID_FIELD_SIZE = (uint32_t)sizeof(uint64_t);
static const uint32_t SCHEDULE_STATE_FIELD_SIZE = (uint32_t)sizeof(int32_t);
static const uint32_t SET_FEATURE_HEADER_SIZE = SCHEDULE_ID_FIELD_SIZE + SCHEDULE_STATE_FIELD_SIZE;
static const uint32_t SINGLE_TEMPLATE_ID_COUNT = 1;

static ResultCode ParseScheduleHeader(const Uint8Array in, uint64_t *scheduleId, ScheduleState *scheduleState)
{
    if (IsEmptyUint8Array(&in) || in.data == NULL || in.contentSize < SET_FEATURE_HEADER_SIZE) {
        LOG_ERROR("in is invalid");
        return RESULT_BAD_PARAM;
    }
    if (memcpy_s(scheduleId, sizeof(*scheduleId), in.data, sizeof(uint64_t)) != EOK) {
        LOG_ERROR("memcpy_s scheduleId fail");
        return RESULT_BAD_COPY;
    }
    if (memcpy_s(scheduleState, sizeof(*scheduleState), in.data + SCHEDULE_ID_FIELD_SIZE,
        sizeof(ScheduleState)) != EOK) {
        LOG_ERROR("memcpy_s scheduleState fail");
        return RESULT_BAD_COPY;
    }
    return RESULT_SUCCESS;
}

typedef ResultCode (*AlgoTaCommandFunc)(const Uint8Array in, Uint8Array *out);

typedef struct {
    uint32_t commandId;
    AlgoTaCommandFunc commandFunc;
} AlgoTaCommandHandler;

typedef struct {
    bool initialized;
    TemplateCache *templateCache;
    FrameworkTaCallback *frameworkTaCallback;
} AlgoTaImpl;

static AlgoTaImpl g_algoTaImpl = {.initialized = false};

ResultCode InitAlgoTa(FrameworkTaCallback *frameworkTaCallback)
{
    if (IfTrueLogError(frameworkTaCallback == NULL, "frameworkTaCallback is NULL")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(g_algoTaImpl.initialized, "already init")) {
        return RESULT_ALREADY_INIT;
    }

    g_algoTaImpl.templateCache = NewTemplateCache();
    if (IfTrueLogError(g_algoTaImpl.templateCache == NULL, "NewTemplateCache failed")) {
        return RESULT_BAD_ALLOC;
    }

    g_algoTaImpl.frameworkTaCallback = frameworkTaCallback;

    AlgoParam algoParam;
#ifdef TA_ENV_IN_REE
    algoParam.esl = ESL1;
#else
    algoParam.esl = ESL2;
#endif
    algoParam.maxTemplateAcl = FACE_CAPABILITY_LEVEL;
    InitUint8Array(&algoParam.extraInfo);
    ResultCode ret = frameworkTaCallback->setAlgoParam(algoParam);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("setAlgoParam failed, ret = %" LOG_PUBLIC "d", ret);
        DeleteTemplateCache(&g_algoTaImpl.templateCache);
        return ret;
    }

    g_algoTaImpl.initialized = true;
    return ret;
}

ResultCode DestroyAlgoTa(void)
{
    LOG_DEBUG("DestroyAlgoTa");
    if (IfTrueLogError(!g_algoTaImpl.initialized, "not init")) {
        return RESULT_NEED_INIT;
    }

    g_algoTaImpl.frameworkTaCallback = NULL;
    DeleteTemplateCache(&g_algoTaImpl.templateCache);
    g_algoTaImpl.initialized = false;
    LOG_DEBUG("DestroyAlgoTa success");
    return RESULT_SUCCESS;
}

static ResultCode IsExistSimilarTemplateData(uint64_t templateId, const Uint64Array dataIdList,
    const Uint8Array feature, bool *exist)
{
    ResultCode ret = RESULT_SUCCESS;
    bool tmpExist = false;
    for (uint32_t i = 0; i < dataIdList.contentSize; ++i) {
        Uint8Array data = EMPTY_ARRAY;
        ret = g_algoTaImpl.templateCache->getTemplateData(g_algoTaImpl.templateCache, templateId, dataIdList.data[i],
            &data);
        if (IfTrueLogError(ret != RESULT_SUCCESS, "getTemplateData failed, ret = %" LOG_PUBLIC "d", ret)) {
            return ret;
        }

        bool isMatch = false;
        ret = CompareFaceFeature(data, feature, &isMatch);
        ClearUint8Array(&data);
        if (IfTrueLogError(ret != RESULT_SUCCESS, "CompareFaceFeature failed, ret = %" LOG_PUBLIC "d", ret)) {
            return ret;
        }
        LOG_DEBUG("isMatch = %d", isMatch);
        if (isMatch) {
            tmpExist = true;
            break;
        }
    }
    *exist = tmpExist;
    return ret;
}

static ResultCode FindSimilarTemplateData(const Uint8Array feature, bool *found, uint64_t *templateId)
{
    Uint64Array templateIdList = EMPTY_ARRAY;
    ResultCode ret = g_algoTaImpl.templateCache->getTemplateIds(g_algoTaImpl.templateCache, &templateIdList);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "getTemplateIds failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    bool exist = false;
    for (uint32_t i = 0; i < templateIdList.contentSize; ++i) {
        Uint64Array dataIdList = EMPTY_ARRAY;
        ret = g_algoTaImpl.templateCache->getTemplateDataIds(g_algoTaImpl.templateCache, templateIdList.data[i],
            &dataIdList);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("getTemplateDataIds failed, ret = %" LOG_PUBLIC "d", ret);
            ClearUint64Array(&templateIdList);
            return ret;
        }

        ret = IsExistSimilarTemplateData(templateIdList.data[i], dataIdList, feature, &exist);
        ClearUint64Array(&dataIdList);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("FindSimilarTemplateData failed, ret = %" LOG_PUBLIC "d", ret);
            break;
        }
        if (exist) {
            if (templateId != NULL) {
                *templateId = templateIdList.data[i];
            }
            break;
        }
    }

    if (ret == RESULT_SUCCESS) {
        *found = exist;
    }
    ClearUint64Array(&templateIdList);
    return ret;
}

static ResultCode AddTemplateData(const Uint8Array feature, uint64_t *templateId)
{
    uint64_t dataId = 0;
    ResultCode ret = SecureRandom((uint8_t *)&dataId, sizeof(dataId));
    if (IfTrueLogError(ret != RESULT_SUCCESS, "SecureRandom failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    ret = g_algoTaImpl.frameworkTaCallback->addTemplateData(templateId, dataId, false, feature);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "addTemplateData failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    return g_algoTaImpl.templateCache->addTemplateDataByCopy(g_algoTaImpl.templateCache, *templateId, dataId, feature);
}

static ResultCode Enroll(uint64_t scheduleId, const Uint8Array feature)
{
    LOG_DEBUG("enter Enroll");
    EnrollResult enrollResult;
    ResultCode ret = RESULT_SUCCESS;
    uint64_t templateId = 0;
    Acl acl = FACE_CAPABILITY_LEVEL;
    bool found = false;
    ret = FindSimilarTemplateData(feature, &found, NULL);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "FindSimilarTemplateData failed, ret = %"
        LOG_PUBLIC "d", ret)) {
        return ret;
    }
    if (IfTrueLogError(found, "Similar template already exists")) {
        return RESULT_REACH_LIMIT;
    }

    ret = AddTemplateData(feature, &templateId);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "AddTemplateData failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    enrollResult.result = ret;
    enrollResult.acl = acl;
    enrollResult.templateIdList.data = &templateId;
    enrollResult.templateIdList.contentSize = SINGLE_TEMPLATE_ID_COUNT;
    enrollResult.templateIdList.maxSize = SINGLE_TEMPLATE_ID_COUNT;
    InitUint8Array(&enrollResult.extraInfo);
    return g_algoTaImpl.frameworkTaCallback->onEnrollResult(scheduleId, enrollResult);
}

static ResultCode Auth(uint64_t scheduleId, const Uint8Array feature)
{
    LOG_DEBUG("enter Authenticate");
    uint32_t preAllocFailedAttempts = 0;
    ResultCode ret = g_algoTaImpl.frameworkTaCallback->preAllocCompareFailedAttempts(scheduleId,
        &preAllocFailedAttempts);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "preAllocCompareFailedAttempts failed, ret = %"
        LOG_PUBLIC "d", ret)) {
        return ret;
    }
    Uint64Array templateIdList = EMPTY_ARRAY;
    ret = g_algoTaImpl.templateCache->getTemplateIds(g_algoTaImpl.templateCache, &templateIdList);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "getTemplateIds failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    AuthResult authResult;
    authResult.result = RESULT_SUCCESS;
    authResult.templateId = 0;
    authResult.returnedFailedAttempts = 0;
    InitUint8Array(&authResult.extraInfo);
    bool found = false;
    uint64_t templateId = 0;
    ret = FindSimilarTemplateData(feature, &found, &templateId);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("FindSimilarTemplateData failed, ret = %" LOG_PUBLIC "d", ret);
        ClearUint64Array(&templateIdList);
        return ret;
    }
    if (found) {
        found = false;
        for (uint32_t i = 0; i < templateIdList.contentSize; ++i) {
            if (templateId == templateIdList.data[i]) {
                found = true;
                break;
            }
        }
    }
    if (!found) {
        LOG_ERROR("No similar template found or templateId not match");
        authResult.result = RESULT_COMPARE_FAIL;
        ++preAllocFailedAttempts;
        authResult.templateId = 0;
        authResult.returnedFailedAttempts = preAllocFailedAttempts;
    } else {
        authResult.templateId = templateId;
    }
    ClearUint64Array(&templateIdList);

    return g_algoTaImpl.frameworkTaCallback->onAuthResult(scheduleId, authResult);
}

static ResultCode Identify(uint64_t scheduleId, const Uint8Array feature)
{
    LOG_DEBUG("enter Identify");
    bool found = false;
    uint64_t templateId = 0;
    ResultCode ret = FindSimilarTemplateData(feature, &found, &templateId);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "FindSimilarTemplateData failed, ret = %"
        LOG_PUBLIC "d", ret)) {
        return ret;
    }

    IdentifyResult identifyResult;
    InitUint8Array(&identifyResult.extraInfo);
    if (!found) {
        LOG_ERROR("No similar template found");
        identifyResult.templateId = 0;
        identifyResult.result = RESULT_COMPARE_FAIL;
    } else {
        identifyResult.templateId = templateId;
        identifyResult.result = RESULT_SUCCESS;
    }

    return g_algoTaImpl.frameworkTaCallback->onIdentifyResult(scheduleId, identifyResult);
}

static ResultCode OnSetFeatureCommand(const Uint8Array in, Uint8Array *out)
{
    MarkParameterUnused(out);
    LOG_DEBUG("enter OnSetFeatureCommand");
    uint64_t scheduleId = 0;
    ScheduleState scheduleState = IDLE;
    ResultCode parseRet = ParseScheduleHeader(in, &scheduleId, &scheduleState);
    if (parseRet != RESULT_SUCCESS) {
        return parseRet;
    }
    uint32_t offset = SET_FEATURE_HEADER_SIZE;
    Uint8Array feature = {.data = in.data + offset, .contentSize = in.contentSize - offset,
        .maxSize = in.maxSize - offset};
    if (IfTrueLogError(IsEmptyUint8Array(&feature), "feature is invalid")) {
        return RESULT_BAD_PARAM;
    }

    ResultCode ret;
    switch (scheduleState) {
        case ENROLLING:
            ret = Enroll(scheduleId, feature);
            break;
        case AUTHENTICATING:
            ret = Auth(scheduleId, feature);
            break;
        case IDENTIFYING:
            ret = Identify(scheduleId, feature);
            break;
        default:
            ret = RESULT_BAD_PARAM;
            LOG_ERROR("scheduleState = %" LOG_PUBLIC "d not supported", scheduleState);
            break;
    }

    LOG_DEBUG("leave OnSetFeatureCommand, ret = %" LOG_PUBLIC "d", ret);
    return ret;
}

static bool IsContainIdInArray(uint64_t id, const Uint64Array idList)
{
    for (uint32_t i = 0; i < idList.contentSize; ++i) {
        if (id == idList.data[i]) {
            return true;
        }
    }
    return false;
}

static ResultCode DeleteRedundantCache(const Uint64Array templateIdList)
{
    Uint64Array cacheTemplateIdList = EMPTY_ARRAY;
    ResultCode ret = g_algoTaImpl.templateCache->getTemplateIds(g_algoTaImpl.templateCache, &cacheTemplateIdList);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "getTemplateIds failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    for (uint32_t i = 0; i < cacheTemplateIdList.contentSize; ++i) {
        uint64_t cacheTemplateId = cacheTemplateIdList.data[i];
        if (!IsContainIdInArray(cacheTemplateId, templateIdList)) {
            ret = g_algoTaImpl.templateCache->deleteTemplateDataByTemplateId(g_algoTaImpl.templateCache,
                cacheTemplateId);
            if (ret != RESULT_SUCCESS) {
                LOG_ERROR("deleteTemplate failed, ret = %" LOG_PUBLIC "d", ret);
                break;
            }
        }
    }
    ClearUint64Array(&cacheTemplateIdList);

    return ret;
}

static ResultCode AddTemplateIdToCache(uint64_t templateId)
{
    Uint64Array dataIdList = EMPTY_ARRAY;
    ResultCode ret = g_algoTaImpl.frameworkTaCallback->getTemplateDataIds(templateId, &dataIdList);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "getTemplateDataIds failed, ret = %"
        LOG_PUBLIC "d", ret)) {
        return ret;
    }

    for (uint32_t j = 0; j < dataIdList.contentSize; ++j) {
        uint64_t dataId = dataIdList.data[j];
        Uint8Array data = EMPTY_ARRAY;
        ret = g_algoTaImpl.frameworkTaCallback->getTemplateData(templateId, dataId, &data);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("getTemplateData failed, ret = %" LOG_PUBLIC "d", ret);
            ClearUint64Array(&dataIdList);
            return ret;
        }
        ret = g_algoTaImpl.templateCache->addTemplateDataByMove(g_algoTaImpl.templateCache, templateId, dataId,
            &data);
        ClearUint8Array(&data);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("addTemplateDataByMove failed, ret = %" LOG_PUBLIC "d", ret);
            ClearUint64Array(&dataIdList);
            return ret;
        }
    }
    ClearUint64Array(&dataIdList);

    return RESULT_SUCCESS;
}

static ResultCode AddTemplateToCache(const Uint64Array templateIdList)
{
    LOG_DEBUG("enter AddTemplateToCache");
    Uint64Array cacheTemplateIdList = EMPTY_ARRAY;
    ResultCode ret = g_algoTaImpl.templateCache->getTemplateIds(g_algoTaImpl.templateCache, &cacheTemplateIdList);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "getTemplateIds failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    for (uint32_t i = 0; i < templateIdList.contentSize; ++i) {
        uint64_t templateId = templateIdList.data[i];
        if (!IsContainIdInArray(templateId, cacheTemplateIdList)) {
            ret = AddTemplateIdToCache(templateId);
            if (ret != RESULT_SUCCESS) {
                LOG_ERROR("AddTemplateIdToCache failed, ret = %" LOG_PUBLIC "d", ret);
                ClearUint64Array(&cacheTemplateIdList);
                return ret;
            }
        }
    }

    ClearUint64Array(&cacheTemplateIdList);
    LOG_DEBUG("leave AddTemplateToCache");
    return RESULT_SUCCESS;
}

static ResultCode SetCachedTemplates(const Uint64Array templateIdList)
{
    LOG_DEBUG("enter SetCachedTemplates");

    if (IsEmptyUint64Array(&templateIdList)) {
        LOG_INFO("templateIdList is empty");
        return g_algoTaImpl.templateCache->deleteAllTemplateData(g_algoTaImpl.templateCache);
    }

    if (!g_algoTaImpl.templateCache->isEmpty(g_algoTaImpl.templateCache)) {
        ResultCode ret = DeleteRedundantCache(templateIdList);
        if (IfTrueLogError(ret != RESULT_SUCCESS, "DeleteRedundantCache failed, ret = %"
            LOG_PUBLIC "d", ret)) {
            return ret;
        }
    }
    return AddTemplateToCache(templateIdList);
}

static ResultCode GetEnrollParam(uint64_t scheduleId)
{
    LOG_DEBUG("enter GetEnrollParam");
    EnrollParam enrollParam = {.excludeTemplateIdList = EMPTY_ARRAY, .extraInfo = EMPTY_ARRAY};
    ResultCode ret = g_algoTaImpl.frameworkTaCallback->getEnrollParam(scheduleId, &enrollParam);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "GetEnrollParam failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }
    ClearUint8Array(&enrollParam.extraInfo);

    ret = SetCachedTemplates(enrollParam.excludeTemplateIdList);
    ClearUint64Array(&enrollParam.excludeTemplateIdList);
    LOG_DEBUG("leave GetEnrollParam, ret = %" LOG_PUBLIC "d", ret);
    return ret;
}

static ResultCode GetAuthParam(uint64_t scheduleId)
{
    LOG_DEBUG("enter GetAuthParam");
    AuthParam authParam = {.acl = FACE_CAPABILITY_LEVEL, .templateIdList = EMPTY_ARRAY, .extraInfo = EMPTY_ARRAY};
    ResultCode ret = g_algoTaImpl.frameworkTaCallback->getAuthParam(scheduleId, &authParam);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "GetAuthParam failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }
    ClearUint8Array(&authParam.extraInfo);
    if (authParam.acl > FACE_CAPABILITY_LEVEL) {
        ClearUint64Array(&authParam.templateIdList);
        LOG_ERROR("Insufficient acl permission");
        return RESULT_TRUST_LEVEL_NOT_SUPPORT;
    }
    ret = SetCachedTemplates(authParam.templateIdList);
    ClearUint64Array(&authParam.templateIdList);
    LOG_DEBUG("leave GetAuthParam, ret = %" LOG_PUBLIC "d", ret);
    return ret;
}

static ResultCode GetIdentifyParam(uint64_t scheduleId)
{
    LOG_DEBUG("enter GetIdentifyParam");
    IdentifyParam identifyParam = {.templateIdList = EMPTY_ARRAY, .extraInfo = EMPTY_ARRAY};
    ResultCode ret = g_algoTaImpl.frameworkTaCallback->getIdentifyParam(scheduleId, &identifyParam);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "GetIdentifyParam failed, ret = %"
        LOG_PUBLIC "d", ret)) {
        return ret;
    }
    ClearUint8Array(&identifyParam.extraInfo);

    ret = SetCachedTemplates(identifyParam.templateIdList);
    ClearUint64Array(&identifyParam.templateIdList);
    LOG_DEBUG("leave GetIdentifyParam, ret = %" LOG_PUBLIC "d", ret);
    return ret;
}

static ResultCode OnGetParamCommand(const Uint8Array in, Uint8Array *out)
{
    MarkParameterUnused(out);
    LOG_DEBUG("enter OnGetParamCommand");
    uint64_t scheduleId = 0;
    ScheduleState scheduleState = IDLE;
    ResultCode parseRet = ParseScheduleHeader(in, &scheduleId, &scheduleState);
    if (parseRet != RESULT_SUCCESS) {
        return parseRet;
    }
    ResultCode ret;
    switch (scheduleState) {
        case ENROLLING:
            ret = GetEnrollParam(scheduleId);
            break;
        case AUTHENTICATING:
            ret = GetAuthParam(scheduleId);
            break;
        case IDENTIFYING:
            ret = GetIdentifyParam(scheduleId);
            break;
        default:
            LOG_ERROR("scheduleState = %" LOG_PUBLIC "d not supported", scheduleState);
            ret = RESULT_BAD_PARAM;
    }
    LOG_DEBUG("leave OnGetParamCommand");
    return ret;
}

static ResultCode OnSetCachedTemplatesCommand(const Uint8Array in, Uint8Array *out)
{
    MarkParameterUnused(out);
    LOG_DEBUG("enter OnSetCachedTemplatesCommand");
    if (IsEmptyUint8Array(&in) || in.data == NULL) {
        LOG_ERROR("in is invalid");
        return RESULT_BAD_PARAM;
    }
    if (in.contentSize % sizeof(uint64_t) != 0) {
        LOG_ERROR("in.contentSize is not aligned to uint64_t");
        return RESULT_BAD_PARAM;
    }
    Uint64Array cachedTemplateList = {.data = (uint64_t *)in.data,
        .contentSize = in.contentSize / sizeof(uint64_t), .maxSize = in.contentSize / sizeof(uint64_t)};
    return SetCachedTemplates(cachedTemplateList);
}

static ResultCode OnRollbackCommand(const Uint8Array in, Uint8Array *out)
{
    MarkParameterUnused(out);
    LOG_DEBUG("enter OnRollbackCommand");
    if (IsEmptyUint8Array(&in) || in.data == NULL) {
        LOG_ERROR("in is invalid");
        return RESULT_BAD_PARAM;
    }
    if (in.contentSize < SCHEDULE_STATE_FIELD_SIZE) {
        LOG_ERROR("in.contentSize is too small");
        return RESULT_BAD_PARAM;
    }
    if (in.contentSize > SCHEDULE_STATE_FIELD_SIZE &&
        (in.contentSize - SCHEDULE_STATE_FIELD_SIZE) % sizeof(uint64_t) != 0) {
        LOG_ERROR("template id list size is invalid");
        return RESULT_BAD_PARAM;
    }
    ScheduleState scheduleState = *(ScheduleState *)in.data;
    uint32_t contentSize = (in.contentSize - SCHEDULE_STATE_FIELD_SIZE) / sizeof(uint64_t);

    ResultCode ret = RESULT_SUCCESS;
    switch (scheduleState) {
        case ENROLLING: {
            if (contentSize > 0) {
                Uint64Array templateIdList = {.data = (uint64_t *)(in.data + SCHEDULE_STATE_FIELD_SIZE),
                    .contentSize = contentSize, .maxSize = contentSize};
                ret = g_algoTaImpl.templateCache->deleteTemplateDataByTemplateIds(g_algoTaImpl.templateCache,
                    templateIdList);
            }
            break;
        }
        case AUTHENTICATING:
            break;
        case IDENTIFYING:
            break;
        default:
            LOG_ERROR("scheduleState = %" LOG_PUBLIC "d not supported", scheduleState);
            return RESULT_OPERATION_NOT_SUPPORT;
    }

    LOG_DEBUG("leave OnRollbackCommand, ret = %" LOG_PUBLIC "d", ret);
    return ret;
}

static ResultCode OnDeleteTemplateDataCommand(const Uint8Array in, Uint8Array *out)
{
    MarkParameterUnused(out);
    LOG_DEBUG("enter OnDeleteTemplateDataCommand");
    if (IfTrueLogError(IsEmptyUint8Array(&in), "in is invalid")) {
        return RESULT_BAD_PARAM;
    }
    if (in.data == NULL || in.contentSize % sizeof(uint64_t) != 0) {
        LOG_ERROR("in.contentSize is invalid");
        return RESULT_BAD_PARAM;
    }

    uint32_t contentSize = in.contentSize / sizeof(uint64_t);
    Uint64Array templateIdList = {.data = (uint64_t *)in.data, .contentSize = contentSize, .maxSize = contentSize};
    return g_algoTaImpl.templateCache->deleteTemplateDataByTemplateIds(g_algoTaImpl.templateCache, templateIdList);
}

static AlgoTaCommandHandler g_algoTaCommandHandlers[] = {
    {ALGO_TA_CMD_GET_PARAM, OnGetParamCommand},
    {ALGO_TA_CMD_SET_FEATURE, OnSetFeatureCommand},
    {ALGO_TA_CMD_SET_CACHED_TEMPLATES, OnSetCachedTemplatesCommand},
    {ALGO_TA_CMD_ROLLBACK, OnRollbackCommand},
    {ALGO_TA_CMD_DELETE_TEMPLATE_DATA, OnDeleteTemplateDataCommand}
};

ResultCode SendCommandToAlgoTa(uint32_t commandId, const Uint8Array in, Uint8Array *out)
{
    LOG_DEBUG("enter SendCommandToAlgoTa, commandId = %" LOG_PUBLIC "#x", commandId);
    if (IfTrueLogError(!g_algoTaImpl.initialized, "not init")) {
        return RESULT_NEED_INIT;
    }
    if (IfTrueLogError(!(commandId & ALGO_TA_CMD_MASK), "commandId is not in ALGO_TA_CMD_MASK")) {
        return RESULT_BAD_PARAM;
    }

    AlgoTaCommandFunc func = NULL;
    uint32_t size = sizeof(g_algoTaCommandHandlers) / sizeof(AlgoTaCommandHandler);
    for (uint32_t i = 0; i < size; i++) {
        if (g_algoTaCommandHandlers[i].commandId == commandId) {
            LOG_INFO("find commandId = %" LOG_PUBLIC "#x", commandId);
            func = g_algoTaCommandHandlers[i].commandFunc;
            break;
        }
    }
    if (func == NULL) {
        LOG_ERROR("commandId = %" LOG_PUBLIC "#x not found", commandId);
        return RESULT_BAD_PARAM;
    }

    LOG_DEBUG("leave SendCommandToAlgoTa, commandId = %" LOG_PUBLIC "#x", commandId);
    return func(in, out);
}
