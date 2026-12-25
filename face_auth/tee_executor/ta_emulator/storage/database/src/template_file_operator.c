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

#include "template_file_operator.h"
#include <inttypes.h>
#include "securec.h"
#include "face_log.h"
#include "memory_adapter.h"

#define MAX_UINT64_LEN 20
#ifdef TA_ENV_IN_REE
#define TEMPLATE_DATA_DIR FACE_AUTH_HOST_DATA_DIR "/template_data"
#define TEMPLATE_ID_INDEX_FILE_NAME FACE_AUTH_HOST_DATA_DIR "/template_id_index"
#else
#define TEMPLATE_ID_INDEX_FILE_NAME "face_auth_template_id_index"
#endif

ResultCode ReadTemplateFile(FileOperator *fileOperator, const char *filePath, Uint8Array *readBuf)
{
    return fileOperator->readFile(filePath, readBuf);
}

ResultCode GenerateFilePath(uint64_t templateId, char *filePath, uint32_t filePathLen)
{
    if (filePath == NULL || filePathLen == 0) {
        LOG_ERROR("invalid filePath or filePathLen");
        return RESULT_BAD_PARAM;
    }
#ifdef TA_ENV_IN_REE
    char templateIdStr[MAX_UINT64_LEN + 2] = {'\0'}; // 2 for '/' and '\0'
    int templateIdStrLen = snprintf_s(templateIdStr, MAX_UINT64_LEN + 2, MAX_UINT64_LEN + 1, "/%" PRIu64, templateId);
    if (IfTrueLogError(templateIdStrLen < 0, "Failed to convert template id to string")) {
        return RESULT_GENERAL_ERROR;
    }
    if (IfTrueLogError((uint32_t)templateIdStrLen >= filePathLen - 1, "File path length is too short")) {
        return RESULT_BAD_PARAM;
    }

    uint32_t prefixLen = strnlen(TEMPLATE_DATA_DIR, filePathLen - templateIdStrLen);
    if (IfTrueLogError(prefixLen >= filePathLen - templateIdStrLen, "File path length is too short")) {
        return RESULT_BAD_PARAM;
    }

    if (strncpy_s(filePath, filePathLen, TEMPLATE_DATA_DIR, prefixLen) != EOK) {
        LOG_ERROR("Failed to copy prefix to file path");
        return RESULT_GENERAL_ERROR;
    }
    if (strncat_s(filePath, filePathLen, templateIdStr, templateIdStrLen) != EOK) {
        LOG_ERROR("Failed to copy template id to file name");
        return RESULT_GENERAL_ERROR;
    }
#else
    int templateIdStrLen = snprintf_s(filePath, filePathLen, filePathLen - 1, "face_template_%" PRIu64, templateId);
    if (IfTrueLogError(templateIdStrLen < 0, "Failed to convert template id to string")) {
        return RESULT_GENERAL_ERROR;
    }
    if (IfTrueLogError((uint32_t)templateIdStrLen >= filePathLen - 1, "File path length is too short")) {
        return RESULT_BAD_PARAM;
    }
#endif

    return RESULT_SUCCESS;
}


static ResultCode ReadTemplateIndex(FileOperator *fileOperator, Uint64Array *templateIdArray)
{
    if (!fileOperator->isFileExist(TEMPLATE_ID_INDEX_FILE_NAME)) {
        LOG_INFO("Template id index file not exist");
        templateIdArray->contentSize = 0;
        return RESULT_SUCCESS;
    }

    Uint8Array templateIdIndex = EMPTY_ARRAY;
    ResultCode ret = fileOperator->readFile(TEMPLATE_ID_INDEX_FILE_NAME, &templateIdIndex);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to read template id index file");
        return ret;
    }
    LOG_INFO("Read template id index file, size: %" LOG_PUBLIC "u", templateIdIndex.contentSize);

    if (templateIdIndex.contentSize % sizeof(uint64_t) != 0) {
        LOG_ERROR("Invalid template id index file content size");
        ClearUint8Array(&templateIdIndex);
        return RESULT_BAD_PARAM;
    }
    Uint64Array *tmpTemplateIdArray = NewUint64ArrayBySize(templateIdIndex.contentSize / sizeof(uint64_t));
    if (tmpTemplateIdArray == NULL) {
        LOG_ERROR("Failed to create template id array");
        ClearUint8Array(&templateIdIndex);
        return RESULT_BAD_ALLOC;
    }
    if (memcpy_s(tmpTemplateIdArray->data, tmpTemplateIdArray->maxSize * sizeof(uint64_t), templateIdIndex.data,
        templateIdIndex.contentSize) != EOK) {
        LOG_ERROR("Failed to copy template id array");
        ClearUint8Array(&templateIdIndex);
        DeleteUint64Array(&tmpTemplateIdArray);
        return RESULT_BAD_COPY;
    }
    tmpTemplateIdArray->contentSize = templateIdIndex.contentSize / sizeof(uint64_t);
    bool ok = MoveUint64Array(tmpTemplateIdArray, templateIdArray);
    DeleteUint64Array(&tmpTemplateIdArray);
    ClearUint8Array(&templateIdIndex);
    if (IfTrueLogError(!ok, "Failed to move template id array")) {
        return RESULT_GENERAL_ERROR;
    }

    return RESULT_SUCCESS;
}

