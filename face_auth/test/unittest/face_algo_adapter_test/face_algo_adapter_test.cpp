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

#include "mock_algo_adapter.h"
#include "iface_algo_adapter.h"
#include "face_algo_plugin_api.h"
#include "c_array.h"
#include "common_define.h"

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

class FaceAlgoAdapterTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/* ==================== MockAlgoAdapter tests ==================== */

/**
 * @tc.name: MockAlgoAdapterInit_001
 * @tc.desc: verify MockAlgoAdapter Init returns SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(FaceAlgoAdapterTest, MockAlgoAdapterInit_001, TestSize.Level0)
{
    MockAlgoAdapter adapter;
    EXPECT_EQ(adapter.Init(), RESULT_SUCCESS);
    adapter.Release();
}

/**
 * @tc.name: MockAlgoAdapterRelease_001
 * @tc.desc: verify MockAlgoAdapter Release returns SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(FaceAlgoAdapterTest, MockAlgoAdapterRelease_001, TestSize.Level0)
{
    MockAlgoAdapter adapter;
    EXPECT_EQ(adapter.Release(), RESULT_SUCCESS);
}

/**
 * @tc.name: MockAlgoAdapterComputeFeature_001
 * @tc.desc: verify ComputeFeature with valid image returns OK
 * @tc.type: FUNC
 */
HWTEST_F(FaceAlgoAdapterTest, MockAlgoAdapterComputeFeature_001, TestSize.Level0)
{
    MockAlgoAdapter adapter;
    IFaceAlgoAdapter::Image image;
    image.imageFormat.format = IFaceAlgoAdapter::Format::RGBA_8888;
    image.imageFormat.width = 640;
    image.imageFormat.height = 480;
    image.data.resize(640 * 480 * 4, 0x80);
    std::vector<uint8_t> feature;
    EXPECT_EQ(adapter.ComputeFeature(image, feature), IFaceAlgoAdapter::TipCode::OK);
    EXPECT_FALSE(feature.empty());
}

/**
 * @tc.name: MockAlgoAdapterComputeFeature_002
 * @tc.desc: verify ComputeFeature with empty image data returns FAIL
 * @tc.type: FUNC
 */
HWTEST_F(FaceAlgoAdapterTest, MockAlgoAdapterComputeFeature_002, TestSize.Level0)
{
    MockAlgoAdapter adapter;
    IFaceAlgoAdapter::Image image;
    image.imageFormat.format = IFaceAlgoAdapter::Format::RGBA_8888;
    image.imageFormat.width = 640;
    image.imageFormat.height = 480;
    std::vector<uint8_t> feature;
    EXPECT_EQ(adapter.ComputeFeature(image, feature), IFaceAlgoAdapter::TipCode::FAIL);
}

/**
 * @tc.name: MockAlgoAdapterGetRotationDirection_001
 * @tc.desc: verify GetRotationDirection returns OK with NONE direction
 * @tc.type: FUNC
 */
HWTEST_F(FaceAlgoAdapterTest, MockAlgoAdapterGetRotationDirection_001, TestSize.Level0)
{
    MockAlgoAdapter adapter;
    IFaceAlgoAdapter::Image image;
    image.imageFormat.format = IFaceAlgoAdapter::Format::RGBA_8888;
    image.imageFormat.width = 640;
    image.imageFormat.height = 480;
    image.data.resize(640 * 480 * 4, 0x80);
    IFaceAlgoAdapter::RotationDirection direction = IFaceAlgoAdapter::RotationDirection::LEFT;
    EXPECT_EQ(adapter.GetRotationDirection(image, direction), IFaceAlgoAdapter::TipCode::OK);
    EXPECT_EQ(direction, IFaceAlgoAdapter::RotationDirection::NONE);
}

/* ==================== Mock plugin tests ==================== */

/**
 * @tc.name: FaceAlgoPluginInit_001
 * @tc.desc: verify FaceAlgoPluginInit sets create function
 * @tc.type: FUNC
 */
HWTEST_F(FaceAlgoAdapterTest, FaceAlgoPluginInit_001, TestSize.Level0)
{
    CreateFaceAlgoAdapterFunc createFunc = nullptr;
    EXPECT_EQ(FaceAlgoPluginInit(&createFunc), RESULT_SUCCESS);
    EXPECT_NE(createFunc, nullptr);
    FaceAlgoPluginDestroy();
}

/**
 * @tc.name: FaceAlgoPluginInit_002
 * @tc.desc: verify FaceAlgoPluginInit with null params returns BAD_PARAM
 * @tc.type: FUNC
 */
HWTEST_F(FaceAlgoAdapterTest, FaceAlgoPluginInit_002, TestSize.Level0)
{
    EXPECT_EQ(FaceAlgoPluginInit(nullptr), RESULT_BAD_PARAM);
}

/**
 * @tc.name: FaceAlgoPluginDestroy_001
 * @tc.desc: verify FaceAlgoPluginDestroy returns SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(FaceAlgoAdapterTest, FaceAlgoPluginDestroy_001, TestSize.Level0)
{
    EXPECT_EQ(FaceAlgoPluginDestroy(), RESULT_SUCCESS);
}

/* ==================== Plugin adapter creation tests ==================== */

/**
 * @tc.name: PluginCreateAdapter_001
 * @tc.desc: verify plugin create function returns valid adapter
 * @tc.type: FUNC
 */
HWTEST_F(FaceAlgoAdapterTest, PluginCreateAdapter_001, TestSize.Level0)
{
    CreateFaceAlgoAdapterFunc createFunc = nullptr;
    ASSERT_EQ(FaceAlgoPluginInit(&createFunc), RESULT_SUCCESS);
    ASSERT_NE(createFunc, nullptr);

    auto *adapter = createFunc();
    ASSERT_NE(adapter, nullptr);
    EXPECT_EQ(adapter->Init(), RESULT_SUCCESS);

    IFaceAlgoAdapter::Image image;
    image.imageFormat.format = IFaceAlgoAdapter::Format::RGBA_8888;
    image.imageFormat.width = 64;
    image.imageFormat.height = 64;
    image.data.resize(64 * 64 * 4, 0x80);
    std::vector<uint8_t> feature;
    EXPECT_EQ(adapter->ComputeFeature(image, feature), IFaceAlgoAdapter::TipCode::OK);
    EXPECT_FALSE(feature.empty());

    adapter->Release();
    FaceAlgoPluginDestroy();
}
} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
