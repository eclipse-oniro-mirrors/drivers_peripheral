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

#include "framework_ta_callback.h"

#include "securec.h"

#include "memory_adapter.h"
#include "face_log.h"
#include "framework_ta_schedule_info.h"

#define MAX_RANDOM_TIME 10

typedef struct {
    FrameworkTaCallback base;
    FrameworkTaCallbackInitArgs initArgs;
    bool initialized;
} FrameworkTaCallbackImpl;

static FrameworkTaCallbackImpl g_callbackImpl;

static ResultCode SetAlgoParam(const AlgoParam algoParam)
{
    LOG_DEBUG("Enter SetAlgoParam");
    return g_callbackImpl.initArgs.paramManager->setAlgoParam(g_callbackImpl.initArgs.paramManager, algoParam);
}

static ResultCode GetEnrollParam(uint64_t scheduleId, EnrollParam *enrollParam)
{
    LOG_DEBUG("Enter GetEnrollParam");
    if (enrollParam == NULL) {
        LOG_ERROR("invalid param");
        return RESULT_BAD_PARAM;
    }
    if (scheduleId != GetScheduleId()) {
        LOG_ERROR("scheduleId is not expected");
        return RESULT_BUSY;
    }

    const EnrollParam *tmpEnrollParam = g_callbackImpl.initArgs.paramManager->getEnrollParam(g_callbackImpl.initArgs.
        paramManager);
    if (IfTrueLogError(tmpEnrollParam == NULL, "getEnrollParam failed")) {
        return RESULT_GENERAL_ERROR;
    }

    if (!CopyUint64Array(tmpEnrollParam->excludeTemplateIdList, &enrollParam->excludeTemplateIdList)) {
        LOG_ERROR("CopyUint64Array failed");
        return RESULT_BAD_PARAM;
    }
    if (!CopyUint8Array(tmpEnrollParam->extraInfo, &enrollParam->extraInfo)) {
        LOG_ERROR("CopyUint8Array failed");
        ClearUint64Array(&enrollParam->excludeTemplateIdList);
        return RESULT_BAD_PARAM;
    }

    LOG_DEBUG("GetEnrollParam success");
    return RESULT_SUCCESS;
}

static ResultCode OnEnrollResult(uint64_t scheduleId, const EnrollResult enrollResult)
{
    LOG_DEBUG("Enter OnEnrollResult");
    if (scheduleId != GetScheduleId()) {
        LOG_ERROR("ScheduleId is not expected");
        return RESULT_BUSY;
    }

    return g_callbackImpl.initArgs.resultManager->setEnrollResult(g_callbackImpl.initArgs.resultManager, enrollResult);
}

static ResultCode GetAuthParam(uint64_t scheduleId, AuthParam *authParam)
{
    LOG_DEBUG("Enter GetAuthParam");
    if (authParam == NULL) {
        LOG_ERROR("Invalid param");
        return RESULT_BAD_PARAM;
    }
    if (scheduleId != GetScheduleId()) {
        LOG_ERROR("ScheduleId is not expected");
        return RESULT_BUSY;
    }

    const AuthParam *tmpAuthParam = g_callbackImpl.initArgs.paramManager->getAuthParam(g_callbackImpl.initArgs.
        paramManager);
    if (tmpAuthParam == NULL) {
        LOG_ERROR("getAuthParam failed");
        return RESULT_GENERAL_ERROR;
    }
    if (!CopyUint64Array(tmpAuthParam->templateIdList, &authParam->templateIdList)) {
        LOG_ERROR("CopyUint64Array failed");
        return RESULT_BAD_PARAM;
    }
    if (!CopyUint8Array(tmpAuthParam->extraInfo, &authParam->extraInfo)) {
        LOG_ERROR("CopyUint8Array failed");
        ClearUint64Array(&authParam->templateIdList);
        return RESULT_BAD_PARAM;
    }
    authParam->acl = tmpAuthParam->acl;

    LOG_DEBUG("GetAuthParam success");
    return RESULT_SUCCESS;
}

