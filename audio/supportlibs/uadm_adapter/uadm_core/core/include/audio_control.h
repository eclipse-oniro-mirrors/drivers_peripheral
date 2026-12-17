/*
 * Copyright (c) 2026 SwanLink (Jiangsu) Technology Development Co., LTD.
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

#ifndef AUDIO_CONTROL_H
#define AUDIO_CONTROL_H

#include "hdf_dlist.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif
#endif /* __cplusplus */

#define AUDIO_ELEMENT_NAME_LEN 64

struct AudioCtrlElemId {
    const char *cardServiceName;
    const char *itemName; /* ASCII name of item */
    int32_t iface;
};

struct AudioCtlElemListReport {
    char name[AUDIO_ELEMENT_NAME_LEN];
    int32_t iface;
};

struct AudioCtrlElemInfo {
    struct AudioCtrlElemId id;
    uint32_t count; /* count of values */
    int32_t type;   /* R: value type - AUDIODRV_CTL_ELEM_IFACE_MIXER_* */
    int32_t min;    /* R: minimum value */
    int32_t max;    /* R: maximum value */
};

struct AudioCtrlElemValue {
    struct AudioCtrlElemId id;
    uint32_t value[2];
};

/* enumerated kcontrol */
struct AudioEnumKcontrol {
    uint32_t reg;
    uint32_t reg2;
    uint8_t shiftLeft;
    uint8_t shiftRight;
    uint32_t max;
    uint32_t mask;
    const char * const *texts;
    const uint32_t *values;
    void *sapm;
};

/* mixer control */
struct AudioMixerControl {
    const char *name;
    uint32_t min;
    uint32_t max;
    int32_t platformMax;
    uint32_t mask;
    uint32_t reg;
    uint32_t rreg; /* right sound channel reg */
    uint32_t shift;
    uint32_t rshift; /* right sound channel reg shift */
    uint32_t invert;
    uint32_t value;
};

struct AudioKcontrol {
    const char *name; /* ASCII name of item */
    int32_t iface;
    int32_t (*Info)(const struct AudioKcontrol *kcontrol, struct AudioCtrlElemInfo *elemInfo);
    int32_t (*Get)(const struct AudioKcontrol *kcontrol, struct AudioCtrlElemValue *elemValue);
    int32_t (*Set)(const struct AudioKcontrol *kcontrol, const struct AudioCtrlElemValue *elemValue);
    void *privateData;
    void *pri;
    unsigned long privateValue;
    struct DListHead list; /* list of controls */
};

#ifdef __cplusplus
#if __cplusplus
}
#endif
#endif /* __cplusplus */

#endif
