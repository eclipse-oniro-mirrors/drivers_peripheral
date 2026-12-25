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
#include <securec.h>

#include "data_parcel.h"
#include "data_parcel_object.h"
#include "mock_adaptor_memory.h"

namespace OHOS {
namespace HDI {
namespace UserAuth {

using OHOS::UserIam::UserAuth::MockMemMgr;
using namespace testing;
using namespace testing::ext;

class DataParcelBaseTest : public testing::Test {
public:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}

    void SetUp() override
    {
        mockMemMgr_ = std::make_unique<MockMemMgr>();
    }

    void TearDown() override
    {
        mockMemMgr_.reset();
    }

protected:
    std::unique_ptr<MockMemMgr> mockMemMgr_;

    static constexpr size_t BUF_SIZE = 4096;
    uint8_t buffer_[BUF_SIZE];

    void ResetWriteParcel(DataParcel *parcel)
    {
        DataParcelInit(parcel, buffer_, BUF_SIZE);
    }

    void ResetReadParcel(DataParcel *parcel)
    {
        DataParcelInit(parcel, buffer_, BUF_SIZE);
    }
};

/**
 * @tc.name: DataParcelInit_Normal
 * @tc.desc: verify DataParcelInit normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelInit_Normal, TestSize.Level0)
{
    DataParcel parcel = {};
    DataParcelInit(&parcel, buffer_, BUF_SIZE);
    EXPECT_EQ(parcel.bufferBase, buffer_);
    EXPECT_EQ(parcel.bufferCur, buffer_);
    EXPECT_EQ(parcel.bufferLeft, BUF_SIZE);
}

/**
 * @tc.name: DataParcelInit_NullParcel
 * @tc.desc: verify DataParcelInit with null parcel, should not crash
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelInit_NullParcel, TestSize.Level0)
{
    DataParcelInit(nullptr, buffer_, BUF_SIZE);
    // Should not crash
}

/**
 * @tc.name: DataParcelInit_NullBuffer
 * @tc.desc: verify DataParcelInit with null buffer, result should be null base
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelInit_NullBuffer, TestSize.Level0)
{
    DataParcel parcel = {};
    DataParcelInit(&parcel, nullptr, BUF_SIZE);
    EXPECT_EQ(parcel.bufferBase, nullptr);
}

/**
 * @tc.name: DataParcelInit_ZeroSize
 * @tc.desc: verify DataParcelInit with zero buffer size, result should be null base
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelInit_ZeroSize, TestSize.Level0)
{
    DataParcel parcel = {};
    DataParcelInit(&parcel, buffer_, 0);
    EXPECT_EQ(parcel.bufferBase, nullptr);
}

/**
 * @tc.name: DataParcelInit_TooLargeSize
 * @tc.desc: verify DataParcelInit with size exceeding max limit, result should be null base
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelInit_TooLargeSize, TestSize.Level0)
{
    DataParcel parcel = {};
    DataParcelInit(&parcel, buffer_, DATA_PARCEL_MAX_BUF_SIZE + 1);
    EXPECT_EQ(parcel.bufferBase, nullptr);
}

// ==================== Int32 tests ====================

/**
 * @tc.name: DataParcelWriteReadInt32_Normal
 * @tc.desc: verify Int32 write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadInt32_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    int32_t val = -12345;
    EXPECT_TRUE(DataParcelWriteInt32(&w, val));

    DataParcel r;
    ResetReadParcel(&r);
    int32_t out = 0;
    EXPECT_TRUE(DataParcelReadInt32(&r, &out));
    EXPECT_EQ(out, val);
}

/**
 * @tc.name: DataParcelWriteInt32_NullParcel
 * @tc.desc: verify DataParcelWriteInt32 with null parcel, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteInt32_NullParcel, TestSize.Level0)
{
    EXPECT_FALSE(DataParcelWriteInt32(nullptr, 0));
}

/**
 * @tc.name: DataParcelReadInt32_NullParcel
 * @tc.desc: verify DataParcelReadInt32 with null parcel, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelReadInt32_NullParcel, TestSize.Level0)
{
    int32_t out = 0;
    EXPECT_FALSE(DataParcelReadInt32(nullptr, &out));
}

/**
 * @tc.name: DataParcelReadInt32_NullValue
 * @tc.desc: verify DataParcelReadInt32 with null value pointer, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelReadInt32_NullValue, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    EXPECT_TRUE(DataParcelWriteInt32(&w, 0));
    EXPECT_FALSE(DataParcelReadInt32(&w, nullptr));
}

/**
 * @tc.name: DataParcelWriteInt32_Overflow
 * @tc.desc: verify DataParcelWriteInt32 returns false when buffer is full
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteInt32_Overflow, TestSize.Level0)
{
    uint8_t smallBuf[4];
    DataParcel w;
    DataParcelInit(&w, smallBuf, sizeof(smallBuf));
    EXPECT_TRUE(DataParcelWriteInt32(&w, 1));
    EXPECT_FALSE(DataParcelWriteInt32(&w, 2));
}

// ==================== Int64 tests ====================

/**
 * @tc.name: DataParcelWriteReadInt64_Normal
 * @tc.desc: verify Int64 write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadInt64_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    int64_t val = -9876543210LL;
    EXPECT_TRUE(DataParcelWriteInt64(&w, val));

    DataParcel r;
    ResetReadParcel(&r);
    int64_t out = 0;
    EXPECT_TRUE(DataParcelReadInt64(&r, &out));
    EXPECT_EQ(out, val);
}

/**
 * @tc.name: DataParcelWriteInt64_NullParcel
 * @tc.desc: verify DataParcelWriteInt64 with null parcel, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteInt64_NullParcel, TestSize.Level0)
{
    EXPECT_FALSE(DataParcelWriteInt64(nullptr, 0));
}

/**
 * @tc.name: DataParcelReadInt64_NullValue
 * @tc.desc: verify DataParcelReadInt64 with null value pointer, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelReadInt64_NullValue, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    EXPECT_TRUE(DataParcelWriteInt64(&w, 0));
    EXPECT_FALSE(DataParcelReadInt64(&w, nullptr));
}

// ==================== Uint8 tests ====================

/**
 * @tc.name: DataParcelWriteReadUint8_Normal
 * @tc.desc: verify Uint8 write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadUint8_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    uint8_t val = 0xAB;
    EXPECT_TRUE(DataParcelWriteUint8(&w, val));

    DataParcel r;
    ResetReadParcel(&r);
    uint8_t out = 0;
    EXPECT_TRUE(DataParcelReadUint8(&r, &out));
    EXPECT_EQ(out, val);
}

/**
 * @tc.name: DataParcelWriteUint8_NullParcel
 * @tc.desc: verify DataParcelWriteUint8 with null parcel, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteUint8_NullParcel, TestSize.Level0)
{
    EXPECT_FALSE(DataParcelWriteUint8(nullptr, 0));
}

/**
 * @tc.name: DataParcelReadUint8_NullValue
 * @tc.desc: verify DataParcelReadUint8 with null value pointer, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelReadUint8_NullValue, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    EXPECT_TRUE(DataParcelWriteUint8(&w, 0));
    EXPECT_FALSE(DataParcelReadUint8(&w, nullptr));
}

// ==================== Uint16 tests ====================

/**
 * @tc.name: DataParcelWriteReadUint16_Normal
 * @tc.desc: verify Uint16 write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadUint16_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    uint16_t val = 0x1234;
    EXPECT_TRUE(DataParcelWriteUint16(&w, val));

    DataParcel r;
    ResetReadParcel(&r);
    uint16_t out = 0;
    EXPECT_TRUE(DataParcelReadUint16(&r, &out));
    EXPECT_EQ(out, val);
}

/**
 * @tc.name: DataParcelWriteUint16_NullParcel
 * @tc.desc: verify DataParcelWriteUint16 with null parcel, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteUint16_NullParcel, TestSize.Level0)
{
    EXPECT_FALSE(DataParcelWriteUint16(nullptr, 0));
}

/**
 * @tc.name: DataParcelReadUint16_NullValue
 * @tc.desc: verify DataParcelReadUint16 with null value pointer, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelReadUint16_NullValue, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    EXPECT_TRUE(DataParcelWriteUint16(&w, 0));
    EXPECT_FALSE(DataParcelReadUint16(&w, nullptr));
}

// ==================== Uint32 tests ====================

/**
 * @tc.name: DataParcelWriteReadUint32_Normal
 * @tc.desc: verify Uint32 write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadUint32_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    uint32_t val = 0xDEADBEEF;
    EXPECT_TRUE(DataParcelWriteUint32(&w, val));

    DataParcel r;
    ResetReadParcel(&r);
    uint32_t out = 0;
    EXPECT_TRUE(DataParcelReadUint32(&r, &out));
    EXPECT_EQ(out, val);
}

/**
 * @tc.name: DataParcelWriteUint32_NullParcel
 * @tc.desc: verify DataParcelWriteUint32 with null parcel, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteUint32_NullParcel, TestSize.Level0)
{
    EXPECT_FALSE(DataParcelWriteUint32(nullptr, 0));
}

/**
 * @tc.name: DataParcelReadUint32_NullValue
 * @tc.desc: verify DataParcelReadUint32 with null value pointer, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelReadUint32_NullValue, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    EXPECT_TRUE(DataParcelWriteUint32(&w, 0));
    EXPECT_FALSE(DataParcelReadUint32(&w, nullptr));
}

// ==================== Uint64 tests ====================

/**
 * @tc.name: DataParcelWriteReadUint64_Normal
 * @tc.desc: verify Uint64 write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadUint64_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    uint64_t val = 0x123456789ABCDEF0ULL;
    EXPECT_TRUE(DataParcelWriteUint64(&w, val));

    DataParcel r;
    ResetReadParcel(&r);
    uint64_t out = 0;
    EXPECT_TRUE(DataParcelReadUint64(&r, &out));
    EXPECT_EQ(out, val);
}

/**
 * @tc.name: DataParcelWriteUint64_NullParcel
 * @tc.desc: verify DataParcelWriteUint64 with null parcel, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteUint64_NullParcel, TestSize.Level0)
{
    EXPECT_FALSE(DataParcelWriteUint64(nullptr, 0));
}

/**
 * @tc.name: DataParcelReadUint64_NullValue
 * @tc.desc: verify DataParcelReadUint64 with null value pointer, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelReadUint64_NullValue, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    EXPECT_TRUE(DataParcelWriteUint64(&w, 0));
    EXPECT_FALSE(DataParcelReadUint64(&w, nullptr));
}

// ==================== Float tests ====================

/**
 * @tc.name: DataParcelWriteReadFloat_Normal
 * @tc.desc: verify Float write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadFloat_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    float val = 3.14159f;
    EXPECT_TRUE(DataParcelWriteFloat(&w, val));

    DataParcel r;
    ResetReadParcel(&r);
    float out = 0.0f;
    EXPECT_TRUE(DataParcelReadFloat(&r, &out));
    EXPECT_FLOAT_EQ(out, val);
}

/**
 * @tc.name: DataParcelWriteFloat_NullParcel
 * @tc.desc: verify DataParcelWriteFloat with null parcel, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteFloat_NullParcel, TestSize.Level0)
{
    EXPECT_FALSE(DataParcelWriteFloat(nullptr, 0.0f));
}

/**
 * @tc.name: DataParcelReadFloat_NullValue
 * @tc.desc: verify DataParcelReadFloat with null value pointer, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelReadFloat_NullValue, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    EXPECT_TRUE(DataParcelWriteFloat(&w, 0.0f));
    EXPECT_FALSE(DataParcelReadFloat(&w, nullptr));
}

// ==================== Double tests ====================

/**
 * @tc.name: DataParcelWriteReadDouble_Normal
 * @tc.desc: verify Double write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadDouble_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    double val = 2.718281828459045;
    EXPECT_TRUE(DataParcelWriteDouble(&w, val));

    DataParcel r;
    ResetReadParcel(&r);
    double out = 0.0;
    EXPECT_TRUE(DataParcelReadDouble(&r, &out));
    EXPECT_DOUBLE_EQ(out, val);
}

/**
 * @tc.name: DataParcelWriteDouble_NullParcel
 * @tc.desc: verify DataParcelWriteDouble with null parcel, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteDouble_NullParcel, TestSize.Level0)
{
    EXPECT_FALSE(DataParcelWriteDouble(nullptr, 0.0));
}

/**
 * @tc.name: DataParcelReadDouble_NullValue
 * @tc.desc: verify DataParcelReadDouble with null value pointer, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelReadDouble_NullValue, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    EXPECT_TRUE(DataParcelWriteDouble(&w, 0.0));
    EXPECT_FALSE(DataParcelReadDouble(&w, nullptr));
}

// ==================== Bool tests ====================

/**
 * @tc.name: DataParcelWriteReadBool_True
 * @tc.desc: verify Bool write and read with true value
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadBool_True, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    EXPECT_TRUE(DataParcelWriteBool(&w, true));

    DataParcel r;
    ResetReadParcel(&r);
    bool out = false;
    EXPECT_TRUE(DataParcelReadBool(&r, &out));
    EXPECT_TRUE(out);
}

/**
 * @tc.name: DataParcelWriteReadBool_False
 * @tc.desc: verify Bool write and read with false value
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadBool_False, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    EXPECT_TRUE(DataParcelWriteBool(&w, false));

    DataParcel r;
    ResetReadParcel(&r);
    bool out = true;
    EXPECT_TRUE(DataParcelReadBool(&r, &out));
    EXPECT_FALSE(out);
}

/**
 * @tc.name: DataParcelWriteBool_NullParcel
 * @tc.desc: verify DataParcelWriteBool with null parcel, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteBool_NullParcel, TestSize.Level0)
{
    EXPECT_FALSE(DataParcelWriteBool(nullptr, true));
}

/**
 * @tc.name: DataParcelReadBool_NullValue
 * @tc.desc: verify DataParcelReadBool with null value pointer, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelReadBool_NullValue, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    EXPECT_TRUE(DataParcelWriteBool(&w, true));
    EXPECT_FALSE(DataParcelReadBool(&w, nullptr));
}

// ==================== Int8/Int16 tests ====================

/**
 * @tc.name: DataParcelWriteReadInt8_Normal
 * @tc.desc: verify Int8 write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadInt8_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    int8_t val = -42;
    EXPECT_TRUE(DataParcelWriteInt8(&w, val));

    DataParcel r;
    ResetReadParcel(&r);
    int8_t out = 0;
    EXPECT_TRUE(DataParcelReadInt8(&r, &out));
    EXPECT_EQ(out, val);
}

/**
 * @tc.name: DataParcelWriteInt8_NullParcel
 * @tc.desc: verify DataParcelWriteInt8 with null parcel, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteInt8_NullParcel, TestSize.Level0)
{
    EXPECT_FALSE(DataParcelWriteInt8(nullptr, 0));
}

/**
 * @tc.name: DataParcelReadInt8_NullValue
 * @tc.desc: verify DataParcelReadInt8 with null value pointer, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelReadInt8_NullValue, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    EXPECT_TRUE(DataParcelWriteInt8(&w, 0));
    EXPECT_FALSE(DataParcelReadInt8(&w, nullptr));
}

/**
 * @tc.name: DataParcelWriteReadInt16_Normal
 * @tc.desc: verify Int16 write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadInt16_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    int16_t val = -1234;
    EXPECT_TRUE(DataParcelWriteInt16(&w, val));

    DataParcel r;
    ResetReadParcel(&r);
    int16_t out = 0;
    EXPECT_TRUE(DataParcelReadInt16(&r, &out));
    EXPECT_EQ(out, val);
}

/**
 * @tc.name: DataParcelWriteInt16_NullParcel
 * @tc.desc: verify DataParcelWriteInt16 with null parcel, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteInt16_NullParcel, TestSize.Level0)
{
    EXPECT_FALSE(DataParcelWriteInt16(nullptr, 0));
}

/**
 * @tc.name: DataParcelReadInt16_NullValue
 * @tc.desc: verify DataParcelReadInt16 with null value pointer, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelReadInt16_NullValue, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    EXPECT_TRUE(DataParcelWriteInt16(&w, 0));
    EXPECT_FALSE(DataParcelReadInt16(&w, nullptr));
}

// ==================== String tests ====================

/**
 * @tc.name: DataParcelWriteReadString_Normal
 * @tc.desc: verify String write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadString_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    const char *str = "Hello, World!";
    EXPECT_TRUE(DataParcelWriteString(&w, str));

    DataParcel r;
    ResetReadParcel(&r);
    size_t len = 0;
    const char *out = DataParcelReadString(&r, &len);
    ASSERT_NE(out, nullptr);
    EXPECT_EQ(len, strlen(str));
    EXPECT_STREQ(out, str);
}

/**
 * @tc.name: DataParcelWriteReadString_Empty
 * @tc.desc: verify String write and read with empty string
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadString_Empty, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    const char *str = "";
    EXPECT_TRUE(DataParcelWriteString(&w, str));

    DataParcel r;
    ResetReadParcel(&r);
    size_t len = 0;
    const char *out = DataParcelReadString(&r, &len);
    ASSERT_NE(out, nullptr);
    EXPECT_EQ(len, 0U);
    EXPECT_STREQ(out, "");
}

/**
 * @tc.name: DataParcelWriteString_NullParcel
 * @tc.desc: verify DataParcelWriteString with null parcel, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteString_NullParcel, TestSize.Level0)
{
    EXPECT_FALSE(DataParcelWriteString(nullptr, "test"));
}

/**
 * @tc.name: DataParcelWriteString_NullValue
 * @tc.desc: verify DataParcelWriteString with null string value, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteString_NullValue, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    EXPECT_FALSE(DataParcelWriteString(&w, nullptr));
}

/**
 * @tc.name: DataParcelReadString_NullParcel
 * @tc.desc: verify DataParcelReadString with null parcel, should return nullptr
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelReadString_NullParcel, TestSize.Level0)
{
    size_t len = 0;
    EXPECT_EQ(DataParcelReadString(nullptr, &len), nullptr);
}

/**
 * @tc.name: DataParcelReadString_LenNull
 * @tc.desc: verify DataParcelReadString with null len pointer, should still return valid pointer
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelReadString_LenNull, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    EXPECT_TRUE(DataParcelWriteString(&w, "test"));

    DataParcel r;
    ResetReadParcel(&r);
    const char *out = DataParcelReadString(&r, nullptr);
    ASSERT_NE(out, nullptr);
    EXPECT_STREQ(out, "test");
}

// ==================== RawData tests ====================

/**
 * @tc.name: DataParcelWriteReadRawData_Normal
 * @tc.desc: verify RawData write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadRawData_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    uint8_t data[] = {0x01, 0x02, 0x03, 0x04, 0x05};
    EXPECT_TRUE(DataParcelWriteRawData(&w, data, sizeof(data)));

    DataParcel r;
    ResetReadParcel(&r);
    const void *out = DataParcelReadRawData(&r, sizeof(data));
    ASSERT_NE(out, nullptr);
    EXPECT_EQ(memcmp(out, data, sizeof(data)), 0);
}

/**
 * @tc.name: DataParcelWriteRawData_NullParcel
 * @tc.desc: verify DataParcelWriteRawData with null parcel, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteRawData_NullParcel, TestSize.Level0)
{
    uint8_t data = 0;
    EXPECT_FALSE(DataParcelWriteRawData(nullptr, &data, 1));
}

/**
 * @tc.name: DataParcelWriteRawData_NullData
 * @tc.desc: verify DataParcelWriteRawData with null data, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteRawData_NullData, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    EXPECT_FALSE(DataParcelWriteRawData(&w, nullptr, 1));
}

/**
 * @tc.name: DataParcelWriteRawData_ZeroSize
 * @tc.desc: verify DataParcelWriteRawData with zero size, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteRawData_ZeroSize, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    uint8_t data = 0;
    EXPECT_FALSE(DataParcelWriteRawData(&w, &data, 0));
}

/**
 * @tc.name: DataParcelReadRawData_NullParcel
 * @tc.desc: verify DataParcelReadRawData with null parcel, should return nullptr
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelReadRawData_NullParcel, TestSize.Level0)
{
    EXPECT_EQ(DataParcelReadRawData(nullptr, 1), nullptr);
}

/**
 * @tc.name: DataParcelReadRawData_ZeroSize
 * @tc.desc: verify DataParcelReadRawData with zero size, should return nullptr
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelReadRawData_ZeroSize, TestSize.Level0)
{
    EXPECT_EQ(DataParcelReadRawData(nullptr, 0), nullptr);
}

/**
 * @tc.name: DataParcelReadRawData_SizeMismatch
 * @tc.desc: verify DataParcelReadRawData with mismatched size, should return nullptr
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelReadRawData_SizeMismatch, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    uint8_t data[] = {0x01, 0x02};
    EXPECT_TRUE(DataParcelWriteRawData(&w, data, sizeof(data)));

    DataParcel r;
    ResetReadParcel(&r);
    EXPECT_EQ(DataParcelReadRawData(&r, sizeof(data) + 1), nullptr);
}

// ==================== Vector tests ====================

/**
 * @tc.name: DataParcelWriteReadInt8Vector_Normal
 * @tc.desc: verify Int8 vector write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadInt8Vector_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    int8_t vec[] = {1, -2, 3, -4};
    EXPECT_TRUE(DataParcelWriteInt8Vector(&w, vec, sizeof(vec) / sizeof(vec[0])));

    DataParcel r;
    ResetReadParcel(&r);
    size_t size = 0;
    const int8_t *out = DataParcelReadInt8Vector(&r, &size);
    ASSERT_NE(out, nullptr);
    EXPECT_EQ(size, 4U);
    EXPECT_EQ(memcmp(out, vec, sizeof(vec)), 0);
}

/**
 * @tc.name: DataParcelWriteReadInt16Vector_Normal
 * @tc.desc: verify Int16 vector write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadInt16Vector_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    int16_t vec[] = {100, -200, 300};
    EXPECT_TRUE(DataParcelWriteInt16Vector(&w, vec, sizeof(vec) / sizeof(vec[0])));

    DataParcel r;
    ResetReadParcel(&r);
    size_t size = 0;
    const int16_t *out = DataParcelReadInt16Vector(&r, &size);
    ASSERT_NE(out, nullptr);
    EXPECT_EQ(size, 3U);
    EXPECT_EQ(memcmp(out, vec, sizeof(vec)), 0);
}

/**
 * @tc.name: DataParcelWriteReadInt32Vector_Normal
 * @tc.desc: verify Int32 vector write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadInt32Vector_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    int32_t vec[] = {1000, -2000, 3000, 4000};
    EXPECT_TRUE(DataParcelWriteInt32Vector(&w, vec, sizeof(vec) / sizeof(vec[0])));

    DataParcel r;
    ResetReadParcel(&r);
    size_t size = 0;
    const int32_t *out = DataParcelReadInt32Vector(&r, &size);
    ASSERT_NE(out, nullptr);
    EXPECT_EQ(size, 4U);
    EXPECT_EQ(memcmp(out, vec, sizeof(vec)), 0);
}

/**
 * @tc.name: DataParcelWriteReadInt64Vector_Normal
 * @tc.desc: verify Int64 vector write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadInt64Vector_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    int64_t vec[] = {100000LL, -200000LL};
    EXPECT_TRUE(DataParcelWriteInt64Vector(&w, vec, sizeof(vec) / sizeof(vec[0])));

    DataParcel r;
    ResetReadParcel(&r);
    size_t size = 0;
    const int64_t *out = DataParcelReadInt64Vector(&r, &size);
    ASSERT_NE(out, nullptr);
    EXPECT_EQ(size, 2U);
    EXPECT_EQ(memcmp(out, vec, sizeof(vec)), 0);
}

/**
 * @tc.name: DataParcelWriteReadUint8Vector_Normal
 * @tc.desc: verify Uint8 vector write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadUint8Vector_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    uint8_t vec[] = {0xAA, 0xBB, 0xCC};
    EXPECT_TRUE(DataParcelWriteUint8Vector(&w, vec, sizeof(vec) / sizeof(vec[0])));

    DataParcel r;
    ResetReadParcel(&r);
    size_t size = 0;
    const uint8_t *out = DataParcelReadUint8Vector(&r, &size);
    ASSERT_NE(out, nullptr);
    EXPECT_EQ(size, 3U);
    EXPECT_EQ(memcmp(out, vec, sizeof(vec)), 0);
}

/**
 * @tc.name: DataParcelWriteReadUint16Vector_Normal
 * @tc.desc: verify Uint16 vector write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadUint16Vector_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    uint16_t vec[] = {0x1234, 0x5678};
    EXPECT_TRUE(DataParcelWriteUint16Vector(&w, vec, sizeof(vec) / sizeof(vec[0])));

    DataParcel r;
    ResetReadParcel(&r);
    size_t size = 0;
    const uint16_t *out = DataParcelReadUint16Vector(&r, &size);
    ASSERT_NE(out, nullptr);
    EXPECT_EQ(size, 2U);
    EXPECT_EQ(memcmp(out, vec, sizeof(vec)), 0);
}

/**
 * @tc.name: DataParcelWriteReadUint32Vector_Normal
 * @tc.desc: verify Uint32 vector write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadUint32Vector_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    uint32_t vec[] = {0x11111111, 0x22222222};
    EXPECT_TRUE(DataParcelWriteUint32Vector(&w, vec, sizeof(vec) / sizeof(vec[0])));

    DataParcel r;
    ResetReadParcel(&r);
    size_t size = 0;
    const uint32_t *out = DataParcelReadUint32Vector(&r, &size);
    ASSERT_NE(out, nullptr);
    EXPECT_EQ(size, 2U);
    EXPECT_EQ(memcmp(out, vec, sizeof(vec)), 0);
}

/**
 * @tc.name: DataParcelWriteReadUint64Vector_Normal
 * @tc.desc: verify Uint64 vector write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadUint64Vector_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    uint64_t vec[] = {0x1111111122222222ULL, 0x3333333344444444ULL};
    EXPECT_TRUE(DataParcelWriteUint64Vector(&w, vec, sizeof(vec) / sizeof(vec[0])));

    DataParcel r;
    ResetReadParcel(&r);
    size_t size = 0;
    const uint64_t *out = DataParcelReadUint64Vector(&r, &size);
    ASSERT_NE(out, nullptr);
    EXPECT_EQ(size, 2U);
    EXPECT_EQ(memcmp(out, vec, sizeof(vec)), 0);
}

/**
 * @tc.name: DataParcelWriteReadFloatVector_Normal
 * @tc.desc: verify Float vector write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadFloatVector_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    float vec[] = {1.1f, 2.2f, 3.3f};
    EXPECT_TRUE(DataParcelWriteFloatVector(&w, vec, sizeof(vec) / sizeof(vec[0])));

    DataParcel r;
    ResetReadParcel(&r);
    size_t size = 0;
    const float *out = DataParcelReadFloatVector(&r, &size);
    ASSERT_NE(out, nullptr);
    EXPECT_EQ(size, 3U);
    EXPECT_EQ(memcmp(out, vec, sizeof(vec)), 0);
}

/**
 * @tc.name: DataParcelWriteReadDoubleVector_Normal
 * @tc.desc: verify Double vector write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteReadDoubleVector_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    double vec[] = {1.1, 2.2};
    EXPECT_TRUE(DataParcelWriteDoubleVector(&w, vec, sizeof(vec) / sizeof(vec[0])));

    DataParcel r;
    ResetReadParcel(&r);
    size_t size = 0;
    const double *out = DataParcelReadDoubleVector(&r, &size);
    ASSERT_NE(out, nullptr);
    EXPECT_EQ(size, 2U);
    EXPECT_EQ(memcmp(out, vec, sizeof(vec)), 0);
}

/**
 * @tc.name: DataParcelWriteVector_NullParams
 * @tc.desc: verify vector write functions with null params, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelWriteVector_NullParams, TestSize.Level0)
{
    int32_t vec[] = {1, 2, 3};
    EXPECT_FALSE(DataParcelWriteInt32Vector(nullptr, vec, 3));
    EXPECT_FALSE(DataParcelWriteInt32Vector(nullptr, nullptr, 3));
    EXPECT_FALSE(DataParcelWriteInt32Vector(nullptr, vec, 0));
}

/**
 * @tc.name: DataParcelReadVector_NullParams
 * @tc.desc: verify vector read functions with null params, should return nullptr
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelReadVector_NullParams, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    int32_t vec[] = {1, 2, 3};
    EXPECT_TRUE(DataParcelWriteInt32Vector(&w, vec, 3));

    size_t size = 0;
    EXPECT_EQ(DataParcelReadInt32Vector(nullptr, &size), nullptr);
    EXPECT_EQ(DataParcelReadInt32Vector(&w, nullptr), nullptr);
}

// ==================== Combined write/read tests ====================

/**
 * @tc.name: DataParcelCombinedWriteRead
 * @tc.desc: verify combined multi-type write and read operations
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelCombinedWriteRead, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    EXPECT_TRUE(DataParcelWriteInt32(&w, -100));
    EXPECT_TRUE(DataParcelWriteUint64(&w, 0xFFFFFFFFFFFFFFFFULL));
    EXPECT_TRUE(DataParcelWriteBool(&w, true));
    EXPECT_TRUE(DataParcelWriteFloat(&w, 1.5f));
    EXPECT_TRUE(DataParcelWriteDouble(&w, 2.5));
    EXPECT_TRUE(DataParcelWriteString(&w, "combined"));

    DataParcel r;
    ResetReadParcel(&r);
    int32_t i32 = 0;
    uint64_t u64 = 0;
    bool b = false;
    float f = 0.0f;
    double d = 0.0;
    size_t len = 0;
    EXPECT_TRUE(DataParcelReadInt32(&r, &i32));
    EXPECT_TRUE(DataParcelReadUint64(&r, &u64));
    EXPECT_TRUE(DataParcelReadBool(&r, &b));
    EXPECT_TRUE(DataParcelReadFloat(&r, &f));
    EXPECT_TRUE(DataParcelReadDouble(&r, &d));
    const char *str = DataParcelReadString(&r, &len);

    EXPECT_EQ(i32, -100);
    EXPECT_EQ(u64, 0xFFFFFFFFFFFFFFFFULL);
    EXPECT_TRUE(b);
    EXPECT_FLOAT_EQ(f, 1.5f);
    EXPECT_DOUBLE_EQ(d, 2.5);
    EXPECT_STREQ(str, "combined");
}

/**
 * @tc.name: DataParcelOverflow_CannotReadBeyond
 * @tc.desc: verify overflow protection when buffer has no more space, read and write should fail
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelBaseTest, DataParcelOverflow_CannotReadBeyond, TestSize.Level0)
{
    uint8_t smallBuf[8];
    DataParcel w;
    DataParcelInit(&w, smallBuf, sizeof(smallBuf));
    EXPECT_TRUE(DataParcelWriteInt32(&w, 1));
    EXPECT_TRUE(DataParcelWriteInt32(&w, 2));
    EXPECT_FALSE(DataParcelWriteInt32(&w, 3));

    DataParcel r;
    DataParcelInit(&r, smallBuf, sizeof(smallBuf));
    int32_t v1 = 0, v2 = 0, v3 = 0;
    EXPECT_TRUE(DataParcelReadInt32(&r, &v1));
    EXPECT_TRUE(DataParcelReadInt32(&r, &v2));
    EXPECT_FALSE(DataParcelReadInt32(&r, &v3));
    EXPECT_EQ(v1, 1);
    EXPECT_EQ(v2, 2);
}

// ==================== DataParcelObject tests ====================

// Forward declaration for the overload not exposed in data_parcel_object.h

class DataParcelObjectTest : public testing::Test {
public:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}

    void SetUp() override
    {
        mockMemMgr_ = std::make_unique<MockMemMgr>();
    }

    void TearDown() override
    {
        mockMemMgr_.reset();
    }

protected:
    std::unique_ptr<MockMemMgr> mockMemMgr_;
    static constexpr size_t BUF_SIZE = 8192;
    uint8_t buffer_[BUF_SIZE];

    void ResetWriteParcel(DataParcel *parcel)
    {
        DataParcelInit(parcel, buffer_, BUF_SIZE);
    }

    void ResetReadParcel(DataParcel *parcel)
    {
        DataParcelInit(parcel, buffer_, BUF_SIZE);
    }
};

// --- AssociateId ---

/**
 * @tc.name: DataParcelWriteReadAssociateId_Normal
 * @tc.desc: verify AssociateId write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelObjectTest, DataParcelWriteReadAssociateId_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    AssociateId id = {};
    id.contextId = 0x123456789ABCDEF0ULL;
    EXPECT_TRUE(DataParcelWriteAssociateId(&w, &id));

    DataParcel r;
    ResetReadParcel(&r);
    AssociateId out = {};
    EXPECT_TRUE(DataParcelReadAssociateId(&r, &out));
    EXPECT_EQ(out.contextId, id.contextId);
}

/**
 * @tc.name: DataParcelWriteAssociateId_Null
 * @tc.desc: verify DataParcelWriteAssociateId with null params, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelObjectTest, DataParcelWriteAssociateId_Null, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    AssociateId id = {};
    EXPECT_FALSE(DataParcelWriteAssociateId(nullptr, &id));
    EXPECT_FALSE(DataParcelWriteAssociateId(&w, nullptr));
}

/**
 * @tc.name: DataParcelReadAssociateId_Null
 * @tc.desc: verify DataParcelReadAssociateId with null params, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelObjectTest, DataParcelReadAssociateId_Null, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    AssociateId id = {};
    EXPECT_TRUE(DataParcelWriteAssociateId(&w, &id));

    DataParcel r;
    ResetReadParcel(&r);
    EXPECT_FALSE(DataParcelReadAssociateId(nullptr, &id));
    EXPECT_FALSE(DataParcelReadAssociateId(&r, nullptr));
}

// --- Uint64Array ---

/**
 * @tc.name: DataParcelWriteReadUint64Array_Normal
 * @tc.desc: verify Uint64Array write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelObjectTest, DataParcelWriteReadUint64Array_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    Uint64Array arr = {};
    uint64_t data[] = {1ULL, 2ULL, 3ULL};
    arr.len = 3;
    arr.data = data;
    EXPECT_TRUE(DataParcelWriteUint64Array(&w, &arr));

    DataParcel r;
    ResetReadParcel(&r);
    Uint64Array out = {};
    EXPECT_TRUE(DataParcelReadUint64Array(&r, &out));
    EXPECT_EQ(out.len, 3U);
    ASSERT_NE(out.data, nullptr);
    EXPECT_EQ(out.data[0], 1ULL);
    EXPECT_EQ(out.data[1], 2ULL);
    EXPECT_EQ(out.data[2], 3ULL);
    Free(out.data);
}

/**
 * @tc.name: DataParcelWriteReadUint64Array_Empty
 * @tc.desc: verify Uint64Array write and read with empty array
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelObjectTest, DataParcelWriteReadUint64Array_Empty, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    Uint64Array arr = {};
    arr.len = 0;
    arr.data = nullptr;
    EXPECT_TRUE(DataParcelWriteUint64Array(&w, &arr));

    DataParcel r;
    ResetReadParcel(&r);
    Uint64Array out = {};
    EXPECT_TRUE(DataParcelReadUint64Array(&r, &out));
    EXPECT_EQ(out.len, 0U);
    EXPECT_EQ(out.data, nullptr);
}

/**
 * @tc.name: DataParcelWriteUint64Array_Null
 * @tc.desc: verify DataParcelWriteUint64Array with null params, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelObjectTest, DataParcelWriteUint64Array_Null, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    Uint64Array arr = {};
    EXPECT_FALSE(DataParcelWriteUint64Array(nullptr, &arr));
    EXPECT_FALSE(DataParcelWriteUint64Array(&w, nullptr));
}

// --- ExecutorInfoHal ---

/**
 * @tc.name: DataParcelWriteReadExecutorInfoHal_Normal
 * @tc.desc: verify ExecutorInfoHal write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelObjectTest, DataParcelWriteReadExecutorInfoHal_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    ExecutorInfoHal info = {};
    info.executorIndex = 1ULL;
    info.authType = PIN_AUTH;
    info.executorSensorHint = 2;
    info.executorRole = 0;
    info.executorMatcher = 3;
    info.esl = ASL1;
    info.maxTemplateAcl = ACL2;
    memset_s(info.pubKey, sizeof(info.pubKey), 0xAB, sizeof(info.pubKey));
    memset_s(info.deviceUdid, sizeof(info.deviceUdid), 0xCD, sizeof(info.deviceUdid));
    EXPECT_TRUE(DataParcelWriteExecutorInfoHal(&w, &info));

    DataParcel r;
    ResetReadParcel(&r);
    ExecutorInfoHal out = {};
    EXPECT_TRUE(DataParcelReadExecutorInfoHal(&r, &out));
    EXPECT_EQ(out.executorIndex, info.executorIndex);
    EXPECT_EQ(out.authType, info.authType);
    EXPECT_EQ(memcmp(out.pubKey, info.pubKey, PUBLIC_KEY_LEN), 0);
    EXPECT_EQ(memcmp(out.deviceUdid, info.deviceUdid, UDID_LEN), 0);
}

/**
 * @tc.name: DataParcelWriteReadExecutorInfoHal_Null
 * @tc.desc: verify ExecutorInfoHal write and read with null params, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelObjectTest, DataParcelWriteReadExecutorInfoHal_Null, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    ExecutorInfoHal info = {};
    EXPECT_FALSE(DataParcelWriteExecutorInfoHal(nullptr, &info));
    EXPECT_FALSE(DataParcelWriteExecutorInfoHal(&w, nullptr));
    EXPECT_FALSE(DataParcelReadExecutorInfoHal(nullptr, &info));
    EXPECT_FALSE(DataParcelReadExecutorInfoHal(&w, nullptr));
}

// --- CoAuthSchedule ---

/**
 * @tc.name: DataParcelWriteReadCoAuthSchedule_Normal
 * @tc.desc: verify CoAuthSchedule write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelObjectTest, DataParcelWriteReadCoAuthSchedule_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    CoAuthSchedule schedule = {};
    schedule.scheduleId = 100ULL;
    schedule.authType = PIN_AUTH;
    schedule.scheduleMode = SCHEDULE_MODE_ENROLL;
    schedule.associateId.contextId = 200ULL;
    schedule.templateIds.len = 2;
    schedule.templateIds.data = static_cast<uint64_t *>(Malloc(sizeof(uint64_t) * 2));
    ASSERT_NE(schedule.templateIds.data, nullptr);
    schedule.templateIds.data[0] = 300ULL;
    schedule.templateIds.data[1] = 400ULL;
    schedule.executorSize = 1;
    schedule.executors[0].executorIndex = 1ULL;
    schedule.executors[0].authType = PIN_AUTH;
    schedule.userType = MAIN_USER;
    EXPECT_TRUE(DataParcelWriteCoAuthSchedule(&w, &schedule));
    Free(schedule.templateIds.data);

    DataParcel r;
    ResetReadParcel(&r);
    CoAuthSchedule out = {};
    EXPECT_TRUE(DataParcelReadCoAuthSchedule(&r, &out));
    EXPECT_EQ(out.scheduleId, schedule.scheduleId);
    EXPECT_EQ(out.templateIds.len, 2U);
    ASSERT_NE(out.templateIds.data, nullptr);
    EXPECT_EQ(out.templateIds.data[0], 300ULL);
    EXPECT_EQ(out.templateIds.data[1], 400ULL);
    EXPECT_EQ(out.executorSize, 1U);
    EXPECT_EQ(out.executors[0].executorIndex, 1ULL);
    Free(out.templateIds.data);
}

/**
 * @tc.name: DataParcelReadCoAuthScheduleGuard_Normal
 * @tc.desc: verify DataParcelReadCoAuthScheduleGuard normal case, uses guard pattern
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelObjectTest, DataParcelReadCoAuthScheduleGuard_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    CoAuthSchedule schedule = {};
    schedule.scheduleId = 1ULL;
    schedule.authType = PIN_AUTH;
    schedule.scheduleMode = SCHEDULE_MODE_AUTH;
    schedule.associateId.contextId = 1ULL;
    schedule.templateIds.len = 1;
    schedule.templateIds.data = static_cast<uint64_t *>(Malloc(sizeof(uint64_t)));
    ASSERT_NE(schedule.templateIds.data, nullptr);
    schedule.templateIds.data[0] = 10ULL;
    schedule.executorSize = 0;
    schedule.userType = MAIN_USER;
    EXPECT_TRUE(DataParcelWriteCoAuthSchedule(&w, &schedule));
    Free(schedule.templateIds.data);

    DataParcel r;
    ResetReadParcel(&r);
    CoAuthSchedule out = {};
    EXPECT_TRUE(DataParcelReadCoAuthScheduleGuard(&r, &out));
    EXPECT_EQ(out.templateIds.len, 1U);
    ASSERT_NE(out.templateIds.data, nullptr);
    Free(out.templateIds.data);
}

/**
 * @tc.name: DataParcelReadCoAuthScheduleGuard_Failure
 * @tc.desc: verify DataParcelReadCoAuthScheduleGuard failure scenario
 *           with mocked Malloc failure, should not double-free
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelObjectTest, DataParcelReadCoAuthScheduleGuard_Failure, TestSize.Level0)
{
    // Write a partial CoAuthSchedule so that reading fails after templateIds allocation
    DataParcel w;
    ResetWriteParcel(&w);
    EXPECT_TRUE(DataParcelWriteUint64(&w, 1ULL)); // scheduleId
    EXPECT_TRUE(DataParcelWriteUint32(&w, PIN_AUTH)); // authType
    EXPECT_TRUE(DataParcelWriteUint32(&w, SCHEDULE_MODE_AUTH)); // scheduleMode
    EXPECT_TRUE(DataParcelWriteUint64(&w, 1ULL)); // associateId contextId
    EXPECT_TRUE(DataParcelWriteInt32(&w, 0)); // associateId userId
    EXPECT_TRUE(DataParcelWriteUint32(&w, 1U)); // templateIds len
    // Missing templateIds data and rest of fields to cause read failure

    DataParcel r;
    ResetReadParcel(&r);
    CoAuthSchedule out = {};
    out.templateIds.data = nullptr;

    // Mock Malloc to fail, avoiding potential double-free in DataParcelReadCoAuthScheduleGuard
    EXPECT_CALL(*mockMemMgr_, Malloc(_)).WillRepeatedly(Return(nullptr));

    EXPECT_FALSE(DataParcelReadCoAuthScheduleGuard(&r, &out));
    // templateIds.data should remain nullptr since Malloc failed
    EXPECT_EQ(out.templateIds.data, nullptr);
}

/**
 * @tc.name: FreeCoAuthSchedule_Normal
 * @tc.desc: verify FreeCoAuthSchedule normal case, should not crash or leak
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelObjectTest, FreeCoAuthSchedule_Normal, TestSize.Level0)
{
    CoAuthSchedule *schedule = static_cast<CoAuthSchedule *>(Malloc(sizeof(CoAuthSchedule)));
    ASSERT_NE(schedule, nullptr);
    memset_s(schedule, sizeof(CoAuthSchedule), 0, sizeof(CoAuthSchedule));
    schedule->templateIds.data = static_cast<uint64_t *>(Malloc(sizeof(uint64_t)));
    ASSERT_NE(schedule->templateIds.data, nullptr);
    FreeCoAuthSchedule(schedule);
}

/**
 * @tc.name: FreeCoAuthSchedule_Null
 * @tc.desc: verify FreeCoAuthSchedule with null pointer, should not crash
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelObjectTest, FreeCoAuthSchedule_Null, TestSize.Level0)
{
    FreeCoAuthSchedule(nullptr);
    // Should not crash
}

// --- Buffer ---

/**
 * @tc.name: DataParcelWriteReadBufferObj_Normal
 * @tc.desc: verify BufferObj write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelObjectTest, DataParcelWriteReadBufferObj_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    Buffer buf = {};
    uint8_t data[] = {0x01, 0x02, 0x03};
    buf.buf = data;
    buf.contentSize = sizeof(data);
    buf.maxSize = sizeof(data);
    EXPECT_TRUE(DataParcelWriteBufferObj(&w, &buf));

    DataParcel r;
    ResetReadParcel(&r);
    Buffer out = {};
    EXPECT_TRUE(DataParcelReadBufferObj(&r, &out));
    EXPECT_EQ(out.contentSize, buf.contentSize);
    EXPECT_EQ(out.maxSize, buf.maxSize);
    ASSERT_NE(out.buf, nullptr);
    EXPECT_EQ(memcmp(out.buf, data, sizeof(data)), 0);
    Free(out.buf);
}

/**
 * @tc.name: DataParcelWriteReadBufferObj_Null
 * @tc.desc: verify BufferObj write and read with null buffer, should succeed with empty result
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelObjectTest, DataParcelWriteReadBufferObj_Null, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    Buffer buf = {};
    EXPECT_TRUE(DataParcelWriteBufferObj(&w, nullptr));

    DataParcel r;
    ResetReadParcel(&r);
    EXPECT_TRUE(DataParcelReadBufferObj(&r, &buf));
    EXPECT_EQ(buf.contentSize, 0U);
    EXPECT_EQ(buf.buf, nullptr);
}

/**
 * @tc.name: DataParcelWriteBufferObj_NullParcel
 * @tc.desc: verify DataParcelWriteBufferObj with null parcel, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelObjectTest, DataParcelWriteBufferObj_NullParcel, TestSize.Level0)
{
    Buffer buf = {};
    EXPECT_FALSE(DataParcelWriteBufferObj(nullptr, &buf));
}

/**
 * @tc.name: DataParcelReadBufferObj_Null
 * @tc.desc: verify DataParcelReadBufferObj with null params, should return false
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelObjectTest, DataParcelReadBufferObj_Null, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    Buffer buf = {};
    EXPECT_TRUE(DataParcelWriteBufferObj(&w, &buf));
    EXPECT_FALSE(DataParcelReadBufferObj(nullptr, &buf));
    EXPECT_FALSE(DataParcelReadBufferObj(&w, nullptr));
}

// --- CredentialInfoHal ---

/**
 * @tc.name: DataParcelWriteReadCredentialInfoHal_Normal
 * @tc.desc: verify CredentialInfoHal write and read normal case
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(DataParcelObjectTest, DataParcelWriteReadCredentialInfoHal_Normal, TestSize.Level0)
{
    DataParcel w;
    ResetWriteParcel(&w);
    CredentialInfoHal info = {};
    info.credentialId = 1ULL;
    info.templateId = 2ULL;
    info.authType = PIN_AUTH;
    info.executorSensorHint = 3;
    info.executorMatcher = 4;
    info.capabilityLevel = 5;
    info.credentialType = 6;
    info.isAbandoned = false;
    info.enrolledSysTime = 1000ULL;
    info.abandonedSysTime = 2000ULL;
    EXPECT_TRUE(DataParcelWriteCredentialInfoHal(&w, &info));

    DataParcel r;
    ResetReadParcel(&r);
    CredentialInfoHal out = {};
    EXPECT_TRUE(DataParcelReadCredentialInfoHal(&r, &out));
    EXPECT_EQ(out.credentialId, info.credentialId);
    EXPECT_EQ(out.templateId, info.templateId);
    EXPECT_EQ(out.authType, info.authType);
    EXPECT_EQ(out.isAbandoned, info.isAbandoned);
    EXPECT_EQ(out.enrolledSysTime, info.enrolledSysTime);
}
} // namespace UserAuth
} // namespace HDI
} // namespace OHOS

