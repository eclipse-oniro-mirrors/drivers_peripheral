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

#include <gtest/gtest.h>

#include "template_cache.h"
#include "c_array.h"
#include "common_define.h"

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

class TemplateCacheTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp()
    {
        cache_ = NewTemplateCache();
    }
    void TearDown()
    {
        if (cache_ != nullptr) {
            DeleteTemplateCache(&cache_);
        }
    }
    TemplateCache *cache_ = nullptr;
};

/**
 * @tc.name: TemplateCacheNew_001
 * @tc.desc: verify NewTemplateCache returns non-null
 * @tc.type: FUNC
 */
HWTEST_F(TemplateCacheTest, TemplateCacheNew_001, TestSize.Level0)
{
    EXPECT_NE(cache_, nullptr);
}

/**
 * @tc.name: TemplateCacheIsEmpty_001
 * @tc.desc: verify new cache is empty
 * @tc.type: FUNC
 */
HWTEST_F(TemplateCacheTest, TemplateCacheIsEmpty_001, TestSize.Level0)
{
    ASSERT_NE(cache_, nullptr);
    EXPECT_TRUE(cache_->isEmpty(cache_));
}

/**
 * @tc.name: TemplateCacheAddAndGet_001
 * @tc.desc: verify addTemplateDataByCopy and getTemplateData roundtrip
 * @tc.type: FUNC
 */
HWTEST_F(TemplateCacheTest, TemplateCacheAddAndGet_001, TestSize.Level0)
{
    ASSERT_NE(cache_, nullptr);
    uint8_t data[] = {0x01, 0x02, 0x03, 0x04};
    Uint8Array dataArr = {};
    InitUint8ArrayWithData(&dataArr, data, sizeof(data));
    EXPECT_EQ(cache_->addTemplateDataByCopy(cache_, 1, 100, dataArr), RESULT_SUCCESS);
    EXPECT_FALSE(cache_->isEmpty(cache_));

    uint8_t outData[4] = {0};
    Uint8Array outArr = {};
    InitUint8ArrayWithData(&outArr, outData, sizeof(outData));
    EXPECT_EQ(cache_->getTemplateData(cache_, 1, 100, &outArr), RESULT_SUCCESS);
    EXPECT_EQ(memcmp(outData, data, sizeof(data)), 0);
    ClearUint8Array(&dataArr);
    ClearUint8Array(&outArr);
}

/**
 * @tc.name: TemplateCacheGetTemplateIds_001
 * @tc.desc: verify getTemplateIds returns correct list
 * @tc.type: FUNC
 */
HWTEST_F(TemplateCacheTest, TemplateCacheGetTemplateIds_001, TestSize.Level0)
{
    ASSERT_NE(cache_, nullptr);
    uint8_t data[] = {0xAA};
    Uint8Array dataArr = {};
    InitUint8ArrayWithData(&dataArr, data, sizeof(data));
    cache_->addTemplateDataByCopy(cache_, 1, 100, dataArr);
    cache_->addTemplateDataByCopy(cache_, 2, 200, dataArr);

    uint64_t ids[10] = {0};
    Uint64Array idList = {};
    InitUint64ArrayWithData(&idList, ids, 10);
    EXPECT_EQ(cache_->getTemplateIds(cache_, &idList), RESULT_SUCCESS);
    EXPECT_GE(idList.contentSize, 2);
    ClearUint8Array(&dataArr);
    ClearUint64Array(&idList);
}

/**
 * @tc.name: TemplateCacheDeleteByDataId_001
 * @tc.desc: verify deleteTemplateData removes specific data
 * @tc.type: FUNC
 */
HWTEST_F(TemplateCacheTest, TemplateCacheDeleteByDataId_001, TestSize.Level0)
{
    ASSERT_NE(cache_, nullptr);
    uint8_t data[] = {0xBB};
    Uint8Array dataArr = {};
    InitUint8ArrayWithData(&dataArr, data, sizeof(data));
    cache_->addTemplateDataByCopy(cache_, 1, 100, dataArr);
    cache_->addTemplateDataByCopy(cache_, 1, 200, dataArr);
    EXPECT_EQ(cache_->deleteTemplateData(cache_, 1, 100), RESULT_SUCCESS);

    uint8_t outData[1] = {0};
    Uint8Array outArr = {};
    InitUint8ArrayWithData(&outArr, outData, 1);
    EXPECT_NE(cache_->getTemplateData(cache_, 1, 100, &outArr), RESULT_SUCCESS);
    EXPECT_EQ(cache_->getTemplateData(cache_, 1, 200, &outArr), RESULT_SUCCESS);
    ClearUint8Array(&dataArr);
    ClearUint8Array(&outArr);
}

