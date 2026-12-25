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

#include "framework_ta.h"

#include "securec.h"

#include "memory_adapter.h"
#include "face_log.h"
#include "crypto_adapter.h"
#include "algo_ta_api.h"
#include "template_database.h"
#include "framework_ta_callback.h"
#include "framework_ta_param_manager.h"
#include "framework_ta_result_manager.h"
#include "framework_ta_schedule_info.h"
#include "executor_result.h"

#define MAX_FAILED_ATTEMPTS 5

typedef struct {
    FrameworkTaParamManager *paramManager;
    FrameworkTaResultManager *resultManager;
    TemplateDatabase *templateDatabase;
    KeyPair *keyPair;
    FrameworkTaCallback *frameworkTaCallback;
    Acl maxTemplateAcl;
    Esl esl;
} FrameworkTaImplData;

typedef struct {
    FrameworkTa base;
    FrameworkTaImplData *data;
    bool initialized;
} FrameworkTaImpl;

typedef ResultCode (*FrameworkTaCommandFunc)(FrameworkTaImplData *implData, const Uint8Array in, Uint8Array *out);

typedef struct {
    uint32_t commandId;
    FrameworkTaCommandFunc commandFunc;
} FrameworkTaCommandHandler;

static FrameworkTaImpl g_frameworkTaImpl = {.data = NULL, .initialized = false};

static bool ConstructMember(FrameworkTaImplData *implData)
{
    bool ok = false;
    implData->keyPair = NULL;
    implData->paramManager = NULL;
    implData->resultManager = NULL;
    implData->templateDatabase = NULL;
    implData->frameworkTaCallback = NULL;
    do {
        implData->keyPair = NewEd25519KeyPair();
        if (implData->keyPair == NULL) {
            LOG_ERROR("NewEd25519KeyPair failed");
            break;
        }
        implData->paramManager = NewFrameworkTaParamManager();
        if (implData->paramManager == NULL) {
            LOG_ERROR("NewFrameworkTaParamManager failed");
            break;
        }
        implData->resultManager = NewFrameworkTaResultManager();
        if (implData->resultManager == NULL) {
            LOG_ERROR("NewFrameworkTaResultManager failed");
            break;
        }
        implData->templateDatabase = NewTemplateDatabase(MAX_FAILED_ATTEMPTS);
        if (implData->templateDatabase == NULL) {
            LOG_ERROR("NewTemplateDatabase failed");
            break;
        }
        ok = true;
    } while (false);

    if (!ok) {
        DeleteFrameworkTaResultManager(&implData->resultManager);
        DeleteFrameworkTaParamManager(&implData->paramManager);
        DeleteEd25519KeyPair(&implData->keyPair);
    }
    return ok;
}

static FrameworkTaImplData *NewFrameworkTaImplData(void)
{
    FrameworkTaImplData *implData = (FrameworkTaImplData *)Malloc(sizeof(FrameworkTaImplData));
    if (implData == NULL) {
        LOG_ERROR("Malloc failed");
        return NULL;
    }
    if (memset_s(implData, sizeof(FrameworkTaImplData), 0, sizeof(FrameworkTaImplData)) != EOK) {
        LOG_ERROR("memset_s failed");
        FreeAndSetNull((void **)&(implData));
        return NULL;
    }

    if (!ConstructMember(implData)) {
        LOG_ERROR("ConstructMember failed");
        (void)memset_s(implData, sizeof(FrameworkTaImplData), 0, sizeof(FrameworkTaImplData));
        FreeAndSetNull((void **)&(implData));
        return NULL;
    }

    return implData;
}

static void DeleteFrameworkTa(FrameworkTaImplData **implData)
{
    FrameworkTaImplData *data = *implData;
    DeleteTemplateDatabase(&data->templateDatabase);
    DeleteFrameworkTaResultManager(&data->resultManager);
    DeleteFrameworkTaParamManager(&data->paramManager);
    DeleteEd25519KeyPair(&data->keyPair);
    (void)memset_s(data, sizeof(FrameworkTaImplData), 0, sizeof(FrameworkTaImplData));
    FreeAndSetNull((void **)&(data));
    *implData = NULL;
}

