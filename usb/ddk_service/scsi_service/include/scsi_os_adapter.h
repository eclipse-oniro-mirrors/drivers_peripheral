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

#ifndef SCSI_OS_ADAPTER_H
#define SCSI_OS_ADAPTER_H

#include <stdint.h>
#include <vector>

#include "scsi_ddk_err_code.h"

namespace OHOS {
namespace HDI {
namespace Usb {
namespace ScsiDdk {
namespace V1_0 {

typedef struct Request {
    // 当前请求使用的设备描述符，由服务端设备表项管理。
    int devFd;
    // 本次命令的完整字节序列，按实际长度提交。
    std::vector<uint8_t> commandDescriptorBlock;
    // 数据阶段方向，使用底层 SG_IO 的方向约定。
    int32_t dataTransferDirection;
    // 传给底层命令的超时，单位为毫秒。
    uint32_t timeout;
} Request;

typedef struct Response {
    // 有效 Sense 数据；显式 RequestSense 时承载命令数据阶段的查询结果。
    std::vector<uint8_t> senseData;
    // 设备状态，由应用判断具体命令的业务结果。
    unsigned char status;
    // 移位并掩码处理的设备状态。
    unsigned char maskedStatus;
    // 可选的 SCSI 消息状态。
    unsigned char msgStatus;
    // 本次有效 Sense 的字节数。
    unsigned char sbLenWr;
    // 主机侧完成状态，可能同时包含由设备 Sense 转换得到的标记。
    unsigned short hostStatus;
    // 软件驱动完成标记，DRIVER_SENSE 表示存在诊断数据。
    unsigned short driverStatus;
    // 底层报告的剩余字节数，计算实传长度前需校验范围。
    int resId;
    // 底层命令耗时，单位为毫秒。
    unsigned int duration;
    // 经范围校验后得到的本次数据阶段实际传输字节数。
    uint32_t transferredLength;
} Response;

class ScsiOsAdapter {
public:
    /** 同步提交一次命令，调用期间通过 buffer 收发数据，返回码表示本次收发结果。 */
    virtual int32_t SendRequest(const Request& request, uint8_t *buffer, uint32_t bufferSize, Response& response) = 0;
};

} // V1_0 命名空间结束
} // ScsiDdk 命名空间结束
} // Usb 命名空间结束
} // HDI 命名空间结束
} // OHOS 命名空间结束
#endif
