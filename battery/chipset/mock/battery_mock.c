/*
 * Copyright (C) 2026 HiHope Open Source Organization .
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "hdf_battery_manager.h"
#include "device_resource_if.h"
#include "osal_mem.h"

struct BatteryMock {
    bool gaugeRegistered;
    bool chargerRegistered;
};

static int32_t BatteryMockReadGauge(void *context, struct BatteryDeviceSample *sample)
{
    struct BatterySnapshot *snapshot = &sample->snapshot;
    (void)context;
    snapshot->validMask = BATTERY_GAUGE_V2_FIELDS;
    snapshot->capacityPercent = 50;
    snapshot->voltageUv = 3800000;
    snapshot->currentUa = -100000;
    snapshot->temperatureDeciC = 250;
    snapshot->present = 1;
    snapshot->health = HDF_BATTERY_HEALTH_GOOD;
    return HDF_SUCCESS;
}

static int32_t BatteryMockReadCharger(void *context, struct BatteryDeviceSample *sample)
{
    struct BatterySnapshot *snapshot = &sample->snapshot;
    (void)context;
    snapshot->validMask = BATTERY_CHARGER_V2_FIELDS;
    snapshot->status = HDF_BATTERY_STATUS_DISCHARGING;
    snapshot->plugged = HDF_BATTERY_PLUG_NONE;
    return HDF_SUCCESS;
}

static const struct BatteryOps g_mockGaugeOps = {.read = BatteryMockReadGauge};
static const struct BatteryOps g_mockChargerOps = {.read = BatteryMockReadCharger};

static void BatteryMockRelease(struct HdfDeviceObject *device)
{
    struct BatteryMock *mock;
    if (device == NULL || device->priv == NULL) {
        return;
    }
    mock = device->priv;
    if (mock->chargerRegistered) {
        BatteryUnregister(BATTERY_CHARGER, mock);
    }
    if (mock->gaugeRegistered) {
        BatteryUnregister(BATTERY_GAUGE, mock);
    }
    OsalMemFree(mock);
    device->priv = NULL;
}

static int32_t BatteryMockInit(struct HdfDeviceObject *device)
{
    const struct DeviceResourceIface *resource = DeviceResourceGetIfaceInstance(HDF_CONFIG_SOURCE);
    struct BatteryMock *mock;
    int32_t ret;
    if (device == NULL || device->property == NULL || resource == NULL || resource->GetChildNode == NULL) {
        return HDF_ERR_INVALID_PARAM;
    }
    mock = OsalMemCalloc(sizeof(*mock));
    if (mock == NULL) {
        return HDF_ERR_MALLOC_FAIL;
    }
    device->priv = mock;
    ret = BatteryRegister(BATTERY_GAUGE, resource->GetChildNode(device->property, "gauge"), &g_mockGaugeOps, mock);
    if (ret != HDF_SUCCESS) {
        goto fail;
    }
    mock->gaugeRegistered = true;
    ret = BatteryRegister(BATTERY_CHARGER, resource->GetChildNode(device->property, "charger"), &g_mockChargerOps, mock);
    if (ret != HDF_SUCCESS) {
        goto fail;
    }
    mock->chargerRegistered = true;
    ret = BatteryDeviceReady(BATTERY_GAUGE, mock);
    if (ret != HDF_SUCCESS) {
        goto fail;
    }
    ret = BatteryDeviceReady(BATTERY_CHARGER, mock);
    if (ret != HDF_SUCCESS) {
        goto fail;
    }
    return HDF_SUCCESS;
fail:
    BatteryMockRelease(device);
    return ret;
}

static struct HdfDriverEntry g_batteryMockEntry = {
    .moduleVersion = 1,
    .moduleName = "HDF_BATTERY_MOCK",
    .Init = BatteryMockInit,
    .Release = BatteryMockRelease,
};
HDF_INIT(g_batteryMockEntry);
