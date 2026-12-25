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

#include "crypto_adapter.h"
#include <stddef.h>
#include <stdbool.h>
#include "openssl/evp.h"
#include "openssl/rand.h"
#include "openssl/kdf.h"
#include "securec.h"
#include "memory_adapter.h"
#include "face_log.h"

#define OPENSSL_SUCCESS 1
#define GCM_TAG_LEN 16
#define DRIVE_KEY_LEN 32

#define ED25519_PUBKEY_SIZE 32
#define ED25519_PRIKEY_SIZE 32

static KeyPair *NewEmptyKeyPair(void)
{
    KeyPair *keyPair = (KeyPair *)Malloc(sizeof(KeyPair));
    if (IfTrueLogError(keyPair == NULL, "Malloc failed")) {
        return NULL;
    }

    keyPair->publicKey.data = (uint8_t *)Malloc(ED25519_PUBKEY_SIZE);
    if (keyPair->publicKey.data == NULL) {
        LOG_ERROR("Malloc failed");
        FreeAndSetNull((void **)&(keyPair));
        return NULL;
    }
    keyPair->publicKey.maxSize = ED25519_PUBKEY_SIZE;

    keyPair->privateKey.data = (uint8_t *)Malloc(ED25519_PRIKEY_SIZE);
    if (keyPair->privateKey.data == NULL) {
        LOG_ERROR("Malloc failed");
        FreeAndSetNull((void **)&(keyPair->publicKey.data));
        FreeAndSetNull((void **)&(keyPair));
        return NULL;
    }
    keyPair->privateKey.maxSize = ED25519_PRIKEY_SIZE;

    return keyPair;
}

void DeleteEd25519KeyPair(KeyPair **keyPair)
{
    if (keyPair == NULL || *keyPair == NULL) {
        return;
    }
    ClearUint8Array(&(*keyPair)->publicKey);
    ClearUint8Array(&(*keyPair)->privateKey);
    FreeAndSetNull((void **)&(*keyPair));
}

static bool IsEd25519PublicKeyValid(const Uint8Array publicKey)
{
    if (IsEmptyUint8Array(&publicKey) || publicKey.contentSize != ED25519_PUBKEY_SIZE) {
        LOG_ERROR("publicKey size is %" LOG_PUBLIC "d", publicKey.contentSize);
        return false;
    }
    return true;
}

static bool IsEd25519PrivateKeyValid(const Uint8Array privateKey)
{
    if (IsEmptyUint8Array(&privateKey) || privateKey.contentSize != ED25519_PRIKEY_SIZE) {
        LOG_ERROR("privateKey size %" LOG_PUBLIC "d", privateKey.contentSize);
        return false;
    }
    return true;
}

bool IsEd25519KeyPairValid(const KeyPair *keyPair)
{
    if (IfTrueLogError(keyPair == NULL, "keyPair is NULL")) {
        return false;
    }

    if (IfTrueLogError(!IsEd25519PublicKeyValid(keyPair->publicKey), "publicKey is invalid")) {
        return false;
    }
    if (IfTrueLogError(!IsEd25519PrivateKeyValid(keyPair->privateKey), "privateKey is invalid")) {
        return false;
    }

    return true;
}

static EVP_PKEY *NewEvpPkey(void)
{
    EVP_PKEY_CTX *ctx = EVP_PKEY_CTX_new_id(EVP_PKEY_ED25519, NULL);
    if (IfTrueLogError(ctx == NULL, "EVP_PKEY_CTX_new_id failed")) {
        return nullptr;
    }

    bool ret = false;
    EVP_PKEY *pkey = NULL;
    do {
        if (EVP_PKEY_keygen_init(ctx) != OPENSSL_SUCCESS) {
            LOG_ERROR("EVP_PKEY_keygen_init failed");
            break;
        }
        if (EVP_PKEY_keygen(ctx, &pkey) != OPENSSL_SUCCESS) {
            LOG_ERROR("EVP_PKEY_keygen failed");
            break;
        }
        ret = true;
    } while (false);
    EVP_PKEY_CTX_free(ctx);
    return pkey;
}

