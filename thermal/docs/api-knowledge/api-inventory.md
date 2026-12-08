# drivers_peripheral_thermal API清单

本模块全部对外API面的盘点。本部件为HDI接口实现侧仓，含A3 HDI接口实现与A8配置声明两类API面，共4个API组；HDI接口定义在跨仓 `drivers/interface/thermal/`，本仓负责实现 `IThermalInterface` V1_1。

> 源码基线：`1fb34ef1367a321d7344b1ca8f1fbeb380964adc`。每组的契约详情见 [API实体知识](drivers_peripheral_thermal-Api.md)；本页只回答"有什么、给谁用、多稳定"。

## API分类总览

| API类别 | 覆盖内容（目录/头文件） | 主要消费者 | 稳定性 | 详细条目 |
|---|---|---|---|---|
| HDI接口（实现侧） | `interfaces/hdi_service/include/thermal_interface_impl.h` | thermal_manager 服务（HDI客户端） | HDI版本化 | ThermalInterfaceImpl（HDI接口实现侧） |
| HDI接口（实现支撑） | `interfaces/hdi_service/include/thermal_zone_manager.h` | 本部件内部（ThermalInterfaceImpl） | 自由演进 | ThermalZoneManager（温区数据管理） |
| HDI接口（实现支撑） | `interfaces/hdi_service/include/thermal_device_mitigation.h` | 本部件内部（ThermalInterfaceImpl） | 自由演进 | ThermalDeviceMitigation（降频限流与CPU隔离） |
| 配置声明格式 | `interfaces/hdi_service/profile/thermal_hdi_config.xml`、`etc/thermal.para`、`thermal.gni` | 配置编写者/本部件解析方 | 自由演进 | ThermalHdfConfig与thermal_hdi_config.xml（配置声明） |

## 各API面明细

### 1. HDI接口（实现侧）

| 头文件 | 库（BUILD.gn目标） | 接口组/类 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `interfaces/hdi_service/include/thermal_interface_impl.h` | `libthermal_interface_service_1.1` | `ThermalInterfaceImpl`（implements `IThermalInterface` V1_1） | 实现温区数据查询、温度回调注册、降频限流与CPU隔离等HDI接口 | ThermalInterfaceImpl（HDI接口实现侧） |

### 2. HDI接口（实现支撑）

| 头文件 | 库（BUILD.gn目标） | 接口组/类 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `interfaces/hdi_service/include/thermal_zone_manager.h` | `libthermal_interface_service_1.1` | `ThermalZoneManager` | 管理温区sysfs节点、轮询温度数据、回调通知 | ThermalZoneManager（温区数据管理） |
| `interfaces/hdi_service/include/thermal_device_mitigation.h` | `libthermal_interface_service_1.1` | `ThermalDeviceMitigation` | 执行CPU/GPU降频、充电限流、CPU隔离 | ThermalDeviceMitigation（降频限流与CPU隔离） |

### 3. 配置声明格式

| 格式 | 典型文件位置 | 声明对象 | 解析方 | 条目 |
|---|---|---|---|---|
| XML | `interfaces/hdi_service/profile/thermal_hdi_config.xml` | base/polling/tracing/isolate 配置 | `ThermalHdfConfig`（`interfaces/hdi_service/include/thermal_hdf_config.h`） | ThermalHdfConfig与thermal_hdi_config.xml（配置声明） |
| para | `etc/thermal.para` | 系统参数（日志开关/间隔/宽度） | init系统参数服务 | ThermalHdfConfig与thermal_hdi_config.xml（配置声明） |
| GN declare_args | `thermal.gni` | feature开关（config_policy/c_utils/datasize_hisysevent/hitrace） | GN构建系统 | ThermalHdfConfig与thermal_hdi_config.xml（配置声明） |

## 跨仓HDI IDL引用

本仓实现跨仓 `drivers/interface/thermal/` 定义的HDI接口，IDL定义不在本仓内展开，仅登记引用方式：

| IDL文件（跨仓） | 版本 | 本仓实现类 | 本仓依赖目标 | 条目 |
|---|---|---|---|---|
| `drivers/interface/thermal/v1_1/IThermalInterface.idl` | 1.1 | `ThermalInterfaceImpl` | `drivers_interface_thermal:libthermal_stub_1.1` | ThermalInterfaceImpl（HDI接口实现侧） |
| `drivers/interface/thermal/v1_1/IThermalCallback.idl` | 1.1 | `ThermalInterfaceImpl`（回调注册侧） | `drivers_interface_thermal:libthermal_stub_1.1` | ThermalInterfaceImpl（HDI接口实现侧） |
| `drivers/interface/thermal/v1_1/IFanCallback.idl` | 1.1 | `ThermalInterfaceImpl`（风扇回调注册侧） | `drivers_interface_thermal:libthermal_stub_1.1` | ThermalInterfaceImpl（HDI接口实现侧） |
| `drivers/interface/thermal/v1_1/ThermalTypes.idl` | 1.1 | `HdfThermalCallbackInfo`、`ThermalZoneInfo`等类型 | `drivers_interface_thermal:libthermal_stub_1.1` | ThermalInterfaceImpl（HDI接口实现侧） |

## 消费者视图

| API面 | 已知主要消费方 | 跨仓同步点（如有） |
|---|---|---|
| HDI接口实现侧（ThermalInterfaceImpl） | thermal_manager 服务的 Thermal HDI 客户端 | HDI IDL定义在跨仓 drivers/interface/thermal，接口签名变更需跨仓同步 |
| 温区数据管理（ThermalZoneManager） | 本部件内部（ThermalInterfaceImpl） | 无 |
| 降频限流（ThermalDeviceMitigation） | 本部件内部（ThermalInterfaceImpl） | 无 |
| 配置声明（thermal_hdi_config.xml、thermal.para） | 本部件内部（ThermalHdfConfig解析）；厂商可覆盖XML配置；init读取para | 无 |

## 稳定性与变更边界

- **自由演进**：`ThermalZoneManager`、`ThermalDeviceMitigation`、`ThermalHdfConfig`、`ThermalSimulationNode`、`ThermalHdfTimer` 等实现支撑类为仓内内部API，可随版本自由变更；`thermal_hdi_config.xml` 的XML结构与 `thermal.para` 的参数可按需扩展。
- **需跨仓同步**：`ThermalInterfaceImpl` 实现的HDI接口签名定义在跨仓 `drivers/interface/thermal/v1_1/`，新增/修改HDI方法必须先在跨仓IDL中声明并生成stub，再在本仓实现；`thermal.gni` 中的 feature 开关名称变更需同步 `bundle.json` 的 features 列表。
- **HDI版本化**：`IThermalInterface` 当前实现版本为 V1_1；升级版本需新建IDL版本目录、生成新stub库、本仓新建对应实现类，旧版本实现保留兼容。
- **配置策略覆盖**：`drivers_peripheral_thermal_feature_config_policy` 为true时，优先从config_policy路径加载 `thermal_hdi_config.xml`，找不到再从运行时路径 /vendor/etc/thermal_config/thermal_hdi_config.xml 加载。
