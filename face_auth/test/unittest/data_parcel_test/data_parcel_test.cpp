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

#include "data_parcel.h"

#include <gtest/gtest.h>
#include <cstring>
#include <vector>

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

class DataParcelTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};

    static constexpr uint32_t BUFFER_SIZE = 1024;
    uint8_t buffer_[BUFFER_SIZE] = {0};
};

/* ==================== Init and Size Tests ==================== */

/**
 * @tc.name: DataParcelTest_InitNull_001
 * @tc.desc: Test DataParcelInit with null params
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, InitNull_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(nullptr, buffer_, BUFFER_SIZE);
    DataParcelInit(&parcel, nullptr, BUFFER_SIZE);
    DataParcelInit(&parcel, buffer_, 0);
}

/**
 * @tc.name: DataParcelTest_GetSizeNull_001
 * @tc.desc: Test GetDataParcelSize with null
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, GetSizeNull_001, TestSize.Level0)
{
    ASSERT_EQ(GetDataParcelSize(nullptr), 0u);
}

/**
 * @tc.name: DataParcelTest_GetSizeEmpty_001
 * @tc.desc: Test GetDataParcelSize on empty parcel
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, GetSizeEmpty_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);
    ASSERT_EQ(GetDataParcelSize(&parcel), 0u);
}

/* ==================== Bool Write/Read Tests ==================== */

/**
 * @tc.name: DataParcelTest_BoolRoundTrip_001
 * @tc.desc: Test write and read bool values
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, BoolRoundTrip_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);

    ASSERT_TRUE(DataParcelWriteBool(&parcel, true));
    ASSERT_TRUE(DataParcelWriteBool(&parcel, false));

    /* re-init for reading */
    DataParcel readParcel;
    DataParcelInit(&readParcel, buffer_, BUFFER_SIZE);

    bool val1 = false;
    bool val2 = true;
    ASSERT_TRUE(DataParcelReadBool(&readParcel, &val1));
    ASSERT_TRUE(DataParcelReadBool(&readParcel, &val2));
    ASSERT_TRUE(val1);
    ASSERT_FALSE(val2);
}

/**
 * @tc.name: DataParcelTest_BoolNull_001
 * @tc.desc: Test read bool with null params
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, BoolNull_001, TestSize.Level0)
{
    bool val;
    ASSERT_FALSE(DataParcelReadBool(nullptr, &val));
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);
    ASSERT_FALSE(DataParcelReadBool(&parcel, nullptr));
}

/* ==================== Int32 Write/Read Tests ==================== */

/**
 * @tc.name: DataParcelTest_Int32RoundTrip_001
 * @tc.desc: Test write and read int32 values
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, Int32RoundTrip_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);

    constexpr int32_t val1 = 12345;
    constexpr int32_t val2 = -67890;
    ASSERT_TRUE(DataParcelWriteInt32(&parcel, val1));
    ASSERT_TRUE(DataParcelWriteInt32(&parcel, val2));

    DataParcel readParcel;
    DataParcelInit(&readParcel, buffer_, BUFFER_SIZE);

    int32_t out1 = 0;
    int32_t out2 = 0;
    ASSERT_TRUE(DataParcelReadInt32(&readParcel, &out1));
    ASSERT_TRUE(DataParcelReadInt32(&readParcel, &out2));
    ASSERT_EQ(out1, val1);
    ASSERT_EQ(out2, val2);
}

/**
 * @tc.name: DataParcelTest_Int32Null_001
 * @tc.desc: Test write/read int32 with null
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, Int32Null_001, TestSize.Level0)
{
    ASSERT_FALSE(DataParcelWriteInt32(nullptr, 42));
    int32_t val;
    ASSERT_FALSE(DataParcelReadInt32(nullptr, &val));
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);
    ASSERT_FALSE(DataParcelReadInt32(&parcel, nullptr));
}

/* ==================== Int64 Write/Read Tests ==================== */

/**
 * @tc.name: DataParcelTest_Int64RoundTrip_001
 * @tc.desc: Test write and read int64 values
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, Int64RoundTrip_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);

    constexpr int64_t val1 = 0x123456789ABCDEFLL;
    ASSERT_TRUE(DataParcelWriteInt64(&parcel, val1));

    DataParcel readParcel;
    DataParcelInit(&readParcel, buffer_, BUFFER_SIZE);

    int64_t out1 = 0;
    ASSERT_TRUE(DataParcelReadInt64(&readParcel, &out1));
    ASSERT_EQ(out1, val1);
}

/* ==================== Uint32/Uint64 Write/Read Tests ==================== */