static inline void DeleteEvpPkey(EVP_PKEY **pkey)
{
    if (pkey == NULL) {
        return;
    }
    EVP_PKEY_free(*pkey);
    *pkey = NULL;
}

static bool GetKeyPair(EVP_PKEY *pkey, KeyPair *keyPair)
{
    size_t pubKeySize = keyPair->publicKey.maxSize;
    if (EVP_PKEY_get_raw_public_key(pkey, keyPair->publicKey.data, &pubKeySize) != OPENSSL_SUCCESS) {
        LOG_ERROR("EVP_PKEY_get_raw_public_key failed");
        return false;
    }
    keyPair->publicKey.contentSize = pubKeySize;
    size_t priKeySize = keyPair->privateKey.maxSize;
    if (EVP_PKEY_get_raw_private_key(pkey, keyPair->privateKey.data, &priKeySize) != OPENSSL_SUCCESS) {
        LOG_ERROR("EVP_PKEY_get_raw_private_key failed");
        (void)memset_s(keyPair->publicKey.data, keyPair->publicKey.maxSize, 0, keyPair->publicKey.maxSize);
        keyPair->publicKey.contentSize = 0;
        return false;
    }
    keyPair->privateKey.contentSize = priKeySize;
    return true;
}

KeyPair *NewEd25519KeyPair(void)
{
    KeyPair *keyPair = NewEmptyKeyPair();
    if (IfTrueLogError(keyPair == NULL, "NewEmptyKeyPair failed")) {
        return NULL;
    }

    EVP_PKEY *pkey = NewEvpPkey();
    if (pkey == NULL) {
        LOG_ERROR("NewEvpPkey failed");
        DeleteEd25519KeyPair(&keyPair);
        return NULL;
    }
    bool ret = GetKeyPair(pkey, keyPair);
    DeleteEvpPkey(&pkey);
    if (ret != true) {
        LOG_ERROR("GetKeyPair failed");
        DeleteEd25519KeyPair(&keyPair);
        return NULL;
    }

    return keyPair;
}

static ResultCode GenMsgDigestSign(EVP_PKEY *privateEvpPkey, const Uint8Array message, Uint8Array *signature)
{
    EVP_MD_CTX *mdCtx = EVP_MD_CTX_new();
    if (IfTrueLogError(mdCtx == NULL, "EVP_MD_CTX_new failed")) {
        return RESULT_BAD_ALLOC;
    }

    ResultCode ret = RESULT_GENERAL_ERROR;
    do {
        // Ed25519 digest type must be NULL
        if (EVP_DigestSignInit(mdCtx, NULL, NULL, NULL, privateEvpPkey) != OPENSSL_SUCCESS) {
            LOG_ERROR("EVP_DigestSignInit failed");
            break;
        }
        size_t signSize = 0;
        if (EVP_DigestSign(mdCtx, NULL, &signSize, message.data, message.contentSize) != OPENSSL_SUCCESS) {
            LOG_ERROR("EVP_DigestSign failed");
            break;
        }
        Uint8Array *tmpSignature = NewUint8ArrayBySize(signSize);
        if (tmpSignature == NULL) {
            LOG_ERROR("NewUint8ArrayBySize failed");
            break;
        }
        if (EVP_DigestSign(mdCtx, tmpSignature->data, &signSize, message.data, message.contentSize) !=
                OPENSSL_SUCCESS) {
            LOG_ERROR("EVP_DigestSign failed");
            DeleteUint8Array(&tmpSignature);
            break;
        }
        tmpSignature->contentSize = signSize;
        bool ok = CopyUint8Array(*tmpSignature, signature);
        DeleteUint8Array(&tmpSignature);
        if (!ok) {
            LOG_ERROR("CopyUint8Array failed");
            ret = RESULT_BAD_COPY;
            break;
        }
        ret = RESULT_SUCCESS;
    } while (false);

    EVP_MD_CTX_free(mdCtx);
    return ret;
}

