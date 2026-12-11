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

#include "template_cache.h"

#include <inttypes.h>

#include "securec.h"

#include "double_linked_list.h"
#include "memory_adapter.h"
#include "face_log.h"

#define MAX_CACHE_TEMPLATE_ID_NUM 10
#define MAX_CACHE_DATA_ID_NUM_IN_TEMPLATE 10

typedef struct {
    DoubleLinkedList listNode;
    uint64_t dataId;
    Uint8Array data;
} DataItem;

typedef struct {
    DoubleLinkedList listNode;
    uint64_t templateId;
    uint32_t dataItemListSize;
    DoubleLinkedList dataItemListHead;
} TemplateItem;

typedef struct {
    TemplateCache base;
    uint32_t templateItemListSize;
    DoubleLinkedList templateItemListHead;
} TemplateCacheImpl;


static DataItem *NewDataItem(uint64_t dataId, const Uint8Array data)
{
    DataItem *dataItem = (DataItem *)Malloc(sizeof(DataItem));
    if (IfTrueLogError(dataItem == NULL, "malloc DataItem failed")) {
        return NULL;
    }

    InitUint8Array(&dataItem->data);
    if (!CopyUint8Array(data, &dataItem->data)) {
        LOG_ERROR("CopyUint8Array failed");
        FreeAndSetNull((void **)&(dataItem));
        return NULL;
    }
    dataItem->dataId = dataId;
    InitDoubleLinkedListNode(&dataItem->listNode);
    return dataItem;
}

static DataItem *NewDataItemByMove(uint64_t dataId, Uint8Array *data)
{
    DataItem *dataItem = (DataItem *)Malloc(sizeof(DataItem));
    if (IfTrueLogError(dataItem == NULL, "malloc DataItem failed")) {
        return NULL;
    }

    InitUint8Array(&dataItem->data);
    if (!MoveUint8Array(data, &dataItem->data)) {
        LOG_ERROR("MoveUint8Array failed");
        FreeAndSetNull((void **)&(dataItem));
        return NULL;
    }

    dataItem->dataId = dataId;
    InitDoubleLinkedListNode(&dataItem->listNode);
    return dataItem;
}

static void DeleteDataItem(DataItem **dataItem)
{
    if (dataItem == NULL || *dataItem == NULL) {
        return;
    }
    ClearUint8Array(&(*dataItem)->data);
    FreeAndSetNull((void **)&(*dataItem));
}

static bool InsertDataItem(TemplateItem *templateItem, DataItem *dataItem)
{
    if (templateItem->dataItemListSize >= MAX_CACHE_DATA_ID_NUM_IN_TEMPLATE) {
        LOG_ERROR("data item list size is too large");
        return false;
    }

    AddNodeAfterDoubleLinkedListHead(&templateItem->dataItemListHead, &dataItem->listNode);
    ++templateItem->dataItemListSize;
    return true;
}

static void RemoveDataItem(TemplateItem *templateItem, DataItem *dataItem)
{
    if (templateItem->dataItemListSize == 0) {
        LOG_WARN("data item list is empty");
        return;
    }

    RemoveDoubleLinkedListNode(&dataItem->listNode);
    --templateItem->dataItemListSize;
}

static DataItem *FindDataItem(const TemplateItem *templateItem, uint64_t dataId)
{
    DoubleLinkedListIterator iter;
    DoubleLinkedListIteratorInit(&iter, (DoubleLinkedList *)&templateItem->dataItemListHead);
    while (DoubleLinkedListIteratorHasNext(&iter)) {
        DataItem *dataItem = (DataItem *)DoubleLinkedListIteratorGet(&iter);
        if (dataItem->dataId == dataId) {
            return dataItem;
        }
        DoubleLinkedListIteratorNext(&iter);
    }
    return NULL;
}

static TemplateItem *NewTemplateItem(uint64_t templateId)
{
    TemplateItem *templateItem = (TemplateItem *)Malloc(sizeof(TemplateItem));
    if (templateItem == NULL) {
        LOG_ERROR("malloc TemplateItem failed");
        return NULL;
    }

    templateItem->dataItemListSize = 0;
    templateItem->templateId = templateId;
    InitDoubleLinkedListNode(&templateItem->dataItemListHead);
    return templateItem;
}

inline static void DeleteTemplateItem(TemplateItem **templateItem)
{
    if (templateItem == NULL || *templateItem == NULL) {
        return;
    }
    FreeAndSetNull((void **)&(*templateItem));
}

