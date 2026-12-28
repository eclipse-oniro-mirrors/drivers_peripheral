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

#include "scsi_ddk_service.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <hdf_base.h>
#include <cerrno>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <ipc_skeleton.h>
#include <new>
#include <sys/mman.h>
#include <sys/stat.h>
#include <securec.h>
#include <sys/ioctl.h>
#include <scsi/sg.h>
#include <unistd.h>
#include <vector>

#include "ddk_sysfs_dev_node.h"
#include "hdf_log.h"
#include "usbd_wrapper.h"
#include "usb_ddk_permission.h"

#ifdef __LITEOS__
#include "scsi_liteos_adapter.h"
#else
#include "scsi_linux_adapter.h"
#endif

#define HDF_LOG_TAG scsi_ddk_service
using namespace OHOS::HDI::Usb::Ddk;

namespace OHOS {
namespace HDI {
namespace Usb {
namespace ScsiDdk {
namespace V2_0 {

constexpr uint8_t THIRTY_TWO_BIT = 32;
constexpr uint8_t SCSIPERIPHERAL_MAX_SENSE_DATA_LEN = 252;
constexpr uint8_t SCSIPERIPHERAL_VENDOR_ID_LEN = 8;
constexpr uint8_t SCSIPERIPHERAL_PRODUCT_ID_LEN = 16;
constexpr uint8_t SCSIPERIPHERAL_PRODUCT_REV_LEN = 4;
constexpr uint8_t ONE_BYTE = 1;
constexpr uint8_t TWO_BYTE = 2;
constexpr uint8_t THREE_BYTE = 3;
constexpr uint8_t FOUR_BYTE = 4;
constexpr uint8_t FIVE_BYTE = 5;
constexpr uint8_t SIX_BYTE = 6;
constexpr uint8_t SEVEN_BYTE = 7;
constexpr uint8_t EIGHT_BYTE = 8;
constexpr uint8_t NINE_BYTE = 9;
constexpr uint8_t TEN_BYTE = 10;
constexpr uint8_t SIXTEEN_BYTE = 16;
constexpr uint8_t FOURTEEN_BYTE = 14;
constexpr uint8_t FIFTEEN_BYTE = 15;
constexpr uint8_t THIRTY_TWO_BYTE = 32;
constexpr uint8_t EIGHT_BIT = 8;
constexpr uint8_t SIXTEEN_BIT = 16;
constexpr uint8_t TWENTY_FOUR_BIT = 24;
constexpr uint8_t BYTE_MASK = 0xFF;
constexpr uint8_t OPERATION_CODE_READCAPACITY10 = 0x25;
constexpr uint8_t OPERATION_CODE_TESTUNITREADY = 0x00;
constexpr uint8_t OPERATION_CODE_INQUIRY = 0x12;
constexpr uint8_t OPERATION_CODE_REQUEST_SENSE = 0x03;
constexpr uint8_t OPERATION_CODE_READ10 = 0x28;
constexpr uint8_t OPERATION_CODE_WRITE10 = 0x2A;
constexpr uint8_t OPERATION_CODE_VERIFY10 = 0x2F;
constexpr uint8_t OPERATION_CODE_READ16 = 0x88;
constexpr uint8_t OPERATION_CODE_WRITE16 = 0x8A;
constexpr uint8_t OPERATION_CODE_VERIFY16 = 0x8F;
constexpr uint8_t OPERATION_CODE_READCAPACITY16 = 0x9E;
constexpr uint8_t OPERATION_CODE_SYNC_CACHE = 0x35;
constexpr uint8_t INQUIRY_EVPD = 0x01;
constexpr uint8_t OPERATION_CODE_UNMAP = 0x42;
constexpr uint8_t OPERATION_CODE_START_STOP = 0x1B;
constexpr uint8_t CDB_LENGTH_SIX = 6;
constexpr uint8_t CDB_LENGTH_TEN = 10;
constexpr uint8_t CDB_LENGTH_SIXTEEN = 16;
static const std::string PERMISSION_NAME = "ohos.permission.ACCESS_DDK_SCSI_PERIPHERAL";

// 管理单次服务端临时映射，在作用域结束时解除映射。
class MemMapFinalizer {
public:
    MemMapFinalizer() = default;
    MemMapFinalizer(const MemMapFinalizer&) = delete;
    MemMapFinalizer& operator=(const MemMapFinalizer&) = delete;

    ~MemMapFinalizer()
    {
        if (buffer_ != MAP_FAILED) {
            munmap(buffer_, size_);
        }
    }

