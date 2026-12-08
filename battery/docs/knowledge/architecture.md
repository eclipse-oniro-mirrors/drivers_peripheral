# drivers_peripheral_battery 架构说明

> 本文描述静态结构：分层、目录、数据模型、构建元数据。运行动态机制见 [battery-Technology.md](battery-Technology.md)，业务背景见 [business-context.md](business-context.md)，实体职责见 [battery-Entity.md](battery-Entity.md)。

## 总体架构

### 分层结构

```plantuml
@startuml
package "HDF 驱动入口层\n(interfaces/hdi_service/src/battery_interface_driver.cpp)" {
  [HdfBatteryInterfaceDriverEntry\nmoduleName="battery_interface_service"] as DRV
  [HdfBatteryInterfaceHost\n{IDeviceIoService, sptr<IRemoteObject> stub}] as HOST
  [BatteryInterfaceDriverDispatch\nSbufToParcel → stub->SendRequest] as DISP
}

package "HDI 接口实现层\n(interfaces/hdi_service/src/battery_interface_impl.cpp)" {
  [BatteryInterfaceImpl : IBatteryInterface V2_0\n21 个 HDI 方法] as IMPL
  [BatteryDeathRecipient\n: IRemoteObject::DeathRecipient] as DEATH
}

package "sysfs provider 层\n(interfaces/hdi_service/src/power_supply_provider.cpp)" {
  [PowerSupplyProvider\n节点枚举/Parse*/读写/缓存] as PROV
  [BatterySysfsInfo\n12 条 sysfs 路径] as SYSFS
  [g_batteryInfo\n全局缓存 BatterydInfo] as CACHE
}

package "配置管理层\n(interfaces/hdi_service/src/battery_config.cpp)" {
  [BatteryConfig : NoCopyable\n单例 + cJSON 解析] as CFG
  [charge_config.json\n(可选拆分配置)] as SPLIT
  [battery_config.json\n(light/charger/charge_scene/uevent)] as JSON
}

package "线程模型层\n(interfaces/hdi_service/src/battery_thread.cpp)" {
  [BatteryThread\nepoll + netlink uevent] as THR
  [UeventCallback\nrecv → MatchPowerUevent] as UCB
  [LoopingThreadEntry\nepoll_wait 事件循环] as LOOP
}

package "utils 层\n(utils/)" {
  [BatteryXCollie\n看门狗(HICOLLIE_ENABLE)] as XCL
  [battery_log.h\nBATTERY_HILOG* 宏] as LOG
  [hdf_battery_json_utils.h\nJSON 校验] as JUT
}

DRV --> HOST : Bind\n(battery_interface_driver.cpp:61)
HOST --> DISP : ioService.Dispatch\n(:73)
DISP --> IMPL : stub->SendRequest\n(:53)
IMPL --> PROV : Parse*/GetBatteryInfo/SetChargingLimit\n(battery_interface_impl.cpp:115 等)
IMPL --> CFG : GetChargerConfig/GetChargeSceneConfigMap\n(:231, :269)
IMPL --> THR : loop_->StartThread/InitCallback\n(:70, :66)
IMPL --> DEATH : AddBatteryDeathRecipient\n(:91)
IMPL --> XCL : BatteryXCollie 护栏\n(:261, :287, :316)
THR --> PROV : provider_->UpdateInfoByReadSysFile\n(battery_thread.cpp:194)
THR --> CFG : GetUeventList\n(battery_thread.cpp:122)
THR --> LOG : BATTERY_HILOG*\n(:45, :181)
PROV --> SYSFS : FormatSysfsPaths\n(power_supply_provider.cpp:255)
PROV --> CACHE : CopyBatteryInfo → g_batteryInfo\n(:531)
PROV --> JUT : IsValidJson* (间接经 CFG)
CFG --> JSON : GetOneCfgFile + OpenFile\n(battery_config.cpp:81, :151)
CFG --> SPLIT : 可选先解析拆分文件\n(:90)
@enduml
```

要点：