static bool InsertTemplateItem(TemplateCacheImpl *impl, TemplateItem *templateItem)
{
    if (impl->templateItemListSize >= MAX_CACHE_TEMPLATE_ID_NUM) {
        LOG_ERROR("template item list size is too large");
        return false;
    }

    AddNodeAfterDoubleLinkedListHead(&impl->templateItemListHead, &templateItem->listNode);
    ++impl->templateItemListSize;
    return true;
}

static void RemoveTemplateItem(TemplateCacheImpl *impl, TemplateItem *templateItem)
{
    if (impl->templateItemListSize == 0) {
        LOG_INFO("template item list is empty");
        return;
    }
    DoubleLinkedListIterator dataIter;
    DoubleLinkedListIteratorInit(&dataIter, &templateItem->dataItemListHead);
    while (DoubleLinkedListIteratorHasNext(&dataIter)) {
        DataItem *dataItem = (DataItem *)DoubleLinkedListIteratorGet(&dataIter);
        RemoveDataItem(templateItem, dataItem);
        DeleteDataItem(&dataItem);
        DoubleLinkedListIteratorNext(&dataIter);
    }

    RemoveDoubleLinkedListNode(&templateItem->listNode);
    --impl->templateItemListSize;
}

static TemplateItem *FindTemplateItem(const TemplateCacheImpl *impl, uint64_t templateId)
{
    DoubleLinkedListIterator iter;
    DoubleLinkedListIteratorInit(&iter, (DoubleLinkedList *)&impl->templateItemListHead);
    while (DoubleLinkedListIteratorHasNext(&iter)) {
        TemplateItem *templateItem = (TemplateItem *)DoubleLinkedListIteratorGet(&iter);
        if (templateItem->templateId == templateId) {
            return templateItem;
        }
        DoubleLinkedListIteratorNext(&iter);
    }
    return NULL;
}

static ResultCode DoAddTemplateData(TemplateCacheImpl *impl, uint64_t templateId, DataItem *dataItem)
{
    TemplateItem *templateItem = FindTemplateItem(impl, templateId);
    bool isNewTemplate = (templateItem == NULL);
    if (isNewTemplate) {
        LOG_DEBUG("new template");
        templateItem = NewTemplateItem(templateId);
        if (templateItem == NULL) {
            LOG_ERROR("NewTemplateItem failed");
            return RESULT_BAD_ALLOC;
        }
    } else {
        LOG_DEBUG("old template");
        if (FindDataItem(templateItem, dataItem->dataId) != NULL) {
            LOG_ERROR("data already exists");
            return RESULT_NOT_FOUND;
        }
    }

    ResultCode ret = RESULT_GENERAL_ERROR;
    do {
    if (!InsertDataItem(templateItem, dataItem)) {
            LOG_ERROR("InsertDataItem failed");
            break;
        }
        if (isNewTemplate) {
            if (!InsertTemplateItem(impl, templateItem)) {
                LOG_ERROR("InsertTemplateItem failed");
                break;
            }
        }
        ret = RESULT_SUCCESS;
    } while (false);
    if (ret != RESULT_SUCCESS && isNewTemplate) {
        DeleteTemplateItem(&templateItem);
    }

    return ret;
}

static ResultCode AddTemplateDataByCopy(TemplateCache *self, uint64_t templateId, uint64_t dataId,
    const Uint8Array data)
{
    LOG_DEBUG("add template data by copy");
    if (self == NULL || IsEmptyUint8Array(&data)) {
        LOG_ERROR("invalid parameters");
        return RESULT_BAD_PARAM;
    }

    DataItem *dataItem = NewDataItem(dataId, data);
    if (dataItem == NULL) {
        LOG_ERROR("InsertDataItem failed");
        return RESULT_BAD_ALLOC;
    }
    TemplateCacheImpl *impl = (TemplateCacheImpl *)self;
    ResultCode ret = DoAddTemplateData(impl, templateId, dataItem);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("DoAddTemplateData failed");
        DeleteDataItem(&dataItem);
        return ret;
    }

    return RESULT_SUCCESS;
}

static ResultCode AddTemplateDataByMove(TemplateCache *self, uint64_t templateId, uint64_t dataId, Uint8Array *data)
{
    LOG_DEBUG("add template data by move");
    if (self == NULL || IsEmptyUint8Array(data)) {
        LOG_ERROR("invalid parameters");
        return RESULT_BAD_PARAM;
    }

    DataItem *dataItem = NewDataItemByMove(dataId, data);
    if (dataItem == NULL) {
        LOG_ERROR("NewDataItemByMove failed");
        return RESULT_BAD_ALLOC;
    }
    TemplateCacheImpl *impl = (TemplateCacheImpl *)self;
    ResultCode ret = DoAddTemplateData(impl, templateId, dataItem);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("DoAddTemplateData failed");
        DeleteDataItem(&dataItem);
        return ret;
    }

    return RESULT_SUCCESS;
}