/**
 * @tc.name: DataParcelTest_Uint32RoundTrip_001
 * @tc.desc: Test write and read uint32 values
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, Uint32RoundTrip_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);

    constexpr uint32_t val1 = 0xDEADBEEF;
    ASSERT_TRUE(DataParcelWriteUint32(&parcel, val1));

    DataParcel readParcel;
    DataParcelInit(&readParcel, buffer_, BUFFER_SIZE);

    uint32_t out1 = 0;
    ASSERT_TRUE(DataParcelReadUint32(&readParcel, &out1));
    ASSERT_EQ(out1, val1);
}

/**
 * @tc.name: DataParcelTest_Uint64RoundTrip_001
 * @tc.desc: Test write and read uint64 values
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, Uint64RoundTrip_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);

    constexpr uint64_t val1 = 0xDEADBEEFCAFEBABEULL;
    ASSERT_TRUE(DataParcelWriteUint64(&parcel, val1));

    DataParcel readParcel;
    DataParcelInit(&readParcel, buffer_, BUFFER_SIZE);

    uint64_t out1 = 0;
    ASSERT_TRUE(DataParcelReadUint64(&readParcel, &out1));
    ASSERT_EQ(out1, val1);
}

/* ==================== Float/Double Write/Read Tests ==================== */

/**
 * @tc.name: DataParcelTest_FloatRoundTrip_001
 * @tc.desc: Test write and read float values
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, FloatRoundTrip_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);

    constexpr float val1 = 3.14159f;
    ASSERT_TRUE(DataParcelWriteFloat(&parcel, val1));

    DataParcel readParcel;
    DataParcelInit(&readParcel, buffer_, BUFFER_SIZE);

    float out1 = 0.0f;
    ASSERT_TRUE(DataParcelReadFloat(&readParcel, &out1));
    ASSERT_FLOAT_EQ(out1, val1);
}

/**
 * @tc.name: DataParcelTest_DoubleRoundTrip_001
 * @tc.desc: Test write and read double values
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DoubleRoundTrip_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);

    constexpr double val1 = 2.718281828459045;
    ASSERT_TRUE(DataParcelWriteDouble(&parcel, val1));

    DataParcel readParcel;
    DataParcelInit(&readParcel, buffer_, BUFFER_SIZE);

    double out1 = 0.0;
    ASSERT_TRUE(DataParcelReadDouble(&readParcel, &out1));
    ASSERT_DOUBLE_EQ(out1, val1);
}

/* ==================== String Write/Read Tests ==================== */

/**
 * @tc.name: DataParcelTest_StringRoundTrip_001
 * @tc.desc: Test write and read string
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, StringRoundTrip_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);

    const char *testStr = "Hello, FaceAuth!";
    ASSERT_TRUE(DataParcelWriteString(&parcel, testStr));

    DataParcel readParcel;
    DataParcelInit(&readParcel, buffer_, BUFFER_SIZE);

    uint32_t len = 0;
    const char *outStr = DataParcelReadString(&readParcel, &len);
    ASSERT_NE(outStr, nullptr);
    ASSERT_EQ(len, static_cast<uint32_t>(strlen(testStr)));
    ASSERT_STREQ(outStr, testStr);
}

/**
 * @tc.name: DataParcelTest_StringNull_001
 * @tc.desc: Test write string with null params
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, StringNull_001, TestSize.Level0)
{
    ASSERT_FALSE(DataParcelWriteString(nullptr, "test"));
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);
    ASSERT_FALSE(DataParcelWriteString(&parcel, nullptr));
}

/**
 * @tc.name: DataParcelTest_ReadStringNull_001
 * @tc.desc: Test read string with null parcel
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, ReadStringNull_001, TestSize.Level0)
{
    uint32_t len = 0;
    ASSERT_EQ(DataParcelReadString(nullptr, &len), nullptr);
}

/* ==================== Buffer Write/Read Tests ==================== */

