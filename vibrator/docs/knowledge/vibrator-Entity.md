# 业务实体知识

vibrator 模块核心业务实体的完整知识定义，涵盖静态概念、动态运行、规则约束与代码映射。

## 振动器设备单例（VibratorDevice）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 振动器设备单例（VibratorDevice） |
| 实体定义 | 进程级振动器 HAL 上下文，承载 ioService 句柄、振动器能力缓存、初始化状态与并发互斥；是 HAL 层唯一全局对象，所有 `VibratorInterface` 函数表方法共享它 |
| 核心特征 | `initState`（bool，惰性初始化标志）、`vibratorInfoEntry`（`struct VibratorInfo`，ioctl 拉取后缓存）、`ioService`（`struct HdfIoService*`，`HdfIoServiceBind("hdf_misc_vibrator")` 返回）、`mutex`（`struct OsalMutex`，串行化 ioctl） |
| 类型/分类 | 单例（静态局部变量），不分类 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `NewVibratorInterfaceInstance` 创建（首次）：持 `g_instanceMutex` → 检查 `initState` → `OsalMutexInit` → 填充 `vibratorDevInstance` 函数表 → `HdfIoServiceBind` → `initState=true` → 返回函数表指针。每个 `VibratorInterfaceImpl` 方法（如 `VibratorInterfaceImpl::StartOnce`）进入时 `NewVibratorInterfaceInstance` 拿函数表。`FreeVibratorInterfaceInstance` 释放：持 `g_instanceMutex` → 检查 `!initState` → `HdfIoServiceRecycle` + `OsalMutexDestroy` + `initState=false` |
| 状态流转 | `initState=false`（未初始化）→ `NewVibratorInterfaceInstance` 成功后 `true`（已初始化）→ `FreeVibratorInterfaceInstance` 后 `false`（已释放）。`ioService==NULL` 时 `New` 返回 NULL（`vibrator_controller.c:420`） |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | 单例，进程内只有一个 `VibratorDevice`；`New` 重复调用返回同一函数表指针；`Free` 已释放状态返回 `HDF_SUCCESS`（幂等，`vibrator_controller.c:443`） |
| 并发约束 | `g_instanceMutex`（`pthread_mutex_t`，静态初始化 `PTHREAD_MUTEX_INITIALIZER`）守护 init/free 的 check-then-act；`priv->mutex`（`OsalMutex`）守护每次 ioctl 与 `vibratorInfoEntry` 读写；获取顺序：先 `g_instanceMutex` 再 `priv->mutex`（`vibrator_controller.c:44/401`） |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `VibratorInterfaceImpl`（`hdi_impl/vibrator_interface_impl.cpp:34`）通过 `NewVibratorInterfaceInstance()` 持有函数表；`VibratorIfService`（`hdi_service_2.0`）通过 VDI 间接持有 |
| 下游影响 | `ioService->dispatcher->Dispatch` 转发到 `drivers/hdf_core` 振动框架模型（`VibratorDriverData`，`vibrator_driver.h:32`）；`vibratorInfoEntry` 被 `ValidityJudgment` 读取校验调制参数 |
| 平级关联 | `g_effectmap`（内置效果表）独立于 `VibratorDevice`，`GetEffectInfo` 直接查表不读单例 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct VibratorDevice`（`hal/include/vibrator_controller.h:50`）；`struct VibratorInterface`（`interfaces/include/vibrator_if.h:50`） |
| 核心方法 | `GetVibratorDevicePriv`（`hal/src/vibrator_controller.c:30`，返回静态单例）；`NewVibratorInterfaceInstance`（`vibrator_controller.c:389`）；`FreeVibratorInterfaceInstance`（`vibrator_controller.c:433`）；`SendVibratorMsg`（`vibrator_controller.c:46`） |

## 振动器接口函数表（VibratorInterface）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 振动器接口函数表（VibratorInterface） |
| 实体定义 | C 函数指针表，对上层暴露振动控制能力；由 `NewVibratorInterfaceInstance` 返回的静态实例，是 HAL 层对外唯一入口 |
| 核心特征 | 11 个函数指针：`StartOnce`、`Start`、`Stop`、`GetVibratorInfo`、`EnableVibratorModulation`、`EnableCompositeEffect`、`GetEffectInfo`、`IsVibratorRunning`、`PlayHapticPattern`、`GetHapticCapacity`、`GetHapticStartUpTime` |
| 类型/分类 | C ABI 函数表（非 OO 接口） |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `VibratorInterfaceImpl`（V1_1 VDI 实现）每个方法先 `NewVibratorInterfaceInstance()` 取函数表 → 检查非 NULL + 函数指针非 NULL → 调用对应函数指针（如 `vibratorInterface->StartOnce(duration)`）→ HAL 内部 `OsalMutexLock` + `HdfSbufWrite*` + `SendVibratorMsg` |
| 状态流转 | 函数表在 `NewVibratorInterfaceInstance` 中一次性填充（`vibrator_controller.c:408-417`），生命周期与 `VibratorDevice::initState` 一致；`Free` 后函数表指针仍指向静态变量但底层 `ioService` 已回收，调用会失败 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `StartOnce` 与 `Start`（周期性）互斥（`vibrator_if.h:54` 注释）；`Stop` 前必须先 stop 任意模式；`EnableVibratorModulation` 须先 `GetVibratorInfo` 拿范围 |
| 并发约束 | 每个 HAL 函数（`StartOnce`/`Start`/`Stop`/`EnableVibratorModulation`/`GetVibratorInfo`/`IsVibratorRunning`）进入即 `OsalMutexLock(&priv->mutex)`，退出即 `OsalMutexUnlock`；`GetEffectInfo`/`PlayHapticPattern`/`GetHapticCapacity`/`GetHapticStartUpTime` 不加锁（纯查表/占位） |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `VibratorInterfaceImpl`（`hdi_impl/vibrator_interface_impl.h:26`）持有；`VibratorIfService` 通过 VDI 间接持有 |
| 下游影响 | 每个 HAL 函数通过 `SendVibratorMsg(cmd, msg, reply)` 调用 `ioService->dispatcher->Dispatch`，进而触发 `drivers/hdf_core` 振动框架模型的 `VibratorOps`（`Start`/`Stop`/`SetParameter`/`StartEffect`） |
| 平级关联 | `g_effectmap` 为 `GetEffectInfo` 提供数据源，独立于函数表 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct VibratorInterface`（`interfaces/include/vibrator_if.h:50`） |
| 核心方法 | `StartOnce`（`vibrator_controller.c:207`）、`Start`（`vibrator_controller.c:238`）、`Stop`（`vibrator_controller.c:287`）、`EnableVibratorModulation`（`vibrator_controller.c:153`）、`GetVibratorInfo`（`vibrator_controller.c:88`）、`GetEffectInfo`（`vibrator_controller.c:275`）、`IsVibratorRunning`（`vibrator_controller.c:344`）、`PlayHapticPattern`/`GetHapticCapacity`/`GetHapticStartUpTime`（`vibrator_controller.c:324/330/336`） |

