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

#ifndef FINGERPRINT_LOG_H
#define FINGERPRINT_LOG_H

#include <stdio.h>

#include "hdf_log.h"

#ifdef __cplusplus
extern "C" {
#endif

#undef LOG_TAG
#define LOG_TAG "FINGERPRINT_AUTH_IMPL"

#undef LOG_DOMAIN
#define LOG_DOMAIN 0xD002417

#ifdef __FILE_NAME__
#define FINGERPRINT_LOG_FILE __FILE_NAME__
#else
#define FINGERPRINT_LOG_FILE (__builtin_strrchr(__FILE__, '/') ? __builtin_strrchr(__FILE__, '/') + 1 : __FILE__)
#endif

#ifdef LOG_CONSOLE
#define LOG_PUBLIC
#else
#define LOG_PUBLIC "{public}"
#endif

#define DECORATOR_HDFLOG(op, fmt, args...) \
    do { \
        op("[%" LOG_PUBLIC "s@%" LOG_PUBLIC "s:%" LOG_PUBLIC "d] " fmt "\n", __FUNCTION__, \
            FINGERPRINT_LOG_FILE, __LINE__, ##args); \
    } while (0)

#ifdef LOG_CONSOLE
#define LOG_DEBUG(fmt, ...) DECORATOR_HDFLOG(printf, fmt, ##__VA_ARGS__)
#define LOG_INFO(fmt, ...) DECORATOR_HDFLOG(printf, fmt, ##__VA_ARGS__)
#define LOG_WARN(fmt, ...) DECORATOR_HDFLOG(printf, fmt, ##__VA_ARGS__)
#define LOG_ERROR(fmt, ...) DECORATOR_HDFLOG(printf, fmt, ##__VA_ARGS__)
#else
#define LOG_DEBUG(fmt, ...) DECORATOR_HDFLOG(HDF_LOGI, fmt, ##__VA_ARGS__)
#define LOG_INFO(fmt, ...) DECORATOR_HDFLOG(HDF_LOGI, fmt, ##__VA_ARGS__)
#define LOG_WARN(fmt, ...) DECORATOR_HDFLOG(HDF_LOGW, fmt, ##__VA_ARGS__)
#define LOG_ERROR(fmt, ...) DECORATOR_HDFLOG(HDF_LOGE, fmt, ##__VA_ARGS__)
#endif

#ifdef __cplusplus
}
#endif

#endif // FINGERPRINT_LOG_H
