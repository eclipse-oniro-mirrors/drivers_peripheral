/*
 * Copyright (c) 2021-2024 Huawei Device Co., Ltd.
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
#include <string>
#include <vector>
#include "camera_host_vdi_impl.h"
#include "camera_host_config.h"
#include "camera_metadata_info.h"

using namespace OHOS::Camera;
using OHOS::Camera::CameraHostConfig;
using OHOS::Camera::CameraHostVdiImpl;
using OHOS::Camera::CameraDeviceVdiImpl;
using OHOS::Camera::CameraAbility;
using OHOS::Camera::CameraMetadata;
using OHOS::Camera::FindCameraMetadataItem;
using OHOS::Camera::RetCode;
using OHOS::Camera::RC_OK;
using OHOS::Camera::RC_ERROR;

namespace {
constexpr size_t TEST_ITEM_CAPACITY = 10;
constexpr size_t TEST_DATA_CAPACITY = 1024;
constexpr int32_t TEST_CAMERA_SENSOR_ORIENTATION = 270;

std::shared_ptr<CameraAbility> MakePhysicalAbility(uint8_t position)
{
    auto ability = std::make_shared<CameraMetadata>(TEST_ITEM_CAPACITY, TEST_DATA_CAPACITY);
    if (ability == nullptr) {
        return nullptr;
    }
    ability->addEntry(OHOS_ABILITY_CAMERA_POSITION, &position, 1);
    uint8_t connectionType = OHOS_CAMERA_CONNECTION_TYPE_USB_PLUGIN;
    ability->addEntry(OHOS_ABILITY_CAMERA_CONNECTION_TYPE, &connectionType, 1);
    int32_t orientation = TEST_CAMERA_SENSOR_ORIENTATION;
    ability->addEntry(OHOS_SENSOR_ORIENTATION, &orientation, 1);
    return ability;
}

class VirtualCameraTest : public testing::Test {
protected:
    void SetUp() override {}
    void TearDown() override {}
};

TEST_F(VirtualCameraTest, GenerateVirtualAbility_PositionFrontToBack)
{
    auto physical = MakePhysicalAbility(OHOS_CAMERA_POSITION_FRONT);
    EXPECT_NE(physical, nullptr);

    CameraHostConfig *config = CameraHostConfig::GetInstance();
    EXPECT_NE(config, nullptr);

    auto virtualAbility = config->GenerateVirtualAbility(physical);
    EXPECT_NE(virtualAbility, nullptr);

    camera_metadata_item_t posItem;
    int ret = FindCameraMetadataItem(virtualAbility->get(), OHOS_ABILITY_CAMERA_POSITION, &posItem);
    EXPECT_EQ(ret, CAM_META_SUCCESS);
    EXPECT_EQ(posItem.data.u8[0], static_cast<uint8_t>(OHOS_CAMERA_POSITION_BACK));

    ret = FindCameraMetadataItem(physical->get(), OHOS_ABILITY_CAMERA_POSITION, &posItem);
    EXPECT_EQ(ret, CAM_META_SUCCESS);
    EXPECT_EQ(posItem.data.u8[0], static_cast<uint8_t>(OHOS_CAMERA_POSITION_FRONT));

    camera_metadata_item_t connItem;
    ret = FindCameraMetadataItem(virtualAbility->get(), OHOS_ABILITY_CAMERA_CONNECTION_TYPE, &connItem);
    EXPECT_EQ(ret, CAM_META_SUCCESS);
    EXPECT_EQ(connItem.data.u8[0], static_cast<uint8_t>(OHOS_CAMERA_CONNECTION_TYPE_USB_PLUGIN));

    camera_metadata_item_t orientItem;
    ret = FindCameraMetadataItem(virtualAbility->get(), OHOS_SENSOR_ORIENTATION, &orientItem);
    EXPECT_EQ(ret, CAM_META_SUCCESS);
    EXPECT_EQ(orientItem.data.i32[0], TEST_CAMERA_SENSOR_ORIENTATION);
}

TEST_F(VirtualCameraTest, GenerateVirtualAbility_PositionBackToFront)
{
    auto physical = MakePhysicalAbility(OHOS_CAMERA_POSITION_BACK);
    EXPECT_NE(physical, nullptr);

    CameraHostConfig *config = CameraHostConfig::GetInstance();
    EXPECT_NE(config, nullptr);

    auto virtualAbility = config->GenerateVirtualAbility(physical);
    EXPECT_NE(virtualAbility, nullptr);

    camera_metadata_item_t posItem;
    int ret = FindCameraMetadataItem(virtualAbility->get(), OHOS_ABILITY_CAMERA_POSITION, &posItem);
    EXPECT_EQ(ret, CAM_META_SUCCESS);
    EXPECT_EQ(posItem.data.u8[0], static_cast<uint8_t>(OHOS_CAMERA_POSITION_FRONT));
}

TEST_F(VirtualCameraTest, GenerateVirtualAbility_NullInput)
{
    CameraHostConfig *config = CameraHostConfig::GetInstance();
    EXPECT_NE(config, nullptr);
    auto result = config->GenerateVirtualAbility(nullptr);
    EXPECT_EQ(result, nullptr);
}

TEST_F(VirtualCameraTest, AddVirtualCamera_WritesThreeMaps)
{
    CameraHostConfig *config = CameraHostConfig::GetInstance();
    EXPECT_NE(config, nullptr);

    auto physical = MakePhysicalAbility(OHOS_CAMERA_POSITION_FRONT);
    EXPECT_NE(physical, nullptr);

    std::string virtualId = "test-vc-add-001";
    std::string physicalId = "test-vc-phy-001";
    std::vector<std::string> phyIds = {"CAMERA_FIRST"};

    RetCode rc = config->AddCameraId(physicalId, phyIds, physical);
    EXPECT_EQ(rc, RC_OK);
    RetCode vrc = config->AddVirtualCamera(virtualId, physicalId, physical);
    EXPECT_EQ(vrc, RC_OK);
    EXPECT_TRUE(config->IsVirtualCamera(virtualId));
    EXPECT_FALSE(config->IsVirtualCamera(physicalId));
    EXPECT_EQ(config->GetPhysicalCameraId(virtualId), physicalId);
    EXPECT_EQ(config->GetVirtualIdByPhysicalId(physicalId), virtualId);

    std::shared_ptr<CameraAbility> vAbility;
    rc = config->GetCameraAbility(virtualId, vAbility);
    EXPECT_EQ(rc, RC_OK);
    EXPECT_NE(vAbility, nullptr);
    camera_metadata_item_t posItem;
    int ret = FindCameraMetadataItem(vAbility->get(), OHOS_ABILITY_CAMERA_POSITION, &posItem);
    EXPECT_EQ(ret, CAM_META_SUCCESS);
    EXPECT_EQ(posItem.data.u8[0], static_cast<uint8_t>(OHOS_CAMERA_POSITION_BACK));

    config->RemoveVirtualCamera(virtualId);
    EXPECT_FALSE(config->IsVirtualCamera(virtualId));
    std::shared_ptr<CameraAbility> abilityAfterRemove;
    rc = config->GetCameraAbility(virtualId, abilityAfterRemove);
    EXPECT_NE(rc, RC_OK);
    config->SubtractCameraId(std::vector<std::string>{"CAMERA_FIRST"});
}

TEST_F(VirtualCameraTest, AddVirtualCamera_DuplicateReturnsError)
{
    CameraHostConfig *config = CameraHostConfig::GetInstance();
    EXPECT_NE(config, nullptr);

    auto physical = MakePhysicalAbility(OHOS_CAMERA_POSITION_FRONT);
    EXPECT_NE(physical, nullptr);

    std::string virtualId = "test-vc-dup-001";
    std::string physicalId = "test-vc-dup-phy-001";
    std::vector<std::string> phyIds = {"CAMERA_SECOND"};

    RetCode rc = config->AddCameraId(physicalId, phyIds, physical);
    EXPECT_EQ(rc, RC_OK);

    RetCode rc1 = config->AddVirtualCamera(virtualId, physicalId, physical);
    EXPECT_EQ(rc1, RC_OK);
    RetCode rc2 = config->AddVirtualCamera(virtualId, physicalId, physical);
    EXPECT_EQ(rc2, RC_ERROR);

    config->RemoveVirtualCamera(virtualId);
    config->SubtractCameraId(std::vector<std::string>{"CAMERA_SECOND"});
}

TEST_F(VirtualCameraTest, AddVirtualCamera_NotFoundReturnsEmpty)
{
    CameraHostConfig *config = CameraHostConfig::GetInstance();
    EXPECT_NE(config, nullptr);

    EXPECT_EQ(config->GetPhysicalCameraId("nonexistent-virtual-id"), std::string(""));
    EXPECT_EQ(config->GetVirtualIdByPhysicalId("nonexistent-physical-id"), std::string(""));
}

TEST_F(VirtualCameraTest, AddVirtualCamera_RemoveFromVector)
{
    CameraHostConfig *config = CameraHostConfig::GetInstance();
    EXPECT_NE(config, nullptr);

    std::string testId = "test-usb-rm-001";

    config->AddUsbCameraId(testId);
    EXPECT_TRUE(config->SearchUsbCameraId(testId));
    config->SubtractCameraId(testId);
    EXPECT_FALSE(config->SearchUsbCameraId(testId));
}

TEST_F(VirtualCameraTest, SubtractUsbCameraId_NonExistNoCrash)
{
    CameraHostConfig *config = CameraHostConfig::GetInstance();
    EXPECT_NE(config, nullptr);
    config->SubtractCameraId("nonexistent-usb-id");
    SUCCEED();
}

TEST_F(VirtualCameraTest, GenerateVirtualLogicalCameraId_NamingAndSingleInstance)
{
    CameraHostConfig *config = CameraHostConfig::GetInstance();
    EXPECT_NE(config, nullptr);

    EXPECT_EQ(config->GenerateVirtualLogicalCameraId("usb-test-cam"), std::string("usb-test-cam&id=v1"));
    EXPECT_EQ(config->GenerateVirtualLogicalCameraId(""), std::string("lcam00v1"));

    auto physical = MakePhysicalAbility(OHOS_CAMERA_POSITION_FRONT);
    EXPECT_NE(physical, nullptr);

    std::string physicalId = "usb-test-cam&id=1";
    EXPECT_EQ(config->AddCameraId(physicalId, {"CAMERA_FIRST"}, physical), RC_OK);
    EXPECT_EQ(config->AddVirtualCamera("usb-test-cam&id=v1", physicalId, physical), RC_OK);

    config->RemoveVirtualCamera("usb-test-cam&id=v1");
    config->SubtractCameraId("CAMERA_FIRST");
}

TEST_F(VirtualCameraTest, RebuildVirtualCamera_NoPhysicalReturnsEmpty)
{
    CameraHostConfig *config = CameraHostConfig::GetInstance();
    EXPECT_NE(config, nullptr);
    EXPECT_EQ(config->RebuildVirtualCamera(), std::string(""));
}

TEST_F(VirtualCameraTest, RebuildVirtualCamera_AssignsLowestLogicalOwner)
{
    CameraHostConfig *config = CameraHostConfig::GetInstance();
    EXPECT_NE(config, nullptr);
    auto ability = MakePhysicalAbility(OHOS_CAMERA_POSITION_FRONT);
    EXPECT_NE(ability, nullptr);

    EXPECT_EQ(config->AddCameraId("lcam002", {"CAMERA_SECOND"}, ability), RC_OK);
    EXPECT_EQ(config->AddCameraId("lcam003", {"CAMERA_THIRD"}, ability), RC_OK);

    std::string newVirtualId = config->RebuildVirtualCamera();
    EXPECT_EQ(newVirtualId, std::string("lcam00v1"));
    EXPECT_TRUE(config->IsVirtualCamera(newVirtualId));
    EXPECT_EQ(config->GetPhysicalCameraId(newVirtualId), std::string("lcam002"));

    config->RemoveVirtualCamera(newVirtualId);
    config->SubtractCameraId(std::vector<std::string>{"CAMERA_SECOND"});
    config->SubtractCameraId(std::vector<std::string>{"CAMERA_THIRD"});
}

TEST_F(VirtualCameraTest, RebuildVirtualCamera_KeepsExistingVirtual)
{
    CameraHostConfig *config = CameraHostConfig::GetInstance();
    EXPECT_NE(config, nullptr);
    auto ability = MakePhysicalAbility(OHOS_CAMERA_POSITION_FRONT);
    EXPECT_NE(ability, nullptr);

    EXPECT_EQ(config->AddCameraId("lcam001", {"CAMERA_FIRST"}, ability), RC_OK);
    EXPECT_EQ(config->AddVirtualCamera("lcam00v1", "lcam001", ability), RC_OK);
    EXPECT_EQ(config->RebuildVirtualCamera(), std::string(""));
    EXPECT_TRUE(config->IsVirtualCamera("lcam00v1"));
    EXPECT_EQ(config->GetPhysicalCameraId("lcam00v1"), std::string("lcam001"));

    config->RemoveVirtualCamera("lcam00v1");
    config->SubtractCameraId(std::vector<std::string>{"CAMERA_FIRST"});
}
}