## HD 触觉数据包（HapticPaket / HapticEvent / CurvePoint）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | HD 触觉数据包（HapticPaket） |
| 实体定义 | HD 触觉反馈的高精度振动曲线数据单元，由多个 `HapticEvent` 组成，每个事件含 `CurvePoint[]` 描述时变强度与频率；v2_0 专属（`@since 4.1`） |
| 核心特征 | `HapticPaket.time`（投递时间）、`eventNum`（事件数）、`events[]`；`HapticEvent.type`（`EVENT_TYPE`：`CONTINUOUS=0`/`TRANSIENT=1`）、`time`、`duration`、`intensity`、`frequency`、`index`、`pointNum`、`points[]`；`CurvePoint.time/intensity/frequency` |
| 类型/分类 | 按事件类型分 `CONTINUOUS`（连续振动）与 `TRANSIENT`（瞬时振动） |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `VibratorIfService::PlayHapticPattern`（`vibrator_if_service.cpp:384`）：接收 v2_0 `HapticPaket` → 逐 event 转 `HapticEventVdi`（`event.type` 映射 `CONTINUOUS→VDI_CONTINUOUS`、`TRANSIENT→VDI_TRANSIENT`）→ 逐 point 转 `CurvePointVdi` → 调 `vibratorVdiImplV1_1_->PlayHapticPattern(deviceVibratorInfo, hapticPaketVdi)`。默认 VDI 实现仅 `HDF_LOGI` 返回 `HDF_SUCCESS`（`ivibrator_interface_vdi.h:195`） |
| 状态流转 | 无状态，每次调用独立投递；HAL `PlayHapticPattern`（`vibrator_controller.c:324`）当前 `(void)pkg; return HDF_SUCCESS`，未实际下发硬件 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | HAL 层 `PlayHapticPattern` 占位实现，未消费 `pkg`；`GetHapticCapacity` 占位返回 `HDF_SUCCESS` 不填 `hapticCapacity`；`GetHapticStartUpTime` 固定返回 `DEFAULT_START_UP_TIME=20` |
| 并发约束 | HAL 这三个方法不加 `priv->mutex`，是纯占位；VDI 默认实现仅日志 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | 上层（miscservices HD 触觉消费逻辑）通过 v2_0 proxy 调用 `PlayHapticPattern`；`PlayPatternBySessionId`/`PlayPackageBySession` 也以 `HapticPaket` 为载荷 |
| 下游影响 | 默认 VDI 实现不消费，需厂商 `libhdi_product_vibrator_impl.z.so` 实现实际下发 |
| 平级关联 | `HapticCapacity`（`vibrator_type.h:261`）描述电机是否支持 HD Haptic / 预设映射 / 延迟振动 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct HapticPaket`（`interfaces/include/vibrator_type.h:245`）；`struct HapticEvent`（`vibrator_type.h:219`）；`struct CurvePoint`（`vibrator_type.h:203`）；`struct HapticCapacity`（`vibrator_type.h:261`） |
| 核心方法 | `VibratorIfService::PlayHapticPattern`（`vibrator_if_service.cpp:384`）；`VibratorIfService::GetHapticCapacity`（`vibrator_if_service.cpp:432`）；`VibratorIfService::GetHapticStartUpTime`（`vibrator_if_service.cpp:458`）；HAL `PlayHapticPattern`/`GetHapticCapacity`/`GetHapticStartUpTime`（`vibrator_controller.c:324/330/336`） |

## 会话振动数据包（VibratorPackage / SessionId）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 会话振动数据包（VibratorPackage + SessionId） |
| 实体定义 | 与音频框架触觉同步的振动数据载体，v2_0 专属（`@since 6.0`）；`sessionId` 标识音频会话，`VibratorPackage` 含多个 `HapticPaket` pattern |
| 核心特征 | `VibratorPackage.patternNum`、`packageduration`、`patterns[]`；`sessionId`（`uint32_t`，由音频框架发送） |
| 类型/分类 | 会话级投递，与 `PlayPatternBySessionId`（单 pattern）和 `PlayPackageBySession`（多 pattern 包）两种 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `VibratorIfService::PlayPatternBySessionId`（`vibrator_if_service.cpp:612`）：转 `HapticPaketVdi` → `vibratorVdiImplV1_1_->PlayPatternBySessionId(deviceVibratorInfo, sessionId, hapticPaketVdi)`。`PlayPackageBySession`（`vibrator_if_service.cpp:661`）：逐 pattern 转 `HapticPaketVdi`，逐 event 映射 `EVENT_TYPE`→`EVENT_TYPEVdi`（未知类型 `VDI_UNKNOWN=-3` 并 `continue`），逐 point 转 `CurvePointVdi` → `vibratorVdiImplV1_1_->PlayPackageBySession(...)`。`StopVibrateBySessionId`（`vibrator_if_service.cpp:714`）：直接 `vibratorVdiImplV1_1_->StopVibrateBySessionId(deviceVibratorInfo, sessionId)` |
| 状态流转 | 无状态，每次调用独立；默认 VDI 仅日志返回 `HDF_SUCCESS`（`ivibrator_interface_vdi.h:317/326/334`） |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | 三方法始终走带 `DeviceVibratorInfo` 重载的 VDI（不检查 `GetVibratorProductMode()`，与基础振动方法不同）；默认 VDI 不实际下发，需厂商产品 VDI 实现 |
| 并发约束 | `PlayPackageBySession` 中未知 `event.type` 用 `VDI_UNKNOWN` 标记并 `continue`（`vibrator_if_service.cpp:681`），不中断后续 pattern 处理 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | 音频框架触觉同步模块通过 v2_0 proxy 发起，`sessionId` 由音频框架生成 |
| 下游影响 | 厂商产品 VDI（`libhdi_product_vibrator_impl.z.so`）需实现实际振动时序与音频对齐 |
| 平级关联 | `HapticPaket` 是 `VibratorPackage.patterns[]` 元素类型；`DeviceVibratorInfo` 是首参 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct VibratorPackage`（IDL `VibratorTypes.idl:237`）；`struct VibratorPackageVdi`（`ivibrator_interface_vdi.h:122`） |
| 核心方法 | `VibratorIfService::PlayPatternBySessionId`（`vibrator_if_service.cpp:612`）；`VibratorIfService::PlayPackageBySession`（`vibrator_if_service.cpp:661`）；`VibratorIfService::StopVibrateBySessionId`（`vibrator_if_service.cpp:714`） |