static DataItem *GetDataItem(const TemplateCacheImpl *impl, uint64_t templateId, uint64_t dataId)
{
    TemplateItem *templateItem = FindTemplateItem(impl, templateId);
    if (templateItem == NULL) {
        LOG_ERROR("template not exists, templateId = %" LOG_PUBLIC PRIu64, templateId);
        return NULL;
    }

    return FindDataItem(templateItem, dataId);
}

static ResultCode UpdateTemplateDataByCopy(TemplateCache *self, uint64_t templateId, uint64_t dataId,
    const Uint8Array data)
{
    LOG_DEBUG("update template data by copy");
    if (self == NULL || IsEmptyUint8Array(&data)) {
        LOG_ERROR("invalid parameters");
        return RESULT_BAD_PARAM;
    }

    TemplateCacheImpl *impl = (TemplateCacheImpl *)self;
    DataItem *dataItem = GetDataItem(impl, templateId, dataId);
    if (dataItem == NULL) {
        LOG_ERROR("data not exists");
        return RESULT_GENERAL_ERROR;
    }

    if (!CopyUint8Array(data, &dataItem->data)) {
        LOG_ERROR("CopyUint8Array failed");
        return RESULT_BAD_COPY;
    }

    return RESULT_SUCCESS;
}

static ResultCode UpdateTemplateDataByMove(TemplateCache *self, uint64_t templateId, uint64_t dataId, Uint8Array *data)
{
    LOG_DEBUG("update template data by move");
    if (self == NULL || IsEmptyUint8Array(data)) {
        LOG_ERROR("invalid parameters");
        return RESULT_BAD_PARAM;
    }

    TemplateCacheImpl *impl = (TemplateCacheImpl *)self;
    DataItem *dataItem = GetDataItem(impl, templateId, dataId);
    if (dataItem == NULL) {
        LOG_ERROR("data not exists");
        return RESULT_NOT_FOUND;
    }

    if (!MoveUint8Array(data, &dataItem->data)) {
        LOG_ERROR("MoveUint8Array failed");
        return RESULT_BAD_ALLOC;
    }

    return RESULT_SUCCESS;
}
static inline bool IsEmptyTemplateItemList(const TemplateItem *templateItem)
{
    return (templateItem->dataItemListSize == 0);
}

static ResultCode DeleteTemplateData(TemplateCache *self, uint64_t templateId, uint64_t dataId)
{
    LOG_DEBUG("delete template data");
    if (self == NULL) {
        LOG_ERROR("self is NULL");
        return RESULT_BAD_PARAM;
    }

    TemplateCacheImpl *impl = (TemplateCacheImpl *)self;
    TemplateItem *templateItem = FindTemplateItem(impl, templateId);
    if (templateItem == NULL) {
        LOG_ERROR("template not exists");
        return RESULT_NOT_FOUND;
    }

    DataItem *dataItem = FindDataItem(templateItem, dataId);
    if (IfTrueLogError(dataItem == NULL, "data not exists")) {
        return RESULT_NOT_FOUND;
    }

    RemoveDataItem(templateItem, dataItem);
    DeleteDataItem(&dataItem);
    if (IsEmptyTemplateItemList(templateItem)) {
        RemoveTemplateItem(impl, templateItem);
        DeleteTemplateItem(&templateItem);
    }

    return RESULT_SUCCESS;
}

static void DoDeleteTemplateDataByTemplateId(TemplateCacheImpl *impl, uint64_t templateId)
{
    TemplateItem *templateItem = FindTemplateItem(impl, templateId);
    if (templateItem == NULL) {
        LOG_INFO("template not exists, templateId = %" LOG_PUBLIC PRIu64, templateId);
        return;
    }
    RemoveTemplateItem(impl, templateItem);
    DeleteTemplateItem(&templateItem);
}

static ResultCode DeleteTemplateDataByTemplateId(TemplateCache *self, uint64_t templateId)
{
    LOG_DEBUG("delete templateData by templateId");
    if (IfTrueLogError(self == NULL, "self is NULL")) {
        return RESULT_BAD_PARAM;
    }

    TemplateCacheImpl *impl = (TemplateCacheImpl *)self;
    DoDeleteTemplateDataByTemplateId(impl, templateId);
    return RESULT_SUCCESS;
}