ResultCode Ed25519Sign(const KeyPair *keyPair, const Uint8Array message, Uint8Array *signature)
{
    if (!IsEd25519KeyPairValid(keyPair) || IsEmptyUint8Array(&message) || signature == NULL) {
        LOG_ERROR("Invalid input");
        return RESULT_BAD_PARAM;
    }

    EVP_PKEY *pkey = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, NULL, keyPair->privateKey.data,
        keyPair->privateKey.contentSize);
    if (IfTrueLogError(pkey == NULL, "EVP_PKEY_new_raw_private_key failed")) {
        return RESULT_BAD_ALLOC;
    }

    ResultCode ret = GenMsgDigestSign(pkey, message, signature);
    EVP_PKEY_free(pkey);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Sign failed, ret = %" LOG_PUBLIC "d", ret);
    }
    return ret;
}


static ResultCode MsgDigestVerify(EVP_PKEY *publicEvpPkey, const Uint8Array message, const Uint8Array signature)
{
    EVP_MD_CTX *mdCtx = EVP_MD_CTX_new();
    if (IfTrueLogError(mdCtx == NULL, "EVP_MD_CTX_new failed")) {
        return RESULT_BAD_ALLOC;
    }

    ResultCode ret = RESULT_BAD_VERIFY;
    do {
        // Ed25519 digest type must be NULL
        if (EVP_DigestVerifyInit(mdCtx, NULL, NULL, NULL, publicEvpPkey) != OPENSSL_SUCCESS) {
            LOG_ERROR("EVP_DigestVerifyInit failed");
            break;
        }
        if (EVP_DigestVerify(mdCtx, signature.data, signature.contentSize, message.data, message.contentSize)
                != OPENSSL_SUCCESS) {
            LOG_ERROR("EVP_DigestVerify failed");
            break;
        }
        ret = RESULT_SUCCESS;
    } while (false);

    EVP_MD_CTX_free(mdCtx);
    return ret;
}

ResultCode Ed25519Verify(const Uint8Array publicKey, const Uint8Array message, const Uint8Array signature)
{
    if (!IsEd25519PublicKeyValid(publicKey) || IsEmptyUint8Array(&message) || IsEmptyUint8Array(&signature)) {
        LOG_ERROR("Invalid input");
        return RESULT_BAD_PARAM;
    }

    EVP_PKEY *pkey = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, NULL, publicKey.data, publicKey.contentSize);
    if (IfTrueLogError(pkey == NULL, "EVP_PKEY_new_raw_public_key failed")) {
        return RESULT_BAD_ALLOC;
    }

    ResultCode ret = MsgDigestVerify(pkey, message, signature);
    EVP_PKEY_free(pkey);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("Verify failed, ret = %" LOG_PUBLIC "d", ret);
    }
    return ret;
}

ResultCode SecureRandom(uint8_t *random, uint32_t size)
{
    if (IfTrueLogError(random == NULL || size == 0 || size > INT_MAX, "Invalid input")) {
        return RESULT_BAD_PARAM;
    }

    if (RAND_bytes(random, (int)size) != OPENSSL_SUCCESS) {
        LOG_ERROR("RAND_bytes failed, size = %" LOG_PUBLIC "u", size);
        return RESULT_GENERAL_ERROR;
    }
    return RESULT_SUCCESS;
}

static EVP_CIPHER_CTX *NewCipherCtx(const AesGcmParam *param, bool isEncrypt)
{
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (IfTrueLogError(ctx == NULL, "EVP_CIPHER_CTX_new failed")) {
        return NULL;
    }

    int32_t ret;
    if (isEncrypt) {
        ret = EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), NULL, NULL, NULL);
    } else {
        ret = EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), NULL, NULL, NULL);
    }
    if (ret != OPENSSL_SUCCESS) {
        LOG_ERROR("EVP_EncryptInit_ex failed");
        EVP_CIPHER_CTX_free(ctx);
        return NULL;
    }

    if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, param->nonce.contentSize, NULL) != OPENSSL_SUCCESS) {
        LOG_ERROR("EVP_CIPHER_CTX_ctrl failed");
        EVP_CIPHER_CTX_free(ctx);
        return NULL;
    }

    if (isEncrypt) {
        ret = EVP_EncryptInit_ex(ctx, NULL, NULL, param->key.data, param->nonce.data);
    } else {
        ret = EVP_DecryptInit_ex(ctx, NULL, NULL, param->key.data, param->nonce.data);
    }
    if (ret != OPENSSL_SUCCESS) {
        LOG_ERROR("EVP_DecryptInit_ex failed");
        EVP_CIPHER_CTX_free(ctx);
        return NULL;
    }

    return ctx;
}

