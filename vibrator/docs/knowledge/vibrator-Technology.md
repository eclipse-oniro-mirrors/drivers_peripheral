# 技术术语知识

vibrator 模块核心技术框架和机制的知识定义，涵盖价值认知、原理、使用方式和代码关联。

## HDI 分层调用机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 上层（miscservices/音频框架）需要稳定跨进程调用振动控制，而振动器硬件由不同厂商实现（DRV2605L/Linear），需在不修改上层代码的前提下替换底层实现 |
| 技术目标 | 解耦上层调用与厂商实现；保证 ABI 契约稳定；支持厂商产品 VDI 替换默认 VDI 而不重编 stub |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | 四层调用链：上层 → `hdi-gen` 生成 proxy（IPC）→ `VibratorIfService`（stub，v2_0）→ `HdfLoadVdi` 加载 `libhdi_vibrator_impl.z.so` → `VibratorInterfaceImpl`（VDI 实现）→ HAL C API → `HdfIoServiceBind` ioctl → `drivers/hdf_core` 振动框架模型 → 厂商 `VibratorOps`。每层间用类型转换函数逐字段映射（v2_0 类型 ↔ VDI 类型 ↔ C 类型） |
| 关键流程 | `vibrator_if_driver.cpp:59` `HdfVibratorInterfaceDriverBind` 创建 `HdfVibratorInterfaceHost`，`IVibratorInterface::Get(true)` 取 `VibratorIfService` 实例 → `ObjectCollector::GetOrNewObject` 注册 stub → 上层 IPC 经 `VibratorInterfaceDriverDispatch` 转 `MessageParcel` → `stub->SendRequest(cmdId, *dataParcel, *replyParcel, option)` → `VibratorIfService` 方法 → `GetVibratorProductMode()` 分支 → `vibratorVdiImplV1_1_-><method>(...)` |

```plantuml
@startuml
title HDI 分层调用时序（以 StartOnce 为例）

actor 上层 as U
participant "proxy\n(生成)" as P
participant "VibratorIfService\n(hdi_service_2.0)" as S
participant "VibratorInterfaceImpl\n(hdi_impl, VDI)" as I
participant "vibrator_controller.c\n(hal)" as H
participant "drivers/hdf_core\n振动框架模型" as F
participant "chipset drv2605l\n(VibratorOps)" as C

U -> P: StartOnce(deviceInfo, duration)
P -> S: IPC SendRequest
S -> S: StartTrace(HITRACE_TAG_HDF, "StartOnce")
alt GetVibratorProductMode()==true
  S -> I: StartOnce(deviceInfo, duration)
else
  S -> I: StartOnce(duration)
end
I -> H: NewVibratorInterfaceInstance()\n->StartOnce(duration)
H -> H: OsalMutexLock(&priv->mutex)\nHdfSbufWriteUint32(msg, duration)
H -> F: SendVibratorMsg(VIBRATOR_IO_START_ONCE, msg, NULL)
F -> C: ops.Start (drv2605l: StartModulationParameter\n写 DRV2605_REG_MODE=REALTIME)
C --> F: HDF_SUCCESS
F --> H: Dispatch 返回
H -> H: HdfSbufRecycle(msg)\nOsalMutexUnlock(&priv->mutex)
H --> I: ret
I --> S: ret
S -> S: FinishTrace(HITRACE_TAG_HDF)
S --> P: ret
P --> U: ret
@enduml
```

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | 上层通过 v2_0 proxy 调用 `StartOnce`/`Start`/`Stop`/`GetVibratorInfo`/`EnableVibratorModulation`/`EnableCompositeEffect`/`GetEffectInfo`/`IsVibratorRunning`/`PlayHapticPattern`/`GetHapticCapacity`/`GetHapticStartUpTime`/`StartByIntensity`/`GetAllWaveInfo`/`GetDeviceVibratorInfo`/`GetVibratorIdSingle`/`RegVibratorPlugCallback`/`UnRegVibratorPlugCallback`/`PlayPatternBySessionId`/`PlayPackageBySession`/`StopVibrateBySessionId`（共 20 方法）。调用前提：proxy 由 `hdi-gen` 生成并 link `libvibrator_proxy_2.0`；resource 不需调用方管理（service 侧管理 `VibratorDevice` 单例） |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `VibratorIfService`（`hdi_service_2.0/vibrator_if_service.h:29`，继承 `V2_0::IVibratorInterface`）；`VibratorInterfaceImpl`（`hdi_impl/vibrator_interface_impl.h:26`，继承 `IVibratorInterfaceVdi`） |
| 核心成员 | `VibratorIfService::vibratorVdiImplV1_1_`（`IVibratorInterfaceVdi*`，持有 VDI 实现）；`VibratorIfService::vdi_`（`struct HdfVdiObject*`，VDI 加载句柄） |
| 核心方法 | `VibratorIfService::GetVibratorVdiImpl`（`vibrator_if_service.cpp:48`，加载 VDI）；`VibratorIfService::StartOnce`（`vibrator_if_service.cpp:99`）；`VibratorInterfaceImpl::StartOnce`（`vibrator_interface_impl.cpp:43`）；`VibratorInterfaceImplGetInstance`（`vibrator_if_service.cpp:732`，stub 构造入口） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | v2_0 是活跃版本，`hdi_service/`（v1_3）不在 `BUILD.gn` 活跃构建；`hdi_service_2.0` 与 `hdi_impl` 在 lite 系统下为空 group（`BUILD.gn:18`），仅 `hal:hdi_vibrator` 在 lite 下构建 |
| 并发约束 | `VibratorIfService` 方法本身不加锁，依赖 HAL `priv->mutex` 串行化 ioctl；`GetVibratorVdiImpl` 在构造函数调用一次，后续只读 `vibratorVdiImplV1_1_` |
| 安全约束 | `GetVibratorVdiImpl` 必须校验 `HdfGetVdiVersion(vdi_)==1`（`vibrator_if_service.cpp:67`），否则返回 `HDF_FAILURE`；`VibratorInterfaceImplGetInstance` 失败时 `delete impl` 防泄漏 |

