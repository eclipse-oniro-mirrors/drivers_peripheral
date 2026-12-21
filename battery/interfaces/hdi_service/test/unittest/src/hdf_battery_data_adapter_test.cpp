/*
 * Copyright (C) 2026 HiHope Open Source Organization .
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <gtest/gtest.h>
#include "hdf_battery_data_adapter.h"
#include "hdf_base.h"

namespace OHOS::HDI::Battery::Hdf {
namespace {
using namespace std::chrono_literals;
using Source = HdfBatteryDataAdapter::Source;

class HdfBatteryDataAdapterTest : public testing::Test {
protected:
    Source ReadEmpty(std::chrono::milliseconds elapsed)
    {
        snapshot_ = {};
        snapshot_.devices[BATTERY_GAUGE].state = BATTERY_DEVICE_EMPTY;
        snapshot_.devices[BATTERY_CHARGER].state = BATTERY_DEVICE_EMPTY;
        return adapter_.Adapt(snapshot_, start_ + elapsed);
    }

    HdfBatteryDataAdapter::Clock::time_point start_ {};
    BatterySnapshot snapshot_ {};
    bool control_ = false;
    int32_t result_ = HDF_SUCCESS;
    int reads_ = 0;
    HdfBatteryDataAdapter adapter_ { [this](bool &control) {
        ++reads_;
        control = control_;
        return result_;
    } };
};

TEST_F(HdfBatteryDataAdapterTest, MockRequiresFiveContinuousEmptySeconds)
{
    EXPECT_EQ(ReadEmpty(0s), Source::WAITING);
    EXPECT_EQ(ReadEmpty(4999ms), Source::WAITING);
    EXPECT_EQ(reads_, 0);
    ASSERT_EQ(ReadEmpty(5s), Source::MOCK);
    EXPECT_EQ(reads_, 1);
    EXPECT_EQ(snapshot_.present, 0);
    EXPECT_EQ(snapshot_.status, HDF_BATTERY_STATUS_NOT_CHARGING);
    EXPECT_EQ(snapshot_.plugged, HDF_BATTERY_PLUG_NONE);
    EXPECT_EQ(snapshot_.currentUa, 0);
    EXPECT_EQ(snapshot_.currentAverageUa, 0);
    EXPECT_EQ(snapshot_.capacityPercent, 11);
    EXPECT_EQ(snapshot_.remainingCapacityUah, 440000);
}

TEST_F(HdfBatteryDataAdapterTest, DisconnectRestartsEmptyWait)
{
    EXPECT_EQ(ReadEmpty(0s), Source::WAITING);
    adapter_.Disconnect();
    EXPECT_EQ(ReadEmpty(5s), Source::WAITING);
    EXPECT_EQ(ReadEmpty(10s), Source::MOCK);
}

TEST_F(HdfBatteryDataAdapterTest, HardwarePermanentlyBlocksMockEvenAfterReconnect)
{
    EXPECT_EQ(ReadEmpty(0s), Source::WAITING);
    EXPECT_EQ(ReadEmpty(5s), Source::MOCK);
    snapshot_ = {};
    snapshot_.devices[BATTERY_GAUGE].state = BATTERY_DEVICE_REGISTERED;
    EXPECT_EQ(adapter_.Adapt(snapshot_, start_ + 6s), Source::HARDWARE);
    adapter_.Disconnect();
    EXPECT_EQ(ReadEmpty(7s), Source::UNAVAILABLE);
    EXPECT_EQ(ReadEmpty(12s), Source::UNAVAILABLE);
    EXPECT_EQ(reads_, 1);
}

TEST_F(HdfBatteryDataAdapterTest, MeasurementWithoutSlotStatesBlocksMock)
{
    snapshot_.validMask = BATTERY_CAPACITY;
    EXPECT_EQ(adapter_.Adapt(snapshot_, start_), Source::HARDWARE);
    EXPECT_EQ(ReadEmpty(1s), Source::UNAVAILABLE);
    EXPECT_EQ(ReadEmpty(6s), Source::UNAVAILABLE);
}

TEST_F(HdfBatteryDataAdapterTest, FailedModeReadRestartsWaitAndControlBlocksMock)
{
    EXPECT_EQ(ReadEmpty(0s), Source::WAITING);
    result_ = HDF_ERR_IO;
    EXPECT_EQ(ReadEmpty(5s), Source::UNAVAILABLE);
    result_ = HDF_SUCCESS;
    EXPECT_EQ(ReadEmpty(6s), Source::WAITING);
    control_ = true;
    EXPECT_EQ(ReadEmpty(11s), Source::UNAVAILABLE);
    control_ = false;
    adapter_.Disconnect();
    EXPECT_EQ(ReadEmpty(17s), Source::UNAVAILABLE);
    EXPECT_EQ(reads_, 2);
}
} // namespace
} // namespace OHOS::HDI::Battery::Hdf
