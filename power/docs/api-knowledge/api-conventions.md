# drivers_peripheral_power API设计与变更约束

新增或修改本部件API前必读。本页是**API层面的模块铁律**；docs/knowledge/ 存在（6篇），通用编码约束参考 `docs/knowledge/coding-standards.md` 与HDF框架规范。

> 源码基线：`1fb34ef1367a321d7344b1ca8f1fbeb380964adc`。本页规则从当前代码/构建配置中核实得出。

## 命名与风格

- **HDI实现类命名**：`XxxInterfaceImpl`，继承跨仓生成的 `IXxxInterface`（如 `PowerInterfaceImpl` 继承 `IPowerInterface` V1_4）。命名空间遵循 `OHOS::HDI::<Domain>::V<x>_<y>`（如 `OHOS::HDI::Power::V1_4`）。
- **头文件放置**：本部件实现头与支撑类头统一放 `interfaces/hdi_service/src/`（与battery/thermal的include/目录不同，这是本部件的历史约定）；配置文件放 `interfaces/hdi_service/profile/`。
- **工厂函数**：实现 `extern "C" <Interface>* <Impl>GetInstance(void)` 工厂函数（如 `PowerInterfaceImplGetInstance`），供HDF驱动Bind时调用。
- **驱动入口**：moduleName格式为 `<domain>_interface_service`（如 `power_interface_service`），通过 `HDF_INIT` 宏注册 `HdfDriverEntry`。
- **条件编译宏**：feature开关对应的编译宏在 `BUILD.gn` 中通过 `defines` 添加（如 `DRIVERS_PERIPHERAL_POWER_ENABLE_S4`、`DRIVERS_PERIPHERAL_POWER_SUSPEND_WITH_TAG`、`FASTER_RETRY_OF_SLEEP`），实现代码中用 `#ifdef` 控制编译。

## 错误码

- 本部件使用HDF通用错误码（定义在 `hdf_base.h`），不定义模块专属错误码。
- 主要取值：`HDF_SUCCESS`(0)、`HDF_FAILURE`(-1)、`HDF_ERR_INVALID_PARAM`(-3)、`HDF_ERR_NOT_SUPPORT`(-7)、`HDF_ERR_BAD_FD`(-4)。
- 新增HDI方法返回值必须使用HDF通用错误码；feature未启用时返回 `HDF_FAILURE`（如Hibernate、GetWakeupReason）；场景配置不支持返回 `HDF_ERR_NOT_SUPPORT`；文件打开失败返回 `HDF_ERR_BAD_FD`。

## 权限与安全

- 本部件HDI接口无 `ohos.permission.*` 声明；调用方经HDF框架IPC鉴权，消费方为系统服务power_manager。
- sysfs电源节点（/sys/power/state、wake_lock、wake_unlock、wakeup_count）依赖内核文件权限，HDF进程需有读写权限。
- 日志使用 `HDF_LOGI`、`HDF_LOGE`、`HDF_LOGW` 宏（标签 `PowerInterfaceDriver`），敏感参数（如tag、sceneName）用 `%{public}s` 格式化。
- `etc/para/power.para.dac` 定义系统参数的DAC访问控制。

## 兼容性与版本

- **HDI版本化**：当前实现 `IPowerInterface` V1_4（继承V1_3全部方法并新增 `ForceSuspendEx`）。V1_4 IDL `extends ohos.hdi.power.v1_3.IPowerInterface`，新增 `ForceSuspendEx(String mode, String tag)`（@since 7.0）；V1_3 新增 `RegisterPowerCallbackExt`、`UnRegisterPowerCallbackExt`。IDL定义在跨仓 `drivers/interface/power/v1_2/`、`drivers/interface/power/v1_3/` 与 `drivers/interface/power/v1_4/`。
- **版本升级规则**：新增方法不改变已有签名时为minor升级（同版本追加或新版本继承）；改变已有签名或语义时为major升级，需新建版本目录、新stub库、新实现类。
- **跨仓同步**：HDI接口变更需同步跨仓 `drivers/interface/power/` 的IDL文件、Types.idl类型定义、生成的stub/proxy头文件。本仓依赖 `libpower_stub_1.2`、`libpower_stub_1.3` 与 `libpower_stub_1.4` 三个版本stub。
- **deprecated方法**：V1_2中 `SuspendBlock`、`SuspendUnblock`、`HoldRunningLockExt`、`UnholdRunningLockExt`、`RegisterRunningLockCallback`、`UnRegisterRunningLockCallback` 标注为deprecated，实现保留但不推荐新消费方使用。
- **配置兼容**：`power_config.json` 的JSON字段可扩展；`power.gni` 的feature开关名称变更需同步 `bundle.json` 的 features 列表。