static ResultCode OnAuthResult(uint64_t scheduleId, const AuthResult authResult)
{
    LOG_DEBUG("Enter OnAuthResult");
    if (scheduleId != GetScheduleId()) {
        LOG_ERROR("ScheduleId is not expected");
        return RESULT_BUSY;
    }

    return g_callbackImpl.initArgs.resultManager->setAuthResult(g_callbackImpl.initArgs.resultManager, authResult);
}

static ResultCode GetIdentifyParam(uint64_t scheduleId, IdentifyParam *identifyParam)
{
    LOG_DEBUG("Enter GetIdentifyParam");
    if (identifyParam == NULL) {
        LOG_ERROR("Invalid param");
        return RESULT_BAD_PARAM;
    }
    if (scheduleId != GetScheduleId()) {
        LOG_ERROR("ScheduleId is not expected");
        return RESULT_BUSY;
    }

    const IdentifyParam *tmpIdentifyParam = g_callbackImpl.initArgs.paramManager->getIdentifyParam(
        g_callbackImpl.initArgs.paramManager);
    if (tmpIdentifyParam == NULL) {
        LOG_ERROR("getIdentifyParam failed");
        return RESULT_GENERAL_ERROR;
    }
    if (!CopyUint64Array(tmpIdentifyParam->templateIdList, &identifyParam->templateIdList)) {
        LOG_ERROR("CopyUint64Array failed");
        return RESULT_BAD_PARAM;
    }
    if (!CopyUint8Array(tmpIdentifyParam->extraInfo, &identifyParam->extraInfo)) {
        LOG_ERROR("CopyUint8Array failed");
        ClearUint64Array(&identifyParam->templateIdList);
        return RESULT_BAD_PARAM;
    }

    LOG_DEBUG("GetIdentifyParam success");
    return RESULT_SUCCESS;
}

static ResultCode OnIdentifyResult(uint64_t scheduleId, const IdentifyResult identifyResult)
{
    LOG_DEBUG("Enter OnIdentifyResult");
    if (scheduleId != GetScheduleId()) {
        LOG_ERROR("ScheduleId is not expected");
        return RESULT_BUSY;
    }

    return g_callbackImpl.initArgs.resultManager->setIdentifyResult(g_callbackImpl.initArgs.resultManager,
        identifyResult);
}

static ResultCode PreAllocCompareFailedAttempts(uint64_t scheduleId, uint32_t *preAllocFailedAttempts)
{
    LOG_DEBUG("Enter PreAllocCompareFailedAttempts");
    if (preAllocFailedAttempts == NULL) {
        LOG_ERROR("preAllocFailedAttempts is NULL");
        return RESULT_BAD_PARAM;
    }
    if (scheduleId != GetScheduleId()) {
        LOG_ERROR("ScheduleId is not expected");
        return RESULT_BUSY;
    }

    return g_callbackImpl.initArgs.templateDatabase->getCompareFailedAttempts(g_callbackImpl.initArgs.templateDatabase,
        preAllocFailedAttempts);
}

static ResultCode AddTemplateData(uint64_t *templateId, uint64_t dataId, bool shouldBeCached, const Uint8Array data)
{
    MarkParameterUnusedBool(shouldBeCached);
    LOG_DEBUG("Enter AddTemplateData");
    if (templateId == NULL) {
        LOG_ERROR("templateId is NULL");
        return RESULT_BAD_PARAM;
    }

    return g_callbackImpl.initArgs.templateDatabase->addTemplateData(g_callbackImpl.initArgs.templateDatabase,
        templateId, dataId, data);
}

static ResultCode UpdateTemplateData(uint64_t templateId, uint64_t dataId, bool shouldBeCached, const Uint8Array data)
{
    MarkParameterUnusedBool(shouldBeCached);
    LOG_DEBUG("Enter UpdateTemplateData");
    return g_callbackImpl.initArgs.templateDatabase->updateTemplateData(g_callbackImpl.initArgs.templateDatabase,
        templateId, dataId, data);
}