- **双库构建**：产出两个共享库——`libbattery_interface_service_2.0`（HDI 实现主体，含 impl/provider/config/thread/utils）与 `libbattery_driver`（HDF 驱动入口，仅 battery_interface_driver.cpp），二者经 HDF 框架间接组装（interfaces/hdi_service/BUILD.gn:16-73、:77-119）。
- **驱动入口与接口实现分离**：`HdfBatteryInterfaceHost` 持有 `IDeviceIoService` 与 IPC `stub`（battery_interface_driver.cpp:25-28），Dispatch 把 HdfSBuf 转 MessageParcel 后透传给 stub（:31-54），实现层不感知 HDF 协议细节。
- **全局缓存 + 按需读取双通道**：uevent 线程通过 `UpdateInfoByReadSysFile` 刷新全局 `g_batteryInfo`（power_supply_provider.cpp:947-951）；HDI 方法侧每个 `Parse*` 独立读 sysfs，`GetBatteryInfo` 则走 `UpdateInfoByReadSysFile` 全量拉取（battery_interface_impl.cpp:201-226）。
- **文件描述符缓存**：`ReadSysfsFile` 首次 open 后缓存 fd 到 `nodeCacheFiles_`（power_supply_provider.cpp:284-326），后续用 `pread` 复用，析构时 `fdsan_close_with_tag` 统一回收（:82-91）。
- **配置三级兜底**：`GetOneCfgFile`（config_policy）→ `/vendor/etc/battery/battery_config.json`（VENDOR）→ 空路径跳过（battery_config.cpp:78-122）。

### 目录结构

| 目录 | 职责 |
|---|---|
| interfaces/include/ | 跨层共享数据结构头文件：`batteryd_api.h`（BatterydInfo 结构体，:22-39） |
| interfaces/hdi_service/include/ | HDI 实现层头文件：`battery_interface_impl.h`（IBatteryInterface V2_0 实现）、`power_supply_provider.h`（sysfs 读写）、`battery_config.h`（配置管理）、`battery_thread.h`（uevent 线程） |
| interfaces/hdi_service/src/ | 实现源码：`battery_interface_impl.cpp`（HDI 方法落地）、`power_supply_provider.cpp`（sysfs 解析核心，1143 行）、`battery_config.cpp`（JSON 配置解析）、`battery_thread.cpp`（epoll uevent 线程）、`battery_interface_driver.cpp`（HDF 驱动入口） |
| interfaces/hdi_service/profile/ | 运行态配置：`battery_config.json`（light/temperature/soc/charger/charge_scene/uevent 六段）+ `BUILD.gn`（prebuilt_etc 安装到 `/vendor/etc/battery/`） |
| interfaces/hdi_service/test/ | 测试目录：`unittest/`（test_hdisrv + hdi_unittest_battery）、`systemtest/`（battery_sys_test）、`fuzztest/`（batteryhdi_fuzzer + batteryhdistub_fuzzer） |
| utils/include/ | 跨文件公共工具头：`battery_log.h`（HILOG 宏 + 域/标签枚举）、`battery_xcollie.h`（看门狗封装）、`hdf_battery_json_utils.h`（cJSON 校验工具） |
| utils/ | 工具实现：`battery_xcollie.cpp`（XCollie SetTimer/CancelTimer，HICOLLIE_ENABLE 门控） |
| battery.gni | 编译开关：3 个 declare_args（config_policy=true、c_utils=true、hicollie=false） |
| bundle.json | 部件元数据：name=`drivers_peripheral_battery`、subsystem=`hdf`、adapted_system_type=[standard, small] |
| BUILD.gn | 顶层 group `battery_entry`，聚合到 `interfaces/hdi_service:hdf_battery` |

构建元数据详情：