## VDI 动态加载与 Product Mode 机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 厂商需替换振动实现（如自研产品 VDI），但不能重编 stub 库；默认 VDI 需提供占位实现供无厂商场景使用 |
| 技术目标 | 进程内动态库替换；同一 stub 适配厂商产品 VDI（带 `DeviceVibratorInfo` 重载）与默认 VDI（原始签名） |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `hdi_impl/vibrator_interface_impl.cpp` 通过 `HDF_VDI_INIT(g_vibratorVdi)` 注册 `VdiWrapperVibrator`（`base.moduleName="vibrator_service"`，`base.CreateVdiInstance=CreateLightVdiInstance`）。`hdi_service_2.0` 构造时 `HdfLoadVdi(HDI_VIBRATOR_PRODUCT_VDI_LIBNAME)` 优先尝试 `libhdi_product_vibrator_impl.z.so`，成功则 `GetVibratorProductMode()=true`，失败降级 `HdfLoadVdi(HDI_VIBRATOR_VDI_LIBNAME)` 加载 `libhdi_vibrator_impl.z.so` 并置 false。`VdiWrapperVibrator.vibratorModule` 指向 `new VibratorInterfaceImpl()` |
| 关键流程 | `GetVibratorVdiImpl`（`vibrator_if_service.cpp:48`）：`HdfLoadVdi(product)` → 若 `vdi_!=NULL && vdi_->vdiBase!=NULL` 设 `GetVibratorProductMode()=true` → 否则 `HdfLoadVdi(default)` → `HdfGetVdiVersion==1` 校验 → `reinterpret_cast<VdiWrapperVibrator*>` → `vibratorVdiImplV1_1_ = vdiWrapperVibrator->vibratorModule` |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `HdfLoadVdi`（加载 VDI 动态库，返回 `HdfVdiObject*`）；`HdfGetVdiVersion`（校验版本）；`HdfCloseVdi`（析构时关闭，`vibrator_if_service.cpp:43`）；`GetVibratorProductMode()`（inline 返回 `static bool`，决定方法重载选择）。`HDF_VDI_INIT` 宏注册 VDI 包装器 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `VdiWrapperVibrator`（`interfaces/v1_1/ivibrator_interface_vdi.h:342`，含 `HdfVdiBase base` + `IVibratorInterfaceVdi* vibratorModule`）；`IVibratorInterfaceVdi`（`ivibrator_interface_vdi.h:146`，抽象基类，默认实现仅日志返回 `HDF_SUCCESS`） |
| 核心成员 | `VibratorIfService::vdi_`（`HdfVdiObject*`）；`VibratorIfService::vibratorVdiImplV1_1_`（`IVibratorInterfaceVdi*`）；`g_vibratorVdi`（`vibrator_interface_impl.cpp:279`，静态 `VdiWrapperVibrator`） |
| 核心方法 | `VibratorIfService::GetVibratorVdiImpl`（`vibrator_if_service.cpp:48`）；`CreateLightVdiInstance`（`vibrator_interface_impl.cpp:245`，`new VibratorInterfaceImpl()`）；`DestoryLightVdiInstance`（`vibrator_interface_impl.cpp:262`，`delete`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | VDI 版本必须为 1（`HdfGetVdiVersion` 返回 1）；VDI 库路径宏 `HDI_VIBRATOR_VDI_LIBNAME "libhdi_vibrator_impl.z.so"`、`HDI_VIBRATOR_PRODUCT_VDI_LIBNAME "libhdi_product_vibrator_impl.z.so"`（`ivibrator_interface_vdi.h:143/144`） |
| 并发约束 | `GetVibratorProductMode()` 返回 `static bool`，仅在 `GetVibratorVdiImpl` 构造时设置一次，后续只读，无需加锁 |
| 安全约束 | `~VibratorIfService` 必须 `HdfCloseVdi(vdi_)` 防泄漏（`vibrator_if_service.cpp:42`）；`vibratorVdiImplV1_1_==nullptr` 时返回 `HDF_FAILURE` |

