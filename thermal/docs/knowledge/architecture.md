# drivers_peripheral_thermal 架构说明

> 本文描述静态结构：分层、目录、数据模型。运行动态机制见 [thermal-Technology.md](thermal-Technology.md)，业务背景见 [business-context.md](business-context.md)，编码规范见 [coding-standards.md](coding-standards.md)，术语见 [glossary.md](glossary.md)，实体清单见 [thermal-Entity.md](thermal-Entity.md)。
>
> 仓根目录：`drivers/peripheral/thermal/`（git hash：7970145eb4e6ecba8d8fd65ef7bda19f97239c50）。本文所有源码路径相对 `thermal/` 子目录。

## 总体架构

### 分层结构

```plantuml
@startuml
package "HDF 驱动入口层" {
  [HdfThermalInterfaceDriverEntry\nmoduleName="thermal_interface_service"\nHDF_INIT(g_thermalinterfaceDriverEntry)] as DRV
  [HdfThermalInterfaceHost\n{IDeviceIoService, sptr<IRemoteObject> stub}] as HOST
}

package "HDI 接口实现层 (libthermal_interface_service_1.1)" {
  [ThermalInterfaceImpl\n: IThermalInterface] as IMPL
  [ThermalInterfaceImplGetInstance\nextern "C" 工厂] as FACTORY
}

package "thermal zone 管理层" {
  [ThermalZoneManager\nsysfs 枚举+温度采集+上报分发] as ZONE
}

package "配置管理层" {
  [ThermalHdfConfig\n单例·XML 解析] as CFG
  [BaseInfoConfig] as BASECFG
  [SensorInfoConfig] as SENCFG
  [IsolateInfoConfig] as ISOCFG
  [thermal_hdi_config.xml] as XML
}

package "缓解动作层 (mitigation)" {
  [ThermalDeviceMitigation\nCpuRequest/GpuRequest/ChargerRequest/IsolateCpu] as MIT
}

package "定时器/采集调度层" {
  [ThermalHdfTimer\n轮询线程·reportTime·DFX 节拍] as TIMER
}

package "模拟节点层" {
  [ThermalSimulationNode\nsensor/cooling 节点创建] as SIM
}

package "DFX 层" {
  [ThermalDfx\n温控日志文件+压缩+HiSysEvent] as DFX
}

package "utils 层" {
  [ThermalHdfUtils\nReadNode/ReadNodeToInt/GetMaxCommonDivisor] as UTILS
  [thermal_log.h\nTHERMAL_HILOG* 宏] as LOG
}

package "上层消费方" {
  [thermal_manager SA 3303\n(Proxy 调 HDI)] as SA
}

SA -[#blue,dashed]-> IMPL : HDI IPC (IThermalInterface)
DRV --> HOST : Bind
HOST --> IMPL : ObjectCollector\nGetOrNewObject
FACTORY --> IMPL : new ThermalInterfaceImpl
IMPL --> CFG : ThermalHDIConfigInit(path)
IMPL --> SIM : NodeInit()
IMPL --> ZONE : Init/CalculateMaxCd/UpdateThermalZoneData
IMPL --> TIMER : SetSimluationFlag()
IMPL --> MIT : SetFlag(simulation)
CFG --> XML : xmlReadFile
CFG --> BASECFG
CFG --> SENCFG
CFG --> ISOCFG
ZONE --> CFG : GetPollingConfig()
ZONE --> UTILS : ReadNode/ReadNodeToInt
TIMER --> ZONE : ReportThermalZoneData
TIMER --> DFX : DoWork
ZONE --> SA : thermalCb_->OnThermalDataEvent
MIT --> UTILS : WriteSysfsFile→sysfs
@enduml
```

要点：