static ResultCode WriteTemplateIdIndex(FileOperator *fileOperator, const Uint64Array templateIdArray)
{
    Uint8Array templateIdIndex = {
        .data = (uint8_t *)templateIdArray.data,
        .contentSize = templateIdArray.contentSize * sizeof(uint64_t),
        .maxSize = templateIdArray.maxSize * sizeof(uint64_t)
    };
    return fileOperator->writeFile(TEMPLATE_ID_INDEX_FILE_NAME, templateIdIndex);
}

static bool IsTemplateIdInIndex(const Uint64Array *templateIdArray, uint64_t templateId)
{
    for (uint32_t i = 0; i < templateIdArray->contentSize; ++i) {
        if (templateIdArray->data[i] == templateId) {
            return true;
        }
    }
    return false;
}

static ResultCode AppendTemplateIdToIndex(FileOperator *fileOperator, const Uint64Array *templateIdArray,
    uint64_t templateId)
{
    Uint64Array *extended = NewUint64ArrayBySize(templateIdArray->contentSize + 1);
    if (extended == NULL) {
        LOG_ERROR("Failed to create template id array");
        return RESULT_BAD_ALLOC;
    }
    if (templateIdArray->contentSize > 0 &&
        memcpy_s(extended->data, extended->maxSize * sizeof(uint64_t), templateIdArray->data,
            templateIdArray->contentSize * sizeof(uint64_t)) != EOK) {
        LOG_ERROR("Failed to copy template id array");
        DeleteUint64Array(&extended);
        return RESULT_BAD_COPY;
    }
    extended->data[templateIdArray->contentSize] = templateId;
    extended->contentSize = templateIdArray->contentSize + 1;
    ResultCode ret = WriteTemplateIdIndex(fileOperator, *extended);
    DeleteUint64Array(&extended);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to write template id index file")) {
        return ret;
    }
    return RESULT_SUCCESS;
}

ResultCode WriteTemplateFile(FileOperator *fileOperator, uint64_t templateId, const Uint8Array writeBuf)
{
    char filePath[MAX_FILE_PATH_LEN] = {'\0'};
    ResultCode ret = GenerateFilePath(templateId, filePath, MAX_FILE_PATH_LEN);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to generate file name");
        return ret;
    }
    ret = fileOperator->writeFile(filePath, writeBuf);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to write template file");
    }
    return ret;
}

ResultCode WriteTemplateFileByTemplateId(FileOperator *fileOperator, uint64_t templateId, const Uint8Array writeBuf)
{
    Uint64Array templateIdArray = EMPTY_ARRAY;
    ResultCode ret = ReadTemplateIndex(fileOperator, &templateIdArray);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to read template id index file")) {
        return ret;
    }
    ret = WriteTemplateFile(fileOperator, templateId, writeBuf);
    if (ret != RESULT_SUCCESS) {
        ClearUint64Array(&templateIdArray);
        return ret;
    }
    if (IsTemplateIdInIndex(&templateIdArray, templateId)) {
        ClearUint64Array(&templateIdArray);
        return RESULT_SUCCESS;
    }
    ret = AppendTemplateIdToIndex(fileOperator, &templateIdArray, templateId);
    ClearUint64Array(&templateIdArray);
    return ret;
}

ResultCode ReadTemplateFileByTemplateId(FileOperator *fileOperator, uint64_t templateId,
    Uint8Array *readBuf)
{
    char filePath[MAX_FILE_PATH_LEN] = {'\0'};
    ResultCode ret = GenerateFilePath(templateId, filePath, MAX_FILE_PATH_LEN);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to generate file name")) {
        return ret;
    }

    return ReadTemplateFile(fileOperator, filePath, readBuf);
}

ResultCode GetTemplateFileNum(FileOperator *fileOperator, uint32_t *fileNum)
{
    if (!IsTemplateFileExist(fileOperator, TEMPLATE_ID_INDEX_FILE_NAME)) {
        *fileNum = 0;
        return RESULT_SUCCESS;
    }

    Uint64Array templateIdArray = EMPTY_ARRAY;
    ResultCode ret = ReadTemplateIndex(fileOperator, &templateIdArray);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to read template id index file");
        return ret;
    }
    *fileNum = templateIdArray.contentSize;
    ClearUint64Array(&templateIdArray);
    return RESULT_SUCCESS;
}

