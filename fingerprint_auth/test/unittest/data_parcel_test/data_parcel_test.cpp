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
#include <cstring>
#include <vector>

#include "data_parcel.h"

namespace OHOS {
namespace HDI {
namespace FingerprintAuth {
using namespace testing;
using namespace testing::ext;

class DataParcelTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

static constexpr uint32_t TEST_BUFFER_SIZE = 256;

/**
 * @tc.name: DataParcelInit_001
 * @tc.desc: verify DataParcelInit with valid parameters
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelInit_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);
    EXPECT_EQ(DataParcelGetSize(&parcel), 0);
}

/**
 * @tc.name: DataParcelInit_002
 * @tc.desc: verify DataParcelInit with invalid parameters
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelInit_002, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;

    DataParcelInit(nullptr, buffer, TEST_BUFFER_SIZE);
    DataParcelInit(&parcel, nullptr, TEST_BUFFER_SIZE);
    DataParcelInit(&parcel, buffer, 0);
    DataParcelInit(&parcel, buffer, DATA_PARCEL_MAX_BUF_SIZE + 1);
    EXPECT_EQ(DataParcelGetSize(&parcel), 0);
}

/**
 * @tc.name: DataParcelGetSize_001
 * @tc.desc: verify DataParcelGetSize with null parcel
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelGetSize_001, TestSize.Level0)
{
    EXPECT_EQ(DataParcelGetSize(nullptr), 0);
}

/**
 * @tc.name: DataParcelWriteReadInt32_001
 * @tc.desc: verify DataParcelWriteInt32 and DataParcelReadInt32
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadInt32_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    int32_t writeVal = -12345;
    EXPECT_TRUE(DataParcelWriteInt32(&parcel, writeVal));

    int32_t readVal = 0;
    EXPECT_TRUE(DataParcelReadInt32(&parcel, &readVal));
    EXPECT_EQ(readVal, writeVal);
}

/**
 * @tc.name: DataParcelWriteReadInt32_002
 * @tc.desc: verify DataParcelWriteInt32 and DataParcelReadInt32 with null params
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadInt32_002, TestSize.Level0)
{
    EXPECT_FALSE(DataParcelWriteInt32(nullptr, 0));
    EXPECT_FALSE(DataParcelWriteInt32(nullptr, 42));

    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    EXPECT_FALSE(DataParcelReadInt32(&parcel, nullptr));
    EXPECT_FALSE(DataParcelReadInt32(nullptr, nullptr));
}

/**
 * @tc.name: DataParcelWriteReadInt64_001
 * @tc.desc: verify DataParcelWriteInt64 and DataParcelReadInt64
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadInt64_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    int64_t writeVal = -9876543210LL;
    EXPECT_TRUE(DataParcelWriteInt64(&parcel, writeVal));

    int64_t readVal = 0;
    EXPECT_TRUE(DataParcelReadInt64(&parcel, &readVal));
    EXPECT_EQ(readVal, writeVal);
}

/**
 * @tc.name: DataParcelWriteReadUint8_001
 * @tc.desc: verify DataParcelWriteUint8 and DataParcelReadUint8
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadUint8_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    uint8_t writeVal = 0xAB;
    EXPECT_TRUE(DataParcelWriteUint8(&parcel, writeVal));

    uint8_t readVal = 0;
    EXPECT_TRUE(DataParcelReadUint8(&parcel, &readVal));
    EXPECT_EQ(readVal, writeVal);
}

/**
 * @tc.name: DataParcelWriteReadUint16_001
 * @tc.desc: verify DataParcelWriteUint16 and DataParcelReadUint16
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadUint16_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    uint16_t writeVal = 0xABCD;
    EXPECT_TRUE(DataParcelWriteUint16(&parcel, writeVal));

    uint16_t readVal = 0;
    EXPECT_TRUE(DataParcelReadUint16(&parcel, &readVal));
    EXPECT_EQ(readVal, writeVal);
}

/**
 * @tc.name: DataParcelWriteReadUint32_001
 * @tc.desc: verify DataParcelWriteUint32 and DataParcelReadUint32
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadUint32_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    uint32_t writeVal = 0x12345678;
    EXPECT_TRUE(DataParcelWriteUint32(&parcel, writeVal));

    uint32_t readVal = 0;
    EXPECT_TRUE(DataParcelReadUint32(&parcel, &readVal));
    EXPECT_EQ(readVal, writeVal);
}

/**
 * @tc.name: DataParcelWriteReadUint64_001
 * @tc.desc: verify DataParcelWriteUint64 and DataParcelReadUint64
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadUint64_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    uint64_t writeVal = 0x123456789ABCDEF0ULL;
    EXPECT_TRUE(DataParcelWriteUint64(&parcel, writeVal));

    uint64_t readVal = 0;
    EXPECT_TRUE(DataParcelReadUint64(&parcel, &readVal));
    EXPECT_EQ(readVal, writeVal);
}

/**
 * @tc.name: DataParcelWriteReadFloat_001
 * @tc.desc: verify DataParcelWriteFloat and DataParcelReadFloat
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadFloat_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    float writeVal = 3.14159f;
    EXPECT_TRUE(DataParcelWriteFloat(&parcel, writeVal));

    float readVal = 0.0f;
    EXPECT_TRUE(DataParcelReadFloat(&parcel, &readVal));
    EXPECT_FLOAT_EQ(readVal, writeVal);
}

/**
 * @tc.name: DataParcelWriteReadDouble_001
 * @tc.desc: verify DataParcelWriteDouble and DataParcelReadDouble
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadDouble_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    double writeVal = 2.718281828459045;
    EXPECT_TRUE(DataParcelWriteDouble(&parcel, writeVal));

    double readVal = 0.0;
    EXPECT_TRUE(DataParcelReadDouble(&parcel, &readVal));
    EXPECT_DOUBLE_EQ(readVal, writeVal);
}

/**
 * @tc.name: DataParcelWriteReadBool_001
 * @tc.desc: verify DataParcelWriteBool and DataParcelReadBool
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadBool_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    EXPECT_TRUE(DataParcelWriteBool(&parcel, true));
    bool readVal = false;
    EXPECT_TRUE(DataParcelReadBool(&parcel, &readVal));
    EXPECT_TRUE(readVal);

    EXPECT_TRUE(DataParcelWriteBool(&parcel, false));
    EXPECT_TRUE(DataParcelReadBool(&parcel, &readVal));
    EXPECT_FALSE(readVal);
}

/**
 * @tc.name: DataParcelWriteReadString_001
 * @tc.desc: verify DataParcelWriteString and DataParcelReadString
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadString_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    const char *writeVal = "hello fingerprint";
    EXPECT_TRUE(DataParcelWriteString(&parcel, writeVal));

    uint32_t len = 0;
    const char *readVal = DataParcelReadString(&parcel, &len);
    EXPECT_NE(readVal, nullptr);
    EXPECT_EQ(len, strlen(writeVal));
    EXPECT_STREQ(readVal, writeVal);
}

/**
 * @tc.name: DataParcelWriteReadString_002
 * @tc.desc: verify DataParcelWriteString with null params
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadString_002, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    EXPECT_FALSE(DataParcelWriteString(nullptr, "test"));
    EXPECT_FALSE(DataParcelWriteString(&parcel, nullptr));

    EXPECT_EQ(DataParcelReadString(nullptr, nullptr), nullptr);
}

/**
 * @tc.name: DataParcelWriteReadBuffer_001
 * @tc.desc: verify DataParcelWriteBuffer and DataParcelReadBuffer
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadBuffer_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    uint8_t data[] = {0x01, 0x02, 0x03, 0x04, 0x05};
    EXPECT_TRUE(DataParcelWriteBuffer(&parcel, data, sizeof(data)));

    const void *readData = DataParcelReadBuffer(&parcel, sizeof(data));
    EXPECT_NE(readData, nullptr);
    EXPECT_EQ(memcmp(readData, data, sizeof(data)), 0);
}

/**
 * @tc.name: DataParcelWriteReadBuffer_002
 * @tc.desc: verify DataParcelWriteBuffer with zero size and null params
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadBuffer_002, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    uint8_t data[] = {0x01};
    EXPECT_TRUE(DataParcelWriteBuffer(&parcel, data, 0));
    EXPECT_FALSE(DataParcelWriteBuffer(nullptr, data, sizeof(data)));
    EXPECT_FALSE(DataParcelWriteBuffer(&parcel, nullptr, sizeof(data)));

    EXPECT_EQ(DataParcelReadBuffer(nullptr, sizeof(data)), nullptr);
    EXPECT_EQ(DataParcelReadBuffer(&parcel, 0), nullptr);
}

/**
 * @tc.name: DataParcelWriteReadRawData_001
 * @tc.desc: verify DataParcelWriteRawData and DataParcelReadRawData
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadRawData_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    uint8_t data[] = {0xAA, 0xBB, 0xCC, 0xDD};
    EXPECT_TRUE(DataParcelWriteRawData(&parcel, data, sizeof(data)));

    const void *readData = DataParcelReadRawData(&parcel, sizeof(data));
    EXPECT_NE(readData, nullptr);
    EXPECT_EQ(memcmp(readData, data, sizeof(data)), 0);
}

/**
 * @tc.name: DataParcelWriteReadInt8Vector_001
 * @tc.desc: verify DataParcelWriteInt8Vector and DataParcelReadInt8Vector
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadInt8Vector_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    int8_t data[] = {-1, 2, -3, 4};
    EXPECT_TRUE(DataParcelWriteInt8Vector(&parcel, data, sizeof(data) / sizeof(data[0])));

    uint32_t size = 0;
    const int8_t *readData = DataParcelReadInt8Vector(&parcel, &size);
    EXPECT_NE(readData, nullptr);
    EXPECT_EQ(size, sizeof(data) / sizeof(data[0]));
    EXPECT_EQ(memcmp(readData, data, sizeof(data)), 0);
}

/**
 * @tc.name: DataParcelWriteReadUint8Vector_001
 * @tc.desc: verify DataParcelWriteUint8Vector and DataParcelReadUint8Vector
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadUint8Vector_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    uint8_t data[] = {0x11, 0x22, 0x33, 0x44, 0x55};
    EXPECT_TRUE(DataParcelWriteUint8Vector(&parcel, data, sizeof(data) / sizeof(data[0])));

    uint32_t size = 0;
    const uint8_t *readData = DataParcelReadUint8Vector(&parcel, &size);
    EXPECT_NE(readData, nullptr);
    EXPECT_EQ(size, sizeof(data) / sizeof(data[0]));
    EXPECT_EQ(memcmp(readData, data, sizeof(data)), 0);
}

/**
 * @tc.name: DataParcelWriteReadUint32Vector_001
 * @tc.desc: verify DataParcelWriteUint32Vector and DataParcelReadUint32Vector
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadUint32Vector_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    uint32_t data[] = {100, 200, 300};
    EXPECT_TRUE(DataParcelWriteUint32Vector(&parcel, data, sizeof(data) / sizeof(data[0])));

    uint32_t size = 0;
    const uint32_t *readData = DataParcelReadUint32Vector(&parcel, &size);
    EXPECT_NE(readData, nullptr);
    EXPECT_EQ(size, sizeof(data) / sizeof(data[0]));
    for (uint32_t i = 0; i < size; ++i) {
        EXPECT_EQ(readData[i], data[i]);
    }
}

/**
 * @tc.name: DataParcelWriteReadUint64Vector_001
 * @tc.desc: verify DataParcelWriteUint64Vector and DataParcelReadUint64Vector
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadUint64Vector_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    uint64_t data[] = {0x1111ULL, 0x2222ULL, 0x3333ULL};
    EXPECT_TRUE(DataParcelWriteUint64Vector(&parcel, data, sizeof(data) / sizeof(data[0])));

    uint32_t size = 0;
    const uint64_t *readData = DataParcelReadUint64Vector(&parcel, &size);
    EXPECT_NE(readData, nullptr);
    EXPECT_EQ(size, sizeof(data) / sizeof(data[0]));
    for (uint32_t i = 0; i < size; ++i) {
        EXPECT_EQ(readData[i], data[i]);
    }
}

/**
 * @tc.name: DataParcelWriteReadFloatVector_001
 * @tc.desc: verify DataParcelWriteFloatVector and DataParcelReadFloatVector
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadFloatVector_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    float data[] = {1.1f, 2.2f, 3.3f};
    EXPECT_TRUE(DataParcelWriteFloatVector(&parcel, data, sizeof(data) / sizeof(data[0])));

    uint32_t size = 0;
    const float *readData = DataParcelReadFloatVector(&parcel, &size);
    EXPECT_NE(readData, nullptr);
    EXPECT_EQ(size, sizeof(data) / sizeof(data[0]));
    for (uint32_t i = 0; i < size; ++i) {
        EXPECT_FLOAT_EQ(readData[i], data[i]);
    }
}

/**
 * @tc.name: DataParcelWriteReadDoubleVector_001
 * @tc.desc: verify DataParcelWriteDoubleVector and DataParcelReadDoubleVector
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadDoubleVector_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    double data[] = {1.1, 2.2, 3.3};
    EXPECT_TRUE(DataParcelWriteDoubleVector(&parcel, data, sizeof(data) / sizeof(data[0])));

    uint32_t size = 0;
    const double *readData = DataParcelReadDoubleVector(&parcel, &size);
    EXPECT_NE(readData, nullptr);
    EXPECT_EQ(size, sizeof(data) / sizeof(data[0]));
    for (uint32_t i = 0; i < size; ++i) {
        EXPECT_DOUBLE_EQ(readData[i], data[i]);
    }
}

/**
 * @tc.name: DataParcelOverflow_001
 * @tc.desc: verify DataParcel overflow behavior when buffer is too small
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelOverflow_001, TestSize.Level0)
{
    uint8_t buffer[sizeof(uint32_t)] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, sizeof(buffer));

    EXPECT_TRUE(DataParcelWriteUint32(&parcel, 42));
    EXPECT_FALSE(DataParcelWriteUint32(&parcel, 99));
    EXPECT_FALSE(DataParcelWriteUint32(&parcel, 100));
}

/**
 * @tc.name: DataParcelMultipleWriteRead_001
 * @tc.desc: verify multiple sequential writes and reads
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelMultipleWriteRead_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    int32_t int32Val = -100;
    uint64_t uint64Val = 9999999ULL;
    float floatVal = 1.5f;

    EXPECT_TRUE(DataParcelWriteInt32(&parcel, int32Val));
    EXPECT_TRUE(DataParcelWriteUint64(&parcel, uint64Val));
    EXPECT_TRUE(DataParcelWriteFloat(&parcel, floatVal));

    int32_t readInt32 = 0;
    uint64_t readUint64 = 0;
    float readFloat = 0.0f;

    EXPECT_TRUE(DataParcelReadInt32(&parcel, &readInt32));
    EXPECT_TRUE(DataParcelReadUint64(&parcel, &readUint64));
    EXPECT_TRUE(DataParcelReadFloat(&parcel, &readFloat));

    EXPECT_EQ(readInt32, int32Val);
    EXPECT_EQ(readUint64, uint64Val);
    EXPECT_FLOAT_EQ(readFloat, floatVal);
}

/**
 * @tc.name: DataParcelWriteReadInt16_001
 * @tc.desc: verify DataParcelWriteInt16 and DataParcelReadInt16
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadInt16_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    int16_t writeVal = -1234;
    EXPECT_TRUE(DataParcelWriteInt16(&parcel, writeVal));

    int16_t readVal = 0;
    EXPECT_TRUE(DataParcelReadInt16(&parcel, &readVal));
    EXPECT_EQ(readVal, writeVal);
}

/**
 * @tc.name: DataParcelWriteReadInt8_001
 * @tc.desc: verify DataParcelWriteInt8 and DataParcelReadInt8
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadInt8_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    int8_t writeVal = -56;
    EXPECT_TRUE(DataParcelWriteInt8(&parcel, writeVal));

    int8_t readVal = 0;
    EXPECT_TRUE(DataParcelReadInt8(&parcel, &readVal));
    EXPECT_EQ(readVal, writeVal);
}

/**
 * @tc.name: DataParcelWriteReadInt32Vector_001
 * @tc.desc: verify DataParcelWriteInt32Vector and DataParcelReadInt32Vector
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadInt32Vector_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    int32_t data[] = {-10, 20, -30, 40};
    EXPECT_TRUE(DataParcelWriteInt32Vector(&parcel, data, sizeof(data) / sizeof(data[0])));

    uint32_t size = 0;
    const int32_t *readData = DataParcelReadInt32Vector(&parcel, &size);
    EXPECT_NE(readData, nullptr);
    EXPECT_EQ(size, sizeof(data) / sizeof(data[0]));
    for (uint32_t i = 0; i < size; ++i) {
        EXPECT_EQ(readData[i], data[i]);
    }
}

/**
 * @tc.name: DataParcelWriteReadInt64Vector_001
 * @tc.desc: verify DataParcelWriteInt64Vector and DataParcelReadInt64Vector
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadInt64Vector_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    int64_t data[] = {-100000000LL, 200000000LL};
    EXPECT_TRUE(DataParcelWriteInt64Vector(&parcel, data, sizeof(data) / sizeof(data[0])));

    uint32_t size = 0;
    const int64_t *readData = DataParcelReadInt64Vector(&parcel, &size);
    EXPECT_NE(readData, nullptr);
    EXPECT_EQ(size, sizeof(data) / sizeof(data[0]));
    for (uint32_t i = 0; i < size; ++i) {
        EXPECT_EQ(readData[i], data[i]);
    }
}

/**
 * @tc.name: DataParcelWriteReadUint16Vector_001
 * @tc.desc: verify DataParcelWriteUint16Vector and DataParcelReadUint16Vector
 * @tc.type: FUNC
 */
HWTEST_F(DataParcelTest, DataParcelWriteReadUint16Vector_001, TestSize.Level0)
{
    uint8_t buffer[TEST_BUFFER_SIZE] = {0};
    DataParcel parcel;
    DataParcelInit(&parcel, buffer, TEST_BUFFER_SIZE);

    uint16_t data[] = {100, 200, 300, 400};
    EXPECT_TRUE(DataParcelWriteUint16Vector(&parcel, data, sizeof(data) / sizeof(data[0])));

    uint32_t size = 0;
    const uint16_t *readData = DataParcelReadUint16Vector(&parcel, &size);
    EXPECT_NE(readData, nullptr);
    EXPECT_EQ(size, sizeof(data) / sizeof(data[0]));
    for (uint32_t i = 0; i < size; ++i) {
        EXPECT_EQ(readData[i], data[i]);
    }
}
} // namespace FingerprintAuth
} // namespace HDI
} // namespace OHOS