    uint8_t* Map(int fd, uint32_t size)
    {
        size_ = size;
        buffer_ = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        return static_cast<uint8_t*>(buffer_);
    }

private:
    void* buffer_ = MAP_FAILED;
    uint32_t size_ = 0;
};

template <typename Func, typename ResultType = decltype(std::declval<Func>()())>
ResultType TrackTime(Func&& func, const char* desc = "")
{
    auto start = std::chrono::high_resolution_clock::now();
    ResultType result = func();
    auto end = std::chrono::high_resolution_clock::now();
    auto duration_ms = std::chrono::duration<double, std::milli>(end - start);
    HDF_LOGD("Function [%{public}s] took [%{public}.2f]ms with result [%{public}d]", desc, duration_ms.count(), result);
    return result;
}

inline uint32_t GetBusNum(uint64_t devHandle) { return static_cast<uint32_t>(devHandle >> THIRTY_TWO_BIT); }

inline uint32_t GetDevNum(uint64_t devHandle) { return static_cast<uint32_t>(devHandle & 0xFFFFFFFF); }

static bool VerifyPermission(const std::string& permissionName)
{
    return DdkPermissionManager::VerifyPermission(permissionName);
}

static inline void SetUint16(unsigned char* cdb, int start, uint16_t val)
{
    cdb[start] = (val >> EIGHT_BIT) & BYTE_MASK;
    cdb[start + ONE_BYTE] = val & BYTE_MASK;
}

static inline void SetUint32(unsigned char* cdb, int start, uint32_t val)
{
    cdb[start] = (val >> TWENTY_FOUR_BIT) & BYTE_MASK;
    cdb[start + ONE_BYTE] = (val >> SIXTEEN_BIT) & BYTE_MASK;
    cdb[start + TWO_BYTE] = (val >> EIGHT_BIT) & BYTE_MASK;
    cdb[start + THREE_BYTE] = val & BYTE_MASK;
}

static inline void SetUint64(unsigned char* cdb, int start, uint64_t val)
{
    SetUint32(cdb, start, static_cast<uint32_t>(val >> THIRTY_TWO_BIT));
    SetUint32(cdb, start + FOUR_BYTE, static_cast<uint32_t>(val));
}

static inline uint32_t GetUint32(unsigned char* buf, int start)
{
    return ((static_cast<uint32_t>(buf[start]) << TWENTY_FOUR_BIT)
        | (static_cast<uint32_t>(buf[start + ONE_BYTE]) << SIXTEEN_BIT)
        | (static_cast<uint32_t>(buf[start + TWO_BYTE]) << EIGHT_BIT)
        | (static_cast<uint32_t>(buf[start + THREE_BYTE])));
}

static inline uint64_t GetUint64(unsigned char* buf, int start)
{
    return (static_cast<uint64_t>(GetUint32(buf, start)) << THIRTY_TWO_BIT) | GetUint32(buf, start + FOUR_BYTE);
}

static void BuildCdbForReadAndWrite(
    const ScsiPeripheralIORequest& request, unsigned char cdb[CDB_LENGTH_TEN], uint8_t operationCode)
{
    cdb[0] = operationCode;
    cdb[ONE_BYTE] = request.byte1;
    SetUint32(cdb, TWO_BYTE, request.lbAddress);
    cdb[SIX_BYTE] = request.byte6;
    SetUint16(cdb, SEVEN_BYTE, request.transferLength);
    cdb[NINE_BYTE] = request.control;
}

// 校验并映射本次缓冲范围，按 initialize 参数清零接收区域。
static int32_t AllocateAndInitializeBuffer(int memMapFd, uint32_t memMapSize, uint32_t offset,
    uint32_t allocationLength, bool initialize, MemMapFinalizer& mapping, uint8_t*& buffer)
{
    if (memMapSize == 0 || offset > memMapSize || allocationLength > memMapSize - offset) {
        HDF_LOGE("%{public}s: invalid mapped range, size=%{public}u, offset=%{public}u, length=%{public}u", __func__,
            memMapSize, offset, allocationLength);
        return SCSIPERIPHERAL_DDK_INVALID_PARAMETER;
    }
    struct stat fileInfo = {};
    if (fstat(memMapFd, &fileInfo) < 0) {
        HDF_LOGE("%{public}s: fstat failed, errno=%{public}d", __func__, errno);
        return SCSIPERIPHERAL_DDK_IO_ERROR;
    }
    if (fileInfo.st_size < 0 || static_cast<uint64_t>(fileInfo.st_size) < memMapSize) {
        return SCSIPERIPHERAL_DDK_INVALID_PARAMETER;
    }
    buffer = nullptr;
    if (allocationLength == 0) {
        return HDF_SUCCESS;
    }
    auto* base = mapping.Map(memMapFd, offset + allocationLength);
    if (base == MAP_FAILED) {
        HDF_LOGE("%{public}s: mmap failed, errno=%{public}d", __func__, errno);
        return SCSIPERIPHERAL_DDK_MEMORY_ERROR;
    }
    buffer = base + offset;
    if (initialize && memset_s(buffer, allocationLength, 0, allocationLength) != EOK) {
        HDF_LOGE("%{public}s: failed to initialize receive range", __func__);
        return SCSIPERIPHERAL_DDK_MEMORY_ERROR;
    }
    return HDF_SUCCESS;
}

// 转换底层完成字段和有效 Sense，保留设备业务状态供应用解释。
static void UpdateResponseFromOsAdapter(ScsiPeripheralResponse& response, const Response& resp)
{
    response.senseData.assign(resp.senseData.begin(), resp.senseData.end());
    response.status = resp.status;
    response.maskedStatus = resp.maskedStatus;
    response.msgStatus = resp.msgStatus;
    response.sbLenWr = resp.sbLenWr;
    response.hostStatus = resp.hostStatus;
    response.driverStatus = resp.driverStatus;
    response.resId = resp.resId;
    response.duration = resp.duration;
    response.transferredLength = resp.transferredLength;
}

sptr<ScsiDdkService> GetScsiDdkBackend()
{
    static const auto backend = [] {
        std::shared_ptr<ScsiOsAdapter> osAdapter;
#ifdef __LITEOS__
        osAdapter = std::make_shared<LiteosScsiOsAdapter>();
#else
        osAdapter = std::make_shared<LinuxScsiOsAdapter>();
#endif
        return sptr<ScsiDdkService>(new (std::nothrow) ScsiDdkService(osAdapter));
    }();
    return backend;
}

namespace {
thread_local ScsiDdkReplyFd *g_replyFdScope = nullptr;
}

ScsiDdkReplyFd::ScsiDdkReplyFd() : previous_(g_replyFdScope)
{
    g_replyFdScope = this;
}

ScsiDdkReplyFd::~ScsiDdkReplyFd()
{
    g_replyFdScope = previous_;
    if (fd_ >= 0) {
        close(fd_);
    }
}

int ScsiDdkReplyFd::Keep(int fd)
{
    if (fd >= 0 && g_replyFdScope != nullptr) {
        g_replyFdScope->fd_ = fd;
    }
    return fd;
}

ScsiDdkService::ScsiDdkService(const std::shared_ptr<ScsiOsAdapter> &osAdapter)
    : osAdapter_(osAdapter)
{
}

ScsiDdkService::~ScsiDdkService()
{
    for (const auto &entry : devices_) {
        ReleaseDeviceFds(*entry.second);
    }
}

int32_t ScsiDdkService::Init()
{
    return VerifyPermission(PERMISSION_NAME) ? HDF_SUCCESS : SCSIPERIPHERAL_DDK_NO_PERM;
}

int32_t ScsiDdkService::Release()
{
    return VerifyPermission(PERMISSION_NAME) ? HDF_SUCCESS : SCSIPERIPHERAL_DDK_NO_PERM;
}

int32_t ScsiDdkService::GetDeviceMemMapFd(int &memMapFd)
{
    char path[] = "/data/chipset/el1/public/usb/scsi_XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) {
        HDF_LOGE("%{public}s: mkstemp failed, errno=%{public}d", __func__, errno);
        return SCSIPERIPHERAL_DDK_IO_ERROR;
    }
    // 标记后备描述符的服务端所有权，回收时使用相同标签。
    const uint64_t ownerTag = fdsan_create_owner_tag(FDSAN_OWNER_TYPE_FILE, LOG_DOMAIN);
    fdsan_exchange_owner_tag(fd, 0, ownerTag);
    if (unlink(path) < 0) {
        HDF_LOGE("%{public}s: unlink failed, errno=%{public}d", __func__, errno);
        fdsan_close_with_tag(fd, ownerTag);
        return SCSIPERIPHERAL_DDK_IO_ERROR;
    }
    memMapFd = fd;
    return HDF_SUCCESS;
}

int32_t ScsiDdkService::PrepareDevice(uint64_t deviceId, uint8_t interfaceIndex, OpenDevice &device)
{
    uint16_t busNum = GetBusNum(deviceId);
    uint16_t devNum = GetDevNum(deviceId);
    SysfsDevNode devNode(busNum, devNum, interfaceIndex, "sg");
    std::string path;
    if (devNode.FindPath(path) != HDF_SUCCESS) {
        return SCSIPERIPHERAL_DDK_DEVICE_NOT_FOUND;
    }
    device.devFd = TrackTime([&]() { return open(path.c_str(), O_RDWR | O_CLOEXEC); }, __func__);
    if (device.devFd < 0) {
        HDF_LOGE("%{public}s: open failed, errno=%{public}d", __func__, errno);
        return SCSIPERIPHERAL_DDK_IO_ERROR;
    }
    fdsan_exchange_owner_tag(device.devFd, 0, fdsan_create_owner_tag(FDSAN_OWNER_TYPE_FILE, LOG_DOMAIN));
    return GetDeviceMemMapFd(device.memMapFd);
}

void ScsiDdkService::ReleaseDeviceFds(OpenDevice &device)
{
    const auto release = [&device](int &fd, const char *resource) {
        if (fd < 0) {
            return;
        }
        // Linux 的 close 即使报告延迟 I/O 错误，也已消耗该描述符。
        // 再次关闭同一数值可能误关后来分配的资源。
        int closingFd = std::exchange(fd, -1);
        if (fdsan_close_with_tag(closingFd, fdsan_create_owner_tag(FDSAN_OWNER_TYPE_FILE, LOG_DOMAIN)) < 0) {
            HDF_LOGE("Close deviceId=%{public}" PRIu64 " interfaceIndex=%{public}u resource=%{public}s errno=%{public}d",
                device.key.first, static_cast<unsigned>(device.key.second), resource, errno);
        }
    };
    release(device.devFd, "device");
    release(device.memMapFd, "shared buffer");
}

void ScsiDdkService::RemoveDevice(const std::shared_ptr<OpenDevice> &device)
{
    std::lock_guard<std::mutex> lock(tableMutex_);
    auto entry = devices_.find(device->key);
    if (entry != devices_.end() && entry->second == device) {
        devices_.erase(entry);
    }
}

void ScsiDdkService::LogDeviceTable(const char *event, const DeviceKey &key, int32_t result)
{
    std::lock_guard<std::mutex> lock(tableMutex_);
    HDF_LOGI("DeviceTable event=%{public}s deviceId=%{public}" PRIu64 " interfaceIndex=%{public}u "
        "result=%{public}d devices=%{public}zu", event, key.first, static_cast<unsigned>(key.second),
        result, devices_.size());
    for (const auto &[key, device] : devices_) {
        // 尝试取得各表项锁，成功时输出资源状态，忙碌时输出对应标记。
        std::unique_lock<std::mutex> deviceLock(device->mutex, std::try_to_lock);
        if (deviceLock.owns_lock()) {
            HDF_LOGI("DeviceTable deviceId=%{public}" PRIu64 " interfaceIndex=%{public}u pid=%{public}d "
                "devFd=%{public}d memMapFd=%{public}d", key.first, static_cast<unsigned>(key.second),
                device->pid, device->devFd, device->memMapFd);
        } else {
            HDF_LOGI("DeviceTable deviceId=%{public}" PRIu64 " interfaceIndex=%{public}u pid=%{public}d fds=busy",
                key.first, static_cast<unsigned>(key.second), device->pid);
        }
    }
}

int32_t ScsiDdkService::Open(uint64_t deviceId, uint8_t interfaceIndex, int &memMapFd)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return SCSIPERIPHERAL_DDK_NO_PERM;
    }
    const int32_t pid = IPCSkeleton::GetCallingPid();
    if (pid <= 0) {
        return SCSIPERIPHERAL_DDK_NO_PERM;
    }
    auto device = std::make_shared<OpenDevice>();
    device->key = {deviceId, interfaceIndex};
    device->pid = pid;
    std::unique_lock<std::mutex> deviceLock(device->mutex);
    {
        std::lock_guard<std::mutex> tableLock(tableMutex_);
        if (!devices_.emplace(device->key, device).second) {
            return SCSIPERIPHERAL_DDK_INVALID_OPERATION;
        }
    }

