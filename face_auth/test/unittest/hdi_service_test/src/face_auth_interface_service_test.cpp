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

#include "face_auth_interface_service.h"

#include <gtest/gtest.h>
#include "iam_logger.h"

#undef LOG_TAG
#define LOG_TAG "FACE_AUTH_HDI_TEST"

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

class FaceAuthInterfaceServiceTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/**
 * @tc.name: FaceAuthInterfaceGetExecutorList_001
 * @tc.desc: verify GetExecutorList returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(FaceAuthInterfaceServiceTest, FaceAuthInterfaceGetExecutorList_001, TestSize.Level0)
{
    auto service = new (std::nothrow) FaceAuthInterfaceService();
    ASSERT_NE(service, nullptr);
    std::vector<sptr<IAllInOneExecutor>> executorList;
    EXPECT_EQ(service->GetExecutorList(executorList), HDF_SUCCESS);
    delete service;
}

/**
 * @tc.name: FaceAuthInterfaceGetExecutorList_002
 * @tc.desc: verify GetExecutorList returns non-empty list
 * @tc.type: FUNC
 */
HWTEST_F(FaceAuthInterfaceServiceTest, FaceAuthInterfaceGetExecutorList_002, TestSize.Level0)
{
    auto service = new (std::nothrow) FaceAuthInterfaceService();
    ASSERT_NE(service, nullptr);
    std::vector<sptr<IAllInOneExecutor>> executorList;
    service->GetExecutorList(executorList);
    EXPECT_FALSE(executorList.empty());
    delete service;
}

/**
 * @tc.name: FaceAuthInterfaceGetExecutorList_003
 * @tc.desc: verify GetExecutorList returns same size on multiple calls
 * @tc.type: FUNC
 */
HWTEST_F(FaceAuthInterfaceServiceTest, FaceAuthInterfaceGetExecutorList_003, TestSize.Level0)
{
    auto service = new (std::nothrow) FaceAuthInterfaceService();
    ASSERT_NE(service, nullptr);
    std::vector<sptr<IAllInOneExecutor>> executorList1;
    std::vector<sptr<IAllInOneExecutor>> executorList2;
    service->GetExecutorList(executorList1);
    service->GetExecutorList(executorList2);
    EXPECT_EQ(executorList1.size(), executorList2.size());
    delete service;
}

/**
 * @tc.name: FaceAuthInterfaceGetExecutorList_004
 * @tc.desc: verify obtained executor can call GetExecutorInfo
 * @tc.type: FUNC
 */
HWTEST_F(FaceAuthInterfaceServiceTest, FaceAuthInterfaceGetExecutorList_004, TestSize.Level0)
{
    auto service = new (std::nothrow) FaceAuthInterfaceService();
    ASSERT_NE(service, nullptr);
    std::vector<sptr<IAllInOneExecutor>> executorList;
    service->GetExecutorList(executorList);
    ASSERT_FALSE(executorList.empty());
    ExecutorInfo executorInfo;
    EXPECT_EQ(executorList[0]->GetExecutorInfo(executorInfo), HDF_SUCCESS);
    delete service;
}

/**
 * @tc.name: FaceAuthInterfaceSetBufferProducer_001
 * @tc.desc: verify SetBufferProducer returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(FaceAuthInterfaceServiceTest, FaceAuthInterfaceSetBufferProducer_001, TestSize.Level0)
{
    auto service = new (std::nothrow) FaceAuthInterfaceService();
    ASSERT_NE(service, nullptr);
    EXPECT_EQ(service->SetBufferProducer(nullptr), HDF_SUCCESS);
    delete service;
}

/**
 * @tc.name: FaceAuthInterfaceSetCameraController_001
 * @tc.desc: verify SetCameraController returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(FaceAuthInterfaceServiceTest, FaceAuthInterfaceSetCameraController_001, TestSize.Level0)
{
    auto service = new (std::nothrow) FaceAuthInterfaceService();
    ASSERT_NE(service, nullptr);
    EXPECT_EQ(service->SetCameraController(nullptr), HDF_SUCCESS);
    delete service;
}

/**
 * @tc.name: FaceAuthInterfaceGetCameraSettings_001
 * @tc.desc: verify GetCameraSettings returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(FaceAuthInterfaceServiceTest, FaceAuthInterfaceGetCameraSettings_001, TestSize.Level0)
{
    auto service = new (std::nothrow) FaceAuthInterfaceService();
    ASSERT_NE(service, nullptr);
    std::vector<uint8_t> cameraAbility = {0x01, 0x02};
    std::vector<uint8_t> cameraSettings;
    EXPECT_EQ(service->GetCameraSettings(1, cameraAbility, cameraSettings), HDF_SUCCESS);
    delete service;
}

/**
 * @tc.name: FaceAuthInterfaceSetCameraSecureSeqId_001
 * @tc.desc: verify SetCameraSecureSeqId returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(FaceAuthInterfaceServiceTest, FaceAuthInterfaceSetCameraSecureSeqId_001, TestSize.Level0)
{
    auto service = new (std::nothrow) FaceAuthInterfaceService();
    ASSERT_NE(service, nullptr);
    EXPECT_EQ(service->SetCameraSecureSeqId(1, 100), HDF_SUCCESS);
    delete service;
}

/**
 * @tc.name: FaceAuthInterfaceOnCameraError_001
 * @tc.desc: verify OnCameraError returns HDF_SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(FaceAuthInterfaceServiceTest, FaceAuthInterfaceOnCameraError_001, TestSize.Level0)
{
    auto service = new (std::nothrow) FaceAuthInterfaceService();
    ASSERT_NE(service, nullptr);
    EXPECT_EQ(service->OnCameraError(1, 0), HDF_SUCCESS);
    delete service;
}
} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