/**
 * @tc.name: DataParcelTest_BufferRoundTrip_001
 * @tc.desc: Test write and read raw buffer
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, BufferRoundTrip_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);

    std::vector<uint8_t> testData = {0x01, 0x02, 0x03, 0x04, 0x05};
    ASSERT_TRUE(DataParcelWriteBuffer(&parcel, testData.data(), static_cast<uint32_t>(testData.size())));

    DataParcel readParcel;
    DataParcelInit(&readParcel, buffer_, BUFFER_SIZE);

    const void *out = DataParcelReadBuffer(&readParcel, static_cast<uint32_t>(testData.size()));
    ASSERT_NE(out, nullptr);
    ASSERT_EQ(memcmp(out, testData.data(), testData.size()), 0);
}

/**
 * @tc.name: DataParcelTest_BufferZeroSize_001
 * @tc.desc: Test write buffer with zero size
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, BufferZeroSize_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);
    ASSERT_TRUE(DataParcelWriteBuffer(&parcel, buffer_, 0));
}

/**
 * @tc.name: DataParcelTest_RawDataRoundTrip_001
 * @tc.desc: Test write and read raw data (with length prefix)
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, RawDataRoundTrip_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);

    std::vector<uint8_t> testData = {0xAA, 0xBB, 0xCC, 0xDD};
    ASSERT_TRUE(DataParcelWriteRawData(&parcel, testData.data(), static_cast<uint32_t>(testData.size())));

    DataParcel readParcel;
    DataParcelInit(&readParcel, buffer_, BUFFER_SIZE);

    const void *out = DataParcelReadRawData(&readParcel, static_cast<uint32_t>(testData.size()));
    ASSERT_NE(out, nullptr);
    ASSERT_EQ(memcmp(out, testData.data(), testData.size()), 0);
}

/* ==================== Vector Write/Read Tests ==================== */

/**
 * @tc.name: DataParcelTest_Uint32VectorRoundTrip_001
 * @tc.desc: Test write and read uint32 vector
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, Uint32VectorRoundTrip_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);

    std::vector<uint32_t> testData = {100, 200, 300, 400};
    ASSERT_TRUE(DataParcelWriteUint32Vector(&parcel, testData.data(), static_cast<uint32_t>(testData.size())));

    DataParcel readParcel;
    DataParcelInit(&readParcel, buffer_, BUFFER_SIZE);

    uint32_t outSize = 0;
    const uint32_t *out = DataParcelReadUint32Vector(&readParcel, &outSize);
    ASSERT_NE(out, nullptr);
    ASSERT_EQ(outSize, static_cast<uint32_t>(testData.size()));
    for (uint32_t i = 0; i < outSize; ++i) {
        ASSERT_EQ(out[i], testData[i]);
    }
}

/**
 * @tc.name: DataParcelTest_Int8VectorRoundTrip_001
 * @tc.desc: Test write and read int8 vector
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, Int8VectorRoundTrip_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);

    std::vector<int8_t> testData = {-10, 20, -30, 40};
    ASSERT_TRUE(DataParcelWriteInt8Vector(&parcel, testData.data(), static_cast<uint32_t>(testData.size())));

    DataParcel readParcel;
    DataParcelInit(&readParcel, buffer_, BUFFER_SIZE);

    uint32_t outSize = 0;
    const int8_t *out = DataParcelReadInt8Vector(&readParcel, &outSize);
    ASSERT_NE(out, nullptr);
    ASSERT_EQ(outSize, static_cast<uint32_t>(testData.size()));
    for (uint32_t i = 0; i < outSize; ++i) {
        ASSERT_EQ(out[i], testData[i]);
    }
}

/**
 * @tc.name: DataParcelTest_VectorNull_001
 * @tc.desc: Test vector write with null parcel
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, VectorNull_001, TestSize.Level0)
{
    uint32_t data = 42;
    ASSERT_FALSE(DataParcelWriteUint32Vector(nullptr, &data, 1));
    ASSERT_FALSE(DataParcelWriteInt32Vector(nullptr, reinterpret_cast<int32_t *>(&data), 1));
    ASSERT_FALSE(DataParcelWriteFloatVector(nullptr, reinterpret_cast<float *>(&data), 1));
}

/**
 * @tc.name: DataParcelTest_ReadVectorNull_001
 * @tc.desc: Test vector read with null params
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, ReadVectorNull_001, TestSize.Level0)
{
    uint32_t size = 0;
    ASSERT_EQ(DataParcelReadUint32Vector(nullptr, &size), nullptr);
    ASSERT_EQ(DataParcelReadInt32Vector(nullptr, &size), nullptr);
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);
    ASSERT_EQ(DataParcelReadUint32Vector(&parcel, nullptr), nullptr);
}

/* ==================== Overflow Tests ==================== */

