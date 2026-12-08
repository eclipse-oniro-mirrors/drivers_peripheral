# drivers_peripheral_battery API设计与变更约束

新增或修改本部件API前必读。本页是**API层面的模块铁律**；docs/knowledge/ 存在（6篇），通用编码约束参考 `docs/knowledge/coding-standards.md` 与HDF框架规范。

> 源码基线：`1fb34ef1367a321d7344b1ca8f1fbeb380964adc`。本页规则从当前代码/构建配置中核实得出。

## 命名与风格

- **HDI实现类命名**：`XxxInterfaceImpl`，继承跨仓生成的 `IXxxInterface`（如 `BatteryInterfaceImpl` 继承 `IBatteryInterface` V2_0）。命名空间遵循 `OHOS::HDI::<Domain>::V<x>_<y>`（如 `OHOS::HDI::Battery::V2_0`）。
- **头文件放置**：HDI实现头放 `interfaces/hdi_service/include/`；内部数据结构头放 `interfaces/include/`（如 `batteryd_api.h`）；实现支撑类头与实现类同目录。
- **工厂函数**：实现 `extern "C" <Interface>* <Impl>GetInstance(void)` 工厂函数（如 `BatteryInterfaceImplGetInstance`），供HDF驱动Bind时调用。
- **驱动入口**：moduleName格式为 `<domain>_interface_service`（如 `battery_interface_service`），通过 `HDF_INIT` 宏注册 `HdfDriverEntry`。

## 错误码

- 本部件使用HDF通用错误码（定义在 `hdf_base.h`），不定义模块专属错误码。
- 主要取值：`HDF_SUCCESS`(0)、`HDF_FAILURE`(-1)、`HDF_ERR_INVALID_PARAM`(-3)、`HDF_ERR_MALLOC_FAIL`(-2)、`HDF_ERR_NOT_SUPPORT`(-7)。
- 新增HDI方法返回值必须使用HDF通用错误码；场景不支持/配置缺失统一返回 `HDF_ERR_NOT_SUPPORT`；参数校验失败返回 `HDF_ERR_INVALID_PARAM`。

## 权限与安全

- 本部件HDI接口无 `ohos.permission.*` 声明；调用方经HDF框架IPC鉴权，消费方为系统服务battery_manager。
- sysfs读写依赖内核文件权限，HDF进程需对 sysfs power_supply 目录下节点有读写权限。
- 日志使用 `BATTERY_HILOGE`、`BATTERY_HILOGW`、`BATTERY_HILOGI` 宏（标签 `COMP_HDI`、`FEATURE_BATT_INFO`），敏感参数（如sceneName）用 `%{public}s` 格式化，避免隐私泄露。

## 兼容性与版本

- **HDI版本化**：当前实现 `IBatteryInterface` V2_0。IDL定义在跨仓 `drivers/interface/battery/v2_0/`，新增方法需先在跨仓IDL中声明并生成stub库（`libbattery_stub_2.0`），再在本仓实现。
- **版本升级规则**：新增方法不改变已有签名时为minor升级（如 V2_0 → V2_1，可在同IDL版本追加方法）；改变已有签名或语义时为major升级（如 V2_0 → V3_0），需新建版本目录、新stub库、新实现类，旧版本保留兼容。
- **跨仓同步**：HDI接口变更（新增/修改/废弃方法）需同步跨仓 `drivers/interface/battery/` 的IDL文件、Types.idl类型定义、生成的stub/proxy头文件。
- **配置兼容**：`battery_config.json` 的JSON字段可扩展，但已用字段名（light/temperature/soc/charger/charge_scene/uevent及其子字段）应保持向后兼容以适配厂商配置覆盖。

## syscap与产品适配

- **adapted_system_type**：`["standard", "small"]`（`bundle.json`），支持标准系统与小型系统。
- **feature开关**（`battery.gni`）：`drivers_peripheral_battery_feature_config_policy`（默认true，启用config_policy部件覆盖配置）、`drivers_peripheral_battery_feature_c_utils`（默认true）、`drivers_peripheral_battery_feature_hicollie`（默认false，HiCollie超时监控）。
- feature开关变更需同步 `bundle.json` 的 `features` 列表与 `deps.components`。

## DFX要求

- **HiLog**：标签 `COMP_HDI`/`FEATURE_BATT_INFO`，domain待核实（日志宏定义在本仓 `utils/include/battery_log.h`）。
- **HiCollie**：由 `drivers_peripheral_battery_feature_hicollie` 控制，启用后 `BatteryXCollie` 监控SetBatteryConfig/GetBatteryConfig/IsBatteryConfigSupported的执行耗时。
- **dump**：无独立dump接口（PowerDump在power部件，battery部件无dump方法）。

## 变更检查清单

### 新增API

- [ ] 跨仓IDL（`drivers/interface/battery/<version>/IBatteryInterface.idl`）已声明新方法并生成stub
- [ ] `BatteryInterfaceImpl` 头文件与实现已新增方法 override
- [ ] 错误码使用HDF通用码；场景不支持返回 `HDF_ERR_NOT_SUPPORT`
- [ ] feature开关/syscap/适配范围已评估并同步 `battery.gni` 与 `bundle.json`
- [ ] 单测/接口测试已新增（标注测试目标名，如 `hdi_interface_test.cpp`）
- [ ] [api-inventory.md](api-inventory.md) 与 [drivers_peripheral_battery-Api.md](drivers_peripheral_battery-Api.md) 已同步新条目

### 修改API

- [ ] 签名/语义/返回值变化的影响域已核对（消费方 battery_manager）
- [ ] HDI版本兼容性评估完成（minor追加 vs major升级）
- [ ] 跨仓IDL与stub/proxy已同步更新
- [ ] 相关知识条目已更新到新语义

### 删除/废弃API

- [ ] 跨仓IDL中标注 `@deprecated` 并给出替代说明
- [ ] 消费方已确认（battery_manager 已迁移或无依赖）
- [ ] HDI版本升级保留旧版本实现兼容（不直接删除旧版本目录）
- [ ] [api-inventory.md](api-inventory.md) 稳定性边界声明未违反
