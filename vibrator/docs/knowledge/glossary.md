# 术语表

## 振动模式（VibratorMode / `enum VibratorMode`）
振动器工作模式，定义于 `interfaces/include/vibrator_type.h:69`，三个有效值加一个哨兵：`VIBRATOR_MODE_ONCE=0`（一次性振动）、`VIBRATOR_MODE_PRESET=1`（预设效果周期性振动）、`VIBRATOR_MODE_HDHAPTIC=2`（HD 触觉模式，v2_0 新增）、`VIBRATOR_MODE_BUTT`（哨兵）。HAL `Stop` 对 `HDHAPTIC` 返回 `HDF_ERR_NOT_SUPPORT`（`hal/src/vibrator_controller.c:292`）。与 `HdfVibratorMode`（IDL `VibratorTypes.idl:35`）和 `HdfVibratorModeVdi`（`ivibrator_interface_vdi.h:39`）一一对应，但分布在三处：本仓 C 头、IDL 生成 C++ 头、本仓 VDI 头。

## HD Haptic（HD 触觉反馈 / HDHAPTIC）
基于振动曲线的高精度触觉反馈能力，v2_0 专属（`@since 4.1`）。数据单元为 `HapticPaket`（`interfaces/include/vibrator_type.h:245`），包含若干 `HapticEvent`，每个事件含 `EVENT_TYPE`（`CONTINUOUS=0`/`TRANSIENT=1`）、`time`、`duration`、`intensity`、`frequency`、`index`、`pointNum`、`CurvePoint[]`。本仓 HAL 的 `PlayHapticPattern`/`GetHapticCapacity` 当前为占位实现（仅返回 `HDF_SUCCESS`），`GetHapticStartUpTime` 返回 `DEFAULT_START_UP_TIME=20`（`hal/src/vibrator_controller.c:324-342`）。

## 会话振动（Session 振动 / Session-based Vibration）
基于 `sessionId` 与音频框架触觉同步的振动控制，v2_0 专属（`@since 6.0`）。三个方法：`PlayPatternBySessionId`、`PlayPackageBySession`、`StopVibrateBySessionId`（`drivers/interface/vibrator/v2_0/IVibratorInterface.idl:304/319/333`）。`sessionId` 由音频框架发送；`VibratorPackage`（`VibratorTypes.idl:237`）含 `patternNum` + `packageduration` + `HapticPaket[]`。本仓 `VibratorIfService` 仅把 `HapticPaket` 逐字段转 `HapticPaketVdi` 后转调 VDI，默认 VDI 实现仅 `HDF_LOGI` 返回 `HDF_SUCCESS`（`ivibrator_interface_vdi.h:317`）。

## 热插拔振动器（Plug Callback / IVibratorPlugCallback）
振动器设备热插拔事件通知机制，v2_0 专属（`@since 5.1`）。`IVibratorPlugCallback.idl:28` 定义 `[callback] interface IVibratorPlugCallback` 含 `OnVibratorPlugEvent([in] struct HdfVibratorPlugInfo)`；`HdfVibratorPlugInfo`（`VibratorTypes.idl:295`）含 `deviceId`、`deviceName`、`vibratorCnt`、`status`。本仓 `VibratorIfService::RegVibratorPlugCallback`/`UnRegVibratorPlugCallback` 在非 product mode 下直接返回 `HDF_SUCCESS`（`vibrator_if_service.cpp:574/593`）。

