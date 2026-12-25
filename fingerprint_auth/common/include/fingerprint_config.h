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

#ifndef FINGERPRINT_CONFIG_H
#define FINGERPRINT_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

/* Sensor configuration */
enum {
    FP_SENSOR_RETRY_TIMES = 100,
    FP_SENSOR_RETRY_INTERVAL_US = 50000,
    FP_SENSOR_DEFAULT_BAUDRATE = 921600,
};

#define FP_SENSOR_DEVICE_PATH "/dev/ttyUSB0"

/* Algorithm configuration */
enum {
    FP_ALGO_MAX_RETRIES = 100,
    FP_ALGO_RETRY_INTERVAL_US = 50000,
};

/* Timeout configuration (milliseconds) */
enum {
    FP_ENROLL_TIMEOUT_MS = 120000,
    FP_AUTH_TIMEOUT_MS = 20000,
    FP_IDENTIFY_TIMEOUT_MS = 20000,
    FP_RESULT_SEM_WAIT_TIMEOUT_MS = 100000,
    FP_FINISH_SEM_WAIT_TIMEOUT_MS = 15000,
};

/* Image size limits */
enum {
    FP_IMG_MAX_WIDTH = 256,
    FP_IMG_MAX_HEIGHT = 288,
};

/* TEE configuration */
enum {
    FP_TA_OUT_BUFFER_SIZE = 8192,
    FP_TA_OPERATION_START_FLAG = 1,
    FP_TA_FIXED_HEADER = 0xFACE,
};

#define FP_TA_FILE_PATH \
    "/vendor/etc/passthrough/teeos/ta/f8cf10f1-98db-4fd2-8872-e0866bcb5199.sec"

/* BMP file format */
enum {
    FP_BMP_MAGIC_NUMBER = 0x4D42,
    FP_BMP_MIN_HEADER_SIZE = 1078,
    FP_BMP_DEFAULT_BIT_COUNT = 8,
    FP_BMP_DEFAULT_COLOR_COUNT = 256,
    FP_BMP_ROW_ALIGNMENT_BYTES = 4,
};

/* Framework configuration */
enum {
    FP_FRAMEWORK_CA_VERSION = 1,
    FP_DEFAULT_SENSOR_ID = 3,
    FP_DEFAULT_EXECUTOR_TYPE = 0,
};

#define FP_ALGORITHM_LIB_NAME "libfingerprint_auth_algorithm.z.so"
#define FP_GET_VERSION_SYMBOL "GetVersion"
#define FP_GET_ALGO_CA_API_SYMBOL "GetAlgoCaApi"

#ifdef __cplusplus
}
#endif

#endif // FINGERPRINT_CONFIG_H
