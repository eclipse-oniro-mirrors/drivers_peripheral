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

#ifndef NETWORK_DDK_ERR_CODE_H
#define NETWORK_DDK_ERR_CODE_H

namespace OHOS {
namespace HDI {
namespace Usb {
namespace NetworkDdk {
namespace V1_0 {

enum NetworkDdkErrCode {
    /** @error 操作成功。 */
    NETWORK_DDK_SUCCESS = 0,
    /** @error 没有访问权限。 */
    NETWORK_DDK_NO_PERM = 31900014,
    /** @error 参数不合法。 */
    NETWORK_DDK_INVALID_PARAMETER = 401,
    /** @error 模块初始化失败或尚未初始化。 */
    NETWORK_DDK_INIT_ERROR = 31900001,
    /** @error 操作类别不合法。 */
    NETWORK_DDK_INVALID_OPERATION = 31900002,
    /** @error 设备输入输出失败。 */
    NETWORK_DDK_IO_ERROR = 31900003,
    /** @error 传输超时。 */
    NETWORK_DDK_TIMEOUT = 31900004,
    /** @error 内存分配或使用失败。 */
    NETWORK_DDK_MEMORY_ERROR = 31900005,
    /** @error 与 DDK 服务通信失败。 */
    NETWORK_DDK_SERVICE_ERROR = 31900006,
    /** @error 设备或句柄不存在。 */
    NETWORK_DDK_DEVICE_NOT_FOUND = 31900007,
    /** @error 设备或操作不受支持。 */
    NETWORK_DDK_NOT_SUPPORTED = 31900008,
    /** @error USB 设备通信断开。 */
    NETWORK_DDK_DISCONNECTED = 31900009,
    /** @error 以太网链路断开。 */
    NETWORK_DDK_LINK_DOWN = 31900010,
    /** @error 设备已关闭或尚未启动。 */
    NETWORK_DDK_DEVICE_CLOSED = 31900011,
    /** @error 协议准备或消息结构错误。 */
    NETWORK_DDK_PROTOCOL_ERROR = 31900012,
    /** @error 设备、订阅或发送容量已占用。 */
    NETWORK_DDK_DEVICE_BUSY = 31900013,
};

} // 命名空间 V1_0
} // 命名空间 NetworkDdk
} // 命名空间 Usb
} // 命名空间 HDI
} // 命名空间 OHOS

#endif // NETWORK_DDK_ERR_CODE_H 头文件保护
