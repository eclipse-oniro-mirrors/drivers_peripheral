# 编码铁律

## 进程级单例初始化锁
- **禁止**用普通 `OsalMutex` 静态初始化或无锁惰性初始化 `VibratorDevice`，**必须**用 `pthread_mutex_t g_instanceMutex = PTHREAD_MUTEX_INITIALIZER` 守护 `NewVibratorInterfaceInstance`/`FreeVibratorInterfaceInstance` 内的 check-then-act（`OsalMutexInit` + 函数表填充 + `HdfIoServiceBind` + `initState=true`）。依据：`hal/src/vibrator_controller.c:44` 注释 Fix FCT bug1；`OsalMutex` 无法静态初始化，并发首调用会争用 init 与 ioService bind/release。

## 共享字段读写锁顺序
- **禁止**在 `EnableVibratorModulation` 中先 `ValidityJudgment` 再加锁，**必须**先 `OsalMutexLock(&priv->mutex)` 再读 `vibratorInfoEntry` 6 字段，与 `ReadVibratorInfo` 内持锁 `memcpy_s` 写者串行化。依据：`hal/src/vibrator_controller.c:162` 注释 Fix FCT bug6；原实现存在 torn-read 窗口。
- **禁止**在 chipset ops 回调中无锁读 `g_drv2605lDrvData`/`g_linearVibratorData` 后再访问 `drvData->...`，**必须**先持 `g_drv2605lRegMutex`/`g_linearVibratorRegMutex` 取指针再持 `drvData->i2cMutex`（drv2605l）或直接进入临界区（linear）。依据：`vibrator_drv2605l_driver.c:29`、`vibrator_linear_driver.c:24` 注释。
- **禁止**反向获取 drv2605l 双锁（`i2cMutex` → `g_drv2605lRegMutex`），获取顺序固定为 `g_drv2605lRegMutex` → `drvData->i2cMutex`。依据：`vibrator_drv2605l_driver.c:29` 注释。

## Release 路径资源回收
- **禁止**在 `ReleaseDrv2605lDriver`/`ReleaseLinearVibratorDriver` 中先 free 再 NULL-out，**必须**持 reg mutex 跨 `g_drv2605lDrvData = NULL` / `g_linearVibratorData = NULL` 与后续 free，使在飞回调看到旧指针能 drain 完再释放。依据：`vibrator_drv2605l_driver.c:404`、`vibrator_linear_driver.c:186` 注释。
- **禁止**在 `FreeVibratorInterfaceInstance` 中跳过 `initState` 检查直接 `HdfIoServiceRecycle`，**必须**与 `NewVibratorInterfaceInstance` 对称持 `g_instanceMutex`、检查 `!initState` 时直接返回 `HDF_SUCCESS`。依据：`hal/src/vibrator_controller.c:433`。

## HAL ioctl 与 SBUF 生命周期
- **禁止**在 `HdfSbufObtainDefaultSize` 失败后不释放已分配 sbuf 或不解锁返回，**必须**按 `obtain → write → send → recycle → unlock` 顺序处理；任一步失败都要 `HdfSbufRecycle` + `OsalMutexUnlock` + 返回 `HDF_FAILURE`。依据：`hal/src/vibrator_controller.c` 全部 `StartOnce`/`Start`/`Stop`/`EnableVibratorModulation`/`GetVibratorInfo`/`IsVibratorRunning` 模式一致。
- **禁止**在 `ReadVibratorInfo` 中只比较 `len` 不校验 `buf==NULL`，**必须**双校验 `buf==NULL || len != sizeof(struct VibratorInfo)` 后再 `memcpy_s`。依据：`hal/src/vibrator_controller.c:74`。

## 参数校验与错误码
- **禁止**在 `Stop` 中接受 `VIBRATOR_MODE_HDHAPTIC`，**必须**返回 `HDF_ERR_NOT_SUPPORT`；`mode < VIBRATOR_MODE_ONCE || mode >= VIBRATOR_MODE_BUTT` 返回 `HDF_ERR_INVALID_PARAM`。依据：`hal/src/vibrator_controller.c:289`。
- **禁止**在 `ValidityJudgment` 中跳过 `duration==0` 检查，**必须**返回 `VIBRATOR_NOT_PERIOD=-1`；强度越界返回 `VIBRATOR_NOT_INTENSITY=-2`；频率越界返回 `VIBRATOR_NOT_FREQUENCY=-3`。依据：`hal/src/vibrator_controller.c:129` + `interfaces/include/vibrator_type.h:53` `enum VibratorStatus`。
- **禁止**在输出指针参数为 NULL 时解引用，**必须**用 `CHECK_NULL_PTR_RETURN_VALUE(ptr, ret)` 宏（`hal/include/vibrator_controller.h:26`）。chipset 侧用 `CHECK_VIBRATOR_NULL_PTR_RETURN_VALUE`（`drivers/hdf_core/framework/model/misc/vibrator/driver/include/vibrator_driver_type.h:15`）。

