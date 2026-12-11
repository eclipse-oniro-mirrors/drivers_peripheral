# 架构设计及约束

## 架构设计

### 设计原则

| 原则 | 描述 | 理由 |
|---|---|---|
| IDL 契约驱动 | 上层只通过 `drivers/interface/vibrator/v2_0` 定义的 IDL 经 `hdi-gen` 生成 proxy 调用本仓 stub，本仓不反向修改 IDL | HDI 跨进程契约稳定性；保证 ABI 与 miscservices/音频框架解耦演进（AGENTS.md 架构不变量） |
| 双轨服务并存 | `hdi_service_2.0/`（v2_0，当前活跃）+ `hdi_service/`（v1_3 时代，旧版非活跃）并存 | 兼容历史版本；新功能必须落在 v2_0（AGENTS.md 禁止事项） |
| VDI 解耦 | v2_0 service 通过 `HdfLoadVdi("libhdi_vibrator_impl.z.so")` 加载 V1_1 命名空间的 `IVibratorInterfaceVdi` 实现，实现层与 stub 层解耦 | 允许厂商替换 `libhdi_product_vibrator_impl.z.so` 而不重编 stub（见 `vibrator_if_service.cpp:48` `GetVibratorVdiImpl`） |
| Product Mode 双路径 | `GetVibratorProductMode()` 为 true 时走带 `DeviceVibratorInfo` 重载，否则走 V1_1 原始签名 | 单一 stub 兼容厂商产品 VDI 与默认 VDI（`ivibrator_interface_vdi.h:137` `GetVibratorProductMode`） |
| HAL ioctl 直通 | HAL 层 `vibrator_controller.c` 通过 `HdfIoServiceBind("hdf_misc_vibrator")` + `Dispatch(cmd, msg, reply)` 与 `drivers/hdf_core` 振动框架模型通信 | 复用 HDF 平台 IO 服务机制；HAL 不写框架业务（AGENTS.md 禁止事项） |
| 内置效果静态表 | `g_effectmap[EFFECT_TYPE_MAX]` 在 `hal/include/vibrator_controller.h:63` 静态声明 9 条内置效果及持续时长 | `GetEffectInfo` 仅查表返回，避免 HAL 与框架多次往返；修改需评估对系统默认振动行为影响（AGENTS.md 需确认事项） |
| 锁分级 | HAL 用 `pthread_mutex_t g_instanceMutex` 串行化惰性初始化 + `OsalMutex` 串行化每次 ioctl；chipset 用 `g_drv2605lRegMutex` → `drvData->i2cMutex` 双锁，`g_linearVibratorRegMutex` 单锁；按获取顺序注释 | OsalMutex 无法静态初始化，故用 pthread mutex 守护其 init；防 use-after-free 与 torn read（源码注释 Fix FCT bug1/bug6） |
| 特性开关四项 | `vibrator.gni` 声明 `community`(默认 true)、`lite_support_test`(默认 false)、`model`(默认 false)、`tv_flag`(默认 false)；同步 `bundle.json` features 列表 | 构建系统按产品形态裁剪；翻转须同步 `bundle.json`（AGENTS.md Ask before） |

### 逻辑架构