- **驱动入口与接口实现分离**：`thermal_interface_driver.cpp` 负责向 HDF 框架注册驱动（`HDF_INIT`，thermal_interface_driver.cpp:116），通过 `IThermalInterface::Get(true)` 获取实现实例（thermal_interface_driver.cpp:74），再用 `ObjectCollector` 包装成 IPC stub（thermal_interface_driver.cpp:81-82）；实际 HDI 方法落地在 `ThermalInterfaceImpl`（thermal_interface_impl.h:26）。
- **配置驱动一切**：温区路径、轮询间隔、限频节点路径、模拟开关均来自 `thermal_hdi_config.xml`，由 `ThermalHdfConfig` 单例解析（thermal_hdf_config.h:49-57），代码不含产品级硬编码（AGENTS.md:144-145）。
- **采集与执行解耦**：`ThermalZoneManager` 只负责读温度和上报（thermal_zone_manager.h:46），`ThermalDeviceMitigation` 只负责写限频节点（thermal_device_mitigation.h:26），两者经 `ThermalInterfaceImpl` 编排（thermal_interface_impl.cpp:117-188）。
- **全局静态组件拓扑**：`ThermalInterfaceImpl` 的 `Init()` 创建 4 个全局 `static` 组件——`simulation_`、`thermalZoneMgr_`、`mitigation_`、`hdfTimer_`（thermal_interface_impl.cpp:42-46），通过 `ThermalInterfaceImplGetInstance` 工厂触发（thermal_interface_impl.cpp:48-51）。

### 目录结构

| 目录 | 职责 |
|---|---|
| interfaces/hdi_service/include/ | 全部头文件：thermal_interface_impl.h、thermal_zone_manager.h、thermal_hdf_config.h、thermal_device_mitigation.h、thermal_hdf_timer.h、thermal_hdf_utils.h、thermal_simulation_node.h、thermal_dfx.h、base_info_config.h、sensor_info_config.h、isolate_info_config.h、thermal_log.h |
| interfaces/hdi_service/src/ | 全部实现文件（11 个 .cpp）：thermal_interface_impl.cpp、thermal_interface_driver.cpp、thermal_zone_manager.cpp、thermal_hdf_config.cpp、thermal_device_mitigation.cpp、thermal_hdf_timer.cpp、thermal_hdf_utils.cpp、thermal_simulation_node.cpp、thermal_dfx.cpp、base_info_config.cpp、sensor_info_config.cpp、isolate_info_config.cpp |
| interfaces/hdi_service/profile/ | thermal_hdi_config.xml（温区/轮询/限频/tracing/isolate 配置）+ BUILD.gn（prebuilt_etc 安装到 /vendor/etc/thermal_config/） |
| interfaces/hdi_service/BUILD.gn | 编译目标：libthermal_interface_service_1.1（11 源文件）、libthermal_driver（1 源文件）、group hdf_thermal（:16-129） |
| etc/ | thermal.para（persist.thermal.log.* 参数默认值）+ thermal.para.dac（参数 DAC 权限）+ BUILD.gn（prebuilt_etc 安装到 /vendor/etc/param/） |
| test/unittest/ | HDF HDI 单测：hdf_thermal_hdi_test.cpp、hdf_thermal_log_test.cpp |
| test/fuzztest/thermalhdistub_fuzzer/ | HDI stub fuzzer：thermalhdistub_fuzz.cpp |
| thermal.gni | 4 个 declare_args 特性开关（:15-20） |
| bundle.json | 部件元数据：名称、版本、子系统、依赖、特性（:1-51） |
| thermal.yaml | HiSysEvent schema：FILEMANAGEMENT 域 USER_DATA_SIZE 事件（:14-22） |
| BUILD.gn（根） | group thermal_entry 聚合入口（:14-15） |

### 构建元数据