## 版本与服务选择
- **禁止**新功能落在 `hdi_service/`（v1_3 旧版），**必须**在 `hdi_service_2.0/` 开发；`hdi_service/` 不在 `BUILD.gn` 活跃依赖中。依据：`BUILD.gn:21` 仅引用 `hdi_service_2.0:hdf_vibrator_service_2.0`。
- **禁止**在 v1_x 版本中引入 v2_0 特有功能（HD Haptic / Session / 热插拔）；v2_0 是 v1_0–v1_3 整合超集。依据：AGENTS.md 架构不变量。
- **禁止**手改 `hdi-gen` 生成的 proxy/stub 代码，**必须**改 `.idl` 源文件后由构建系统重生成。依据：AGENTS.md 禁止事项。

## 类型转换与 VDI 调用
- **禁止**在 `VibratorIfService` 中直接调用 V1_1 VDI 原始签名而不检查 `GetVibratorProductMode()`，**必须**按 product mode 分支选择带 `DeviceVibratorInfo` 重载或原始签名。依据：`hdi_service_2.0/vibrator_if_service.cpp` 全部方法（如 `StartOnce:106`、`Stop:164`）。
- **禁止**在 `VibratorIfService::Stop` 中跳过 `HdfVibratorMode` → `HdfVibratorModeVdi` 映射直接调用 VDI，**必须**枚举 `HDF_VIBRATOR_MODE_ONCE/PRESET/HDHAPTIC/BUTT` 逐项映射到 `VDI_VIBRATOR_MODE_*`。依据：`vibrator_if_service.cpp:148`。
- **禁止**在 `VibratorInterfaceImpl::Stop` 中跳过 `HdfVibratorModeVdi` → `VibratorMode` 映射直接调用 HAL C API，**必须**枚举 `VDI_VIBRATOR_MODE_*` 映射到 `VIBRATOR_MODE_*`。依据：`hdi_impl/vibrator_interface_impl.cpp:82`。

## 日志与 Trace
- **禁止**在不同源文件中混用 `HDF_LOG_TAG`，**必须**统一 `uhdf_vibrator_service`（`hdi_service_2.0` 可用字符串字面量 `"uhdf_vibrator_service"`），`LOG_DOMAIN` 经 `#include "vibrator_uhdf_log.h"` 统一为 `0xD002516`。依据：`utils/include/vibrator_uhdf_log.h:24`。
- **禁止**在 `hdi_service_2.0` 方法中跳过 `StartTrace`/`FinishTrace(HITRACE_TAG_HDF)`，**必须**用 trace 包裹每个 v2_0 方法以便性能追踪。依据：`vibrator_if_service.cpp` 全部方法。

## 内置效果映射表
- **禁止**在 `g_effectmap` 中添加条目而不更新 `EFFECT_TYPE_MAX`，**必须**保持数组大小与宏一致；修改 `g_effectmap` 影响系统默认振动行为，需先确认（AGENTS.md Ask before）。依据：`hal/include/vibrator_controller.h:24` `#define EFFECT_TYPE_MAX 9` 与 `g_effectmap[9]`。
- **禁止**在 `GetEffectInfo` 中越界访问 `g_effectmap`，**必须**循环 `i < EFFECT_TYPE_MAX`。依据：`hal/src/vibrator_controller.c:278`。

## 特性开关与构建配置
- **禁止**翻转 `vibrator.gni` 中 `community`/`tv_flag`/`model`/`lite_support_test` 默认值而不同步 `bundle.json:15` `features` 列表。依据：AGENTS.md Ask before；`bundle.json` features 必须与 `vibrator.gni declare_args()` 一一对应。
- **禁止**移除 `bundle.json` 中 `hilog_lite` 依赖，本仓是 peripheral 侧唯一额外依赖 `hilog_lite` 的仓（lite 系统日志兼容）。依据：`bundle.json:34` + AGENTS.md 项目特定陷阱。

## 文件描述符 / 句柄安全
- **禁止**在 chipset 驱动中泄漏 I2C 句柄，**必须**在 `Release*` 路径调用 `ReleaseDrv2605lBusHandle`（`I2cClose`）并置 `busCfg->handle = NULL`。依据：`vibrator_drv2605l_driver.c:50` + `ReleaseDrv2605lDriver:411`。
- **禁止**在 `DetectDrv2605lDevice` 失败后不释放 bus handle，**必须**在每个失败分支调用 `ReleaseDrv2605lBusHandle`。依据：`vibrator_drv2605l_driver.c:131-149`。

## 许可与提交
- 本仓 Apache License 2.0（`bundle.json:5`）；chipset 源文件头为 HDF 双许可（GPLv2 或 BSD-3-Clause），引用 chipset 头文件时注意许可兼容。
- 提交遵循 OpenHarmony DCO（`Signed-off-by`），subject 采用 `<scope>: <summary>`（AGENTS.md 仓根继承）。