static ResultCode DeleteTemplateDataByTemplateIds(TemplateCache *self, const Uint64Array templateIdList)
{
    LOG_DEBUG("delete templateData by templateIds");
    if (IfTrueLogError(self == NULL || IsEmptyUint64Array(&templateIdList), "self or templateIdList is NULL")) {
        return RESULT_BAD_PARAM;
    }

    TemplateCacheImpl *impl = (TemplateCacheImpl *)self;
    for (uint32_t i = 0; i < templateIdList.contentSize; ++i) {
        DoDeleteTemplateDataByTemplateId(impl, templateIdList.data[i]);
    }
    return RESULT_SUCCESS;
}

static ResultCode GetTemplateData(TemplateCache *self, uint64_t templateId, uint64_t dataId, Uint8Array *data)
{
    LOG_DEBUG("get template data");
    if (IfTrueLogError(self == NULL || data == NULL, "self or data is NULL")) {
        return RESULT_BAD_PARAM;
    }

    TemplateCacheImpl *impl = (TemplateCacheImpl *)self;
    DataItem *dataItem = GetDataItem(impl, templateId, dataId);
    if (IfTrueLogError(dataItem == NULL, "data not exists")) {
        return RESULT_NOT_FOUND;
    }

    if (!CopyUint8Array(dataItem->data, data)) {
        LOG_ERROR("CopyUint8Array failed");
        return RESULT_BAD_COPY;
    }

    return RESULT_SUCCESS;
}

static ResultCode GetTemplateIds(TemplateCache *self, Uint64Array *templateIdList)
{
    LOG_DEBUG("get template ids");
    if (self == NULL || templateIdList == NULL) {
        LOG_ERROR("self or templateIdList is NULL");
        return RESULT_BAD_PARAM;
    }
    TemplateCacheImpl *impl = (TemplateCacheImpl *)self;
    if (impl->templateItemListSize == 0) {
        LOG_INFO("templateItemListSize is 0");
        templateIdList->contentSize = 0;
        return RESULT_SUCCESS;
    }

    Uint64Array *tmpTemplateIdList = NewUint64ArrayBySize(impl->templateItemListSize);
    if (tmpTemplateIdList == NULL) {
        LOG_ERROR("NewUint64ArrayBySize failed, count = %" LOG_PUBLIC "u", impl->templateItemListSize);
        return RESULT_BAD_ALLOC;
    }
    uint32_t index = 0;
    DoubleLinkedListIterator iter;
    DoubleLinkedListIteratorInit(&iter, &impl->templateItemListHead);
    while (DoubleLinkedListIteratorHasNext(&iter)) {
        TemplateItem *templateItem = (TemplateItem *)DoubleLinkedListIteratorGet(&iter);
        if (index >= impl->templateItemListSize) {
            LOG_ERROR("index >= impl->templateItemListSize, index = %" LOG_PUBLIC "u, "
                "impl->templateItemListSize = %" LOG_PUBLIC "u", index, impl->templateItemListSize);
            DeleteUint64Array(&tmpTemplateIdList);
            return RESULT_GENERAL_ERROR;
        }
        tmpTemplateIdList->data[index] = templateItem->templateId;
        index++;
        DoubleLinkedListIteratorNext(&iter);
    }
    tmpTemplateIdList->contentSize = index;

    bool ok = CopyUint64Array(*tmpTemplateIdList, templateIdList);
    DeleteUint64Array(&tmpTemplateIdList);
    if (!ok) {
        LOG_ERROR("CopyUint64Array failed");
        return RESULT_BAD_COPY;
    }

    return RESULT_SUCCESS;
}

