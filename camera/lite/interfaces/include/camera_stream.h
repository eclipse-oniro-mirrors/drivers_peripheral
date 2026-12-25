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

#ifndef CAMERA_HAL_STREAM_H
#define CAMERA_HAL_STREAM_H

#include <stdint.h>
#include "camera_hal_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ===== 回调类型 ===== */

/**
 * @brief 流回调事件类型。
 *
 * FRAME_START / FRAME_END 触发规则：
 * - 连续流（预览/录像）：仅在流开始和流结束时各回调一次，不逐帧回调。
 * - 拍照流：每次 Capture 触发的前后各回调一次。
 */
typedef enum {
    HAL_CAMERA_STREAM_CB_FRAME_START   = 1,  /**< 帧开始。data=NULL */
    HAL_CAMERA_STREAM_CB_FRAME_SHUTTER = 2,  /**< 快门事件（仅拍照流）。data=NULL */
    HAL_CAMERA_STREAM_CB_FRAME_END     = 3,  /**< 帧结束。data=NULL */
    HAL_CAMERA_STREAM_CB_ERROR         = 4,  /**< 流错误。data=HalCamera_ErrorType（值传递） */
    HAL_CAMERA_STREAM_CB_CAPTURE_READY = 5,  /**< 拍照完成、可下次拍照（仅拍照流）。data=NULL */
} HalCamera_StreamEventType;

/**
 * @brief 流级事件结构体，值传递。
 */
typedef struct {
    HalCamera_StreamEventType type;  /**< 事件类型 */
    void *data;                       /**< 事件数据，仅在回调期间有效 */
    uint32_t dataLen;                 /**< 事件数据长度 */
} HalCamera_StreamEvent;

/**
 * @brief 流级统一回调，事件值传递。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param streamId [in] 流 ID。
 * @param event [in] 流事件结构体。
 * @param userdata [in] 注册回调时传入的用户数据指针。
 */
typedef void (*HalCamera_StreamCallback)(uint32_t cameraId,
                                         int32_t streamId,
                                         HalCamera_StreamEvent event,
                                         void *userdata);

/* ===== 接口函数 ===== */

/**
 * @brief 注册流回调。
 *
 * 以 cameraId 为粒度注册，同一设备的所有流事件走同一个回调。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param callback [in] 流回调函数指针。
 * @param userdata [in] 用户数据指针，回调时原样透传。
 * @return {@link HAL_CAMERA_RET_OK} 成功。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（callback 为 NULL）。
 */
HalCamera_RetCode HAL_Camera_RegisterStreamCallback(uint32_t cameraId,
                                                    HalCamera_StreamCallback callback,
                                                    void *userdata);

/**
 * @brief 注销流回调。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param callback [in] 已注册的回调函数指针。
 * @return {@link HAL_CAMERA_RET_OK} 成功。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（callback 未注册或为 NULL）。
 */
HalCamera_RetCode HAL_Camera_UnRegisterStreamCallback(uint32_t cameraId,
                                                      HalCamera_StreamCallback callback);

/**
 * @brief 批量创建流（异步）。
 *
 * 入口校验错误同步返回 RetCode；执行失败通过 {@link HAL_CAMERA_STREAM_CB_ERROR} 回调上报。
 * 接口入口同步拷贝 StreamInfo，返回后调用方即可释放相关资源。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param streamInfos [in] 流信息数组，包含 streamId、profile、surfaceId 等。
 * @param count [in] 流信息数组元素个数。
 * @return {@link HAL_CAMERA_RET_OK} 已提交创建请求。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（streamInfos 为 NULL、count 为 0、surfaceId 无效等）。
 * @return {@link HAL_CAMERA_RET_NO_MEMORY} 资源不足。
 */
HalCamera_RetCode HAL_Camera_CreateStreams(uint32_t cameraId,
                                           const HalCamera_StreamInfo *streamInfos,
                                           uint32_t count);

/**
 * @brief 批量释放流（异步）。
 *
 * 入口校验错误同步返回 RetCode；执行失败通过 {@link HAL_CAMERA_STREAM_CB_ERROR} 回调上报。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param streamIds [in] 流 ID 数组。
 * @param count [in] 流 ID 数组元素个数。
 * @return {@link HAL_CAMERA_RET_OK} 已提交释放请求。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（streamIds 为 NULL 或 count 为 0）。
 */
HalCamera_RetCode HAL_Camera_ReleaseStreams(uint32_t cameraId,
                                            const int32_t *streamIds,
                                            uint32_t count);

/**
 * @brief 启动连续流（预览/录像，异步）。
 *
 * 入口校验错误同步返回 RetCode；执行失败通过 {@link HAL_CAMERA_STREAM_CB_ERROR} 回调上报。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param streamIds [in] 流 ID 数组。
 * @param streamCount [in] 流 ID 数组元素个数。
 * @return {@link HAL_CAMERA_RET_OK} 已提交启动请求。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（streamIds 为 NULL 或 streamCount 为 0）。
 * @return {@link HAL_CAMERA_RET_CLOSED} 设备已关闭。
 */
HalCamera_RetCode HAL_Camera_StartStreams(uint32_t cameraId,
                                          const int32_t *streamIds,
                                          uint32_t streamCount);

/**
 * @brief 停止连续流（异步）。
 *
 * 入口校验错误同步返回 RetCode；执行失败通过 {@link HAL_CAMERA_STREAM_CB_ERROR} 回调上报。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param streamIds [in] 流 ID 数组。
 * @param streamCount [in] 流 ID 数组元素个数。
 * @return {@link HAL_CAMERA_RET_OK} 已提交停止请求。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（streamIds 为 NULL 或 streamCount 为 0）。
 */
