# 业务背景

## 应用定位

### 核心职责

本仓（`@ohos/drivers_peripheral_vibrator`，version 4.0，subsystem `hdf`）实现 OpenHarmony 振动 HDI 外设驱动，向上承接 `drivers/interface/vibrator` 定义的 v2_0 IDL 契约，向下对接厂商振动器芯片。核心职责覆盖以下业务能力：

- **基础振动控制**：一次性振动（`StartOnce`，按指定毫秒时长）、预设效果振动（`Start`，按 `effectType` 字符串触发 HCS 配置的内置效果）、停止振动（`Stop`，按 `VibratorMode` 退出）。
- **调制振动**：动态配置持续时间、强度、频率（`EnableVibratorModulation`），在 `hal/src/vibrator_controller.c` 的 `ValidityJudgment` 中按 `VibratorInfo` 范围校验。
- **复合效果**：通过 `CompositeEffect`（时间基 `TimeEffect` + 原始基 `PrimitiveEffect`）组合振动序列。
- **HD 触觉反馈（Haptic）**：以 `HapticPaket` / `HapticEvent` / `CurvePoint` 为数据单元下发高精度振动曲线（`PlayHapticPattern`），并暴露电机能力查询（`GetHapticCapacity`）与启动延迟查询（`GetHapticStartUpTime`）。
- **会话振动（Session）**：与音频框架触觉同步，通过 `sessionId` 驱动 `PlayPatternBySessionId`、`PlayPackageBySession`、`StopVibrateBySessionId`。
- **热插拔支持**：`RegVibratorPlugCallback` / `UnRegVibratorPlugCallback` 注册/反注册 `IVibratorPlugCallback`，接收 `HdfVibratorPlugInfo` 上报。
- **设备/振动器感知**：v2_0 方法首参 `DeviceVibratorInfo`（`deviceId` + `vibratorId`）支持多设备多振动器寻址。

处理对象主要是上层（miscservices 振动服务、音频框架触觉同步模块）通过 proxy 发起的 IPC 调用，以及通过 `VibratorInterface` C API 直接进来的本地调用（lite 系统或测试场景）。

### 职责边界（本组件不负责）

- **IDL 契约定义**：`drivers/interface/vibrator/v2_0/*.idl` 由接口团队维护，本仓只是实现方，不反向修改 IDL（见 `AGENTS.md` 禁止事项）。
- **proxy/stub 生成代码**：由 `hdi-gen` 工具构建期生成，不在本仓源码树，手改生成物违规。
- **上层业务策略**：miscservices 中振动策略（通知振动、来电振动等）、音频框架触觉同步的会话编排不由本仓负责。
- **芯片厂商驱动实现细节**：`chipset/drv2605l/`、`chipset/linear/` 是厂商适配代码，本仓框架部分仅提供注册接口（`RegisterVibratorOps` / `RegisterVibratorInfo`，定义在 `drivers/hdf_core/framework/model/misc/vibrator/driver/include/vibrator_driver.h`）。
- **振动器硬件本身**：由 `drivers/hdf_core/framework/model/misc/vibrator/` 的驱动框架模型通过 `HdfDriverEntry` 注册并对接硬件。
- **lite 系统日志后端**：`hilog_lite` 仅作为依赖被引入（见 `bundle.json:34`），其日志落地实现由 hilog_lite 组件负责。
- **HCS 配置文件**：内置效果映射表 `g_effectmap`（`hal/include/vibrator_controller.h:63`）是代码内静态表，不是 HCS；实际产品 HCS 由 vendor 维护。

## 系统上下文

```plantuml
@startuml
title Vibrator HDI 外设驱动系统上下文

actor "miscservices 振动服务" as Misc
actor "音频框架（触觉同步）" as Audio

package "drivers/interface/vibrator (非本仓)" as Iface {
  file "v2_0/IVibratorInterface.idl" as IDL
  file "v2_0/VibratorTypes.idl" as Types
  file "v2_0/IVibratorPlugCallback.idl" as PlugCB
}

package "本仓 drivers/peripheral/vibrator" as Repo {
  package "HDI Service (v2_0 活跃)" as Svc {
    file "hdi_service_2.0/vibrator_if_driver.cpp" as Drv2
    file "hdi_service_2.0/vibrator_if_service.cpp" as Svc2
  }
  package "HDI Impl (VDI 实现)" as Impl {
    file "hdi_impl/vibrator_interface_impl.cpp" as ImplCpp
  }
  package "HAL" as HAL {
    file "hal/src/vibrator_controller.c" as HALC
    file "hal/include/vibrator_controller.h" as HALH
  }
  file "interfaces/include/vibrator_if.h" as CAPI
}

package "drivers/hdf_core (非本仓)" as Core {
  file "framework/model/misc/vibrator/driver/include/vibrator_driver.h" as DrvFrame
}

package "Chipset (厂商)" as Chip {
  file "chipset/drv2605l/vibrator_drv2605l_driver.c" as Drv2605
  file "chipset/linear/vibrator_linear_driver.c" as Linear
}

Misc --> IDL : 调用 proxy (IPC)
Audio --> IDL : sessionId 同步
IDL ..> Svc : hdi-gen 生成 stub\n本仓实现

Drv2 --> Svc2 : Bind/Dispatch
Svc2 --> ImplCpp : HdfLoadVdi(HDI_VIBRATOR_VDI_LIBNAME)
ImplCpp --> CAPI : NewVibratorInterfaceInstance()
CAPI --> HALC : VibratorInterface 函数表
HALC --> DrvFrame : HdfIoServiceBind("hdf_misc_vibrator")\nioctl 分发
DrvFrame <-- Drv2605 : RegisterVibratorOps/Info
DrvFrame <-- Linear : RegisterVibratorOps/Info
Drv2605 --> Chip : I2cTransfer
Linear --> Chip : GpioWrite
@enduml
```

