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

#include "file_operator.h"

#include <stddef.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <inttypes.h>
#include "securec.h"
#include "face_log.h"

#define FILE_CREATE_MODE (S_IRUSR | S_IWUSR)

static bool IsFileExist(const char *filePath)
{
    if (IfTrueLogError(filePath == NULL, "filePath is NULL")) {
        return false;
    }
    if (access(filePath, F_OK) != 0) {
        LOG_INFO("file %" LOG_PUBLIC "s not exist", filePath);
        return false;
    }
    return true;
}

static ResultCode GetFileSize(int fd, uint32_t *fileSize)
{
    if (fd < 0 || fileSize == NULL) {
        LOG_ERROR("invalid fd or fileSize is NULL");
        return RESULT_BAD_PARAM;
    }

    struct stat st;
    if (fstat(fd, &st) != 0) {
        LOG_ERROR("fstat failed, errno msg = %" LOG_PUBLIC "s", strerror(errno));
        return RESULT_GENERAL_ERROR;
    }
    if (st.st_size < 0) {
        LOG_ERROR("invalid file size");
        return RESULT_BAD_PARAM;
    }
    *fileSize = (uint32_t)st.st_size;
    return RESULT_SUCCESS;
}

static ResultCode ReadFile(const char *filePath, Uint8Array *buf)
{
    if (filePath == NULL || buf == NULL) {
        return RESULT_BAD_PARAM;
    }

    int fd = open(filePath, O_RDONLY, 0);
    if (fd < 0) {
        return RESULT_BAD_OPEN;
    }

    ResultCode ret = RESULT_SUCCESS;
    do {
        uint32_t fileSize = 0;
        ret = GetFileSize(fd, &fileSize);
        if (ret != RESULT_SUCCESS) {
            break;
        }
        Uint8Array *tmpBuf = NewUint8ArrayBySize(fileSize);
        if (tmpBuf == NULL) {
            ret = RESULT_BAD_ALLOC;
            break;
        }
        uint32_t totalRead = 0;
        while (totalRead < tmpBuf->maxSize) {
            ssize_t readSize = read(fd, tmpBuf->data + totalRead, tmpBuf->maxSize - totalRead);
            if (readSize < 0) {
                ret = RESULT_BAD_READ;
                break;
            }
            if (readSize == 0) {
                break;
            }
            totalRead += (uint32_t)readSize;
        }
        if (ret == RESULT_SUCCESS) {
            tmpBuf->contentSize = totalRead;
            bool ok = MoveUint8Array(tmpBuf, buf);
            DeleteUint8Array(&tmpBuf);
            if (!ok) {
                ret = RESULT_GENERAL_ERROR;
            }
        } else {
            DeleteUint8Array(&tmpBuf);
        }
    } while (false);

    if (close(fd) != 0) {
        return RESULT_BAD_CLOSE;
    }
    return ret;
}

static ResultCode WriteFile(const char *filePath, const Uint8Array buf)
{
    if (filePath == NULL || IsEmptyUint8Array(&buf)) {
        LOG_ERROR("filePath or buf is NULL");
        return RESULT_BAD_PARAM;
    }

    int fd = open(filePath, O_WRONLY | O_CREAT | O_TRUNC, FILE_CREATE_MODE);
    if (fd < 0) {
        LOG_ERROR("open file %" LOG_PUBLIC "s failed, errno msg = %" LOG_PUBLIC "s", filePath, strerror(errno));
        return RESULT_BAD_OPEN;
    }

    ResultCode ret = RESULT_SUCCESS;
    ssize_t writeSize = write(fd, buf.data, buf.contentSize);
    if (writeSize != (ssize_t)buf.contentSize) {
        LOG_ERROR("write file %" LOG_PUBLIC "s failed, write size = %" LOG_PUBLIC "d, errno msg = %" LOG_PUBLIC "s",
            filePath, (int32_t)writeSize, strerror(errno));
        ret = RESULT_BAD_WRITE;
    }

    if (close(fd) != 0) {
        LOG_ERROR("close file %" LOG_PUBLIC "s failed, errno msg = %" LOG_PUBLIC "s", filePath, strerror(errno));
        return RESULT_BAD_CLOSE;
    }
    return ret;
}

static ResultCode DeleteFile(const char *filePath)
{
    if (filePath == NULL) {
        LOG_ERROR("filePath is NULL");
        return RESULT_BAD_PARAM;
    }

    if (unlink(filePath) != 0) {
        LOG_ERROR("delete file %" LOG_PUBLIC "s failed, errno msg = %" LOG_PUBLIC "s", filePath, strerror(errno));
        return RESULT_BAD_DEL;
    }
    return RESULT_SUCCESS;
}

FileOperator *GetDefaultFileOperator(void)
{
    static FileOperator fileOperator = {
        .isFileExist = IsFileExist,
        .readFile = ReadFile,
        .writeFile = WriteFile,
        .deleteFile = DeleteFile
    };
    return &fileOperator;
}
