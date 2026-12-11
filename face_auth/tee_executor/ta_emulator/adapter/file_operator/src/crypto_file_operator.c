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

#include "crypto_file_operator.h"
#include "securec.h"
#include "file_operator.h"
#include "crypto_adapter.h"

#define FILE_CRYPTO_SALT_LEN 32
#define FILE_CRYPTO_NONCE_LEN 12
#define FILE_CRYPTO_TAG_LEN 16

typedef struct {
    Uint8Array derivedKeySalt;
    Uint8Array nonce;
    Uint8Array tag;
    Uint8Array cipherText;
} CryptoFileInfo;

static ResultCode PackCryptoFileInfoField(const Uint8Array field, Uint8Array *writeBuf)
{
    uint32_t offset = writeBuf->contentSize;
    if (memcpy_s(writeBuf->data + offset, writeBuf->maxSize - offset, &field.contentSize,
        sizeof(field.contentSize)) != EOK) {
        LOG_ERROR("memcpy_s failed");
        return RESULT_BAD_COPY;
    }
    offset += sizeof(field.contentSize);
    if (memcpy_s(writeBuf->data + offset, writeBuf->maxSize - offset, field.data, field.contentSize) != EOK) {
        LOG_ERROR("memcpy_s failed, writeBuf->maxSize = %" LOG_PUBLIC "d, offset = %" LOG_PUBLIC "d, "
            "field.contentSize = %" LOG_PUBLIC "d", writeBuf->maxSize, offset, field.contentSize);
        return RESULT_BAD_COPY;
    }
    writeBuf->contentSize += sizeof(field.contentSize) + field.contentSize;
    return RESULT_SUCCESS;
}

static ResultCode PackCryptoFileInfo(const CryptoFileInfo *fileInfo, Uint8Array *writeBuf)
{
    Uint8Array *packedBuf = NewUint8ArrayBySize(sizeof(fileInfo->derivedKeySalt.contentSize) +
        fileInfo->derivedKeySalt.contentSize + sizeof(fileInfo->nonce.contentSize) + fileInfo->nonce.contentSize +
        sizeof(fileInfo->tag.contentSize) + fileInfo->tag.contentSize +
        sizeof(fileInfo->cipherText.contentSize) + fileInfo->cipherText.contentSize);
    if (IfTrueLogError(packedBuf == NULL, "NewUint8ArrayBySize failed")) {
        return RESULT_BAD_ALLOC;
    }

    ResultCode ret = RESULT_SUCCESS;
    do {
        ret = PackCryptoFileInfoField(fileInfo->derivedKeySalt, packedBuf);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("PackWriteField failed");
            break;
        }
        ret = PackCryptoFileInfoField(fileInfo->nonce, packedBuf);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("PackWriteField failed");
            break;
        }
        ret = PackCryptoFileInfoField(fileInfo->tag, packedBuf);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("PackWriteField failed");
            break;
        }
        ret = PackCryptoFileInfoField(fileInfo->cipherText, packedBuf);
        if (ret != RESULT_SUCCESS) {
            LOG_ERROR("PackWriteField failed");
            break;
        }
        if (!MoveUint8Array(packedBuf, writeBuf)) {
            LOG_ERROR("MoveUint8Array failed");
            ret = RESULT_GENERAL_ERROR;
            break;
        }
    } while (false);

    DeleteUint8Array(&packedBuf);
    return ret;
}

static ResultCode WriteFile(const char *filePath, const Uint8Array buf)
{
    uint8_t salt[FILE_CRYPTO_SALT_LEN];
    ResultCode ret = SecureRandom(salt, FILE_CRYPTO_SALT_LEN);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Generate salt failed")) {
        return ret;
    }

    Uint8Array derivedKeySalt = {.data = salt, .contentSize = FILE_CRYPTO_SALT_LEN, .maxSize = FILE_CRYPTO_SALT_LEN};
    Uint8Array fileEncryptKey = EMPTY_ARRAY;
    ret = DeriveDeviceKey(derivedKeySalt, &fileEncryptKey);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Derive device key failed")) {
        return ret;
    }

    uint8_t nonce[FILE_CRYPTO_NONCE_LEN];
    ret = SecureRandom(nonce, sizeof(nonce));
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Generate nonce failed")) {
        return ret;
    }

    AesGcmParam aesGcmParam = {
        .key = fileEncryptKey,
        .nonce = {.data = nonce, .contentSize = sizeof(nonce), .maxSize = sizeof(nonce)},
        .aad = derivedKeySalt
    };
    Uint8Array cipherText = EMPTY_ARRAY;
    Uint8Array tag = EMPTY_ARRAY;
    ret = Aes256GcmEncrypt(&aesGcmParam, buf, &cipherText, &tag);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Encrypt file failed")) {
        return ret;
    }

    CryptoFileInfo fileInfo = {
        .derivedKeySalt = derivedKeySalt,
        .nonce = aesGcmParam.nonce,
        .tag = tag,
        .cipherText = cipherText
    };
    Uint8Array writeBuf = EMPTY_ARRAY;
    ret = PackCryptoFileInfo(&fileInfo, &writeBuf);
    ClearUint8Array(&fileEncryptKey);
    ClearUint8Array(&cipherText);
    ClearUint8Array(&tag);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Pack write file info failed")) {
        return ret;
    }

    FileOperator *defaultFileOperator = GetDefaultFileOperator();
    ret = defaultFileOperator->writeFile(filePath, writeBuf);
    ClearUint8Array(&writeBuf);
    return ret;
}

