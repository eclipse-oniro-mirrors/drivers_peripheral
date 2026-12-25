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

#ifndef MODULE_PLUGIN_H
#define MODULE_PLUGIN_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FP_MODULE_PLUGIN_VERSION 1

/*
 * Result codes (ABI-stable; mapped to framework ResultCode by the C++ wrapper).
 * Values are intentionally independent of the framework enum to preserve ABI
 * compatibility when the framework adds new result codes.
 */
#define FP_MODULE_RESULT_SUCCESS                0
#define FP_MODULE_RESULT_GENERAL_ERROR          1
#define FP_MODULE_RESULT_BAD_PARAM              2
#define FP_MODULE_RESULT_NEED_INIT              3
#define FP_MODULE_RESULT_NOT_FOUND              4
#define FP_MODULE_RESULT_BUSY                   5
#define FP_MODULE_RESULT_CANCELED                6
#define FP_MODULE_RESULT_NOT_SUPPORT             7
#define FP_MODULE_RESULT_NOT_DETECTED            8
#define FP_MODULE_RESULT_COMPARE_FAIL            9
#define FP_MODULE_RESULT_LOCKED                 10
#define FP_MODULE_RESULT_NOT_ENROLLED           11
#define FP_MODULE_RESULT_TIMEOUT                12
#define FP_MODULE_RESULT_ENROLL_PROGRESS        13
#define FP_MODULE_RESULT_ALREADY_ENROLLED       14
#define FP_MODULE_RESULT_SINGLE_AUTH_RESULT     15
#define FP_MODULE_RESULT_BAD_VERIFY             16

/* Sensor types (mirror sensor_capabilities.h for ABI stability) */
#define FP_MODULE_SENSOR_TYPE_UNKNOWN     0
#define FP_MODULE_SENSOR_TYPE_CAPACITIVE  1
#define FP_MODULE_SENSOR_TYPE_OPTICAL     2
#define FP_MODULE_SENSOR_TYPE_ULTRASONIC 3

/* Capability bits */
#define FP_MODULE_CAP_NONE             0
#define FP_MODULE_CAP_ENROLL           (1U << 0)
#define FP_MODULE_CAP_AUTH             (1U << 1)
#define FP_MODULE_CAP_TEMPLATE_STORE   (1U << 2)
#define FP_MODULE_CAP_CERT_CHAIN       (1U << 3)
#define FP_MODULE_CAP_RESULT_SIGN      (1U << 4)
#define FP_MODULE_CAP_CANCEL           (1U << 5)

/* Operation type reported by FpModuleResult */
#define FP_MODULE_OP_NONE     0
#define FP_MODULE_OP_ENROLL   1
#define FP_MODULE_OP_AUTH     2

/*
 * Static module information returned by getInfo.
 * All string pointers are owned by the plugin and remain valid for the
 * lifetime of the FpModuleHandle.
 */
typedef struct {
    const char *vendor;
    const char *model;
    const char *hardwareVersion;
    const char *firmwareVersion;
    uint32_t sensorType;
    uint32_t capabilities;
    uint32_t maxTemplateCount;
    uint32_t maxEnrollAttempts;
} FpModuleInfo;

/*
 * Result of an enroll or auth operation, retrieved via getResult.
 * extraInfo is owned by the plugin and valid until the next getResult call.
 */
typedef struct {
    int32_t result;
    uint64_t templateId;
    int32_t score;
    int32_t remainAttempts;
    int32_t enrollProgress;
    uint32_t operation;
    const uint8_t *extraInfo;
    uint32_t extraInfoLen;
} FpModuleResult;

/*
 * Certificate chain for establishing a secure channel to the module.
 * certData/signature are borrowed for the duration of the setCertChain call.
 */
typedef struct {
    const uint8_t *certData;
    uint32_t certLen;
    const uint8_t *signature;
    uint32_t sigLen;
} FpModuleCertChain;

/*
 * Data for verifying that a result was genuinely produced by the module.
 * The module signs resultData; the host calls verifyResult to check the signature.
 */
typedef struct {
    uint64_t templateId;
    const uint8_t *resultData;
    uint32_t resultLen;
    const uint8_t *signature;
    uint32_t sigLen;
} FpModuleVerifyData;

typedef struct FpModuleHandle FpModuleHandle;

/*
 * C-ABI plugin function-pointer table.
 *
 * Required methods must be non-NULL; the loader rejects plugins that omit them.
 * Optional methods may be NULL — the wrapper returns FP_MODULE_RESULT_NOT_SUPPORT.
 *
 * Threading: the host calls methods serially; the plugin is not required to be
 * thread-safe.
 */
typedef struct {
    uint32_t version;

    /* Lifecycle (required) */
    FpModuleHandle *(*create)(void);
    void (*destroy)(FpModuleHandle *);
    int (*init)(FpModuleHandle *);
    void (*release)(FpModuleHandle *);
    int (*testConnect)(FpModuleHandle *);

    /* Core operations (required) */
    int (*beginEnroll)(FpModuleHandle *, uint64_t templateId);
    int (*beginAuth)(FpModuleHandle *, uint32_t templateCount, const uint64_t *templateIds);
    int (*getResult)(FpModuleHandle *, FpModuleResult *result);

    /* Optional (NULL = not supported) */
    int (*cancel)(FpModuleHandle *);
    const FpModuleInfo *(*getInfo)(FpModuleHandle *);
    int (*setCertChain)(FpModuleHandle *, const FpModuleCertChain *certChain);
    int (*verifyResult)(FpModuleHandle *, const FpModuleVerifyData *verifyData, int *verified);
} FpModulePlugin;

#define FP_MODULE_PLUGIN_SYMBOL "FpModulePluginEntry"

#ifdef __cplusplus
}
#endif

#endif /* MODULE_PLUGIN_H */
