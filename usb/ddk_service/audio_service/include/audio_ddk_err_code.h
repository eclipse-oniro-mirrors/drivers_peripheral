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

#ifndef AUDIO_DDK_ERR_CODE_H
#define AUDIO_DDK_ERR_CODE_H

namespace OHOS {
namespace HDI {
namespace Usb {
namespace AudioDdk {
namespace V1_0 {

enum AudioDdkErrCode {
    /** @error 操作成功。 */
    AUDIO_DDK_SUCCESS            = 0,
    /** @error 权限不足。 */
    AUDIO_DDK_NO_PERM            = 201,
    /** @error 参数无效。 */
    AUDIO_DDK_INVALID_PARAMETER  = 401,
    /** @error 内存相关错误。 */
    AUDIO_DDK_MEMORY_ERROR       = 31800001,
    /** @error 当前状态不允许该操作。 */
    AUDIO_DDK_INVALID_OPERATION  = 31800002,
    /** @error 设备输入输出操作失败。 */
    AUDIO_DDK_IO_ERROR           = 31800003,
    /** @error 传输或等待超时。 */
    AUDIO_DDK_TIMEOUT            = 31800004,
    /** @error 模块初始化失败或尚未初始化。 */
    AUDIO_DDK_INIT_ERROR         = 31800005,
    /** @error 与 DDK 服务通信失败。 */
    AUDIO_DDK_SERVICE_ERROR      = 31800006,
    /** @error 未找到设备。 */
    AUDIO_DDK_DEVICE_NOT_FOUND   = 31800007,
    /** @error 设备或操作不受支持。 */
    AUDIO_DDK_NOT_SUPPORTED      = 31800008,
};

} // 结束 V1_0 命名空间。
} // 结束 AudioDdk 命名空间。
} // 结束 Usb 命名空间。
} // 结束 HDI 命名空间。
} // 结束 OHOS 命名空间。

#endif // 结束头文件保护：AUDIO_DDK_ERR_CODE_H
