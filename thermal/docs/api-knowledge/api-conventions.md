# drivers_peripheral_thermal API设计与变更约束

新增或修改本部件API前必读。本页是**API层面的模块铁律**；docs/knowledge/ 存在（6篇），通用编码约束参考 `docs/knowledge/coding-standards.md` 与HDF框架规范。

> 源码基线：`1fb34ef1367a321d7344b1ca8f1fbeb380964adc`。本页规则从当前代码/构建配置中核实得出。

## 命名与风格

- **HDI实现类命名**：`XxxInterfaceImpl`，继承跨仓生成的 `IXxxInterface`（如 `ThermalInterfaceImpl` 继承 `IThermalInterface` V1_1）。命名空间遵循 `OHOS::HDI::<Domain>::V<x>_<y>`（如 `OHOS::HDI::Thermal::V1_1`）。
- **头文件放置**：HDI实现头与支撑类头放 `interfaces/hdi_service/include/`；配置文件放 `interfaces/hdi_service/profile/`。
- **工厂函数**：实现 `extern "C" <Interface>* <Impl>GetInstance(void)` 工厂函数（如 `ThermalInterfaceImplGetInstance`），供HDF驱动Bind时调用。
- **驱动入口**：moduleName格式为 `<domain>_interface_service`（如 `thermal_interface_service`），通过 `HDF_INIT` 宏注册 `HdfDriverEntry`。
- **配置类命名**：`XxxConfig`/`XxxInfoConfig`（如 `ThermalHdfConfig`、`SensorInfoConfig`、`IsolateInfoConfig`、`BaseInfoConfig`），单例模式（`GetInstance()`）。

## 错误码

- 本部件使用HDF通用错误码（定义在 `hdf_base.h`），不定义模块专属错误码。
- 主要取值：`HDF_SUCCESS`(0)、`HDF_FAILURE`(-1)。
- 参数校验：freq/current/num为0或负数时返回 `HDF_FAILURE`（非 `HDF_ERR_INVALID_PARAM`，这是本部件的约定——数值参数无效统一返回 `HDF_FAILURE`）。
- 回调注册失败（g_isHdiStart为false、对象为nullptr）返回 `HDF_FAILURE`。

## 权限与安全

- 本部件HDI接口无 `ohos.permission.*` 声明；调用方经HDF框架IPC鉴权，消费方为系统服务thermal_manager。
- sysfs温区节点（/sys/class/thermal/thermal_zone*）与cooling_device节点依赖内核文件权限，HDF进程需有读写权限。
- 日志使用 `THERMAL_HILOGE`、`THERMAL_HILOGI` 宏（`interfaces/hdi_service/include/thermal_log.h`，标签 `COMP_HDI`），参数值用 `%{public}d` 格式化。
- `etc/thermal.para.dac` 定义系统参数的DAC访问控制。

## 兼容性与版本

- **HDI版本化**：当前实现 `IThermalInterface` V1_1。IDL定义在跨仓 `drivers/interface/thermal/v1_1/`，含 `IThermalInterface.idl`、`IThermalCallback.idl`、`IFanCallback.idl`、`ThermalTypes.idl`。
- **版本升级规则**：新增方法不改变已有签名时为minor升级（同版本追加或新版本继承）；改变已有签名或语义时为major升级，需新建版本目录、新stub库、新实现类。
- **跨仓同步**：HDI接口变更需同步跨仓 `drivers/interface/thermal/` 的IDL文件、ThermalTypes.idl类型定义、生成的stub/proxy头文件。本仓依赖 `libthermal_stub_1.1`。
- **配置兼容**：`thermal_hdi_config.xml` 的XML节点可扩展，但已用节点名（base/polling/tracing/isolate及其子节点属性）应保持向后兼容以适配厂商配置覆盖。

## syscap与产品适配

- **adapted_system_type**：`["standard", "small"]`（`bundle.json`）。
- **feature开关**（`thermal.gni`，共4项）：
  - `drivers_peripheral_thermal_feature_config_policy`（默认true）— 启用config_policy部件，优先从配置策略路径加载XML
  - `drivers_peripheral_thermal_feature_c_utils`（默认true）— c_utils依赖
  - `drivers_peripheral_thermal_feature_datasize_hisysevent_enable`（默认false）— 数据大小HiSysEvent
  - `drivers_peripheral_thermal_feature_hitrace`（默认true）— HiTrace打点
- feature开关变更需同步 `bundle.json` 的 `features` 列表与 `deps.components`。

## DFX要求

- **HiLog**：标签 `COMP_HDI`（`interfaces/hdi_service/include/thermal_log.h`），日志开关由 `etc/thermal.para` 的 `persist.thermal.log.enable` 控制（默认true），间隔由 `persist.thermal.log.interval` 控制（默认5000ms），宽度由 `persist.thermal.log.width` 控制（默认20）。
- **HiSysEvent**：由 `drivers_peripheral_thermal_feature_datasize_hisysevent_enable` 控制（默认false），`ThermalDfx`（`interfaces/hdi_service/include/thermal_dfx.h`）负责事件上报。
- **HiTrace**：由 `drivers_peripheral_thermal_feature_hitrace` 控制（默认true），编译宏 `THERMAL_HITRACE_ENABLE`。
- **tracing**：`thermal_hdi_config.xml` 中tracing节点配置DFx追踪的title/value路径，输出到运行时路径 /data/vendor/log/thermal/thermal-log。
- **dump**：无独立dump接口（`DumpPollingInfo` 为内部方法，非HDI接口）。

## 变更检查清单

### 新增API

- [ ] 跨仓IDL（`drivers/interface/thermal/<version>/IThermalInterface.idl`）已声明新方法并生成stub
- [ ] `ThermalInterfaceImpl` 头文件与实现已新增方法 override
- [ ] 错误码使用HDF通用码；数值参数无效返回 `HDF_FAILURE`
- [ ] feature开关/syscap/适配范围已评估并同步 `thermal.gni` 与 `bundle.json`
- [ ] 单测/接口测试已新增（标注测试目标名，如 `hdf_thermal_hdi_test.cpp`）
- [ ] [api-inventory.md](api-inventory.md) 与 [drivers_peripheral_thermal-Api.md](drivers_peripheral_thermal-Api.md) 已同步新条目

### 修改API

- [ ] 签名/语义/返回值变化的影响域已核对（消费方 thermal_manager）
- [ ] HDI版本兼容性评估完成（minor追加 vs major升级）
- [ ] 跨仓IDL与stub/proxy已同步更新
- [ ] 相关知识条目已更新到新语义

### 删除/废弃API

- [ ] 跨仓IDL中标注 `@deprecated` 并给出替代说明
- [ ] 消费方已确认（thermal_manager 已迁移或无依赖）
- [ ] HDI版本升级保留旧版本实现兼容（不直接删除旧版本目录）
- [ ] [api-inventory.md](api-inventory.md) 稳定性边界声明未违反
