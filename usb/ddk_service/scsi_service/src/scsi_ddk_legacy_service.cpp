/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

#include "scsi_ddk_legacy_service.h"
#include "ipc_skeleton.h"
#include "scsi_ddk_err_code.h"
#include <climits>

namespace OHOS::HDI::Usb::ScsiDdk::V1_0 {
namespace {
void CopyResponse(const V2_0::ScsiPeripheralResponse& source, ScsiPeripheralResponse& target)
{
    target.senseData = source.senseData;
    target.status = source.status;
    target.maskedStatus = source.maskedStatus;
    target.msgStatus = source.msgStatus;
    target.sbLenWr = source.sbLenWr;
    target.hostStatus = source.hostStatus;
    target.driverStatus = source.driverStatus;
    target.resId = source.resId;
    target.duration = source.duration;
    target.transferredLength = source.transferredLength;
}
}
int32_t ScsiDdkLegacyService::Find(const ScsiPeripheralDevice& dev, Session& session)
{
    int32_t result = backend_->Init();
    if (result != 0) {
        return result;
    }
    auto entry = sessions_.find(dev.devFd);
    if (entry == sessions_.end() || entry->second.pid != IPCSkeleton::GetCallingPid() || dev.memMapFd != dev.devFd) {
        return V2_0::SCSIPERIPHERAL_DDK_DEVICE_NOT_FOUND;
    }
    session = entry->second;
    return 0;
}

int32_t ScsiDdkLegacyService::Init() { return backend_->Init(); }
int32_t ScsiDdkLegacyService::Release() { return backend_->Release(); }

int32_t ScsiDdkLegacyService::Open(uint64_t deviceId, uint8_t interfaceIndex, ScsiPeripheralDevice& dev, int& fd)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (nextHandle_ == INT_MAX) {
        return V2_0::SCSIPERIPHERAL_DDK_MEMORY_ERROR;
    }
    int32_t result = backend_->Open(deviceId, interfaceIndex, fd);
    if (result != 0) {
        return result;
    }
    V2_0::ScsiPeripheralReadCapacityRequest request {};
    request.timeout = 5000;
    V2_0::ScsiPeripheralCapacityInfo capacity {};
    V2_0::ScsiPeripheralResponse response {};
    result = backend_->ReadCapacity10(deviceId, interfaceIndex, request, capacity, response);
    if (result != 0 || response.status != 0 || capacity.lbLength == 0) {
        backend_->Close(deviceId, interfaceIndex);
        return result != 0 ? result : V2_0::SCSIPERIPHERAL_DDK_IO_ERROR;
    }
    // The old wire structure carries opaque server handles, never caller-selected file descriptors.
    const int handle = ++nextHandle_;
    sessions_.emplace(handle, Session { deviceId, interfaceIndex, IPCSkeleton::GetCallingPid(), capacity.lbLength });
    dev.devFd = handle;
    dev.memMapFd = handle;
    dev.lbLength = capacity.lbLength;
    return 0;
}

int32_t ScsiDdkLegacyService::Close(const ScsiPeripheralDevice& dev)
{
    std::lock_guard<std::mutex> lock(mutex_);
    Session session {};
    int32_t result = Find(dev, session);
    if (result != 0) {
        return result;
    }
    result = backend_->Close(session.deviceId, session.interfaceIndex);
    if (result == 0) {
        sessions_.erase(dev.devFd);
    }
    return result;
}

int32_t ScsiDdkLegacyService::ReadCapacity10(const ScsiPeripheralDevice& dev,
    const ScsiPeripheralReadCapacityRequest& request, ScsiPeripheralCapacityInfo& capacityInfo,
    ScsiPeripheralResponse& response)
{
    std::lock_guard<std::mutex> lock(mutex_);
    Session session {};
    int32_t result = Find(dev, session);
    if (result != 0) {
        return result;
    }
    V2_0::ScsiPeripheralReadCapacityRequest converted {};
    converted.lbAddress = request.lbAddress;
    converted.control = request.control;
    converted.byte8 = request.byte8;
    converted.timeout = request.timeout;
    V2_0::ScsiPeripheralCapacityInfo output {};
    V2_0::ScsiPeripheralResponse completion {};
    result = backend_->ReadCapacity10(session.deviceId, session.interfaceIndex, converted, output, completion);
    CopyResponse(completion, response);
    capacityInfo.lbAddress = output.lbAddress;
    capacityInfo.lbLength = output.lbLength;
    return result;
}