- **bundle.json**（bundle.json:1-48）：部件名 `@ohos/drivers_peripheral_battery`，version 3.1，subsystem `hdf`，适配 standard+small 系统，ROM 600KB / RAM 7400KB；deps.components 含 `bounds_checking_function`、`cJSON`、`c_utils`、`config_policy`、`drivers_interface_battery`、`hdf_core`、`hicollie`、`hilog`、`ipc`；build.sub_component 指向 `//drivers/peripheral/battery:battery_entry`；test 含 unittest/systemtest/fuzzer 三组。
- **battery.gni**（battery.gni:14-18）：3 个 declare_args 开关——`drivers_peripheral_battery_feature_config_policy=true`（config_policy 依赖）、`drivers_peripheral_battery_feature_c_utils=true`（c_utils + bounds_checking_function 依赖）、`drivers_peripheral_battery_feature_hicollie=false`（hicollie 看门狗，默认关，BUILD.gn 注释称 "xcollie has a bug, disable it"，interfaces/hdi_service/BUILD.gn:57）。
- **interfaces/hdi_service/BUILD.gn**（:16-127）：两个 ohos_shared_library——`libbattery_interface_service_2.0`（源集 5 文件：battery_xcollie.cpp + battery_config.cpp + battery_interface_impl.cpp + battery_thread.cpp + power_supply_provider.cpp；sanitize cfi+cfi_cross_dso；branch_protector_ret=pac_ret）与 `libbattery_driver`（源集 1 文件：battery_interface_driver.cpp；shlib_type="hdi"）；group `hdf_battery` 聚合两库 + `profile:battery_config`。

## 关键数据结构

### 核心信息模型

- `BatterydInfo`（interfaces/include/batteryd_api.h:22-39）：电池信息的统一内部表示，16 个字段——`capacity_`、`voltage_`、`temperature_`、`healthState_`、`pluggedType_`、`pluggedMaxCurrent_`、`pluggedMaxVoltage_`、`chargeState_`、`chargeCounter_`、`totalEnergy_`、`curAverage_`、`curNow_`、`remainEnergy_`、`present_`(int8_t)、`technology_`(string)、`uevent_`(string)。注释标注 "Keep it same as the inner kit battery_info.h"（:21），与上层 SA 的 BatteryInfo 字段一一对应。全局实例 `g_batteryInfo`（power_supply_provider.cpp:63）。
- `BatteryInfo`（HDI 仓 v2_0/types.h，由 drivers_interface_battery 提供）：HDI 跨进程传输的电池信息结构体，BatteryInterfaceImpl::GetBatteryInfo 与 BatteryThread::UpdateBatteryInfo 中做 BatterydInfo→BatteryInfo 字段拷贝（battery_interface_impl.cpp:208-223、battery_thread.cpp:195-209）。

### sysfs 路径模型

`BatterySysfsInfo`（power_supply_provider.h:107-122）：PowerSupplyProvider 私有结构，持有 12 条 sysfs 节点路径 + uevent 路径：

| 字段 | sysfs 子节点 | 格式化位置 |
|---|---|---|
| capacityPath | capacity | power_supply_provider.cpp:258 |
| voltagePath | voltage_now | :260 |
| temperaturePath | temp | :262 |
| healthStatePath | health | :264 |
| chargeStatePath | status | :266 |
| presentPath | present | :268 |
| chargeCounterPath | charge_counter | :270 |
| technologyPath | technology | :272 |
| totalEnergyPath | charge_full | :274 |
| curAveragePath | current_avg | :276 |
| curNowPath | current_now | :278 |
| remainEnergyPath | charge_now | :280 |

路径格式为 `"{basePath}/{nodeName}/{subNode}"`，basePath 默认 `/sys/class/power_supply`（:42），nodeName 由 `TraversalNode` 扫描 power_supply 目录下子文件夹确定（:665-707）。

### 配置数据模型（battery_config.json → 内存）

| 结构 | 定义 | 说明 |
|---|---|---|
| LightConfig | battery_config.h:36-40 | beginSoc、endSoc、rgb（uint32_t，R<<16 \| G<<8 \| B），从 light 段解析 |
| ChargerConfig | battery_config.h:42-46 | currentPath、voltagePath、chargeTypePath，从 charger 段解析，指向 `/data/service/el0/battery/` 下三个限值文件 |
| ChargeSceneConfig | battery_config.h:48-54 | supportPath、type（"dir"/"file"）、expectValue、getPath、setPath，从 charge_scene 段解析 |
| UeventMap | battery_config.h:33 | `map<string, vector<pair<string, string>>>`，uevent 段解析产物，key=子系统名、value={正则匹配式→动作} |
| StringEnumMap | power_supply_provider.cpp:65-68 | 字符串→枚举值映射表，供 HealthStateEnumConverter/ChargeStateEnumConverter/PluggedTypeEnumConverter/ChargeTypeEumConverter 使用 |
| BatteryAssigner | power_supply_provider.cpp:70-74 | uevent key→赋值函数指针表，ParseUeventToBatterydInfo 驱动（:488-502） |

