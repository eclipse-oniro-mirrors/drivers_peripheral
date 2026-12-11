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

#include <gtest/gtest.h>

#include "crypto_adapter.h"
#include "c_array.h"
#include "common_define.h"

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

class CryptoAdapterTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/**
 * @tc.name: CryptoAdapterNewEd25519KeyPair_001
 * @tc.desc: verify NewEd25519KeyPair returns valid key pair
 * @tc.type: FUNC
 */
HWTEST_F(CryptoAdapterTest, CryptoAdapterNewEd25519KeyPair_001, TestSize.Level0)
{
    KeyPair *keyPair = NewEd25519KeyPair();
    ASSERT_NE(keyPair, nullptr);
    EXPECT_TRUE(IsEd25519KeyPairValid(keyPair));
    DeleteEd25519KeyPair(&keyPair);
    EXPECT_EQ(keyPair, nullptr);
}

/**
 * @tc.name: CryptoAdapterDeleteEd25519KeyPair_001
 * @tc.desc: verify DeleteEd25519KeyPair with null pointer does not crash
 * @tc.type: FUNC
 */
HWTEST_F(CryptoAdapterTest, CryptoAdapterDeleteEd25519KeyPair_001, TestSize.Level0)
{
    KeyPair *keyPair = nullptr;
    DeleteEd25519KeyPair(&keyPair);
    EXPECT_EQ(keyPair, nullptr);
}

/**
 * @tc.name: CryptoAdapterIsEd25519KeyPairValid_001
 * @tc.desc: verify IsEd25519KeyPairValid with null returns false
 * @tc.type: FUNC
 */
HWTEST_F(CryptoAdapterTest, CryptoAdapterIsEd25519KeyPairValid_001, TestSize.Level0)
{
    EXPECT_FALSE(IsEd25519KeyPairValid(nullptr));
}

/**
 * @tc.name: CryptoAdapterEd25519SignVerify_001
 * @tc.desc: verify Ed25519Sign and Ed25519Verify roundtrip
 * @tc.type: FUNC
 */
HWTEST_F(CryptoAdapterTest, CryptoAdapterEd25519SignVerify_001, TestSize.Level0)
{
    KeyPair *keyPair = NewEd25519KeyPair();
    ASSERT_NE(keyPair, nullptr);
    ASSERT_TRUE(IsEd25519KeyPairValid(keyPair));

    uint8_t msgData[] = "test message for signing";
    Uint8Array message = {};
    InitUint8ArrayWithData(&message, msgData, sizeof(msgData) - 1);

    uint8_t sigData[64] = {0};
    Uint8Array signature = {};
    InitUint8ArrayWithData(&signature, sigData, sizeof(sigData));

    EXPECT_EQ(Ed25519Sign(keyPair, message, &signature), RESULT_SUCCESS);
    EXPECT_EQ(Ed25519Verify(keyPair->publicKey, message, signature), RESULT_SUCCESS);
    ClearUint8Array(&message);
    ClearUint8Array(&signature);
    DeleteEd25519KeyPair(&keyPair);
}

/**
 * @tc.name: CryptoAdapterEd25519Sign_001
 * @tc.desc: verify Ed25519Sign with null keyPair fails
 * @tc.type: FUNC
 */
HWTEST_F(CryptoAdapterTest, CryptoAdapterEd25519Sign_001, TestSize.Level0)
{
    uint8_t msgData[] = "test";
    Uint8Array message = {};
    InitUint8ArrayWithData(&message, msgData, sizeof(msgData) - 1);
    uint8_t sigData[64] = {0};
    Uint8Array signature = {};
    InitUint8ArrayWithData(&signature, sigData, sizeof(sigData));
    EXPECT_NE(Ed25519Sign(nullptr, message, &signature), RESULT_SUCCESS);
    ClearUint8Array(&message);
    ClearUint8Array(&signature);
}

/**
 * @tc.name: CryptoAdapterSecureRandom_001
 * @tc.desc: verify SecureRandom fills buffer with random data
 * @tc.type: FUNC
 */
HWTEST_F(CryptoAdapterTest, CryptoAdapterSecureRandom_001, TestSize.Level0)
{
    uint8_t random[32] = {0};
    EXPECT_EQ(SecureRandom(random, sizeof(random)), RESULT_SUCCESS);
    /* Verify not all zeros */
    bool allZero = true;
    for (size_t i = 0; i < sizeof(random); ++i) {
        if (random[i] != 0) {
            allZero = false;
            break;
        }
    }
    EXPECT_FALSE(allZero);
}