int32_t ScsiDdkLegacyService::TestUnitReady(const ScsiPeripheralDevice& dev,
    const ScsiPeripheralTestUnitReadyRequest& request, ScsiPeripheralResponse& response)
{
    std::lock_guard<std::mutex> lock(mutex_);
    Session session {};
    int32_t result = Find(dev, session);
    if (result != 0) {
        return result;
    }
    V2_0::ScsiPeripheralTestUnitReadyRequest converted {};
    converted.control = request.control;
    converted.timeout = request.timeout;
    V2_0::ScsiPeripheralResponse completion {};
    result = backend_->TestUnitReady(session.deviceId, session.interfaceIndex, converted, completion);
    CopyResponse(completion, response);
    return result;
}

int32_t ScsiDdkLegacyService::Inquiry(const ScsiPeripheralDevice& dev, const ScsiPeripheralInquiryRequest& request,
    ScsiPeripheralInquiryInfo& inquiryInfo, ScsiPeripheralResponse& response)
{
    std::lock_guard<std::mutex> lock(mutex_);
    Session session {};
    int32_t result = Find(dev, session);
    if (result != 0) {
        return result;
    }
    V2_0::ScsiPeripheralInquiryRequest converted {};
    converted.pageCode = request.pageCode;
    converted.allocationLength = request.allocationLength;
    converted.control = request.control;
    converted.byte1 = request.byte1;
    converted.memMapSize = request.memMapSize;
    converted.timeout = request.timeout;
    V2_0::ScsiPeripheralInquiryInfo output {};
    V2_0::ScsiPeripheralResponse completion {};
    result = backend_->Inquiry(session.deviceId, session.interfaceIndex, converted, output, completion);
    CopyResponse(completion, response);
    inquiryInfo.deviceType = output.deviceType;
    inquiryInfo.idVendor = output.idVendor;
    inquiryInfo.idProduct = output.idProduct;
    inquiryInfo.revProduct = output.revProduct;
    return result;
}

int32_t ScsiDdkLegacyService::RequestSense(
    const ScsiPeripheralDevice& dev, const ScsiPeripheralRequestSenseRequest& request, ScsiPeripheralResponse& response)
{
    std::lock_guard<std::mutex> lock(mutex_);
    Session session {};
    int32_t result = Find(dev, session);
    if (result != 0) {
        return result;
    }
    V2_0::ScsiPeripheralRequestSenseRequest converted {};
    converted.allocationLength = request.allocationLength;
    converted.control = request.control;
    converted.byte1 = request.byte1;
    converted.timeout = request.timeout;
    V2_0::ScsiPeripheralResponse completion {};
    result = backend_->RequestSense(session.deviceId, session.interfaceIndex, converted, completion);
    CopyResponse(completion, response);
    return result;
}

int32_t ScsiDdkLegacyService::Read10(
    const ScsiPeripheralDevice& dev, const ScsiPeripheralIORequest& request, ScsiPeripheralResponse& response)
{
    std::lock_guard<std::mutex> lock(mutex_);
    Session session {};
    int32_t result = Find(dev, session);
    if (result != 0) {
        return result;
    }
    V2_0::ScsiPeripheralIORequest converted {};
    converted.lbAddress = request.lbAddress;
    converted.transferLength = request.transferLength;
    converted.control = request.control;
    converted.byte1 = request.byte1;
    converted.byte6 = request.byte6;
    converted.memMapSize = request.memMapSize;
    converted.timeout = request.timeout;
    const uint64_t bytes = static_cast<uint64_t>(request.transferLength) * session.blockSize;
    if (bytes > request.memMapSize) {
        return V2_0::SCSIPERIPHERAL_DDK_INVALID_PARAMETER;
    }
    converted.bufferLength = static_cast<uint32_t>(bytes);
    V2_0::ScsiPeripheralResponse completion {};
    result = backend_->Read10(session.deviceId, session.interfaceIndex, converted, completion);
    CopyResponse(completion, response);
    return result;
}