## 热插拔振动器信息（HdfVibratorPlugInfo / IVibratorPlugCallback）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 热插拔振动器信息（HdfVibratorPlugInfo） + 热插拔回调（IVibratorPlugCallback） |
| 实体定义 | v2_0 专属（`@since 5.1`）热插拔振动器设备插拔事件通知实体；`HdfVibratorPlugInfo` 描述设备插拔状态，`IVibratorPlugCallback` 是上层注册的回调接口 |
| 核心特征 | `HdfVibratorPlugInfo.deviceId`、`deviceName`(String)、`vibratorCnt`、`status`；`IVibratorPlugCallback.OnVibratorPlugEvent([in] struct HdfVibratorPlugInfo)` |
| 类型/分类 | 回调式事件实体，无状态持久化 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `VibratorIfService::RegVibratorPlugCallback`（`vibrator_if_service.cpp:574`）：检查 `GetVibratorProductMode()`，true 时 `vibratorVdiImplV1_1_->RegVibratorPlugCallback(callbackObj)`，false 时直接 `HDF_SUCCESS`。`UnRegVibratorPlugCallback`（`vibrator_if_service.cpp:593`）对称。事件上报由 VDI 实现侧通过 `OnVibratorPlugEvent` 回调触发 |
| 状态流转 | 注册态/未注册态；默认 VDI 不实际注册（`ivibrator_interface_vdi.h:306` 仅日志返回 `HDF_SUCCESS`） |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | 非 product mode 下注册/反注册均直接返回 `HDF_SUCCESS`（不报错但不生效）；product mode 下转交 VDI |
| 并发约束 | 由 VDI 实现侧保证回调线程安全 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | miscservices 或设备管理服务通过 v2_0 proxy 注册回调监听热插拔 |
| 下游影响 | 厂商产品 VDI 需实现实际热插拔检测与 `OnVibratorPlugEvent` 触发 |
| 平级关联 | `DeviceVibratorInfo` 描述设备/振动器寻址，`HdfVibratorPlugInfo` 描述设备插拔 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct HdfVibratorPlugInfo`（IDL `VibratorTypes.idl:295`）；`interface IVibratorPlugCallback`（IDL `IVibratorPlugCallback.idl:28`） |
| 核心方法 | `VibratorIfService::RegVibratorPlugCallback`（`vibrator_if_service.cpp:574`）；`VibratorIfService::UnRegVibratorPlugCallback`（`vibrator_if_service.cpp:593`） |

## 振动器能力信息（VibratorInfo / HdfVibratorInfo / HdfVibratorInfoVdi）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 振动器能力信息（VibratorInfo） |
| 实体定义 | 描述振动器是否支持强度/频率设置及其上下限，是 `EnableVibratorModulation` 参数校验依据；三处定义（C/VDI/IDL）字段数递增 |
| 核心特征 | C 头 `VibratorInfo`：6 字段（`isSupportIntensity`/`isSupportFrequency`/`intensityMaxValue`/`intensityMinValue`/`frequencyMaxValue`/`frequencyMinValue`）；VDI `HdfVibratorInfoVdi`：+4（`deviceId`/`vibratorId`/`position`/`isLocal`）；IDL `HdfVibratorInfo`：+1（`isSupportHdHaptic`） |
| 类型/分类 | 能力描述实体，值类型 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `GetVibratorInfo`（HAL `vibrator_controller.c:88`）：`OsalMutexLock` → `SendVibratorMsg(VIBRATOR_IO_GET_INFO)` → `ReadVibratorInfo`（校验 len + `memcpy_s` 到 `priv->vibratorInfoEntry`）→ 返回 `&priv->vibratorInfoEntry`。`VibratorInterfaceImpl::GetVibratorInfo`（`vibrator_interface_impl.cpp:103`）转 `HdfVibratorInfoVdi` push 到 vector。`VibratorIfService::GetVibratorInfo`（`vibrator_if_service.cpp:179`）转 `HdfVibratorInfo`，非 product mode 填默认 `deviceId=-1/vibratorId=1/position=0/isLocal=1` |
| 状态流转 | `vibratorInfoEntry` 初值未初始化（`VibratorDevice.initState=false` 时不读）；`GetVibratorInfo` 成功后被 `memcpy_s` 覆盖；后续 `ValidityJudgment` 读它 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `ReadVibratorInfo` 严格校验 `len == sizeof(struct VibratorInfo)`，不符返回 `HDF_FAILURE`；`ValidityJudgment` 据此判 `isSupportIntensity==0` 或越界返回 `VIBRATOR_NOT_INTENSITY=-2`，频率同理 |
| 并发约束 | `GetVibratorInfo` 写 `vibratorInfoEntry` 与 `EnableVibratorModulation`/`ValidityJudgment` 读 `vibratorInfoEntry` 都持 `priv->mutex`，避免 torn read（Fix FCT bug6） |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `EnableVibratorModulation` 依赖此信息校验参数；上层 miscservices 据此判断能力 |
| 下游影响 | ioctl `VIBRATOR_IO_GET_INFO` 由 `drivers/hdf_core` 振动框架模型回填，框架侧从 `VibratorDriverData.vibratorInfo`（`vibrator_driver.h:41`）取 |
| 平级关联 | `EffectInfo`（`vibrator_type.h:188`）描述预设效果能力，独立于 `VibratorInfo` |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct VibratorInfo`（`interfaces/include/vibrator_type.h:113`）；`struct HdfVibratorInfoVdi`（`ivibrator_interface_vdi.h:58`）；`struct HdfVibratorInfo`（IDL `VibratorTypes.idl:67`） |
| 核心方法 | `GetVibratorInfo`（`vibrator_controller.c:88`）；`ReadVibratorInfo`（`vibrator_controller.c:64`）；`ValidityJudgment`（`vibrator_controller.c:129`） |

