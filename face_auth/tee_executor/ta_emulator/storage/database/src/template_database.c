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

#include "template_database.h"

#include <inttypes.h>
#include <stdlib.h>
#include "securec.h"
#include "memory_adapter.h"
#include "face_log.h"
#include "file_operator_adapter.h"
#include "template_file_operator.h"
#include "auth_status_file_operator.h"
#include "crypto_adapter.h"

#define MAX_TEMPLATE_ID_NUM_IN_DATABASE 10
#define MAX_DATA_ID_NUM_IN_TEMPLATE 10
#define TEMPLATE_ID_LEN sizeof(uint64_t)
#define DATA_SIZE_LEN sizeof(uint32_t)

typedef struct {
    TemplateDatabase base;
    FileOperator *fileOperator;
    uint32_t maxFailedAttempts;
} TemplateDatabaseImpl;

static ResultCode SetLockedStatus(TemplateDatabase *self, LockedStatus lockStatus)
{
    if (IfTrueLogError(self == NULL, "Invalid input parameter")) {
        return RESULT_BAD_PARAM;
    }
    TemplateDatabaseImpl *impl = (TemplateDatabaseImpl *)self;
    AuthStatus authStatus;
    ResultCode ret = ReadAuthStatusFile(impl->fileOperator, &authStatus);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to read auth status info, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    authStatus.lockedStatus = lockStatus;
    authStatus.compareFailedAttempts = lockStatus == UNLOCKED_STATUS ? 0 : impl->maxFailedAttempts;
    ret = WriteAuthStatusFile(impl->fileOperator, authStatus);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to write auth status info, ret = %" LOG_PUBLIC "d", ret)) {
        return ret;
    }

    return RESULT_SUCCESS;
}

static ResultCode GetLockedStatus(TemplateDatabase *self, LockedStatus *lockStatus)
{
    if (self == NULL || lockStatus == NULL) {
        LOG_ERROR("Invalid input parameter");
        return RESULT_BAD_PARAM;
    }
    TemplateDatabaseImpl *impl = (TemplateDatabaseImpl *)self;
    AuthStatus authStatus;
    ResultCode ret = ReadAuthStatusFile(impl->fileOperator, &authStatus);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to get auth status info");
        return ret;
    }

    *lockStatus = authStatus.lockedStatus;
    return RESULT_SUCCESS;
}

static ResultCode SetCompareFailedAttempts(TemplateDatabase *self, uint32_t failedAttempts)
{
    if (self == NULL) {
        LOG_ERROR("Invalid input parameter");
        return RESULT_BAD_PARAM;
    }

    TemplateDatabaseImpl *impl = (TemplateDatabaseImpl *)self;
    if (failedAttempts > impl->maxFailedAttempts) {
        LOG_ERROR("Too many failed attempts");
        return RESULT_BAD_PARAM;
    }
    AuthStatus authStatus;
    authStatus.compareFailedAttempts = failedAttempts;
    authStatus.lockedStatus = failedAttempts >= impl->maxFailedAttempts ? LOCKED_STATUS : UNLOCKED_STATUS;
    ResultCode ret = WriteAuthStatusFile(impl->fileOperator, authStatus);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to set auth status info");
        return ret;
    }
    return RESULT_SUCCESS;
}

static ResultCode GetCompareFailedAttempts(TemplateDatabase *self, uint32_t *failedAttempts)
{
    if (self == NULL || failedAttempts == NULL) {
        LOG_ERROR("Invalid input parameter");
        return RESULT_BAD_PARAM;
    }
    TemplateDatabaseImpl *impl = (TemplateDatabaseImpl *)self;
    AuthStatus authStatus;
    ResultCode ret = ReadAuthStatusFile(impl->fileOperator, &authStatus);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to get auth status info");
        return ret;
    }

    *failedAttempts = authStatus.compareFailedAttempts;
    return RESULT_SUCCESS;
}