static ResultCode UnpackCryptoFileInfoField(const Uint8Array readBuf, Uint8Array *field, uint32_t *offset)
{
    uint32_t contentSize = 0;
    if (readBuf.contentSize < *offset + sizeof(contentSize)) {
        LOG_ERROR("readBuf.contentSize < *offset + sizeof(contentSize)");
        return RESULT_BAD_PARAM;
    }
    if (memcpy_s(&contentSize, sizeof(contentSize), readBuf.data + *offset, sizeof(contentSize)) != EOK) {
        LOG_ERROR("memcpy_s failed");
        return RESULT_BAD_COPY;
    }
    *offset += sizeof(contentSize);
    if (contentSize > readBuf.contentSize - *offset) {
        LOG_ERROR("contentSize > readBuf.contentSize - *offset");
        return RESULT_BAD_PARAM;
    }
    field->data = readBuf.data + *offset;
    field->contentSize = contentSize;
    field->maxSize = contentSize;
    *offset += contentSize;
    return RESULT_SUCCESS;
}

static ResultCode UnpackCryptoFileInfo(const Uint8Array readBuf, CryptoFileInfo *fileInfo)
{
    CryptoFileInfo tmpfileInfo = {
        .derivedKeySalt = EMPTY_ARRAY,
        .nonce = EMPTY_ARRAY,
        .tag = EMPTY_ARRAY,
        .cipherText = EMPTY_ARRAY
    };
    uint32_t offset = 0;
    ResultCode ret = UnpackCryptoFileInfoField(readBuf, &tmpfileInfo.derivedKeySalt, &offset);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "UnpackCryptoFileInfoField failed")) {
        return ret;
    }
    ret = UnpackCryptoFileInfoField(readBuf, &tmpfileInfo.nonce, &offset);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "UnpackCryptoFileInfoField failed")) {
        return ret;
    }
    ret = UnpackCryptoFileInfoField(readBuf, &tmpfileInfo.tag, &offset);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "UnpackCryptoFileInfoField failed")) {
        return ret;
    }
    ret = UnpackCryptoFileInfoField(readBuf, &tmpfileInfo.cipherText, &offset);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "UnpackCryptoFileInfoField failed")) {
        return ret;
    }

    if (tmpfileInfo.derivedKeySalt.contentSize != FILE_CRYPTO_SALT_LEN ||
        tmpfileInfo.nonce.contentSize != FILE_CRYPTO_NONCE_LEN ||
        tmpfileInfo.tag.contentSize != FILE_CRYPTO_TAG_LEN) {
        LOG_ERROR("invalid crypto file field length");
        return RESULT_BAD_PARAM;
    }

    *fileInfo = tmpfileInfo;
    return RESULT_SUCCESS;
}

static ResultCode ReadFile(const char *filePath, Uint8Array *buf)
{
    FileOperator *defaultFileOperator = GetDefaultFileOperator();
    Uint8Array readBuf = EMPTY_ARRAY;
    ResultCode ret = defaultFileOperator->readFile(filePath, &readBuf);
    if (IfTrueLogError(ret != RESULT_SUCCESS, "Read file failed")) {
        return ret;
    }

    CryptoFileInfo fileInfo = {
        .derivedKeySalt = EMPTY_ARRAY,
        .nonce = EMPTY_ARRAY,
        .tag = EMPTY_ARRAY,
        .cipherText = EMPTY_ARRAY
    };
    ret = UnpackCryptoFileInfo(readBuf, &fileInfo);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("UnpackCryptoFileInfo failed");
        ClearUint8Array(&readBuf);
        return ret;
    }
    Uint8Array fileDecryptKey = EMPTY_ARRAY;
    ret = DeriveDeviceKey(fileInfo.derivedKeySalt, &fileDecryptKey);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Derive device key failed");
        ClearUint8Array(&readBuf);
        return ret;
    }
    AesGcmParam aesGcmParam = {
        .key = fileDecryptKey,
        .nonce = fileInfo.nonce,
        .aad = fileInfo.derivedKeySalt
    };
    Uint8Array plainText = EMPTY_ARRAY;
    ret = Aes256GcmDecrypt(&aesGcmParam, fileInfo.cipherText, fileInfo.tag, &plainText);
    ClearUint8Array(&fileDecryptKey);
    ClearUint8Array(&readBuf);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Decrypt file failed");
        return ret;
    }
    bool ok = MoveUint8Array(&plainText, buf);
    ClearUint8Array(&plainText);
    if (!ok) {
        LOG_ERROR("MoveUint8Array failed");
        return RESULT_GENERAL_ERROR;
    }
    return RESULT_SUCCESS;
}

FileOperator *GetCryptoFileOperator(void)
{
    static FileOperator cryptoFileOperator = {0};
    static bool initialized = false;
    if (!initialized) {
        FileOperator *defaultFileOperator = GetDefaultFileOperator();
        cryptoFileOperator.isFileExist = defaultFileOperator->isFileExist;
        cryptoFileOperator.readFile = ReadFile;
        cryptoFileOperator.writeFile = WriteFile;
        cryptoFileOperator.deleteFile = defaultFileOperator->deleteFile;
        initialized = true;
    }
    return &cryptoFileOperator;
}