## 复合效果（CompositeEffect / HdfCompositeEffect）
由时间基 `TimeEffect` 和原始基 `PrimitiveEffect` 组合的振动效果，`@since 3.2`。`interfaces/include/vibrator_type.h:174` `struct CompositeEffect { int32_t type; union Effect effects[]; }`，`type` 取 `EffectType` 枚举（`EFFECT_TYPE_TIME`/`EFFECT_TYPE_PRIMITIVE`/`EFFECT_TYPE_BUTT`，`vibrator_type.h:85`）。IDL 侧用 `union CompositeEffect` + `struct HdfCompositeEffect { int type; union CompositeEffect[] compositeEffects; }`（`VibratorTypes.idl:126/138`）；VDI 侧用 `HdfCompositeEffectVdi { int32_t type; std::vector<HdfEffectVdi> effects; }`（`ivibrator_interface_vdi.h:89`）。三者结构不同，`VibratorIfService::EnableCompositeEffect` 负责逐字段转换（`vibrator_if_service.cpp:295`）。

## 振动器信息（VibratorInfo / HdfVibratorInfo / HdfVibratorInfoVdi）
描述振动器强度/频率支持能力及范围。C 头 `VibratorInfo`（`vibrator_type.h:113`）含 `isSupportIntensity`、`isSupportFrequency`、`intensityMaxValue/MinValue`、`frequencyMaxValue/MinValue`；VDI `HdfVibratorInfoVdi`（`ivibrator_interface_vdi.h:58`）额外含 `deviceId`/`vibratorId`/`position`/`isLocal`；IDL `HdfVibratorInfo`（`VibratorTypes.idl:67`）再额外含 `isSupportHdHaptic`。三态在 `VibratorInterfaceImpl::GetVibratorInfo`（`vibrator_interface_impl.cpp:103`）与 `VibratorIfService::GetVibratorInfo`（`vibrator_if_service.cpp:179`）间逐字段转换；非 product mode 时 `deviceId=-1`、`vibratorId=1`、`position=0`、`isLocal=1`（`vibrator_if_service.cpp:27` `DEFAULT_*` 宏）。

## 设备振动器信息（DeviceVibratorInfo）
v2_0 设备感知参数，IDL `VibratorTypes.idl:26` 定义 `struct DeviceVibratorInfo { int deviceId; int vibratorId; }`，是大部分 v2_0 方法的首参。`deviceId` 默认 `-1`，`vibratorId` 按电机数量累加（IDL 注释）。本仓 `VibratorIfService` 把它传给带 `DeviceVibratorInfo` 重载的 VDI 方法（product mode 下），非 product mode 下丢弃（`vibrator_if_service.cpp:106` 分支）。

## VDI（Vibrator Interface VDI / IVibratorInterfaceVdi）
本仓定义的振动器内部接口抽象基类，`interfaces/v1_1/ivibrator_interface_vdi.h:146`。所有方法有默认实现（仅 `HDF_LOGI` 返回 `HDF_SUCCESS`）；`VibratorInterfaceImpl`（`hdi_impl/vibrator_interface_impl.h:26`）继承并覆写。`VdiWrapperVibrator`（`ivibrator_interface_vdi.h:342`）包装 `HdfVdiBase` + `IVibratorInterfaceVdi*`，通过 `HDF_VDI_INIT(g_vibratorVdi)` 注册；`hdi_service_2.0` 通过 `HdfLoadVdi(HDI_VIBRATOR_VDI_LIBNAME)` 加载，`moduleName="vibrator_service"`（`ivibrator_interface_vdi.h:282` 在 `hdi_impl` 中 `.moduleName = "vibrator_service"`）。区别于 HDI（跨进程 IDL 契约），VDI 是进程内加载的动态库接口。

## Product Mode（产品模式 / `GetVibratorProductMode()`）
`inline bool& GetVibratorProductMode()`（`ivibrator_interface_vdi.h:137`）返回静态 `bool isProductMode`。`VibratorIfService::GetVibratorVdiImpl`（`vibrator_if_service.cpp:52`）先尝试加载 `libhdi_product_vibrator_impl.z.so`，成功则 `GetVibratorProductMode()=true`，否则降级到 `libhdi_vibrator_impl.z.so` 并置 false。product mode 决定调用 VDI 哪个重载（带 `DeviceVibratorInfo` vs 原始签名）。

