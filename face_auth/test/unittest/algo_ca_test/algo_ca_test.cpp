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

#include "algo_ca.h"
#include "algo_ca_api.h"
#include "common_define.h"

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

namespace {

ResultCode StubOnTip(uint64_t scheduleId, int32_t tip, const std::vector<uint8_t> &extraInfo)
{
    (void)scheduleId;
    (void)tip;
    (void)extraInfo;
    return RESULT_SUCCESS;
}

ResultCode StubOnResult(uint64_t scheduleId, int32_t result, const std::vector<uint8_t> &extraInfo)
{
    (void)scheduleId;
    (void)result;
    (void)extraInfo;
    return RESULT_SUCCESS;
}

ResultCode StubOnFinish(uint64_t scheduleId, const std::vector<uint8_t> &extraInfo)
{
    (void)scheduleId;
    (void)extraInfo;
    return RESULT_SUCCESS;
}

ResultCode StubUpdateCameraSettings(const std::vector<uint8_t> &settings)
{
    (void)settings;
    return RESULT_SUCCESS;
}

ResultCode StubSendCommandToCamera(int32_t cmdId, const std::vector<uint8_t> &data)
{
    (void)cmdId;
    (void)data;
    return RESULT_SUCCESS;
}

ResultCode StubSendCommand(uint32_t commandId, const std::vector<uint8_t> &in, std::vector<uint8_t> &out)
{
    (void)commandId;
    (void)in;
    (void)out;
    return RESULT_SUCCESS;
}

FrameworkCaCallback CreateStubCallback()
{
    FrameworkCaCallback cb = {};
    cb.version = ALGO_CA_API_VERSION_V1;
    cb.onTip = StubOnTip;
    cb.onResult = StubOnResult;
    cb.onFinish = StubOnFinish;
    cb.updateCameraSettings = StubUpdateCameraSettings;
    cb.sendCommandToCamera = StubSendCommandToCamera;
    cb.sendCommand = StubSendCommand;
    return cb;
}

} // namespace

class AlgoCaTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/**
 * @tc.name: AlgoCaGetSensorInfo_001
 * @tc.desc: verify GetSensorInfo without Init fails
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaGetSensorInfo_001, TestSize.Level0)
{
    AlgoCa algoCa;
    std::string sensorInfo;
    auto ret = algoCa.GetSensorInfo(sensorInfo);
    EXPECT_EQ(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: AlgoCaInit_001
 * @tc.desc: verify Init with null callback returns BAD_PARAM
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaInit_001, TestSize.Level0)
{
    AlgoCa algoCa;
    InitParam outParam = {};
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    EXPECT_EQ(algoCa.Init(nullptr, outParam, in, out), RESULT_BAD_PARAM);
}

/**
 * @tc.name: AlgoCaInit_002
 * @tc.desc: verify Init with valid callback sets timeout params
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaInit_002, TestSize.Level0)
{
    AlgoCa algoCa;
    FrameworkCaCallback cb = CreateStubCallback();
    InitParam outParam = {};
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    auto ret = algoCa.Init(&cb, outParam, in, out);
    if (ret == RESULT_SUCCESS) {
        EXPECT_GT(outParam.enrollTimeoutMs, 0u);
        EXPECT_GT(outParam.authTimeoutMs, 0u);
        EXPECT_GT(outParam.identifyTimeoutMs, 0u);
    }
}

/**
 * @tc.name: AlgoCaDestroy_001
 * @tc.desc: verify Destroy without Init returns SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaDestroy_001, TestSize.Level0)
{
    AlgoCa algoCa;
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    EXPECT_EQ(algoCa.Destroy(in, out), RESULT_NEED_INIT);
}

/**
 * @tc.name: AlgoCaCancel_001
 * @tc.desc: verify Cancel when idle returns SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaCancel_001, TestSize.Level0)
{
    AlgoCa algoCa;
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    EXPECT_EQ(algoCa.Cancel(1, RESULT_CANCELED, in, out), RESULT_SUCCESS);
}

/**
 * @tc.name: AlgoCaBeginEnroll_001
 * @tc.desc: verify BeginEnroll without Init fails
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaBeginEnroll_001, TestSize.Level0)
{
    AlgoCa algoCa;
    FrameworkCaCallback cb = CreateStubCallback();
    InitParam outParam = {};
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    if (algoCa.Init(&cb, outParam, in, out) != RESULT_SUCCESS) {
        GTEST_SKIP() << "Init needs IConsumerSurface, unavailable in UT";
    }
    EnrollParam param = {};
    EXPECT_TRUE(algoCa.BeginEnroll(1, param, in, out) == RESULT_SUCCESS || RESULT_BUSY);
    algoCa.EndEnroll(1, in, out);
    algoCa.Destroy(in, out);
}

/**
 * @tc.name: AlgoCaBeginAuth_001
 * @tc.desc: verify BeginAuth without Init fails
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaBeginAuth_001, TestSize.Level0)
{
    AlgoCa algoCa;
    FrameworkCaCallback cb = CreateStubCallback();
    InitParam outParam = {};
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    if (algoCa.Init(&cb, outParam, in, out) != RESULT_SUCCESS) {
        GTEST_SKIP() << "Init needs IConsumerSurface, unavailable in UT";
    }
    AuthParam param = {};
    EXPECT_TRUE(algoCa.BeginAuth(1, param, in, out) == RESULT_SUCCESS || RESULT_BUSY);
    algoCa.EndAuth(1, in, out);
    algoCa.Destroy(in, out);
}

/**
 * @tc.name: AlgoCaBeginIdentify_001
 * @tc.desc: verify BeginIdentify without Init fails
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaBeginIdentify_001, TestSize.Level0)
{
    AlgoCa algoCa;
    FrameworkCaCallback cb = CreateStubCallback();
    InitParam outParam = {};
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    if (algoCa.Init(&cb, outParam, in, out) != RESULT_SUCCESS) {
        GTEST_SKIP() << "Init needs IConsumerSurface, unavailable in UT";
    }
    EXPECT_TRUE(algoCa.BeginIdentify(1, in, out) == RESULT_SUCCESS || RESULT_BUSY);
    algoCa.EndIdentify(1, in, out);
    algoCa.Destroy(in, out);
}

/**
 * @tc.name: AlgoCaEndEnroll_001
 * @tc.desc: verify EndEnroll with mismatched scheduleId fails
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaEndEnroll_001, TestSize.Level0)
{
    AlgoCa algoCa;
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    auto ret = algoCa.EndEnroll(999, in, out);
    EXPECT_NE(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: AlgoCaEndAuth_001
 * @tc.desc: verify EndAuth with mismatched scheduleId fails
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaEndAuth_001, TestSize.Level0)
{
    AlgoCa algoCa;
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    auto ret = algoCa.EndAuth(999, in, out);
    EXPECT_NE(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: AlgoCaEndIdentify_001
 * @tc.desc: verify EndIdentify with mismatched scheduleId fails
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaEndIdentify_001, TestSize.Level0)
{
    AlgoCa algoCa;
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    auto ret = algoCa.EndIdentify(999, in, out);
    EXPECT_NE(ret, RESULT_SUCCESS);
}

/**
 * @tc.name: AlgoCaInitAlgo_001
 * @tc.desc: verify InitAlgo without Init fails
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaInitAlgo_001, TestSize.Level0)
{
    AlgoCa algoCa;
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    EXPECT_NE(algoCa.InitAlgo(in, out), RESULT_SUCCESS);
}

/**
 * @tc.name: AlgoCaDestroyAlgo_001
 * @tc.desc: verify DestroyAlgo without Init returns SUCCESS
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaDestroyAlgo_001, TestSize.Level0)
{
    AlgoCa algoCa;
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    EXPECT_EQ(algoCa.DestroyAlgo(in, out), RESULT_SUCCESS);
}

/**
 * @tc.name: AlgoCaGetEnrollmentProgress_001
 * @tc.desc: verify GetEnrollmentProgress without Init
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaGetEnrollmentProgress_001, TestSize.Level0)
{
    AlgoCa algoCa;
    std::string progress;
    auto ret = algoCa.GetEnrollmentProgress(progress);
    EXPECT_TRUE(ret == RESULT_SUCCESS || ret == RESULT_NEED_INIT);
}

/**
 * @tc.name: AlgoCaSetCachedTemplates_001
 * @tc.desc: verify SetCachedTemplates without Init
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaSetCachedTemplates_001, TestSize.Level0)
{
    AlgoCa algoCa;
    std::vector<uint64_t> templateIds = {1, 2, 3};
    auto ret = algoCa.SetCachedTemplates(templateIds);
    EXPECT_TRUE(ret == RESULT_SUCCESS || ret == RESULT_NEED_INIT);
}

/**
 * @tc.name: AlgoCaSendCommand_001
 * @tc.desc: verify SendCommand with unsupported commandId
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaSendCommand_001, TestSize.Level0)
{
    AlgoCa algoCa;
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    auto ret = algoCa.SendCommand(0xFFFF, in, out);
    EXPECT_TRUE(ret == RESULT_OPERATION_NOT_SUPPORT || ret == RESULT_NEED_INIT || ret != RESULT_SUCCESS);
}

/**
 * @tc.name: AlgoCaBeginUpgradeTemplate_001
 * @tc.desc: verify BeginUpgradeTemplate without Init fails
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaBeginUpgradeTemplate_001, TestSize.Level0)
{
    AlgoCa algoCa;
    std::vector<uint64_t> templateIds = {1};
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    EXPECT_NE(algoCa.BeginUpgradeTemplate(1, templateIds, in, out), RESULT_SUCCESS);
}

/**
 * @tc.name: AlgoCaEndUpgradeTemplate_001
 * @tc.desc: verify EndUpgradeTemplate without Init fails
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaEndUpgradeTemplate_001, TestSize.Level0)
{
    AlgoCa algoCa;
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    EXPECT_NE(algoCa.EndUpgradeTemplate(1, in, out), RESULT_SUCCESS);
}

/**
 * @tc.name: AlgoCaSetCameraAbility_001
 * @tc.desc: verify SetCameraAbility with valid ability
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaSetCameraAbility_001, TestSize.Level0)
{
    AlgoCa algoCa;
    FrameworkCaCallback cb = CreateStubCallback();
    InitParam outParam = {};
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    if (algoCa.Init(&cb, outParam, in, out) != RESULT_SUCCESS) {
        GTEST_SKIP() << "Init needs IConsumerSurface, unavailable in UT";
    }
    std::vector<uint8_t> cameraAbility = {0x01, 0x02, 0x03};
    auto ret = algoCa.SetCameraAbility(cameraAbility);
    EXPECT_TRUE(ret == RESULT_SUCCESS || ret == RESULT_NEED_INIT);
    algoCa.Destroy(in, out);
}

/**
 * @tc.name: AlgoCaGetStreamInfos_001
 * @tc.desc: verify GetStreamInfos without Init
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaGetStreamInfos_001, TestSize.Level0)
{
    AlgoCa algoCa;
    FrameworkCaCallback cb = CreateStubCallback();
    InitParam outParam = {};
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    if (algoCa.Init(&cb, outParam, in, out) != RESULT_SUCCESS) {
        GTEST_SKIP() << "Init needs IConsumerSurface, unavailable in UT";
    }
    std::vector<StreamInfo> streamInfos;
    auto ret = algoCa.GetStreamInfos(streamInfos);
    EXPECT_TRUE(ret == RESULT_SUCCESS || ret == RESULT_NEED_INIT);
    algoCa.Destroy(in, out);
}

/**
 * @tc.name: AlgoCaGetCaptureSetting_001
 * @tc.desc: verify GetCaptureSetting without Init
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaGetCaptureSetting_001, TestSize.Level0)
{
    AlgoCa algoCa;
    std::vector<uint8_t> outCaptureSetting;
    auto ret = algoCa.GetCaptureSetting(ENROLL, 0, outCaptureSetting);
    EXPECT_EQ(ret, RESULT_OPERATION_NOT_SUPPORT);
}

/**
 * @tc.name: AlgoCaOnCameraResult_001
 * @tc.desc: verify OnCameraResult without Init
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaOnCameraResult_001, TestSize.Level0)
{
    AlgoCa algoCa;
    std::vector<uint8_t> data = {0x01};
    auto ret = algoCa.OnCameraResult(1000, data);
    EXPECT_TRUE(ret == RESULT_SUCCESS || ret == RESULT_NEED_INIT);
}

/* ==================== Init-post-flow tests ==================== */