    int32_t result = PrepareDevice(deviceId, interfaceIndex, *device);
    if (result == HDF_SUCCESS) {
        int replyFd = fcntl(device->memMapFd, F_DUPFD_CLOEXEC, 0);
        if (replyFd < 0) {
            HDF_LOGE("%{public}s: could not duplicate shared fd, errno=%{public}d", __func__, errno);
            result = SCSIPERIPHERAL_DDK_IO_ERROR;
        } else {
            memMapFd = ScsiDdkReplyFd::Keep(replyFd);
        }
    }
    if (result != HDF_SUCCESS) {
        ReleaseDeviceFds(*device);
        RemoveDevice(device);
    }
    deviceLock.unlock();
    LogDeviceTable("Open", device->key, result);
    return result;
}

int32_t ScsiDdkService::FindDevice(const DeviceKey &key, std::shared_ptr<OpenDevice> &device, bool closing)
{
    if (!VerifyPermission(PERMISSION_NAME)) {
        return SCSIPERIPHERAL_DDK_NO_PERM;
    }
    const int32_t pid = IPCSkeleton::GetCallingPid();
    if (pid <= 0) {
        return SCSIPERIPHERAL_DDK_NO_PERM;
    }
    std::lock_guard<std::mutex> lock(tableMutex_);
    auto entry = devices_.find(key);
    if (entry == devices_.end()) {
        return SCSIPERIPHERAL_DDK_DEVICE_NOT_FOUND;
    }
    if (entry->second->pid != pid) {
        return closing ? SCSIPERIPHERAL_DDK_DEVICE_NOT_FOUND : SCSIPERIPHERAL_DDK_NO_PERM;
    }
    device = entry->second;
    return HDF_SUCCESS;
}

int32_t ScsiDdkService::AcquireDevice(const DeviceKey &key, DeviceAccess &access)
{
    int32_t result = FindDevice(key, access.device);
    if (result != HDF_SUCCESS) {
        return result;
    }
    access.lock = std::unique_lock<std::mutex>(access.device->mutex);
    return access.device->devFd >= 0 ? HDF_SUCCESS : SCSIPERIPHERAL_DDK_DEVICE_NOT_FOUND;
}

int32_t ScsiDdkService::Close(uint64_t deviceId, uint8_t interfaceIndex)
{
    const DeviceKey key{deviceId, interfaceIndex};
    std::shared_ptr<OpenDevice> device;
    int32_t result = FindDevice(key, device, true);
    if (result != HDF_SUCCESS) {
        return result;
    }
    {
        std::lock_guard<std::mutex> lock(device->mutex);
        ReleaseDeviceFds(*device);
        RemoveDevice(device);
    }
    LogDeviceTable("Close", key, HDF_SUCCESS);
    return HDF_SUCCESS;
}

int32_t ScsiDdkService::SendMappedRequest(const OpenDevice &device, const Request &request, uint32_t mapSize,
    uint32_t offset, uint32_t length, bool initialize, ScsiPeripheralResponse &response)
{
    if (osAdapter_ == nullptr) {
        return SCSIPERIPHERAL_DDK_INVALID_OPERATION;
    }
    MemMapFinalizer mapping;
    uint8_t *buffer = nullptr;
    int32_t result = AllocateAndInitializeBuffer(device.memMapFd, mapSize, offset, length, initialize, mapping, buffer);
    if (result != HDF_SUCCESS) {
        return result;
    }
    Response resp{};
    result = TrackTime([&]() { return osAdapter_->SendRequest(request, buffer, length, resp); }, __func__);
    if (result == HDF_SUCCESS) {
        UpdateResponseFromOsAdapter(response, resp);
    } else {
        HDF_LOGE("%{public}s: SendRequest failed, ret=%{public}d", __func__, result);
    }
    return result;
}

int32_t ScsiDdkService::ReadCapacity10(uint64_t deviceId, uint8_t interfaceIndex,
    const ScsiPeripheralReadCapacityRequest& request, ScsiPeripheralCapacityInfo& capacityInfo,
    ScsiPeripheralResponse& response)
{
    HDF_LOGD("ScsiDdkService::ReadCapacity10 start");
    DeviceAccess access;
    int32_t ret = AcquireDevice({deviceId, interfaceIndex}, access);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    const auto &dev = *access.device;

    Request req{};
    uint8_t cdb[CDB_LENGTH_TEN] = {};
    cdb[0] = OPERATION_CODE_READCAPACITY10;
    SetUint32(cdb, TWO_BYTE, request.lbAddress);
    cdb[EIGHT_BYTE] = request.byte8;
    cdb[NINE_BYTE] = request.control;
    req.commandDescriptorBlock.assign(cdb, cdb + sizeof(cdb));
    req.dataTransferDirection = SG_DXFER_FROM_DEV;
    req.timeout = request.timeout;
    req.devFd = dev.devFd;

    if (osAdapter_ == nullptr) {
        HDF_LOGE("%{public}s: osAdapter_ is null.", __func__);
        return SCSIPERIPHERAL_DDK_INVALID_OPERATION;
    }

    std::vector<uint8_t> data(EIGHT_BYTE);
    Response resp{};
    ret = TrackTime([&]() {
        return osAdapter_->SendRequest(req, data.data(), data.size(), resp);
    }, __func__);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: SendRequest failed, ret=%{public}d", __func__, ret);
        return ret;
    }