static ResultCode InitFrameworkCallback(FrameworkTaImplData *implData)
{
    FrameworkTaCallbackInitArgs initArgs = {
        .paramManager = implData->paramManager,
        .resultManager = implData->resultManager,
        .templateDatabase = implData->templateDatabase,
        .frameworkTa = &g_frameworkTaImpl.base
    };
    ResultCode ret = InitFrameworkTaCallbackInstance(initArgs);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("InitFrameworkTaCallbackInstance failed, ret = %" LOG_PUBLIC "d", ret);
        return ret;
    }
    implData->frameworkTaCallback = GetFrameworkTaCallbackInstance();
    if (implData->frameworkTaCallback == NULL) {
        LOG_ERROR("GetFrameworkTaCallback failed");
        DestroyFrameworkTaCallbackInstance();
        return RESULT_GENERAL_ERROR;
    }
    return RESULT_SUCCESS;
}

static void DestroyFrameworkTaCallback(FrameworkTaImplData *implData)
{
    DestroyFrameworkTaCallbackInstance();
    implData->frameworkTaCallback = NULL;
}

static ResultCode Init(void)
{
    LOG_DEBUG("Init FrameworkTa");
    if (g_frameworkTaImpl.initialized) {
        LOG_ERROR("FrameworkTa already initialized");
        return RESULT_ALREADY_INIT;
    }

    g_frameworkTaImpl.data = NewFrameworkTaImplData();
    if (IfTrueLogError(g_frameworkTaImpl.data == NULL, "NewFrameworkTaImplData failed")) {
        return RESULT_BAD_ALLOC;
    }

    ResultCode ret = InitFrameworkCallback(g_frameworkTaImpl.data);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("InitFrameworkCallback failed, ret = %" LOG_PUBLIC "d", ret);
        DeleteFrameworkTa(&g_frameworkTaImpl.data);
        return ret;
    }

    ret = InitAlgoTa(g_frameworkTaImpl.data->frameworkTaCallback);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("InitAlgoTa failed, ret = %" LOG_PUBLIC "d", ret);
        DestroyFrameworkTaCallback(g_frameworkTaImpl.data);
        DeleteFrameworkTa(&g_frameworkTaImpl.data);
        return ret;
    }

    const AlgoParam *algoParam = g_frameworkTaImpl.data->paramManager->getAlgoParam(
        g_frameworkTaImpl.data->paramManager);
    if (algoParam == NULL) {
        LOG_ERROR("GetAlgoParam failed");
        DestroyAlgoTa();
        DestroyFrameworkTaCallback(g_frameworkTaImpl.data);
        DeleteFrameworkTa(&g_frameworkTaImpl.data);
        return RESULT_GENERAL_ERROR;
    }

    g_frameworkTaImpl.data->maxTemplateAcl = algoParam->maxTemplateAcl;
    g_frameworkTaImpl.data->esl = algoParam->esl;

    SetScheduleState(IDLE);
    g_frameworkTaImpl.initialized = true;
    LOG_DEBUG("Init FrameworkTa success");
    return ret;
}

