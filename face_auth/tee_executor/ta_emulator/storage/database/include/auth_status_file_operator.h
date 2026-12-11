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

#ifndef AUTH_STATUS_FILE_OPERATOR_H
#define AUTH_STATUS_FILE_OPERATOR_H

#include "file_operator_adapter.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t compareFailedAttempts;
    uint32_t lockedStatus;
} __attribute__((__packed__)) AuthStatus;

ResultCode WriteAuthStatusFile(FileOperator *fileOperator, const AuthStatus authStatus);
ResultCode ReadAuthStatusFile(FileOperator *fileOperator, AuthStatus *authStatus);

#ifdef __cplusplus
}
#endif
#endif /* AUTH_STATUS_FILE_OPERATOR_H */
