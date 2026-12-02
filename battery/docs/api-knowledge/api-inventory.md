# drivers_peripheral_battery API清单

本模块全部对外API面的盘点。本部件为HDI接口实现侧仓，含A3 HDI接口实现与A8配置声明两类API面，共3个API组；HDI接口定义在跨仓 `drivers/interface/battery/`，本仓负责实现。

> 源码基线：`1fb34ef1367a321d7344b1ca8f1fbeb380964adc`。每组的契约详情见 [API实体知识](drivers_peripheral_battery-Api.md)；本页只回答"有什么、给谁用、多稳定"。

## API分类总览

| API类别 | 覆盖内容（目录/头文件） | 主要消费者 | 稳定性 | 详细条目 |
|---|---|---|---|---|
| HDI接口（实现侧） | `interfaces/hdi_service/include/battery_interface_impl.h` | battery_manager 服务（HDI客户端） | HDI版本化 | BatteryInterfaceImpl（HDI接口实现侧） |
| HDI接口（实现支撑） | `interfaces/hdi_service/include/power_supply_provider.h` | 本部件内部（BatteryInterfaceImpl） | 自由演进 | PowerSupplyProvider（sysfs数据读写） |
| 配置声明格式 | `interfaces/hdi_service/profile/battery_config.json`、`battery.gni` | 配置编写者/本部件解析方 | 自由演进 | BatteryConfig与battery_config.json（配置声明） |

## 各API面明细

### 1. HDI接口（实现侧）

| 头文件 | 库（BUILD.gn目标） | 接口组/类 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `interfaces/hdi_service/include/battery_interface_impl.h` | `libbattery_interface_service_2.0` | `BatteryInterfaceImpl`（implements `IBatteryInterface` V2_0） | 实现电池信息查询、事件回调注册、充电限制与场景配置等HDI接口 | BatteryInterfaceImpl（HDI接口实现侧） |

### 2. HDI接口（实现支撑）

| 头文件 | 库（BUILD.gn目标） | 接口组/类 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `interfaces/hdi_service/include/power_supply_provider.h` | `libbattery_interface_service_2.0` | `PowerSupplyProvider` | 从sysfs power_supply节点读写电池数据、解析uevent | PowerSupplyProvider（sysfs数据读写） |

### 3. 配置声明格式

| 格式 | 典型文件位置 | 声明对象 | 解析方 | 条目 |
|---|---|---|---|---|
| JSON | `interfaces/hdi_service/profile/battery_config.json` | light/temperature/soc/charger/charge_scene/uevent 配置 | `BatteryConfig`（`interfaces/hdi_service/include/battery_config.h`） | BatteryConfig与battery_config.json（配置声明） |
| GN declare_args | `battery.gni` | feature开关（config_policy/c_utils/hicollie） | GN构建系统 | BatteryConfig与battery_config.json（配置声明） |

## 跨仓HDI IDL引用

本仓实现跨仓 `drivers/interface/battery/` 定义的HDI接口，IDL定义不在本仓内展开，仅登记引用方式：

| IDL文件（跨仓） | 版本 | 本仓实现类 | 本仓依赖目标 | 条目 |
|---|---|---|---|---|
| `drivers/interface/battery/v2_0/IBatteryInterface.idl` | 2.0 | `BatteryInterfaceImpl` | `drivers_interface_battery:libbattery_stub_2.0` | BatteryInterfaceImpl（HDI接口实现侧） |
| `drivers/interface/battery/v2_0/IBatteryCallback.idl` | 2.0 | `BatteryInterfaceImpl`（回调注册侧） | `drivers_interface_battery:libbattery_stub_2.0` | BatteryInterfaceImpl（HDI接口实现侧） |
| `drivers/interface/battery/v2_0/Types.idl` | 2.0 | `BatteryInfo`、`ChargingLimit`、`BatteryHealthState`等类型 | `drivers_interface_battery:libbattery_stub_2.0` | BatteryInterfaceImpl（HDI接口实现侧） |

## 消费者视图

| API面 | 已知主要消费方 | 跨仓同步点（如有） |
|---|---|---|
| HDI接口实现侧（BatteryInterfaceImpl） | battery_manager 服务的 Battery HDI 客户端 | HDI IDL定义在跨仓 drivers/interface/battery，接口签名变更需跨仓同步 |
| sysfs数据读写（PowerSupplyProvider） | 本部件内部（BatteryInterfaceImpl、BatteryThread） | 无 |
| 配置声明（battery_config.json） | 本部件内部（BatteryConfig解析）；厂商可覆盖配置 | 无 |

## 稳定性与变更边界

- **自由演进**：`PowerSupplyProvider`、`BatteryConfig`、`BatteryThread` 等实现支撑类为仓内内部API，可随版本自由变更；`battery_config.json` 的JSON结构可按需扩展。
- **需跨仓同步**：`BatteryInterfaceImpl` 实现的HDI接口签名定义在跨仓 `drivers/interface/battery/v2_0/`，新增/修改HDI方法必须先在跨仓IDL中声明并生成stub，再在本仓实现；`battery.gni` 中的 feature 开关名称变更需同步 `bundle.json` 的 features 列表。
- **HDI版本化**：`IBatteryInterface` 当前实现版本为 V2_0；升级版本（如 V3_0）需新建IDL版本目录、生成新stub库、本仓新建对应实现类，旧版本实现保留兼容。