```plantuml
@startuml
title Vibrator HDI 逻辑分层

package "上层（非本仓）" {
  [miscservices 振动服务] as Misc
  [音频框架触觉同步] as Audio
}

package "drivers/interface/vibrator (非本仓)" {
  [hdi-gen 生成 proxy] as Proxy
}

package "本仓 drivers/peripheral/vibrator" {
  package "hdi_service_2.0 (v2_0 活跃)" {
    file "vibrator_if_driver.cpp\nHDF_INIT(g_vibratorInterfaceDriverEntry)\nmoduleName=vibrator_service" as Drv2
    file "vibrator_if_service.cpp\nVibratorIfService : IVibratorInterface" as Svc2
  }
  package "hdi_service (v1_3 旧版非活跃)" as Svc1
  package "hdi_impl (VDI 实现)" {
    file "vibrator_interface_impl.cpp\nVibratorInterfaceImpl : IVibratorInterfaceVdi\nHDF_VDI_INIT(g_vibratorVdi)" as Impl
  }
  package "interfaces" {
    file "include/vibrator_if.h\nVibratorInterface C API" as CAPI
    file "include/vibrator_type.h" as CTYPE
    file "v1_1/ivibrator_interface_vdi.h\nIVibratorInterfaceVdi 抽象基类" as VDIH
  }
  package "hal" {
    file "src/vibrator_controller.c\nVibratorDevice + g_effectmap + ioctl" as HALC
    file "include/vibrator_controller.h" as HALH
  }
  package "chipset (厂商)" {
    file "drv2605l (I2C, DRV2605L)" as Drv2605
    file "linear (GPIO, LRA)" as Linear
  }
  file "utils/include/vibrator_uhdf_log.h\nLOG_DOMAIN=0xD002516" as Log
}

package "drivers/hdf_core (非本仓)" {
  [framework/model/misc/vibrator/driver\nVibratorDriverData/VibratorOps/RegisterVibratorOps] as Frame
}

Misc --> Proxy
Audio --> Proxy
Proxy .. IPC ..> Drv2
Drv2 --> Svc2 : Bind 时创建 stub\nSendRequest 转发
Svc2 --> Impl : HdfLoadVdi(HDI_VIBRATOR_VDI_LIBNAME)\nGetVibratorProductMode() 决定重载
Impl --> CAPI : NewVibratorInterfaceInstance()
CAPI --> HALC : VibratorInterface 函数表\nStartOnce/Start/Stop/Enable...
HALC .. IPC ..> Frame : HdfIoServiceBind("hdf_misc_vibrator")\ncmd=VIBRATOR_IO_*
Frame <-- Drv2605 : RegisterVibratorOps\n{Start,Stop,SetParameter}
Frame <-- Linear : RegisterVibratorOps\n{Start,Stop,StartEffect}

Svc1 .. legacy : 不在活跃构建
@enduml
```

各层职责与核心类：

1. **HDI Service（v2_0 活跃）** — `hdi_service_2.0/`
   - `vibrator_if_driver.cpp`：HDF 驱动入口 `g_vibratorInterfaceDriverEntry`（`moduleName="vibrator_service"`），`HdfVibratorInterfaceDriverBind` 创建 `HdfVibratorInterfaceHost`、`IVibratorInterface::Get(true)` 取实现、`ObjectCollector` 注册 stub；`VibratorInterfaceDriverDispatch` 把 `HdfSBuf` 转 `MessageParcel` 后 `SendRequest`。
   - `vibrator_if_service.cpp`：`VibratorIfService` 继承 `V2_0::IVibratorInterface`，构造时 `GetVibratorVdiImpl` 加载 VDI；每个 v2_0 方法用 `StartTrace`/`FinishTrace(HITRACE_TAG_HDF)` 包裹，按 `GetVibratorProductMode()` 分支调用 V1_1 VDI 的带 `DeviceVibratorInfo` 重载或原始签名，类型在 v2_0 与 VDI 间逐字段转换。
   - `VibratorInterfaceImplGetInstance`（extern "C"）由 stub 调用构造 service。
2. **HDI Impl（VDI 实现）** — `hdi_impl/vibrator_interface_impl.cpp`
   - `VibratorInterfaceImpl : IVibratorInterfaceVdi`（V1_1 命名空间，`hdi_impl/vibrator_interface_impl.h:26`）；通过 `NewVibratorInterfaceInstance()` 调用 HAL C API 完成实际振动操作；`EnableCompositeEffect`/`PlayHapticPattern`/`GetHapticCapacity`/`GetHapticStartUpTime` 当前为占位实现（仅日志或直接 `HDF_SUCCESS`）。
   - `CreateLightVdiInstance` / `DestoryLightVdiInstance` 通过 `HDF_VDI_INIT(g_vibratorVdi)` 注册，`VdiWrapperVibrator.base.moduleName="vibrator_service"`。
3. **HAL** — `hal/src/vibrator_controller.c` + `hal/include/vibrator_controller.h`
   - `VibratorDevice`（`initState`、`vibratorInfoEntry`、`ioService`、`mutex`）进程级单例（`GetVibratorDevicePriv` 静态局部变量）。
   - `NewVibratorInterfaceInstance` 惰性初始化：`pthread_mutex_lock(g_instanceMutex)` 保护 `OsalMutexInit` + 函数表填充 + `HdfIoServiceBind("hdf_misc_vibrator")`。
   - `StartOnce`/`Start`/`Stop`/`EnableVibratorModulation`/`GetVibratorInfo`/`IsVibratorRunning` 写/读 `HdfSBuf` 后 `SendVibratorMsg`（dispatch `VIBRATOR_IO_*` cmd）。
   - `GetEffectInfo` 查 `g_effectmap` 9 条静态表；`PlayHapticPattern`/`GetHapticCapacity` 占位返回 `HDF_SUCCESS`；`GetHapticStartUpTime` 返回 `DEFAULT_START_UP_TIME=20`。