static void DeleteCipherCtx(EVP_CIPHER_CTX **ctx)
{
    if (ctx == NULL || *ctx == NULL) {
        return;
    }
    EVP_CIPHER_CTX_free(*ctx);
    *ctx = NULL;
}

static ResultCode GetCipherText(EVP_CIPHER_CTX *ctx, const Uint8Array aad, const Uint8Array plainText,
    Uint8Array *cipherText)
{
    int outLen = 0;
    if (!IsEmptyUint8Array(&aad)) {
        if (EVP_EncryptUpdate(ctx, NULL, &outLen, aad.data, aad.contentSize) != OPENSSL_SUCCESS) {
            LOG_ERROR("EVP_EncryptUpdate failed");
            return RESULT_GENERAL_ERROR;
        }
    }

    Uint8Array *tmpCipherText = NewUint8ArrayBySize(plainText.contentSize);
    if (IfTrueLogError(tmpCipherText == NULL, "NewUint8ArrayBySize failed")) {
        return RESULT_BAD_ALLOC;
    }

    ResultCode ret = RESULT_GENERAL_ERROR;
    do {
        if (EVP_EncryptUpdate(ctx, tmpCipherText->data, &outLen, plainText.data, plainText.contentSize) !=
            OPENSSL_SUCCESS) {
            LOG_ERROR("EVP_EncryptUpdate failed");
            break;
        }
        tmpCipherText->contentSize = (uint32_t)outLen;
        if (EVP_EncryptFinal_ex(ctx, tmpCipherText->data, &outLen) != OPENSSL_SUCCESS) {
            LOG_ERROR("EVP_EncryptFinal_ex failed");
            break;
        }
        ret = RESULT_SUCCESS;
    } while (false);
    if (ret == RESULT_SUCCESS) {
        bool ok = MoveUint8Array(tmpCipherText, cipherText);
        if (!ok) {
            LOG_ERROR("CopyUint8Array failed");
            ret = RESULT_BAD_COPY;
        }
    }
    DeleteUint8Array(&tmpCipherText);

    return ret;
}

static ResultCode GetTag(EVP_CIPHER_CTX *ctx, Uint8Array *tag)
{
    Uint8Array *tmpTag = NewUint8ArrayBySize(GCM_TAG_LEN);
    if (IfTrueLogError(tmpTag == NULL, "NewUint8ArrayBySize failed")) {
        return RESULT_BAD_ALLOC;
    }

    ResultCode ret = RESULT_SUCCESS;
    if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, GCM_TAG_LEN, tmpTag->data) != OPENSSL_SUCCESS) {
        LOG_ERROR("EVP_CIPHER_CTX_ctrl failed");
        ret = RESULT_GENERAL_ERROR;
    }
    tmpTag->contentSize = GCM_TAG_LEN;
    if (ret == RESULT_SUCCESS) {
        if (MoveUint8Array(tmpTag, tag) != true) {
            LOG_ERROR("MoveUint8Array failed");
            ret = RESULT_GENERAL_ERROR;
        }
    }
    DeleteUint8Array(&tmpTag);

    return ret;
}

