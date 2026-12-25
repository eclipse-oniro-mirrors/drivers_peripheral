# Camera Lite HDI 适配层接口说明

> 模块：`drivers/peripheral/camera/lite`
> 上游 IDL：`drivers/interface/camera/v1_7/lite/v1_0`
> 更新日期：2026-12-22

---

## 一、本模块接口分层

```
上层服务（camera_lite 框架 / 应用）
    │
    ▼ ① 对外接口（IDL 生成 C 结构，上层调用的入口）
ICameraHost / ICameraDevice / ICameraStream + 回调×4
    │
    ▼ ② 对内接口（适配层内部函数，跨 .c 文件共享）
CameraService* 映射/转换/设备管理 + CameraServiceBridge* 事件桥
    │
    ▼ ③ HAL 契约接口（SoC 团队实现的接口）
HAL_Camera_*（host/device/stream 三个子域）
    │
    ▼ ④ SoC 实现（芯片适配层，当前为 NOT_SUPPORT 桩）
device/soc/hisilicon/common/hal/media/camera/lite/（3 文件）
```

---

## 二、① 对外接口（IDL 生成，给上层服务使用）

上层通过 `CameraHostImplGetInstance()` 获取 ICameraHost 单例后，调用函数指针表上的方法。

### ICameraHost（设备管理入口）

| 方法 | 功能 |
|---|---|
| `RegisterStatusCallback` | 注册设备热插拔状态回调；同时挂接 HAL 事件桥（best-effort） |
| `UnRegisterStatusCallback` | 注销状态回调；同时反挂 HAL 桥 |
| `GetCameraCount` | 获取当前可用相机设备数量 |
| `GetCameraList` | 获取设备列表（cameraId/sensorWidth/sensorHeight/sensorType/连接类型/名称） |
| `Prelaunch` | 相机预启动（提前分配资源，缩短首次打开延迟） |
| `SendVendorData` | 向指定相机发送厂商自定义数据 |
| `RegisterVendorDataCallback` | 注册厂商数据接收回调 |
| `UnRegisterVendorDataCallback` | 注销厂商数据回调 |

### ICameraDevice（设备控制）

| 方法 | 功能 |
|---|---|
| `OpenCamera` | 打开指定相机设备 |
| `CloseCamera` | 关闭相机设备 |
| `RegisterDeviceCallback` | 注册设备事件回调（设备错误等） |
| `UnRegisterDeviceCallback` | 注销设备事件回调 |
| `UpdateSetting` | 更新设备设置（曝光/对焦/ISO/白平衡/闪光灯等，按 DeviceSettingType 索引） |
| `GetAbility` | 查询设备能力（支持的设置项范围/步进值） |
| `GetActiveSetting` | 查询当前生效的设置值 |

### ICameraStream（流管理）

| 方法 | 功能 |
|---|---|
| `RegisterStreamCallback` | 注册流事件回调（帧开始/结束/快门/错误/拍照完成） |
| `UnRegisterStreamCallback` | 注销流事件回调 |
| `CreateStreams` | 创建流（按 CameraStreamInfo 配置：流类型/格式/分辨率/帧率） |
| `ReleaseStreams` | 释放流资源 |
| `StartStreams` | 启动流数据传输 |
| `StopStreams` | 停止流数据传输 |
| `Capture` | 触发一次拍照（仅拍照流） |
| `GetStreamProfileCount` | 获取指定流类型支持的配置数量 |
| `GetStreamProfiles` | 获取支持的流配置列表（分辨率/帧率范围/格式） |
| `SetupStreamSetting` | 配置流设置（绑定 buffer、设置采集参数等） |
| `UpdateStreamSetting` | 更新流设置 |
| `GetStreamActiveSetting` | 查询当前生效的流设置 |

### 回调接口（4 类，适配层→上层）

| 接口 | 方法 | 触发时机 |
|---|---|---|
| ICameraStatusCallback | `OnCameraStatus(cameraId, status)` | 设备热插拔（AVAILABLE/UNAVAILABLE） |
| ICameraDeviceCallback | `OnDeviceEvent(cameraId, event)` | 设备错误（事件类型+错误码数据） |
| ICameraStreamCallback | `OnStreamEvent(cameraId, streamId, event)` | 帧开始/帧结束/快门/流错误/拍照完成 |
| ICameraVendorDataCallback | `OnVendorData(cameraId, data, dataLen)` | 厂商数据到达（payload 仅回调期间有效） |

---

## 三、② 对内接口（适配层内部函数，`include/camera_service.h`）

### 错误码与类型映射

| 函数 | 功能 | 使用者 |
|---|---|---|
| `CameraServiceHalToIdlRet` / `IdlToHalRet` | 错误码双向映射（HAL↔IDL） | 全部 |
| `CameraServiceHalToIdlStatus` | HAL 设备状态 → IDL CameraStatus 映射 | camera_event_bridge.c |
| `CameraServiceHalToIdlStreamType` / `IdlToHalStreamType` | 流类型双向映射 | camera_stream.c |
| `CameraServiceHalToIdlFormat` / `IdlToHalFormat` | 像素格式双向映射 | camera_stream.c |
| `CameraServiceHalToIdlConnection` / `Position` / `Type` / `Ability` | 设备属性映射 | camera_host.c |
| `CameraServiceHalToIdlDevSetting` / `IdlToHalDevSetting` | 设备设置类型映射 | camera_device.c |
| `CameraServiceHalToIdlStreamSetting` / `IdlToHalStreamSetting` | 流设置类型映射 | camera_stream.c |

