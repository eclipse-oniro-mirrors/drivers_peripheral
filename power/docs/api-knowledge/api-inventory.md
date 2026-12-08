# drivers_peripheral_power API清单

本模块全部对外API面的盘点。本部件为HDI接口实现侧仓，含A3 HDI接口实现与A8配置声明两类API面，共4个API组；HDI接口定义在跨仓 `drivers/interface/power/`，本仓负责实现 `IPowerInterface` V1_4（继承V1_3）。

> 源码基线：`1fb34ef1367a321d7344b1ca8f1fbeb380964adc`。每组的契约详情见 [API实体知识](drivers_peripheral_power-Api.md)；本页只回答"有什么、给谁用、多稳定"。

## API分类总览

| API类别 | 覆盖内容（目录/头文件） | 主要消费者 | 稳定性 | 详细条目 |
|---|---|---|---|---|
| HDI接口（实现侧） | `interfaces/hdi_service/src/power_interface_impl.h` | power_manager 服务（HDI客户端） | HDI版本化 | PowerInterfaceImpl（HDI接口实现侧） |
| HDI接口（实现支撑） | `interfaces/hdi_service/src/running_lock_impl.h` | 本部件内部（PowerInterfaceImpl） | 自由演进 | RunningLockImpl（运行锁实现） |
| HDI接口（实现支撑） | `interfaces/hdi_service/src/hibernate.h` | 本部件内部（PowerInterfaceImpl） | 自由演进 | Hibernate（S4休眠，条件编译） |
| 配置声明格式 | `interfaces/hdi_service/profile/power_config.json`、`etc/para/power.para`、`power.gni` | 配置编写者/本部件解析方 | 自由演进 | PowerConfig与配置声明（配置声明） |

## 各API面明细

### 1. HDI接口（实现侧）

| 头文件 | 库（BUILD.gn目标） | 接口组/类 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `interfaces/hdi_service/src/power_interface_impl.h` | `libpower_interface_service_1.4` | `PowerInterfaceImpl`（implements `IPowerInterface` V1_4） | 实现休眠/唤醒、运行锁管理、系统dump、场景配置等HDI接口 | PowerInterfaceImpl（HDI接口实现侧） |

### 2. HDI接口（实现支撑）

| 头文件 | 库（BUILD.gn目标） | 接口组/类 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `interfaces/hdi_service/src/running_lock_impl.h` | `libpower_interface_service_1.4` | `RunningLockImpl` | 管理运行锁计数、超时、内核wake_lock写入 | RunningLockImpl（运行锁实现） |
| `interfaces/hdi_service/src/hibernate.h` | `libpower_interface_service_1.4`（条件编译） | `Hibernate` | S4休眠（swap文件创建、resume offset写入） | Hibernate（S4休眠，条件编译） |

### 3. 配置声明格式

| 格式 | 典型文件位置 | 声明对象 | 解析方 | 条目 |
|---|---|---|---|---|
| JSON | `interfaces/hdi_service/profile/power_config.json` | scene场景配置（get/set路径） | `PowerConfig`（`interfaces/hdi_service/src/power_config.h`） | PowerConfig与配置声明（配置声明） |
| para | `etc/para/power.para` | 系统参数（swap文件路径） | init系统参数服务 | PowerConfig与配置声明（配置声明） |
| GN declare_args | `power.gni` | feature开关（wakeup_cause_path/suspend_with_tag/enable_s4等11项） | GN构建系统 | PowerConfig与配置声明（配置声明） |

## 跨仓HDI IDL引用

本仓实现跨仓 `drivers/interface/power/` 定义的HDI接口，IDL定义不在本仓内展开，仅登记引用方式：

| IDL文件（跨仓） | 版本 | 本仓实现类 | 本仓依赖目标 | 条目 |
|---|---|---|---|---|
| `drivers/interface/power/v1_4/IPowerInterface.idl` | 1.4（继承1.3，新增ForceSuspendEx） | `PowerInterfaceImpl` | `drivers_interface_power:libpower_stub_1.4` | PowerInterfaceImpl（HDI接口实现侧） |
| `drivers/interface/power/v1_3/IPowerInterface.idl` | 1.3（继承1.2） | `PowerInterfaceImpl` | `drivers_interface_power:libpower_stub_1.3` | PowerInterfaceImpl（HDI接口实现侧） |
| `drivers/interface/power/v1_2/IPowerInterface.idl` | 1.2 | `PowerInterfaceImpl`（继承方法） | `drivers_interface_power:libpower_stub_1.2` | PowerInterfaceImpl（HDI接口实现侧） |
| `drivers/interface/power/v1_3/IPowerHdiCallbackExt.idl` | 1.3 | `PowerInterfaceImpl`（Ext回调注册侧） | `drivers_interface_power:libpower_stub_1.3` | PowerInterfaceImpl（HDI接口实现侧） |

## 消费者视图

| API面 | 已知主要消费方 | 跨仓同步点（如有） |
|---|---|---|
| HDI接口实现侧（PowerInterfaceImpl） | power_manager 服务的 Power HDI 客户端 | HDI IDL定义在跨仓 drivers/interface/power，接口签名变更需跨仓同步 |
| 运行锁实现（RunningLockImpl） | 本部件内部（PowerInterfaceImpl） | 无 |
| S4休眠（Hibernate） | 本部件内部（PowerInterfaceImpl） | swap文件路径由 `etc/para/power.para` 的 `const.hdi_power.swap_file_path` 定义 |
| 配置声明（power_config.json、power.para） | 本部件内部（PowerConfig解析）；init系统参数服务读取para | 无 |

## 稳定性与变更边界

- **自由演进**：`RunningLockImpl`、`Hibernate`、`PowerConfig`、`SystemOperation` 等实现支撑类为仓内内部API，可随版本自由变更；`power_config.json` 的JSON结构与 `power.para` 的参数可按需扩展。
- **需跨仓同步**：`PowerInterfaceImpl` 实现的HDI接口签名定义在跨仓 `drivers/interface/power/v1_2/` 与 `drivers/interface/power/v1_3/`，新增/修改HDI方法必须先在跨仓IDL中声明并生成stub，再在本仓实现；`power.gni` 中的 feature 开关名称变更需同步 `bundle.json` 的 features 列表。
- **HDI版本化**：`IPowerInterface` 当前实现版本为 V1_4（继承V1_3的全部方法并新增ForceSuspendEx）；升级版本需新建IDL版本目录、生成新stub库、本仓新建对应实现类，旧版本实现保留兼容。
- **条件编译特性**：`drivers_peripheral_power_suspend_with_tag` 控制带标签休眠与Ext回调；`drivers_peripheral_power_enable_s4` 控制S4休眠（Hibernate类）；`drivers_peripheral_power_wakeup_cause_path` 控制唤醒原因读取。这些feature开关改变API行为，非仅编译裁剪。
