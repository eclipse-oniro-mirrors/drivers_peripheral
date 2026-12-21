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

#ifndef SCSI_DDK_SERVICE_H
#define SCSI_DDK_SERVICE_H

#include <map>
#include <memory>
#include <mutex>
#include <utility>

#include "scsi_os_adapter.h"
#include "v2_0/iscsi_peripheral_ddk.h"

namespace OHOS {
namespace HDI {
namespace Usb {
namespace ScsiDdk {
namespace V2_0 {

// 保留回包描述符，直到生成的 Stub 完成文件描述符的序列化。
class __attribute__((visibility("default"))) ScsiDdkReplyFd {
public:
    /** 在当前请求派发线程建立回包描述符作用域。 */
    ScsiDdkReplyFd();
    ~ScsiDdkReplyFd();
    ScsiDdkReplyFd(const ScsiDdkReplyFd&) = delete;
    ScsiDdkReplyFd& operator=(const ScsiDdkReplyFd&) = delete;

    /** 接管为调用方复制的描述符，序列化结束后统一关闭。 */
    static int Keep(int fd);

private:
    // 上一层回包作用域，当前作用域结束时恢复。
    ScsiDdkReplyFd* previous_ = nullptr;
    // 当前作用域持有的回包描述符，序列化完成后关闭。
    int fd_ = -1;
};

__attribute__((visibility("default"))) sptr<class ScsiDdkService> GetScsiDdkBackend();

class ScsiDdkService : public IScsiPeripheralDdk {
public:
    /** 创建持有独立打开资源表的 SCSI 服务实例。 */
    explicit ScsiDdkService(const std::shared_ptr<ScsiOsAdapter>& osAdapter);
    ~ScsiDdkService() override;

    int32_t Init() override;

    int32_t Release() override;

    /** 按设备和接口独占打开；成功时交付共享后备对象的回包描述符。 */
    int32_t Open(uint64_t deviceId, uint8_t interfaceIndex, int& memMapFd) override;

    /** 回收该调用方在服务端的接口资源，完成后删除该接口表项。 */
    int32_t Close(uint64_t deviceId, uint8_t interfaceIndex) override;

    /** 查询当前逻辑单元的最后块地址和逻辑块字节数。 */
    int32_t ReadCapacity10(uint64_t deviceId, uint8_t interfaceIndex, const ScsiPeripheralReadCapacityRequest& request,
        ScsiPeripheralCapacityInfo& capacityInfo, ScsiPeripheralResponse& response) override;

    int32_t TestUnitReady(uint64_t deviceId, uint8_t interfaceIndex, const ScsiPeripheralTestUnitReadyRequest& request,
        ScsiPeripheralResponse& response) override;

    int32_t Inquiry(uint64_t deviceId, uint8_t interfaceIndex, const ScsiPeripheralInquiryRequest& request,
        ScsiPeripheralInquiryInfo& inquiryInfo, ScsiPeripheralResponse& response) override;

    int32_t RequestSense(uint64_t deviceId, uint8_t interfaceIndex, const ScsiPeripheralRequestSenseRequest& request,
        ScsiPeripheralResponse& response) override;

    int32_t Read10(uint64_t deviceId, uint8_t interfaceIndex, const ScsiPeripheralIORequest& request,
        ScsiPeripheralResponse& response) override;

    int32_t Write10(uint64_t deviceId, uint8_t interfaceIndex, const ScsiPeripheralIORequest& request,
        ScsiPeripheralResponse& response) override;

    int32_t Verify10(uint64_t deviceId, uint8_t interfaceIndex, const ScsiPeripheralVerifyRequest& request,
        ScsiPeripheralResponse& response) override;

    int32_t SendRequestByCDB(uint64_t deviceId, uint8_t interfaceIndex, const ScsiPeripheralRequest& request,
        ScsiPeripheralResponse& response) override;

    int32_t ReadCapacity16(uint64_t deviceId, uint8_t interfaceIndex,
        const ScsiPeripheralReadCapacity16Request& request, ScsiPeripheralCapacity16Info& capacityInfo,
        ScsiPeripheralResponse& response) override;

    int32_t Read16(uint64_t deviceId, uint8_t interfaceIndex, const ScsiPeripheralIO16Request& request,
        ScsiPeripheralResponse& response) override;

