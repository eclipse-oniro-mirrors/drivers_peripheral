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

#ifndef CAMERA_HAL_TYPES_H
#define CAMERA_HAL_TYPES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ===== 8.1 返回码 ===== */
typedef enum {
    HAL_CAMERA_RET_OK            = 0,   /* 成功 / 已提交 */
    HAL_CAMERA_RET_BUSY          = -1,  /* 设备/流忙 */
    HAL_CAMERA_RET_NO_MEMORY     = -2,  /* 资源不足 */
    HAL_CAMERA_RET_INVALID_ARG   = -3,  /* 参数无效 */
    HAL_CAMERA_RET_CLOSED        = -4,  /* 设备已关闭 */
    HAL_CAMERA_RET_DEVICE_ERROR  = -5,  /* 设备错误 */
} HalCamera_RetCode;

/* ===== 8.2 流相关枚举 ===== */
typedef enum {
    HAL_CAMERA_STREAM_TYPE_PREVIEW        = 0,
    HAL_CAMERA_STREAM_TYPE_VIDEO          = 1,
    HAL_CAMERA_STREAM_TYPE_STILL_CAPTURE  = 2,
} HalCamera_StreamType;

typedef enum {
    HAL_CAMERA_FORMAT_YUV420_SP_NV21 = 0,
    HAL_CAMERA_FORMAT_YUV420_SP_NV12 = 1,
    HAL_CAMERA_FORMAT_JPEG           = 2,
    HAL_CAMERA_FORMAT_H264           = 3,
} HalCamera_Format;

/* ===== 8.3 状态/事件枚举 ===== */
typedef enum {
    HAL_CAMERA_STATUS_UNAVAILABLE = 0,
    HAL_CAMERA_STATUS_AVAILABLE   = 1,
} HalCamera_Status;

/* 异步执行失败和运行时异常类型 —— 仅用于 ERROR / STREAM_CB_ERROR 回调的 data */
typedef enum {
    HAL_CAMERA_ERROR_FATAL              = -10,  /* 严重错误（异步打开/启动失败等） */
    HAL_CAMERA_ERROR_REQUEST_TIMEOUT    = -11,  /* 请求超时 */
    HAL_CAMERA_ERROR_DRIVER             = -12,  /* 驱动错误 */
    HAL_CAMERA_ERROR_DEVICE_DISCONNECT  = -13,  /* 设备断开 */
} HalCamera_ErrorType;

/* ===== 8.4 场景模式枚举 ===== */
typedef enum {
    HAL_CAMERA_SCENE_MODE_UNSPECIFIC     = 0,    /* 未指定 */
    HAL_CAMERA_SCENE_MODE_PREVIEW        = 1,    /* 预览 */
    HAL_CAMERA_SCENE_MODE_TAKE_PHOTO     = 2,    /* 默认拍照 */
    HAL_CAMERA_SCENE_MODE_RECORD_VIDEO   = 3,    /* 录像 */
    HAL_CAMERA_SCENE_MODE_VIDEO_CALL     = 4,    /* 视频通话 */
    HAL_CAMERA_SCENE_MODE_LIVE_STREAMING = 5,    /* 直播 */
    HAL_CAMERA_SCENE_MODE_SCAN_CODE      = 6,    /* 扫码 */
    HAL_CAMERA_SCENE_MODE_IMAGE_ANALYSIS = 7,    /* 帧数据分析 */
    HAL_CAMERA_SCENE_MODE_MAX            = 0xFF,
} HalCamera_SceneMode;

/* ===== 8.5 相机设备信息 ===== */
typedef enum {
    HAL_CAMERA_CONNECTION_BUILT_IN   = 0,
    HAL_CAMERA_CONNECTION_USB_PLUGIN = 1,
    HAL_CAMERA_CONNECTION_REMOTE     = 2,
} HalCamera_Connection;

typedef enum {
    HAL_CAMERA_POSITION_UNSPECIFIED = 0,
    HAL_CAMERA_POSITION_BACK        = 1,
    HAL_CAMERA_POSITION_FRONT       = 2,
} HalCamera_Position;

typedef enum {
    HAL_CAMERA_TYPE_DEFAULT      = 0,
    HAL_CAMERA_TYPE_WIDE_ANGLE   = 1,
    HAL_CAMERA_TYPE_ULTRA_WIDE   = 2,
    HAL_CAMERA_TYPE_TELEPHOTO    = 3,
} HalCamera_CameraType;

typedef struct {
    uint32_t cameraId;
    char name[32];
    HalCamera_Connection connection;
    HalCamera_Position position;
    HalCamera_CameraType type;
    uint32_t sensorWidth;
    uint32_t sensorHeight;
    uint32_t sensorOrientation;  /* 0/90/180/270 */
} HalCamera_DeviceInfo;

/* ===== 8.6 流配置档案 ===== */
typedef struct {
    int32_t width;
    int32_t height;
    HalCamera_Format format;
    HalCamera_StreamType streamType;
    uint16_t minFps;  /* 拍照流为 0 */
    uint16_t maxFps;  /* 拍照流为 0 */
} HalCamera_StreamProfile;

/* ===== 8.7 流信息结构体 ===== */
typedef struct {
    int32_t streamId;
    HalCamera_StreamProfile profile;
    uint64_t surfaceId;
    uint64_t thumbnailSurfaceId;  /* 仅拍照流有效，NULL 表示不使能缩略图 */
} HalCamera_StreamInfo;