    UpdateResponseFromOsAdapter(response, resp);

    capacityInfo = {};
    if (resp.transferredLength >= EIGHT_BYTE && resp.transferredLength <= data.size()) {
        capacityInfo.lbAddress = GetUint32(data.data(), 0);
        capacityInfo.lbLength = GetUint32(data.data(), FOUR_BYTE);
    }

    return HDF_SUCCESS;
}

int32_t ScsiDdkService::TestUnitReady(uint64_t deviceId, uint8_t interfaceIndex,
    const ScsiPeripheralTestUnitReadyRequest& request, ScsiPeripheralResponse& response)
{
    HDF_LOGD("ScsiDdkService::TestUnitReady start");
    DeviceAccess access;
    int32_t ret = AcquireDevice({deviceId, interfaceIndex}, access);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    const auto &dev = *access.device;

    Request req{};
    unsigned char cdb[CDB_LENGTH_SIX] = {};
    cdb[0] = OPERATION_CODE_TESTUNITREADY;
    SetUint32(cdb, 1, 0);
    cdb[FIVE_BYTE] = request.control;
    req.commandDescriptorBlock.assign(cdb, cdb + sizeof(cdb));
    req.dataTransferDirection = SG_DXFER_NONE;
    req.timeout = request.timeout;
    req.devFd = dev.devFd;

    if (osAdapter_ == nullptr) {
        HDF_LOGE("%{public}s: osAdapter_ is null.", __func__);
        return SCSIPERIPHERAL_DDK_INVALID_OPERATION;
    }

    Response resp{};
    ret = TrackTime([&]() {
        return osAdapter_->SendRequest(req, nullptr, 0, resp);
    }, __func__);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: SendRequest failed, ret=%{public}d", __func__, ret);
        return ret;
    }

