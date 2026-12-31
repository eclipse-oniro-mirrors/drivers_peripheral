/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

/**
 * @file vdec_service_api.h
 *
 * @brief Framework version of the chip-side decode service header.
 *
 * video_api.h includes this header for the VdecParamType/VdecParamInfo types
 * used by HAL_VdecGetParam/HAL_VdecSetParam. The real chip SDK provides its
 * own version; this framework version defines the minimal ABI the lite codec
 * HDI adapter relies on: the parameter type values below and a 4-byte
 * parameter value union. When replacing this file with the SDK version, keep
 * those two parts compatible.
 */

#ifndef VDEC_SERVICE_API_H
#define VDEC_SERVICE_API_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* Single decode parameter type used by HAL_VdecGetParam/HAL_VdecSetParam. */
enum VdecParamType {
    VDEC_PARAM_TYPE_NONE = 0,       /* No parameter */
    VDEC_PARAM_TYPE_STANDARD,       /* Codec standard */
    VDEC_PARAM_TYPE_PIC_SIZE,       /* Picture size */
    VDEC_PARAM_TYPE_PIXEL_FORMAT,   /* Output pixel format */
    VDEC_PARAM_TYPE_FRAME_RATE,     /* Frame rate */
    VDEC_PARAM_TYPE_STREAM_SINGLE,  /* Single-buffer stream mode */
    VDEC_PARAM_TYPE_MAX,            /* Maximum value, invalid type */
};
typedef enum VdecParamType VdecParamType;

/* Value of one decode parameter (4-byte union). */
typedef union {
    int32_t intValue;      /* Generic integer value */
    uint32_t uintValue;    /* Generic unsigned integer value */
    bool boolValue;        /* Generic boolean value */
} VdecParamInfo;

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* VDEC_SERVICE_API_H */
