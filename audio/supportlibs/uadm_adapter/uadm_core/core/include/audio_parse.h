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

#ifndef AUDIO_PARSE_H
#define AUDIO_PARSE_H

#include "audio_control.h"
#include "audio_host.h"

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif
#endif /* __cplusplus */

#define AUDIO_CONFIG_MAX_ITEM            500
#define AUDIO_CTRL_LIST_MAX              100
#define AUDIO_SAPM_COMP_NAME_LIST_MAX    100
#define AUDIO_SAPM_CFG_NAME_LIST_MAX     100
#define AUDIO_SAPM_CFG_CTL_NAME_LIST_MAX 30

enum AudioRegOpsType { AUDIO_SAPM_CTRL_GROUP, AUDIO_SAPM_COMP_GROUP, AUDIO_ROUTE_CFG_GROUP, AUDIO_GROUP_MAX };

struct AudioIdInfo {
    const char *chipName;
    uint32_t chipIdRegister;
    uint32_t chipIdSize;
};

/* sapm control */
struct AudioSapmCtrlConfig {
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

struct AudioSapmCompConfig {
    const char *name;
    uint8_t sapmType;
    uint32_t reg;
    uint32_t mask;
    uint32_t shift;
    uint8_t invert;
    const char *controlName[AUDIO_SAPM_CFG_CTL_NAME_LIST_MAX];
    uint32_t kcontrolsNum;
};

/* enumerated kcontrol */
struct AudioEnumCtrlConfig {
    uint32_t reg;
    uint32_t reg2;
    uint8_t shiftLeft;
    uint8_t shiftRight;
    uint32_t max;
    uint32_t mask;
    uint32_t texts;
    uint32_t values;
    uint32_t sapm;
};

struct AudioRouteConfig {
    const char *sink;
    const char *control;
    const char *source;
};

struct AudioRegCfgGroupNode {
    uint8_t itemNum;
    enum AudioRegOpsType groupIndex;
    struct AudioSapmCtrlConfig *regCfgItem;
    struct AudioSapmCompConfig *sapmCompItem;
    struct AudioRouteConfig *routeItem;
};

struct AudioRegCfgData {
    struct AudioIdInfo audioIdInfo;
    struct AudioRegCfgGroupNode *audioRegParams[AUDIO_GROUP_MAX];
};

int32_t CfgSaveAdapterFromFile(const char *configFilePath, struct AudioConfigInfo *configData, uint32_t *cardNumber);
int32_t AudioGetSapmPathConfig(const struct DeviceResourceIface *devResIns, const struct DeviceResourceNode *rootNode,
    struct AudioRegCfgData *configData);
void AudioReleaseSapmPathConfig(struct AudioRegCfgData *config);

#ifdef __cplusplus
#if __cplusplus
}
#endif
#endif /* __cplusplus */

#endif /* AUDIO_PARSE_H */