### 枚举模型（PowerSupplyProvider 内部，与 HDI 枚举对齐）

| 枚举 | 值域 | 定义位置 |
|---|---|---|
| BatteryHealthState | UNKNOWN=0 / GOOD / OVERHEAT / OVERVOLTAGE / COLD / DEAD / RESERVED（7 值） | power_supply_provider.h:35-43 |
| BatteryChargeState | NONE=0 / ENABLE / DISABLE / FULL / RESERVED（5 值） | :46-52 |
| BatteryPluggedType | NONE=0 / AC / USB / WIRELESS / BUTT（5 值） | :55-61 |
| ChargeType | NONE=0 / WIRED_NORMAL / WIRED_QUICK / WIRED_SUPER_QUICK / WIRELESS_NORMAL / WIRELESS_QUICK / WIRELESS_SUPER_QUICK（7 值） | :64-72 |
| EventType | EVENT_UEVENT_FD / EVENT_TIMER_FD | battery_thread.h:32-35 |

## 架构图（配置视角）

```plantuml
@startuml
file "battery_config.json\n(installed to /vendor/etc/battery/)" as JSON
file "charge_config.json\n(可选拆分, /vendor/etc/battery/)" as SPLIT
card "light 段\nlow/normal/high\n{soc:[begin,end], rgb:[R,G,B]}" as LIGHT
card "charger 段\ncurrent_limit.path / voltage_limit.path / type.path" as CHG
card "charge_scene 段\nwireless: {support/get/set}.path" as SCENE
card "uevent 段\nSUBSYSTEM=hw_power:\n BATTERY_UNDER_VOLTAGE=N → action" as UEV
card "temperature 段\nhigh=680, low=-500" as TEMP
card "soc 段\nshutdown/critical/warning/low/normal/high/full" as SOC

JSON --> LIGHT
JSON --> CHG
JSON --> SCENE
JSON --> UEV
JSON --> TEMP
JSON --> SOC
SPLIT ..> SCENE : 可选先解析\n(battery_config.cpp:90-98)
SPLIT ..> UEV : 可选先解析

LIGHT ..> "BatteryConfig::lightConfig_\n(vector<LightConfig>)" : ParseLightConfig
CHG ..> "BatteryConfig::chargerConfig_\n(ChargerConfig)" : ParseChargerConfig
SCENE ..> "BatteryConfig::chargeSceneConfigMap_\n(map<string,ChargeSceneConfig>)" : ParseChargeSceneConfig
UEV ..> "BatteryConfig::ueventMap_\n(UeventMap)" : ParseUeventConfig
@enduml
```

加载顺序（battery_config.cpp:78-122）：`ParseConfig` → `GetOneCfgFile` 定位 battery_config.json（config_policy 产品覆盖优先）→ 尝试打开 charge_config.json 拆分文件 → 若拆分文件存在则先 `ParseConfSplit`（charge_scene + uevent）再 `ParseConfInner`（light + charger）；若不存在则合并解析 `ParseConfInner` + `ParseConfSplit`。配置路径兜底链：`GetOneCfgFile`（config_policy）→ `VENDOR_BATTERY_CONFIG_PATH`（`/vendor/etc/battery/battery_config.json`，:30）→ 空路径（:32）。`ParseConfig` 被 `BatteryInterfaceImpl::Init`（battery_interface_impl.cpp:57）、`PowerSupplyProvider::InitChargerSysfs`（power_supply_provider.cpp:646）、`BatteryThread::InitUevent`（battery_thread.cpp:121）三处调用，单例模式保证只解析一次（battery_config.h:55、:83-84）。
