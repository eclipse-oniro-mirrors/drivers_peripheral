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

#include "file_operator_adapter.h"
#include <stddef.h>
#include "face_log.h"
#include "file_operator.h"
#include "crypto_file_operator.h"

FileOperator *GetFileOperator(const FileOperatorType type)
{
    if (type == DEFAULT_FILE_OPERATOR) {
        LOG_INFO("Get default file operator");
        return GetDefaultFileOperator();
    } else if (type == CRYPTO_FILE_OPERATOR) {
        LOG_INFO("Get crypto file operator");
        return GetCryptoFileOperator();
    }
    return NULL;
}
