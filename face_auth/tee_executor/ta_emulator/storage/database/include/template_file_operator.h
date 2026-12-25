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

#ifndef TEMPLATE_FILE_OPERATOR_H
#define TEMPLATE_FILE_OPERATOR_H

#include "file_operator_adapter.h"
#include "c_array.h"

#ifdef __cplusplus
extern "C" {
#endif

ResultCode ReadTemplateFile(FileOperator *fileOperator, const char *filePath, Uint8Array *readBuf);
ResultCode WriteTemplateFile(FileOperator *fileOperator, uint64_t templateId, const Uint8Array writeBuf);

ResultCode GenerateFilePath(uint64_t templateId, char *filePath, uint32_t filePathLen);

ResultCode WriteTemplateFileByTemplateId(FileOperator *fileOperator, uint64_t templateId, const Uint8Array writeBuf);
ResultCode ReadTemplateFileByTemplateId(FileOperator *fileOperator, uint64_t templateId, Uint8Array *readBuf);

ResultCode GetTemplateFileNum(FileOperator *fileOperator, uint32_t *fileNum);
ResultCode GetTemplateFileNames(FileOperator *fileOperator, char fileNameList[][MAX_FILE_NAME_LEN],
    uint32_t *fileNameListSize);

ResultCode DeleteTemplateFileByTemplateId(FileOperator *fileOperator, uint64_t templateId);

ResultCode ClearAllTemplateDir(FileOperator *fileOperator);

bool IsTemplateFileExist(FileOperator *fileOperator, const char *filePath);

#ifdef __cplusplus
}
#endif
#endif // TEMPLATE_FILE_OPERATOR_H
