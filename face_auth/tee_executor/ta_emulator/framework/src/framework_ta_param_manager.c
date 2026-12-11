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

#include "framework_ta_param_manager.h"

#include <inttypes.h>

#include "face_log.h"
#include "memory_adapter.h"
#include "securec.h"

typedef struct {
    FrameworkTaParamManager base;
    bool isAlgoParamSet;
    bool isEnrollParamSet;
    bool isAuthParamSet;
    bool isIdentifyParamSet;
    AlgoParam algoParam;
    EnrollParam enrollParam;
    AuthParam authParam;
    IdentifyParam identifyParam;
} FrameworkTaParamManagerImpl;

static ResultCode SetAlgoParam(FrameworkTaParamManager *self, const AlgoParam algoParam)
{
    if (IfTrueLogError(self == NULL, "self is NULL")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(algoParam.esl < ESL0 || algoParam.esl > ESL3, "Invalid esl %" LOG_PUBLIC "d", algoParam.esl)) {
        return RESULT_BAD_PARAM;
    }

    FrameworkTaParamManagerImpl *impl = (FrameworkTaParamManagerImpl *)self;
    if (IfTrueLogError(!CopyUint8Array(algoParam.extraInfo, &impl->algoParam.extraInfo), "Copy extraInfo failed")) {
        return RESULT_BAD_COPY;
    }
    impl->algoParam.esl = algoParam.esl;
    impl->algoParam.maxTemplateAcl = algoParam.maxTemplateAcl;
    impl->isAlgoParamSet = true;

    return RESULT_SUCCESS;
}

static const AlgoParam *GetAlgoParam(FrameworkTaParamManager *self)
{
    if (IfTrueLogError(self == NULL, "self is NULL")) {
        return NULL;
    }

    FrameworkTaParamManagerImpl *impl = (FrameworkTaParamManagerImpl *)self;
    if (IfTrueLogError(!impl->isAlgoParamSet, "AlgoParam is not set")) {
        return NULL;
    }
    impl->isAlgoParamSet = false;

    return &impl->algoParam;
}

static ResultCode SetEnrollParam(FrameworkTaParamManager *self, const EnrollParam enrollParam)
{
    if (IfTrueLogError(self == NULL, "self is NULL")) {
        return RESULT_BAD_PARAM;
    }

    FrameworkTaParamManagerImpl *impl = (FrameworkTaParamManagerImpl *)self;
    if (IfTrueLogError(!CopyUint64Array(enrollParam.excludeTemplateIdList, &impl->enrollParam.
        excludeTemplateIdList), "Copy excludeTemplateIdList failed")) {
        return RESULT_BAD_COPY;
    }
    if (IfTrueLogError(!CopyUint8Array(enrollParam.extraInfo, &impl->enrollParam.extraInfo), "Copy extraInfo failed")) {
        return RESULT_BAD_COPY;
    }
    impl->isEnrollParamSet = true;

    return RESULT_SUCCESS;
}

static const EnrollParam *GetEnrollParam(FrameworkTaParamManager *self)
{
    if (IfTrueLogError(self == NULL, "self is NULL")) {
        return NULL;
    }

    FrameworkTaParamManagerImpl *impl = (FrameworkTaParamManagerImpl *)self;
    if (IfTrueLogError(!impl->isEnrollParamSet, "EnrollParam is not set")) {
        return NULL;
    }
    impl->isEnrollParamSet = false;

    return &impl->enrollParam;
}

static ResultCode SetAuthParam(FrameworkTaParamManager *self, const AuthParam authParam)
{
    if (IfTrueLogError(self == NULL, "self is NULL")) {
        return RESULT_BAD_PARAM;
    }

    FrameworkTaParamManagerImpl *impl = (FrameworkTaParamManagerImpl *)self;
    if (IfTrueLogError(!CopyUint64Array(authParam.templateIdList, &impl->authParam.
        templateIdList), "Copy templateIdList failed")) {
        return RESULT_BAD_COPY;
    }
    if (IfTrueLogError(!CopyUint8Array(authParam.extraInfo, &impl->authParam.extraInfo), "Copy extraInfo failed")) {
        return RESULT_BAD_COPY;
    }
    impl->authParam.acl = authParam.acl;
    impl->isAuthParamSet = true;

    return RESULT_SUCCESS;
}

