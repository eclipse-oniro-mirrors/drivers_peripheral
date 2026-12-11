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

#include "c_array.h"
#include <stdbool.h>
#include "securec.h"
#include "face_log.h"
#include "memory_adapter.h"

Uint8Array *NewUint8ArrayBySize(uint32_t size)
{
    Uint8Array *array = Malloc(sizeof(Uint8Array));
    if (array == NULL) {
        LOG_ERROR("malloc fail");
        return NULL;
    }
    if (size == 0) {
        LOG_DEBUG("create an empty uint8_t array");
        InitUint8Array(array);
        return array;
    }
    array->data = Malloc(size);
    if (array->data == NULL) {
        LOG_ERROR("malloc fail");
        Free(array);
        return NULL;
    }
    array->maxSize = size;
    array->contentSize = 0;
    return array;
}

Uint8Array *NewUint8ArrayByData(const uint8_t *data, uint32_t len)
{
    if (data == NULL && len != 0) {
        LOG_ERROR("create an empty uint8_t array");
        return NULL;
    }
    Uint8Array *array = NewUint8ArrayBySize(len);
    if (array == NULL) {
        LOG_ERROR("NewUint8ArrayBySize fail");
        return NULL;
    }
    if (len == 0) {
        return array;
    }
    if (memcpy_s(array->data, array->maxSize, data, len) != EOK) {
        LOG_ERROR("memcpy_s fail");
        DeleteUint8Array(&array);
        return NULL;
    }
    array->contentSize = len;
    return array;
}

bool CopyUint8Array(const Uint8Array src, Uint8Array *dst)
{
    if (dst == NULL) {
        LOG_ERROR("invalid param");
        return false;
    }
    if (dst->data == src.data) {
        return true;
    }
    if (src.data == NULL || src.contentSize == 0) {
        dst->contentSize = 0;
        return true;
    }
    bool isNeedMalloc = false;
    if (dst->maxSize < src.contentSize && dst->data != NULL) {
        ClearUint8Array(dst);
    }
    if (dst->data == NULL) {
        dst->data = (uint8_t *)Malloc(src.contentSize);
        if (dst->data == NULL) {
            LOG_ERROR("malloc fail");
            return false;
        }
        dst->maxSize = src.contentSize;
        isNeedMalloc = true;
    }
    if (memcpy_s(dst->data, dst->maxSize, src.data, src.contentSize) != EOK) {
        LOG_ERROR("memcpy_s fail");
        if (isNeedMalloc) {
            ClearUint8Array(dst);
        }
        return false;
    }
    dst->contentSize = src.contentSize;
    return true;
}

bool MoveUint8Array(Uint8Array *src, Uint8Array *dst)
{
    if (src == NULL || dst == NULL) {
        LOG_ERROR("param is null");
        return false;
    }
    if (src == dst) {
        return true;
    }

    Free(dst->data);
    dst->data = src->data;
    dst->contentSize = src->contentSize;
    dst->maxSize = src->maxSize;
    src->data = NULL;
    src->contentSize = 0;
    src->maxSize = 0;
    return true;
}

Uint64Array *NewUint64ArrayBySize(uint32_t size)
{
    Uint64Array *array = Malloc(sizeof(Uint64Array));
    if (array == NULL) {
        LOG_ERROR("malloc fail");
        return NULL;
    }
    if (size == 0) {
        LOG_DEBUG("create an empty uint64_t array");
        InitUint64Array(array);
        return array;
    }
    if (size > UINT32_MAX / sizeof(uint64_t)) {
        LOG_ERROR("uint64 array size too large");
        Free(array);
        return NULL;
    }
    array->data = Malloc(size * sizeof(uint64_t));
    if (array->data == NULL) {
        LOG_ERROR("malloc fail");
        Free(array);
        return NULL;
    }
    array->maxSize = size;
    array->contentSize = 0;
    return array;
}

Uint64Array *NewUint64ArrayByData(const uint64_t *data, uint32_t len)
{
    if (data == NULL && len != 0) {
        LOG_ERROR("invalid param");
        return NULL;
    }
    Uint64Array *array = NewUint64ArrayBySize(len);
    if (array == NULL) {
        LOG_ERROR("NewUint64ArrayBySize fail");
        return NULL;
    }
    if (len == 0) {
        return array;
    }
    if (memcpy_s(array->data, array->maxSize * sizeof(uint64_t), data, len * sizeof(uint64_t)) != EOK) {
        LOG_ERROR("memcpy_s fail");
        DeleteUint64Array(&array);
        return NULL;
    }
    array->contentSize = len;
    return array;
}

bool CopyUint64Array(const Uint64Array src, Uint64Array *dst)
{
    if (dst == NULL) {
        LOG_ERROR("invalid param");
        return false;
    }
    if (dst->data == src.data) {
        return true;
    }
    if (src.data == NULL || src.contentSize == 0) {
        dst->contentSize = 0;
        return true;
    }
    bool isNeedMalloc = false;
    if (dst->maxSize < src.contentSize && dst->data != NULL) {
        ClearUint64Array(dst);
    }
    if (dst->data == NULL) {
        dst->data = (uint64_t *)Malloc(src.contentSize * sizeof(uint64_t));
        if (dst->data == NULL) {
            LOG_ERROR("malloc fail");
            return false;
        }
        dst->maxSize = src.contentSize;
        isNeedMalloc = true;
    }
    if (memcpy_s(dst->data, dst->maxSize * sizeof(uint64_t), src.data, src.contentSize * sizeof(uint64_t)) != EOK) {
        LOG_ERROR("memcpy_s fail");
        if (isNeedMalloc) {
            ClearUint64Array(dst);
        }
        return false;
    }
    dst->contentSize = src.contentSize;
    return true;
}