static ResultCode GenerateWriteDataIdBuf(uint64_t dataId, const Uint8Array data, Uint8Array *writeBuf)
{
    uint32_t writeBufSize = sizeof(dataId) + sizeof(data.contentSize) + data.contentSize;
    uint8_t *writeBufPtr = (uint8_t *)Malloc(writeBufSize);
    if (writeBufPtr == NULL) {
        LOG_ERROR("Failed to allocate memory for write buffer");
        return RESULT_BAD_ALLOC;
    }
    ResultCode ret = RESULT_BAD_COPY;
    do {
        if (memcpy_s(writeBufPtr, writeBufSize, &dataId, sizeof(dataId)) != EOK) {
            LOG_ERROR("Failed to copy data id to write buffer");
            break;
        }
        if (memcpy_s(writeBufPtr + sizeof(dataId), writeBufSize - sizeof(dataId), &data.contentSize,
            sizeof(data.contentSize)) != EOK) {
            LOG_ERROR("Failed to copy data size to write buffer");
            break;
        }
        if (memcpy_s(writeBufPtr + sizeof(dataId) + sizeof(data.contentSize),
            writeBufSize - sizeof(dataId) - sizeof(data.contentSize),
            data.data, data.contentSize) != EOK) {
            LOG_ERROR("Failed to copy data content to write buffer");
            break;
        }
        writeBuf->data = writeBufPtr;
        writeBuf->maxSize = writeBufSize;
        writeBuf->contentSize = writeBufSize;
        ret = RESULT_SUCCESS;
    } while (false);
    if (ret != RESULT_SUCCESS) {
        FreeAndSetNull((void **)&(writeBufPtr));
    }
    return ret;
}

static ResultCode WriteTemplateData(FileOperator *fileOperator, uint64_t templateId, uint64_t dataId,
    const Uint8Array data)
{
    Uint8Array dataIdBuf = EMPTY_ARRAY;
    ResultCode ret = GenerateWriteDataIdBuf(dataId, data, &dataIdBuf);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to generate data id buffer")) {
        return ret;
    }

    ret = WriteTemplateFileByTemplateId(fileOperator, templateId, dataIdBuf);
    ClearUint8Array(&dataIdBuf);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to write template data file");
    }
    return ret;
}

static ResultCode CheckTemplateIdReachLimit(FileOperator *fileOperator)
{
    uint32_t templateFileNum = 0;
    ResultCode ret = GetTemplateFileNum(fileOperator, &templateFileNum);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to get template file number")) {
        return ret;
    }

    if (IfTrueLogError(templateFileNum >= MAX_TEMPLATE_ID_NUM_IN_DATABASE, "Too many template data files")) {
        return RESULT_REACH_LIMIT;
    }
    return RESULT_SUCCESS;
}

static ResultCode GetTemplateIds(TemplateDatabase *self, Uint64Array *templateIdList)
{
    if (IfTrueLogError(self == NULL || templateIdList == NULL, "Invalid input parameter")) {
        return RESULT_BAD_PARAM;
    }

    char (*fileNameList)[MAX_FILE_NAME_LEN] = (char (*)[MAX_FILE_NAME_LEN])Malloc(
        MAX_TEMPLATE_ID_NUM_IN_DATABASE * MAX_FILE_NAME_LEN);
    if (IfTrueLogError(fileNameList == NULL, "Failed to allocate memory for file name list")) {
        return RESULT_BAD_ALLOC;
    }
    uint32_t fileNameListSize = MAX_TEMPLATE_ID_NUM_IN_DATABASE;
    TemplateDatabaseImpl *impl = (TemplateDatabaseImpl *)self;
    ResultCode ret = GetTemplateFileNames(impl->fileOperator, fileNameList, &fileNameListSize);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to get template file names");
        FreeAndSetNull((void **)&(fileNameList));
        return ret;
    }

    Uint64Array *tmpTemplateIdList = NewUint64ArrayBySize(fileNameListSize);
    if (tmpTemplateIdList == NULL) {
        LOG_ERROR("Failed to allocate memory for template id list");
        FreeAndSetNull((void **)&(fileNameList));
        return RESULT_BAD_ALLOC;
    }
    for (uint32_t i = 0; i < fileNameListSize; ++i) {
        uint64_t templateId = strtoull(fileNameList[i], NULL, 10);
        if (templateId == 0 || templateId >= UINT64_MAX) {
            LOG_ERROR("Invalid template id in file name list, templateId = %" LOG_PUBLIC PRIu64, templateId);
            ret = RESULT_GENERAL_ERROR;
            break;
        }
        tmpTemplateIdList->data[i] = templateId;
    }
    tmpTemplateIdList->contentSize = fileNameListSize;
    if (ret == RESULT_SUCCESS) {
        if (MoveUint64Array(tmpTemplateIdList, templateIdList) != true) {
            LOG_ERROR("Failed to move template id list");
            ret = RESULT_GENERAL_ERROR;
        }
    }
    DeleteUint64Array(&tmpTemplateIdList);
    FreeAndSetNull((void **)&(fileNameList));

    return ret;
}