static ResultCode Destroy(void)
{
    LOG_DEBUG("Destroy FrameworkTa");
    if (!g_frameworkTaImpl.initialized) {
        LOG_ERROR("FrameworkTa not initialized");
        return RESULT_NEED_INIT;
    }

    SetScheduleState(IDLE);
    ResultCode ret = DestroyAlgoTa();
    if (IfTrueLogError(ret != RESULT_SUCCESS, "DoDestroyAlgoTa failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }
    DestroyFrameworkTaCallback(g_frameworkTaImpl.data);
    DeleteFrameworkTa(&g_frameworkTaImpl.data);

    if (memset_s(&g_frameworkTaImpl, sizeof(FrameworkTaImpl), 0, sizeof(FrameworkTaImpl)) != EOK) {
        LOG_ERROR("memset_s failed");
        g_frameworkTaImpl.initialized = false;
        return RESULT_GENERAL_ERROR;
    }
    LOG_DEBUG("Destroy FrameworkTa success");
    return RESULT_SUCCESS;
}

static ResultCode GetFaceExecutorInfo(FaceExecutorInfo *executorInfo)
{
    LOG_DEBUG("Enter GetFaceExecutorInfo");
    if (IfTrueLogError(executorInfo == NULL, "FrameworkTa or executorInfo is NULL")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(g_frameworkTaImpl.data == NULL, "FrameworkTa is not init")) {
        return RESULT_NEED_INIT;
    }

    if (IfTrueLogError(!IsEd25519KeyPairValid(g_frameworkTaImpl.data->keyPair), "KeyPair is invalid")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(!CopyUint8Array(g_frameworkTaImpl.data->keyPair->publicKey,
        &executorInfo->publicKey), "CopyUint8Array failed")) {
        return RESULT_BAD_COPY;
    }
    executorInfo->esl = g_frameworkTaImpl.data->esl;
    executorInfo->maxTemplateAcl = g_frameworkTaImpl.data->maxTemplateAcl;

    LOG_DEBUG("Exit GetFaceExecutorInfo");
    return RESULT_SUCCESS;
}

static ResultCode OnRegisterFinish(const Uint64Array templateIdList, const Uint8Array frameworkPublicKey,
    const Uint8Array extraInfo)
{
    LOG_DEBUG("Enter OnRegisterFinish");
    MarkParameterUnused(&frameworkPublicKey);
    MarkParameterUnused(&extraInfo);
    if (IfTrueLogError(g_frameworkTaImpl.data == NULL, "FrameworkTa is not init")) {
        return RESULT_NEED_INIT;
    }

    Uint64Array templateIdListInDatabase = EMPTY_ARRAY;
    ResultCode ret = g_frameworkTaImpl.data->templateDatabase->getTemplateIds(g_frameworkTaImpl.data->templateDatabase,
        &templateIdListInDatabase);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "GetTemplateDataIds failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    Uint64Array *deleteTemplateIdList = NewUint64ArrayBySize(templateIdListInDatabase.contentSize);
    if (deleteTemplateIdList == NULL) {
        LOG_ERROR("NewUint64ArrayBySize failed");
        ClearUint64Array(&templateIdListInDatabase);
        return RESULT_BAD_ALLOC;
    }

    for (uint32_t i = 0; i < templateIdListInDatabase.contentSize; ++i) {
        uint64_t templateId = templateIdListInDatabase.data[i];
        bool found = false;
        for (uint32_t j = 0; j < templateIdList.contentSize; ++j) {
            if (templateIdList.data[j] == templateId) {
                found = true;
                break;
            }
        }
        if (!found) {
            deleteTemplateIdList->data[deleteTemplateIdList->contentSize++] = templateId;
        }
    }
    ClearUint64Array(&templateIdListInDatabase);

    if (deleteTemplateIdList->contentSize > 0) {
        ret = g_frameworkTaImpl.data->templateDatabase->deleteTemplateDataByTemplateIds(
            g_frameworkTaImpl.data->templateDatabase, *deleteTemplateIdList);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("DeleteTemplateDataByTemplateIds failed, ret = %" LOG_PUBLIC "d", ret);
        }
    }
    DeleteUint64Array(&deleteTemplateIdList);
    return ret;
}

static ResultCode BeginEnroll(uint64_t scheduleId, const Uint8Array in, Uint8Array *out)
{
    MarkParameterUnused(&in);
    MarkParameterUnused(&out);
    LOG_DEBUG("Enter BeginEnroll");

    if (IfTrueLogError(g_frameworkTaImpl.data == NULL, "FrameworkTa is not init")) {
        return RESULT_NEED_INIT;
    }
    if (IfTrueLogError(GetScheduleState() != IDLE, "ScheduleState is not IDLE, schedule state"
        " = %" LOG_PUBLIC "d", GetScheduleState())) {
        return RESULT_BUSY;
    }

    Uint64Array templateIdList = EMPTY_ARRAY;
    ResultCode ret = g_frameworkTaImpl.data->templateDatabase->getTemplateIds(g_frameworkTaImpl.data->templateDatabase,
        &templateIdList);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "GetTemplateDataIds failed")) {
        return ret;
    }
    EnrollParam enrollParam = {.excludeTemplateIdList = templateIdList, .extraInfo = EMPTY_ARRAY};
    ret = g_frameworkTaImpl.data->paramManager->setEnrollParam(g_frameworkTaImpl.data->paramManager, enrollParam);
    ClearUint64Array(&templateIdList);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "SetEnrollParam failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    SetScheduleId(scheduleId);
    SetScheduleState(ENROLLING);
    LOG_DEBUG("Exit BeginEnroll");
    return RESULT_SUCCESS;
}

