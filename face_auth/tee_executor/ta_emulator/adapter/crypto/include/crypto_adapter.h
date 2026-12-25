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

#ifndef CRYPTO_ADAPTER_H
#define CRYPTO_ADAPTER_H

#include <stdbool.h>

#include "common_define.h"
#include "c_array.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    Uint8Array publicKey;
    Uint8Array privateKey;
} KeyPair;

typedef struct {
    Uint8Array key;
    Uint8Array nonce;
    Uint8Array aad;
} AesGcmParam;

typedef struct {
    Uint8Array srcKey;
    Uint8Array salt;
    Uint8Array info;
    uint32_t derivedKeyLen;
} HkdfParam;

KeyPair *NewEd25519KeyPair(void);
void DeleteEd25519KeyPair(KeyPair **keyPair);

bool IsEd25519KeyPairValid(const KeyPair *keyPair);

ResultCode Ed25519Sign(const KeyPair *keyPair, const Uint8Array message, Uint8Array *signature);
ResultCode Ed25519Verify(const Uint8Array publicKey, const Uint8Array message,
    const Uint8Array signature);

ResultCode SecureRandom(uint8_t *random, uint32_t size);

ResultCode Aes256GcmEncrypt(const AesGcmParam *param, const Uint8Array plainText,
    Uint8Array *cipherText, Uint8Array *tag);
ResultCode Aes256GcmDecrypt(const AesGcmParam *param, const Uint8Array cipherText,
    const Uint8Array tag, Uint8Array *plainText);

ResultCode DeriveDeviceKey(const Uint8Array salt, Uint8Array *derivedKey);

#ifdef __cplusplus
}
#endif

#endif /* CRYPTO_ADAPTER_H */