4. **公共接口** — `interfaces/include/`
   - `vibrator_if.h`：`struct VibratorInterface` 函数表 + `NewVibratorInterfaceInstance` / `FreeVibratorInterfaceInstance`。
   - `vibrator_type.h`：`VibratorMode`、`EffectType`、`EVENT_TYPE`、`VibratorInfo`、`TimeEffect`、`PrimitiveEffect`、`CompositeEffect`、`EffectInfo`、`CurvePoint`、`HapticEvent`、`HapticPaket`、`HapticCapacity`。
5. **VDI 接口** — `interfaces/v1_1/ivibrator_interface_vdi.h`：`IVibratorInterfaceVdi` 抽象基类（默认实现仅 `HDF_LOGI` 返回 `HDF_SUCCESS`），`VdiWrapperVibrator`、`GetVibratorProductMode` 全局标志、`HDI_VIBRATOR_VDI_LIBNAME`/`HDI_VIBRATOR_PRODUCT_VDI_LIBNAME` 宏。
6. **Chipset** — `chipset/`（厂商维护）
   - `drv2605l/`：I2C 访问 TI DRV2605L，`SetModulationParameter`/`StartModulationParameter`/`StopModulationParameter` 写寄存器（`DRV2605_REG_MODE`/`RTPIN`/`LRARESON`/`CONTROL3`/`FEEDBACK`），`g_drv2605lRegMutex` → `drvData->i2cMutex` 双锁；`HDF_INIT(g_drv2605lDriverEntry)`，`moduleName="HDF_DRV2605L_VIBRATOR"`。
   - `linear/`：GPIO 控制线性谐振致动器，`StartLinearVibrator`/`StopLinearVibrator` 写 `GpioWrite(GpioNum, HIGH/LOW)`，`StartEffectLinearVibrator` 不支持（仅日志返回 `HDF_SUCCESS`）；`g_linearVibratorRegMutex` 单锁；`HDF_INIT(g_linearVibratorDriverEntry)`，`moduleName="HDF_LINEAR_VIBRATOR"`。
7. **Utils** — `utils/include/vibrator_uhdf_log.h`：`LOG_DOMAIN 0xD002516`，依赖 `hdf_log.h`。

### 非功能设计

| 场景类别 | 方案设计 |
|---|---|
| 进程级单例惰性初始化竞态 | `hal/src/vibrator_controller.c:44` `pthread_mutex_t g_instanceMutex = PTHREAD_MUTEX_INITIALIZER` 守护 `NewVibratorInterfaceInstance`/`FreeVibratorInterfaceInstance` 内的 check-then-act；因 `OsalMutex` 无法静态初始化，先用 pthread mutex 守护其 init（源码注释 Fix FCT bug1） |
| 振动信息 torn read | `EnableVibratorModulation` 先 `OsalMutexLock(&priv->mutex)` 再 `ValidityJudgment` 读取 6 字段，与 `ReadVibratorInfo` 内的 `memcpy_s` 写者串行化（`vibrator_controller.c:162` 注释 Fix FCT bug6） |
| chipset 驱动 use-after-free | drv2605l 用 `g_drv2605lRegMutex` 守护 `g_drv2605lDrvData` 指针读取与 `drvData->i2cMutex` 获取，`ReleaseDrv2605lDriver` 持 `g_drv2605lRegMutex` 跨 NULL-out、`i2cMutex` drain 与 free（`vibrator_drv2605l_driver.c:404` 注释）；linear 用 `g_linearVibratorRegMutex` 同模式（`vibrator_linear_driver.c:186` 注释） |
| IPC 失败处理 | 每次 `SendVibratorMsg` 返回非 `HDF_SUCCESS` 时 `HDF_LOGE` 记录 `ret`；`HdfSbufObtainDefaultSize` 失败、`HdfSbufWrite*` 失败均解锁 + `HdfSbufRecycle` + 返回 `HDF_FAILURE`（见 `StartOnce`/`Start`/`Stop`/`EnableVibratorModulation`/`GetVibratorInfo`/`IsVibratorRunning`） |
| VDI 加载降级 | `vibrator_if_service.cpp:52` 先尝试 `HDI_VIBRATOR_PRODUCT_VDI_LIBNAME`，失败降级到 `HDI_VIBRATOR_VDI_LIBNAME`，并设 `GetVibratorProductMode()=false`；version 校验 `HdfGetVdiVersion` 必须为 1 |
| 性能_trace | 每个 v2_0 方法 `StartTrace(HITRACE_TAG_HDF, "<method>")` + `FinishTrace(HITRACE_TAG_HDF)`（仅 `hdi_service_2.0`） |
| 日志域统一 | `utils/include/vibrator_uhdf_log.h` 定义 `LOG_DOMAIN 0xD002516`，各源文件 `#define HDF_LOG_TAG uhdf_vibrator_service`（hdi_service_2.0 用字符串 `"uhdf_vibrator_service"`） |
| 安全：参数校验 | HAL `Stop` 校验 `mode` 在 `[VIBRATOR_MODE_ONCE, VIBRATOR_MODE_BUTT)`，`VIBRATOR_MODE_HDHAPTIC` 返回 `HDF_ERR_NOT_SUPPORT`；`ValidityJudgment` 校验 `duration!=0` 与强度/频率范围；`GetVibratorInfo`/`IsVibratorRunning` 校验输出指针 |
| 资源释放对称 | `FreeVibratorInterfaceInstance` 与 `New` 对称，持 `g_instanceMutex` 检查 `initState`、`HdfIoServiceRecycle`、`OsalMutexDestroy`、`initState=false` |
| lite 系统适配 | `BUILD.gn:18` `if (defined(ohos_lite))` 分支仅构建 `hal:hdi_vibrator`，`hdi_service_2.0` 与 `hdi_impl` 在 lite 下为空 group；hal 在 lite 下额外依赖 `hilog_lite:hilog_shared`（`hal/BUILD.gn:42`） |