static ResultCode RollbackEnroll(FrameworkTaImplData *implData, const EnrollResult *enrollResult)
{
    uint32_t scheduleState = (uint32_t)GetScheduleState();
    uint32_t templateIdListSize = enrollResult->templateIdList.contentSize * sizeof(uint64_t);
    uint32_t contentSize = sizeof(scheduleState) + templateIdListSize;
    Uint8Array *in = NewUint8ArrayBySize(contentSize);
    if (IfTrueLogError(in == NULL, "NewUint8ArrayBySize failed")) {
        return RESULT_BAD_ALLOC;
    }

    *(uint32_t *)(in->data) = scheduleState;
    if (!IsEmptyUint64Array(&enrollResult->templateIdList)) {
        if (memcpy_s(in->data + sizeof(scheduleState), in->maxSize - sizeof(scheduleState),
            (uint8_t *)enrollResult->templateIdList.data, templateIdListSize) != EOK) {
            LOG_ERROR("memcpy_s failed");
            DeleteUint8Array(&in);
            return RESULT_BAD_COPY;
        }
    }

    ResultCode ret = SendCommandToAlgoTa(ALGO_TA_CMD_ROLLBACK, *in, NULL);
    DeleteUint8Array(&in);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "SendCommand failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }
    if (IsEmptyUint64Array(&enrollResult->templateIdList)) {
        return RESULT_SUCCESS;
    }
    return implData->templateDatabase->deleteTemplateDataByTemplateIds(implData->templateDatabase,
        enrollResult->templateIdList);
}

static ResultCode ValidateEndEnrollState(uint64_t scheduleId)
{
    if (GetScheduleState() != ENROLLING) {
        LOG_ERROR("ScheduleState is not ENROLLING, state = %" LOG_PUBLIC "d", GetScheduleState());
        return RESULT_BUSY;
    }
    SetScheduleState(IDLE);
    if (g_frameworkTaImpl.data == NULL) {
        LOG_ERROR("FrameworkTa is not init");
        return RESULT_NEED_INIT;
    }
    if (scheduleId != GetScheduleId()) {
        LOG_ERROR("ScheduleId is not expected");
        return RESULT_BUSY;
    }
    return RESULT_SUCCESS;
}

static ResultCode CompleteSuccessfulEnroll(const EnrollResult *enrollResult, Uint8Array *out)
{
    if (IfTrueLogError(enrollResult == NULL, "EnrollResult is NULL")) {
        return RESULT_GENERAL_ERROR;
    }
    if (IfTrueLogError(enrollResult->result != RESULT_SUCCESS, "Enroll failed, result = %" LOG_PUBLIC "d",
        enrollResult->result)) {
        return enrollResult->result;
    }
    if (IfTrueLogError(enrollResult->templateIdList.contentSize != 1, "Enroll failed, templateIdList size is not 1")) {
        return RESULT_GENERAL_ERROR;
    }
    ExecutorResult executorResult = {.result = RESULT_SUCCESS, .scheduleId = GetScheduleId(), .acl = enrollResult->acl,
        .templateId = enrollResult->templateIdList.data[0], .remainAttempts = MAX_FAILED_ATTEMPTS,
        .keyPair = g_frameworkTaImpl.data->keyPair};
    ResultCode ret = GenerateExecutorResultTlv(&executorResult, out);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "GenerateExecutorResultTlv failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }
    return ret;
}

static ResultCode EndEnroll(uint64_t scheduleId, ResultCode reason, const Uint8Array in, Uint8Array *out)
{
    MarkParameterUnused(&in);
    LOG_DEBUG("Enter EndEnroll");
    ResultCode ret = ValidateEndEnrollState(scheduleId);
    if (ret != RESULT_SUCCESS) {
        return ret;
    }

    const EnrollResult *enrollResult = g_frameworkTaImpl.data->resultManager->getEnrollResult(
        g_frameworkTaImpl.data->resultManager);
    if (reason != RESULT_SUCCESS) {
        LOG_INFO("End enroll result is %" LOG_PUBLIC "d", reason);
        if (enrollResult != NULL) {
            ret = RollbackEnroll(g_frameworkTaImpl.data, enrollResult);
            if (IfTrueLogError(ret != RESULT_SUCCESS, "RollbackEnroll failed")) {
                return ret;
            }
        }
        return reason;
    }

    ret = CompleteSuccessfulEnroll(enrollResult, out);
    LOG_DEBUG("Exit EndEnroll");
    return ret;
}

