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

#include "auth_status_file_operator.h"

#include "face_log.h"

#ifdef TA_ENV_IN_REE
#define AUTH_STATUS_FILE FACE_AUTH_HOST_DATA_DIR "/auth_status_info"
#else
#define AUTH_STATUS_FILE "auth_status_info"
#endif

ResultCode WriteAuthStatusFile(FileOperator *fileOperator, const AuthStatus authStatus)
{
    if (fileOperator == NULL) {
        LOG_ERROR("fileOperator is NULL");
        return RESULT_BAD_PARAM;
    }
    Uint8Array buf = {
        .data = (uint8_t *)&authStatus,
        .contentSize = sizeof(authStatus),
        .maxSize = sizeof(authStatus)
    };
    ResultCode ret = fileOperator->writeFile(AUTH_STATUS_FILE, buf);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to write auth status info file");
    }
    return ret;
}

ResultCode ReadAuthStatusFile(FileOperator *fileOperator, AuthStatus *authStatus)
{
    if (fileOperator == NULL || authStatus == NULL) {
        LOG_ERROR("fileOperator or authStatus is NULL");
        return RESULT_BAD_PARAM;
    }
    ResultCode ret = RESULT_SUCCESS;
    if (!fileOperator->isFileExist(AUTH_STATUS_FILE)) {
        LOG_ERROR("Auth status file not exist");
        AuthStatus tmpAuthStatus = {0, UNLOCKED_STATUS};
        ret = WriteAuthStatusFile(fileOperator, tmpAuthStatus);
        if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to write auth status info file")) {
            return ret;
        }
        *authStatus = tmpAuthStatus;
        return RESULT_SUCCESS;
    }

    Uint8Array readBuf = EMPTY_ARRAY;
    ret = fileOperator->readFile(AUTH_STATUS_FILE, &readBuf);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to read auth status file")) {
        return ret;
    }
    if (IfTrueLogError(readBuf.contentSize != sizeof(AuthStatus), "Auth status file size is not correct")) {
        ClearUint8Array(&readBuf);
        return RESULT_GENERAL_ERROR;
    }

    *authStatus = *(AuthStatus *)readBuf.data;
    ClearUint8Array(&readBuf);
    return ret;
}
