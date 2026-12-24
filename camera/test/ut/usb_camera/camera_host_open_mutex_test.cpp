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
constexpr int32_t TEST_ORIENTATION = 270;

std::shared_ptr<CameraAbility> MakePhysicalAbility(uint8_t position)
{
    auto ability = std::make_shared<CameraMetadata>(TEST_ITEM_CAPACITY, TEST_DATA_CAPACITY);
    ability->addEntry(OHOS_ABILITY_CAMERA_POSITION, &position, 1);
    uint8_t connectionType = OHOS_CAMERA_CONNECTION_TYPE_USB_PLUGIN;
    ability->addEntry(OHOS_ABILITY_CAMERA_CONNECTION_TYPE, &connectionType, 1);
    int32_t orientation = TEST_ORIENTATION;
    ability->addEntry(OHOS_SENSOR_ORIENTATION, &orientation, 1);
    return ability;
}

class TestCameraDeviceVdiCallback : public ICameraDeviceVdiCallback {
public:
    TestCameraDeviceVdiCallback() = default;
    ~TestCameraDeviceVdiCallback() = default;
    int32_t OnError(VdiErrorType type, int32_t errorCode) override
    {
        (void)type;
        (void)errorCode;
        return 0;
    }

    int32_t OnResult(uint64_t timestamp, const std::vector<uint8_t> &result) override
    {
        (void)timestamp;
        (void)result;
        return 0;
    }
};
} // namespace

class CameraHostOpenMutexTest : public testing::Test {
protected:
    void SetUp() override
    {
        config_ = CameraHostConfig::GetInstance();
        EXPECT_NE(config_, nullptr);
        ability_ = MakePhysicalAbility(OHOS_CAMERA_POSITION_FRONT);
        EXPECT_NE(ability_, nullptr);
        auto rawCallback = new (std::nothrow) TestCameraDeviceVdiCallback();
        EXPECT_NE(rawCallback, nullptr);
        callback_ = rawCallback;
    }

    void TearDown() override
    {
        if (!virtualId_.empty()) {
            config_->RemoveVirtualCamera(virtualId_);
            virtualId_.clear();
        }
        if (!physicalId_.empty()) {
            config_->SubtractCameraId(physicalId_);
            physicalId_.clear();
        }
        hardwareId_.clear();
    }

    void RegisterPhysicalCamera(CameraHostVdiImpl &host, const std::string &physicalId)
    {
        physicalId_ = physicalId;
        hardwareId_ = physicalId + "-hw";
        RetCode rc = config_->AddCameraId(physicalId_, {hardwareId_}, ability_);

        EXPECT_EQ(rc, RC_OK);
        host.cameraDeviceMap_[physicalId_] =
            std::make_shared<CameraDeviceVdiImpl>(physicalId_, std::shared_ptr<IPipelineCore>());
    }

    void RegisterCameraPair(
        CameraHostVdiImpl &host, const std::string &physicalId, const std::string &virtualId = "")
    {
        RegisterPhysicalCamera(host, physicalId);
        if (virtualId.empty()) {
            return;
        }
        virtualId_ = virtualId;
        RetCode rc = config_->AddCameraId(virtualId_, {hardwareId_}, ability_);

        EXPECT_EQ(rc, RC_OK);
        host.cameraDeviceMap_[virtualId_] =
            std::make_shared<CameraDeviceVdiImpl>(virtualId_, std::shared_ptr<IPipelineCore>());
    }

    void SetDeviceStatus(CameraHostVdiImpl &host, const std::string &id, bool opened)
    {
        host.cameraDeviceMap_[id]->SetStatus(opened);
    }

    bool IsDeviceOpened(CameraHostVdiImpl &host, const std::string &id)
    {
        return host.cameraDeviceMap_[id]->IsOpened();
    }

    bool IsDeviceInMap(CameraHostVdiImpl &host, const std::string &id)
    {
        return host.cameraDeviceMap_.find(id) != host.cameraDeviceMap_.end();
    }

    void SetDeviceNull(CameraHostVdiImpl &host, const std::string &id)
    {
        host.cameraDeviceMap_[id] = nullptr;
    }

    CameraHostConfig *config_ = nullptr;
    std::shared_ptr<CameraAbility> ability_ = nullptr;
    OHOS::sptr<TestCameraDeviceVdiCallback> callback_ = nullptr;
    std::string physicalId_;
    std::string virtualId_;
    std::string hardwareId_;
};

TEST_F(CameraHostOpenMutexTest, OpenCamera_TargetAlreadyOpened_ReturnsMethodNotSupported)
{
    CameraHostVdiImpl host;
    RegisterCameraPair(host, "ut-open-phy-001", "ut-open-vir-001");
    SetDeviceStatus(host, physicalId_, true);

    OHOS::sptr<ICameraDeviceVdi> device = nullptr;
    int32_t rc = host.OpenCamera(physicalId_, callback_, device);
    EXPECT_EQ(rc, static_cast<int32_t>(METHOD_NOT_SUPPORTED));
    EXPECT_EQ(device, nullptr);
}

TEST_F(CameraHostOpenMutexTest, OpenCamera_PhysicalOpenedThenOpenVirtual_ReturnsMethodNotSupported)
{
    CameraHostVdiImpl host;
    RegisterCameraPair(host, "ut-open-phy-002", "ut-open-vir-002");
    SetDeviceStatus(host, physicalId_, true);

    OHOS::sptr<ICameraDeviceVdi> device = nullptr;
    int32_t rc = host.OpenCamera(virtualId_, callback_, device);
    EXPECT_EQ(rc, static_cast<int32_t>(METHOD_NOT_SUPPORTED));
    EXPECT_EQ(device, nullptr);
    EXPECT_FALSE(IsDeviceOpened(host, virtualId_));
}