static ResultCode BeginAuth(uint64_t scheduleId, const Uint64Array templateIdList,
    const Uint8Array in, Uint8Array *out)
{
    MarkParameterUnused(&in);
    MarkParameterUnused(&out);
    LOG_DEBUG("Enter BeginAuth");
    if (IfTrueLogError(g_frameworkTaImpl.data == NULL, "FrameworkTa is not init")) {
        return RESULT_NEED_INIT;
    }
    if (IfTrueLogError(GetScheduleState() != IDLE, "ScheduleState is not IDLE")) {
        return RESULT_BUSY;
    }

    LockedStatus lockedStatus = UNLOCKED_STATUS;
    ResultCode ret = g_frameworkTaImpl.data->templateDatabase->getLockedStatus(g_frameworkTaImpl.data->templateDatabase,
        &lockedStatus);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "GetLockedStatus failed")) {
        return ret;
    }
    if (IfTrueLogError(lockedStatus != UNLOCKED_STATUS, "Template is locked")) {
        return RESULT_LOCKED;
    }

    AuthParam authParam = {.acl = g_frameworkTaImpl.data->maxTemplateAcl, .templateIdList = templateIdList,
        .extraInfo = EMPTY_ARRAY};
    ret = g_frameworkTaImpl.data->paramManager->setAuthParam(g_frameworkTaImpl.data->paramManager, authParam);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "SetAuthParam failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    SetScheduleId(scheduleId);
    SetScheduleState(AUTHENTICATING);
    LOG_DEBUG("Exit BeginAuth");
    return RESULT_SUCCESS;
}

static ResultCode RollbackAuth(const AuthResult *authResult)
{
    uint32_t scheduleState = (uint32_t)GetScheduleState();
    uint64_t templateId = authResult->templateId;
    uint32_t contentSize = sizeof(scheduleState) + sizeof(templateId);
    Uint8Array *in = NewUint8ArrayBySize(contentSize);
    if (IfTrueLogError(in == NULL, "NewUint8ArrayBySize failed")) {
        return RESULT_BAD_ALLOC;
    }

    *(uint32_t *)(in->data) = scheduleState;
    if (memcpy_s(in->data + sizeof(scheduleState), in->maxSize - sizeof(scheduleState),
        &templateId, sizeof(templateId)) != EOK) {
        LOG_ERROR("memcpy_s failed");
        DeleteUint8Array(&in);
        return RESULT_BAD_COPY;
    }

    ResultCode ret = SendCommandToAlgoTa(ALGO_TA_CMD_ROLLBACK, *in, NULL);
    DeleteUint8Array(&in);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("SendCommand failed, ret = %" LOG_PUBLIC "d", ret);
    }
    return ret;
}

static ResultCode ValidateEndAuthState(uint64_t scheduleId)
{
    if (GetScheduleState() != AUTHENTICATING) {
        LOG_ERROR("ScheduleState is not AUTHENTICATING, state = %" LOG_PUBLIC "d", GetScheduleState());
        return RESULT_BUSY;
    }
    SetScheduleState(IDLE);
    if (g_frameworkTaImpl.data == NULL) {
        LOG_ERROR("FrameworkTa is not init");
        return RESULT_NEED_INIT;
    }
    if (scheduleId != GetScheduleId()) {
        LOG_ERROR("ScheduleId is not expected");
        return RESULT_BUSY;
    }
    return RESULT_SUCCESS;
}

static ResultCode CompleteSuccessfulAuth(const AuthResult *authResult, Uint8Array *out)
{
    if (IfTrueLogError(authResult == NULL, "GetAuthResult failed")) {
        return RESULT_GENERAL_ERROR;
    }
    LOG_INFO("End auth result is %" LOG_PUBLIC "d", authResult->result);
    ResultCode ret = g_frameworkTaImpl.data->templateDatabase->setCompareFailedAttempts(
        g_frameworkTaImpl.data->templateDatabase, authResult->returnedFailedAttempts);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "SetCompareFailedAttempts failed")) {
        return ret;
    }
    ExecutorResult executorResult = {.result = authResult->result, .scheduleId = GetScheduleId(),
        .acl = g_frameworkTaImpl.data->maxTemplateAcl, .templateId = authResult->templateId,
        .remainAttempts = (authResult->returnedFailedAttempts >= MAX_FAILED_ATTEMPTS) ? 0 :
            (MAX_FAILED_ATTEMPTS - authResult->returnedFailedAttempts),
        .keyPair = g_frameworkTaImpl.data->keyPair};
    ret = GenerateExecutorResultTlv(&executorResult, out);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "GenerateExecutorResultTlv failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }
    return authResult->result;
}

