# 业务背景

## 应用定位

### 核心职责

`@ohos/drivers_peripheral_camera`（`bundle.json` version 4.0，subsystem `hdf`）是 OpenHarmony 相机子系统的**南向硬件驱动实现**，位于 Camera Service（框架层）与硬件传感器/ISP 之间。其核心职责：

1. **实现相机 HDI 接口**：以 `hdi_service/v1_0/` 实现 `ICameraHost`/`ICameraDevice`/`IStreamOperator`/`IOfflineStreamOperator` 标准南向接口，供上层 Camera Service 通过 IPC 或直通方式调用。
2. **加载并托管厂商驱动（VDI）**：`CameraHostService` 通过 `HdfLoadVdi` 动态加载 VDI 动态库（`libcamera_host_vdi_impl_1.0.z.so` 或 `libcamera_external_usb_camera.so`），把硬件相关实现委托给 VDI 层。
3. **提供平台无关的公共能力**：`vdi_base/common/` 提供 Buffer 管理、设备管理、元数据管理、Pipeline 核心、V4L2 适配与稳定性工具，作为 `inner_kits` 对外暴露给板载 VDI 复用。
4. **提供 C 语言门面（hal_c）**：`hal_c/hdi_cif/` 暴露 C 接口门面（`camera_host.h`、`stream_operator.h` 等），便于 C 代码或 原生开发套件 场景调用。

处理对象：CameraId、CameraAbility（metadata）、StreamInfo、CaptureInfo、Buffer、Pipeline 节点、HCS 配置。

### 职责边界（本组件不负责）

- **不维护 IDL 契约**：`drivers/interface/camera` 的 `.idl` 由接口团队维护；本仓只做实现同步，不直改 `.idl` 或 `hdi-gen` 生成物。
- **不维护板载 VDI**：`device/board/*/camera/`（部件 `camera_board_vdi_impl`）由芯片/板级供应商维护，本工作区未包含。
- **不承载框架业务逻辑**：拍照策略、滤镜编排、权限校验、媒体库存储等由上层 Camera Service / 应用负责。
- **不直接操作硬件寄存器**：HDI service 不调用 V4L2 ioctl，硬件操作经由 VDI 与 `vdi_base/common/adapter/platform/` 适配层完成。
- **不维护显示/编解码子系统**：通过 `graphic_surface`、`libjpeg-turbo`、`ffmpeg` 等既有依赖间接使用。

## 系统上下文

```plantuml
@startuml
actor "相机应用" as App
rectangle "Camera Service\n(框架层)" as CS {
  component "ICameraHost Proxy\n(drivers/interface/camera)" as Proxy
}
rectangle "本仓 drivers/peripheral/camera" as Repo {
  rectangle "HDI 实现层\nhdi_service/v1_0" as HDI {
    component "CameraHostService" as CHS
    component "CameraDeviceService" as CDS
    component "StreamOperatorService" as SOS
  }
  rectangle "VDI 契约+公共能力\nvdi_base/common + interfaces" as COMMON {
    component "BufferManager" as BM
    component "DeviceManager" as DM
    component "IPipelineCore" as PC
    component "MetadataController" as MD
  }
  rectangle "VDI 实现（二选一）" as VDI {
    component "vdi_base/v4l2\nCameraHostVdiImpl" as V4L2
    component "vdi_base/usb_camera\nusb_camera_vdi_impl" as USB
  }
}
rectangle "板载 VDI\ndevice/board/*/camera" as BOARD
rectangle "硬件\nSensor/ISP/USB Camera" as HW

App --> CS
CS --> Proxy : IPC/直通
Proxy --> HDI : SendRequest
CHS --> V4L2 : HdfLoadVdi\ndelegate
CHS --> USB : HdfLoadVdi\ndelegate
CDS --> COMMON
SOS --> COMMON
V4L2 --> COMMON : inner_kits
USB --> COMMON : inner_kits
V4L2 --> HW : V4L2 ioctl
USB --> HW : V4L2+FFmpeg
BOARD --> COMMON : inner_kits
BOARD --> HW
@enduml
```

## 核心输入

| 输入来源 | 主要参数/类型 | 触发时机 | 入口符号 |
|---|---|---|---|
| HDF 驱动加载 | `HdfDeviceObject*` | devhost 加载 `camera_service` 模块 | `HdfCameraHostDriverBind` (`interfaces/hdi_ipc/camera_host_driver.cpp:67`) |
| HCS 配置 | `vdiLibList` 字符串数组 | `GetInstance` 初次调用 | `CameraHostService::GetVdiLibList` (`hdi_service/v1_0/src/camera_host_service.cpp:41`) |
| HDI 调用 | `cameraId`、`StreamInfo`、`CaptureInfo`、`modeSetting` | 上层 Camera Service 调用 | `CameraHostService::OpenCamera` / `StreamOperatorService::Capture` 等 |
| VDI 回调上报 | `VdiCameraStatus`、`VdiCaptureEndedInfo`、`VdiCaptureErrorInfo`、metadata | 设备状态变化、帧到达、捕获结束 | `ICameraHostVdiCallback` / `IStreamOperatorVdiCallback`（`vdi_base/interfaces/v1_0/`） |
| Buffer 生产 | V4L2 DQBuffer、Surface BufferQueue | 流运行时持续 | `IPort::DeliverBuffer` (`vdi_base/common/pipeline_core/nodes/include/inode.h:42`) |

## 核心输出

| 输出类型 | 接收方 | 业务作用 |
|---|---|---|
| `ICameraHost*` 服务实例 | HDF ObjectCollector | 上层通过 `ICameraHost::Get()` 拿到 stub 句柄 |
| `ICameraDevice` 实例 | Camera Service | 控制单台相机 |
| `IStreamOperator` 实例 | Camera Service | 创建/提交/捕获流，产出帧 |
| 帧数据 Buffer | 应用 BufferConsumer（经 Surface） | 预览/拍照/录像画面 |
| 回调事件 | `ICameraHostCallback`/`ICameraDeviceCallback`/`IStreamOperatorCallback` | 上层感知状态、错误、shutter |
| HiSysEvent | hiTraceEvent 子系统 | `CAMERA_HAL_ERR`(FAULT)、`CAMERA_HAL_PERFORMANCE`/`CAMERA_HAL_STATISTIC`(STATISTIC)，定义见 `hisysevent.yaml` |
