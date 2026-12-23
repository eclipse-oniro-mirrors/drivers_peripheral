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

#include "audio_parse.h"
#include "audio_host.h"
#include "audio_sapm.h"
#include "audio_uhdf_log.h"
#include "cJSON.h"
#include "device_resource_if.h"
#include "hdf_base.h"
#include "osal_mem.h"
#include "securec.h"

#define HDF_LOG_TAG HDF_AUDIO_UADM

#define HW_INFO               "hwInfo"
#define PORT_INFO_LIST_LENGHT 12
#define MAX_CTRL_NUM          20
#define COMP_NAME_LEN         20
#define AUDIO_CONFIG_FILE_MAX (2 * 1024) // 2KB

enum AudioAddrCfgIndex { AUDIO_ADDR_CFG_REG_INDEX = 0, AUDIO_ADDR_CFG_VALUE_INDEX, AUDIO_ADDR_CFG_INDEX_MAX };

enum AudioRouteCfgIndex {
    AUDIO_ROUTE_CFG_INDEX_SINK = 0,
    AUDIO_ROUTE_CFG_INDEX_CONTROL,
    AUDIO_ROUTE_CFG_INDEX_SOURCE,
    AUDIO_ROUTE_CFG_INDEX_MAX
};

static char *g_audioRegGroupName[AUDIO_GROUP_MAX] = {"sapmCtrlConfig", "sapmComponentConfig", "routeConfig"};