    UpdateResponseFromOsAdapter(response, resp);

    return HDF_SUCCESS;
}

int32_t ScsiDdkService::Inquiry(uint64_t deviceId, uint8_t interfaceIndex, const ScsiPeripheralInquiryRequest& request,
    ScsiPeripheralInquiryInfo& inquiryInfo, ScsiPeripheralResponse& response)
{
    HDF_LOGD("ScsiDdkService::Inquiry start");
    DeviceAccess access;
    int32_t ret = AcquireDevice({deviceId, interfaceIndex}, access);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    const auto &dev = *access.device;

    Request req{};
    uint8_t cdb[CDB_LENGTH_SIX] = {};
    cdb[0] = OPERATION_CODE_INQUIRY;
    cdb[ONE_BYTE] = request.byte1;
    cdb[TWO_BYTE] = request.pageCode;
    SetUint16(cdb, THREE_BYTE, request.allocationLength);
    cdb[FIVE_BYTE] = request.control;
    req.commandDescriptorBlock.assign(cdb, cdb + sizeof(cdb));
    req.dataTransferDirection = SG_DXFER_FROM_DEV;
    req.timeout = request.timeout;
    req.devFd = dev.devFd;

    MemMapFinalizer mapping;
    uint8_t *buffer = nullptr;
    ret = AllocateAndInitializeBuffer(dev.memMapFd, request.memMapSize, request.offset,
        request.allocationLength, true, mapping, buffer);
    if (ret != HDF_SUCCESS) {
        return ret;
    }

    if (osAdapter_ == nullptr) {
        HDF_LOGE("%{public}s: osAdapter_ is null.", __func__);
        return SCSIPERIPHERAL_DDK_INVALID_OPERATION;
    }

    Response resp{};
    ret = TrackTime([&]() {
        return osAdapter_->SendRequest(req, buffer, request.allocationLength, resp);
    }, __func__);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: SendRequest failed, ret=%{public}d", __func__, ret);
        return ret;
    }

    UpdateResponseFromOsAdapter(response, resp);

    inquiryInfo = {};
    // VPD 查询交付原始页数据，标准 Inquiry 查询提取厂商、产品和版本字段。
    if ((request.byte1 & INQUIRY_EVPD) != 0) {
        if (resp.transferredLength != 0) {
            inquiryInfo.deviceType = buffer[0] & 0x1f;
        }
        return HDF_SUCCESS;
    }

    // 按标准 Inquiry 的实际返回长度填充可用身份字段。
    std::array<uint8_t, THIRTY_TWO_BYTE + SCSIPERIPHERAL_PRODUCT_REV_LEN> header{};
    const size_t received = std::min({header.size(), static_cast<size_t>(resp.transferredLength),
        static_cast<size_t>(request.allocationLength)});
    if (received != 0) {
        std::copy_n(buffer, received, header.data());
    }
    inquiryInfo.deviceType = header[0] & 0x1f;
    inquiryInfo.idVendor.assign(header.begin() + EIGHT_BYTE,
        header.begin() + EIGHT_BYTE + SCSIPERIPHERAL_VENDOR_ID_LEN);
    inquiryInfo.idProduct.assign(header.begin() + SIXTEEN_BYTE,
        header.begin() + SIXTEEN_BYTE + SCSIPERIPHERAL_PRODUCT_ID_LEN);
    inquiryInfo.revProduct.assign(header.begin() + THIRTY_TWO_BYTE, header.end());
    return HDF_SUCCESS;
}