/* ===== 配置子系统：能力类型枚举（device/stream 共用） ===== */
typedef enum {
    HAL_CAMERA_ABILITY_ZOOM_RATIO_RANGE    = 0,  /* value: HalCamera_ZoomAbility */
    HAL_CAMERA_ABILITY_THUMBNAIL_SUPPORTED = 1,  /* value: HalCamera_AbilitySupported */
    HAL_CAMERA_ABILITY_FPS_RANGES          = 2,  /* value: HalCamera_FpsAbility */
    HAL_CAMERA_ABILITY_SCENE_MODES         = 3,  /* value: HalCamera_SceneModeAbility */
    HAL_CAMERA_ABILITY_MIRROR_SUPPORTED    = 4,  /* value: HalCamera_AbilitySupported */
    HAL_CAMERA_ABILITY_FLIP_SUPPORTED      = 5,  /* value: HalCamera_AbilitySupported */
    HAL_CAMERA_ABILITY_ROTATION_SUPPORTED  = 6,  /* value: HalCamera_AbilitySupported */
    /* 后续新增能力项在此追加，枚举值递增 */
} HalCamera_AbilityType;

/* ===== 设备级设置类型枚举 ===== */
typedef enum {
    HAL_CAMERA_SETTING_ZOOM_RATIO        = 0,  /* value: HalCamera_ZoomRatio */
    HAL_CAMERA_SETTING_ROTATE_ANGLE      = 1,  /* value: HalCamera_RotateAngle */
    HAL_CAMERA_SETTING_FPS_RANGE         = 2,  /* value: HalCamera_FpsRange */
    HAL_CAMERA_SETTING_THUMBNAIL         = 3,  /* value: HalCamera_Thumbnail */
    /* 后续新增设备级设置项在此追加，枚举值递增 */
} HalCamera_DeviceSettingType;

/* ===== 流级设置类型枚举 ===== */
typedef enum {
    HAL_CAMERA_SETTING_STREAM_MIRROR     = 0,  /* value: HalCamera_Mirror */
    HAL_CAMERA_SETTING_STREAM_FLIP       = 1,  /* value: HalCamera_Flip */
    HAL_CAMERA_SETTING_STREAM_ROTATION   = 2,  /* value: HalCamera_StreamRotation */
    HAL_CAMERA_SETTING_STREAM_COLORSPACE = 3,  /* value: HalCamera_StreamColorSpace */
    HAL_CAMERA_SETTING_STREAM_PREFER_SCENE_MODE = 4,  /* value: HalCamera_PreferSceneMode */
    /* 后续新增流级设置项在此追加，枚举值递增 */
} HalCamera_StreamSettingType;

/* ===== AbilityType 对应结构体 ===== */

/* HAL_CAMERA_ABILITY_ZOOM_RATIO_RANGE */
typedef struct {
    float minRatio;
    float maxRatio;
} HalCamera_ZoomAbility;


typedef struct {
    uint8_t supported;  /* 0=不支持, 1=支持 */
} HalCamera_AbilitySupported;

/* HAL_CAMERA_ABILITY_FPS_RANGES */
typedef struct {
    uint16_t minFps;
    uint16_t maxFps;
} HalCamera_FpsAbility;

/* HAL_CAMERA_ABILITY_SCENE_MODES */
typedef struct {
    uint8_t count;                /* 支持的场景模式数 */
    HalCamera_SceneMode modes[8]; /* 支持的场景模式列表 */
} HalCamera_SceneModeAbility;

/* ===== DeviceSettingType 对应结构体 ===== */

/* HAL_CAMERA_SETTING_ZOOM_RATIO */
typedef struct {
    float ratio;  /* 变焦倍率，1.0 表示无变焦 */
} HalCamera_ZoomRatio;

/* HAL_CAMERA_SETTING_ROTATE_ANGLE */
typedef struct {
    int32_t angle;  /* 旋转角度，0/90/180/270 */
} HalCamera_RotateAngle;

/* HAL_CAMERA_SETTING_FPS_RANGE */
typedef struct {
    uint16_t minFps;
    uint16_t maxFps;
} HalCamera_FpsRange;

/* HAL_CAMERA_SETTING_THUMBNAIL */
typedef struct {
    uint8_t enabled;  /* 0=关闭, 1=开启 */
} HalCamera_Thumbnail;

/* ===== StreamSettingType 对应结构体 ===== */

/* HAL_CAMERA_SETTING_STREAM_MIRROR */
typedef struct {
    uint8_t horizontal;  /* 0=关闭, 1=水平镜像 */
} HalCamera_Mirror;

/* HAL_CAMERA_SETTING_STREAM_FLIP */
typedef struct {
    uint8_t vertical;  /* 0=关闭, 1=垂直翻转 */
} HalCamera_Flip;

/* HAL_CAMERA_SETTING_STREAM_ROTATION */
typedef struct {
    int32_t angle;  /* 旋转角度，0/90/180/270 */
} HalCamera_StreamRotation;

/* HAL_CAMERA_SETTING_STREAM_COLORSPACE */
typedef enum {
    HAL_CAMERA_COLORSPACE_BT601 = 0,
    HAL_CAMERA_COLORSPACE_BT709 = 1,
} HalCamera_ColorSpaceType;

typedef struct {
    HalCamera_ColorSpaceType space;
} HalCamera_StreamColorSpace;

/* HAL_CAMERA_SETTING_STREAM_PREFER_SCENE_MODE */
typedef struct {
    HalCamera_SceneMode mode;
} HalCamera_PreferSceneMode;

#ifdef __cplusplus
}
#endif

#endif /* CAMERA_HAL_TYPES_H */