static int32_t CfgCopyNameField(char *dst, const char *fieldName, const char *src)
{
    if (dst == NULL || src == NULL) {
        AUDIO_FUNC_LOGE("%{public}s is null!", fieldName);
        return HDF_ERR_INVALID_PARAM;
    }
    size_t len = strlen(src);
    if (len >= AUDIO_NAME_LENTH) {
        AUDIO_FUNC_LOGE("%{public}s length %{public}zu exceeds %{public}d!",
            fieldName, len, AUDIO_NAME_LENTH - 1);
        return HDF_FAILURE;
    }
    if (strcpy_s(dst, AUDIO_NAME_LENTH, src) != EOK) {
        AUDIO_FUNC_LOGE("copy %{public}s failed!", fieldName);
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static uint32_t AudioBitWidthToSampFormat(uint32_t bitWidth)
{
    switch (bitWidth) {
        case BIT_WIDTH8:
            return AUDIO_SAMPLE_FORMAT_S8;
        case BIT_WIDTH16:
            return AUDIO_SAMPLE_FORMAT_S16;
        case BIT_WIDTH24:
            return AUDIO_SAMPLE_FORMAT_S24;
        case BIT_WIDTH32:
            return AUDIO_SAMPLE_FORMAT_S32;
        default:
            return AUDIO_SAMPLE_FORMAT_S16;
    }
}

static int32_t ParseAudioDevFormat(cJSON *formatItem, struct AudioDevFormat *devFormat)
{
    cJSON *item = NULL;
    cJSON *rateItem = NULL;

    item = cJSON_GetObjectItem(formatItem, "bitWidth");
    if (item == NULL) {
        AUDIO_FUNC_LOGE("bitWidth is null!");
        return HDF_FAILURE;
    }
    devFormat->devPcmFormat = AudioBitWidthToSampFormat(item->valueint);

    item = cJSON_GetObjectItem(formatItem, "channels");
    if (item == NULL) {
        /* historical misspelling, kept so older config files keep parsing */
        item = cJSON_GetObjectItem(formatItem, "channls");
    }
    if (item == NULL) {
        AUDIO_FUNC_LOGE("channels is null!");
        return HDF_FAILURE;
    }
    devFormat->devChannls = item->valueint;

    item = cJSON_GetObjectItem(formatItem, "rates");
    if (item == NULL) {
        AUDIO_FUNC_LOGE("rates is null!");
        return HDF_FAILURE;
    }
    devFormat->devRateCount = cJSON_GetArraySize(item);
    if (devFormat->devRateCount <= 0) {
        AUDIO_FUNC_LOGE("devRateCount: %{public}d failed!", devFormat->devRateCount);
        return HDF_FAILURE;
    } else if (devFormat->devRateCount > MAX_RATE_COUNT) {
        AUDIO_FUNC_LOGE("devRateCount: %{public}d over max: %{public}d failed!",
            devFormat->devRateCount, MAX_RATE_COUNT);
        return HDF_FAILURE;
    }

    for (uint32_t j = 0; j < devFormat->devRateCount; j++) {
        rateItem = cJSON_GetArrayItem(item, j);
        if (cJSON_IsNumber(rateItem)) {
            devFormat->devRate[j] = rateItem->valueint;
        }
    }
    return HDF_SUCCESS;
}

static int32_t ParseAudioFormats(cJSON *formatArray, struct AudioDevFormat *devFormat, uint32_t formatCount)
{
    cJSON *formatItem = NULL;

    for (uint32_t i = 0; i < formatCount; i++) {
        formatItem = cJSON_GetArrayItem(formatArray, i);
        if (formatItem == NULL) {
            AUDIO_FUNC_LOGE("formatItem is null!");
            return HDF_FAILURE;
        }
        if (ParseAudioDevFormat(formatItem, &devFormat[i]) != HDF_SUCCESS) {
            return HDF_FAILURE;
        }
    }
    return HDF_SUCCESS;
}

static int32_t CfgSaveRenderDescription(cJSON *desc, struct AudioDeviceDescription *description)
{
    cJSON *renderFormat = NULL;
    struct AudioDevFormat *renderDevFormat = NULL;

    renderFormat = cJSON_GetObjectItem(desc, "renderFormat");
    if (renderFormat == NULL) {
        description->supportRender = false;
        return HDF_SUCCESS;
    }

    description->renderFormatCount = cJSON_GetArraySize(renderFormat);
    if (description->renderFormatCount <= 0) {
        AUDIO_FUNC_LOGE("Get renderFormatCount failed!");
        return HDF_FAILURE;
    } else if (description->renderFormatCount > MAX_FORMAT_COUNT) {
        AUDIO_FUNC_LOGE("Read renderFormatCount is %{public}d over max num %{public}d!",
            description->renderFormatCount, MAX_FORMAT_COUNT);
        return HDF_FAILURE;
    }

    renderDevFormat = OsalMemCalloc(sizeof(struct AudioDevFormat) * description->renderFormatCount);
    if (renderDevFormat == NULL) {
        AUDIO_FUNC_LOGE("Malloc description fail!");
        return HDF_ERR_MALLOC_FAIL;
    }

    if (ParseAudioFormats(renderFormat, renderDevFormat, description->renderFormatCount) != HDF_SUCCESS) {
        OsalMemFree(renderDevFormat);
        return HDF_FAILURE;
    }

    description->supportRender = true;
    description->renderDevFormat = renderDevFormat;
    return HDF_SUCCESS;
}

static int32_t CfgSaveCaptureDescription(cJSON *desc, struct AudioDeviceDescription *description)
{
    cJSON *captureFormat = NULL;
    struct AudioDevFormat *captureDevFormat = NULL;

    captureFormat = cJSON_GetObjectItem(desc, "captureFormat");
    if (captureFormat == NULL) {
        description->supportCapture = false;
        return HDF_SUCCESS;
    }

    description->captureFormatCount = cJSON_GetArraySize(captureFormat);
    if (description->captureFormatCount <= 0) {
        AUDIO_FUNC_LOGE("Get captureFormatCount failed!");
        return HDF_FAILURE;
    } else if (description->captureFormatCount > MAX_FORMAT_COUNT) {
        AUDIO_FUNC_LOGE("Read captureFormatCount is %{public}d over max num %{public}d!",
            description->captureFormatCount, MAX_FORMAT_COUNT);
        return HDF_FAILURE;
    }

    captureDevFormat = OsalMemCalloc(sizeof(struct AudioDevFormat) * description->captureFormatCount);
    if (captureDevFormat == NULL) {
        AUDIO_FUNC_LOGE("Malloc description fail!");
        return HDF_ERR_MALLOC_FAIL;
    }

    if (ParseAudioFormats(captureFormat, captureDevFormat, description->captureFormatCount) != HDF_SUCCESS) {
        OsalMemFree(captureDevFormat);
        return HDF_FAILURE;
    }

    description->supportCapture = true;
    description->captureDevFormat = captureDevFormat;
    return HDF_SUCCESS;
}

static int32_t CfgSaveDeviceDesp(cJSON *adapter, struct AudioConfigInfo *configData)
{
    int ret;
    cJSON *desc = NULL;
    struct AudioDeviceDescription *description = NULL;

    if (adapter == NULL || configData == NULL) {
        AUDIO_FUNC_LOGE("input param is null!");
        return HDF_FAILURE;
    }

    desc = cJSON_GetObjectItem(adapter, "description");
    if (desc == NULL) {
        AUDIO_FUNC_LOGE("Get description from json failed!");
        return HDF_FAILURE;
    }

    description = OsalMemCalloc(sizeof(struct AudioDeviceDescription));
    if (description == NULL) {
        AUDIO_FUNC_LOGE("Malloc description fail!");
        return HDF_ERR_MALLOC_FAIL;
    }

    ret = CfgSaveRenderDescription(desc, description);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("CfgSaveRenderDescription failed!");
        OsalMemFree(description);
        return HDF_FAILURE;
    }

    ret = CfgSaveCaptureDescription(desc, description);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("CfgSaveCaptureDescription failed!");
        OsalMemFree(description->renderDevFormat);
        description->renderDevFormat = NULL;
        OsalMemFree(description);
        return HDF_FAILURE;
    }

    configData->deviceDescription = description;

    return HDF_SUCCESS;
}

static int32_t CfgSaveAdapterName(cJSON *adapter, struct AudioConfigInfo *configData)
{
    cJSON *item = NULL;

    item = cJSON_GetObjectItem(adapter, "cardName");
    if (item == NULL || item->valuestring == NULL) {
        AUDIO_FUNC_LOGE("cardName is null!");
        return HDF_FAILURE;
    }
    return CfgCopyNameField(configData->cardServiceName, "cardName", item->valuestring);
}