static ResultCode EndAuth(uint64_t scheduleId, ResultCode reason, const Uint8Array in, Uint8Array *out)
{
    MarkParameterUnused(&in);
    LOG_DEBUG("Enter EndAuth");
    ResultCode ret = ValidateEndAuthState(scheduleId);
    if (ret != RESULT_SUCCESS) {
        return ret;
    }

    const AuthResult *authResult = g_frameworkTaImpl.data->resultManager->getAuthResult(
        g_frameworkTaImpl.data->resultManager);
    if (reason != RESULT_SUCCESS) {
        LOG_INFO("End auth result is %" LOG_PUBLIC "d", reason);
        if (authResult != NULL) {
            ret = RollbackAuth(authResult);
            if (IfTrueLogError(ret != RESULT_SUCCESS, "RollbackAuth failed")) {
                return ret;
            }
        }
        return reason;
    }

    ret = CompleteSuccessfulAuth(authResult, out);
    LOG_DEBUG("Exit EndAuth");
    return ret;
}

static ResultCode BeginIdentify(uint64_t scheduleId, const Uint8Array in, Uint8Array *out)
{
    MarkParameterUnused(&in);
    MarkParameterUnused(&out);
    LOG_DEBUG("Enter BeginIdentify");
    if (IfTrueLogError(g_frameworkTaImpl.data == NULL, "FrameworkTa is not init")) {
        return RESULT_NEED_INIT;
    }
    if (IfTrueLogError(GetScheduleState() != IDLE, "ScheduleState is not IDLE")) {
        return RESULT_BUSY;
    }

    Uint64Array templateIdList = EMPTY_ARRAY;
    ResultCode ret = g_frameworkTaImpl.data->templateDatabase->getTemplateIds(g_frameworkTaImpl.data->templateDatabase,
        &templateIdList);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "GetTemplateDataIds failed")) {
        return ret;
    }
    IdentifyParam identifyParam = {.templateIdList = templateIdList, .extraInfo = EMPTY_ARRAY};
    ret = g_frameworkTaImpl.data->paramManager->setIdentifyParam(g_frameworkTaImpl.data->paramManager, identifyParam);
    ClearUint64Array(&templateIdList);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "SetIdentifyParam failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    SetScheduleId(scheduleId);
    SetScheduleState(IDENTIFYING);
    LOG_DEBUG("Exit BeginIdentify");
    return RESULT_SUCCESS;
}

static ResultCode RollbackIdentify(const IdentifyResult *identifyResult)
{
    uint32_t scheduleState = (uint32_t)GetScheduleState();
    uint64_t templateId = identifyResult->templateId;
    uint32_t contentSize = sizeof(scheduleState) + sizeof(templateId);
    Uint8Array *in = NewUint8ArrayBySize(contentSize);
    if (IfTrueLogError(in == NULL, "NewUint8ArrayBySize failed")) {
        return RESULT_BAD_ALLOC;
    }

    *(uint32_t *)(in->data) = scheduleState;
    if (memcpy_s(in->data + sizeof(scheduleState), in->maxSize - sizeof(scheduleState),
        &templateId, sizeof(templateId)) != EOK) {
        LOG_ERROR("memcpy_s failed");
        DeleteUint8Array(&in);
        return RESULT_BAD_COPY;
    }

    ResultCode ret = SendCommandToAlgoTa(ALGO_TA_CMD_ROLLBACK, *in, NULL);
    DeleteUint8Array(&in);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("SendCommand failed, ret = %" LOG_PUBLIC "d", ret);
    }
    return ret;
}