static ResultCode DeleteTemplateData(uint64_t templateId, uint64_t dataId)
{
    LOG_DEBUG("Enter DeleteTemplateData");
    return g_callbackImpl.initArgs.templateDatabase->deleteTemplateData(g_callbackImpl.initArgs.templateDatabase,
        templateId, dataId);
}

static ResultCode GetTemplateData(uint64_t templateId, uint64_t dataId, Uint8Array *data)
{
    if (data == NULL) {
        LOG_ERROR("data is NULL");
        return RESULT_BAD_PARAM;
    }

    return g_callbackImpl.initArgs.templateDatabase->getTemplateData(g_callbackImpl.initArgs.templateDatabase,
        templateId, dataId, data);
}

static ResultCode GetTemplateDataIds(uint64_t templateId, Uint64Array *dataIdList)
{
    if (dataIdList == NULL) {
        LOG_ERROR("dataIdList is NULL");
        return RESULT_BAD_PARAM;
    }

    return g_callbackImpl.initArgs.templateDatabase->getTemplateDataIds(g_callbackImpl.initArgs.templateDatabase,
        templateId, dataIdList);
}

static ResultCode DeleteAllTemplateData(void)
{
    return g_callbackImpl.initArgs.templateDatabase->deleteAllTemplateData(g_callbackImpl.initArgs.templateDatabase);
}

static ResultCode SendCommand(uint32_t commandId, const Uint8Array in, Uint8Array *out)
{
    FrameworkTa *frameworkTa = g_callbackImpl.initArgs.frameworkTa;
    if (IfTrueLogError(frameworkTa == NULL, "GetFrameworkTaInstance failed")) {
        return RESULT_BAD_PARAM;
    }

    return frameworkTa->sendCommand(commandId, in, out);
}

FrameworkTaCallback *GetFrameworkTaCallbackInstance(void)
{
    if (!g_callbackImpl.initialized) {
        LOG_ERROR("not initialized");
        return NULL;
    }

    g_callbackImpl.base.setAlgoParam = SetAlgoParam;
    g_callbackImpl.base.getEnrollParam = GetEnrollParam;
    g_callbackImpl.base.onEnrollResult = OnEnrollResult;
    g_callbackImpl.base.getAuthParam = GetAuthParam;
    g_callbackImpl.base.onAuthResult = OnAuthResult;
    g_callbackImpl.base.getIdentifyParam = GetIdentifyParam;
    g_callbackImpl.base.onIdentifyResult = OnIdentifyResult;
    g_callbackImpl.base.preAllocCompareFailedAttempts = PreAllocCompareFailedAttempts;
    g_callbackImpl.base.addTemplateData = AddTemplateData;
    g_callbackImpl.base.updateTemplateData = UpdateTemplateData;
    g_callbackImpl.base.deleteTemplateData = DeleteTemplateData;
    g_callbackImpl.base.getTemplateData = GetTemplateData;
    g_callbackImpl.base.getTemplateDataIds = GetTemplateDataIds;
    g_callbackImpl.base.sendCommand = SendCommand;
    g_callbackImpl.base.deleteAllTemplateData = DeleteAllTemplateData;
    return &g_callbackImpl.base;
}

ResultCode InitFrameworkTaCallbackInstance(FrameworkTaCallbackInitArgs initArgs)
{
    if (initArgs.paramManager == NULL || initArgs.resultManager == NULL || initArgs.templateDatabase == NULL ||
            initArgs.frameworkTa == NULL) {
        LOG_ERROR("Invalid param");
        return RESULT_BAD_PARAM;
    }

    g_callbackImpl.initArgs = initArgs;
    g_callbackImpl.initialized = true;

    return RESULT_SUCCESS;
}

void DestroyFrameworkTaCallbackInstance(void)
{
    g_callbackImpl.initArgs.paramManager = NULL;
    g_callbackImpl.initArgs.resultManager = NULL;
    g_callbackImpl.initArgs.templateDatabase = NULL;
    g_callbackImpl.initArgs.frameworkTa = NULL;
    g_callbackImpl.initialized = false;
}
