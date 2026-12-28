/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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

#include "scsicommonfunction_fuzzer.h"
#include <cinttypes>
#include "UsbSubscriberTest.h"
#include "hdf_log.h"
#define HDF_LOG_TAG scsi_ddk_fuzzer

using namespace OHOS::HDI::Usb::ScsiDdk::V2_0;

namespace OHOS {
namespace SCSI {

constexpr uint32_t SHIFT_32 = 32;
constexpr uint32_t DEVICE_MEM_MAP_SIZE = 1024;

static uint64_t ToDdkDeviceId(const uint8_t busNum, const uint8_t devAddr)
{
    return (static_cast<uint64_t>(busNum) << SHIFT_32) + devAddr;
}

int32_t ScsiFuzzTestHostModeInit(const sptr<IScsiPeripheralDdk> &scsiPeripheralDdk, uint64_t &deviceId)
{
    int32_t ret = scsiPeripheralDdk->Init();
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    sptr<OHOS::HDI::Usb::V1_0::IUsbInterface> usbInterface = OHOS::HDI::Usb::V1_0::IUsbInterface::Get();
    if (usbInterface == nullptr) {
        return HDF_FAILURE;
    }
    sleep(SLEEP_TIME);

    sptr<OHOS::USB::UsbSubscriberTest> subscriber = new OHOS::USB::UsbSubscriberTest();
    ret = usbInterface->BindUsbdSubscriber(subscriber);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: bind usbd subscriber failed", __func__);
        return ret;
    }

    uint8_t busNum = subscriber->busNum_;
    uint8_t devAddr = subscriber->devAddr_;
    deviceId = ToDdkDeviceId(busNum, devAddr);
    HDF_LOGI("%{public}s: busNum:%{public}d, devAddr:%{public}d, deviceID:%{public}" PRIu64 "", __func__,
        busNum, devAddr, deviceId);
    usbInterface->UnbindUsbdSubscriber(subscriber);

    int memMapFd = -1;
    ret = scsiPeripheralDdk->Open(deviceId, SCSI_FUZZ_INTERFACE_INDEX, memMapFd);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    int32_t resizeResult = ftruncate(memMapFd, DEVICE_MEM_MAP_SIZE);
    close(memMapFd);
    if (resizeResult < 0) {
        scsiPeripheralDdk->Close(deviceId, SCSI_FUZZ_INTERFACE_INDEX);
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}
} // namespace SCSI
} // namespace OHOS