static const AuthParam *GetAuthParam(FrameworkTaParamManager *self)
{
    if (IfTrueLogError(self == NULL, "self is NULL")) {
        return NULL;
    }

    FrameworkTaParamManagerImpl *impl = (FrameworkTaParamManagerImpl *)self;
    if (IfTrueLogError(!impl->isAuthParamSet, "AuthParam is not set")) {
        return NULL;
    }
    impl->isAuthParamSet = false;

    return &impl->authParam;
}

static ResultCode SetIdentifyParam(FrameworkTaParamManager *self, const IdentifyParam identifyParam)
{
    if (IfTrueLogError(self == NULL, "self is NULL")) {
        return RESULT_BAD_PARAM;
    }

    FrameworkTaParamManagerImpl *impl = (FrameworkTaParamManagerImpl *)self;
    if (IfTrueLogError(!CopyUint64Array(identifyParam.templateIdList, &impl->identifyParam.
        templateIdList), "Copy templateIdList failed")) {
        return RESULT_BAD_COPY;
    }
    if (IfTrueLogError(!CopyUint8Array(identifyParam.extraInfo, &impl->identifyParam.
        extraInfo), "Copy extraInfo failed")) {
        return RESULT_BAD_COPY;
    }
    impl->isIdentifyParamSet = true;

    return RESULT_SUCCESS;
}

static const IdentifyParam *GetIdentifyParam(FrameworkTaParamManager *self)
{
    if (IfTrueLogError(self == NULL, "self is NULL")) {
        return NULL;
    }

    FrameworkTaParamManagerImpl *impl = (FrameworkTaParamManagerImpl *)self;
    if (IfTrueLogError(!impl->isIdentifyParamSet, "IdentifyParam is not set")) {
        return NULL;
    }
    impl->isIdentifyParamSet = false;

    return &impl->identifyParam;
}

FrameworkTaParamManager *NewFrameworkTaParamManager(void)
{
    FrameworkTaParamManagerImpl *impl = (FrameworkTaParamManagerImpl *)Malloc(sizeof(FrameworkTaParamManagerImpl));
    if (impl == NULL) {
        LOG_ERROR("Malloc failed");
        return NULL;
    }
    if (memset_s(impl, sizeof(FrameworkTaParamManagerImpl), 0, sizeof(FrameworkTaParamManagerImpl)) != EOK) {
        LOG_ERROR("Memset failed");
        FreeAndSetNull((void **)&(impl));
        return NULL;
    }
    impl->isAlgoParamSet = false;
    impl->isEnrollParamSet = false;
    impl->isAuthParamSet = false;
    impl->isIdentifyParamSet = false;

    impl->base.setAlgoParam = SetAlgoParam;
    impl->base.getAlgoParam = GetAlgoParam;
    impl->base.setEnrollParam = SetEnrollParam;
    impl->base.getEnrollParam = GetEnrollParam;
    impl->base.setAuthParam = SetAuthParam;
    impl->base.getAuthParam = GetAuthParam;
    impl->base.setIdentifyParam = SetIdentifyParam;
    impl->base.getIdentifyParam = GetIdentifyParam;

    return &impl->base;
}

void DeleteFrameworkTaParamManager(FrameworkTaParamManager **paramManager)
{
    if (paramManager == NULL || *paramManager == NULL) {
        return;
    }

    FrameworkTaParamManagerImpl *impl = (FrameworkTaParamManagerImpl *)(*paramManager);
    ClearUint64Array(&impl->enrollParam.excludeTemplateIdList);
    ClearUint8Array(&impl->enrollParam.extraInfo);
    ClearUint64Array(&impl->authParam.templateIdList);
    ClearUint8Array(&impl->authParam.extraInfo);
    ClearUint64Array(&impl->identifyParam.templateIdList);
    ClearUint8Array(&impl->identifyParam.extraInfo);
    ClearUint8Array(&impl->algoParam.extraInfo);
    FreeAndSetNull((void **)&(impl));
    *paramManager = NULL;
}