ResultCode Aes256GcmEncrypt(const AesGcmParam *param, const Uint8Array plainText, Uint8Array *cipherText,
    Uint8Array *tag)
{
    if (IfTrueLogError(param == NULL || IsEmptyUint8Array(&plainText) || cipherText == NULL ||
        tag == NULL, "Invalid input")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(IsEmptyUint8Array(&param->key) || param->key.contentSize != DRIVE_KEY_LEN ||
        IsEmptyUint8Array(&param->nonce), "Invalid key or nonce")) {
        return RESULT_BAD_PARAM;
    }

    EVP_CIPHER_CTX *ctx = NewCipherCtx(param, true);
    if (IfTrueLogError(ctx == NULL, "NewCipherCtx failed")) {
        return RESULT_BAD_ALLOC;
    }

    ResultCode ret = GetCipherText(ctx, param->aad, plainText, cipherText);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("GetCipherText failed, ret = %" LOG_PUBLIC "d", ret);
        DeleteCipherCtx(&ctx);
        return ret;
    }

    ret = GetTag(ctx, tag);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("GetTag failed, ret = %" LOG_PUBLIC "d", ret);
    }

    DeleteCipherCtx(&ctx);
    return ret;
}

static ResultCode GetPlainText(EVP_CIPHER_CTX *ctx, const Uint8Array aad, const Uint8Array cipherText,
    const Uint8Array tag, Uint8Array *plainText)
{
    int outLen = 0;
    if (!IsEmptyUint8Array(&aad)) {
        if (EVP_DecryptUpdate(ctx, NULL, &outLen, aad.data, aad.contentSize) != OPENSSL_SUCCESS) {
            LOG_ERROR("EVP_DecryptUpdate failed");
            return RESULT_GENERAL_ERROR;
        }
    }

    Uint8Array *tmpPlainText = NewUint8ArrayBySize(cipherText.contentSize);
    if (IfTrueLogError(tmpPlainText == NULL, "NewUint8ArrayBySize failed")) {
        return RESULT_BAD_ALLOC;
    }

    ResultCode ret = RESULT_GENERAL_ERROR;
    do {
        if (EVP_DecryptUpdate(ctx, tmpPlainText->data, &outLen, cipherText.data, cipherText.contentSize) !=
            OPENSSL_SUCCESS) {
            LOG_ERROR("EVP_DecryptUpdate failed");
            break;
        }
        tmpPlainText->contentSize = (uint32_t)outLen;
        if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, tag.contentSize, tag.data) != OPENSSL_SUCCESS) {
            LOG_ERROR("EVP_CIPHER_CTX_ctrl failed");
            break;
        }
        if (EVP_DecryptFinal_ex(ctx, tmpPlainText->data, &outLen) != OPENSSL_SUCCESS) {
            LOG_ERROR("EVP_DecryptFinal_ex failed");
            break;
        }
        ret = RESULT_SUCCESS;
    } while (false);

    if (ret == RESULT_SUCCESS) {
        bool ok = MoveUint8Array(tmpPlainText, plainText);
        if (!ok) {
            LOG_ERROR("CopyUint8Array failed");
            ret = RESULT_BAD_COPY;
        }
    }
    DeleteUint8Array(&tmpPlainText);
    return ret;
}

ResultCode Aes256GcmDecrypt(const AesGcmParam *param, const Uint8Array cipherText, const Uint8Array tag,
    Uint8Array *plainText)
{
    if (IfTrueLogError(param == NULL || IsEmptyUint8Array(&cipherText) || IsEmptyUint8Array(&tag) ||
        plainText == NULL, "Invalid input")) {
        return RESULT_BAD_PARAM;
    }
    if (IfTrueLogError(IsEmptyUint8Array(&param->key) || param->key.contentSize != DRIVE_KEY_LEN ||
        IsEmptyUint8Array(&param->nonce), "Invalid key or nonce")) {
        return RESULT_BAD_PARAM;
    }

    EVP_CIPHER_CTX *ctx = NewCipherCtx(param, false);
    if (IfTrueLogError(ctx == NULL, "NewCipherCtx failed")) {
        return RESULT_BAD_ALLOC;
    }

    ResultCode ret = GetPlainText(ctx, param->aad, cipherText, tag, plainText);
    if (ret != RESULT_SUCCESS) {
        LOG_ERROR("GetPlainText failed, ret = %" LOG_PUBLIC "d", ret);
    }

    DeleteCipherCtx(&ctx);
    return ret;
}

