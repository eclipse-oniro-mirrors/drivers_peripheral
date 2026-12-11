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

#include "attribute.h"

#include <gtest/gtest.h>
#include <vector>
#include <cstring>

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

class AttributeTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/* ==================== Create/Delete Tests ==================== */

/**
 * @tc.name: AttributeTest_NewEmptyAttribute_001
 * @tc.desc: Test NewEmptyAttribute returns non-null
 * @tc.type: FUNC
 */
HWTEST_F(AttributeTest, NewEmptyAttribute_001, TestSize.Level0)
{
    Attribute *attr = NewEmptyAttribute();
    ASSERT_NE(attr, nullptr);
    DeleteAttribute(&attr);
    ASSERT_EQ(attr, nullptr);
}

/**
 * @tc.name: AttributeTest_DeleteAttribute_Null_001
 * @tc.desc: Test DeleteAttribute with null params should not crash
 * @tc.type: FUNC
 */
HWTEST_F(AttributeTest, DeleteAttribute_Null_001, TestSize.Level0)
{
    DeleteAttribute(nullptr);
    Attribute *attr = nullptr;
    DeleteAttribute(&attr);
}

/* ==================== Uint32 Get/Set Tests ==================== */

/**
 * @tc.name: AttributeTest_Uint32RoundTrip_001
 * @tc.desc: Test SetAttributeUint32 and GetAttributeUint32
 * @tc.type: FUNC
 */
HWTEST_F(AttributeTest, Uint32RoundTrip_001, TestSize.Level0)
{
    Attribute *attr = NewEmptyAttribute();
    ASSERT_NE(attr, nullptr);

    constexpr uint32_t value1 = 12345;
    constexpr uint32_t value2 = 67890;
    ASSERT_EQ(SetAttributeUint32(attr, ATTR_REMAIN_ATTEMPTS, value1), RESULT_SUCCESS);
    ASSERT_EQ(SetAttributeUint32(attr, ATTR_CAPABILITY_LEVEL, value2), RESULT_SUCCESS);

    uint32_t out1 = 0;
    uint32_t out2 = 0;
    ASSERT_EQ(GetAttributeUint32(attr, ATTR_REMAIN_ATTEMPTS, &out1), RESULT_SUCCESS);
    ASSERT_EQ(GetAttributeUint32(attr, ATTR_CAPABILITY_LEVEL, &out2), RESULT_SUCCESS);
    ASSERT_EQ(out1, value1);
    ASSERT_EQ(out2, value2);

    DeleteAttribute(&attr);
}

/**
 * @tc.name: AttributeTest_Uint32_NullParam_001
 * @tc.desc: Test Uint32 get/set with null params
 * @tc.type: FUNC
 */
HWTEST_F(AttributeTest, Uint32_NullParam_001, TestSize.Level0)
{
    constexpr uint32_t value = 42;
    ASSERT_EQ(SetAttributeUint32(nullptr, ATTR_REMAIN_ATTEMPTS, value), RESULT_BAD_PARAM);

    Attribute *attr = NewEmptyAttribute();
    ASSERT_NE(attr, nullptr);
    ASSERT_EQ(SetAttributeUint32(attr, ATTR_REMAIN_ATTEMPTS, value), RESULT_SUCCESS);

    uint32_t out = 0;
    ASSERT_EQ(GetAttributeUint32(nullptr, ATTR_REMAIN_ATTEMPTS, &out), RESULT_BAD_PARAM);
    ASSERT_EQ(GetAttributeUint32(attr, ATTR_REMAIN_ATTEMPTS, nullptr), RESULT_BAD_PARAM);
    /* Key not set -> should fail */
    ASSERT_EQ(GetAttributeUint32(attr, ATTR_LOCKOUT_DURATION, &out), RESULT_GENERAL_ERROR);

    DeleteAttribute(&attr);
}

/* ==================== Int32 Get/Set Tests ==================== */

/**
 * @tc.name: AttributeTest_Int32RoundTrip_001
 * @tc.desc: Test SetAttributeInt32 and GetAttributeInt32
 * @tc.type: FUNC
 */