static int32_t CfgSaveAdapterType(cJSON *adapter, struct AudioConfigInfo *configData)
{
    cJSON *item = NULL;
    const char *adapterType = NULL;

    item = cJSON_GetObjectItem(adapter, "adapterName");
    if (item != NULL && item->valuestring != NULL && item->valuestring[0] != '\0') {
        adapterType = item->valuestring;
    } else if (strstr(configData->cardServiceName, "usb") != NULL) {
        /* Configs written before adapterName existed keep the old service name based classification */
        adapterType = "usb";
    } else if (strstr(configData->cardServiceName, "hdmi") != NULL) {
        adapterType = "hdmi";
    } else {
        adapterType = "primary";
    }

    /*
     * This field only tells the HAL which adapter a card belongs to, so an oversized value is truncated here
     * instead of failing the parse, which would drop the whole card over a classification string. The limit
     * leaves room for the terminator inside the AUDIO_NAME_LENTH buffer.
     */
    size_t typeLen = strlen(adapterType);
    if (typeLen > AUDIO_NAME_LENTH - 1) {
        AUDIO_FUNC_LOGW("adapterName %{public}s is too long, truncated.", adapterType);
        typeLen = AUDIO_NAME_LENTH - 1;
    }

    if (memcpy_s(configData->adapterName, AUDIO_NAME_LENTH, adapterType, typeLen) != EOK) {
        AUDIO_FUNC_LOGE("memcpy_s adapterName fail!");
        typeLen = 0;
    }
    /* An empty adapterName makes the adapter fall back to the service name based classification */
    configData->adapterName[typeLen] = '\0';

    return HDF_SUCCESS;
}

static int32_t CfgSaveCodecName(cJSON *adapter, struct AudioConfigInfo *configData)
{
    cJSON *item = NULL;

    item = cJSON_GetObjectItem(adapter, "codecName");
    if (item == NULL || item->valuestring == NULL) {
        AUDIO_FUNC_LOGE("codecName is null!");
        return HDF_FAILURE;
    }
    return CfgCopyNameField(configData->codecName, "codecName", item->valuestring);
}

static int32_t CfgSaveDmaName(cJSON *adapter, struct AudioConfigInfo *configData)
{
    cJSON *item = NULL;

    item = cJSON_GetObjectItem(adapter, "dmaName");
    if (item == NULL || item->valuestring == NULL) {
        AUDIO_FUNC_LOGE("dmaName is null!");
        return HDF_FAILURE;
    }
    return CfgCopyNameField(configData->platformName, "dmaName", item->valuestring);
}

static int32_t CfgSaveDaiName(cJSON *adapter, struct AudioConfigInfo *configData)
{
    cJSON *item = NULL;

    item = cJSON_GetObjectItem(adapter, "daiName");
    if (item == NULL || item->valuestring == NULL) {
        AUDIO_FUNC_LOGE("daiName is null!");
        return HDF_FAILURE;
    }
    return CfgCopyNameField(configData->cpuDaiName, "daiName", item->valuestring);
}

static int32_t CfgSaveDspName(cJSON *adapter, struct AudioConfigInfo *configData)
{
    cJSON *item = NULL;

    item = cJSON_GetObjectItem(adapter, "dspName");
    if (item == NULL || item->valuestring == NULL) {
        AUDIO_FUNC_LOGE("dspName is null!");
        return HDF_FAILURE;
    }
    return CfgCopyNameField(configData->dspName, "dspName", item->valuestring);
}