int32_t ScsiDdkService::RequestSense(uint64_t deviceId, uint8_t interfaceIndex,
    const ScsiPeripheralRequestSenseRequest& request, ScsiPeripheralResponse& response)
{
    HDF_LOGD("ScsiDdkService::RequestSense start");
    DeviceAccess access;
    int32_t ret = AcquireDevice({deviceId, interfaceIndex}, access);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    const auto &dev = *access.device;

    Request req{};
    unsigned char cdb[CDB_LENGTH_SIX] = {};
    cdb[0] = OPERATION_CODE_REQUEST_SENSE;
    cdb[ONE_BYTE] = request.byte1;
    cdb[FOUR_BYTE] = request.allocationLength;
    cdb[FIVE_BYTE] = request.control;
    req.commandDescriptorBlock.assign(cdb, cdb + sizeof(cdb));
    req.dataTransferDirection = SG_DXFER_FROM_DEV;
    req.timeout = request.timeout;
    req.devFd = dev.devFd;

    if (osAdapter_ == nullptr) {
        HDF_LOGE("%{public}s: osAdapter_ is null.", __func__);
        return SCSIPERIPHERAL_DDK_INVALID_OPERATION;
    }

    uint32_t bufferSize = request.allocationLength < SCSIPERIPHERAL_MAX_SENSE_DATA_LEN ? request.allocationLength :
        SCSIPERIPHERAL_MAX_SENSE_DATA_LEN;
    Response resp{};
    resp.senseData.resize(bufferSize);
    ret = TrackTime([&]() {
        return osAdapter_->SendRequest(req, resp.senseData.data(), bufferSize, resp);
    }, __func__);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: SendRequest failed, ret=%{public}d", __func__, ret);
        return ret;
    }

    // 显式 Sense 来自数据阶段，公开有效长度使用这次查询的实传字节数。
    const uint32_t senseLength = resp.transferredLength <= bufferSize ? resp.transferredLength : 0;
    resp.senseData.resize(senseLength);
    UpdateResponseFromOsAdapter(response, resp);
    response.sbLenWr = static_cast<uint8_t>(senseLength);

    return HDF_SUCCESS;
}

int32_t ScsiDdkService::Read10(uint64_t deviceId, uint8_t interfaceIndex,
    const ScsiPeripheralIORequest& request, ScsiPeripheralResponse& response)
{
    HDF_LOGD("ScsiDdkService::Read10 start");
    DeviceAccess access;
    int32_t ret = AcquireDevice({deviceId, interfaceIndex}, access);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    const auto &dev = *access.device;

    Request req{};
    unsigned char cdb[CDB_LENGTH_TEN] = {};
    BuildCdbForReadAndWrite(request, cdb, OPERATION_CODE_READ10);
    req.commandDescriptorBlock.assign(cdb, cdb + sizeof(cdb));
    req.dataTransferDirection = SG_DXFER_FROM_DEV;
    req.timeout = request.timeout;
    req.devFd = dev.devFd;

    return SendMappedRequest(dev, req, request.memMapSize, request.offset,
        request.bufferLength, true, response);
}

int32_t ScsiDdkService::Write10(uint64_t deviceId, uint8_t interfaceIndex,
    const ScsiPeripheralIORequest& request, ScsiPeripheralResponse& response)
{
    HDF_LOGD("ScsiDdkService::Write10 start");
    DeviceAccess access;
    int32_t ret = AcquireDevice({deviceId, interfaceIndex}, access);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    const auto &dev = *access.device;

    Request req{};
    unsigned char cdb[CDB_LENGTH_TEN] = {};
    BuildCdbForReadAndWrite(request, cdb, OPERATION_CODE_WRITE10);

    req.commandDescriptorBlock.assign(cdb, cdb + sizeof(cdb));
    req.dataTransferDirection = SG_DXFER_TO_DEV;
    req.timeout = request.timeout;
    req.devFd = dev.devFd;

    return SendMappedRequest(dev, req, request.memMapSize, request.offset,
        request.bufferLength, false, response);
}

int32_t ScsiDdkService::Verify10(uint64_t deviceId, uint8_t interfaceIndex,
    const ScsiPeripheralVerifyRequest& request, ScsiPeripheralResponse& response)
{
    HDF_LOGD("ScsiDdkService::Verify10 start");
    DeviceAccess access;
    int32_t ret = AcquireDevice({deviceId, interfaceIndex}, access);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    const auto &dev = *access.device;

    Request req{};
    unsigned char cdb[CDB_LENGTH_TEN] = {};
    cdb[0] = OPERATION_CODE_VERIFY10;
    cdb[ONE_BYTE] = request.byte1;
    SetUint32(cdb, TWO_BYTE, request.lbAddress);
    cdb[SIX_BYTE] = request.byte6;
    SetUint16(cdb, SEVEN_BYTE, request.verificationLength);
    cdb[NINE_BYTE] = request.control;
    req.commandDescriptorBlock.assign(cdb, cdb + sizeof(cdb));
    req.dataTransferDirection = SG_DXFER_NONE;
    req.timeout = request.timeout;
    req.devFd = dev.devFd;

    if (osAdapter_ == nullptr) {
        HDF_LOGE("%{public}s: osAdapter_ is null.", __func__);
        return SCSIPERIPHERAL_DDK_INVALID_OPERATION;
    }

    Response resp{};
    ret = TrackTime([&]() {
        return osAdapter_->SendRequest(req, nullptr, 0, resp);
    }, __func__);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: SendRequest failed, ret=%{public}d", __func__, ret);
        return ret;
    }

    UpdateResponseFromOsAdapter(response, resp);

    return HDF_SUCCESS;
}

int32_t ScsiDdkService::SendRequestByCDB(uint64_t deviceId, uint8_t interfaceIndex,
    const ScsiPeripheralRequest& request, ScsiPeripheralResponse& response)
{
    HDF_LOGD("ScsiDdkService::SendRequestByCDB start");
    DeviceAccess access;
    int32_t ret = AcquireDevice({deviceId, interfaceIndex}, access);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    const auto &dev = *access.device;

    Request req{};
    req.commandDescriptorBlock = request.commandDescriptorBlock;
    req.dataTransferDirection = request.dataTransferDirection;
    req.timeout = request.timeout;
    req.devFd = dev.devFd;

    if (req.commandDescriptorBlock.empty() || req.commandDescriptorBlock.size() > CDB_LENGTH_SIXTEEN) {
        return SCSIPERIPHERAL_DDK_INVALID_PARAMETER;
    }
    if (req.dataTransferDirection != SG_DXFER_NONE) {
        return SendMappedRequest(dev, req, request.memMapSize, request.offset, request.bufferLength,
            req.dataTransferDirection == SG_DXFER_FROM_DEV, response);
    }
    if (osAdapter_ == nullptr) {
        return SCSIPERIPHERAL_DDK_INVALID_OPERATION;
    }
    Response resp{};
    ret = TrackTime([&]() { return osAdapter_->SendRequest(req, nullptr, 0, resp); }, __func__);
    if (ret == HDF_SUCCESS) {
        UpdateResponseFromOsAdapter(response, resp);
    }
    return ret;
}