### 设备信息转换

| 函数 | 功能 | 使用者 |
|---|---|---|
| `CameraServiceHalToIdlDeviceInfo` | HAL 设备信息结构 → IDL 结构（含 name 字符串分配） | camera_host.c |
| `CameraServiceIdlToHalDeviceInfo` | IDL → HAL 结构（含 name 拷贝） | camera_host.c |
| `CameraServiceHalToIdlStreamProfile` | HAL 流配置 → IDL 结构 | camera_stream.c |
| `CameraServiceIdlToHalStreamInfo` | IDL 流信息 → HAL 结构 | camera_stream.c |

### 设备表管理

| 函数 | 功能 | 使用者 |
|---|---|---|
| `CameraServiceGetDevice` | 按 cameraId 查找设备（静态数组 4 槽） | camera_device.c / camera_stream.c |
| `CameraServiceAllocDevice` | 分配设备槽位（幂等，已存在则返回） | 同上 |
| `CameraServiceGetStatusCallbackSlot` | 返回状态回调全局指针槽位 | camera_host.c / camera_event_bridge.c |

### HAL 事件桥（`src/camera_event_bridge.c`）

| 函数 | 功能 | 注册联动 |
|---|---|---|
| `CameraServiceBridgeOnStatus` | HAL 状态事件 → `g_statusCallback->OnCameraStatus`（含枚举映射） | `HAL_Camera_RegisterStatusCallback` |
| `CameraServiceBridgeOnDeviceEvent` | HAL 设备事件 → `dev->deviceCallback->OnDeviceEvent`（含类型+错误码映射） | `HAL_Camera_RegisterDeviceCallback` |
| `CameraServiceBridgeOnStreamEvent` | HAL 流事件 → `dev->streamCallback->OnStreamEvent`（含类型+错误码映射） | `HAL_Camera_RegisterStreamCallback` |
| `CameraServiceBridgeOnVendorData` | HAL 厂商数据 → `dev->vendorCallback->OnVendorData`（直接透传 payload） | `HAL_Camera_RegisterVendorDataCallback` |
| `CameraServiceBridgeRegister/UnRegister*` | 8 个注册/注销联动函数（best-effort，桩 SoC 拒绝不影响 IDL 语义） | 各 Register/UnRegister 方法 |

---

## 四、③ HAL 契约接口（SoC 团队实现，`interfaces/include/`）

**统一回调类型**：`HalCamera_{Status,Device,Stream,VendorData}Callback`（4 类事件源→适配层桥）
**统一返回值**：`HalCamera_RetCode`（OK/INVALID_ARG/NO_MEMORY/DEVICE_ERROR）

### camera_host.h（设备管理子域，8 函数）

| 函数 | 功能 |
|---|---|
| `HAL_Camera_GetCameraCount` | 获取相机设备数量 |
| `HAL_Camera_GetCameraList` | 获取设备列表（填充 HalCamera_DeviceInfo 数组） |
| `HAL_Camera_Prelaunch` | 预启动 |
| `HAL_Camera_SendVendorData` | 发送厂商数据 |
| `HAL_Camera_RegisterStatusCallback` | 注册状态变化回调 |
| `HAL_Camera_UnRegisterStatusCallback` | 反注册 |
| `HAL_Camera_RegisterVendorDataCallback` | 注册厂商数据接收回调 |
| `HAL_Camera_UnRegisterVendorDataCallback` | 反注册 |

### camera_device.h（设备控制子域，7 函数）

| 函数 | 功能 |
|---|---|
| `HAL_Camera_OpenCamera` | 打开设备 |
| `HAL_Camera_CloseCamera` | 关闭设备 |
| `HAL_Camera_RegisterDeviceCallback` | 注册设备事件回调 |
| `HAL_Camera_UnRegisterDeviceCallback` | 反注册 |
| `HAL_Camera_UpdateSetting` | 更新设备设置 |
| `HAL_Camera_GetAbility` | 查询设备能力 |
| `HAL_Camera_GetActiveSetting` | 查询当前设置值 |

### camera_stream.h（流管理子域，12 函数）

| 函数 | 功能 |
|---|---|
| `HAL_Camera_RegisterStreamCallback` | 注册流事件回调 |
| `HAL_Camera_UnRegisterStreamCallback` | 反注册 |
| `HAL_Camera_CreateStreams` | 创建流 |
| `HAL_Camera_ReleaseStreams` | 释放流 |
| `HAL_Camera_StartStreams` | 启动流传输 |
| `HAL_Camera_StopStreams` | 停止流传输 |
| `HAL_Camera_Capture` | 触发拍照 |
| `HAL_Camera_GetStreamProfileCount` | 获取支持的流配置数量 |
| `HAL_Camera_GetStreamProfiles` | 获取流配置列表 |
| `HAL_Camera_SetupStreamSetting` | 配置流设置 |
| `HAL_Camera_UpdateStreamSetting` | 更新流设置 |
| `HAL_Camera_GetStreamActiveSetting` | 查询当前流设置 |

---

## 五、SoC 实现指引

桩文件位置：`device/soc/hisilicon/common/hal/media/camera/lite/`（3 文件 27 函数）
适配指导：`device/soc/.../hal/media/ADAPTATION_GUIDE.md`

当前全部返回错误码，芯片团队替换函数体并实现 4 类事件回调源即可。

---

> 本文档维护于 `drivers/peripheral/camera/lite/`，接口变更时同步更新。