## syscap与产品适配

- **adapted_system_type**：`["standard", "small"]`（`bundle.json`）。
- **feature开关**（`power.gni`，共11项）：
  - `drivers_peripheral_power_wakeup_cause_path`（默认false）— 控制唤醒原因读取与power_config安装
  - `drivers_peripheral_power_suspend_with_tag`（默认false）— 控制带标签休眠与Ext回调
  - `drivers_peripheral_power_enable_s4`（默认false）— 控制S4休眠（Hibernate编译）
  - `drivers_peripheral_power_faster_retry_of_sleep`（默认false）— 100ms休眠重试间隔
  - `drivers_peripheral_power_slower_retry_of_sleep`（默认false）— 500ms休眠重试间隔（PC）
  - `drivers_peripheral_power_hicollie`（默认false）— HiCollie超时监控
  - `drivers_peripheral_power_config_policy`（默认true）— config_policy配置覆盖
  - `drivers_peripheral_power_c_utils`（默认true）— c_utils依赖
  - `drivers_peripheral_power_hisysevent`（默认true）— HiSysEvent
  - `drivers_peripheral_power_host_sched_priority`（默认false）— AutoSuspendLoop线程SCHED_FIFO优先级
  - `drivers_peripheral_power_enable_force_suspend_ignoring_wakelock`（默认false）— 跳过AutoSuspendLoop并启用ForceSuspendIgnoringWakelock（忽略运行锁强制休眠，HDI V1_4）
- 注意：`faster_retry_of_sleep` 与 `slower_retry_of_sleep` 互斥，不应同时为true。

## DFX要求

- **HiLog**：标签 `PowerInterfaceDriver`（`interfaces/hdi_service/src/power_interface_driver.cpp` 中 `HDF_LOG_TAG`）。
- **HiSysEvent**：由 `drivers_peripheral_power_hisysevent` 控制（默认true），部件声明在 `bundle.json` deps中含 `hisysevent`。
- **HiCollie**：由 `drivers_peripheral_power_hicollie` 控制（默认false），启用后 `PowerXCollie` 监控HoldRunningLock/UnholdRunningLock等耗时。
- **dump**：`PowerDump` 方法读取 /sys/power/state、/sys/power/wake_lock、/sys/power/wake_unlock 内容返回。

## 变更检查清单

### 新增API

- [ ] 跨仓IDL（`drivers/interface/power/<version>/IPowerInterface.idl`）已声明新方法并生成stub
- [ ] `PowerInterfaceImpl` 头文件与实现已新增方法 override
- [ ] 错误码使用HDF通用码；feature未启用返回 `HDF_FAILURE`
- [ ] feature开关/syscap/适配范围已评估并同步 `power.gni` 与 `bundle.json`
- [ ] 单测/接口测试已新增（标注测试目标名，如 `hdf_power_hdi_test.cpp`）
- [ ] [api-inventory.md](api-inventory.md) 与 [drivers_peripheral_power-Api.md](drivers_peripheral_power-Api.md) 已同步新条目

### 修改API

- [ ] 签名/语义/返回值变化的影响域已核对（消费方 power_manager）
- [ ] HDI版本兼容性评估完成（minor追加 vs major升级）
- [ ] 跨仓IDL与stub/proxy已同步更新（V1_2、V1_3、V1_4三个版本stub）
- [ ] deprecated方法标注与替代说明已给出
- [ ] 相关知识条目已更新到新语义

### 删除/废弃API

- [ ] 跨仓IDL中标注 `@deprecated` 并给出替代说明
- [ ] 消费方已确认（power_manager 已迁移或无依赖）
- [ ] HDI版本升级保留旧版本实现兼容（不直接删除旧版本目录）
- [ ] [api-inventory.md](api-inventory.md) 稳定性边界声明未违反