static void BuildCdbForReadAndWrite16(const ScsiPeripheralIO16Request& request, unsigned char cdb[CDB_LENGTH_SIXTEEN],
    uint8_t operationCode)
{
    cdb[0] = operationCode;
    cdb[ONE_BYTE] = request.byte1;
    SetUint64(cdb, TWO_BYTE, request.lbAddress);
    cdb[FOURTEEN_BYTE] = request.byte14;
    SetUint32(cdb, TEN_BYTE, request.transferLength);
    cdb[FIFTEEN_BYTE] = request.control;
}

int32_t ScsiDdkService::ReadCapacity16(uint64_t deviceId, uint8_t interfaceIndex,
    const ScsiPeripheralReadCapacity16Request& request, ScsiPeripheralCapacity16Info& capacityInfo,
    ScsiPeripheralResponse& response)
{
    HDF_LOGD("ScsiDdkService::ReadCapacity16 start");
    DeviceAccess access;
    int32_t ret = AcquireDevice({deviceId, interfaceIndex}, access);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    const auto &dev = *access.device;
    Request req{};
    uint8_t cdb[CDB_LENGTH_SIXTEEN] = {};
    cdb[0] = OPERATION_CODE_READCAPACITY16;
    cdb[ONE_BYTE] = 0x10;
    SetUint32(cdb, TEN_BYTE, THIRTY_TWO_BYTE);
    cdb[FIFTEEN_BYTE] = request.control;
    req.commandDescriptorBlock.assign(cdb, cdb + sizeof(cdb));
    req.dataTransferDirection = SG_DXFER_FROM_DEV;
    req.timeout = request.timeout;
    req.devFd = dev.devFd;
    if (osAdapter_ == nullptr) {
        HDF_LOGE("%{public}s: osAdapter_ is null.", __func__);
        return SCSIPERIPHERAL_DDK_INVALID_OPERATION;
    }

    std::vector<uint8_t> data(THIRTY_TWO_BYTE);
    Response resp{};
    ret = TrackTime([&]() {
        return osAdapter_->SendRequest(req, data.data(), data.size(), resp);
    }, __func__);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: SendRequest failed, ret=%{public}d", __func__, ret);
        return ret;
    }
    UpdateResponseFromOsAdapter(response, resp);

    capacityInfo = {};
    if (resp.transferredLength >= TEN_BYTE + TWO_BYTE && resp.transferredLength <= data.size()) {
        capacityInfo.returnedLba = GetUint64(data.data(), 0);
        capacityInfo.lbLength = GetUint32(data.data(), EIGHT_BYTE);
    }

    return HDF_SUCCESS;
}

int32_t ScsiDdkService::Read16(uint64_t deviceId, uint8_t interfaceIndex,
    const ScsiPeripheralIO16Request& request, ScsiPeripheralResponse& response)
{
    HDF_LOGD("ScsiDdkService::Read16 start");
    DeviceAccess access;
    int32_t ret = AcquireDevice({deviceId, interfaceIndex}, access);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    const auto &dev = *access.device;
    Request req{};
    unsigned char cdb[CDB_LENGTH_SIXTEEN] = {};
    BuildCdbForReadAndWrite16(request, cdb, OPERATION_CODE_READ16);
    req.commandDescriptorBlock.assign(cdb, cdb + sizeof(cdb));
    req.dataTransferDirection = SG_DXFER_FROM_DEV;
    req.timeout = request.timeout;
    req.devFd = dev.devFd;
    return SendMappedRequest(dev, req, request.memMapSize, request.offset,
        request.bufferLength, true, response);
}

int32_t ScsiDdkService::Write16(uint64_t deviceId, uint8_t interfaceIndex,
    const ScsiPeripheralIO16Request& request, ScsiPeripheralResponse& response)
{
    HDF_LOGD("ScsiDdkService::Write16 start");
    DeviceAccess access;
    int32_t ret = AcquireDevice({deviceId, interfaceIndex}, access);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    const auto &dev = *access.device;

    Request req{};
    unsigned char cdb[CDB_LENGTH_SIXTEEN] = {};
    BuildCdbForReadAndWrite16(request, cdb, OPERATION_CODE_WRITE16);
    req.commandDescriptorBlock.assign(cdb, cdb + sizeof(cdb));
    req.dataTransferDirection = SG_DXFER_TO_DEV;
    req.timeout = request.timeout;
    req.devFd = dev.devFd;
    return SendMappedRequest(dev, req, request.memMapSize, request.offset,
        request.bufferLength, false, response);
}