static ResultCode AddTemplateData(TemplateDatabase *self, uint64_t *templateId, uint64_t dataId, const Uint8Array data)
{
    if (IfTrueLogError(self == NULL || templateId == NULL || IsEmptyUint8Array(&data), "Invalid input parameter")) {
        return RESULT_BAD_PARAM;
    }

    TemplateDatabaseImpl *impl = (TemplateDatabaseImpl *)self;
    ResultCode ret = CheckTemplateIdReachLimit(impl->fileOperator);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to check template id reach limit")) {
        return ret;
    }

    uint64_t tmpTemplateId = 0;
    ret = SecureRandom((uint8_t *)&tmpTemplateId, sizeof(tmpTemplateId));
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to generate template id")) {
        return ret;
    }

    char filePath[MAX_FILE_PATH_LEN] = {'\0'};
    ret = GenerateFilePath(tmpTemplateId, filePath, MAX_FILE_PATH_LEN);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to generate file name")) {
        return ret;
    }

    if (IfTrueLogError(IsTemplateFileExist(impl->fileOperator, filePath), "Template id already exist")) {
        return RESULT_ALREADY_INIT;
    }

    ret = WriteTemplateData(impl->fileOperator, tmpTemplateId, dataId, data);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Failed to write template data")) {
        return ret;
    }

    *templateId = tmpTemplateId;
    return ret;
}

static ResultCode FindDataIdOffset(const Uint8Array readBuf, uint64_t dataId, uint32_t *offset)
{
    uint64_t tmpDataId = 0;
    uint32_t dataSize = 0;
    uint32_t tmpOffset = 0;
    while (tmpOffset < readBuf.contentSize) {
        if (readBuf.contentSize < tmpOffset + sizeof(tmpDataId) + sizeof(dataSize)) {
            LOG_ERROR("Invalid read buffer size");
            return RESULT_GENERAL_ERROR;
        }
        tmpDataId = *(uint64_t *)(readBuf.data + tmpOffset);
        if (tmpDataId == dataId) {
            *offset = tmpOffset;
            return RESULT_SUCCESS;
        }
        dataSize = *(uint32_t *)(readBuf.data + tmpOffset + sizeof(tmpDataId));
        if (dataSize > readBuf.contentSize - tmpOffset - sizeof(tmpDataId) - sizeof(dataSize)) {
            LOG_ERROR("Invalid data size, beyond buffer");
            return RESULT_GENERAL_ERROR;
        }
        tmpOffset += (sizeof(tmpDataId) + sizeof(dataSize) + dataSize);
    }

    LOG_INFO("Data ID %" LOG_PUBLIC PRIu64 " not found", dataId);
    return RESULT_NOT_FOUND;
}

static ResultCode RemoveDataByDataIdOffset(Uint8Array *readBuf, uint32_t offset)
{
    uint32_t dataSize = *(uint32_t *)(readBuf->data + offset + TEMPLATE_ID_LEN);
    uint64_t dataIdUsedSize = (uint64_t)TEMPLATE_ID_LEN + DATA_SIZE_LEN + dataSize;
    if (dataIdUsedSize > readBuf->contentSize - offset) {
        LOG_ERROR("Invalid data size, beyond buffer or overflow");
        return RESULT_GENERAL_ERROR;
    }

    if (readBuf->contentSize == offset + dataIdUsedSize) {
        readBuf->contentSize -= dataIdUsedSize;
    } else {
        uint32_t remainSize = readBuf->contentSize - (offset + dataIdUsedSize);
        if (memmove_s(readBuf->data + offset, readBuf->contentSize - offset,
            readBuf->data + offset + dataIdUsedSize, remainSize) != EOK) {
            LOG_ERROR("Failed to move remain data");
            return RESULT_GENERAL_ERROR;
        }
        readBuf->contentSize -= dataIdUsedSize;
    }

    return RESULT_SUCCESS;
}