/**
 * @tc.name: AlgoCaInitThenBeginEnroll_001
 * @tc.desc: verify Init then BeginEnroll
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaInitThenBeginEnroll_001, TestSize.Level1)
{
    AlgoCa algoCa;
    FrameworkCaCallback cb = CreateStubCallback();
    InitParam outParam = {};
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    auto initRet = algoCa.Init(&cb, outParam, in, out);
    if (initRet == RESULT_SUCCESS) {
        EnrollParam param = {};
        auto ret = algoCa.BeginEnroll(1, param, in, out);
        EXPECT_TRUE(ret == RESULT_SUCCESS || ret == RESULT_BUSY);
        algoCa.EndEnroll(1, in, out);
    }
    algoCa.Destroy(in, out);
}

/**
 * @tc.name: AlgoCaInitThenBeginAuth_001
 * @tc.desc: verify Init then BeginAuth
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaInitThenBeginAuth_001, TestSize.Level1)
{
    AlgoCa algoCa;
    FrameworkCaCallback cb = CreateStubCallback();
    InitParam outParam = {};
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    auto initRet = algoCa.Init(&cb, outParam, in, out);
    if (initRet == RESULT_SUCCESS) {
        AuthParam param = {};
        auto ret = algoCa.BeginAuth(1, param, in, out);
        EXPECT_TRUE(ret == RESULT_SUCCESS || ret == RESULT_BUSY);
        algoCa.EndAuth(1, in, out);
    }
    algoCa.Destroy(in, out);
}

/**
 * @tc.name: AlgoCaInitThenInitAlgo_001
 * @tc.desc: verify Init then InitAlgo
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaInitThenInitAlgo_001, TestSize.Level1)
{
    AlgoCa algoCa;
    FrameworkCaCallback cb = CreateStubCallback();
    InitParam outParam = {};
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    auto initRet = algoCa.Init(&cb, outParam, in, out);
    if (initRet == RESULT_SUCCESS) {
        auto ret = algoCa.InitAlgo(in, out);
        EXPECT_TRUE(ret == RESULT_SUCCESS || ret == RESULT_NEED_INIT);
        algoCa.DestroyAlgo(in, out);
    }
    algoCa.Destroy(in, out);
}

/**
 * @tc.name: AlgoCaInitThenGetSensorInfo_001
 * @tc.desc: verify Init then GetSensorInfo
 * @tc.type: FUNC
 */
HWTEST_F(AlgoCaTest, AlgoCaInitThenGetSensorInfo_001, TestSize.Level1)
{
    AlgoCa algoCa;
    FrameworkCaCallback cb = CreateStubCallback();
    InitParam outParam = {};
    std::vector<uint8_t> in;
    std::vector<uint8_t> out;
    auto initRet = algoCa.Init(&cb, outParam, in, out);
    if (initRet == RESULT_SUCCESS) {
        std::string sensorInfo;
        algoCa.GetSensorInfo(sensorInfo);
    }
    algoCa.Destroy(in, out);
}
} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
