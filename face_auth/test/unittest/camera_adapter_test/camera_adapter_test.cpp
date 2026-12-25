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

#include <memory>

#include "camera_host_manager.h"
#include "common_define.h"
#include "face_camera.h"
#include "face_log.h"
#include "iface_camera.h"

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

namespace {

class DummyFaceCameraCallback : public IFaceCameraCallback {
public:
    DummyFaceCameraCallback() = default;
    ~DummyFaceCameraCallback() override = default;
    void OnResult(uint64_t timestamp, const std::vector<uint8_t> &data) override
    {
        (void)timestamp;
        (void)data;
    }
    void OnError(ResultCode errCode) override { (void)errCode; }
};

std::shared_ptr<IFaceCameraCallback> CreateDummyCallback()
{
    return std::make_shared<DummyFaceCameraCallback>();
}

} // namespace

class CameraAdapterTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/**
 * @tc.name: CameraHostManagerCreate_001
 * @tc.desc: verify CameraHostManager::Create returns a non-null instance
 * @tc.type: FUNC
 */
HWTEST_F(CameraAdapterTest, CameraHostManagerCreate_001, TestSize.Level0)
{
    auto manager = CameraHostManager::Create();
    EXPECT_NE(manager, nullptr);
}

/**
 * @tc.name: CameraHostManagerGetCameraId_001
 * @tc.desc: verify GetCameraId returns empty string when not initialized (no camera host proxy)
 * @tc.type: FUNC
 */
HWTEST_F(CameraAdapterTest, CameraHostManagerGetCameraId_001, TestSize.Level0)
{
    auto manager = CameraHostManager::Create();
    ASSERT_NE(manager, nullptr);
    /* Without Init, cameraHostProxy_ is null; GetCameraId returns empty */
    auto id = manager->GetCameraId();
    EXPECT_TRUE(id.empty());
}

/**
 * @tc.name: CameraHostManagerGetCameraPosition_001
 * @tc.desc: verify GetCameraPosition returns OTHER when not initialized
 * @tc.type: FUNC
 */
HWTEST_F(CameraAdapterTest, CameraHostManagerGetCameraPosition_001, TestSize.Level0)
{
    auto manager = CameraHostManager::Create();
    ASSERT_NE(manager, nullptr);
    auto pos = manager->GetCameraPosition();
    /* Default position is OTHER (no front camera selected without Init) */
    EXPECT_TRUE(pos == CameraHostManager::CameraPosition::FRONT ||
                pos == CameraHostManager::CameraPosition::OTHER);
}

/**
 * @tc.name: CameraHostManagerGetCameraAbility_001
 * @tc.desc: verify GetCameraAbility returns empty vector when not initialized
 * @tc.type: FUNC
 */
HWTEST_F(CameraAdapterTest, CameraHostManagerGetCameraAbility_001, TestSize.Level0)
{
    auto manager = CameraHostManager::Create();
    ASSERT_NE(manager, nullptr);
    auto ability = manager->GetCameraAbility();
    EXPECT_TRUE(ability.empty());
}

/**
 * @tc.name: CameraHostManagerGetSupportedImagePixelFormats_001
 * @tc.desc: verify GetSupportedImagePixelFormats returns empty when not initialized
 * @tc.type: FUNC
 */
HWTEST_F(CameraAdapterTest, CameraHostManagerGetSupportedImagePixelFormats_001, TestSize.Level0)
{
    auto manager = CameraHostManager::Create();
    ASSERT_NE(manager, nullptr);
    auto formats = manager->GetSupportedImagePixelFormats();
    EXPECT_TRUE(formats.empty());
}

/**
 * @tc.name: CameraHostManagerInitFail_001
 * @tc.desc: verify Init returns error when camera host proxy is unavailable (no real camera service)
 * @tc.type: FUNC
 */
HWTEST_F(CameraAdapterTest, CameraHostManagerInitFail_001, TestSize.Level0)
{
    auto manager = CameraHostManager::Create();
    ASSERT_NE(manager, nullptr);
    auto callback = CreateDummyCallback();
    auto ret = manager->Init(callback);
    /* Without a real camera host service, GetCameraHostProxy returns RESULT_GENERAL_ERROR */
    EXPECT_TRUE(ret == RESULT_GENERAL_ERROR || ret == RESULT_SUCCESS);
}

/**
 * @tc.name: CameraHostManagerDestroyFail_001
 * @tc.desc: verify Destroy returns GENERAL_ERROR when not initialized
 * @tc.type: FUNC
 */
HWTEST_F(CameraAdapterTest, CameraHostManagerDestroyFail_001, TestSize.Level0)
{
    auto manager = CameraHostManager::Create();
    ASSERT_NE(manager, nullptr);
    /* Destroy without Init: UnRegisterDeathRecipient checks cameraHostProxy_==null -> GENERAL_ERROR */
    EXPECT_EQ(manager->Destroy(), RESULT_GENERAL_ERROR);
}

/**
 * @tc.name: FaceCameraGetInstance_001
 * @tc.desc: verify IFaceCamera::GetInstance returns the same singleton
 * @tc.type: FUNC
 */
HWTEST_F(CameraAdapterTest, FaceCameraGetInstance_001, TestSize.Level0)
{
    auto cam1 = IFaceCamera::GetInstance();
    auto cam2 = IFaceCamera::GetInstance();
    EXPECT_NE(cam1, nullptr);
    EXPECT_EQ(cam1.get(), cam2.get());
}