static ResultCode AppendDataIdBuf(const Uint8Array originBuf, uint64_t dataId, const Uint8Array data,
    Uint8Array *appendBuf)
{
    uint32_t originBufSize = originBuf.contentSize;
    uint32_t appendBufSize = originBufSize + sizeof(dataId) + sizeof(data.contentSize) + data.contentSize;
    uint8_t *appendBufPtr = (uint8_t *)Malloc(appendBufSize);
    if (IfTrueLogError(appendBufPtr == NULL, "Failed to allocate memory for append buffer")) {
        return RESULT_BAD_ALLOC;
    }

    ResultCode ret = RESULT_BAD_COPY;
    do {
        if (memcpy_s(appendBufPtr, appendBufSize, originBuf.data, originBufSize) != EOK) {
            LOG_ERROR("Failed to copy origin buffer to append buffer");
            break;
        }
        if (memcpy_s(appendBufPtr + originBufSize, appendBufSize - originBufSize, &dataId, sizeof(dataId)) != EOK) {
            LOG_ERROR("Failed to copy data id to append buffer");
            break;
        }
        if (memcpy_s(appendBufPtr + originBufSize + sizeof(dataId),
            appendBufSize - originBufSize - sizeof(dataId),
            &data.contentSize, sizeof(data.contentSize)) != EOK) {
            LOG_ERROR("Failed to copy data size to append buffer");
            break;
        }
        if (memcpy_s(appendBufPtr + originBufSize + sizeof(dataId) + sizeof(data.contentSize),
            appendBufSize - originBufSize - sizeof(dataId) - sizeof(data.contentSize),
            data.data, data.contentSize) != EOK) {
            LOG_ERROR("Failed to copy data content to append buffer");
            break;
        }
        appendBuf->data = appendBufPtr;
        appendBuf->maxSize = appendBufSize;
        appendBuf->contentSize = appendBufSize;
        ret = RESULT_SUCCESS;
    } while (false);

    if (ret != RESULT_SUCCESS) {
        FreeAndSetNull((void **)&(appendBufPtr));
    }
    return ret;
}

static ResultCode GetDataIdNum(const Uint8Array readBuf, uint32_t *dataIdNum)
{
    uint32_t tmpDataIdNum = 0;
    uint32_t offset = 0;
    while (offset < readBuf.contentSize) {
        if (readBuf.contentSize < offset + TEMPLATE_ID_LEN + DATA_SIZE_LEN) {
            LOG_ERROR("Invalid read buffer size");
            return RESULT_GENERAL_ERROR;
        }
        uint32_t dataSize = *(uint32_t *)(readBuf.data + offset + TEMPLATE_ID_LEN);
        if (dataSize > readBuf.contentSize - offset - TEMPLATE_ID_LEN - DATA_SIZE_LEN) {
            LOG_ERROR("Invalid data size, beyond buffer");
            return RESULT_GENERAL_ERROR;
        }
        offset += (TEMPLATE_ID_LEN + DATA_SIZE_LEN + dataSize);
        ++tmpDataIdNum;
    }
    *dataIdNum = tmpDataIdNum;
    return RESULT_SUCCESS;
}

static ResultCode CheckDataIdNumReachLimit(const Uint8Array readBuf)
{
    uint32_t dataIdNum = 0;
    ResultCode ret = GetDataIdNum(readBuf, &dataIdNum);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to get data id number");
        return ret;
    }
    if (dataIdNum >= MAX_DATA_ID_NUM_IN_TEMPLATE) {
        LOG_ERROR("Too many data id in template");
        return RESULT_REACH_LIMIT;
    }
    return RESULT_SUCCESS;
}

