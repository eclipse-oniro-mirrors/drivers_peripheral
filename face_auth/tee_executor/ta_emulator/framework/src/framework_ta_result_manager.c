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

#include "framework_ta_result_manager.h"
#include <inttypes.h>
#include "securec.h"
#include "face_log.h"
#include "memory_adapter.h"

typedef struct {
    FrameworkTaResultManager base;
    bool isEnrollResultSet;
    bool isAuthResultSet;
    bool isIdentifyResultSet;
    EnrollResult enrollResult;
    AuthResult authResult;
    IdentifyResult identifyResult;
} FrameworkTaResultManagerImpl;

static ResultCode SetEnrollResult(FrameworkTaResultManager *self, const EnrollResult enrollResult)
{
    LOG_DEBUG("set enroll result");
    if (IfTrueLogError(self == NULL, "self is null")) {
        return RESULT_BAD_PARAM;
    }

    FrameworkTaResultManagerImpl *impl = (FrameworkTaResultManagerImpl *)self;
    if (IfTrueLogError(!CopyUint64Array(enrollResult.templateIdList, &impl->enrollResult.
        templateIdList), "CopyUint64Array failed")) {
        return RESULT_BAD_COPY;
    }
    if (IfTrueLogError(!CopyUint8Array(enrollResult.extraInfo, &impl->enrollResult.
        extraInfo), "CopyUint8Array failed")) {
        return RESULT_BAD_COPY;
    }
    impl->enrollResult.result = enrollResult.result;
    impl->enrollResult.acl = enrollResult.acl;
    impl->isEnrollResultSet = true;

    LOG_DEBUG("set enroll result success");
    return RESULT_SUCCESS;
}

static const EnrollResult *GetEnrollResult(FrameworkTaResultManager *self)
{
    LOG_DEBUG("get enroll result");
    if (IfTrueLogError(self == NULL, "self is null")) {
        return NULL;
    }

    FrameworkTaResultManagerImpl *impl = (FrameworkTaResultManagerImpl *)self;
    if (IfTrueLogError(!impl->isEnrollResultSet, "enroll result is not set")) {
        return NULL;
    }
    impl->isEnrollResultSet = false;

    LOG_DEBUG("get enroll result success");
    return &impl->enrollResult;
}

static ResultCode SetAuthResult(FrameworkTaResultManager *self, const AuthResult authResult)
{
    LOG_DEBUG("set auth result");
    if (IfTrueLogError(self == NULL, "self is null")) {
        return RESULT_BAD_PARAM;
    }

    FrameworkTaResultManagerImpl *impl = (FrameworkTaResultManagerImpl *)self;
    if (IfTrueLogError(!CopyUint8Array(authResult.extraInfo, &impl->authResult.extraInfo), "CopyUint8Array failed")) {
        return RESULT_BAD_COPY;
    }
    impl->authResult.result = authResult.result;
    impl->authResult.templateId = authResult.templateId;
    impl->authResult.returnedFailedAttempts = authResult.returnedFailedAttempts;
    impl->isAuthResultSet = true;

    LOG_DEBUG("set auth result success");
    return RESULT_SUCCESS;
}

static const AuthResult *GetAuthResult(FrameworkTaResultManager *self)
{
    LOG_DEBUG("get auth result");
    if (IfTrueLogError(self == NULL, "self is null")) {
        return NULL;
    }

    FrameworkTaResultManagerImpl *impl = (FrameworkTaResultManagerImpl *)self;
    if (IfTrueLogError(!impl->isAuthResultSet, "auth result is not set")) {
        return NULL;
    }
    impl->isAuthResultSet = false;

    LOG_DEBUG("get auth result success");
    return &impl->authResult;
}

static ResultCode SetIdentifyResult(FrameworkTaResultManager *self, const IdentifyResult identifyResult)
{
    LOG_DEBUG("set identify result");
    if (IfTrueLogError(self == NULL, "self is null")) {
        return RESULT_BAD_PARAM;
    }

    FrameworkTaResultManagerImpl *impl = (FrameworkTaResultManagerImpl *)self;
    if (IfTrueLogError(!CopyUint8Array(identifyResult.extraInfo, &impl->identifyResult.
        extraInfo), "CopyUint8Array failed")) {
        return RESULT_BAD_COPY;
    }
    impl->identifyResult.result = identifyResult.result;
    impl->identifyResult.templateId = identifyResult.templateId;
    impl->isIdentifyResultSet = true;

    LOG_DEBUG("set identify result success");
    return RESULT_SUCCESS;
}

static const IdentifyResult *GetIdentifyResult(FrameworkTaResultManager *self)
{
    LOG_DEBUG("get identify result");
    if (IfTrueLogError(self == NULL, "self is null")) {
        return NULL;
    }

    FrameworkTaResultManagerImpl *impl = (FrameworkTaResultManagerImpl *)self;
    if (IfTrueLogError(!impl->isIdentifyResultSet, "identify result is not set")) {
        return NULL;
    }
    impl->isIdentifyResultSet = false;

    LOG_DEBUG("get identify result success");
    return &impl->identifyResult;
}

FrameworkTaResultManager *NewFrameworkTaResultManager(void)
{
    FrameworkTaResultManagerImpl *resultManager = (FrameworkTaResultManagerImpl *)Malloc(sizeof(
        FrameworkTaResultManagerImpl));
    if (IfTrueLogError(resultManager == NULL, "malloc failed")) {
        return NULL;
    }

    if (memset_s(resultManager, sizeof(FrameworkTaResultManagerImpl), 0, sizeof(FrameworkTaResultManagerImpl))
            != EOK) {
        LOG_ERROR("memset_s failed");
        FreeAndSetNull((void **)&(resultManager));
        return NULL;
    }
    resultManager->isEnrollResultSet = false;
    resultManager->isAuthResultSet = false;
    resultManager->isIdentifyResultSet = false;

    resultManager->base.setEnrollResult = SetEnrollResult;
    resultManager->base.getEnrollResult = GetEnrollResult;
    resultManager->base.setAuthResult = SetAuthResult;
    resultManager->base.getAuthResult = GetAuthResult;
    resultManager->base.setIdentifyResult = SetIdentifyResult;
    resultManager->base.getIdentifyResult = GetIdentifyResult;
    return &resultManager->base;
}

void DeleteFrameworkTaResultManager(FrameworkTaResultManager **resultManager)
{
    if (resultManager == NULL || *resultManager == NULL) {
        return;
    }
    FrameworkTaResultManagerImpl *impl = (FrameworkTaResultManagerImpl *)(*resultManager);
    ClearUint8Array(&impl->enrollResult.extraInfo);
    ClearUint64Array(&impl->enrollResult.templateIdList);
    ClearUint8Array(&impl->authResult.extraInfo);
    ClearUint8Array(&impl->identifyResult.extraInfo);
    FreeAndSetNull((void **)&(impl));
    *resultManager = NULL;
}