TEST_F(CameraHostOpenMutexTest, OpenCamera_VirtualOpenedThenOpenPhysical_ReturnsMethodNotSupported)
{
    CameraHostVdiImpl host;
    RegisterCameraPair(host, "ut-open-phy-003", "ut-open-vir-003");
    SetDeviceStatus(host, virtualId_, true);

    OHOS::sptr<ICameraDeviceVdi> device = nullptr;
    int32_t rc = host.OpenCamera(physicalId_, callback_, device);
    EXPECT_EQ(rc, static_cast<int32_t>(METHOD_NOT_SUPPORTED));
    EXPECT_EQ(device, nullptr);
    EXPECT_FALSE(IsDeviceOpened(host, physicalId_));
}

TEST_F(CameraHostOpenMutexTest, OpenCamera_PhysicalFirstOpen_ReturnsNoError)
{
    CameraHostVdiImpl host;
    RegisterCameraPair(host, "ut-open-phy-004", "ut-open-vir-004");

    OHOS::sptr<ICameraDeviceVdi> device = nullptr;
    int32_t rc = host.OpenCamera(physicalId_, callback_, device);
    EXPECT_EQ(rc, static_cast<int32_t>(OHOS::VDI::Camera::V1_0::NO_ERROR));
    EXPECT_NE(device, nullptr);
    EXPECT_TRUE(IsDeviceOpened(host, physicalId_));
}

TEST_F(CameraHostOpenMutexTest, OpenCamera_VirtualFirstOpenWithClosedPeer_ReturnsNoError)
{
    CameraHostVdiImpl host;
    RegisterCameraPair(host, "ut-open-phy-005", "ut-open-vir-005");

    OHOS::sptr<ICameraDeviceVdi> device = nullptr;
    int32_t rc = host.OpenCamera(virtualId_, callback_, device);
    EXPECT_EQ(rc, static_cast<int32_t>(OHOS::VDI::Camera::V1_0::NO_ERROR));
    EXPECT_NE(device, nullptr);
    EXPECT_TRUE(IsDeviceOpened(host, virtualId_));
    EXPECT_FALSE(IsDeviceOpened(host, physicalId_));
}

TEST_F(CameraHostOpenMutexTest, OpenCamera_NullCallback_ReturnsInvalidArgument)
{
    CameraHostVdiImpl host;
    RegisterCameraPair(host, "ut-open-phy-006");

    OHOS::sptr<ICameraDeviceVdi> device = nullptr;
    OHOS::sptr<TestCameraDeviceVdiCallback> nullCallback = nullptr;
    int32_t rc = host.OpenCamera(physicalId_, nullCallback, device);
    EXPECT_EQ(rc, static_cast<int32_t>(INVALID_ARGUMENT));
    EXPECT_EQ(device, nullptr);
}

TEST_F(CameraHostOpenMutexTest, OpenCamera_UnpairedCameraFirstOpen_ReturnsNoError)
{
    CameraHostVdiImpl host;
    RegisterCameraPair(host, "ut-open-phy-007");
    EXPECT_EQ(config_->GetVirtualIdByPhysicalId(physicalId_), std::string(""));

    OHOS::sptr<ICameraDeviceVdi> device = nullptr;
    int32_t rc = host.OpenCamera(physicalId_, callback_, device);
    EXPECT_EQ(rc, static_cast<int32_t>(OHOS::VDI::Camera::V1_0::NO_ERROR));
    EXPECT_NE(device, nullptr);
    EXPECT_TRUE(IsDeviceOpened(host, physicalId_));
}

TEST_F(CameraHostOpenMutexTest, OpenCamera_PeerNotInDeviceMap_FirstOpenSuccess)
{
    CameraHostVdiImpl host;
    RegisterCameraPair(host, "ut-open-phy-008");
    virtualId_ = "ut-open-vir-008";
    RetCode rc = config_->AddVirtualCamera(virtualId_, physicalId_, ability_);
    EXPECT_EQ(rc, static_cast<int32_t>(RC_OK));
    EXPECT_FALSE(IsDeviceInMap(host, virtualId_));

    OHOS::sptr<ICameraDeviceVdi> device = nullptr;
    int32_t openRc = host.OpenCamera(physicalId_, callback_, device);
    EXPECT_EQ(openRc, static_cast<int32_t>(OHOS::VDI::Camera::V1_0::NO_ERROR));
    EXPECT_NE(device, nullptr);
    EXPECT_TRUE(IsDeviceOpened(host, physicalId_));
}

TEST_F(CameraHostOpenMutexTest, OpenCamera_NullPeerEntry_FirstOpenSuccess)
{
    CameraHostVdiImpl host;
    RegisterCameraPair(host, "ut-open-phy-009");
    virtualId_ = "ut-open-vir-009";
    RetCode rc = config_->AddVirtualCamera(virtualId_, physicalId_, ability_);
    EXPECT_EQ(rc, static_cast<int32_t>(RC_OK));
    SetDeviceNull(host, virtualId_);

    OHOS::sptr<ICameraDeviceVdi> device = nullptr;
    int32_t openRc = host.OpenCamera(physicalId_, callback_, device);
    EXPECT_EQ(openRc, static_cast<int32_t>(OHOS::VDI::Camera::V1_0::NO_ERROR));
    EXPECT_NE(device, nullptr);
    EXPECT_TRUE(IsDeviceOpened(host, physicalId_));
}