HWTEST_F(AttributeTest, Int32RoundTrip_001, TestSize.Level0)
{
    Attribute *attr = NewEmptyAttribute();
    ASSERT_NE(attr, nullptr);

    constexpr int32_t value1 = -100;
    constexpr int32_t value2 = 200;
    ASSERT_EQ(SetAttributeInt32(attr, ATTR_RESULT_CODE, value1), RESULT_SUCCESS);
    ASSERT_EQ(SetAttributeInt32(attr, ATTR_REMAIN_ATTEMPTS, value2), RESULT_SUCCESS);

    int32_t out1 = 0;
    int32_t out2 = 0;
    ASSERT_EQ(GetAttributeInt32(attr, ATTR_RESULT_CODE, &out1), RESULT_SUCCESS);
    ASSERT_EQ(GetAttributeInt32(attr, ATTR_REMAIN_ATTEMPTS, &out2), RESULT_SUCCESS);
    ASSERT_EQ(out1, value1);
    ASSERT_EQ(out2, value2);

    DeleteAttribute(&attr);
}

/**
 * @tc.name: AttributeTest_Int32_NullParam_001
 * @tc.desc: Test Int32 get/set with null params
 * @tc.type: FUNC
 */
HWTEST_F(AttributeTest, Int32_NullParam_001, TestSize.Level0)
{
    constexpr int32_t value = -42;
    ASSERT_EQ(SetAttributeInt32(nullptr, ATTR_RESULT_CODE, value), RESULT_BAD_PARAM);

    Attribute *attr = NewEmptyAttribute();
    ASSERT_NE(attr, nullptr);
    ASSERT_EQ(SetAttributeInt32(attr, ATTR_RESULT_CODE, value), RESULT_SUCCESS);

    int32_t out = 0;
    ASSERT_EQ(GetAttributeInt32(nullptr, ATTR_RESULT_CODE, &out), RESULT_BAD_PARAM);
    ASSERT_EQ(GetAttributeInt32(attr, ATTR_RESULT_CODE, nullptr), RESULT_BAD_PARAM);

    DeleteAttribute(&attr);
}

/* ==================== Uint64 Get/Set Tests ==================== */

/**
 * @tc.name: AttributeTest_Uint64RoundTrip_001
 * @tc.desc: Test SetAttributeUint64 and GetAttributeUint64
 * @tc.type: FUNC
 */
HWTEST_F(AttributeTest, Uint64RoundTrip_001, TestSize.Level0)
{
    Attribute *attr = NewEmptyAttribute();
    ASSERT_NE(attr, nullptr);

    constexpr uint64_t value1 = 0xDEADBEEFCAFEBABEULL;
    constexpr uint64_t value2 = 0x123456789ABCDEF0ULL;
    ASSERT_EQ(SetAttributeUint64(attr, ATTR_TEMPLATE_ID, value1), RESULT_SUCCESS);
    ASSERT_EQ(SetAttributeUint64(attr, ATTR_SCHEDULE_ID, value2), RESULT_SUCCESS);

    uint64_t out1 = 0;
    uint64_t out2 = 0;
    ASSERT_EQ(GetAttributeUint64(attr, ATTR_TEMPLATE_ID, &out1), RESULT_SUCCESS);
    ASSERT_EQ(GetAttributeUint64(attr, ATTR_SCHEDULE_ID, &out2), RESULT_SUCCESS);
    ASSERT_EQ(out1, value1);
    ASSERT_EQ(out2, value2);

    DeleteAttribute(&attr);
}

/**
 * @tc.name: AttributeTest_Uint64_NullParam_001
 * @tc.desc: Test Uint64 get/set with null params
 * @tc.type: FUNC
 */
HWTEST_F(AttributeTest, Uint64_NullParam_001, TestSize.Level0)
{
    constexpr uint64_t value = 42;
    ASSERT_EQ(SetAttributeUint64(nullptr, ATTR_TEMPLATE_ID, value), RESULT_BAD_PARAM);

    Attribute *attr = NewEmptyAttribute();
    ASSERT_NE(attr, nullptr);
    ASSERT_EQ(SetAttributeUint64(attr, ATTR_TEMPLATE_ID, value), RESULT_SUCCESS);

    uint64_t out = 0;
    ASSERT_EQ(GetAttributeUint64(nullptr, ATTR_TEMPLATE_ID, &out), RESULT_BAD_PARAM);
    ASSERT_EQ(GetAttributeUint64(attr, ATTR_TEMPLATE_ID, nullptr), RESULT_BAD_PARAM);

    DeleteAttribute(&attr);
}

/* ==================== Uint8Array Get/Set Tests ==================== */

/**
 * @tc.name: AttributeTest_Uint8ArrayRoundTrip_001
 * @tc.desc: Test SetAttributeUint8Array and GetAttributeUint8Array
 * @tc.type: FUNC
 */