## 厂商振动器驱动数据（Drv2605lDriverData / VibratorLinearDriverData）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 厂商振动器驱动数据（Drv2605lDriverData / VibratorLinearDriverData） |
| 实体定义 | chipset 层厂商驱动上下文，承载 `IDeviceIoService`、`HdfDeviceObject*`、配置数据（`VibratorCfgData*`）与并发锁；通过 `HDF_INIT` 注册为用户态 HDF 驱动 |
| 核心特征 | `Drv2605lDriverData`（`vibrator_drv2605l_driver.h:49`）：`ioService`、`device`、`root`、`drv2605lCfgData`、`i2cMutex`；`VibratorLinearDriverData`（`vibrator_linear_driver.h:14`）：`ioService`、`device`、`linearCfgData`（无独立 mutex，用全局 `g_linearVibratorRegMutex`） |
| 类型/分类 | 按 bus 类型分 I2C（drv2605l）与 GPIO（linear） |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `Bind*Driver`：`OsalMemCalloc` 分配 → 设置 `ioService.Dispatch` → `device->service = &ioService` → `OsalMutexInit(&g_*RegMutex)` → 全局指针赋值。`Init*Driver`：从 `device->property` 经 `GetVibratorBaseConfigData` 解析 HCS → `DetectDrv2605lDevice`（仅 drv2605l，读 chipId 寄存器比对）→ `InitDrv2605lChip`（仅 drv2605l，写 CONTROL3/FEEDBACK/RTPIN/LRARESON）→ `RegisterVibratorInfo` + `RegisterVibratorOps`（填 `VibratorOps` 函数表）。`Release*Driver`：持 reg mutex 跨 NULL-out 与 free |
| 状态流转 | 全局指针 `g_drv2605lDrvData`/`g_linearVibratorData`：NULL（未绑定）→ 非 NULL（Bind 后）→ NULL（Release 后）。ops 注册后由 `drivers/hdf_core` 框架持有，HAL ioctl 经框架调用 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | drv2605l `SetModulationParameter`：`intensity==0` 或 `frequency==0` 不写对应寄存器（用系统默认，`vibrator_drv2605l_driver.c:215/228`）；`INTENSITY_MAPPING_VALUE(value)=0xA8 + (value*(0xFF-0xA8))/100`、`FREQUENCY_MAPPING_VALUE(value)=1000000/(98*value)`。linear `StartEffectLinearVibrator` 不支持内置效果（`vibrator_linear_driver.c:68` 仅日志返回 `HDF_SUCCESS`） |
| 并发约束 | drv2605l：`g_drv2605lRegMutex` 守护全局指针读取与 `drvData->i2cMutex` 获取，顺序固定 reg→i2c；linear：`g_linearVibratorRegMutex` 守护全局指针读取与 cfgData 访问。`Release*` 持 reg mutex 跨 NULL-out 与 free |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `drivers/hdf_core/framework/model/misc/vibrator/driver` 提供 `RegisterVibratorOps`/`RegisterVibratorInfo`（`vibrator_driver.h:47/48`）与 `VibratorOps`（`vibrator_driver.h:18`）；HAL 经 ioctl 触发框架调用 ops |
| 下游影响 | drv2605l 通过 `I2cTransfer` 写 DRV2605L 寄存器（`DRV2605_REG_MODE`/`RTPIN`/`LRARESON`/`CONTROL3`/`FEEDBACK`）；linear 通过 `GpioWrite(GpioNum, HIGH/LOW)` 控制振动 |
| 平级关联 | `VibratorCfgData`（`vibrator_driver_type.h`）含 `vibratorBus`、`vibratorAttr`、`vibratorInfo`，两种驱动共用 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct Drv2605lDriverData`（`chipset/drv2605l/vibrator_drv2605l_driver.h:49`）；`struct VibratorLinearDriverData`（`chipset/linear/vibrator_linear_driver.h:14`）；`struct VibratorOps`（`drivers/hdf_core/framework/model/misc/vibrator/driver/include/vibrator_driver.h:18`） |
| 核心方法 | drv2605l：`SetModulationParameter`（`vibrator_drv2605l_driver.c:190`）、`StartModulationParameter`（`vibrator_drv2605l_driver.c:236`）、`StopModulationParameter`（`vibrator_drv2605l_driver.c:264`）、`ReadDrv2605l`/`WriteDrv2605l`（`vibrator_drv2605l_driver.c:63/101`）、`InitDrv2605lDriver`（`vibrator_drv2605l_driver.c:339`）、`ReleaseDrv2605lDriver`（`vibrator_drv2605l_driver.c:389`）；linear：`StartLinearVibrator`（`vibrator_linear_driver.c:34`）、`StopLinearVibrator`（`vibrator_linear_driver.c:72`）、`InitLinearVibratorDriver`（`vibrator_linear_driver.c:132`）、`ReleaseLinearVibratorDriver`（`vibrator_linear_driver.c:172`） |