int32_t ScsiDdkLegacyService::Write10(
    const ScsiPeripheralDevice& dev, const ScsiPeripheralIORequest& request, ScsiPeripheralResponse& response)
{
    std::lock_guard<std::mutex> lock(mutex_);
    Session session {};
    int32_t result = Find(dev, session);
    if (result != 0) {
        return result;
    }
    V2_0::ScsiPeripheralIORequest converted {};
    converted.lbAddress = request.lbAddress;
    converted.transferLength = request.transferLength;
    converted.control = request.control;
    converted.byte1 = request.byte1;
    converted.byte6 = request.byte6;
    converted.memMapSize = request.memMapSize;
    converted.timeout = request.timeout;
    const uint64_t bytes = static_cast<uint64_t>(request.transferLength) * session.blockSize;
    if (bytes > request.memMapSize) {
        return V2_0::SCSIPERIPHERAL_DDK_INVALID_PARAMETER;
    }
    converted.bufferLength = static_cast<uint32_t>(bytes);
    V2_0::ScsiPeripheralResponse completion {};
    result = backend_->Write10(session.deviceId, session.interfaceIndex, converted, completion);
    CopyResponse(completion, response);
    return result;
}

int32_t ScsiDdkLegacyService::Verify10(
    const ScsiPeripheralDevice& dev, const ScsiPeripheralVerifyRequest& request, ScsiPeripheralResponse& response)
{
    std::lock_guard<std::mutex> lock(mutex_);
    Session session {};
    int32_t result = Find(dev, session);
    if (result != 0) {
        return result;
    }
    V2_0::ScsiPeripheralVerifyRequest converted {};
    converted.lbAddress = request.lbAddress;
    converted.verificationLength = request.verificationLength;
    converted.control = request.control;
    converted.byte1 = request.byte1;
    converted.byte6 = request.byte6;
    converted.timeout = request.timeout;
    V2_0::ScsiPeripheralResponse completion {};
    result = backend_->Verify10(session.deviceId, session.interfaceIndex, converted, completion);
    CopyResponse(completion, response);
    return result;
}

int32_t ScsiDdkLegacyService::SendRequestByCDB(
    const ScsiPeripheralDevice& dev, const ScsiPeripheralRequest& request, ScsiPeripheralResponse& response)
{
    std::lock_guard<std::mutex> lock(mutex_);
    Session session {};
    int32_t result = Find(dev, session);
    if (result != 0) {
        return result;
    }
    V2_0::ScsiPeripheralRequest converted {};
    converted.commandDescriptorBlock = request.commandDescriptorBlock;
    converted.dataTransferDirection = request.dataTransferDirection;
    converted.memMapSize = request.memMapSize;
    converted.timeout = request.timeout;
    converted.bufferLength = request.memMapSize;
    V2_0::ScsiPeripheralResponse completion {};
    result = backend_->SendRequestByCDB(session.deviceId, session.interfaceIndex, converted, completion);
    CopyResponse(completion, response);
    return result;
}
extern "C" __attribute__((visibility("default"))) IScsiPeripheralDdk* ScsiPeripheralDdkImplGetInstance()
{
    auto backend = V2_0::GetScsiDdkBackend();
    return backend == nullptr ? nullptr : new (std::nothrow) ScsiDdkLegacyService(backend);
}
} // namespace OHOS::HDI::Usb::ScsiDdk::V1_0