## 架构约束

- **v2_0 是当前活跃服务版本**
  - **what**：新功能必须在 `hdi_service_2.0/` 开发；`hdi_service/`（v1_3 时代）不在活跃构建（`BUILD.gn:21` 仅依赖 `hdi_service_2.0:hdf_vibrator_service_2.0`）；v2_0 是 v1_0–v1_3 的整合超集 + HD Haptic / Session / 热插拔三大新能力。
  - **why**：破坏后会导致新功能落在非构建版本而被静默丢弃，或 v2_0 合并特性修改时遗漏旧方法（AGENTS.md 项目特定陷阱）。

- **HDI service 是 IDL 的实现方，不反向修改 IDL**
  - **what**：`drivers/interface/vibrator/v2_0/*.idl` 由接口团队维护，本仓只实现 stub；proxy/stub 由 `hdi-gen` 生成，手改生成物违规。
  - **why**：破坏 ABI 契约会波及 miscservices 与音频框架（AGENTS.md 禁止事项）。

- **HAL 层不写框架业务逻辑**
  - **what**：`hal/src/vibrator_controller.c` 只做 ioctl 收发 + 内置效果查表 + 参数校验；框架业务在 `hdi_service_2.0` / `hdi_impl`。
  - **why**：HAL 与厂商硬件强绑定，混入框架业务会导致厂商适配成本与维护风险（AGENTS.md 禁止事项）。

- **锁获取顺序固定**
  - **what**：drv2605l 必须 `g_drv2605lRegMutex` → `drvData->i2cMutex`，不可反向；HAL 必须先 `g_instanceMutex` 守护 init，再 `priv->mutex` 守护 ioctl。
  - **why**：反向获取会死锁或导致 use-after-free（源码注释明确）。

- **`HDF_LOG_TAG` 与 `LOG_DOMAIN` 统一**
  - **what**：所有源文件 `HDF_LOG_TAG` 用 `uhdf_vibrator_service`（`hdi_service_2.0` 用字符串字面量），`LOG_DOMAIN` 经 `vibrator_uhdf_log.h` 统一为 `0xD002516`。
  - **why**：日志归属与过滤一致性；`hilog_lite` 是本仓额外依赖（AGENTS.md 项目特定陷阱）。

- **特性开关与 `bundle.json` 同步**
  - **what**：`vibrator.gni` 的 4 个 `declare_args()` 必须与 `bundle.json:15` `features` 列表一致；翻转默认值须同步 `bundle.json`。
  - **why**：构建系统按 features 检查，不同步会导致 community/tv_flag 产品构建异常（AGENTS.md Ask before）。

- **会话振动变更需评估音频框架时序依赖**
  - **what**：`PlayPatternBySessionId` / `PlayPackageBySession` / `StopVibrateBySessionId` 的 `sessionId` 由音频框架发送，本仓仅转发到 VDI（默认 VDI 仅 `HDF_LOGI` 返回 `HDF_SUCCESS`）。
  - **why**：触觉同步时序错位会导致音频与振动错拍（AGENTS.md Ask before）。