## 内置效果映射表（g_effectmap）
`hal/include/vibrator_controller.h:63` 静态全局数组 `struct Map g_effectmap[EFFECT_TYPE_MAX]`，9 条预置效果：`haptic.clock.timer`(2000ms)、`haptic.long_press.heavy/medium/light`(80ms)、`haptic.fail`(60ms)、`haptic.charging`(100ms)、`haptic.slide.light`(10ms)、`haptic.threshold`(42ms)、`haptic.default.effect`(issupport=false)。`GetEffectInfo`（`vibrator_controller.c:275`）按 `strcmp` 查表填 `EffectInfo{duration, isSupportEffect}`。修改影响系统默认振动行为（AGENTS.md 需确认事项）。

## VibratorIoCmd（HAL ioctl 命令）
`hal/include/vibrator_controller.h:40` `enum VibratorIoCmd`：`VIBRATOR_IO_START_ONCE=0`、`VIBRATOR_IO_START_EFFECT=1`、`VIBRATOR_IO_STOP=2`、`VIBRATOR_IO_GET_INFO=3`、`VIBRATOR_IO_ENABLE_MODULATION_PARAMETER=4`、`VIBRATOR_IO_IS_VIBRATOR_RUNNING=5`、`VIBRATOR_IO_END`。HAL `SendVibratorMsg`（`vibrator_controller.c:46`）通过 `priv->ioService->dispatcher->Dispatch(&priv->ioService->object, cmd, msg, reply)` 转发到 `drivers/hdf_core` 振动框架模型，与 `VibratorDrvIoCmd`（`vibrator_driver_type.h:54`）对齐。

## VibratorDevice（HAL 设备单例）
`hal/include/vibrator_controller.h:50` `struct VibratorDevice { bool initState; struct VibratorInfo vibratorInfoEntry; struct HdfIoService *ioService; struct OsalMutex mutex; }`。`GetVibratorDevicePriv`（`vibrator_controller.c:30`）返回静态局部变量单例。`NewVibratorInterfaceInstance`（`vibrator_controller.c:389`）惰性初始化：`OsalMutexInit` + 填 `VibratorInterface` 函数表 + `HdfIoServiceBind("hdf_misc_vibrator")`；`FreeVibratorInterfaceInstance`（`vibrator_controller.c:433`）对称释放。

## HDI 服务名（hdf_misc_vibrator / vibrator_service）
两个不同的服务名：
- `hdf_misc_vibrator`（`vibrator_controller.c:26` `#define VIBRATOR_SERVICE_NAME`）：HAL 层 `HdfIoServiceBind` 的目标服务，由 `drivers/hdf_core` 振动框架模型注册。
- `vibrator_service`（`vibrator_if_driver.cpp:106` `g_vibratorInterfaceDriverEntry.moduleName` + `vibrator_interface_impl.cpp:282` `g_vibratorVdi.base.moduleName`）：HDI service 与 VDI 的 `moduleName`，用于 HDF 驱动匹配。

## 特性开关（vibrator.gni / `drivers_peripheral_vibrator_feature_*`）
`vibrator.gni` 声明 4 个 `declare_args()`（默认值）：`community=true`、`lite_support_test=false`、`model=false`、`tv_flag=false`。`BUILD.gn:24` 仅在 `community` 为 true 时构建 `hdi_impl:libhdi_vibrator_impl`；`bundle.json:15` features 列表必须与之同步。`tv_flag` 是 TV 平台标志，`community` 默认 true（AGENTS.md 项目特定陷阱）。

## hilog_lite 依赖
`bundle.json:34` 声明 `hilog_lite` 作为额外组件依赖。`hal/BUILD.gn:42` 在 `ohos_lite` 分支下用 `hilog_lite:hilog_shared`；标准系统用 `hilog:libhilog`。本仓是 peripheral 侧唯一额外依赖 `hilog_lite` 的仓（其他通常只依赖 `hilog`）（AGENTS.md 项目特定陷阱）。

