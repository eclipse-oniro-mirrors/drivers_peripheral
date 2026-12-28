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

#ifndef CAMERA_HAL_HOST_H
#define CAMERA_HAL_HOST_H

#include <stdint.h>
#include "camera_hal_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ===== 回调类型 ===== */

/**
 * @brief 设备状态变化回调。
 *
 * @param cameraId [in] 发生状态变化的相机设备 ID。
 * @param status [in] 设备当前状态。
 * @param userdata [in] 注册回调时传入的用户数据指针。
 */
typedef void (*HalCamera_StatusCallback)(uint32_t cameraId,
                                         HalCamera_Status status,
                                         void *userdata);

/**
 * @brief 厂商数据接收回调。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param data [in] 厂商数据指针，仅在回调期间有效。
 * @param size [in] 厂商数据长度（字节）。
 * @param userdata [in] 注册回调时传入的用户数据指针。
 */
typedef void (*HalCamera_VendorDataCallback)(uint32_t cameraId,
                                             const void *data, uint32_t size,
                                             void *userdata);

/* ===== 接口函数 ===== */

/**
 * @brief 注册设备状态变化回调。
 *
 * @param callback [in] 状态变化回调函数指针。
 * @param userdata [in] 用户数据指针，回调时原样透传。
 * @return {@link HAL_CAMERA_RET_OK} 成功。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（callback 为 NULL）。
 */
HalCamera_RetCode HAL_Camera_RegisterStatusCallback(HalCamera_StatusCallback callback,
                                                    void *userdata);

/**
 * @brief 注销设备状态变化回调。
 *
 * @param callback [in] 已注册的回调函数指针。
 * @return {@link HAL_CAMERA_RET_OK} 成功。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（callback 未注册或为 NULL）。
 */
HalCamera_RetCode HAL_Camera_UnRegisterStatusCallback(HalCamera_StatusCallback callback);

/**
 * @brief 获取相机设备数量。
 *
 * @param count [out] 设备数量。内存由调用方申请并管理生命周期。
 * @return {@link HAL_CAMERA_RET_OK} 成功。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（count 为 NULL）。
 */
HalCamera_RetCode HAL_Camera_GetCameraCount(uint32_t *count);

/**
 * @brief 查询相机设备列表信息（含静态属性）。
 *
 * 一次取回：cameraId、name、connection、position、type、sensorWidth、sensorHeight、sensorOrientation。
 *
 * @param deviceList [out] 相机设备列表数组。内存由调用方申请并管理生命周期。
 * @param count [in] 数组元素个数，通过 {@link HAL_Camera_GetCameraCount} 获得。
 * @return {@link HAL_CAMERA_RET_OK} 成功。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（deviceList 为 NULL 或 count 为 0）。
 */
HalCamera_RetCode HAL_Camera_GetCameraList(HalCamera_DeviceInfo *deviceList, uint32_t count);

/**
 * @brief 相机预启动，提前预热 ISP/Sensor 等硬件资源。
 *
 * 预热后后续 OpenCamera 等操作可快速完成。若预热后一段时间内无后续相机操作，
 * HAL 层超时自动回滚（释放预热资源，恢复初始状态），避免长时间空转。
 * 异步接口，不回调；失败时 OpenCamera 兜底重新初始化。
 *
 * @return {@link HAL_CAMERA_RET_OK} 已提交预热。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效。
 */
HalCamera_RetCode HAL_Camera_Prelaunch(void);

/**
 * @brief 应用发送数据透传到相机驱动。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param data [in] 厂商数据指针。
 * @param size [in] 厂商数据长度（字节）。
 * @return {@link HAL_CAMERA_RET_OK} 成功。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（data 为 NULL 或 size 为 0）。
 */
HalCamera_RetCode HAL_Camera_SendVendorData(uint32_t cameraId,
                                            const void *data, uint32_t size);

/**
 * @brief 注册厂商数据接收回调。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param callback [in] 厂商数据接收回调函数指针。
 * @param userdata [in] 用户数据指针，回调时原样透传。
 * @return {@link HAL_CAMERA_RET_OK} 成功。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（callback 为 NULL）。
 */
HalCamera_RetCode HAL_Camera_RegisterVendorDataCallback(uint32_t cameraId,
                                                        HalCamera_VendorDataCallback callback,
                                                        void *userdata);

/**
 * @brief 注销厂商数据接收回调。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param callback [in] 已注册的回调函数指针。
 * @return {@link HAL_CAMERA_RET_OK} 成功。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（callback 未注册或为 NULL）。
 */
HalCamera_RetCode HAL_Camera_UnRegisterVendorDataCallback(uint32_t cameraId,
                                                          HalCamera_VendorDataCallback callback);

#ifdef __cplusplus
}
#endif

#endif /* CAMERA_HAL_HOST_H */