HWTEST_F(AttributeTest, Uint8ArrayRoundTrip_001, TestSize.Level0)
{
    Attribute *attr = NewEmptyAttribute();
    ASSERT_NE(attr, nullptr);

    std::vector<uint8_t> data = {1, 2, 3, 4, 5, 6, 7, 8};
    Uint8Array input = {data.data(), static_cast<uint32_t>(data.size()), static_cast<uint32_t>(data.size())};
    ASSERT_EQ(SetAttributeUint8Array(attr, ATTR_SIGNATURE, input), RESULT_SUCCESS);

    std::vector<uint8_t> outBuf(data.size());
    Uint8Array output = {outBuf.data(), 0, static_cast<uint32_t>(outBuf.size())};
    ASSERT_EQ(GetAttributeUint8Array(attr, ATTR_SIGNATURE, &output), RESULT_SUCCESS);
    ASSERT_EQ(output.contentSize, static_cast<uint32_t>(data.size()));
    for (uint32_t i = 0; i < data.size(); ++i) {
        ASSERT_EQ(output.data[i], data[i]);
    }

    DeleteAttribute(&attr);
}

/**
 * @tc.name: AttributeTest_Uint8Array_NullParam_001
 * @tc.desc: Test Uint8Array get/set with null params
 * @tc.type: FUNC
 */
HWTEST_F(AttributeTest, Uint8Array_NullParam_001, TestSize.Level0)
{
    std::vector<uint8_t> data = {1, 2, 3};
    Uint8Array input = {data.data(), static_cast<uint32_t>(data.size()), static_cast<uint32_t>(data.size())};
    ASSERT_EQ(SetAttributeUint8Array(nullptr, ATTR_SIGNATURE, input), RESULT_BAD_PARAM);

    Attribute *attr = NewEmptyAttribute();
    ASSERT_NE(attr, nullptr);
    /* Invalid array (data!=null, maxSize=0) */
    Uint8Array invalid = {data.data(), static_cast<uint32_t>(data.size()), 0};
    ASSERT_EQ(SetAttributeUint8Array(attr, ATTR_SIGNATURE, invalid), RESULT_BAD_PARAM);

    ASSERT_EQ(GetAttributeUint8Array(nullptr, ATTR_SIGNATURE, &input), RESULT_BAD_PARAM);
    ASSERT_EQ(GetAttributeUint8Array(attr, ATTR_SIGNATURE, nullptr), RESULT_BAD_PARAM);

    DeleteAttribute(&attr);
}

/* ==================== GetAttributeLength Tests ==================== */

/**
 * @tc.name: AttributeTest_GetAttributeLength_001
 * @tc.desc: Test GetAttributeLength returns correct length
 * @tc.type: FUNC
 */
HWTEST_F(AttributeTest, GetAttributeLength_001, TestSize.Level0)
{
    Attribute *attr = NewEmptyAttribute();
    ASSERT_NE(attr, nullptr);

    std::vector<uint8_t> data = {10, 20, 30, 40, 50};
    Uint8Array input = {data.data(), static_cast<uint32_t>(data.size()), static_cast<uint32_t>(data.size())};
    ASSERT_EQ(SetAttributeUint8Array(attr, ATTR_DATA, input), RESULT_SUCCESS);

    uint32_t len = 0;
    ASSERT_EQ(GetAttributeLength(attr, ATTR_DATA, &len), RESULT_SUCCESS);
    ASSERT_EQ(len, static_cast<uint32_t>(data.size()));

    DeleteAttribute(&attr);
}

/**
 * @tc.name: AttributeTest_GetAttributeLength_NullParam_001
 * @tc.desc: Test GetAttributeLength with null params
 * @tc.type: FUNC
 */
HWTEST_F(AttributeTest, GetAttributeLength_NullParam_001, TestSize.Level0)
{
    uint32_t len = 0;
    ASSERT_EQ(GetAttributeLength(nullptr, ATTR_DATA, &len), RESULT_BAD_PARAM);

    Attribute *attr = NewEmptyAttribute();
    ASSERT_NE(attr, nullptr);
    ASSERT_EQ(GetAttributeLength(attr, ATTR_DATA, nullptr), RESULT_BAD_PARAM);
    /* Key not set -> should fail */
    ASSERT_EQ(GetAttributeLength(attr, ATTR_DATA, &len), RESULT_GENERAL_ERROR);

    DeleteAttribute(&attr);
}

/* ==================== Serialization Tests ==================== */

/**
 * @tc.name: AttributeTest_SerializeDeserialize_001
 * @tc.desc: Test serialize and deserialize round trip
 * @tc.type: FUNC
 */