/**
 * @tc.name: DataParcelTest_Overflow_001
 * @tc.desc: Test buffer overflow detection
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, Overflow_001, TestSize.Level0)
{
    constexpr uint32_t smallBufSize = 8;
    uint8_t smallBuf[smallBufSize] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, smallBuf, smallBufSize);

    /* Each WriteUint32 occupies 4 bytes after alignment. An 8-byte buffer holds
     * 2 writes; the 3rd write overflows. */
    ASSERT_TRUE(DataParcelWriteUint32(&parcel, 1));
    ASSERT_TRUE(DataParcelWriteUint32(&parcel, 2));
    ASSERT_FALSE(DataParcelWriteUint32(&parcel, 3));
}

/**
 * @tc.name: DataParcelTest_ReadOverflow_001
 * @tc.desc: Test read beyond buffer
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, ReadOverflow_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);
    ASSERT_TRUE(DataParcelWriteInt32(&parcel, 42));

    DataParcel readParcel;
    /* Initialize read parcel with a buffer sized to the written data (4 bytes),
     * so the second read overflows. DataParcel does not track bytes written. */
    DataParcelInit(&readParcel, buffer_, sizeof(int32_t));

    int32_t val = 0;
    ASSERT_TRUE(DataParcelReadInt32(&readParcel, &val));
    ASSERT_EQ(val, 42);
    /* Second read should fail */
    ASSERT_FALSE(DataParcelReadInt32(&readParcel, &val));
}

/* ==================== Uint8/Uint16/Int8/Int16 Tests ==================== */

/**
 * @tc.name: DataParcelTest_Uint8RoundTrip_001
 * @tc.desc: Test write and read uint8 (promoted to uint32)
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, Uint8RoundTrip_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);

    constexpr uint8_t val = 0xAB;
    ASSERT_TRUE(DataParcelWriteUint8(&parcel, val));

    DataParcel readParcel;
    DataParcelInit(&readParcel, buffer_, BUFFER_SIZE);

    uint8_t out = 0;
    ASSERT_TRUE(DataParcelReadUint8(&readParcel, &out));
    ASSERT_EQ(out, val);
}

/**
 * @tc.name: DataParcelTest_Int16RoundTrip_001
 * @tc.desc: Test write and read int16 (promoted to int32)
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, Int16RoundTrip_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);

    constexpr int16_t val = -12345;
    ASSERT_TRUE(DataParcelWriteInt16(&parcel, val));

    DataParcel readParcel;
    DataParcelInit(&readParcel, buffer_, BUFFER_SIZE);

    int16_t out = 0;
    ASSERT_TRUE(DataParcelReadInt16(&readParcel, &out));
    ASSERT_EQ(out, val);
}

/* ==================== Mixed Types Test ==================== */

/**
 * @tc.name: DataParcelTest_MixedTypesRoundTrip_001
 * @tc.desc: Test write and read multiple types in sequence
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, MixedTypesRoundTrip_001, TestSize.Level0)
{
    DataParcel parcel;
    DataParcelInit(&parcel, buffer_, BUFFER_SIZE);

    ASSERT_TRUE(DataParcelWriteBool(&parcel, true));
    ASSERT_TRUE(DataParcelWriteInt32(&parcel, -42));
    ASSERT_TRUE(DataParcelWriteUint64(&parcel, 0xCAFEBABEULL));
    ASSERT_TRUE(DataParcelWriteFloat(&parcel, 1.5f));
    ASSERT_TRUE(DataParcelWriteString(&parcel, "test"));

    DataParcel readParcel;
    DataParcelInit(&readParcel, buffer_, BUFFER_SIZE);

    bool boolVal = false;
    int32_t intVal = 0;
    uint64_t uintVal = 0;
    float floatVal = 0.0f;
    uint32_t strLen = 0;

    ASSERT_TRUE(DataParcelReadBool(&readParcel, &boolVal));
    ASSERT_TRUE(boolVal);
    ASSERT_TRUE(DataParcelReadInt32(&readParcel, &intVal));
    ASSERT_EQ(intVal, -42);
    ASSERT_TRUE(DataParcelReadUint64(&readParcel, &uintVal));
    ASSERT_EQ(uintVal, 0xCAFEBABEULL);
    ASSERT_TRUE(DataParcelReadFloat(&readParcel, &floatVal));
    ASSERT_FLOAT_EQ(floatVal, 1.5f);
    const char *str = DataParcelReadString(&readParcel, &strLen);
    ASSERT_NE(str, nullptr);
    ASSERT_STREQ(str, "test");
}

} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