static int32_t CfgSaveAdapterStruct(cJSON *adapter, struct AudioConfigInfo *configData)
{
    int32_t ret;

    if (adapter == NULL || configData == NULL) {
        AUDIO_FUNC_LOGE("input param is null!");
        return HDF_FAILURE;
    }

    if (CfgSaveAdapterName(adapter, configData) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    if (CfgSaveAdapterType(adapter, configData) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    if (CfgSaveCodecName(adapter, configData) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    if (CfgSaveDmaName(adapter, configData) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    if (CfgSaveDaiName(adapter, configData) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    if (CfgSaveDspName(adapter, configData) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    ret = CfgSaveDeviceDesp(adapter, configData);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("CfgSaveDeviceDesp failed!");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

static void CfgReleaseConfigInfo(struct AudioConfigInfo *configData, uint32_t count)
{
    if (configData == NULL) {
        return;
    }
    for (uint32_t i = 0; i < count; i++) {
        if (configData[i].deviceDescription == NULL) {
            continue;
        }
        OsalMemFree(configData[i].deviceDescription->renderDevFormat);
        configData[i].deviceDescription->renderDevFormat = NULL;
        OsalMemFree(configData[i].deviceDescription->captureDevFormat);
        configData[i].deviceDescription->captureDevFormat = NULL;
        OsalMemFree(configData[i].deviceDescription);
        configData[i].deviceDescription = NULL;
    }
}

static int32_t CfgParseAdapterItems(cJSON *adapterObj, struct AudioConfigInfo *configData, uint32_t *cardNumber)
{
    cJSON *adapterItems = NULL;

    if (adapterObj == NULL || configData == NULL || cardNumber == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    adapterItems = cJSON_GetObjectItem(adapterObj, "cards");
    if (adapterItems == NULL) {
        AUDIO_FUNC_LOGE("Get adapterItems from json failed!\n");
        return HDF_FAILURE;
    }
    *cardNumber = cJSON_GetArraySize(adapterItems);
    if (*cardNumber <= 0) {
        AUDIO_FUNC_LOGE("Get adapter number failed!");
        return HDF_FAILURE;
    } else if (*cardNumber > MAX_CARD_NUMBER) {
        AUDIO_FUNC_LOGE("Read adapters number is %{public}d over max num %{public}d!", *cardNumber, MAX_CARD_NUMBER);
        return HDF_FAILURE;
    }

    for (uint32_t i = 0; i < *cardNumber; ++i) {
        cJSON *adapter = NULL;
        adapter = cJSON_GetArrayItem(adapterItems, i);
        if (adapter == NULL) {
            AUDIO_FUNC_LOGE("Get adapter %{public}u from json failed!", i);
            CfgReleaseConfigInfo(configData, *cardNumber);
            *cardNumber = 0;
            return HDF_FAILURE;
        }
        int32_t ret = CfgSaveAdapterStruct(adapter, &configData[i]);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("CfgSaveAdapterStruct failed at card %{public}u!", i);
            CfgReleaseConfigInfo(configData, *cardNumber);
            *cardNumber = 0;
            return HDF_FAILURE;
        }
    }

    return HDF_SUCCESS;
}

static int32_t ReadConfigFileContent(FILE *fp, char **pJsonStr, int32_t jsonStrSize)
{
    *pJsonStr = (char *)OsalMemCalloc((uint32_t)jsonStrSize + 1);
    if (*pJsonStr == NULL) {
        AUDIO_FUNC_LOGE("OsalMemCalloc pJsonStr failed!");
        return HDF_FAILURE;
    }
    if (fread(*pJsonStr, jsonStrSize, 1, fp) != 1) {
        AUDIO_FUNC_LOGE("Read to config file failed!!!");
        OsalMemFree(*pJsonStr);
        *pJsonStr = NULL;
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static char *CfgReadAdapterFile(const char *fpath)
{
    FILE *fp = NULL;
    char *pJsonStr = NULL;
    char pathBuf[PATH_MAX] = {0};
    int32_t jsonStrSize;

    if (fpath == NULL) {
        AUDIO_FUNC_LOGE("Parameter is null!!!");
        return NULL;
    }

    if (strlen(fpath) >= PATH_MAX) {
        AUDIO_FUNC_LOGE("fpath is too long!!!");
        return NULL;
    }

    if (realpath(fpath, pathBuf) == NULL) {
        AUDIO_FUNC_LOGE("File path invalid!");
        return NULL;
    }

    fp = fopen(pathBuf, "r");
    if (fp == NULL) {
        AUDIO_FUNC_LOGE("Can not open config file [ %{public}s ].", fpath);
        return NULL;
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
        AUDIO_FUNC_LOGE("fseek configuration file error!");
        (void)fclose(fp);
        return NULL;
    }

    jsonStrSize = ftell(fp);
    if (jsonStrSize < 0) {
        AUDIO_FUNC_LOGE("ftell configuration file error!");
        (void)fclose(fp);
        return NULL;
    }
    if (jsonStrSize == 0) {
        AUDIO_FUNC_LOGE("The configuration file size <= 0!");
        (void)fclose(fp);
        return NULL;
    }

    rewind(fp);
    if (jsonStrSize > AUDIO_CONFIG_FILE_MAX) {
        AUDIO_FUNC_LOGE("The configuration file is too large to load!");
        (void)fclose(fp);
        return NULL;
    }

    if (ReadConfigFileContent(fp, &pJsonStr, jsonStrSize) != HDF_SUCCESS) {
        (void)fclose(fp);
        return NULL;
    }

    (void)fclose(fp);
    return pJsonStr;
}

int32_t CfgSaveAdapterFromFile(const char *configFilePath, struct AudioConfigInfo *configData, uint32_t *cardNumber)
{
    cJSON *adapterObj = NULL;
    char *configBuf = NULL;

    if (configFilePath == NULL || configData == NULL || cardNumber == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }
    *cardNumber = 0;
    if (memset_s(configData, sizeof(*configData) * MAX_CARD_NUMBER, 0,
            sizeof(*configData) * MAX_CARD_NUMBER) != EOK) {
        AUDIO_FUNC_LOGE("clear configData failed!");
        return HDF_FAILURE;
    }

    configBuf = CfgReadAdapterFile(configFilePath);
    if (configBuf == NULL) {
        AUDIO_FUNC_LOGE("CfgReadAdapterFile %{public}s failed!", configFilePath);
        return HDF_FAILURE;
    }
    adapterObj = cJSON_Parse(configBuf);
    if (adapterObj == NULL) {
        AUDIO_FUNC_LOGE("Parse json file %{public}s failed!", configFilePath);
        OsalMemFree(configBuf);
        return HDF_FAILURE;
    }
    OsalMemFree(configBuf);

    int32_t ret = CfgParseAdapterItems(adapterObj, configData, cardNumber);
    if (ret != HDF_SUCCESS) {
        cJSON_Delete(adapterObj);
        CfgReleaseConfigInfo(configData, MAX_CARD_NUMBER);
        *cardNumber = 0;
        AUDIO_FUNC_LOGE("Parse adapter items failed!");
        return HDF_FAILURE;
    }

    cJSON_Delete(adapterObj);
    return HDF_SUCCESS;
}

static uint32_t GetAudioRegGroupNameIndex(const char *name)
{
    uint32_t index;

    if (name == NULL) {
        return AUDIO_GROUP_MAX;
    }

    for (index = 0; index < AUDIO_GROUP_MAX; ++index) {
        if ((g_audioRegGroupName[index] != NULL) && (strcmp(name, g_audioRegGroupName[index]) == 0)) {
            break;
        }
    }

    return index;
}

static uint32_t GetRegArray(const struct DeviceResourceIface *parser, const struct DeviceResourceNode *regNode,
    struct AudioRegCfgGroupNode *group)
{
    int32_t index;
    const struct DeviceResourceNode *tempNode = NULL;
    struct DeviceResourceNode *childNode = NULL;
    int32_t num = 0;

    if (group == NULL || parser == NULL || regNode == NULL) {
        AUDIO_FUNC_LOGE("Input para check error");
        return HDF_FAILURE;
    }

    index = group->groupIndex;
    if (index >= AUDIO_GROUP_MAX) {
        AUDIO_FUNC_LOGE("Input indexMax=%d error", index);
        return HDF_FAILURE;
    }

    tempNode = parser->GetChildNode(regNode, g_audioRegGroupName[index]);
    if (tempNode == NULL) {
        AUDIO_FUNC_LOGE("tempNode is null");
        return HDF_FAILURE;
    }

    DEV_RES_NODE_FOR_EACH_CHILD_NODE(tempNode, childNode)
    {
        num++;
    }

    if (num <= 0 || num > AUDIO_CONFIG_MAX_ITEM) {
        AUDIO_FUNC_LOGE("parser %s element num failed", g_audioRegGroupName[index]);
        return HDF_FAILURE;
    }

    group->itemNum = num;

    return HDF_SUCCESS;
}

static int32_t ParseSapmCtrlStringAttr(const struct DeviceResourceIface *parser,
    const struct DeviceResourceNode *attrNode, struct AudioSapmCtrlConfig *config)
{
    int32_t ret;

    ret = parser->GetString(attrNode, "name", &config->name, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("parser name reg AudioSapmCtrlConfig failed!");
        return HDF_SUCCESS;
    }
    return HDF_SUCCESS;
}

static int32_t ParseSapmCtrlUint32Attrs(const struct DeviceResourceIface *parser,
    const struct DeviceResourceNode *attrNode, struct AudioSapmCtrlConfig *config)
{
    int32_t ret;

    ret = parser->GetUint32(attrNode, "reg", &config->reg, AUDIO_NO_SAPM_REG);
    if (ret != HDF_SUCCESS) {
        return HDF_SUCCESS;
    }
    ret = parser->GetUint32(attrNode, "rreg", &config->rreg, AUDIO_NO_SAPM_REG);
    if (ret != HDF_SUCCESS) {
        return HDF_SUCCESS;
    }
    ret = parser->GetUint32(attrNode, "shift", &config->shift, AUDIO_NO_SAPM_REG);
    if (ret != HDF_SUCCESS) {
        return HDF_SUCCESS;
    }
    ret = parser->GetUint32(attrNode, "rshift", &config->rshift, AUDIO_NO_SAPM_REG);
    if (ret != HDF_SUCCESS) {
        return HDF_SUCCESS;
    }
    ret = parser->GetUint32(attrNode, "min", &config->min, AUDIO_NO_SAPM_REG);
    if (ret != HDF_SUCCESS) {
        return HDF_SUCCESS;
    }
    ret = parser->GetUint32(attrNode, "max", &config->max, AUDIO_NO_SAPM_REG);
    if (ret != HDF_SUCCESS) {
        return HDF_SUCCESS;
    }
    ret = parser->GetUint32(attrNode, "mask", &config->mask, AUDIO_NO_SAPM_REG);
    if (ret != HDF_SUCCESS) {
        return HDF_SUCCESS;
    }
    ret = parser->GetUint32(attrNode, "invert", &config->invert, AUDIO_NO_SAPM_REG);
    if (ret != HDF_SUCCESS) {
        return HDF_SUCCESS;
    }
    ret = parser->GetUint32(attrNode, "value", &config->value, AUDIO_NO_SAPM_REG);
    if (ret != HDF_SUCCESS) {
        return HDF_SUCCESS;
    }
    return HDF_SUCCESS;
}

static int32_t ParseSapmCtrlConfig(const struct DeviceResourceIface *parser, const struct DeviceResourceNode *attrNode,
    struct AudioSapmCtrlConfig *config)
{
    int32_t ret;

    if (parser == NULL || attrNode == NULL || config == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    ret = ParseSapmCtrlStringAttr(parser, attrNode, config);
    if (ret != HDF_SUCCESS) {
        return ret;
    }

    return ParseSapmCtrlUint32Attrs(parser, attrNode, config);
}

static int32_t ParseAudioRegItem(const struct DeviceResourceIface *parser, const struct DeviceResourceNode *regNode,
    struct AudioRegCfgGroupNode *group)
{
    int32_t index = 0;
    int32_t ret;
    const struct DeviceResourceNode *sapmCtrlNode = NULL;
    struct DeviceResourceNode *childNode = NULL;

    if (group == NULL || parser == NULL || regNode == NULL) {
        AUDIO_FUNC_LOGE("Input para check error");
        return HDF_FAILURE;
    }

    ret = GetRegArray(parser, regNode, group);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("GetRegArray failed!");
        return HDF_FAILURE;
    }

    group->regCfgItem = (struct AudioSapmCtrlConfig *)OsalMemCalloc(group->itemNum * sizeof(*(group->regCfgItem)));
    if (group->regCfgItem == NULL) {
        AUDIO_FUNC_LOGE("malloc audio reg config item failed!");
        return HDF_ERR_MALLOC_FAIL;
    }

    sapmCtrlNode = parser->GetChildNode(regNode, g_audioRegGroupName[group->groupIndex]);
    if (sapmCtrlNode == NULL) {
        AUDIO_FUNC_LOGE("tempNode is null");
        return HDF_FAILURE;
    }

    DEV_RES_NODE_FOR_EACH_CHILD_NODE(sapmCtrlNode, childNode)
    {
        if (index >= group->itemNum) {
            AUDIO_FUNC_LOGE("itemNum is error");
            return HDF_FAILURE;
        }
        if (childNode != NULL) {
            ParseSapmCtrlConfig(parser, childNode, &group->regCfgItem[index]);
        }
        index++;
    }

    return HDF_SUCCESS;
}

static int32_t ParseAudioRouteItem(const struct DeviceResourceIface *parser, const struct DeviceResourceNode *regNode,
    struct AudioRegCfgGroupNode *group)
{
    uint32_t index;
    uint32_t itemGrupNum;
    uint32_t itemIndex = 0;
    uint32_t itemSum;
    int32_t ret = HDF_SUCCESS;

    if (group == NULL || parser == NULL || regNode == NULL) {
        AUDIO_FUNC_LOGE("Input para check error");
        return HDF_FAILURE;
    }

    itemGrupNum = group->groupIndex;
    itemSum = parser->GetElemNum(regNode, g_audioRegGroupName[itemGrupNum]);

    group->itemNum = itemSum / AUDIO_ROUTE_CFG_INDEX_MAX;
    group->routeItem = (struct AudioRouteConfig *)OsalMemCalloc(group->itemNum * sizeof(*(group->routeItem)));
    if (group->routeItem == NULL) {
        AUDIO_FUNC_LOGE("malloc audio reg config item failed!");
        return HDF_ERR_MALLOC_FAIL;
    }

    for (index = 0; index < itemSum; index = index + AUDIO_ROUTE_CFG_INDEX_MAX) {
        ret |= parser->GetStringArrayElem(regNode, g_audioRegGroupName[itemGrupNum], index + AUDIO_ROUTE_CFG_INDEX_SINK,
            &group->routeItem[itemIndex].sink, NULL);
        ret |= parser->GetStringArrayElem(regNode, g_audioRegGroupName[itemGrupNum],
            index + AUDIO_ROUTE_CFG_INDEX_CONTROL, &group->routeItem[itemIndex].control, NULL);
        ret |= parser->GetStringArrayElem(regNode, g_audioRegGroupName[itemGrupNum],
            index + AUDIO_ROUTE_CFG_INDEX_SOURCE, &group->routeItem[itemIndex].source, NULL);
        itemIndex++;
    }
    if (ret != HDF_SUCCESS) {
        OsalMemFree(group->routeItem);
        AUDIO_FUNC_LOGE("GetStringArrayElem failed!");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

static int32_t ParseSapmCompBasicFields(const struct DeviceResourceIface *parser,
    const struct DeviceResourceNode *attrNode, struct AudioSapmCompConfig *config)
{
    int32_t ret;
    if (parser == NULL || attrNode == NULL || config == NULL) {
        AUDIO_FUNC_LOGE("Input para check error");
        return HDF_FAILURE;
    }

    ret = parser->GetString(attrNode, "name", &config->name, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("parser name AudioSapmCompConfig failed!");
        return ret;
    }
    ret = parser->GetUint8(attrNode, "sapmType", &config->sapmType, 0);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("parser sapmType AudioSapmCompConfig failed!");
        return ret;
    }
    ret = parser->GetUint32(attrNode, "reg", &config->reg, AUDIO_NO_SAPM_REG);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("parser reg AudioSapmCompConfig failed!");
        return ret;
    }
    ret = parser->GetUint32(attrNode, "mask", &config->mask, AUDIO_NO_SAPM_REG);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("parser mask AudioSapmCompConfig failed!");
        return ret;
    }
    ret = parser->GetUint32(attrNode, "shift", &config->shift, AUDIO_NO_SAPM_REG);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("parser shift AudioSapmCompConfig failed!");
        return ret;
    }
    ret = parser->GetUint8(attrNode, "invert", &config->invert, 0);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("parser invert AudioSapmCompConfig failed!");
        return ret;
    }
    ret = parser->GetUint32(attrNode, "ctrlNum", &config->kcontrolsNum, AUDIO_NO_SAPM_REG);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("parser ctrlNum AudioSapmCompConfig failed!");
        return ret;
    }
    return HDF_SUCCESS;
}

static int32_t ParseSapmCompControlNames(const struct DeviceResourceIface *parser,
    const struct DeviceResourceNode *attrNode, struct AudioSapmCompConfig *config)
{
    int32_t ret;
    uint32_t index;

    if (parser == NULL || attrNode == NULL || config == NULL) {
        AUDIO_FUNC_LOGE("Input para check error");
        return HDF_FAILURE;
    }

    if (config->kcontrolsNum == 0) {
        config->controlName[0] = NULL;
        return HDF_SUCCESS;
    }
    int32_t itemNum = parser->GetElemNum(attrNode, "ctrlName");
    if (itemNum <= 0) {
        /* Compatible with legacy single-string ctrlName when ctrlNum is 1. */
        if (config->kcontrolsNum != 1) {
            AUDIO_FUNC_LOGE("ctrlName array is missing");
            return HDF_FAILURE;
        }
        ret = parser->GetString(attrNode, "ctrlName", &config->controlName[0], NULL);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("parser ctrlName AudioSapmCompConfig failed!");
            return ret;
        }
        return HDF_SUCCESS;
    }
    if (itemNum > AUDIO_SAPM_CFG_CTL_NAME_LIST_MAX || (uint32_t)itemNum != config->kcontrolsNum) {
        AUDIO_FUNC_LOGE("control name number %{public}d mismatch ctrlNum %{public}u", itemNum, config->kcontrolsNum);
        return HDF_FAILURE;
    }
    for (index = 0; index < (uint32_t)itemNum; index++) {
        ret = parser->GetStringArrayElem(attrNode, "ctrlName", index, &config->controlName[index], NULL);
        if (ret != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("parser ctrlName[%u] AudioSapmCompConfig failed!", index);
            return ret;
        }
    }
    return HDF_SUCCESS;
}

static int32_t ParseSapmCompConfig(const struct DeviceResourceIface *parser, const struct DeviceResourceNode *attrNode,
    struct AudioSapmCompConfig *config)
{
    int32_t ret;

    if (parser == NULL || attrNode == NULL || config == NULL) {
        AUDIO_FUNC_LOGE("input param is null");
        return HDF_FAILURE;
    }

    ret = ParseSapmCompBasicFields(parser, attrNode, config);
    if (ret != HDF_SUCCESS) {
        return ret;
    }

    ret = ParseSapmCompControlNames(parser, attrNode, config);
    if (ret != HDF_SUCCESS) {
        return ret;
    }

    return HDF_SUCCESS;
}

static int32_t ParseAudioSapmItem(const struct DeviceResourceIface *parser, const struct DeviceResourceNode *regNode,
    struct AudioRegCfgGroupNode *group)
{
    int32_t index = 0;
    int32_t ret;
    const struct DeviceResourceNode *sapmCompNode = NULL;
    struct DeviceResourceNode *childNode = NULL;

    if (group == NULL || parser == NULL || regNode == NULL) {
        AUDIO_FUNC_LOGE("Input para check error");
        return HDF_FAILURE;
    }

    ret = GetRegArray(parser, regNode, group);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("malloc reg array buf failed!");
        return HDF_FAILURE;
    }

    group->sapmCompItem = (struct AudioSapmCompConfig *)OsalMemCalloc(group->itemNum * sizeof(*(group->sapmCompItem)));
    if (group->sapmCompItem == NULL) {
        AUDIO_FUNC_LOGE("malloc audio reg config item failed!");
        return HDF_ERR_MALLOC_FAIL;
    }

    sapmCompNode = parser->GetChildNode(regNode, g_audioRegGroupName[group->groupIndex]);
    if (sapmCompNode == NULL) {
        AUDIO_FUNC_LOGE("tempNode is null");
        return HDF_FAILURE;
    }

    DEV_RES_NODE_FOR_EACH_CHILD_NODE(sapmCompNode, childNode)
    {
        if (index >= group->itemNum) {
            AUDIO_FUNC_LOGE("itemNum is error");
            return HDF_FAILURE;
        }
        if (childNode != NULL) {
            ParseSapmCompConfig(parser, childNode, &group->sapmCompItem[index]);
        }
        index++;
    }

    return HDF_SUCCESS;
}

static int32_t ParseAudioRegGroup(const struct DeviceResourceIface *parser, const struct DeviceResourceNode *regCfgNode,
    struct AudioRegCfgGroupNode **groupNode, uint32_t index)
{
    int32_t ret = HDF_FAILURE;
    struct AudioRegCfgGroupNode *group = NULL;

    if (parser == NULL || regCfgNode == NULL || groupNode == NULL) {
        AUDIO_FUNC_LOGE("Input para check error");
        return HDF_FAILURE;
    }

    group = (struct AudioRegCfgGroupNode *)OsalMemCalloc(sizeof(*group));
    if (group == NULL) {
        AUDIO_FUNC_LOGE("malloc audio reg config group failed");
        return HDF_ERR_MALLOC_FAIL;
    }
    *groupNode = group;
    (*groupNode)->groupIndex = index;

    switch (index) {
        case AUDIO_SAPM_CTRL_GROUP:
            ret = ParseAudioRegItem(parser, regCfgNode, group);
            break;
        case AUDIO_SAPM_COMP_GROUP:
            ret = ParseAudioSapmItem(parser, regCfgNode, group);
            break;

        case AUDIO_ROUTE_CFG_GROUP:
            ret = ParseAudioRouteItem(parser, regCfgNode, group);
            break;

        default:
            AUDIO_FUNC_LOGE("parse audio config index = %u not found!", index);
            return HDF_FAILURE;
    }

    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("parse audio config item failed!");
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}

static void ReleaseAudioAllRegConfig(struct AudioRegCfgData *config)
{
    int32_t index;

    if (config == NULL) {
        return;
    }

    for (index = 0; index < AUDIO_GROUP_MAX; ++index) {
        if (config->audioRegParams[index] != NULL) {
            if (config->audioRegParams[index]->regCfgItem != NULL) {
                OsalMemFree(config->audioRegParams[index]->regCfgItem);
                config->audioRegParams[index]->regCfgItem = NULL;
            }
            if (config->audioRegParams[index]->sapmCompItem != NULL) {
                OsalMemFree(config->audioRegParams[index]->sapmCompItem);
                config->audioRegParams[index]->sapmCompItem = NULL;
            }
            if (config->audioRegParams[index]->routeItem != NULL) {
                OsalMemFree(config->audioRegParams[index]->routeItem);
                config->audioRegParams[index]->routeItem = NULL;
            }
            OsalMemFree(config->audioRegParams[index]);
            config->audioRegParams[index] = NULL;
        }
    }
}

void AudioReleaseSapmPathConfig(struct AudioRegCfgData *config)
{
    ReleaseAudioAllRegConfig(config);
}

static int32_t ParseAudioAttr(
    const struct DeviceResourceIface *parser, const struct DeviceResourceNode *attrNode, struct AudioIdInfo *config)
{
    int32_t ret;
    ret = parser->GetString(attrNode, "chipName", &config->chipName, NULL);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("parser chipName reg audioIdInfo failed!");
        return HDF_SUCCESS;
    }

    ret = parser->GetUint32(attrNode, "chipIdRegister", &config->chipIdRegister, 0);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("parser chipIdRegister reg audioIdInfo failed!");
        return HDF_SUCCESS;
    }

    ret = parser->GetUint32(attrNode, "chipIdSize", &config->chipIdSize, 0);
    if (ret != HDF_SUCCESS) {
        AUDIO_FUNC_LOGE("parser chipIdSize reg audioIdInfo failed!");
        return HDF_SUCCESS;
    }
    return ret;
}

static int32_t ValidateAudioConfigParams(const struct DeviceResourceIface *devResIns,
    const struct DeviceResourceNode *rootNode, const struct AudioRegCfgData *configData)
{
    const struct DeviceResourceIface *drsOps = devResIns;

    if (rootNode == NULL || configData == NULL) {
        AUDIO_FUNC_LOGE("Input para check error");
        return HDF_FAILURE;
    }
    if (drsOps == NULL || drsOps->GetString == NULL) {
        AUDIO_FUNC_LOGE("from resource get drsOps fail!");
        return HDF_FAILURE;
    }
    return HDF_SUCCESS;
}

static int32_t ParseAudioIdInfoNode(const struct DeviceResourceIface *drsOps, const struct DeviceResourceNode *rootNode,
    struct AudioIdInfo *audioIdInfo)
{
    const struct DeviceResourceNode *idNode = NULL;

    idNode = drsOps->GetChildNode(rootNode, "idInfo");
    if (idNode != NULL) {
        if (ParseAudioAttr(drsOps, idNode, audioIdInfo) != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("audio reg node attr is null");
            return HDF_FAILURE;
        }
    }
    return HDF_SUCCESS;
}

static int32_t ParseAudioRegGroupsFromChildNodes(const struct DeviceResourceIface *drsOps,
    const struct DeviceResourceNode *rootNode, struct AudioRegCfgGroupNode **audioRegParams)
{
    uint16_t index;
    struct DeviceResourceNode *childNode = NULL;

    DEV_RES_NODE_FOR_EACH_CHILD_NODE(rootNode, childNode)
    {
        if (childNode == NULL) {
            continue;
        }
        index = GetAudioRegGroupNameIndex(childNode->name);
        if (index >= AUDIO_GROUP_MAX) {
            continue;
        }
        if (ParseAudioRegGroup(drsOps, rootNode, &audioRegParams[index], index) != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("parse audio register group failed");
            return HDF_FAILURE;
        }
    }
    return HDF_SUCCESS;
}

static int32_t ParseAudioRegGroupsFromAttrs(const struct DeviceResourceIface *drsOps,
    const struct DeviceResourceNode *rootNode, struct AudioRegCfgGroupNode **audioRegParams)
{
    uint16_t index;
    const struct DeviceResourceAttr *regAttr = NULL;

    DEV_RES_NODE_FOR_EACH_ATTR(rootNode, regAttr)
    {
        if (regAttr == NULL || regAttr->name == NULL) {
            AUDIO_FUNC_LOGE("audio reg node attr is null");
            return HDF_FAILURE;
        }
        index = GetAudioRegGroupNameIndex(regAttr->name);
        if (index >= AUDIO_GROUP_MAX) {
            continue;
        }
        if (ParseAudioRegGroup(drsOps, rootNode, &audioRegParams[index], index) != HDF_SUCCESS) {
            AUDIO_FUNC_LOGE("parse audio register group failed");
            return HDF_FAILURE;
        }
    }
    return HDF_SUCCESS;
}

int32_t AudioGetSapmPathConfig(const struct DeviceResourceIface *devResIns, const struct DeviceResourceNode *rootNode,
    struct AudioRegCfgData *configData)
{
    if (ValidateAudioConfigParams(devResIns, rootNode, configData) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    if (ParseAudioIdInfoNode(devResIns, rootNode, &configData->audioIdInfo) != HDF_SUCCESS) {
        return HDF_FAILURE;
    }

    if (ParseAudioRegGroupsFromChildNodes(devResIns, rootNode, configData->audioRegParams) != HDF_SUCCESS) {
        ReleaseAudioAllRegConfig(configData);
        return HDF_FAILURE;
    }

    if (ParseAudioRegGroupsFromAttrs(devResIns, rootNode, configData->audioRegParams) != HDF_SUCCESS) {
        ReleaseAudioAllRegConfig(configData);
        return HDF_FAILURE;
    }

    return HDF_SUCCESS;
}
