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

#include "data_parcel_test.h"

#include <gtest/gtest.h>
#include <cstring>

#include "data_parcel.h"

namespace OHOS {
namespace UserIam {
namespace PinAuth {
using namespace testing;
using namespace testing::ext;

void DataParcelTest::SetUpTestCase() {}
void DataParcelTest::TearDownTestCase() {}
void DataParcelTest::SetUp() {}
void DataParcelTest::TearDown() {}

/**
 * @tc.name: DataParcelInit_Normal
 * @tc.desc: verify DataParcelInit with valid parameters
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelInit_Normal, TestSize.Level1)
{
    uint8_t buf[64] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buf, sizeof(buf));
    EXPECT_EQ(parcel.bufferBase, buf);
    EXPECT_EQ(parcel.bufferCur, buf);
    EXPECT_EQ(parcel.bufferLeft, sizeof(buf));
    EXPECT_NE(parcel.flag & 0x01, 0);
}

/**
 * @tc.name: DataParcelInit_NullParam
 * @tc.desc: verify DataParcelInit with NULL parameters does not crash
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelInit_NullParam, TestSize.Level1)
{
    uint8_t buf[64] = {0};
    // Zero-init so that "parcel remains untouched on failed init" is a valid assertion
    // instead of reading uninitialized stack memory.
    DataParcel parcel = {};
    // NULL parcel
    DataParcelInit(nullptr, buf, sizeof(buf));
    // NULL buffer
    DataParcelInit(&parcel, nullptr, sizeof(buf));
    // zero size
    DataParcelInit(&parcel, buf, 0);
    // oversized
    DataParcelInit(&parcel, buf, DATA_PARCEL_MAX_BUF_SIZE + 1);
    // After invalid init, parcel should remain untouched (bufferBase stays nullptr)
    EXPECT_EQ(parcel.bufferBase, nullptr);
}

/**
 * @tc.name: WriteRead_BasicTypes_Success
 * @tc.desc: verify write and read basic types success
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, WriteRead_BasicTypes_Success, TestSize.Level1)
{
    uint8_t buf[256] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buf, sizeof(buf));

    EXPECT_TRUE(DataParcelWriteBool(&parcel, true));
    EXPECT_TRUE(DataParcelWriteInt8(&parcel, -1));
    EXPECT_TRUE(DataParcelWriteInt16(&parcel, -2));
    EXPECT_TRUE(DataParcelWriteInt32(&parcel, -3));
    EXPECT_TRUE(DataParcelWriteInt64(&parcel, -4));
    EXPECT_TRUE(DataParcelWriteUint8(&parcel, 1));
    EXPECT_TRUE(DataParcelWriteUint16(&parcel, 2));
    EXPECT_TRUE(DataParcelWriteUint32(&parcel, 3));
    EXPECT_TRUE(DataParcelWriteUint64(&parcel, 4));
    EXPECT_TRUE(DataParcelWriteFloat(&parcel, 1.5f));
    EXPECT_TRUE(DataParcelWriteDouble(&parcel, 2.5));

    DataParcelInit(&parcel, buf, sizeof(buf));
    bool b = false;
    int8_t i8 = 0;
    int16_t i16 = 0;
    int32_t i32 = 0;
    int64_t i64 = 0;
    uint8_t u8 = 0;
    uint16_t u16 = 0;
    uint32_t u32 = 0;
    uint64_t u64 = 0;
    float f = 0.0f;
    double d = 0.0;

    EXPECT_TRUE(DataParcelReadBool(&parcel, &b));
    EXPECT_EQ(b, true);
    EXPECT_TRUE(DataParcelReadInt8(&parcel, &i8));
    EXPECT_EQ(i8, -1);
    EXPECT_TRUE(DataParcelReadInt16(&parcel, &i16));
    EXPECT_EQ(i16, -2);
    EXPECT_TRUE(DataParcelReadInt32(&parcel, &i32));
    EXPECT_EQ(i32, -3);
    EXPECT_TRUE(DataParcelReadInt64(&parcel, &i64));
    EXPECT_EQ(i64, -4);
    EXPECT_TRUE(DataParcelReadUint8(&parcel, &u8));
    EXPECT_EQ(u8, 1);
    EXPECT_TRUE(DataParcelReadUint16(&parcel, &u16));
    EXPECT_EQ(u16, 2);
    EXPECT_TRUE(DataParcelReadUint32(&parcel, &u32));
    EXPECT_EQ(u32, 3);
    EXPECT_TRUE(DataParcelReadUint64(&parcel, &u64));
    EXPECT_EQ(u64, 4);
    EXPECT_TRUE(DataParcelReadFloat(&parcel, &f));
    EXPECT_FLOAT_EQ(f, 1.5f);
    EXPECT_TRUE(DataParcelReadDouble(&parcel, &d));
    EXPECT_DOUBLE_EQ(d, 2.5);
}

/**
 * @tc.name: WriteRead_NullParam
 * @tc.desc: verify write/read functions return false with NULL param
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, WriteRead_NullParam, TestSize.Level1)
{
    EXPECT_FALSE(DataParcelWriteBool(nullptr, true));
    EXPECT_FALSE(DataParcelWriteInt32(nullptr, 1));
    EXPECT_FALSE(DataParcelWriteUint32(nullptr, 1));
    EXPECT_FALSE(DataParcelWriteFloat(nullptr, 1.0f));
    EXPECT_FALSE(DataParcelWriteDouble(nullptr, 1.0));

    int32_t val = 0;
    EXPECT_FALSE(DataParcelReadBool(nullptr, nullptr));
    EXPECT_FALSE(DataParcelReadInt32(nullptr, &val));
    EXPECT_FALSE(DataParcelReadFloat(nullptr, nullptr));
    EXPECT_FALSE(DataParcelReadDouble(nullptr, nullptr));

    uint32_t uval = 0;
    EXPECT_FALSE(DataParcelReadUint32(nullptr, &uval));

    uint8_t buf[64] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buf, sizeof(buf));
    EXPECT_FALSE(DataParcelReadInt32(&parcel, nullptr));
    EXPECT_FALSE(DataParcelReadUint32(&parcel, nullptr));
}

/**
 * @tc.name: WriteRead_Overflow
 * @tc.desc: verify write/read overflow handling
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, WriteRead_Overflow, TestSize.Level1)
{
    uint8_t buf[4] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buf, sizeof(buf));

    // Write 4 bytes should succeed
    EXPECT_TRUE(DataParcelWriteInt32(&parcel, 1));
    // Second write should fail (overflow)
    EXPECT_FALSE(DataParcelWriteInt32(&parcel, 2));

    DataParcelInit(&parcel, buf, sizeof(buf));
    int32_t val = 0;
    EXPECT_TRUE(DataParcelReadInt32(&parcel, &val));
    EXPECT_EQ(val, 1);
    // Second read should fail (overflow)
    EXPECT_FALSE(DataParcelReadInt32(&parcel, &val));
}

/**
 * @tc.name: WriteRead_String_Success
 * @tc.desc: verify write and read string success
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, WriteRead_String_Success, TestSize.Level1)
{
    uint8_t buf[256] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buf, sizeof(buf));

    const char *testStr = "Hello";
    EXPECT_TRUE(DataParcelWriteString(&parcel, testStr));

    DataParcelInit(&parcel, buf, sizeof(buf));
    size_t len = 0;
    const char *readStr = DataParcelReadString(&parcel, &len);
    EXPECT_NE(readStr, nullptr);
    EXPECT_EQ(len, strlen(testStr));
    EXPECT_STREQ(readStr, testStr);
}

/**
 * @tc.name: WriteRead_String_NullParam
 * @tc.desc: verify write/read string with NULL param
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, WriteRead_String_NullParam, TestSize.Level1)
{
    EXPECT_FALSE(DataParcelWriteString(nullptr, "test"));
    EXPECT_FALSE(DataParcelWriteString(nullptr, nullptr));

    uint8_t buf[64] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buf, sizeof(buf));
    EXPECT_NE(DataParcelReadString(&parcel, nullptr), nullptr);
}

/**
 * @tc.name: WriteRead_RawData_Success
 * @tc.desc: verify write and read raw data success
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, WriteRead_RawData_Success, TestSize.Level1)
{
    uint8_t buf[256] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buf, sizeof(buf));

    uint8_t data[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    EXPECT_TRUE(DataParcelWriteRawData(&parcel, data, sizeof(data)));

    DataParcelInit(&parcel, buf, sizeof(buf));
    const void *readData = DataParcelReadRawData(&parcel, sizeof(data));
    EXPECT_NE(readData, nullptr);
    EXPECT_EQ(memcmp(readData, data, sizeof(data)), 0);
}

/**
 * @tc.name: WriteRead_RawData_NullParam
 * @tc.desc: verify write/read raw data with NULL param or zero size
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, WriteRead_RawData_NullParam, TestSize.Level1)
{
    uint8_t buf[64] = {0};
    uint8_t data[8] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buf, sizeof(buf));

    EXPECT_FALSE(DataParcelWriteRawData(nullptr, data, sizeof(data)));
    EXPECT_FALSE(DataParcelWriteRawData(&parcel, nullptr, sizeof(data)));
    EXPECT_FALSE(DataParcelWriteRawData(&parcel, data, 0));

    DataParcelInit(&parcel, buf, sizeof(buf));
    EXPECT_EQ(DataParcelReadRawData(&parcel, 0), nullptr);
    EXPECT_EQ(DataParcelReadRawData(nullptr, sizeof(data)), nullptr);
}

/**
 * @tc.name: WriteRead_RawData_Overflow
 * @tc.desc: verify write/read raw data overflow
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, WriteRead_RawData_Overflow, TestSize.Level1)
{
    uint8_t buf[8] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buf, sizeof(buf));

    // Write raw data needs 4 bytes for size + data
    uint8_t data[8] = {0};
    EXPECT_FALSE(DataParcelWriteRawData(&parcel, data, sizeof(data)));
}

/**
 * @tc.name: WriteRead_Vector_Success
 * @tc.desc: verify write and read vector success
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, WriteRead_Vector_Success, TestSize.Level1)
{
    uint8_t buf[256] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buf, sizeof(buf));

    int32_t int32Vec[4] = {10, 20, 30, 40};
    EXPECT_TRUE(DataParcelWriteInt32Vector(&parcel, int32Vec, 4));

    DataParcelInit(&parcel, buf, sizeof(buf));
    size_t size = 0;
    const int32_t *readVec = DataParcelReadInt32Vector(&parcel, &size);
    EXPECT_NE(readVec, nullptr);
    EXPECT_EQ(size, 4);
    EXPECT_EQ(readVec[0], 10);
    EXPECT_EQ(readVec[3], 40);
}

/**
 * @tc.name: WriteRead_Vector_NullParam
 * @tc.desc: verify write/read vector with NULL param
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, WriteRead_Vector_NullParam, TestSize.Level1)
{
    int32_t vec[4] = {0};
    EXPECT_FALSE(DataParcelWriteInt32Vector(nullptr, vec, 4));
    EXPECT_FALSE(DataParcelWriteInt32Vector(nullptr, nullptr, 4));
    EXPECT_FALSE(DataParcelWriteInt32Vector(nullptr, vec, 0));

    uint8_t buf[64] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buf, sizeof(buf));
    EXPECT_EQ(DataParcelReadInt32Vector(&parcel, nullptr), nullptr);
}

/**
 * @tc.name: WriteRead_Vector_Overflow
 * @tc.desc: verify write/read vector overflow
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, WriteRead_Vector_Overflow, TestSize.Level1)
{
    uint8_t buf[8] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buf, sizeof(buf));

    int32_t vec[4] = {0};
    EXPECT_FALSE(DataParcelWriteInt32Vector(&parcel, vec, 4));
}

/**
 * @tc.name: WriteRead_MismatchedRawDataSize
 * @tc.desc: verify read raw data fails when size mismatches
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, WriteRead_MismatchedRawDataSize, TestSize.Level1)
{
    uint8_t buf[256] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buf, sizeof(buf));

    uint8_t data[16] = {0};
    EXPECT_TRUE(DataParcelWriteRawData(&parcel, data, sizeof(data)));

    DataParcelInit(&parcel, buf, sizeof(buf));
    // Try to read with wrong size
    EXPECT_EQ(DataParcelReadRawData(&parcel, sizeof(data) - 1), nullptr);
}

/**
 * @tc.name: WriteRead_Int8Vector_Success
 * @tc.desc: verify write and read int8 vector success
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, WriteRead_Int8Vector_Success, TestSize.Level1)
{
    uint8_t buf[256] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buf, sizeof(buf));

    int8_t vec[4] = {1, 2, 3, 4};
    EXPECT_TRUE(DataParcelWriteInt8Vector(&parcel, vec, 4));

    DataParcelInit(&parcel, buf, sizeof(buf));
    size_t size = 0;
    const int8_t *readVec = DataParcelReadInt8Vector(&parcel, &size);
    EXPECT_NE(readVec, nullptr);
    EXPECT_EQ(size, 4);
    EXPECT_EQ(readVec[0], 1);
    EXPECT_EQ(readVec[3], 4);
}

/**
 * @tc.name: WriteRead_Uint8Vector_Success
 * @tc.desc: verify write and read uint8 vector success
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, WriteRead_Uint8Vector_Success, TestSize.Level1)
{
    uint8_t buf[256] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buf, sizeof(buf));

    uint8_t vec[4] = {10, 20, 30, 40};
    EXPECT_TRUE(DataParcelWriteUint8Vector(&parcel, vec, 4));

    DataParcelInit(&parcel, buf, sizeof(buf));
    size_t size = 0;
    const uint8_t *readVec = DataParcelReadUint8Vector(&parcel, &size);
    EXPECT_NE(readVec, nullptr);
    EXPECT_EQ(size, 4);
    EXPECT_EQ(readVec[0], 10);
    EXPECT_EQ(readVec[3], 40);
}

/**
 * @tc.name: WriteRead_FloatVector_Success
 * @tc.desc: verify write and read float vector success
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, WriteRead_FloatVector_Success, TestSize.Level1)
{
    uint8_t buf[256] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buf, sizeof(buf));

    float vec[3] = {1.1f, 2.2f, 3.3f};
    EXPECT_TRUE(DataParcelWriteFloatVector(&parcel, vec, 3));

    DataParcelInit(&parcel, buf, sizeof(buf));
    size_t size = 0;
    const float *readVec = DataParcelReadFloatVector(&parcel, &size);
    EXPECT_NE(readVec, nullptr);
    EXPECT_EQ(size, 3);
    EXPECT_FLOAT_EQ(readVec[0], 1.1f);
    EXPECT_FLOAT_EQ(readVec[2], 3.3f);
}

/**
 * @tc.name: WriteRead_DoubleVector_Success
 * @tc.desc: verify write and read double vector success
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, WriteRead_DoubleVector_Success, TestSize.Level1)
{
    uint8_t buf[256] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buf, sizeof(buf));

    double vec[3] = {1.1, 2.2, 3.3};
    EXPECT_TRUE(DataParcelWriteDoubleVector(&parcel, vec, 3));

    DataParcelInit(&parcel, buf, sizeof(buf));
    size_t size = 0;
    const double *readVec = DataParcelReadDoubleVector(&parcel, &size);
    EXPECT_NE(readVec, nullptr);
    EXPECT_EQ(size, 3);
    EXPECT_DOUBLE_EQ(readVec[0], 1.1);
    EXPECT_DOUBLE_EQ(readVec[2], 3.3);
}

} // namespace PinAuth
} // namespace UserIam
} // namespace OHOS