static ResultCode GetTemplateDataIds(TemplateCache *self, uint64_t templateId, Uint64Array *dataIdList)
{
    LOG_DEBUG("get template data ids");
    if (IfTrueLogError(self == NULL || dataIdList == NULL, "self or dataIdList is NULL")) {
        return RESULT_BAD_PARAM;
    }

    TemplateCacheImpl *impl = (TemplateCacheImpl *)self;
    TemplateItem *templateItem = FindTemplateItem(impl, templateId);
    if (IfTrueLogError(templateItem == NULL, "template not exists, templateId = %"
        LOG_PUBLIC PRIu64, templateId)) {
        return RESULT_NOT_FOUND;
    }

    Uint64Array *tmpDataIdList = NewUint64ArrayBySize(templateItem->dataItemListSize);
    if (IfTrueLogError(tmpDataIdList == NULL, "NewUint64ArrayBySize failed, "
        "count = %" LOG_PUBLIC "u", templateItem->dataItemListSize)) {
        return RESULT_BAD_ALLOC;
    }

    uint32_t index = 0;
    DoubleLinkedListIterator dataIter;
    DoubleLinkedListIteratorInit(&dataIter, &templateItem->dataItemListHead);
    while (DoubleLinkedListIteratorHasNext(&dataIter)) {
        DataItem *dataItem = (DataItem *)DoubleLinkedListIteratorGet(&dataIter);
        if (index >= templateItem->dataItemListSize) {
            LOG_ERROR("index >= tmpDataIdList->contentSize, index = %" LOG_PUBLIC "u, "
                "templateItem->dataItemListSize = %" LOG_PUBLIC "u", index, templateItem->dataItemListSize);
            DeleteUint64Array(&tmpDataIdList);
            return RESULT_GENERAL_ERROR;
        }
        tmpDataIdList->data[index] = dataItem->dataId;
        index++;
        DoubleLinkedListIteratorNext(&dataIter);
    }
    tmpDataIdList->contentSize = index;

    bool ok = CopyUint64Array(*tmpDataIdList, dataIdList);
    DeleteUint64Array(&tmpDataIdList);
    if (IfTrueLogError(!ok, "CopyUint64Array failed")) {
        return RESULT_BAD_COPY;
    }

    return RESULT_SUCCESS;
}

static void ClearTemplateItemList(TemplateCacheImpl *impl)
{
    DoubleLinkedListIterator iter;
    DoubleLinkedListIteratorInit(&iter, &impl->templateItemListHead);
    while (DoubleLinkedListIteratorHasNext(&iter)) {
        TemplateItem *templateItem = (TemplateItem *)DoubleLinkedListIteratorGet(&iter);
        RemoveTemplateItem(impl, templateItem);
        DeleteTemplateItem(&templateItem);
        DoubleLinkedListIteratorNext(&iter);
    }
}

static bool IsEmpty(struct TemplateCache_ *self)
{
    if (self == NULL) {
        LOG_WARN("self is NULL");
        return true;
    }
    TemplateCacheImpl *impl = (TemplateCacheImpl *)self;
    return impl->templateItemListSize == 0;
}

static ResultCode DeleteAllTemplateData(TemplateCache *self)
{
    LOG_DEBUG("delete all template data");
    if (IfTrueLogError(self == NULL, "self is NULL")) {
        return RESULT_BAD_PARAM;
    }

    TemplateCacheImpl *impl = (TemplateCacheImpl *)self;
    ClearTemplateItemList(impl);

    return RESULT_SUCCESS;
}

TemplateCache *NewTemplateCache(void)
{
    LOG_DEBUG("new TemplateCache");
    TemplateCacheImpl *impl = (TemplateCacheImpl *)Malloc(sizeof(TemplateCacheImpl));
    if (IfTrueLogError(impl == NULL, "malloc TemplateCacheImpl failed")) {
        return NULL;
    }

    impl->templateItemListSize = 0;
    InitDoubleLinkedListNode(&impl->templateItemListHead);

    impl->base.addTemplateDataByCopy = AddTemplateDataByCopy;
    impl->base.addTemplateDataByMove = AddTemplateDataByMove;
    impl->base.updateTemplateDataByCopy = UpdateTemplateDataByCopy;
    impl->base.updateTemplateDataByMove = UpdateTemplateDataByMove;
    impl->base.deleteTemplateData = DeleteTemplateData;
    impl->base.deleteTemplateDataByTemplateId = DeleteTemplateDataByTemplateId;
    impl->base.deleteTemplateDataByTemplateIds = DeleteTemplateDataByTemplateIds;
    impl->base.getTemplateData = GetTemplateData;
    impl->base.getTemplateIds = GetTemplateIds;
    impl->base.getTemplateDataIds = GetTemplateDataIds;
    impl->base.isEmpty = IsEmpty;
    impl->base.deleteAllTemplateData = DeleteAllTemplateData;
    return &impl->base;
}

void DeleteTemplateCache(TemplateCache **cache)
{
    LOG_DEBUG("delete TemplateCache");
    if (cache == NULL || *cache == NULL) {
        LOG_ERROR("cache is NULL, nothing to delete");
        return;
    }

    TemplateCacheImpl *impl = (TemplateCacheImpl *)(*cache);
    ClearTemplateItemList(impl);

    FreeAndSetNull((void **)&(impl));
    *cache = NULL;
}