static ResultCode RemoveDataByDataId(Uint8Array *readBuf, uint64_t dataId)
{
    uint32_t offset = 0;
    ResultCode ret = FindDataIdOffset(*readBuf, dataId, &offset);
    if (ret != RESULT_SUCCESS) {
        return ret;
    }
    return RemoveDataByDataIdOffset(readBuf, offset);
}

static ResultCode AppendTemplateData(FileOperator *fileOperator, const Uint8Array originBuf,
    uint64_t templateId, uint64_t dataId, const Uint8Array data)
{
    Uint8Array writeBuf = EMPTY_ARRAY;
    ResultCode ret = AppendDataIdBuf(originBuf, dataId, data, &writeBuf);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to append data id data");
        return ret;
    }
    ret = WriteTemplateFile(fileOperator, templateId, writeBuf);
    ClearUint8Array(&writeBuf);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to write template data file");
    }
    return ret;
}

static ResultCode UpdateTemplateData(TemplateDatabase *self, uint64_t templateId, uint64_t dataId,
    const Uint8Array data)
{
    if (self == NULL || IsEmptyUint8Array(&data)) {
        LOG_ERROR("Invalid input parameter");
        return RESULT_BAD_PARAM;
    }

    TemplateDatabaseImpl *impl = (TemplateDatabaseImpl *)self;
    char templateFilePath[MAX_FILE_PATH_LEN] = {'\0'};
    ResultCode ret = GenerateFilePath(templateId, templateFilePath, MAX_FILE_PATH_LEN);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to generate file name");
        return ret;
    }
    if (!IsTemplateFileExist(impl->fileOperator, templateFilePath)) {
        LOG_ERROR("Template data file not exist");
        return RESULT_NOT_FOUND;
    }

    Uint8Array readBuf = EMPTY_ARRAY;
    ret = ReadTemplateFile(impl->fileOperator, templateFilePath, &readBuf);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to read template data file");
        return ret;
    }
    ret = RemoveDataByDataId(&readBuf, dataId);
    if (ret != RESULT_SUCCESS && ret != RESULT_NOT_FOUND) {
        LOG_ERROR("Failed to remove data by data id");
        ClearUint8Array(&readBuf);
        return ret;
    }
    ret = CheckDataIdNumReachLimit(readBuf);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Too many data id in template");
        ClearUint8Array(&readBuf);
        return ret;
    }
    ret = AppendTemplateData(impl->fileOperator, readBuf, templateId, dataId, data);
    ClearUint8Array(&readBuf);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to append template data");
    }
    return ret;
}

static ResultCode DeleteTemplateData(TemplateDatabase *self, uint64_t templateId, uint64_t dataId)
{
    if (self == NULL) {
        LOG_ERROR("Invalid input parameter");
        return RESULT_BAD_PARAM;
    }

    TemplateDatabaseImpl *impl = (TemplateDatabaseImpl *)self;

    char templateFilePath[MAX_FILE_PATH_LEN] = {'\0'};
    ResultCode ret = GenerateFilePath(templateId, templateFilePath, MAX_FILE_PATH_LEN);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to generate file name");
        return ret;
    }
    Uint8Array readBuf = EMPTY_ARRAY;
    ret = ReadTemplateFile(impl->fileOperator, templateFilePath, &readBuf);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to read template data file");
        return ret;
    }

    ret = RemoveDataByDataId(&readBuf, dataId);
    if (ret != RESULT_SUCCESS && ret != RESULT_NOT_FOUND) {
        LOG_ERROR("Failed to remove data by data id");
        ClearUint8Array(&readBuf);
        return ret;
    }
    if (readBuf.contentSize == 0) {
        LOG_INFO("No data left in template, delete it");
        ClearUint8Array(&readBuf);
        return DeleteTemplateFileByTemplateId(impl->fileOperator, templateId);
    }
    ret = WriteTemplateFileByTemplateId(impl->fileOperator, templateId, readBuf);
    ClearUint8Array(&readBuf);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to write template data file");
    }
    return ret;
}