- **bundle.json**：部件名 `@ohos/drivers_peripheral_thermal`（bundle.json:2），版本 3.1（:4），子系统 `hdf`（:14），适配系统 standard+small（:15），ROM 610KB / RAM 7500KB（:16-17）；deps.components 共 12 项：bounds_checking_function、c_utils、config_policy、drivers_interface_thermal、init、ipc、hdf_core、hilog、hisysevent、hitrace、libxml2、zlib（:25-38）；build.sub_component 两个入口：`//drivers/peripheral/thermal:thermal_entry` 与 `//drivers/peripheral/thermal/etc:param_files`（:41-44）。
- **thermal.gni**：4 个 declare_args 开关（thermal.gni:15-20）：
  | 开关 | 默认值 | 控制作用 |
  |---|---|---|
  | `drivers_peripheral_thermal_feature_config_policy` | `true` | 定义 `HAS_THERMAL_CONFIG_POLICY_PART`，启用 config_policy 的 `GetOneCfgFile` 三级兜底（BUILD.gn:57-60） |
  | `drivers_peripheral_thermal_feature_c_utils` | `true` | 引入 c_utils + bounds_checking_function（BUILD.gn:51-56） |
  | `drivers_peripheral_thermal_feature_datasize_hisysevent_enable` | `false` | 定义 `DATA_SIZE_HISYSEVENT_ENABLE`，启用 `HiSysEventWrite` 数据量上报（BUILD.gn:61-64） |
  | `drivers_peripheral_thermal_feature_hitrace` | `true` | 定义 `THERMAL_HITRACE_ENABLE`，引入 hitrace_meter 打点（BUILD.gn:65-68） |
- **编译目标**：`libthermal_interface_service_1.1`（11 源文件，BUILD.gn:16-82，sanitize cfi+cross_dso，pac_ret）、`libthermal_driver`（1 源文件，shlib_type="hdi"，BUILD.gn:86-121），二者 install_images 为 `chipset_base_dir`（vendor 分区）。
- **thermal.yaml**：HiSysEvent 域 `FILEMANAGEMENT`（thermal.yaml:14），事件 `USER_DATA_SIZE`（STATISTIC/CRITICAL，:16-22），由 `DATA_SIZE_HISYSEVENT_ENABLE` 门控编译。

## 关键数据结构

### 配置数据模型（thermal_hdi_config.xml → 内存）

| 结构 | 定义 | 说明 |
|---|---|---|
| `BaseItem` | base_info_config.h:26-33 | `{tag, value}` + `operator==(string)`，XML `<base>` 段 `<item tag="sim_tz" value="1"/>` 解析产物 |
| `BaseInfoConfig` | base_info_config.h:35-43 | 持有 `std::vector<BaseItem> bastList_`，SetBase/GetBaseItem（base_info_config.cpp:23-31） |
| `XMLThermalZoneInfo` | sensor_info_config.h:27-35 | `{type, replace, isReplace=false}` + `operator==(string)`，XML `<thermal_zone type="soc-thermal" replace="soc"/>` 解析产物 |
| `XMLThermalNodeInfo` | sensor_info_config.h:37-44 | `{type, path}` + `operator==(string)`，XML `<thermal_node type="soc" path="..."/>` 解析产物 |
| `ReportedThermalData` | sensor_info_config.h:46-49 | `{type, tempPath}`，sysfs 路径与上报类型映射，运行期填充 |
| `SensorInfoConfig` | sensor_info_config.h:51-70 | 单轮询组配置容器：`groupName_`、`interval_`、`xmlTzInfoList_`、`xmlTnInfoList_`，**public 成员** `multiple_`（GCD 倍数）与 `thermalDataList_`（list<ReportedThermalData>，:63-64） |
| `IsolateNodeInfo` | isolate_info_config.h:27-30 | `{type, path}`，XML `<isolate>` 段 `<thermal_node type="soc" path="..."/>` 解析产物 |
| `IsolateInfoConfig` | isolate_info_config.h:32-46 | 持有 `groupName_` + `std::vector<IsolateNodeInfo> nodeInfoList_`（:44-45） |
| `XMLThermal` | thermal_hdf_config.h:35-38 | `{version, product}`，根节点 `<thermal version="0.01" product="lya">` 属性 |
| `DfxTraceInfo` | thermal_hdf_config.h:40-43 | `{title, valuePath}`，XML `<tracing>` 段每条 node 的标题与 sysfs 值路径 |
| `XmlTraceConfig` | thermal_hdf_config.h:45-47 | `{outPath}`，tracing 段 outpath 属性（默认 `/data/vendor/log/thermal/thermal-log`，thermal_hdf_config.cpp:202） |

### 聚合容器