HalCamera_RetCode HAL_Camera_StopStreams(uint32_t cameraId,
                                         const int32_t *streamIds,
                                         uint32_t streamCount);

/**
 * @brief 触发单次拍照（异步）。
 *
 * 入口校验错误同步返回 RetCode；成功通过 {@link HAL_CAMERA_STREAM_CB_FRAME_SHUTTER} 和
 * {@link HAL_CAMERA_STREAM_CB_CAPTURE_READY} 回调通知，失败通过 {@link HAL_CAMERA_STREAM_CB_ERROR} 回调上报。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param streamId [in] 拍照流 ID。
 * @return {@link HAL_CAMERA_RET_OK} 已提交拍照请求。
 * @return {@link HAL_CAMERA_RET_BUSY} 正在拍照中。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（streamId 不存在）。
 */
HalCamera_RetCode HAL_Camera_Capture(uint32_t cameraId, int32_t streamId);

/**
 * @brief 查询支持的流配置档案数量。
 *
 * 与 {@link HAL_Camera_GetStreamProfiles} 配合使用，先查 count 再分配。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param streamType [in] 流类型，取值见 {@link HalCamera_StreamType}。
 * @param count [out] 流配置档案数量。内存由调用方申请并管理生命周期。
 * @return {@link HAL_CAMERA_RET_OK} 成功。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（count 为 NULL）。
 */
HalCamera_RetCode HAL_Camera_GetStreamProfileCount(uint32_t cameraId,
                                                   HalCamera_StreamType streamType,
                                                   uint32_t *count);

/**
 * @brief 查询支持的流配置档案列表。
 *
 * count 为入参（数组容量），通过 {@link HAL_Camera_GetStreamProfileCount} 获得。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param streamType [in] 流类型，取值见 {@link HalCamera_StreamType}。
 * @param count [in] 数组元素个数（数组容量），通过 {@link HAL_Camera_GetStreamProfileCount} 获得。
 * @param profiles [out] 流配置档案数组。内存由调用方申请并管理生命周期。
 * @return {@link HAL_CAMERA_RET_OK} 成功。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（profiles 为 NULL 或 count 为 0）。
 */
HalCamera_RetCode HAL_Camera_GetStreamProfiles(uint32_t cameraId,
                                               HalCamera_StreamType streamType,
                                               uint32_t count,
                                               HalCamera_StreamProfile *profiles);

/**
 * @brief 流级启动前配置（在 CreateStreams 之后、StartStreams 之前调用）。
 *
 * 单 type 单 value，入口同步拷贝。HAL 入口校验 size 与 type 对应结构体大小是否匹配。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param streamId [in] 流 ID。
 * @param type [in] 流级设置类型，取值见 {@link HalCamera_StreamSettingType}。
 * @param value [in] 配置值指针，指向 type 对应的结构体实例。
 * @param size [in] 配置值结构体大小（字节），调用方传 sizeof。
 * @return {@link HAL_CAMERA_RET_OK} 成功。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（type 不支持、size 不匹配、value 为 NULL）。
 */
HalCamera_RetCode HAL_Camera_SetupStreamSetting(uint32_t cameraId,
                                                int32_t streamId,
                                                HalCamera_StreamSettingType type,
                                                const void *value,
                                                uint32_t size);

/**
 * @brief 流级运行时配置（流启动后调用，立即生效）。
 *
 * 入口同步拷贝。HAL 入口校验 size 与 type 对应结构体大小是否匹配。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param streamId [in] 流 ID。
 * @param type [in] 流级设置类型，取值见 {@link HalCamera_StreamSettingType}。
 * @param value [in] 配置值指针，指向 type 对应的结构体实例。
 * @param size [in] 配置值结构体大小（字节），调用方传 sizeof。
 * @return {@link HAL_CAMERA_RET_OK} 已提交设置请求。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（type 不支持、size 不匹配、value 为 NULL）。
 */
HalCamera_RetCode HAL_Camera_UpdateStreamSetting(uint32_t cameraId,
                                                 int32_t streamId,
                                                 HalCamera_StreamSettingType type,
                                                 const void *value,
                                                 uint32_t size);

/**
 * @brief 查询流级配置项当前生效值（同步，入 HAL 任务队列串行处理，同步等待返回）。
 *
 * HAL 入口校验 size 与 type 对应结构体大小是否匹配。
 *
 * @param cameraId [in] 相机设备 ID。
 * @param streamId [in] 流 ID。
 * @param type [in] 流级设置类型，取值见 {@link HalCamera_StreamSettingType}。
 * @param value [out] 当前值出参，指向 type 对应的结构体实例。内存由调用方申请并管理生命周期。
 * @param size [in] 出参缓冲区大小（字节），调用方传 sizeof。
 * @return {@link HAL_CAMERA_RET_OK} 成功。
 * @return {@link HAL_CAMERA_RET_INVALID_ARG} 参数无效（type 不支持、size 不匹配、value 为 NULL）。
 */
HalCamera_RetCode HAL_Camera_GetStreamActiveSetting(uint32_t cameraId,
                                                    int32_t streamId,
                                                    HalCamera_StreamSettingType type,
                                                    void *value,
                                                    uint32_t size);

#ifdef __cplusplus
}
#endif

#endif /* CAMERA_HAL_STREAM_H */