static ResultCode SetHkdfParam(EVP_PKEY_CTX *ctx, const HkdfParam *param)
{
    if (EVP_PKEY_derive_init(ctx) != OPENSSL_SUCCESS) {
        LOG_ERROR("EVP_PKEY_derive_init failed");
        return RESULT_GENERAL_ERROR;
    }

    if (EVP_PKEY_CTX_set_hkdf_md(ctx, EVP_sha256()) != OPENSSL_SUCCESS) {
        LOG_ERROR("EVP_PKEY_CTX_set_hkdf_md failed");
        return RESULT_GENERAL_ERROR;
    }
    if (EVP_PKEY_CTX_set1_hkdf_salt(ctx, param->salt.data, param->salt.contentSize) != OPENSSL_SUCCESS) {
        LOG_ERROR("EVP_PKEY_CTX_set1_hkdf_salt failed");
        return RESULT_GENERAL_ERROR;
    }
    if (EVP_PKEY_CTX_set1_hkdf_key(ctx, param->srcKey.data, param->srcKey.contentSize) != OPENSSL_SUCCESS) {
        LOG_ERROR("EVP_PKEY_CTX_set1_hkdf_key failed");
        return RESULT_GENERAL_ERROR;
    }
    if (!IsEmptyUint8Array(&param->info)) {
        if (EVP_PKEY_CTX_add1_hkdf_info(ctx, param->info.data, param->info.contentSize) != OPENSSL_SUCCESS) {
            LOG_ERROR("EVP_PKEY_CTX_add1_hkdf_info failed");
            return RESULT_GENERAL_ERROR;
        }
    }
    return RESULT_SUCCESS;
}

static ResultCode Hkdf(const HkdfParam *param, Uint8Array *derivedKey)
{
    if (IfTrueLogError(param == NULL || derivedKey == NULL, "Invalid input")) {
        return RESULT_BAD_PARAM;
    }

    EVP_PKEY_CTX *ctx = EVP_PKEY_CTX_new_id(EVP_PKEY_HKDF, NULL);
    if (IfTrueLogError(ctx == NULL, "EVP_PKEY_CTX_new_id failed")) {
        return RESULT_BAD_ALLOC;
    }
    ResultCode ret = RESULT_GENERAL_ERROR;
    do {
        ret = SetHkdfParam(ctx, param);
        if (ret != RESULT_SUCCESS) {
            break;
        }
        Uint8Array *tmpDerivedKey = NewUint8ArrayBySize(param->derivedKeyLen);
        if (tmpDerivedKey == NULL) {
            LOG_ERROR("NewUint8ArrayBySize failed");
            ret = RESULT_BAD_ALLOC;
            break;
        }
        size_t keyLen = param->derivedKeyLen;
        if (EVP_PKEY_derive(ctx, tmpDerivedKey->data, &keyLen) != OPENSSL_SUCCESS) {
            LOG_ERROR("EVP_PKEY_derive failed");
            DeleteUint8Array(&tmpDerivedKey);
            break;
        }
        tmpDerivedKey->contentSize = (uint32_t)keyLen;
        bool ok = MoveUint8Array(tmpDerivedKey, derivedKey);
        DeleteUint8Array(&tmpDerivedKey);
        if (!ok) {
            LOG_ERROR("MoveUint8Array failed");
            ret = RESULT_GENERAL_ERROR;
            break;
        }
        ret = RESULT_SUCCESS;
    } while (false);

    EVP_PKEY_CTX_free(ctx);
    return ret;
}

// This is for example only. Should be implemented in trusted environment.
ResultCode DeriveDeviceKey(const Uint8Array salt, Uint8Array *derivedKey)
{
    const char *defaultPassword = "mock_default_pin_auth_device_key";
    Uint8Array deviceKey = {.data = (uint8_t *)defaultPassword, .contentSize = strlen(defaultPassword),
        .maxSize = strlen(defaultPassword) + 1};
    HkdfParam param = {
        .srcKey = deviceKey,
        .salt = salt,
        .info = EMPTY_ARRAY,
        .derivedKeyLen = DRIVE_KEY_LEN
    };
    return Hkdf(&param, derivedKey);
}