| 类型 | 定义 | 说明 |
|---|---|---|
| `PollingMap` | `std::map<std::string, GroupMap>`（thermal_hdf_config.h:52） | 外层 key 为 polling 名（"thermal"/"fan"），映射到 GroupMap |
| `GroupMap` | `std::map<std::string, std::shared_ptr<SensorInfoConfig>>`（thermal_hdf_config.h:51） | 内层 key 为 group 名（"actual"/"sim"），映射到 SensorInfoConfig 实例 |
| `IsolateInfoMap` | `std::map<std::string, std::shared_ptr<IsolateInfoConfig>>`（thermal_hdf_config.h:87） | key 为 group 名（"actual"/"sim"） |
| `ThermalZoneSysfsPathInfo` | thermal_zone_manager.h:32-37 | `{name, temperturePath[PATH_MAX], typePath[PATH_MAX], fd}`，单温区 sysfs 路径信息 |

### HDI 回调与数据类型（来自 drivers_interface_thermal V1_1）

| 类型 | 含义 | 使用位置 |
|---|---|---|
| `IThermalCallback` | 温度数据回调接口，`OnThermalDataEvent(HdfThermalCallbackInfo)` | thermal_zone_manager.h:25、:130 |
| `IFanCallback` | 风扇数据回调接口，`OnFanDataEvent(HdfThermalCallbackInfo)` | thermal_zone_manager.h:26、:131 |
| `HdfThermalCallbackInfo` | 温度上报数据（`info: vector<ThermalZoneInfo>`） | thermal_zone_manager.h:120-123、thermal_hdf_timer.h:60-62 |
| `ThermalZoneInfo` | 单温度项（`type: string, temp: int32_t`，单位 0.001℃） | thermal_zone_manager.cpp:187-189 |

## 架构图（配置视角）

```plantuml
@startuml
file "thermal_hdi_config.xml\n(product=\"lya\")" as XML
card "base 段\n<item tag=\"sim_tz\" value=\"1\"/>" as BASE
card "polling 段\nname=thermal/fan\n group(name, interval)\n  <thermal_zone type replace>\n  <thermal_node type path>" as POLLING
card "tracing 段\noutpath\n <node><title path/name><value path>" as TRACING
card "isolate 段\n<group name=actual/sim>\n  <thermal_node type path>" as ISOLATE

XML --> BASE
XML --> POLLING
XML --> TRACING
XML --> ISOLATE

BASE ..> "BaseInfoConfig\n(BaseItem 列表)" : ParseBaseNode\n(thermal_hdf_config.cpp:95-119)
POLLING ..> "PollingMap\n(map<polling名, GroupMap>)\nGroupMap=map<group名, SensorInfoConfig>" : ParsePollingNode\n(thermal_hdf_config.cpp:134-181)
TRACING ..> "traceInfo_\n(vector<DfxTraceInfo>)\n+ XmlTraceConfig" : ParseTracingNode\n(thermal_hdf_config.cpp:200-211)
ISOLATE ..> "IsolateInfoMap\n(map<group名, IsolateInfoConfig>)" : ParseIsolateNode\n(thermal_hdf_config.cpp:266-293)
@enduml
```

加载顺序（thermal_interface_impl.cpp:58-115 `Init()`）：ThermalHDIConfigInit（config_policy `GetOneCfgFile` → VENDOR 兜底，:62-81）→ 创建 simulation_ → 创建 thermalZoneMgr_ → 创建 mitigation_ → 创建 hdfTimer_ → `SetSimluationFlag()` → `simulation_->NodeInit()` → `thermalZoneMgr_->Init()` → `CalculateMaxCd()` → `UpdateThermalZoneData()` → `DumpPollingInfo()` → `mitigation_->SetFlag()`。

配置三级兜底链（thermal_interface_impl.cpp:62-81）：`HAS_THERMAL_CONFIG_POLICY_PART` 时 `GetOneCfgFile("etc/thermal_config/thermal_hdi_config.xml")`（:64）→ 命中即解析（:66）；未命中或无该 part 时走 `VENDOR_HDI_XML_PATH = "/vendor/etc/thermal_config/thermal_hdi_config.xml"`（thermal_interface_impl.cpp:38、:76）。XML 安装路径由 profile/BUILD.gn:17-19 的 `relative_install_dir = "thermal_config"` 决定。
