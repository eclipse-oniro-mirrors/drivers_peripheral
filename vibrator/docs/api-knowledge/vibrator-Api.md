# vibrator API实体知识

按API组组织，每组一张五维表：**接口定义、语义与场景、规格与约束、知识关联、代码与符号**。路径相对仓根；涉及的运行机制细节见兄弟目录 knowledge/（本仓暂无 knowledge 体系），本页聚焦"对外契约"。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09
>
> API分组与总览见 [api-inventory.md](api-inventory.md)；只摘录本模块**对外承诺**的方法，内部辅助函数不入本页。

## Public C API（VibratorInterface）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/include/vibrator_if.h` + `interfaces/include/vibrator_type.h`（`hal:hdi_vibrator`，产物 `libhdi_vibrator.z.so`） |
| 关键方法 | `int32_t (*StartOnce)(uint32_t duration)` 单次定时振动；`int32_t (*Start)(const char *effectType)` 按内置效果名周期振动；`int32_t (*Stop)(enum VibratorMode mode)` 停止指定模式振动；`int32_t (*GetVibratorInfo)(struct VibratorInfo **vibratorInfo)` 取强度/频率支持范围；`int32_t (*EnableVibratorModulation)(uint32_t duration, uint16_t intensity, int16_t frequency)` 带强度/频率调制的振动；`int32_t (*EnableCompositeEffect)(struct CompositeEffect *effect)` 复合效果（时间基/原始基）；`int32_t (*GetEffectInfo)(const char *effectType, struct EffectInfo *effectInfo)` 查效果时长与支持；`int32_t (*IsVibratorRunning)(bool *state)` 查当前是否在振；`int32_t (*PlayHapticPattern)(struct HapticPaket *pkg)` HD 触觉数据包下发；`int32_t (*GetHapticCapacity)(struct HapticCapacity *hapticCapacity)` 取电机 HD 触觉能力；`int32_t (*GetHapticStartUpTime)(int32_t mode, int32_t *startUpTime)` 取电机启动时延。外部入口函数 `const struct VibratorInterface *NewVibratorInterfaceInstance(void)` 取实例、`int32_t FreeVibratorInterfaceInstance(void)` 释放。 |
| 数据类型 | `enum VibratorMode`（`VIBRATOR_MODE_ONCE=0`/`PRESET=1`/`HDHAPTIC=2`/`BUTT`）；`enum VibratorStatus`（`VIBRATOR_SUCCESS=0`/`NOT_PERIOD=-1`/`NOT_INTENSITY=-2`/`NOT_FREQUENCY=-3`）；`enum EffectType`（`EFFECT_TYPE_TIME`/`PRIMITIVE`/`BUTT`）；`enum EVENT_TYPE`（`CONTINUOUS=0`/`TRANSIENT=1`）；`struct VibratorInfo`（isSupportIntensity/isSupportFrequency/intensityMaxValue/intensityMinValue/frequencyMaxValue/frequencyMinValue）；`struct TimeEffect`/`PrimitiveEffect`/`union Effect`/`struct CompositeEffect`；`struct EffectInfo`（duration/isSupportEffect）；`struct CurvePoint`/`struct HapticEvent`/`struct HapticPaket`/`struct HapticCapacity` |
| 获取方式 | 调用 `NewVibratorInterfaceInstance()` 取进程级单例（`hal/src/vibrator_controller.c` 内 `static struct VibratorInterface vibratorDevInstance` + `static struct VibratorDevice`，懒初始化，`pthread_mutex_t g_instanceMutex` 保护初始化）；用完调 `FreeVibratorInterfaceInstance()` 释放 `HdfIoServiceBind` 句柄 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 对进程内消费者提供振动控制能力。内部通过 `HdfIoServiceBind("hdf_misc_vibrator")` 取内核 ioService，再 dispatch ioctl 命令到内核侧振动驱动。返回值为"本次 dispatch 是否成功"（同步），不保证振动已完成——`StartOnce` 返回后振动由内核定时器维持，`duration` 到期前调 `Stop` 才提前停止 |
| 典型调用流程 | `NewVibratorInterfaceInstance()` →（懒初始化：填函数表 + `OsalMutexInit` + `HdfIoServiceBind`）→ 调 `StartOnce`/`Start`/`EnableVibratorModulation`（`OsalMutexLock` → `HdfSbufObtain` → 写参 → `SendVibratorMsg` dispatch ioctl → `HdfSbufRecycle` → `OsalMutexUnlock`）→ `Stop` → `FreeVibratorInterfaceInstance()` |
| 前置条件 | 内核侧 `hdf_misc_vibrator` 驱动已加载（`HdfIoServiceBind` 返回非 NULL）；调 `EnableVibratorModulation` 前需先 `GetVibratorInfo` 获取支持范围（HAL 在 `ValidityJudgment` 中校验 `isSupportIntensity`/`isSupportFrequency` 标志与 min/max 区间） |
| 后置状态 | `StartOnce`/`Start` 成功后内核侧驱动开始振动，振动期间可被同模式或不同模式 `Stop` 中断；`Stop` 成功后停止；`FreeVibratorInterfaceInstance` 释放 ioService 句柄并销毁 mutex，再次 `NewVibratorInterfaceInstance` 可重新初始化。`EnableVibratorModulation` 校验失败（`VIBRATOR_NOT_PERIOD`/`NOT_INTENSITY`/`NOT_FREQUENCY`）不改硬件状态 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无 `ohos.permission.*` 声明（进程内 C API，权限由上层 HDI 调用方在 IPC 入口校验）。`Stop` 拒绝 `VIBRATOR_MODE_HDHAPTIC`（返回 `HDF_ERR_NOT_SUPPORT`），仅 `ONCE`/`PRESET` 可停 |
| 错误码 | 业务码定义在 `interfaces/include/vibrator_type.h` 的 `enum VibratorStatus`：`VIBRATOR_NOT_PERIOD=-1`（`duration==0`）、`VIBRATOR_NOT_INTENSITY=-2`（`isSupportIntensity==0` 或超 min/max）、`VIBRATOR_NOT_FREQUENCY=-3`（`isSupportFrequency==0` 或超 min/max）。通用 HDF 码：`HDF_SUCCESS=0`、`HDF_FAILURE`、`HDF_ERR_INVALID_PARAM`（`Start` effect==NULL、`Stop` mode 越界）、`HDF_ERR_NOT_SUPPORT`（`Stop` HDHAPTIC 模式）。注意：`EnableVibratorModulation` 返回 `VIBRATOR_NOT_*` 为非零负值，调用方不得当作 `HDF_*` 通用码处理 |
| 线程与并发 | 进程级单例；`NewVibratorInterfaceInstance`/`FreeVibratorInterfaceInstance` 由 `pthread_mutex_t g_instanceMutex`（`PTHREAD_MUTEX_INITIALIZER` 静态初始化）序列化懒初始化与释放；运行时每个操作（`StartOnce`/`Start`/`Stop`/`EnableVibratorModulation`/`GetVibratorInfo`/`IsVibratorRunning`）各自 `OsalMutexLock(&priv->mutex)` → 操作 → `OsalMutexUnlock`，串行化对 `ioService->dispatcher->Dispatch` 与 `vibratorInfoEntry` 的访问。`EnableVibratorModulation` 在 `ValidityJudgment` 前即持锁（修复 FCT bug6：原实现锁在校验后，存在 `vibratorInfoEntry` 6 字段撕裂读窗口） |
| 容量与配额 | `duration` 单位毫秒，无硬上限（HAL 内核侧按定时器实现）；`effectType` 推荐最大 64 字节（`vibrator_if.h` 注释声明，HAL `Start` 仅以 NULL 校验，不校验长度）；内置效果表 `EFFECT_TYPE_MAX = 9` 条 |
| 稳定性等级 | 自由演进（本仓 inner_kits，可随版本变更签名/语义；但 versionscript 导出符号 `NewVibratorInterfaceInstance`/`FreeVibratorInterfaceInstance` 为 ABI 边界冻结）。变更约束详见 [api-conventions.md](api-conventions.md) |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | HDF 框架 `HdfIoServiceBind`/`HdfSbuf*`/`OsalMutex*`（`hdf_core:libhdf_utils`）；内核侧 `hdf_misc_vibrator` 驱动（不在本仓，接收 ioctl 命令并驱动 chipset） |
| 下游影响 | 被 `hdi_impl/vibrator_interface_impl.cpp`（默认 VDI 实现）调用，每个 VDI 方法经 `NewVibratorInterfaceInstance` 取实例后转发；间接被 HDI 服务链（`VibratorIfService` → VDI → 本 API → HAL → 内核）作为最末 C 桥接 |
| 平级关联 | HDI Service v2.0（`VibratorIfService`）是上层 IPC 入口，本组是其经 VDI 最终落到 C 层的实现桥；`GetHapticStartUpTime` 在 HAL 中固定返回 `DEFAULT_START_UP_TIME=20`（硬编码，非真实查询） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/include/vibrator_if.h`（`struct VibratorInterface` 函数指针表 + `NewVibratorInterfaceInstance`/`FreeVibratorInterfaceInstance`）、`interfaces/include/vibrator_type.h`（全部数据类型与 `enum VibratorStatus`） |
| 实现入口 | `hal/src/vibrator_controller.c`（`NewVibratorInterfaceInstance`/`FreeVibratorInterfaceInstance`/`StartOnce`/`Start`/`Stop`/`GetVibratorInfo`/`EnableVibratorModulation`/`GetEffectInfo`/`IsVibratorRunning`/`PlayHapticPattern`/`GetHapticCapacity`/`GetHapticStartUpTime` + `SendVibratorMsg`/`ReadVibratorInfo`/`ValidityJudgment`/`GetVibratorDevicePriv`）；`hal/include/vibrator_controller.h`（`enum VibratorIoCmd` ioctl 命令、`struct VibratorDevice`、`struct Map g_effectmap[EFFECT_TYPE_MAX]` 内置效果表） |
| IPC接口码/协议 | 无 IPC（进程内 C API）。与内核侧驱动协议为 ioctl 命令 `VIBRATOR_IO_START_ONCE=0`/`START_EFFECT=1`/`STOP=2`/`GET_INFO=3`/`ENABLE_MODULATION_PARAMETER=4`/`IS_VIBRATOR_RUNNING=5`（定义于 `hal/include/vibrator_controller.h`），sbuf 载荷（duration=uint32 / effectType=string / mode=int32 / duration+intensity+frequency / reply=VibratorInfo buffer 或 int32 state） |
| 测试参考 | `test/unittest/common/hdf_vibrator_test.cpp`（C API 用法范例）、`test/fuzztest/vibratorstartonce_fuzzer/`（`StartOnce` 用法）、`test/fuzztest/vibratorstart_fuzzer/`、`test/fuzztest/vibratorstop_fuzzer/`、`test/fuzztest/vibrator_fuzzer/`（综合） |

## HDI Service v2.0（VibratorIfService）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | 实现头 `hdi_service_2.0/vibrator_if_service.h`（实现跨仓 `drivers/interface/vibrator/v2_0/IVibratorInterface.idl` 生成的 `V2_0::IVibratorInterface` 抽象基类）；库 `hdi_service_2.0:libvibrator_interface_service_2.0`（service 实现）+ `hdi_service_2.0:libvibrator_driver`（HDF driver entry，`shlib_type = "hdi"`） |
| 关键方法 | `StartOnce(DeviceVibratorInfo, uint32_t duration)`、`Start(DeviceVibratorInfo, String effectType)`、`Stop(DeviceVibratorInfo, HdfVibratorMode mode)`、`GetVibratorInfo(vector<HdfVibratorInfo>&)`、`GetDeviceVibratorInfo(DeviceVibratorInfo, vector<HdfVibratorInfo>&)`、`GetVibratorIdSingle(DeviceVibratorInfo, vector<HdfVibratorInfo>&)`、`EnableVibratorModulation(DeviceVibratorInfo, uint32_t duration, uint16_t intensity, int16_t frequency)`、`EnableCompositeEffect(DeviceVibratorInfo, HdfCompositeEffect)`、`GetEffectInfo(DeviceVibratorInfo, String, HdfEffectInfo&)`、`IsVibratorRunning(DeviceVibratorInfo, bool&)`、`PlayHapticPattern(DeviceVibratorInfo, HapticPaket)`、`GetHapticCapacity(DeviceVibratorInfo, HapticCapacity&)`、`GetHapticStartUpTime(DeviceVibratorInfo, int32_t mode, int32_t&)`、`StartByIntensity(DeviceVibratorInfo, String, uint16_t intensity)`、`GetAllWaveInfo(DeviceVibratorInfo, vector<HdfWaveInformation>&)`、`RegVibratorPlugCallback(sptr<IVibratorPlugCallback>)`、`UnRegVibratorPlugCallback(sptr<IVibratorPlugCallback>)`、`PlayPatternBySessionId(DeviceVibratorInfo, uint32_t sessionId, HapticPaket)`、`PlayPackageBySession(DeviceVibratorInfo, uint32_t sessionId, VibratorPackage)`、`StopVibrateBySessionId(DeviceVibratorInfo, uint32_t sessionId)`。工厂 `extern "C" IVibratorInterface *VibratorInterfaceImplGetInstance(void)`（versionscript 导出） |
| 数据类型 | 跨仓 `V2_0::DeviceVibratorInfo`（deviceId/vibratorId，默认 `{-1, 1}`）、`HdfVibratorMode`、`HdfEffectType`、`HdfVibratorInfo`、`HdfCompositeEffect`、`HdfEffectInfo`、`HapticPaket`/`HapticEvent`/`CurvePoint`/`EVENT_TYPE`、`HapticCapacity`、`VibratorPackage`、`HdfWaveInformation`、`IVibratorPlugCallback`（热插拔回调接口） |
| 获取方式 | HDF driver entry `hdi_service_2.0/vibrator_if_driver.cpp` 中 `HdfVibratorInterfaceDriverBind` 调 `IVibratorInterface::Get(true)` 取 `VibratorIfService` 实例 → 经 `ObjectCollector::GetOrNewObject` 包成 stub → 上层 proxy 通过 `IVibratorInterface::Get()` 跨进程取代理 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 上层 miscservices/音频框架经 proxy 跨进程调用本服务。本服务是"协议转换层"：将 `V2_0` 类型序列化载荷翻译为 `V1_1::IVibratorInterfaceVdi` 调用（`HapticPaket`→`HapticPaketVdi`、`HdfVibratorMode`→`HdfVibratorModeVdi` 等），再由 VDI 实现落到 HAL/芯片。返回值是"VDI 调用是否成功"（同步返回，不保证振动完成）。`RegVibratorPlugCallback`/`UnRegVibratorPlugCallback`/`PlayPatternBySessionId`/`PlayPackageBySession`/`StopVibrateBySessionId` 仅在 product 模式下转发，非 product 模式直接返回 `HDF_SUCCESS`（noop） |
| 典型调用流程 | 上层 `IVibratorInterface::Get()` → proxy 封包 IPC → `vibrator_if_driver.cpp` `VibratorInterfaceDriverDispatch` 解 sbuf 为 `MessageParcel` → `stub->SendRequest` → stub 分发到 `VibratorIfService` 对应 override →（构造构造 `GetVibratorProductMode()` 分支）→ 调 `vibratorVdiImplV1_1_->Xxx(deviceVibratorInfo, ...)` 或 `vibratorVdiImplV1_1_->Xxx(...)` → VDI 实现 → HAL → 内核 |
| 前置条件 | 构造时 `GetVibratorVdiImpl()` 必须成功（先尝试 `HdfLoadVdi("libhdi_product_vibrator_impl.z.so")`，失败则 `HdfLoadVdi("libhdi_vibrator_impl.z.so")`）；VDI 版本必须为 1（`HdfGetVdiVersion` 校验）；`Init()` 调 `vibratorVdiImplV1_1_->Init()` 必须成功，否则 `VibratorInterfaceImplGetInstance` 删除实例并返回 NULL |
| 后置状态 | 每个方法用 `StartTrace(HITRACE_TAG_HDF, ...)`/`FinishTrace(HITRACE_TAG_HDF)` 包裹（hitrace 打点）；失败路径仅记 `HDF_LOGE`，不改服务侧状态（无副作用残留）。析构 `~VibratorIfService` 调 `HdfCloseVdi(vdi_)` 释放 VDI 句柄 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无本仓侧权限声明（IPC 入口权限由 HDF 框架/token 机制在上层校验，本仓不显式校验 AccessToken） |
| 错误码 | 透传 VDI 实现返回的 `HDF_*` 码；`Stop` 对 `HdfVibratorMode` 做枚举校验，未知值返回 `HDF_FAILURE`；`PlayPatternBySessionId`/`PlayPackageBySession` 遇未知 `EVENT_TYPE` 跳过该事件（`VDI_UNKNOWN`）并 `continue`，不中断整包 |
| 线程与并发 | 服务实例由 `ObjectCollector` 管理，多线程 proxy 可并发进入；本类无成员锁，依赖 VDI 实现自身的线程安全（默认 VDI 经 HAL `OsalMutex` 保证；产品 VDI 由厂商保证）。`GetVibratorProductMode()` 返回 `static bool`，构造时一次性设定后只读 |
| 容量与配额 | 默认 `DeviceVibratorInfo` 在非 product 模式下使用 `DEFAULT_DEVICE_ID=-1`/`DEFAULT_VIBRATOR_ID=1`/`DEFAULT_POSITION=0`/`DEFAULT_IS_LOCAL=1`（硬编码于 `vibrator_if_service.cpp` 顶部宏） |
| 稳定性等级 | HDI版本化（IDL 在跨仓 `drivers/interface/vibrator/v2_0/`，方法签名/类型顺序为 ABI 契约，不得删改重排，新增走 HDI 评审追加）。`v2_0` 是当前唯一活跃版本，整合 v1_0-v1_3 全部能力 + HD Haptic/Session/热插拔；legacy `hdi_service/`（v1.3）不在活跃构建。详见 [api-conventions.md](api-conventions.md) |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | 跨仓 `drivers_interface_vibrator:libvibrator_stub_2.0`（stub 基类）、`hdf_core:libhdf_host`/`libhdf_utils`/`libhdf_ipc_adapter`/`libhdi`、`ipc:ipc_single`、`hitrace:hitrace_meter`、`hilog:libhilog` |
| 下游影响 | 所有调用最终经 `vibratorVdiImplV1_1_`（`IVibratorInterfaceVdi`）落到默认 VDI 或产品 VDI；Session 振动方法（`PlayPatternBySessionId` 等）需与音频框架触觉同步时序对齐（`sessionId` 由音频框架下发） |
| 平级关联 | VDI Interface（`IVibratorInterfaceVdi`）是其下游协议转换目标；Public C API（`VibratorInterface`）是默认 VDI 实现的最末 C 桥。与 legacy `hdi_service/`（v1.3）并存但互斥（构建期二选一，仅 v2.0 活跃） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `hdi_service_2.0/vibrator_if_service.h`（`class VibratorIfService : public V2_0::IVibratorInterface`）；IDL 契约在跨仓 `drivers/interface/vibrator/v2_0/IVibratorInterface.idl` + `VibratorTypes.idl` + `IVibratorPlugCallback.idl`（本仓不维护） |
| 实现入口 | `hdi_service_2.0/vibrator_if_service.cpp`（全部 override 方法 + `GetVibratorVdiImpl` + `Init` + `VibratorInterfaceImplGetInstance`）；`hdi_service_2.0/vibrator_if_driver.cpp`（`HdfVibratorInterfaceDriverBind`/`Init`/`Release` + `g_vibratorInterfaceDriverEntry`，`moduleName = "vibrator_service"`，`HDF_INIT`） |
| IPC接口码/协议 | HDI IPC 接口码由 `hdi-gen` 从 IDL 生成（在跨仓 `libvibrator_stub_2.0` 中，本仓无 `*_ipc_interface_code.h`）；dispatch 入口 `VibratorInterfaceDriverDispatch` 转 `MessageParcel` |
| 测试参考 | `test/unittest/hdi/hdi_unittest_vibrator_test.cpp`（`V2_0::IVibratorInterface::Get()` + 各方法用法范例，含 `StartOnce({0,0}, g_duration)`、`Start({0,0}, "haptic.pattern.type1")`）；`test/fuzztest/vibratorplayhapticpattern_fuzzer/`、`test/fuzztest/vibratorplaypatternbysessionid_fuzzer/`、`test/fuzztest/vibratorplaypackagebysession_fuzzer/`、`test/fuzztest/stopvibratebysessionid_fuzzer/`、`test/fuzztest/vibratorstartbyintensity_fuzzer/`、`test/fuzztest/vibratorgethapticcapacity_fuzzer/`、`test/fuzztest/vibratorgethapticstartuptime_fuzzer/` |

## VDI Interface（IVibratorInterfaceVdi）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/v1_1/ivibrator_interface_vdi.h`（+ 空占位 `interfaces/v1_1/ivibrator_type_vdi.h`）；默认实现库 `hdi_impl:libhdi_vibrator_impl`（产物 `libhdi_vibrator_impl.z.so`）；产品实现库 `libhdi_product_vibrator_impl.z.so`（不在本仓） |
| 关键方法 | 抽象类 `IVibratorInterfaceVdi` 全部方法带默认 no-op 实现（返回 `HDF_SUCCESS` 并打 `only in Hdi return` 日志）：`Init`、`StartOnce(uint32_t)`、`Start(string)`、`Stop(HdfVibratorModeVdi)`、`GetVibratorInfo(vector<HdfVibratorInfoVdi>&)`、`GetDeviceVibratorInfo(vector<...>&)`、`EnableVibratorModulation(uint32_t, uint16_t, int16_t)`、`EnableCompositeEffect(HdfCompositeEffectVdi)`、`GetEffectInfo(string, HdfEffectInfoVdi&)`、`IsVibratorRunning(bool&)`、`PlayHapticPattern(HapticPaketVdi)`、`GetHapticCapacity(HapticCapacityVdi&)`、`GetHapticStartUpTime(int32_t, int32_t&)`、`StartByIntensity(string, uint16_t)`、`GetAllWaveInfo(int32_t, vector<HdfWaveInformation>&)`。V2_0 重载（带 `DeviceVibratorInfo` 首参）：`StartOnce`、`Start`、`Stop`、`GetVibratorIdSingle`、`EnableVibratorModulation`、`EnableCompositeEffect`、`GetEffectInfo`、`IsVibratorRunning`、`PlayHapticPattern`、`GetHapticCapacity`、`GetHapticStartUpTime`、`StartByIntensity`、`GetAllWaveInfo`、`GetDeviceVibratorInfo`。热插拔：`RegVibratorPlugCallback`、`UnRegVibratorPlugCallback`。Session：`PlayPatternBySessionId`、`PlayPackageBySession`、`StopVibrateBySessionId` |
| 数据类型 | `enum HdfVibratorStatusVdi`/`HdfVibratorModeVdi`/`HdfEffectTypeVdi`/`EVENT_TYPEVdi`（`VDI_CONTINUOUS=0`/`VDI_TRANSIENT=1`/`VDI_UNKNOWN=-3`）；`struct HdfVibratorInfoVdi`（在 `VibratorInfo` 基础上加 `deviceId`/`vibratorId`/`position`/`isLocal`）；`HdfTimeEffectVdi`/`HdfPrimitiveEffectVdi`/`HdfEffectVdi`/`HdfCompositeEffectVdi`/`HdfEffectInfoVdi`/`CurvePointVdi`/`HapticEventVdi`/`HapticPaketVdi`/`VibratorPackageVdi`/`HapticCapacityVdi`；`struct VdiWrapperVibrator`（`struct HdfVdiBase base` + `IVibratorInterfaceVdi *vibratorModule`）；宏 `HDI_VIBRATOR_VDI_LIBNAME "libhdi_vibrator_impl.z.so"`、`HDI_VIBRATOR_PRODUCT_VDI_LIBNAME "libhdi_product_vibrator_impl.z.so"`；`inline bool& GetVibratorProductMode()` 进程级 product 模式标志 |
| 获取方式 | HDI 服务 `VibratorIfService::GetVibratorVdiImpl` 调 `HdfLoadVdi(HDI_VIBRATOR_PRODUCT_VDI_LIBNAME)`，成功则置 `GetVibratorProductMode()=true`；失败回退 `HdfLoadVdi(HDI_VIBRATOR_VDI_LIBNAME)` 置 false；`HdfGetVdiVersion` 校验为 1 后从 `VdiWrapperVibrator*` 取 `vibratorModule` |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 厂商振动实现抽象层。默认实现（本仓 `hdi_impl`）通过 `NewVibratorInterfaceInstance` 转发到 HAL C API；产品厂商可提供 `libhdi_product_vibrator_impl.z.so` 替换全部行为。所有方法默认 no-op 返回成功，意味着"未实现即视为无操作成功"——厂商必须显式 override 需要真实行为的方法，否则调用静默无效 |
| 典型调用流程 | `VibratorIfService` 构造 → `HdfLoadVdi` → `HdfGetVdiVersion` 校验 → 取 `vibratorModule` → `Init()` → 各方法按 product 模式分支调带 `DeviceVibratorInfo` 重载或基础重载 |
| 前置条件 | VDI so 文件存在且 `moduleVersion == 1`；`VdiWrapperVibrator::vibratorModule` 在 `CreateVdiInstance` 回调中被 `new` 出（默认 `VibratorInterfaceImpl`）；`Init()` 必须先调 |
| 后置状态 | 默认实现 `VibratorInterfaceImpl` 的 `EnableCompositeEffect`/`PlayHapticPattern`/`GetHapticCapacity`/`GetHapticStartUpTime` 直接返回 `HDF_SUCCESS` 不做真实操作（待产品厂商实现）；`Stop` 做 `HdfVibratorModeVdi`→`VibratorMode` 枚举映射后转发；`StartByIntensity` 当 `intensity==0` 时直接返回成功（`VIBRATOR_INTENSITY_STOP=0`） |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无（进程内 C++ 抽象，权限在 HDI IPC 入口） |
| 错误码 | 默认实现透传 HAL 返回的 `HDF_*` 与 `VIBRATOR_*` 码；`Stop` 遇未知 mode 返回 `HDF_FAILURE`；`GetVibratorInfo` 在 HAL 返回 `tmp==nullptr` 时返回 `HDF_FAILURE` |
| 线程与并发 | VDI 实例由 `HdfVdiObject` 持有，服务进程内单例；线程安全由实现负责（默认实现依赖 HAL 的 `OsalMutex`） |
| 容量与配额 | 无额外配额（透传 HAL 限制） |
| 稳定性等级 | 自由演进（本仓抽象类，方法集可追加但需评估产品 VDI 兼容；V2_0 重载方法集为 v2.0 新增，产品 VDI 需同步实现）。详见 [api-conventions.md](api-conventions.md) |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `hdf_load_vdi.h`（`HdfLoadVdi`/`HdfCloseVdi`/`HdfGetVdiVersion`）、跨仓 `drivers/interface/vibrator/v2_0/IVibratorInterface.idl` 生成的 `IVibratorInterface`/`DeviceVibratorInfo`/`IVibratorPlugCallback`/`HdfWaveInformation` 类型 |
| 下游影响 | 默认实现（`hdi_impl`）通过 `NewVibratorInterfaceInstance` 调 Public C API；产品实现可完全替换为厂商硬件调用 |
| 平级关联 | HDI Service v2.0 是其上游调用方；Public C API 是默认实现的最末桥；`HDF_VDI_INIT(g_vibratorVdi)` 注册 VDI 入口（`CreateLightVdiInstance`/`DestoryLightVdiInstance`，注意函数名沿用历史命名 `Light`，实际为 vibrator） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/v1_1/ivibrator_interface_vdi.h`（`class IVibratorInterfaceVdi` + `struct VdiWrapperVibrator` + 全部 Vdi 数据类型 + 两个 LIBNAME 宏） |
| 实现入口 | 默认实现：`hdi_impl/vibrator_interface_impl.h`（`class VibratorInterfaceImpl : public IVibratorInterfaceVdi`）+ `hdi_impl/vibrator_interface_impl.cpp`（全部 override + `CreateLightVdiInstance`/`DestoryLightVdiInstance` + `static struct VdiWrapperVibrator g_vibratorVdi` + `HDF_VDI_INIT(g_vibratorVdi)`，`moduleName = "vibrator_service"`，`moduleVersion = 1`）；产品实现：不在本仓（`libhdi_product_vibrator_impl.z.so`） |
| IPC接口码/协议 | 无 IPC（进程内 VDI 动态库加载，`HdfVdiBase` 框架协议） |
| 测试参考 | `test/unittest/hdi/vibrator_impl_test.cpp`（VDI 实现用法范例） |

## Chipset Drivers（HDF 振动器驱动适配）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `chipset/drv2605l/vibrator_drv2605l_driver.h`（TI DRV2605L，I2C）、`chipset/linear/vibrator_linear_driver.h`（通用线性 LRA，GPIO）；外部框架头 `vibrator_driver.h`/`vibrator_parser.h`/`vibrator_driver_type.h`（不在本仓，来自 HDF 振动框架）；本仓无独立 BUILD.gn（芯片驱动由产品厂商按需集成到内核侧 `hdf_misc_vibrator` 驱动） |
| 关键方法 | DRV2605L：`InitDrv2605lDriver`（注册 `VibratorOps`：`SetParameter=SetModulationParameter`/`Start=StartModulationParameter`/`Stop=StopModulationParameter`/`StartEffect=NULL`）+ `DetectDrv2605lDevice`（I2C 读 chipId 校验）+ `InitDrv2605lChip`（写 CONTROL3/FEEDBACK/RTPIN/LRARESON 寄存器）；Linear：`InitLinearVibratorDriver`（注册 `VibratorOps`：`Start=StartLinearVibrator`/`StartEffect=StartEffectLinearVibrator`/`Stop=StopLinearVibrator`/`SetParameter=NULL`）+ `GpioSetDir`/`GpioWrite`。两者均实现 `HdfDriverEntry`（`Bind`/`Init`/`Release`） |
| 数据类型 | DRV2605L：`struct Drv2605lDriverData`（`IDeviceIoService` + `HdfDeviceObject*` + `DeviceResourceNode*` + `VibratorCfgData*` + `OsalMutex i2cMutex`）、`enum Drv2605lConfigValueIndex`、寄存器宏（`DRV2605_REG_MODE`/`CONTROL3`/`FEEDBACK`/`RTPIN`/`LRARESON`）；Linear：`struct VibratorLinearDriverData`（`IDeviceIoService` + `HdfDeviceObject*` + `VibratorCfgData*`） |
| 获取方式 | HDF 框架按 `struct HdfDriverEntry::moduleName` 加载：DRV2605L `"HDF_DRV2605L_VIBRATOR"`、Linear `"HDF_LINEAR_VIBRATOR"`；通过 `HDF_INIT(g_xxxDriverEntry)` 注册 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 芯片侧驱动适配，实现外部 `VibratorOps` 接口（`SetParameter`/`Start`/`Stop`/`StartEffect`）并经 `RegisterVibratorOps` 注册到 HDF 振动框架，再经 `RegisterVibratorInfo` 注册能力信息。框架在收到 HAL 层 ioctl（`VIBRATOR_IO_START_ONCE` 等）时回调对应 op。DRV2605L 走 I2C 写寄存器（RTP 模式实时播放），Linear 走 GPIO 高低电平控制 |
| 典型调用流程 | HDF 加载 → `Bind`（分配 `DrvData` + 设 `ioService.Dispatch` + 初始化 `g_drv2605lRegMutex`/`g_linearVibratorRegMutex`）→ `Init`（注册 `VibratorOps` + `GetVibratorBaseConfigData` 解析 hcs 配置 + DRV2605L 探测芯片 + 初始化寄存器 + `RegisterVibratorInfo`）→ 框架按 ioctl 回调 ops → `Release`（持 reg mutex NULL-out 全局指针 + drain i2cMutex + 释放资源） |
| 前置条件 | hcs 配置含振动器节点（`busType`/`busNum`/`devAddr`/`regWidth`/`chipIdReg`/`chipIdValue`/`defaultIntensity`/`defaultFrequency` 等）；DRV2605L 需 I2C 总线可用（`I2cOpen`），Linear 需 GPIO 可用（`GpioSetDir`/`GpioWrite`） |
| 后置状态 | `Release` 后全局指针置 NULL，在途回调见 NULL 即返回失败；DRV2605L `StopModulationParameter` 写 `DRV2605_MODE_STANDBY` 进待机并恢复默认 RTPIN/LRARESON |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无（内核态驱动，权限在 HAL/框架层） |
| 错误码 | `HDF_SUCCESS`/`HDF_FAILURE`/`HDF_ERR_INVALID_PARAM`/`HDF_ERR_MALLOC_FAIL`；I2C 传输失败返回 `HDF_FAILURE`；芯片探测 `value != chipIdValue` 返回 `HDF_FAILURE` |
| 线程与并发 | DRV2605L：双锁 `g_drv2605lRegMutex`（保护全局指针读 vs `Release` NULL-out + free）→ `drvData->i2cMutex`（序列化 I2C 传输），获取顺序固定 `reg → i2c`，不可反转；Linear：单锁 `g_linearVibratorRegMutex` 保护全局指针与 `drvData`。`Release` 持 reg mutex 跨整个 NULL-out + free，确保在途 ops 完成后才释放 |
| 容量与配额 | DRV2605L 强度映射 `INTENSITY_MAPPING_VALUE(value) = 0xA8 + value*(0xFF-0xA8)/100`，频率映射 `FREQUENCY_MAPPING_VALUE(value) = 1000000/(98*value)`；`intensity==0`/`frequency==0` 视为用系统默认值（不写寄存器） |
| 稳定性等级 | 自由演进（芯片厂商适配代码，由芯片厂商维护；`moduleName` 与 hcs 配置为契约，变更需同步 hcs）。详见 [api-conventions.md](api-conventions.md) |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | HDF 框架 `hdf_device_desc.h`/`device_resource_if.h`/`i2c_if.h`/`gpio_if.h`/`osal_mem.h`/`osal_mutex.h`/`hdf_workqueue.h`；外部 `vibrator_driver.h`/`vibrator_parser.h`/`vibrator_driver_type.h`（`VibratorOps`/`VibratorCfgData`/`RegisterVibratorOps`/`RegisterVibratorInfo`/`GetVibratorBaseConfigData`） |
| 下游影响 | 经 `RegisterVibratorOps` 注册的 ops 被 HDF 振动框架在 HAL ioctl 时回调；最终由内核侧 `hdf_misc_vibrator` 驱动（不在本仓）串起 HAL↔framework↔chipset 链路 |
| 平级关联 | DRV2605L（I2C + RTP 实时模式，支持强度/频率调制）与 Linear（GPIO 开关，仅支持启停/内置效果名 no-op）是两种典型适配范式，新增芯片驱动择一参照 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `chipset/drv2605l/vibrator_drv2605l_driver.h`（`struct Drv2605lDriverData` + 寄存器宏 + `enum Drv2605lConfigValueIndex`）、`chipset/linear/vibrator_linear_driver.h`（`struct VibratorLinearDriverData`） |
| 实现入口 | `chipset/drv2605l/vibrator_drv2605l_driver.c`（`BindDrv2605lDriver`/`InitDrv2605lDriver`/`ReleaseDrv2605lDriver` + `SetModulationParameter`/`StartModulationParameter`/`StopModulationParameter`/`DispatchDrv2605l`/`ReadDrv2605l`/`WriteDrv2605l`/`DetectDrv2605lDevice`/`InitDrv2605lChip` + `g_drv2605lDriverEntry`，`HDF_INIT`）；`chipset/linear/vibrator_linear_driver.c`（`BindLinearVibratorDriver`/`InitLinearVibratorDriver`/`ReleaseLinearVibratorDriver` + `StartLinearVibrator`/`StartEffectLinearVibrator`/`StopLinearVibrator`/`DispatchLinearVibrator` + `g_linearVibratorDriverEntry`，`HDF_INIT`） |
| IPC接口码/协议 | 无 IPC（内核态驱动，经 HDF 框架回调 `VibratorOps`） |
| 测试参考 | 无独立单测（芯片驱动依赖真机 I2C/GPIO，由真机验证；DRV2605L `SetModulationParameter`/`Start`/`Stop` 与 Linear `Start`/`Stop` 可作适配参照） |