static ResultCode EndIdentify(uint64_t scheduleId, ResultCode reason, const Uint8Array in,
    Uint8Array *out)
{
    LOG_DEBUG("Enter EndIdentify");
    MarkParameterUnused(&in);
    if (IfTrueLogError(GetScheduleState() != IDENTIFYING, "ScheduleState is not IDENTIFYING")) {
        return RESULT_BUSY;
    }
    SetScheduleState(IDLE);

    if (IfTrueLogError(g_frameworkTaImpl.data == NULL, "FrameworkTa is not init")) {
        return RESULT_NEED_INIT;
    }
    if (IfTrueLogError(scheduleId != GetScheduleId(), "ScheduleId is not expected")) {
        return RESULT_BUSY;
    }

    const IdentifyResult *identifyResult = g_frameworkTaImpl.data->resultManager->getIdentifyResult(
        g_frameworkTaImpl.data->resultManager);
    if (reason != RESULT_SUCCESS) {
        LOG_INFO("End identify result is %" LOG_PUBLIC "d", reason);
        if (identifyResult != NULL) {
            ResultCode ret = RollbackIdentify(identifyResult);
            if (IfTrueLogError(ret != RESULT_SUCCESS, "RollbackIdentify failed")) {
                return ret;
            }
        }
        return reason;
    }

    if (IfTrueLogError(identifyResult == NULL, "GetIdentifyResult failed")) {
        return RESULT_GENERAL_ERROR;
    }
    if (IfTrueLogError(identifyResult->result != RESULT_SUCCESS, "Identify failed, result = %"
        LOG_PUBLIC "d", identifyResult->result)) {
        return identifyResult->result;
    }

    ExecutorResult executorResult = {.result = identifyResult->result, .scheduleId = GetScheduleId(),
        .acl = g_frameworkTaImpl.data->maxTemplateAcl, .templateId = identifyResult->templateId,
        .remainAttempts = MAX_FAILED_ATTEMPTS, .keyPair = g_frameworkTaImpl.data->keyPair};
    ResultCode ret = GenerateExecutorResultTlv(&executorResult, out);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "GenerateExecutorResultTlv failed, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    LOG_DEBUG("Exit EndIdentify");
    return RESULT_SUCCESS;
}

static ResultCode DeleteTemplates(const Uint64Array templateIdList)
{
    LOG_DEBUG("Enter DeleteTemplateData");
    if (IfTrueLogError(g_frameworkTaImpl.data == NULL, "FrameworkTa is not init")) {
        return RESULT_NEED_INIT;
    }
    if (IsEmptyUint64Array(&templateIdList)) {
        LOG_ERROR("templateIdList is invalid");
        return RESULT_BAD_PARAM;
    }

    uint32_t contentSize = sizeof(uint64_t) * templateIdList.contentSize;
    Uint8Array in = {.data = (uint8_t *)templateIdList.data, .contentSize = contentSize, .maxSize = contentSize};
    ResultCode ret = SendCommandToAlgoTa(ALGO_TA_CMD_DELETE_TEMPLATE_DATA, in, NULL);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("DeleteTemplateData failed, ret = %" LOG_PUBLIC "d", ret);
        return ret;
    }

    ret = g_frameworkTaImpl.data->templateDatabase->deleteTemplateDataByTemplateIds(
        g_frameworkTaImpl.data->templateDatabase, templateIdList);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("DeleteTemplateDataByTemplateIds failed, ret = %" LOG_PUBLIC "d", ret);
    }
    LOG_DEBUG("Exit DeleteTemplateData");
    return ret;
}

static ResultCode SetCachedTemplates(const Uint64Array cachedTemplateIdList)
{
    LOG_DEBUG("Enter SetCachedTemplates");
    if (IfTrueLogError(g_frameworkTaImpl.data == NULL, "FrameworkTa is not init")) {
        return RESULT_NEED_INIT;
    }
    if (cachedTemplateIdList.contentSize == 0) {
        LOG_INFO("cachedTemplateIdList is empty, do nothing");
        return RESULT_SUCCESS;
    }
    if (IsEmptyUint64Array(&cachedTemplateIdList)) {
        LOG_ERROR("cachedTemplateIdList is invalid");
        return RESULT_BAD_PARAM;
    }

    uint32_t contentSize = sizeof(uint64_t) * cachedTemplateIdList.contentSize;
    Uint8Array in = {.data = (uint8_t *)cachedTemplateIdList.data, .contentSize = contentSize, .maxSize = contentSize};
    return SendCommandToAlgoTa(ALGO_TA_CMD_SET_CACHED_TEMPLATES, in, NULL);
}

static ResultCode OnLockCommand(FrameworkTaImplData *implData, const Uint8Array in, Uint8Array *out)
{
    MarkParameterUnused(&in);
    MarkParameterUnused(&out);
    LOG_DEBUG("Enter OnLockCommand");
    return implData->templateDatabase->setLockedStatus(g_frameworkTaImpl.data->templateDatabase, LOCKED_STATUS);
}

