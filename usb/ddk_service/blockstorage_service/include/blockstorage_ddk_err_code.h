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

#ifndef BLOCKSTORAGE_DDK_ERR_CODE_H
#define BLOCKSTORAGE_DDK_ERR_CODE_H

namespace OHOS {
namespace HDI {
namespace Usb {
namespace BlockstorageDdk {
namespace V1_0 {

enum BlockStorageDdkErrCode {
    /** @error The operation is successful. */
    BLOCKSTORAGE_DDK_SUCCESS           = 0,
    /** @error Permission denied. The caller does not have ohos.permission.ACCESS_DDK_BLOCKSTORAGE. */
    BLOCKSTORAGE_DDK_NO_PERM           = 201,
    /** @error Invalid parameter. One or more input arguments are null, out of range, or incorrect. */
    BLOCKSTORAGE_DDK_INVALID_PARAMETER = 401,
    /** @error Device not found. The requested /dev/sg* node or USB device cannot be located.
     * This usually means the device was physically disconnected between enumeration and open,
     * or the device address is incorrect.
     */
    BLOCKSTORAGE_DDK_DEVICE_NOT_FOUND  = 32000001,
    /** @error The DDK service is not initialized or encountered an unexpected internal error.
     * This includes IPC communication failures between the API framework and the DDK service.
     */
    BLOCKSTORAGE_DDK_INIT_ERROR        = 32000002,
    /** @error Host transport or descriptor operation failed. Device status and Sense are delivered
     * in a successful command response for application interpretation.
     */
    BLOCKSTORAGE_DDK_IO_ERROR          = 32000004,
    /** @error Transmission timeout. The command did not complete within the specified timeout
     * period. May indicate a stalled device, unstable USB connection, or firmware hang.
     */
    BLOCKSTORAGE_DDK_TIMEOUT           = 32000006,
    /** @error Memory-related error. For example, insufficient memory, memory data copy failure,
     * or memory allocation failure in the DDK service.
     */
    BLOCKSTORAGE_DDK_MEMORY_ERROR      = 32000007,
    /** @error Device busy. The device is not in a valid state for I/O. This may occur when
     * the device is not opened, is currently closing, or is already locked by another handle.
     */
    BLOCKSTORAGE_DDK_BUSY              = 32000008,
    /** @error Encryption or decryption error. The crypto vendor callback failed during
     * data encryption or decryption in a read/write operation.
     */
    BLOCKSTORAGE_DDK_CRYPTO_ERROR      = 32000009,
    /** @error The platform adapter does not implement this operation. Device command support
     * is reported through the device response.
     */
    BLOCKSTORAGE_DDK_NOT_SUPPORTED     = 32000010,
    /** @error Reserved authentication error code. Security protocol device results are delivered
     * through the command response.
     */
    BLOCKSTORAGE_DDK_AUTH_FAILED       = 32000011,
};

} // V1_0
} // BlockstorageDdk
} // Usb
} // HDI
} // OHOS

#endif // BLOCKSTORAGE_DDK_ERR_CODE_H