HWTEST_F(AttributeTest, SerializeDeserialize_001, TestSize.Level0)
{
    constexpr uint32_t maxBufLen = 2048;
    Attribute *originAttr = NewEmptyAttribute();
    ASSERT_NE(originAttr, nullptr);

    uint32_t testUint32 = 123;
    int32_t testInt32 = -456;
    uint64_t testUint64 = 789;

    ASSERT_EQ(SetAttributeUint32(originAttr, ATTR_IDENTIFY_MODE, testUint32), RESULT_SUCCESS);
    ASSERT_EQ(SetAttributeInt32(originAttr, ATTR_RESULT_CODE, testInt32), RESULT_SUCCESS);
    ASSERT_EQ(SetAttributeUint64(originAttr, ATTR_SCHEDULE_ID, testUint64), RESULT_SUCCESS);

    uint8_t msgBuffer[maxBufLen] = {};
    Uint8Array msg = {msgBuffer, 0, maxBufLen};
    ASSERT_EQ(GetAttributeSerializedMsg(originAttr, &msg), RESULT_SUCCESS);
    DeleteAttribute(&originAttr);

    /* Deserialize */
    uint32_t parsedUint32 = 0;
    int32_t parsedInt32 = 0;
    uint64_t parsedUint64 = 0;
    Attribute *parsedAttr = NewAttributeFromSerializedMsg(msg);
    ASSERT_NE(parsedAttr, nullptr);

    ASSERT_EQ(GetAttributeUint32(parsedAttr, ATTR_IDENTIFY_MODE, &parsedUint32), RESULT_SUCCESS);
    ASSERT_EQ(parsedUint32, testUint32);
    ASSERT_EQ(GetAttributeInt32(parsedAttr, ATTR_RESULT_CODE, &parsedInt32), RESULT_SUCCESS);
    ASSERT_EQ(parsedInt32, testInt32);
    ASSERT_EQ(GetAttributeUint64(parsedAttr, ATTR_SCHEDULE_ID, &parsedUint64), RESULT_SUCCESS);
    ASSERT_EQ(parsedUint64, testUint64);

    DeleteAttribute(&parsedAttr);
}

/**
 * @tc.name: AttributeTest_Serialize_NullParam_001
 * @tc.desc: Test GetAttributeSerializedMsg with null params
 * @tc.type: FUNC
 */
HWTEST_F(AttributeTest, Serialize_NullParam_001, TestSize.Level0)
{
    uint8_t buffer[256] = {};
    Uint8Array msg = {buffer, 0, sizeof(buffer)};
    ASSERT_EQ(GetAttributeSerializedMsg(nullptr, &msg), RESULT_BAD_PARAM);

    Attribute *attr = NewEmptyAttribute();
    ASSERT_NE(attr, nullptr);
    ASSERT_EQ(GetAttributeSerializedMsg(attr, nullptr), RESULT_BAD_PARAM);

    DeleteAttribute(&attr);
}

/**
 * @tc.name: AttributeTest_Deserialize_EmptyMsg_001
 * @tc.desc: Test NewAttributeFromSerializedMsg with empty message
 * @tc.type: FUNC
 */
HWTEST_F(AttributeTest, Deserialize_EmptyMsg_001, TestSize.Level0)
{
    Uint8Array emptyMsg = {nullptr, 0, 0};
    ASSERT_EQ(NewAttributeFromSerializedMsg(emptyMsg), nullptr);
}

/* ==================== Overwrite Tests ==================== */

/**
 * @tc.name: AttributeTest_OverwriteValue_001
 * @tc.desc: Test overwriting an attribute value
 * @tc.type: FUNC
 */
HWTEST_F(AttributeTest, OverwriteValue_001, TestSize.Level0)
{
    Attribute *attr = NewEmptyAttribute();
    ASSERT_NE(attr, nullptr);

    ASSERT_EQ(SetAttributeUint32(attr, ATTR_REMAIN_ATTEMPTS, 100), RESULT_SUCCESS);
    /* Overwrite */
    ASSERT_EQ(SetAttributeUint32(attr, ATTR_REMAIN_ATTEMPTS, 200), RESULT_SUCCESS);

    uint32_t out = 0;
    ASSERT_EQ(GetAttributeUint32(attr, ATTR_REMAIN_ATTEMPTS, &out), RESULT_SUCCESS);
    ASSERT_EQ(out, 200u);

    DeleteAttribute(&attr);
}

} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