## HAL ioctl 命令分发机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | HAL C API 需与 `drivers/hdf_core` 振动框架模型通信，但二者在不同层（用户态外设 vs 框架模型），需统一序列化与命令分发 |
| 技术目标 | 通过 `HdfIoService` + `HdfSBuf` + `Dispatch(cmd, msg, reply)` 统一 ioctl 风格调用，HAL 不写框架业务 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `VibratorDevice.ioService` 经 `HdfIoServiceBind("hdf_misc_vibrator")` 获取，其 `dispatcher->Dispatch(&ioService->object, cmd, msg, reply)` 转发到框架模型。`enum VibratorIoCmd`（`vibrator_controller.h:40`）定义 6 个命令（`START_ONCE`/`START_EFFECT`/`STOP`/`GET_INFO`/`ENABLE_MODULATION_PARAMETER`/`IS_VIBRATOR_RUNNING`），与 `VibratorDrvIoCmd`（`vibrator_driver_type.h:54`）对齐。参数经 `HdfSbufWriteUint32`/`WriteUint16`/`WriteInt16`/`WriteString` 写入 `HdfSBuf`，回复经 `HdfSbufReadBuffer`/`ReadInt32` 读出 |
| 关键流程 | `StartOnce(duration)`：`OsalMutexLock` → `HdfSbufObtainDefaultSize` → `HdfSbufWriteUint32(msg, duration)` → `SendVibratorMsg(VIBRATOR_IO_START_ONCE, msg, NULL)` → `Dispatch` → `HdfSbufRecycle(msg)` → `OsalMutexUnlock`。`GetVibratorInfo`：发 `VIBRATOR_IO_GET_INFO` + reply → `ReadVibratorInfo` 校验 `len==sizeof(struct VibratorInfo)` → `memcpy_s` 到 `priv->vibratorInfoEntry` |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `HdfIoServiceBind`/`HdfIoServiceRecycle`（绑定/回收服务）；`HdfSbufObtainDefaultSize`/`HdfSbufRecycle`（分配/回收 sbuf）；`HdfSbufWriteUint32`/`WriteUint16`/`WriteInt16`/`WriteString`（写参数）；`HdfSbufReadBuffer`/`ReadInt32`（读回复）；`SendVibratorMsg`（HAL 内部封装，统一 dispatch + 错误日志）。调用前提：`NewVibratorInterfaceInstance` 已成功 init |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct VibratorDevice`（`hal/include/vibrator_controller.h:50`）；`struct HdfIoService`（HDF 平台）；`struct HdfSBuf`（HDF 平台） |
| 核心成员 | `VibratorDevice::ioService`（`HdfIoService*`）；`VibratorDevice::mutex`（`OsalMutex`）；`VibratorDevice::vibratorInfoEntry`（`VibratorInfo` 缓存） |
| 核心方法 | `SendVibratorMsg`（`hal/src/vibrator_controller.c:46`，统一 dispatch）；`ReadVibratorInfo`（`vibrator_controller.c:64`，校验 + `memcpy_s`）；`StartOnce`/`Start`/`Stop`/`EnableVibratorModulation`/`GetVibratorInfo`/`IsVibratorRunning`（各 ioctl 入口） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | 服务名 `hdf_misc_vibrator`（`vibrator_controller.c:26`）；`HdfIoServiceBind` 失败时 `New` 返回 NULL；`VIBRATOR_IO_END` 是哨兵不作为业务命令 |
| 并发约束 | 每个 ioctl 入口持 `priv->mutex`，串行化；`GetEffectInfo`/`PlayHapticPattern`/`GetHapticCapacity`/`GetHapticStartUpTime` 不持锁（纯查表/占位） |
| 安全约束 | `SendVibratorMsg` 校验 `priv`/`ioService`/`dispatcher`/`Dispatch` 四级非 NULL（`vibrator_controller.c:50-53`）；`ReadVibratorInfo` 双校验 `buf==NULL || len != sizeof`；`Stop` 校验 `mode` 范围 |

## 内置效果映射表机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 预设效果振动（`Start("haptic.clock.timer")`）需快速查询效果是否支持及持续时长，避免每次 ioctl 往返框架 |
| 技术目标 | HAL 层静态表查询，O(1) 级别返回 `EffectInfo`，独立于 ioctl 路径 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `hal/include/vibrator_controller.h:63` `struct Map g_effectmap[EFFECT_TYPE_MAX]` 静态全局数组，9 条预置效果：`{effectName, issupport, duration}`。`GetEffectInfo(effect, effectInfo)`（`vibrator_controller.c:275`）线性 `strcmp` 查表，命中则填 `effectInfo->{isSupportEffect, duration}`。`EFFECT_TYPE_MAX=9` 控制循环边界 |
| 关键流程 | 调用 `VibratorInterfaceImpl::GetEffectInfo`（`vibrator_interface_impl.cpp:165`）→ `vibratorInterface->GetEffectInfo(effectType.c_str(), &info)` → HAL `GetEffectInfo` for `i<9` `strcmp` → 填 `EffectInfo` → 返回 |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `GetEffectInfo(const char *effect, struct EffectInfo *effectInfo)`（`vibrator_if.h:148`）。调用前提：`effectInfo` 非 NULL；`effect` 是预置效果字符串（如 `"haptic.clock.timer"`）。无独立资源管理（查表无副作用） |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct Map`（`hal/include/vibrator_controller.h:57`，`{char* effectName; bool issupport; int duration}`）；`struct EffectInfo`（`interfaces/include/vibrator_type.h:188`） |
| 核心成员 | `g_effectmap[EFFECT_TYPE_MAX]`（`vibrator_controller.h:63`，9 条静态条目）；`EFFECT_TYPE_MAX=9`（`vibrator_controller.h:24`） |
| 核心方法 | `GetEffectInfo`（`vibrator_controller.c:275`）；`VibratorInterfaceImpl::GetEffectInfo`（`vibrator_interface_impl.cpp:165`）；`VibratorIfService::GetEffectInfo`（`vibrator_if_service.cpp:336`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | 当前 9 条效果名固定在 `g_effectmap`，未命中时 `effectInfo` 不被修改（调用方需初始化）；`haptic.default.effect` 的 `issupport=false` |
| 并发约束 | `GetEffectInfo` 不加锁（只读静态表，无写者） |
| 安全约束 | 修改 `g_effectmap` 影响系统默认振动行为（AGENTS.md 需确认事项）；新增条目必须同步 `EFFECT_TYPE_MAX`；`GetEffectInfo` 未校验 `effect==NULL`（`vibrator_controller.c:275` 直接 `strcmp`，潜在风险，调用方须保证非 NULL） |