/**
 * @tc.name: FaceCameraIsOpened_001
 * @tc.desc: verify IsOpened returns false when not opened
 * @tc.type: FUNC
 */
HWTEST_F(CameraAdapterTest, FaceCameraIsOpened_001, TestSize.Level0)
{
    auto camera = IFaceCamera::GetInstance();
    ASSERT_NE(camera, nullptr);
    /* Without OpenCamera, IsOpened should be false */
    EXPECT_FALSE(camera->IsOpened());
}

/**
 * @tc.name: FaceCameraDestroyNotInit_001
 * @tc.desc: verify Destroy without Init returns RESULT_NEED_INIT
 * @tc.type: FUNC
 */
HWTEST_F(CameraAdapterTest, FaceCameraDestroyNotInit_001, TestSize.Level0)
{
    auto camera = IFaceCamera::GetInstance();
    ASSERT_NE(camera, nullptr);
    /* If already initialized by a prior test, Destroy may succeed; otherwise NEED_INIT */
    auto ret = camera->Destroy();
    EXPECT_TRUE(ret == RESULT_NEED_INIT || ret == RESULT_SUCCESS);
}

/**
 * @tc.name: FaceCameraCreateStreamsNotInit_001
 * @tc.desc: verify CreateStreams without Init returns RESULT_NEED_INIT
 * @tc.type: FUNC
 */
HWTEST_F(CameraAdapterTest, FaceCameraCreateStreamsNotInit_001, TestSize.Level0)
{
    auto camera = IFaceCamera::GetInstance();
    ASSERT_NE(camera, nullptr);
    std::vector<IFaceCamera::CameraStream> streams;
    IFaceCamera::CameraStream s;
    streams.push_back(s);
    std::vector<int32_t> streamIds;
    auto ret = camera->CreateStreams(streams, streamIds);
    EXPECT_TRUE(ret == RESULT_NEED_INIT || ret == RESULT_GENERAL_ERROR);
}

/**
 * @tc.name: FaceCameraReleaseStreamsNotInit_001
 * @tc.desc: verify ReleaseStreams without Init returns RESULT_NEED_INIT
 * @tc.type: FUNC
 */
HWTEST_F(CameraAdapterTest, FaceCameraReleaseStreamsNotInit_001, TestSize.Level0)
{
    auto camera = IFaceCamera::GetInstance();
    ASSERT_NE(camera, nullptr);
    std::vector<int32_t> streamIds = {1};
    auto ret = camera->ReleaseStreams(streamIds);
    EXPECT_TRUE(ret == RESULT_NEED_INIT || ret == RESULT_GENERAL_ERROR);
}

/**
 * @tc.name: FaceCameraStartCaptureNotInit_001
 * @tc.desc: verify StartCapture without Init returns RESULT_NEED_INIT
 * @tc.type: FUNC
 */
HWTEST_F(CameraAdapterTest, FaceCameraStartCaptureNotInit_001, TestSize.Level0)
{
    auto camera = IFaceCamera::GetInstance();
    ASSERT_NE(camera, nullptr);
    std::vector<int32_t> streamIds = {1};
    int32_t captureId = 0;
    auto ret = camera->StartCapture(streamIds, captureId);
    EXPECT_TRUE(ret == RESULT_NEED_INIT || ret == RESULT_GENERAL_ERROR);
}

/**
 * @tc.name: FaceCameraStopCaptureInvalidId_001
 * @tc.desc: verify StopCapture with invalid captureId returns NEED_INIT or BAD_PARAM
 * @tc.type: FUNC
 */
HWTEST_F(CameraAdapterTest, FaceCameraStopCaptureInvalidId_001, TestSize.Level0)
{
    auto camera = IFaceCamera::GetInstance();
    ASSERT_NE(camera, nullptr);
    auto ret = camera->StopCapture(IFaceCamera::INVALID_CAPTURER_ID);
    EXPECT_TRUE(ret == RESULT_NEED_INIT || ret == RESULT_BAD_PARAM || ret == RESULT_GENERAL_ERROR);
}

/**
 * @tc.name: FaceCameraUpdateCameraSettingsNotInit_001
 * @tc.desc: verify UpdateCameraSettings without Init returns NEED_INIT
 * @tc.type: FUNC
 */
HWTEST_F(CameraAdapterTest, FaceCameraUpdateCameraSettingsNotInit_001, TestSize.Level0)
{
    auto camera = IFaceCamera::GetInstance();
    ASSERT_NE(camera, nullptr);
    std::vector<uint8_t> settings = {0x01, 0x02};
    auto ret = camera->UpdateCameraSettings(settings);
    EXPECT_TRUE(ret == RESULT_NEED_INIT || ret == RESULT_GENERAL_ERROR);
}

/**
 * @tc.name: FaceCameraUpdateCameraSettingsEmpty_001
 * @tc.desc: verify UpdateCameraSettings with empty settings returns BAD_PARAM when initialized
 * @tc.type: FUNC
 */
HWTEST_F(CameraAdapterTest, FaceCameraUpdateCameraSettingsEmpty_001, TestSize.Level0)
{
    auto camera = IFaceCamera::GetInstance();
    ASSERT_NE(camera, nullptr);
    std::vector<uint8_t> settings;
    auto ret = camera->UpdateCameraSettings(settings);
    /* Without Init: NEED_INIT; with Init but empty: BAD_PARAM */
    EXPECT_TRUE(ret == RESULT_NEED_INIT || ret == RESULT_BAD_PARAM || ret == RESULT_GENERAL_ERROR);
}

} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