/**
 * @tc.name: CryptoAdapterSecureRandom_002
 * @tc.desc: verify SecureRandom generates different values on successive calls
 * @tc.type: FUNC
 */
HWTEST_F(CryptoAdapterTest, CryptoAdapterSecureRandom_002, TestSize.Level0)
{
    uint8_t random1[32] = {0};
    uint8_t random2[32] = {0};
    ASSERT_EQ(SecureRandom(random1, sizeof(random1)), RESULT_SUCCESS);
    ASSERT_EQ(SecureRandom(random2, sizeof(random2)), RESULT_SUCCESS);
    bool identical = true;
    for (size_t i = 0; i < sizeof(random1); ++i) {
        if (random1[i] != random2[i]) {
            identical = false;
            break;
        }
    }
    EXPECT_FALSE(identical);
}

/**
 * @tc.name: CryptoAdapterAes256Gcm_001
 * @tc.desc: verify AES-256-GCM encrypt then decrypt roundtrip
 * @tc.type: FUNC
 */
HWTEST_F(CryptoAdapterTest, CryptoAdapterAes256Gcm_001, TestSize.Level0)
{
    uint8_t keyData[32] = {0};
    for (int i = 0; i < 32; ++i) {
        keyData[i] = static_cast<uint8_t>(i);
    }
    uint8_t nonceData[12] = {0};
    for (int i = 0; i < 12; ++i) {
        nonceData[i] = static_cast<uint8_t>(i + 1);
    }

    AesGcmParam param = {};
    InitUint8ArrayWithData(&param.key, keyData, sizeof(keyData));
    InitUint8ArrayWithData(&param.nonce, nonceData, sizeof(nonceData));
    InitUint8ArrayWithData(&param.aad, nullptr, 0);

    uint8_t plainData[] = "hello world encryption test";
    Uint8Array plainText = {};
    InitUint8ArrayWithData(&plainText, plainData, sizeof(plainData) - 1);

    uint8_t cipherData[64] = {0};
    Uint8Array cipherText = {};
    InitUint8ArrayWithData(&cipherText, cipherData, sizeof(cipherData));
    uint8_t tagData[16] = {0};
    Uint8Array tag = {};
    InitUint8ArrayWithData(&tag, tagData, sizeof(tagData));

    EXPECT_EQ(Aes256GcmEncrypt(&param, plainText, &cipherText, &tag), RESULT_SUCCESS);

    uint8_t decryptedData[64] = {0};
    Uint8Array decryptedText = {};
    InitUint8ArrayWithData(&decryptedText, decryptedData, sizeof(plainData) - 1);
    EXPECT_EQ(Aes256GcmDecrypt(&param, cipherText, tag, &decryptedText), RESULT_SUCCESS);

    /* Verify decrypted text matches original */
    ASSERT_EQ(decryptedText.contentSize, plainText.contentSize);
    EXPECT_EQ(memcmp(decryptedData, plainData, plainText.contentSize), 0);
    ClearUint8Array(&param.key);
    ClearUint8Array(&param.nonce);
    ClearUint8Array(&param.aad);
    ClearUint8Array(&plainText);
    ClearUint8Array(&cipherText);
    ClearUint8Array(&tag);
    ClearUint8Array(&decryptedText);
}

/**
 * @tc.name: CryptoAdapterDeriveDeviceKey_001
 * @tc.desc: verify DeriveDeviceKey produces a non-empty key
 * @tc.type: FUNC
 */
HWTEST_F(CryptoAdapterTest, CryptoAdapterDeriveDeviceKey_001, TestSize.Level0)
{
    uint8_t saltData[32] = {0};
    for (int i = 0; i < 32; ++i) {
        saltData[i] = static_cast<uint8_t>(i);
    }
    Uint8Array salt = {};
    InitUint8ArrayWithData(&salt, saltData, sizeof(saltData));

    uint8_t keyData[32] = {0};
    Uint8Array derivedKey = {};
    InitUint8ArrayWithData(&derivedKey, keyData, sizeof(keyData));

    EXPECT_EQ(DeriveDeviceKey(salt, &derivedKey), RESULT_SUCCESS);
    /* Verify not all zeros */
    bool allZero = true;
    for (size_t i = 0; i < sizeof(keyData); ++i) {
        if (keyData[i] != 0) {
            allZero = false;
            break;
        }
    }
    EXPECT_FALSE(allZero);
    ClearUint8Array(&salt);
    ClearUint8Array(&derivedKey);
}
} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
