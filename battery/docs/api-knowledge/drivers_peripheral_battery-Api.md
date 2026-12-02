# drivers_peripheral_battery API实体知识

按API组组织，每组一张五维表：**接口定义、语义与场景、规格与约束、知识关联、代码与符号**。路径相对仓根；本部件为HDI接口实现侧仓，HDI接口定义在跨仓 `drivers/interface/battery/`。

> 源码基线：`1fb34ef1367a321d7344b1ca8f1fbeb380964adc`。API分组与总览见 [api-inventory.md](api-inventory.md)；本页聚焦"对外契约"——HDI接口实现侧的方法语义与实现支撑类。

## BatteryInterfaceImpl（HDI接口实现侧）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/hdi_service/include/battery_interface_impl.h`（`libbattery_interface_service_2.0`） |
| 关键方法 | `Init()` — 初始化Provider/Config/Thread；`Register(const sptr<IBatteryCallback>& callback)` — 注册电池事件回调；`UnRegister()` — 注销回调；`ChangePath(const std::string& path)` — 切换sysfs根路径；`GetCapacity(int32_t& capacity)` — 获取电量百分比；`GetVoltage(int32_t& voltage)` — 获取电压（微伏）；`GetTemperature(int32_t& temperature)` — 获取温度（0.1°C）；`GetHealthState(BatteryHealthState&)` — 获取健康状态；`GetPluggedType(BatteryPluggedType&)` — 获取充电器类型；`GetChargeState(BatteryChargeState&)` — 获取充电状态；`GetPresent(bool&)` — 电池是否在位；`GetTechnology(std::string&)` — 获取电池技术；`GetTotalEnergy(int32_t&)` — 总容量（mAh）；`GetCurrentAverage(int32_t&)` — 平均电流（mA）；`GetCurrentNow(int32_t&)` — 当前电流（mA）；`GetRemainEnergy(int32_t&)` — 剩余容量（mAh）；`GetBatteryInfo(BatteryInfo& info)` — 获取全部电池信息；`SetChargingLimit(const std::vector<ChargingLimit>&)` — 设置充电限流/限压；`GetChargeType(ChargeType&)` — 获取充电类型；`SetBatteryConfig(const std::string& sceneName, const std::string& value)` — 按场景名设置充电配置；`GetBatteryConfig(const std::string& sceneName, std::string& value)` — 按场景名读取充电配置；`IsBatteryConfigSupported(const std::string& sceneName, bool& value)` — 检查场景配置是否支持 |
| 数据类型 | `BatteryInfo`（跨仓生成的 `ibattery_interface.h` 中定义，含capacity/voltage/temperature/healthState/pluggedType/chargeState/chargeCounter/curNow/curAverage/remainEnergy/totalEnergy/present/technology等字段）；`BatteryHealthState`（枚举0~6：UNKNOWN/GOOD/OVERHEAT/OVERVOLTAGE/COLD/DEAD/RESERVED）；`BatteryChargeState`（枚举0~4：NONE/ENABLE/DISABLE/FULL/RESERVED）；`BatteryPluggedType`（枚举0~4：NONE/AC/USB/WIRELESS/BUTT）；`ChargeType`（枚举0~6：NONE/WIRED_NORMAL/WIRED_QUICK/WIRED_SUPER_QUICK/WIRELESS_NORMAL/WIRELESS_QUICK/WIRELESS_SUPER_QUICK）；`ChargingLimit`（跨仓类型，含电流/电压限制）；`BatterydInfo`（`interfaces/include/batteryd_api.h`，内部数据结构，字段与BatteryInfo一一对应） |
| 获取方式 | HDF框架通过 `BatteryInterfaceImplGetInstance()`（`interfaces/hdi_service/src/battery_interface_impl.cpp` 中 `extern "C"` 工厂函数）创建实例并调用 `Init()`；HDF驱动Bind时通过 `IBatteryInterface::Get(true)` 获取实现，再由 `ObjectCollector` 包装为stub |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 实现跨仓 `IBatteryInterface` V2_0 的全部方法。查询类方法（Get*）同步从sysfs读取并返回，`HDF_SUCCESS`表示读取成功；`Register` 注册回调后，uevent事件经 `BatteryThread` 异步推送给回调方——`Register` 返回值是"受理成功"而非"已收到事件"；`SetChargingLimit`/`SetBatteryConfig` 为写操作，返回值表示写入是否成功 |
| 典型调用流程 | 客户端取 `IBatteryInterface` 代理 → 调用查询方法 → Stub分发到 `BatteryInterfaceImpl` → 委托 `PowerSupplyProvider` 读sysfs → 同步返回结果。事件流：BatteryThread epoll uevent → PowerSupplyProvider解析 → BatteryCallback推送 |
| 前置条件 | `Init()` 已成功执行（Provider路径初始化、Config解析、Thread启动）；sysfs power_supply节点存在且可读；`Register` 需在查询前调用以建立回调链（但查询方法不依赖回调） |
| 后置状态 | `Register` 成功后 `g_isHdiStart=true`，重复Register被忽略（仅首次生效）；`UnRegister` 清除回调并移除DeathRecipient；查询方法无副作用；`SetChargingLimit` 写入sysfs文件后限流生效 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无ohos.permission声明；HDI调用经HDF框架鉴权，消费方为系统服务battery_manager |
| 错误码 | 统一使用HDF错误码：`HDF_SUCCESS`(0)成功；`HDF_FAILURE`(-1)通用失败（如Provider为nullptr）；`HDF_ERR_INVALID_PARAM`(-3)参数无效（如callback为nullptr）；`HDF_ERR_MALLOC_FAIL`(-2)内存分配失败；`HDF_ERR_NOT_SUPPORT`(-7)场景配置不支持（如chargeSceneConfigMap为空或sceneName未找到）。错误码定义在HDF基础头文件 `hdf_base.h` |
| 线程与并发 | `mutex_` 保护Register/UnRegister；查询方法无锁（委托Provider，Provider内部有 `mutex_`）；BatteryThread为独立uevent监听线程，回调在该线程触发 |
| 容量与配额 | 单实例单回调（`batteryCallback_` 为单值，不支持多回调注册）；`g_isHdiStart` 全局标志确保Init仅执行一次 |
| 稳定性等级 | HDI版本化：实现 `IBatteryInterface` V2_0，接口签名由跨仓IDL冻结，变更需版本升级。详见 [api-conventions.md](api-conventions.md) |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | 跨仓 `drivers/interface/battery/v2_0/` 生成stub与接口头（`libbattery_stub_2.0`）；HDF框架（`hdf_core`）提供驱动注册与IPC分发 |
| 下游影响 | battery_manager 服务通过HDI客户端调用本实现获取电池数据；uevent事件经回调通知battery_manager触发状态更新与广播 |
| 平级关联 | `PowerSupplyProvider` 为本实现的数据源支撑；`BatteryConfig` 为场景配置支撑；`BatteryThread` 为事件监听支撑 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/hdi_service/include/battery_interface_impl.h` |
| 实现入口 | `interfaces/hdi_service/src/battery_interface_impl.cpp`（`BatteryInterfaceImplGetInstance` 工厂函数 + 全部方法实现） |
| IPC接口码/协议 | HDI Stub由跨仓生成的 `battery_interface_stub.h`（`drivers_interface_battery:libbattery_stub_2.0`）提供；驱动入口 `interfaces/hdi_service/src/battery_interface_driver.cpp`（moduleName为 `battery_interface_service`） |
| 测试参考 | `interfaces/hdi_service/test/unittest/src/hdi_interface_test.cpp`（接口测试）、`interfaces/hdi_service/test/systemtest/src/battery_sys_test.cpp`（系统测试）、`interfaces/hdi_service/test/fuzztest/batteryhdi_fuzzer/`（Fuzz测试） |

## PowerSupplyProvider（sysfs数据读写）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/hdi_service/include/power_supply_provider.h`（`libbattery_interface_service_2.0`） |
| 关键方法 | `InitPowerSupplySysfs()` — 初始化sysfs路径映射；`InitBatteryPath()` — 初始化电池/充电器/充类型节点路径；`ParseCapacity(int32_t*)` — 解析电量；`ParseVoltage(int32_t*)` — 解析电压；`ParseTemperature(int32_t*)` — 解析温度；`ParseHealthState(int32_t*)` — 解析健康状态（字符串转枚举）；`ParsePluggedType(int32_t*)` — 解析充电器类型；`ParseChargeState(int32_t*)` — 解析充电状态；`ParseChargeCounter(int32_t*)` — 解析充电计数；`ParsePresent(int8_t*)` — 解析在位状态；`ParseTechnology(std::string&)` — 解析电池技术；`ParseTotalEnergy/ParseCurrentAverage/ParseCurrentNow/ParseRemainEnergy(int32_t*)` — 解析能量/电流值；`ParseChargeType(int32_t*, std::string&)` — 解析充电类型（需chargeTypePath）；`GetBatteryInfo()` — 获取完整BatterydInfo（含uevent解析）；`ParseUeventToBatterydInfo(const char*, BatterydInfo*)` — 解析uevent消息到BatterydInfo；`SetChargingLimit(const std::vector<ChargingLimit>&, std::string&, std::string&)` — 写入限流/限压文件；`SetConfigByPath`、`GetConfigByPath`、`CheckPathExists` — 按路径读写配置/检查路径存在性 |
| 数据类型 | 内部枚举 `BatteryHealthState`/`BatteryChargeState`/`BatteryPluggedType`/`ChargeType`（与跨仓 `battery_info.h` 保持一致）；`BatterySysfsInfo`（内部结构体，保存各sysfs节点路径）；`BatterydInfo`（`interfaces/include/batteryd_api.h`） |
| 获取方式 | 由 `BatteryInterfaceImpl::Init()` 通过 `std::make_unique` 创建，作为 `powerSupplyProvider_` 成员持有 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 从Linux sysfs power_supply子系统读取电池数据，是BatteryInterfaceImpl全部查询方法的数据源。`Parse*` 方法读单个节点返回int/string；`GetBatteryInfo` 综合读uevent+多个节点返回完整信息；`SetChargingLimit` 写限流文件；`SetConfigByPath`/`GetConfigByPath` 支持场景化配置读写 |
| 典型调用流程 | `InitPowerSupplySysfs()` 遍历 sysfs power_supply 目录下节点 → `FormatSysfsPaths()` 填充 `BatterySysfsInfo` → 查询时 `ReadSysfsFile()` 读节点 → `ParseInt` 与枚举转换 → 返回结果 |
| 前置条件 | sysfs power_supply 节点已挂载（如 /sys/class/power_supply/battery、/sys/class/power_supply/charger 等）；`InitBatteryPath()` 已执行 |
| 后置状态 | 读操作无副作用；写操作（SetChargingLimit/SetConfigByPath）直接写sysfs文件，生效于硬件充电芯片 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无（sysfs节点由内核权限控制，HDF进程需有读写权限） |
| 错误码 | `HDF_SUCCESS` 成功；`HDF_FAILURE` 读文件失败；枚举转换失败时返回默认值0（UNKNOWN/NONE） |
| 线程与并发 | `mutex_` 保护sysfs读写；BatteryThread在独立线程调用 `GetBatteryInfo`/`ParseUeventToBatterydInfo` |
| 容量与配额 | 无硬性配额；sysfs路径长度受 `PATH_MAX` 限制 |
| 稳定性等级 | 自由演进：本部件内部实现支撑类，无对外兼容承诺 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | Linux内核 power_supply子系统（sysfs节点）；`BatteryConfig` 提供charger路径与chargeScene配置 |
| 下游影响 | 为 `BatteryInterfaceImpl` 全部查询方法提供数据；为 `BatteryThread` 的uevent解析提供方法 |
| 平级关联 | `BatteryConfig` 提供chargeScene路径映射，配合 `SetConfigByPath` 实现场景化配置 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/hdi_service/include/power_supply_provider.h` |
| 实现入口 | `interfaces/hdi_service/src/power_supply_provider.cpp` |
| IPC接口码/协议 | 无（纯进程内调用） |
| 测试参考 | `interfaces/hdi_service/test/unittest/src/hdi_service_test.cpp`（Provider方法测试） |

## BatteryConfig与battery_config.json（配置声明）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/hdi_service/include/battery_config.h`（`libbattery_interface_service_2.0`）；配置文件 `interfaces/hdi_service/profile/battery_config.json` |
| 关键方法 | `BatteryConfig::GetInstance()` — 单例获取；`ParseConfig()` — 解析battery_config.json；`GetLightConfig()` — 获取灯效配置（beginSoc/endSoc/rgb）；`GetChargerConfig()` — 获取充电器路径配置（currentPath/voltagePath/chargeTypePath）；`GetChargeSceneConfigMap()` — 获取场景配置映射（support/get/set路径）；`GetUeventList()` — 获取uevent事件映射 |
| 数据类型 | `LightConfig`（beginSoc/endSoc/rgb）；`ChargerConfig`（currentPath/voltagePath/chargeTypePath）；`ChargeSceneConfig`（supportPath/type/expectValue/getPath/setPath）；`UeventMap`（map<string, vector<pair<string,string>>>） |
| 获取方式 | `BatteryConfig::GetInstance()` 单例，在 `BatteryInterfaceImpl::Init()` 中调用 `ParseConfig()` |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 解析 `battery_config.json` 配置文件，为BatteryInterfaceImpl提供charger路径与charge_scene场景映射。charge_scene配置驱动 `SetBatteryConfig`/`GetBatteryConfig`/`IsBatteryConfigSupported` 三个HDI方法的路由——按sceneName查找对应get/set/support路径 |
| 典型调用流程 | `Init()` → `BatteryConfig::GetInstance().ParseConfig()` → cJSON解析JSON → 填充lightConfig_/chargerConfig_/chargeSceneConfigMap_/ueventMap_ → 后续HDI方法按需查询 |
| 前置条件 | `battery_config.json` 存在且为合法JSON；cJSON库可用 |
| 后置状态 | 配置解析后常驻内存（单例），进程生命周期内不重新加载 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无 |
| 错误码 | `ParseConfig()` 返回bool（true成功）；配置缺失时对应Get方法返回空容器/默认值 |
| 线程与并发 | `mutex_` 保护单例创建；解析后只读访问无需加锁 |
| 容量与配额 | 无硬性配额 |
| 稳定性等级 | 自由演进：JSON结构与内部解析类可随版本变更；`battery_config.json` 的JSON字段可扩展，但已用字段名应保持向后兼容以适配厂商配置 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | cJSON库；配置文件由 `interfaces/hdi_service/profile/BUILD.gn` 安装到chipset镜像 |
| 下游影响 | `BatteryInterfaceImpl` 的charger路径查询与场景配置路由依赖本配置；uevent映射供 `BatteryThread` 使用 |
| 平级关联 | `battery.gni` 中的 `drivers_peripheral_battery_feature_config_policy` 控制是否启用config_policy部件（启用后可从配置策略路径加载覆盖配置） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/hdi_service/include/battery_config.h` |
| 实现入口 | `interfaces/hdi_service/src/battery_config.cpp` |
| 配置文件 | `interfaces/hdi_service/profile/battery_config.json` |
| IPC接口码/协议 | 无（纯进程内调用） |
| 测试参考 | `interfaces/hdi_service/test/unittest/src/hdi_battery_config_test.cpp`（配置解析测试） |