## 会话振动与音频框架时序同步机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 音频框架需要与振动触觉精确同步，传统一次性振动无法满足时序对齐需求 |
| 技术目标 | 以 `sessionId` 关联音频会话与振动 pattern，支持单 pattern（`PlayPatternBySessionId`）、多 pattern 包（`PlayPackageBySession`）、会话级停止（`StopVibrateBySessionId`） |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `VibratorIfService` 接收 v2_0 `HapticPaket`/`VibratorPackage` → 逐字段转 VDI 类型（`HapticPaketVdi`/`VibratorPackageVdi`）→ 转调 `vibratorVdiImplV1_1_->PlayPatternBySessionId(deviceVibratorInfo, sessionId, hapticPaketVdi)` 等。默认 VDI 实现仅 `HDF_LOGI` 返回 `HDF_SUCCESS`（`ivibrator_interface_vdi.h:317/326/334`），实际时序由厂商产品 VDI 实现 |
| 关键流程 | `PlayPackageBySession`（`vibrator_if_service.cpp:661`）：遍历 `vibratorPackage.patterns` → 每 pattern 转 `HapticPaketVdi` → 遍历 events → `switch(event.type)` 映射 `CONTINUOUS→VDI_CONTINUOUS`/`TRANSIENT→VDI_TRANSIENT`/`default:VDI_UNKNOWN + continue` → 逐 point 转 `CurvePointVdi` → push 到 `vibratorPackageVdi.patterns` → `vibratorVdiImplV1_1_->PlayPackageBySession(...)` |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `PlayPatternBySessionId(DeviceVibratorInfo, uint32_t sessionId, HapticPaket)`；`PlayPackageBySession(DeviceVibratorInfo, uint32_t sessionId, VibratorPackage)`；`StopVibrateBySessionId(DeviceVibratorInfo, uint32_t sessionId)`。调用前提：`sessionId` 由音频框架发送；`DeviceVibratorInfo` 设备感知 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct HapticPaket`（`interfaces/include/vibrator_type.h:245`）；`struct VibratorPackage`（IDL `VibratorTypes.idl:237`）；`struct VibratorPackageVdi`（`ivibrator_interface_vdi.h:122`） |
| 核心成员 | `VibratorPackage.patternNum`/`packageduration`/`patterns`；`VibratorPackageVdi.patternNum`/`packageduration`/`patterns` |
| 核心方法 | `VibratorIfService::PlayPatternBySessionId`（`vibrator_if_service.cpp:612`）；`VibratorIfService::PlayPackageBySession`（`vibrator_if_service.cpp:661`）；`VibratorIfService::StopVibrateBySessionId`（`vibrator_if_service.cpp:714`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | 三方法始终走带 `DeviceVibratorInfo` 重载的 VDI（不检查 `GetVibratorProductMode()`，与基础振动方法不同）；默认 VDI 不实际下发，需厂商产品 VDI 实现 |
| 并发约束 | `VibratorIfService` 方法本身不加锁；VDI 实现侧负责会话级并发与时序 |
| 安全约束 | 未知 `event.type` 用 `VDI_UNKNOWN=-3` 标记并 `continue`（`vibrator_if_service.cpp:681`），不中断后续 pattern 处理；修改会话振动需评估与音频框架时序依赖（AGENTS.md Ask before） |

## 厂商芯片 I2C/GPIO 访问机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 不同振动器芯片（DRV2605L 走 I2C，线性 LRA 走 GPIO）访问方式不同，需统一注册到 `VibratorOps` 函数表供框架调用 |
| 技术目标 | chipset 层实现 `VibratorOps`（`Start`/`Stop`/`StartEffect`/`SetParameter`），通过 `RegisterVibratorOps` 注册，HAL ioctl 经框架触发 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | DRV2605L：`ReadDrv2605l`/`WriteDrv2605l` 用 `I2cTransfer` 发 `I2cMsg[]`（地址 + 寄存器 + 数据）；`SetModulationParameter` 写 `RTPIN`（强度映射 `0xA8 + (value*(0xFF-0xA8))/100`）与 `LRARESON`（频率映射 `1000000/(98*value)`）；`StartModulationParameter` 写 `MODE=REALTIME`；`StopModulationParameter` 写 `MODE=STANDBY` + 复位 RTPIN/LRARESON。Linear：`StartLinearVibrator` 写 `GpioWrite(GpioNum, HIGH)`；`StopLinearVibrator` 写 `GpioWrite(GpioNum, LOW)`；`StartEffectLinearVibrator` 不支持（仅日志）。两者均 `HDF_INIT(g_*DriverEntry)`，`moduleName="HDF_DRV2605L_VIBRATOR"`/`"HDF_LINEAR_VIBRATOR"` |
| 关键流程 | drv2605l `Init`（`vibrator_drv2605l_driver.c:339`）：`OsalMutexInit(&drvData->i2cMutex)` → `OsalMemCalloc` cfg → `GetVibratorBaseConfigData(device->property, cfg)`（解析 HCS）→ `DetectDrv2605lDevice`（读 chipIdReg 比对 chipIdValue）→ `InitDrv2605lChip`（写 CONTROL3=OPEN_LOOP、FEEDBACK=LRA、RTPIN=defaultIntensity、LRARESON=defaultFrequency）→ `RegisterVibratorInfo(&cfg->vibratorInfo)` → `RegisterVibratorOps(&ops)`（`SetParameter`/`Start`/`Stop`/`StartEffect=NULL`） |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | I2C：`I2cOpen(busNum)`/`I2cClose(handle)`/`I2cTransfer(handle, msg[], count)`；GPIO：`GpioSetDir(num, dir)`/`GpioWrite(num, val)`；注册：`RegisterVibratorOps(struct VibratorOps*)`/`RegisterVibratorInfo(struct VibratorInfo*)`（`vibrator_driver.h:47/48`）。调用前提：`Bind*Driver` 已分配 `drvData` 并设全局指针 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct Drv2605lDriverData`（`chipset/drv2605l/vibrator_drv2605l_driver.h:49`）；`struct VibratorLinearDriverData`（`chipset/linear/vibrator_linear_driver.h:14`）；`struct VibratorOps`（`drivers/hdf_core/framework/model/misc/vibrator/driver/include/vibrator_driver.h:18`） |
| 核心成员 | `Drv2605lDriverData::drv2605lCfgData`（`VibratorCfgData*`）、`i2cMutex`（`OsalMutex`）；`g_drv2605lRegMutex`（`vibrator_drv2605l_driver.c:30`，静态 `OsalMutex`）；`VibratorLinearDriverData::linearCfgData`；`g_linearVibratorRegMutex`（`vibrator_linear_driver.c:27`） |
| 核心方法 | drv2605l：`ReadDrv2605l`/`WriteDrv2605l`（`vibrator_drv2605l_driver.c:63/101`）、`SetModulationParameter`/`StartModulationParameter`/`StopModulationParameter`（`vibrator_drv2605l_driver.c:190/236/264`）、`BindDrv2605lDriver`/`InitDrv2605lDriver`/`ReleaseDrv2605lDriver`（`vibrator_drv2605l_driver.c:322/339/389`）；linear：`StartLinearVibrator`/`StopLinearVibrator`/`StartEffectLinearVibrator`（`vibrator_linear_driver.c:34/72/65`）、`BindLinearVibratorDriver`/`InitLinearVibratorDriver`/`ReleaseLinearVibratorDriver`（`vibrator_linear_driver.c:114/132/172`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | drv2605l 支持 `regWidth` 1 字节或 2 字节，其它返回 `HDF_FAILURE`（`vibrator_drv2605l_driver.c:83`）；linear 仅支持 `busType==VIBRATOR_BUS_GPIO`，否则 `HDF_FAILURE`（`vibrator_linear_driver.c:48`）；drv2605l `intensity==0`/`frequency==0` 跳过写寄存器（用系统默认） |
| 并发约束 | drv2605l 双锁 `g_drv2605lRegMutex` → `drvData->i2cMutex`，顺序固定不可反向；linear 单锁 `g_linearVibratorRegMutex`；`Release*` 持 reg mutex 跨 NULL-out 与 free，使在飞回调 drain 完再释放 |
| 安全约束 | `I2cOpen`/`I2cClose` 配对（`ReleaseDrv2605lBusHandle`，`vibrator_drv2605l_driver.c:50`）；`DetectDrv2605lDevice` 每个失败分支调用 `ReleaseDrv2605lBusHandle` 防泄漏；`InitDrv2605lChip` 写 4 寄存器任一失败返回 `HDF_FAILURE` |
