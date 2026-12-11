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

#ifndef C_ARRAY_H
#define C_ARRAY_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t *data;
    uint32_t contentSize;
    uint32_t maxSize;
} Uint8Array;

typedef struct {
    uint64_t *data;
    uint32_t contentSize;
    uint32_t maxSize;
} Uint64Array;

#ifdef __cplusplus
#define NULL_POINTER nullptr
#else
#define NULL_POINTER NULL
#endif

#define EMPTY_ARRAY {.data = NULL_POINTER, .contentSize = 0, .maxSize = 0}

void InitUint8Array(Uint8Array *array);
void InitUint8ArrayWithData(Uint8Array *array, const uint8_t *data, uint32_t len);
bool IsValidUint8Array(const Uint8Array *array);
bool IsEmptyUint8Array(const Uint8Array *array);

void InitUint64Array(Uint64Array *array);
void InitUint64ArrayWithData(Uint64Array *array, const uint64_t *data, uint32_t len);
bool IsValidUint64Array(const Uint64Array *array);
bool IsEmptyUint64Array(const Uint64Array *array);

Uint8Array *NewUint8ArrayBySize(uint32_t size);
Uint8Array *NewUint8ArrayByData(const uint8_t *data, uint32_t len);
bool CopyUint8Array(const Uint8Array src, Uint8Array *dst);
bool MoveUint8Array(Uint8Array *src, Uint8Array *dst);
void DeleteUint8Array(Uint8Array **array);
void ClearUint8Array(Uint8Array *array);

Uint64Array *NewUint64ArrayBySize(uint32_t size);
Uint64Array *NewUint64ArrayByData(const uint64_t *data, uint32_t len);
bool CopyUint64Array(const Uint64Array src, Uint64Array *dst);
bool MoveUint64Array(Uint64Array *src, Uint64Array *dst);
void DeleteUint64Array(Uint64Array **array);
void ClearUint64Array(Uint64Array *array);

#ifdef __cplusplus
}
#endif /* __cplusplus */
#endif /* C_ARRAY_H */
