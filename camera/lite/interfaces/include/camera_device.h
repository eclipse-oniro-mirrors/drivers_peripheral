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

#ifndef CAMERA_HAL_DEVICE_H
#define CAMERA_HAL_DEVICE_H

#include <stdint.h>
#include "camera_hal_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ===== 回调类型 ===== */

/**
 * @brief 设备级回调事件类型。
 */
typedef enum {
    HAL_CAMERA_DEVICE_EVENT_ERROR = 1,  /**< 设备错误（接口失败/运行时异常）。data=HalCamera_ErrorType（值传递） */
} HalCamera_DeviceEventType;

/**
 * @brief 设备级事件结构体，值传递。
 */
typedef struct {
    HalCamera_DeviceEventType type;  /**< 事件类型 */
    void *data;                       /**< 事件数据，仅在回调期间有效 */
    uint32_t dataLen;                 /**< 事件数据长度 */
} HalCamera_DeviceEvent;

/**
 * @brief 设备级统一回调，事件值传递。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param event [in] 设备事件结构体。
 * @param userdata [in] 注册回调时传入的用户数据指针。
 */
typedef void (*HalCamera_DeviceCallback)(uint32_t cameraId,
                                         HalCamera_DeviceEvent event,
                                         void *userdata);

/* ===== 接口函数 ===== */

/**
 * @brief 打开相机设备。
 *
 * 异步接口，入口校验错误同步返回 RetCode；耗时操作在后台执行，
 * 执行失败通过 {@link HAL_CAMERA_DEVICE_EVENT_ERROR} 事件回调上报（data=HalCamera_ErrorType）。
 *
 * @param cameraId [in] 相机设备 ID。
 * @return {@link HAL_CAMERA_RET_OK} 已提交打开请求。
 * @return {@link HAL_CAMERA_RET_BUSY} 设备忙（设备非 CLOSED 状态）。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效。
 */
HalCamera_RetCode HAL_Camera_OpenCamera(uint32_t cameraId);

/**
 * @brief 关闭相机设备。
 *
 * 异步接口，入口校验错误同步返回 RetCode。关闭后 HAL 层自动清理流资源。
 *
 * @param cameraId [in] 相机设备 ID。
 * @return {@link HAL_CAMERA_RET_OK} 已提交关闭请求。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效。
 */
HalCamera_RetCode HAL_Camera_CloseCamera(uint32_t cameraId);

/**
 * @brief 注册设备级统一回调。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param callback [in] 设备回调函数指针。
 * @param userdata [in] 用户数据指针，回调时原样透传。
 * @return {@link HAL_CAMERA_RET_OK} 成功。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（callback 为 NULL）。
 */
HalCamera_RetCode HAL_Camera_RegisterDeviceCallback(uint32_t cameraId,
                                                    HalCamera_DeviceCallback callback,
                                                    void *userdata);

/**
 * @brief 注销设备级统一回调。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param callback [in] 已注册的回调函数指针。
 * @return {@link HAL_CAMERA_RET_OK} 成功。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（callback 未注册或为 NULL）。
 */
HalCamera_RetCode HAL_Camera_UnRegisterDeviceCallback(uint32_t cameraId,
                                                      HalCamera_DeviceCallback callback);

/**
 * @brief 更新设备控制参数（异步）。
 *
 * 单 type 单 value，value 指向 DeviceSettingType 对应的结构体实例，size 为结构体大小（传 sizeof）。
 * HAL 入口校验 size 与 type 对应结构体大小是否匹配，不匹配返回 INVALID_ARG。
 * 入口同步拷贝，接口返回后调用方即可释放相关资源。
 * 执行失败通过 {@link HAL_CAMERA_DEVICE_EVENT_ERROR} 事件回调上报。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param type [in] 设备级设置类型，取值见 {@link HalCamera_DeviceSettingType}。
 * @param value [in] 配置值指针，指向 type 对应的结构体实例。
 * @param size [in] 配置值结构体大小（字节），调用方传 sizeof。
 * @return {@link HAL_CAMERA_RET_OK} 已提交设置请求。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（type 不支持、size 不匹配、value 为 NULL）。
 */
HalCamera_RetCode HAL_Camera_UpdateSetting(uint32_t cameraId,
                                           HalCamera_DeviceSettingType type,
                                           const void *value,
                                           uint32_t size);

/**
 * @brief 查询配置项支持范围（同步，直接调用，不入 HAL 任务队列）。
 *
 * AbilityType 为 device/stream 共用枚举。value 为调用方分配的出参，
 * size 为出参缓冲区大小（传 sizeof）。HAL 入口校验 size 与 type 对应结构体大小是否匹配。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param type [in] 能力类型，取值见 {@link HalCamera_AbilityType}。
 * @param value [out] 能力值出参，指向 type 对应的结构体实例。内存由调用方申请并管理生命周期。
 * @param size [in] 出参缓冲区大小（字节），调用方传 sizeof。
 * @return {@link HAL_CAMERA_RET_OK} 成功。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（type 不支持、size 不匹配、value 为 NULL）。
 */
HalCamera_RetCode HAL_Camera_GetAbility(uint32_t cameraId,
                                        HalCamera_AbilityType type,
                                        void *value,
                                        uint32_t size);

/**
 * @brief 查询设备级配置项当前生效值（同步，入 HAL 任务队列串行处理，同步等待返回）。
 *
 * 需等队列中前面的异步操作（如 UpdateSetting）执行完毕后才能拿到最新生效值，
 * 若队列积压则阻塞等待。value 为调用方分配的出参，size 为出参缓冲区大小（传 sizeof）。
 * HAL 入口校验 size 与 type 对应结构体大小是否匹配。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param type [in] 设备级设置类型，取值见 {@link HalCamera_DeviceSettingType}。
 * @param value [out] 当前值出参，指向 type 对应的结构体实例。内存由调用方申请并管理生命周期。
 * @param size [in] 出参缓冲区大小（字节），调用方传 sizeof。
 * @return {@link HAL_CAMERA_RET_OK} 成功。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（type 不支持、size 不匹配、value 为 NULL）。
 */
HalCamera_RetCode HAL_Camera_GetActiveSetting(uint32_t cameraId,
                                              HalCamera_DeviceSettingType type,
                                              void *value,
                                              uint32_t size);

#ifdef __cplusplus
}
#endif

#endif /* CAMERA_HAL_DEVICE_H */