ResultCode GetTemplateFileNames(FileOperator *fileOperator, char fileNameList[][MAX_FILE_NAME_LEN],
    uint32_t *fileNameListSize)
{
    Uint64Array templateIdArray = EMPTY_ARRAY;
    ResultCode ret = ReadTemplateIndex(fileOperator, &templateIdArray);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to read template id index file");
        return ret;
    }
    if (templateIdArray.contentSize == 0) {
        *fileNameListSize = 0;
        return RESULT_SUCCESS;
    }
    if (*fileNameListSize < templateIdArray.contentSize) {
        LOG_ERROR("File name list size is too small");
        ClearUint64Array(&templateIdArray);
        return RESULT_BAD_PARAM;
    }
    for (uint32_t i = 0; i < templateIdArray.contentSize; ++i) {
        LOG_DEBUG("template id: %" LOG_PUBLIC PRIu64, templateIdArray.data[i]);
        if (memset_s(fileNameList[i], MAX_FILE_NAME_LEN, '\0', MAX_FILE_NAME_LEN) != EOK) {
            LOG_ERROR("Failed to clear file name");
            ClearUint64Array(&templateIdArray);
            return RESULT_GENERAL_ERROR;
        }
        if (snprintf_s(fileNameList[i], MAX_FILE_NAME_LEN, MAX_FILE_NAME_LEN - 1, "%" PRIu64,
            templateIdArray.data[i]) < 0) {
            LOG_ERROR("Failed to copy file name to file name list");
            ClearUint64Array(&templateIdArray);
            return RESULT_GENERAL_ERROR;
        }
        LOG_DEBUG("File name: %" LOG_PUBLIC "s", fileNameList[i]);
    }
    *fileNameListSize = templateIdArray.contentSize;
    ClearUint64Array(&templateIdArray);
    return RESULT_SUCCESS;
}

static ResultCode DeleteTemplateFile(FileOperator *fileOperator, uint64_t templateId)
{
    char filePath[MAX_FILE_PATH_LEN] = {'\0'};
    ResultCode ret = GenerateFilePath(templateId, filePath, MAX_FILE_PATH_LEN);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to generate file name");
        return ret;
    }
    ret = fileOperator->deleteFile(filePath);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to delete template file");
    }
    return ret;
}

static ResultCode SyncTemplateIdIndex(FileOperator *fileOperator, const Uint64Array *templateIdArray,
    uint32_t originalSize)
{
    if (templateIdArray->contentSize == 0) {
        ResultCode ret = fileOperator->deleteFile(TEMPLATE_ID_INDEX_FILE_NAME);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to delete template id index file");
        }
        return ret;
    }
    if (templateIdArray->contentSize == originalSize) {
        return RESULT_SUCCESS;
    }
    ResultCode ret = WriteTemplateIdIndex(fileOperator, *templateIdArray);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to write template id index file");
    }
    return ret;
}

ResultCode DeleteTemplateFileByTemplateId(FileOperator *fileOperator, uint64_t templateId)
{
    LOG_INFO("Delete template file by template id: %" LOG_PUBLIC PRIu64, templateId);
    Uint64Array templateIdArray = EMPTY_ARRAY;
    ResultCode ret = ReadTemplateIndex(fileOperator, &templateIdArray);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to read template id index file");
        return ret;
    }
    LOG_INFO("template id array, size: %" LOG_PUBLIC "u", templateIdArray.contentSize);

    uint32_t originalSize = templateIdArray.contentSize;
    uint32_t writeIndex = 0;
    for (uint32_t i = 0; i < originalSize; ++i) {
        if (templateIdArray.data[i] == templateId) {
            LOG_INFO("Delete template file, %" LOG_PUBLIC "u: %" LOG_PUBLIC PRIu64, i, templateId);
            ret = DeleteTemplateFile(fileOperator, templateId);
            if (ret != RESULT_SUCCESS) {
                ClearUint64Array(&templateIdArray);
                return ret;
            }
            continue;
        }
        templateIdArray.data[writeIndex++] = templateIdArray.data[i];
    }
    templateIdArray.contentSize = writeIndex;

    ret = SyncTemplateIdIndex(fileOperator, &templateIdArray, originalSize);
    ClearUint64Array(&templateIdArray);
    return ret;
}

ResultCode ClearAllTemplateDir(FileOperator *fileOperator)
{
    Uint64Array templateIdArray = EMPTY_ARRAY;
    ResultCode ret = ReadTemplateIndex(fileOperator, &templateIdArray);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to read template id index file");
        return ret;
    }
    for (uint32_t i = 0; i < templateIdArray.contentSize; ++i) {
        char filePath[MAX_FILE_PATH_LEN] = {'\0'};
        ret = GenerateFilePath(templateIdArray.data[i], filePath, MAX_FILE_PATH_LEN);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to generate file name");
            ClearUint64Array(&templateIdArray);
            return ret;
        }
        ret = fileOperator->deleteFile(filePath);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to delete template file");
            ClearUint64Array(&templateIdArray);
            return ret;
        }
    }
    ClearUint64Array(&templateIdArray);
    ret = fileOperator->deleteFile(TEMPLATE_ID_INDEX_FILE_NAME);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to delete template id index file")) {
        return ret;
    }
    return RESULT_SUCCESS;
}

bool IsTemplateFileExist(FileOperator *fileOperator, const char *filePath)
{
    return fileOperator->isFileExist(filePath);
}