static ResultCode DeleteTemplateDataByTemplateIds(TemplateDatabase *self, const Uint64Array templateIdList)
{
    if (self == NULL || IsEmptyUint64Array(&templateIdList)) {
        LOG_ERROR("Invalid input parameter");
        return RESULT_BAD_PARAM;
    }

    ResultCode ret = RESULT_SUCCESS;
    TemplateDatabaseImpl *impl = (TemplateDatabaseImpl *)self;
    for (uint32_t i = 0; i < templateIdList.contentSize; ++i) {
        ret = DeleteTemplateFileByTemplateId(impl->fileOperator, templateIdList.data[i]);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("Failed to delete template data file by template id");
            break;
        }
    }

    return ret;
}

static ResultCode ReadDataByDataIdOffset(const Uint8Array readBuf, uint32_t offset, Uint8Array *data)
{
    if (readBuf.contentSize < offset + TEMPLATE_ID_LEN + DATA_SIZE_LEN) {
        LOG_ERROR("Invalid read buffer size");
        return RESULT_GENERAL_ERROR;
    }
    uint32_t dataSize = *(uint32_t *)(readBuf.data + offset + TEMPLATE_ID_LEN);
    if (dataSize > readBuf.contentSize - offset - TEMPLATE_ID_LEN - DATA_SIZE_LEN) {
        LOG_ERROR("Invalid read buffer size");
        return RESULT_GENERAL_ERROR;
    }

    uint32_t dataOffset = offset + TEMPLATE_ID_LEN + DATA_SIZE_LEN;
    Uint8Array *tmpData = NewUint8ArrayByData(readBuf.data + dataOffset, dataSize);
    if (tmpData == NULL) {
        LOG_ERROR("Failed to allocate memory for data");
        return RESULT_BAD_ALLOC;
    }
    bool ok = MoveUint8Array(tmpData, data);
    DeleteUint8Array(&tmpData);
    if (!ok) {
        LOG_ERROR("Failed to move data");
        return RESULT_GENERAL_ERROR;
    }
    return RESULT_SUCCESS;
}

static ResultCode GetTemplateData(TemplateDatabase *self, uint64_t templateId, uint64_t dataId, Uint8Array *data)
{
    if (self == NULL || data == NULL) {
        LOG_ERROR("Invalid input parameter");
        return RESULT_BAD_PARAM;
    }

    Uint8Array readBuf = EMPTY_ARRAY;
    TemplateDatabaseImpl *impl = (TemplateDatabaseImpl *)self;
    ResultCode ret = ReadTemplateFileByTemplateId(impl->fileOperator, templateId, &readBuf);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to read template data file");
        return ret;
    }

    uint32_t offset = 0;
    ret = FindDataIdOffset(readBuf, dataId, &offset);
    if (ret != RESULT_SUCCESS) {
        ClearUint8Array(&readBuf);
        return ret;
    }
    ret = ReadDataByDataIdOffset(readBuf, offset, data);
    ClearUint8Array(&readBuf);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to read data by data id offset");
    }
    return ret;
}

static ResultCode ReadDataIds(const Uint8Array readBuf, Uint64Array *dataIdList)
{
    uint32_t dataIdNum = 0;
    ResultCode ret = GetDataIdNum(readBuf, &dataIdNum);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to get data id number");
        return ret;
    }
    Uint64Array *tmpDataIdList = NewUint64ArrayBySize(dataIdNum);
    if (tmpDataIdList == NULL) {
        LOG_ERROR("Failed to allocate memory for data id list");
        return RESULT_BAD_ALLOC;
    }

    uint32_t offset = 0;
    uint64_t tmpDataId = 0;
    for (uint32_t i = 0; i < dataIdNum; ++i) {
        if (readBuf.contentSize < offset + TEMPLATE_ID_LEN + DATA_SIZE_LEN) {
            LOG_ERROR("Invalid read buffer size");
            DeleteUint64Array(&tmpDataIdList);
            return RESULT_GENERAL_ERROR;
        }
        tmpDataId = *(uint64_t *)(readBuf.data + offset);
        tmpDataIdList->data[i] = tmpDataId;
        uint32_t dataSize = *(uint32_t *)(readBuf.data + offset + TEMPLATE_ID_LEN);
        if (dataSize > readBuf.contentSize - offset - TEMPLATE_ID_LEN - DATA_SIZE_LEN) {
            LOG_ERROR("Invalid data size, beyond buffer");
            DeleteUint64Array(&tmpDataIdList);
            return RESULT_GENERAL_ERROR;
        }
        offset += (TEMPLATE_ID_LEN + DATA_SIZE_LEN + dataSize);
    }
    tmpDataIdList->contentSize = dataIdNum;
    bool ok = MoveUint64Array(tmpDataIdList, dataIdList);
    DeleteUint64Array(&tmpDataIdList);
    if (!ok) {
        LOG_ERROR("Failed to move data id list");
        return RESULT_GENERAL_ERROR;
    }
    return RESULT_SUCCESS;
}