/**
 * @tc.name: TemplateCacheDeleteByTemplateId_001
 * @tc.desc: verify deleteTemplateDataByTemplateId removes all data for a template
 * @tc.type: FUNC
 */
HWTEST_F(TemplateCacheTest, TemplateCacheDeleteByTemplateId_001, TestSize.Level0)
{
    ASSERT_NE(cache_, nullptr);
    uint8_t data[] = {0xCC};
    Uint8Array dataArr = {};
    InitUint8ArrayWithData(&dataArr, data, sizeof(data));
    cache_->addTemplateDataByCopy(cache_, 1, 100, dataArr);
    cache_->addTemplateDataByCopy(cache_, 1, 200, dataArr);
    EXPECT_EQ(cache_->deleteTemplateDataByTemplateId(cache_, 1), RESULT_SUCCESS);

    uint8_t outData[1] = {0};
    Uint8Array outArr = {};
    InitUint8ArrayWithData(&outArr, outData, 1);
    EXPECT_NE(cache_->getTemplateData(cache_, 1, 100, &outArr), RESULT_SUCCESS);
    EXPECT_NE(cache_->getTemplateData(cache_, 1, 200, &outArr), RESULT_SUCCESS);
    ClearUint8Array(&dataArr);
    ClearUint8Array(&outArr);
}

/**
 * @tc.name: TemplateCacheDeleteAll_001
 * @tc.desc: verify deleteAllTemplateData empties the cache
 * @tc.type: FUNC
 */
HWTEST_F(TemplateCacheTest, TemplateCacheDeleteAll_001, TestSize.Level0)
{
    ASSERT_NE(cache_, nullptr);
    uint8_t data[] = {0xDD};
    Uint8Array dataArr = {};
    InitUint8ArrayWithData(&dataArr, data, sizeof(data));
    cache_->addTemplateDataByCopy(cache_, 1, 100, dataArr);
    cache_->addTemplateDataByCopy(cache_, 2, 200, dataArr);
    EXPECT_FALSE(cache_->isEmpty(cache_));
    EXPECT_EQ(cache_->deleteAllTemplateData(cache_), RESULT_SUCCESS);
    EXPECT_TRUE(cache_->isEmpty(cache_));
    ClearUint8Array(&dataArr);
}

/**
 * @tc.name: TemplateCacheGetTemplateDataIds_001
 * @tc.desc: verify getTemplateDataIds returns data IDs for a template
 * @tc.type: FUNC
 */
HWTEST_F(TemplateCacheTest, TemplateCacheGetTemplateDataIds_001, TestSize.Level0)
{
    ASSERT_NE(cache_, nullptr);
    uint8_t data[] = {0xEE};
    Uint8Array dataArr = {};
    InitUint8ArrayWithData(&dataArr, data, sizeof(data));
    cache_->addTemplateDataByCopy(cache_, 1, 100, dataArr);
    cache_->addTemplateDataByCopy(cache_, 1, 200, dataArr);

    uint64_t dataIds[10] = {0};
    Uint64Array dataIdList = {};
    InitUint64ArrayWithData(&dataIdList, dataIds, 10);
    EXPECT_EQ(cache_->getTemplateDataIds(cache_, 1, &dataIdList), RESULT_SUCCESS);
    EXPECT_GE(dataIdList.contentSize, 2);
    ClearUint8Array(&dataArr);
    ClearUint64Array(&dataIdList);
}

/**
 * @tc.name: TemplateCacheUpdateByCopy_001
 * @tc.desc: verify updateTemplateDataByCopy replaces existing data
 * @tc.type: FUNC
 */
HWTEST_F(TemplateCacheTest, TemplateCacheUpdateByCopy_001, TestSize.Level0)
{
    ASSERT_NE(cache_, nullptr);
    uint8_t data1[] = {0x01, 0x02};
    Uint8Array dataArr1 = {};
    InitUint8ArrayWithData(&dataArr1, data1, sizeof(data1));
    cache_->addTemplateDataByCopy(cache_, 1, 100, dataArr1);

    uint8_t data2[] = {0x03, 0x04, 0x05};
    Uint8Array dataArr2 = {};
    InitUint8ArrayWithData(&dataArr2, data2, sizeof(data2));
    EXPECT_EQ(cache_->updateTemplateDataByCopy(cache_, 1, 100, dataArr2), RESULT_SUCCESS);

    uint8_t outData[3] = {0};
    Uint8Array outArr = {};
    InitUint8ArrayWithData(&outArr, outData, sizeof(outData));
    EXPECT_EQ(cache_->getTemplateData(cache_, 1, 100, &outArr), RESULT_SUCCESS);
    EXPECT_EQ(memcmp(outData, data2, sizeof(data2)), 0);
    ClearUint8Array(&dataArr1);
    ClearUint8Array(&dataArr2);
    ClearUint8Array(&outArr);
}
} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
