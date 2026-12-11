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

#ifndef FILE_OPERATOR_ADAPTER_H
#define FILE_OPERATOR_ADAPTER_H

#include <stdbool.h>
#include <stdint.h>
#include "common_define.h"
#include "c_array.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MAX_FILE_PATH_LEN 512
#define MAX_FILE_NAME_LEN 256

typedef enum {
    DEFAULT_FILE_OPERATOR,
    CRYPTO_FILE_OPERATOR
} FileOperatorType;

typedef struct {
    bool (*isFileExist)(const char *filePath);
    ResultCode (*readFile)(const char *filePath, Uint8Array *buf);
    ResultCode (*writeFile)(const char *filePath, const Uint8Array buf);
    ResultCode (*deleteFile)(const char *filePath);
} FileOperator;

FileOperator *GetFileOperator(const FileOperatorType type);

#ifdef __cplusplus
}
#endif /* __cplusplus */
#endif /* FILE_OPERATOR_ADAPTER_H */