static ResultCode GetTemplateDataIds(TemplateDatabase *self, uint64_t templateId, Uint64Array *dataIdList)
{
    if (self == NULL || dataIdList == NULL) {
        LOG_ERROR("Invalid input parameter");
        return RESULT_BAD_PARAM;
    }

    TemplateDatabaseImpl *impl = (TemplateDatabaseImpl *)self;
    Uint8Array readBuf = EMPTY_ARRAY;
    ResultCode ret = ReadTemplateFileByTemplateId(impl->fileOperator, templateId, &readBuf);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to read template data file");
        return ret;
    }

    ret = ReadDataIds(readBuf, dataIdList);
    ClearUint8Array(&readBuf);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Failed to read data ids");
    }
    return ret;
}

static ResultCode DeleteAllTemplateData(TemplateDatabase *self)
{
    if (IfTrueLogError(self == NULL, "Invalid input parameter")) {
        return RESULT_BAD_PARAM;
    }
    TemplateDatabaseImpl *impl = (TemplateDatabaseImpl *)self;
    return ClearAllTemplateDir(impl->fileOperator);
}

TemplateDatabase *NewTemplateDatabase(uint32_t maxFailedAttempts)
{
    TemplateDatabaseImpl *impl = (TemplateDatabaseImpl *)Malloc(sizeof(TemplateDatabaseImpl));
    if (IfTrueLogError(impl == NULL, "Failed to allocate memory for TemplateDatabaseImpl")) {
        return NULL;
    }
    if (memset_s(impl, sizeof(TemplateDatabaseImpl), 0, sizeof(TemplateDatabaseImpl)) != EOK) {
        LOG_ERROR("Failed to memset TemplateDatabase");
        FreeAndSetNull((void **)&(impl));
        return NULL;
    }

#ifdef TEMPLATE_DATA_ENCRYPT
    impl->fileOperator = GetFileOperator(CRYPTO_FILE_OPERATOR);
#else
    impl->fileOperator = GetFileOperator(DEFAULT_FILE_OPERATOR);
#endif
    if (impl->fileOperator == NULL) {
        LOG_ERROR("Invalid file operator");
        FreeAndSetNull((void **)&(impl));
        return NULL;
    }
    impl->maxFailedAttempts = maxFailedAttempts;

    impl->base.setCompareFailedAttempts = SetCompareFailedAttempts;
    impl->base.getCompareFailedAttempts = GetCompareFailedAttempts;
    impl->base.setLockedStatus = SetLockedStatus;
    impl->base.getLockedStatus = GetLockedStatus;
    impl->base.getTemplateIds = GetTemplateIds;
    impl->base.addTemplateData = AddTemplateData;
    impl->base.updateTemplateData = UpdateTemplateData;
    impl->base.deleteTemplateData = DeleteTemplateData;
    impl->base.deleteTemplateDataByTemplateIds = DeleteTemplateDataByTemplateIds;
    impl->base.getTemplateData = GetTemplateData;
    impl->base.getTemplateDataIds = GetTemplateDataIds;
    impl->base.deleteAllTemplateData = DeleteAllTemplateData;
    return &impl->base;
}

void DeleteTemplateDatabase(TemplateDatabase **templateDatabase)
{
    if (templateDatabase == NULL || *templateDatabase == NULL) {
        return;
    }

    TemplateDatabaseImpl *impl = (TemplateDatabaseImpl *)(*templateDatabase);
    (void)memset_s(impl, sizeof(TemplateDatabaseImpl), 0, sizeof(TemplateDatabaseImpl));
    FreeAndSetNull((void **)&(impl));
    *templateDatabase = NULL;
}