bool MoveUint64Array(Uint64Array *src, Uint64Array *dst)
{
    if (src == NULL || dst == NULL) {
        LOG_ERROR("param is null");
        return false;
    }
    if (src == dst) {
        return true;
    }
    Free(dst->data);
    dst->data = src->data;
    dst->contentSize = src->contentSize;
    dst->maxSize = src->maxSize;
    src->data = NULL;
    src->contentSize = 0;
    src->maxSize = 0;
    return true;
}

void DeleteUint8Array(Uint8Array **array)
{
    if (array == NULL || *array == NULL) {
        return;
    }
    if ((*array)->maxSize != 0) {
        uint32_t arraySize = sizeof(uint8_t) * (*array)->maxSize;
        (void)memset_s((*array)->data, arraySize, 0, arraySize);
    }
    (*array)->contentSize = 0;
    (*array)->maxSize = 0;
    FreeAndSetNull((void **)&((*array)->data));
    FreeAndSetNull((void **)&(*array));
}

void ClearUint8Array(Uint8Array *array)
{
    if (array == NULL) {
        return;
    }
    if (array->data != NULL) {
        uint32_t arraySize = sizeof(uint8_t) * array->maxSize;
        (void)memset_s(array->data, arraySize, 0, arraySize);
    }
    array->contentSize = 0;
    array->maxSize = 0;
    FreeAndSetNull((void **)&(array->data));
}

void DeleteUint64Array(Uint64Array **array)
{
    if (array == NULL || *array == NULL) {
        return;
    }
    if ((*array)->maxSize != 0 && ((*array)->maxSize < UINT32_MAX / sizeof(uint64_t))) {
        uint32_t arraySize = sizeof(uint64_t) * (*array)->maxSize;
        (void)memset_s((*array)->data, arraySize, 0, arraySize);
    }
    (*array)->contentSize = 0;
    (*array)->maxSize = 0;
    FreeAndSetNull((void **)&((*array)->data));
    FreeAndSetNull((void **)&(*array));
}

void ClearUint64Array(Uint64Array *array)
{
    if (array == NULL) {
        return;
    }
    if (array->data != NULL && array->maxSize < UINT32_MAX / sizeof(uint64_t)) {
        uint32_t arraySize = sizeof(uint64_t) * array->maxSize;
        (void)memset_s(array->data, arraySize, 0, arraySize);
    }
    array->contentSize = 0;
    array->maxSize = 0;
    FreeAndSetNull((void **)&(array->data));
}

void InitUint8Array(Uint8Array *array)
{
    if (array == NULL) {
        return;
    }
    array->data = NULL;
    array->contentSize = 0;
    array->maxSize = 0;
}

void InitUint8ArrayWithData(Uint8Array *array, const uint8_t *data, uint32_t len)
{
    if (array == NULL) {
        return;
    }
    if (data == NULL || len == 0) {
        InitUint8Array(array);
        return;
    }
    array->data = (uint8_t *)Malloc(len);
    if (array->data == NULL) {
        LOG_ERROR("malloc fail");
        InitUint8Array(array);
        return;
    }
    if (memcpy_s(array->data, len, data, len) != EOK) {
        LOG_ERROR("memcpy_s fail");
        Free(array->data);
        InitUint8Array(array);
        return;
    }
    array->contentSize = len;
    array->maxSize = len;
}

bool IsValidUint8Array(const Uint8Array *array)
{
    if (array == NULL) {
        return false;
    }
    return ((array->data != NULL && array->maxSize != 0) ||
        (array->data == NULL && array->maxSize == 0));
}

bool IsEmptyUint8Array(const Uint8Array *array)
{
    return (IsValidUint8Array(array) &&
        (array->contentSize == 0 || array->maxSize == 0 || array->data == NULL));
}

void InitUint64Array(Uint64Array *array)
{
    if (array == NULL) {
        return;
    }
    array->data = NULL;
    array->contentSize = 0;
    array->maxSize = 0;
}

void InitUint64ArrayWithData(Uint64Array *array, const uint64_t *data, uint32_t len)
{
    if (array == NULL) {
        return;
    }
    if (data == NULL || len == 0) {
        InitUint64Array(array);
        return;
    }
    array->data = (uint64_t *)Malloc(len * sizeof(uint64_t));
    if (array->data == NULL) {
        LOG_ERROR("malloc fail");
        InitUint64Array(array);
        return;
    }
    if (memcpy_s(array->data, len * sizeof(uint64_t), data, len * sizeof(uint64_t)) != EOK) {
        LOG_ERROR("memcpy_s fail");
        Free(array->data);
        InitUint64Array(array);
        return;
    }
    array->contentSize = len;
    array->maxSize = len;
}

bool IsValidUint64Array(const Uint64Array *array)
{
    if (array == NULL) {
        return false;
    }
    return ((array->data != NULL && array->maxSize != 0) ||
        (array->data == NULL && array->maxSize == 0));
}

bool IsEmptyUint64Array(const Uint64Array *array)
{
    return (IsValidUint64Array(array) &&
        (array->contentSize == 0 || array->maxSize == 0 || array->data == NULL));
}