int32_t ScsiDdkService::Verify16(uint64_t deviceId, uint8_t interfaceIndex,
    const ScsiPeripheralVerify16Request& request, ScsiPeripheralResponse& response)
{
    HDF_LOGD("ScsiDdkService::Verify16 start");
    DeviceAccess access;
    int32_t ret = AcquireDevice({deviceId, interfaceIndex}, access);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    const auto &dev = *access.device;
    Request req{};
    unsigned char cdb[CDB_LENGTH_SIXTEEN] = {};
    cdb[0] = OPERATION_CODE_VERIFY16;
    cdb[ONE_BYTE] = request.byte1;
    SetUint64(cdb, TWO_BYTE, request.lbAddress);
    cdb[FOURTEEN_BYTE] = 0;
    SetUint32(cdb, TEN_BYTE, request.verificationLength);
    cdb[FIFTEEN_BYTE] = request.control;
    req.commandDescriptorBlock.assign(cdb, cdb + sizeof(cdb));
    req.dataTransferDirection = SG_DXFER_NONE;
    req.timeout = request.timeout;
    req.devFd = dev.devFd;
    if (osAdapter_ == nullptr) {
        HDF_LOGE("%{public}s: osAdapter_ is null.", __func__);
        return SCSIPERIPHERAL_DDK_INVALID_OPERATION;
    }

    Response resp{};
    ret = TrackTime([&]() {
        return osAdapter_->SendRequest(req, nullptr, 0, resp);
    }, __func__);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: SendRequest failed, ret=%{public}d", __func__, ret);
        return ret;
    }

    UpdateResponseFromOsAdapter(response, resp);

    return HDF_SUCCESS;
}

int32_t ScsiDdkService::SynchronizeCache(uint64_t deviceId, uint8_t interfaceIndex, const ScsiPeripheralSyncCacheRequest& request, ScsiPeripheralResponse& response)
{
    HDF_LOGD("ScsiDdkService::SynchronizeCache start");
    DeviceAccess access;
    int32_t ret = AcquireDevice({deviceId, interfaceIndex}, access);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    const auto &dev = *access.device;

    Request req{};
    // 起始 LBA 和块数保持为零，表示同步整个逻辑单元的缓存。
    unsigned char cdb[CDB_LENGTH_TEN] = {OPERATION_CODE_SYNC_CACHE, request.byte1};
    cdb[NINE_BYTE] = request.control;
    req.commandDescriptorBlock.assign(cdb, cdb + sizeof(cdb));
    req.dataTransferDirection = SG_DXFER_NONE;
    req.timeout = request.timeout;
    req.devFd = dev.devFd;

    if (osAdapter_ == nullptr) {
        HDF_LOGE("%{public}s: osAdapter_ is null.", __func__);
        return SCSIPERIPHERAL_DDK_INVALID_OPERATION;
    }

    Response resp{};
    ret = TrackTime([&]() {
        return osAdapter_->SendRequest(req, nullptr, 0, resp);
    }, __func__);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: SendRequest failed, ret=%{public}d", __func__, ret);
        return ret;
    }

    UpdateResponseFromOsAdapter(response, resp);

    return HDF_SUCCESS;
}

int32_t ScsiDdkService::Unmap(uint64_t deviceId, uint8_t interfaceIndex,
    const ScsiPeripheralUnmapRequest& request, ScsiPeripheralResponse& response)
{
    HDF_LOGD("ScsiDdkService::Unmap start");
    DeviceAccess access;
    int32_t ret = AcquireDevice({deviceId, interfaceIndex}, access);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    const auto &dev = *access.device;
    // bufferLength 指定参数列表的传输字节数，memMapSize 用于校验缓冲访问范围。
    if (request.bufferLength > UINT16_MAX) {
        HDF_LOGE("%{public}s: parameter length exceeds the UNMAP CDB field", __func__);
        return SCSIPERIPHERAL_DDK_INVALID_PARAMETER;
    }
    Request req{};
    uint8_t cdb[CDB_LENGTH_TEN] = {OPERATION_CODE_UNMAP, request.byte1};
    SetUint16(cdb, SEVEN_BYTE, static_cast<uint16_t>(request.bufferLength));
    cdb[NINE_BYTE] = request.control;
    req.commandDescriptorBlock.assign(cdb, cdb + sizeof(cdb));
    req.dataTransferDirection = SG_DXFER_TO_DEV;
    req.timeout = request.timeout;
    req.devFd = dev.devFd;
    return SendMappedRequest(dev, req, request.memMapSize, request.offset, request.bufferLength, false, response);
}

int32_t ScsiDdkService::StartStopUnit(uint64_t deviceId, uint8_t interfaceIndex,
    const ScsiPeripheralStartStopRequest& request, ScsiPeripheralResponse& response)
{
    HDF_LOGD("ScsiDdkService::StartStopUnit start");
    DeviceAccess access;
    int32_t ret = AcquireDevice({deviceId, interfaceIndex}, access);
    if (ret != HDF_SUCCESS) {
        return ret;
    }
    const auto &dev = *access.device;

    Request req{};
    unsigned char cdb[CDB_LENGTH_SIX] = {};
    cdb[0] = OPERATION_CODE_START_STOP;
    cdb[ONE_BYTE] = request.byte1;
    cdb[TWO_BYTE] = 0;
    cdb[THREE_BYTE] = 0;
    cdb[FOUR_BYTE] = request.byte4;
    cdb[FIVE_BYTE] = request.control;
    req.commandDescriptorBlock.assign(cdb, cdb + sizeof(cdb));
    req.dataTransferDirection = SG_DXFER_NONE;
    req.timeout = request.timeout;
    req.devFd = dev.devFd;

    if (osAdapter_ == nullptr) {
        HDF_LOGE("%{public}s: osAdapter_ is null.", __func__);
        return SCSIPERIPHERAL_DDK_INVALID_OPERATION;
    }

    Response resp{};
    ret = TrackTime([&]() {
        return osAdapter_->SendRequest(req, nullptr, 0, resp);
    }, __func__);
    if (ret != HDF_SUCCESS) {
        HDF_LOGE("%{public}s: SendRequest failed, ret=%{public}d", __func__, ret);
        return ret;
    }

    UpdateResponseFromOsAdapter(response, resp);

    return HDF_SUCCESS;
}
} // V2_0 命名空间结束
} // ScsiDdk 命名空间结束
} // Usb 命名空间结束
} // HDI 命名空间结束
} // OHOS 命名空间结束