static ResultCode OnUnlockCommand(FrameworkTaImplData *implData, const Uint8Array in, Uint8Array *out)
{
    MarkParameterUnused(&in);
    MarkParameterUnused(&out);
    LOG_DEBUG("Enter OnUnlockCommand");
    return implData->templateDatabase->setLockedStatus(g_frameworkTaImpl.data->templateDatabase, UNLOCKED_STATUS);
}

static ResultCode OnGetRemainAttemptsCommand(FrameworkTaImplData *implData, const Uint8Array in,
    Uint8Array *out)
{
    MarkParameterUnused(&in);
    LOG_DEBUG("Enter OnGetRemainAttemptsCommand");
    uint32_t compareFailedAttempts = 0;
    ResultCode ret = implData->templateDatabase->getCompareFailedAttempts(implData->templateDatabase,
        &compareFailedAttempts);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "GetCompareFailedAttempts failed")) {
        return ret;
    }

    uint32_t remainAttempts = (compareFailedAttempts >= MAX_FAILED_ATTEMPTS) ? 0 :
        (MAX_FAILED_ATTEMPTS - compareFailedAttempts);
    uint32_t contentSize = sizeof(uint32_t);
    Uint8Array remainAttemptsArray = {.data = (uint8_t *)&remainAttempts, .contentSize = contentSize,
        .maxSize = contentSize};
    if (IfTrueLogError(!CopyUint8Array(remainAttemptsArray, out), "CopyUint8Array failed")) {
        return RESULT_BAD_COPY;
    }
    return RESULT_SUCCESS;
}

static FrameworkTaCommandHandler g_commandHandlers[] = {
    {FRAMEWORK_TA_CMD_LOCK_TEMPLATE, OnLockCommand},
    {FRAMEWORK_TA_CMD_UNLOCK_TEMPLATE, OnUnlockCommand},
    {FRAMEWORK_TA_CMD_GET_REMAIN_ATTEMPTS, OnGetRemainAttemptsCommand}
};

static ResultCode SendCommand(uint32_t commandId, const Uint8Array in, Uint8Array *out)
{
    LOG_DEBUG("Enter SendCommand, commandId = 0x%" LOG_PUBLIC "x", commandId);
    if (IfTrueLogError(g_frameworkTaImpl.data == NULL, "FrameworkTa is not init")) {
        return RESULT_NEED_INIT;
    }

    if (commandId & ALGO_TA_CMD_MASK) {
        return SendCommandToAlgoTa(commandId, in, out);
    } else if (commandId & FRAMEWORK_TA_CMD_MASK) {
        FrameworkTaCommandFunc func = NULL;
        for (size_t i = 0; i < sizeof(g_commandHandlers) / sizeof(g_commandHandlers[0]); i++) {
            if (g_commandHandlers[i].commandId == commandId) {
                func = g_commandHandlers[i].commandFunc;
                break;
            }
        }
        if (func == NULL) {
            LOG_ERROR("Invalid commandId");
            return RESULT_BAD_PARAM;
        }
        return func(g_frameworkTaImpl.data, in, out);
    }
    LOG_ERROR("Invalid commandId");
    return RESULT_BAD_PARAM;
}

FrameworkTa *GetFrameworkTaInstance(void)
{
    if (!g_frameworkTaImpl.initialized) {
        g_frameworkTaImpl.base.init = Init;
        g_frameworkTaImpl.base.destroy = Destroy;
        g_frameworkTaImpl.base.getFaceExecutorInfo = GetFaceExecutorInfo;
        g_frameworkTaImpl.base.onRegisterFinish = OnRegisterFinish;
        g_frameworkTaImpl.base.beginEnroll = BeginEnroll;
        g_frameworkTaImpl.base.endEnroll = EndEnroll;
        g_frameworkTaImpl.base.beginAuth = BeginAuth;
        g_frameworkTaImpl.base.endAuth = EndAuth;
        g_frameworkTaImpl.base.beginIdentify = BeginIdentify;
        g_frameworkTaImpl.base.endIdentify = EndIdentify;
        g_frameworkTaImpl.base.deleteTemplates = DeleteTemplates;
        g_frameworkTaImpl.base.setCachedTemplates = SetCachedTemplates;
        g_frameworkTaImpl.base.sendCommand = SendCommand;
    }
    return &g_frameworkTaImpl.base;
}