数据流说明：
- 上层 IPC → `hdi-gen` 生成 stub → `VibratorIfService`（v2_0）→ `HdfLoadVdi` 加载 `libhdi_vibrator_impl.z.so` → `VibratorInterfaceImpl`（V1_1 命名空间）→ C API `NewVibratorInterfaceInstance()` → HAL `vibrator_controller.c` → `HdfIoServiceBind("hdf_misc_vibrator")` ioctl → `drivers/hdf_core` 振动驱动框架模型 → 厂商 chipset 驱动 → 硬件。

## 核心输入

| 来源 | 输入 | 主要参数 | 触发时机 |
|---|---|---|---|
| miscservices（经 proxy） | IPC 调用 v2_0 方法 | `DeviceVibratorInfo`、`duration`、`effectType`、`mode`、`HapticPaket`、`sessionId` | 用户操作触发振动（通知、来电、按键反馈） |
| 音频框架（经 proxy） | `PlayPatternBySessionId` / `PlayPackageBySession` / `StopVibrateBySessionId` | `sessionId`、`HapticPaket` / `VibratorPackage` | 音频触觉同步 |
| 音频框架 / miscservices | `RegVibratorPlugCallback` | `IVibratorPlugCallback` 远端对象 | 监听热插拔振动器 |
| 测试进程（fuzz/unittest） | 直接调用 `VibratorInterface` C API 或 v2_0 proxy | 同上 + 边界/模糊值 | 测试执行 |
| HCS 配置 | `vibratorAttr`、`vibratorBus`、`vibratorInfo` 节点解析结果 | `busNum`、`devAddr`、`regWidth`、`chipIdReg`、`chipIdValue`、`defaultIntensity`、`defaultFrequency` | chipset 驱动 `Init` 阶段读取（`GetVibratorBaseConfigData`） |
| ioctl 回复 | `HdfSbuf` 回复缓冲 | `VibratorInfo` 结构、`state` 整数 | HAL `SendVibratorMsg` 后读取 |

## 核心输出

| 接收方 | 输出 | 业务作用 |
|---|---|---|
| 调用方 | `int32_t` 返回码（`HDF_SUCCESS=0` / `HDF_FAILURE` / `HDF_ERR_INVALID_PARAM` / `HDF_ERR_NOT_SUPPORT` / `VIBRATOR_NOT_PERIOD=-1` / `VIBRATOR_NOT_INTENSITY=-2` / `VIBRATOR_NOT_FREQUENCY=-3`） | 表示振动操作成功/失败及具体不支持原因 |
| 调用方 | `VibratorInfo` / `HdfVibratorInfo`（强度/频率支持标志 + 上下限） | 上层据此判断能力并构造合法参数 |
| 调用方 | `EffectInfo`（`duration` + `isSupportEffect`） | 内置效果查询，影响是否降级处理 |
| 调用方 | `bool state`（`IsVibratorRunning`） | 振动状态查询 |
| 调用方 | `HapticCapacity`（HD 支持 / 预设映射 / 延迟支持） | HD 触觉能力探测 |
| 调用方 | `int32_t startUpTime`（`GetHapticStartUpTime`） | 启动延迟，用于触觉时序对齐 |
| 注册回调方 | `HdfVibratorPlugInfo`（`deviceId`、`deviceName`、`vibratorCnt`、`status`）经 `OnVibratorPlugEvent` | 热插拔事件通知 |
| 硬件（经 chipset） | I2C 写寄存器序列（DRV2605L）或 GPIO 电平（Linear） | 实际驱动马达振动 |
| HDF 日志 | `HDF_LOGE/I/D` 输出（`HDF_LOG_TAG uhdf_vibrator_service`，`LOG_DOMAIN 0xD002516`） | 故障诊断与调用追踪；hilog 通道 |
| HiTrace | `StartTrace`/`FinishTrace(HITRACE_TAG_HDF)` 包裹每个 v2_0 方法 | 性能_trace（仅 `hdi_service_2.0`） |