    int32_t Write16(uint64_t deviceId, uint8_t interfaceIndex, const ScsiPeripheralIO16Request& request,
        ScsiPeripheralResponse& response) override;

    int32_t Verify16(uint64_t deviceId, uint8_t interfaceIndex, const ScsiPeripheralVerify16Request& request,
        ScsiPeripheralResponse& response) override;

    int32_t SynchronizeCache(uint64_t deviceId, uint8_t interfaceIndex, const ScsiPeripheralSyncCacheRequest& request,
        ScsiPeripheralResponse& response) override;

    int32_t Unmap(uint64_t deviceId, uint8_t interfaceIndex, const ScsiPeripheralUnmapRequest& request,
        ScsiPeripheralResponse& response) override;

    int32_t StartStopUnit(uint64_t deviceId, uint8_t interfaceIndex, const ScsiPeripheralStartStopRequest& request,
        ScsiPeripheralResponse& response) override;

private:
    friend class ScsiDdkServiceTestPeer;

    // 由 USB 设备标识和接口号组成的独占键。
    using DeviceKey = std::pair<uint64_t, uint8_t>;

    /** 一次接口打开持有的资源，生命周期由 Open、Close 和服务实例管理。 */
    struct OpenDevice {
        // 表项所属的设备和接口。
        DeviceKey key {};
        // 发起 Open 的实际 IPC 调用方进程号，用于后续归属检查。
        int32_t pid = 0;
        // 服务端持有的 SCSI 设备描述符；未取得或已释放时为 -1。
        int devFd = -1;
        // 服务端持有的独立共享后备描述符；与客户端描述符指向同一对象。
        int memMapFd = -1;
        // 串行保护当前接口的资源准备、业务访问和回收。
        std::mutex mutex;
    };

    /** 单次业务借用资源的作用域；析构时先解锁，再释放表项引用。 */
    struct DeviceAccess {
        std::shared_ptr<OpenDevice> device;
        std::unique_lock<std::mutex> lock;
    };

    /** 创建大小为零的后备对象并移除文件名，成功后由调用方接管 fd。 */
    static int32_t GetDeviceMemMapFd(int& memMapFd);
    /** 定位设备节点，为当前表项准备设备和共享后备描述符。 */
    static int32_t PrepareDevice(uint64_t deviceId, uint8_t interfaceIndex, OpenDevice& device);
    /** 按实际持有状态关闭两类 fd 并置空，关闭错误分别记录日志。 */
    static void ReleaseDeviceFds(OpenDevice& device);
    /** 逐次验权、查表及核对 PID；关闭请求将非本进程表项视为无待回收资源。 */
    int32_t FindDevice(const DeviceKey& key, std::shared_ptr<OpenDevice>& device, bool closing = false);
    /** 按设备和接口核对打开实例，删除匹配的设备表项。 */
    void RemoveDevice(const std::shared_ptr<OpenDevice>& device);
    /** 输出设备表及各表项资源状态，忙碌表项输出忙碌标记。 */
    void LogDeviceTable(const char* event, const DeviceKey& key, int32_t result);
    /** 借用调用方的有效设备资源，并由 access 持有本次业务的表项锁。 */
    int32_t AcquireDevice(const DeviceKey& key, DeviceAccess& access);
    /** 校验并映射本次传输范围，按需初始化接收区域，命令完成后解除映射。 */
    int32_t SendMappedRequest(const OpenDevice& device, const Request& request, uint32_t mapSize, uint32_t offset,
        uint32_t length, bool initialize, ScsiPeripheralResponse& response);

    // 本服务实例使用的操作系统命令适配层。
    std::shared_ptr<ScsiOsAdapter> osAdapter_;
    // 保护设备表的查找、登记和删除，完成表操作后释放。
    std::mutex tableMutex_;
    // 服务实例内所有调用方共用；每个表项单独保存资源归属及访问锁。
    std::map<DeviceKey, std::shared_ptr<OpenDevice>> devices_;
};
} // V2_0 命名空间结束
} // ScsiDdk 命名空间结束
} // Usb 命名空间结束
} // HDI 命名空间结束
} // OHOS 命名空间结束

#endif // SCSI_DDK_SERVICE_H 头文件保护结束