## HDF_LOG_TAG / LOG_DOMAIN
本仓日志统一标识：`HDF_LOG_TAG uhdf_vibrator_service`（C 源）或 `"uhdf_vibrator_service"`（C++ 源，`hdi_service_2.0/vibrator_if_service.cpp:21`）；`LOG_DOMAIN 0xD002516`（`utils/include/vibrator_uhdf_log.h:24`，覆盖 `hdf_log.h` 默认域）。chipset 侧另用 `HDF_LOG_TAG khdf_vibrator_driver`（`vibrator_drv2605l_driver.c:22`、`vibrator_linear_driver.c:20`），区分内核态/用户态驱动框架与外设驱动。

## 内核态/用户态分界
本仓全部代码为用户态（uhdf）：`hdi_service_2.0`/`hdi_impl`/`hal` 均编译为 `.z.so`；chipset 驱动 `HDF_INIT(g_drv2605lDriverEntry)` 也是用户态 HDF 驱动。真正内核态适配在 `drivers/hdf_core/adapter/khdf/`，本仓不涉及。`HdfIoServiceBind`/`I2cTransfer`/`GpioWrite` 是用户态平台 IO API。

## HdfVibratorModeVdi（VDI 模式枚举）
`ivibrator_interface_vdi.h:39` `enum HdfVibratorModeVdi { VDI_VIBRATOR_MODE_ONCE=0, VDI_VIBRATOR_MODE_PRESET=1, VDI_VIBRATOR_MODE_HDHAPTIC=2, VDI_VIBRATOR_MODE_BUTT }`。与本仓 C 头 `VibratorMode`（`vibrator_type.h:69`）和 IDL `HdfVibratorMode`（`VibratorTypes.idl:35`）一一对应但分布在三处。`VibratorIfService::Stop` 做 IDL→VDI 映射（`vibrator_if_service.cpp:148`），`VibratorInterfaceImpl::Stop` 做 VDI→C 映射（`vibrator_interface_impl.cpp:82`）。

## EVENT_TYPE / EVENT_TYPEVdi
HD 触觉事件类型，三处定义：C 头 `enum EVENT_TYPE { CONTINUOUS=0, TRANSIENT=1 }`（`vibrator_type.h:99`）；IDL `enum EVENT_TYPE { CONTINUOUS=0, TRANSIENT=1 }`（`VibratorTypes.idl:164`）；VDI `enum EVENT_TYPEVdi { VDI_CONTINUOUS=0, VDI_TRANSIENT=1, VDI_UNKNOWN=-3 }`（`ivibrator_interface_vdi.h:52`）。VDI 多了 `VDI_UNKNOWN=-3` 用于未知类型容错（`vibrator_if_service.cpp:629` `PlayPatternBySessionId` 中 `default: VDI_UNKNOWN`）。

## VibratorPackage（振动器数据包）
会话振动专用数据包，`@since 6.0`。IDL `VibratorTypes.idl:237` 定义 `struct VibratorPackage { int patternNum; int packageduration; struct HapticPaket[] patterns; }`；VDI 侧 `VibratorPackageVdi { int32_t patternNum; int32_t packageduration; std::vector<HapticPaketVdi> patterns; }`（`ivibrator_interface_vdi.h:122`）。`VibratorIfService::PlayPackageBySession`（`vibrator_if_service.cpp:661`）逐 pattern/event/point 转换后转调 VDI。

## HdfWaveInformation（波形信息）
v1_3 引入（`@since 5.0`，`@version 1.3`）的波形查询结果，IDL `VibratorTypes.idl:274` 含 `vibratorId`、`waveId`、`intensity`(float)、`frequency`(float)、`duration`、`reserved`。`VibratorIfService::GetAllWaveInfo`（`vibrator_if_service.cpp:502`）按 product mode 分支调用 VDI 带签名或带 `vibratorId` 重载。
