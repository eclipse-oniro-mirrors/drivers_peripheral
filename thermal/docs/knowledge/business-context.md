# drivers_peripheral_thermal 业务上下文

> 面向新成员：读本文即可理解 drivers_peripheral_thermal 为什么存在、为谁服务、解决什么问题。技术实现细节见 [architecture.md](architecture.md)，实体与机制详解见 [thermal-Entity.md](thermal-Entity.md) 与 [thermal-Technology.md](thermal-Technology.md)，编码规范见 [coding-standards.md](coding-standards.md)，术语见 [glossary.md](glossary.md)。

## 业务定位

drivers_peripheral_thermal 是 OpenHarmony HDF（Hardware Driver Foundation）子系统下的温控 HDI 南向驱动部件（`@ohos/drivers_peripheral_thermal`，bundle.json:2），归属 `hdf` 子系统（bundle.json:14），适配 standard 与 small 两类系统（bundle.json:15）。它在温控体系中的角色是"采集者+执行者"——位于上层温控策略服务与底层内核 sysfs 之间，提供两项核心能力：

1. **thermal zone 温度采集与上报**：从 Linux 内核 thermal framework 的 sysfs 节点（`/sys/class/thermal/thermal_zone*/temp`，thermal_zone_manager.cpp:41）周期性读取各温区温度，按轮询配置打包成 `HdfThermalCallbackInfo`，通过 HDI 回调 `IThermalCallback::OnThermalDataEvent` 主动推送给上层（thermal_zone_manager.cpp:215-228）。
2. **温控缓解动作（mitigation）执行**：接收上层策略决策下发的限频/限流/隔离指令（`SetCpuFreq`/`SetGpuFreq`/`SetBatteryCurrent`/`IsolateCpu`），经参数校验后写入 sysfs 节点（如 `/data/service/el0/thermal/cooling/cpu/freq`、`/sys/class/power_supply/battery/input_current_limited`），实现 CPU 限频、GPU 限频、充电限流、CPU 核隔离等缓解动作（thermal_device_mitigation.cpp:40-44、:123-281）。

**与 thermal_manager 的区分**：thermal_manager（`powermgr_thermal_manager` 仓，SA 3303）是上层温控管理服务，负责温控策略决策（何时降到何档、执行什么动作），通过 HDI Proxy 调用本部件；本部件不做策略决策，只执行采集与动作下发（AGENTS.md:16、:144）。两者的 HDI 契约定义在上游 `drivers/interface/thermal`（IDL v1_0/v1_1）。

### 部件形态

本部件编译产出两个共享库（interfaces/hdi_service/BUILD.gn）：
- `libthermal_interface_service_1.1`：HDI 接口实现（11 源文件，:16-82），包含温区管理、配置解析、缓解动作、定时器、模拟节点、DFX 全部实现。
- `libthermal_driver`：HDF 驱动入口（1 源文件，:86-121），`shlib_type = "hdi"`，注册 `moduleName = "thermal_interface_service"`（thermal_interface_driver.cpp:107），由 HDF 框架在 `thermal_host` 进程中加载。

运行时配置文件 `thermal_hdi_config.xml` 安装到 `/vendor/etc/thermal_config/`（profile/BUILD.gn:17-19），系统参数 `thermal.para` 安装到 `/vendor/etc/param/`（etc/BUILD.gn:17-22）。

## 核心业务流程

### 温度采集上报流程

设备从"温度采集"到"上层收到数据"的完整闭环：

```plantuml
@startuml
participant SA as "thermal_manager\nSA 3303 (Proxy)"
participant DRV as "HDF 驱动入口\n(thermal_interface_driver.cpp)"
participant IMPL as "ThermalInterfaceImpl"
participant TIMER as "ThermalHdfTimer\n(轮询线程)"
participant ZONE as "ThermalZoneManager"
participant SYSFS as "sysfs\n/sys/class/thermal/*"
participant CB as "IThermalCallback\n(上层注册)"

SA -> DRV: Register(callbackObj)\n[HDI IPC]
DRV -> IMPL: ThermalInterfaceImpl::Register\n(thermal_interface_impl.cpp:190)
IMPL -> ZONE: SetThermalEventCb(callbackObj)\n(thermal_interface_impl.cpp:196)
IMPL -> IMPL: StartTimerThread()\n(thermal_interface_impl.cpp:197)
IMPL -> TIMER: Init() → StartThread()\n(thermal_interface_impl.cpp:242)
TIMER -> TIMER: LoopingThreadEntry()\n(thermal_hdf_timer.cpp:91)
loop 每 maxCd_ 毫秒
  TIMER -> ZONE: ReportThermalZoneData(reportTime_)\n(thermal_hdf_timer.cpp:137)
  ZONE -> ZONE: CollectCallbackInfo\n(reportTime % multiple == 0 ?)\n(thermal_zone_manager.cpp:178-196)
  ZONE -> SYSFS: ReadNodeToInt(tempPath)\n[ThermalHdfUtils::ReadNode]\n(thermal_zone_manager.cpp:189)
  SYSFS --> ZONE: 温度值 (0.001℃)
  ZONE -> CB: CallbackOnEvent → OnThermalDataEvent\n(thermal_zone_manager.cpp:215-228)
  CB --> SA: 温度数据到达
end
@enduml
```

关键节奏：温度采集由 `ThermalHdfTimer` 轮询线程驱动（非事件驱动），轮询间隔由 XML 配置的各 group `interval` 取最大公约数（`maxCd_`）决定（thermal_zone_manager.cpp:131-162）；每个 group 按 `interval / maxCd_` 的倍数（`multiple_`）决定在第几个周期上报（thermal_zone_manager.cpp:185）。温度单位为 0.001℃（与 thermal_manager 约定一致）。

### 缓解动作执行流程

上层策略决策后下发限频/限流指令的执行链路：

```plantuml
@startuml
participant SA as "thermal_manager\nSA 3303 (Proxy)"
participant IMPL as "ThermalInterfaceImpl"
participant MIT as "ThermalDeviceMitigation"
participant CFG as "ThermalHdfConfig"
participant SYSFS as "sysfs\n/cooling/* · /power_supply/*"

== CPU 限频 ==
SA -> IMPL: SetCpuFreq(freq)\n(thermal_interface_impl.cpp:117)
IMPL -> IMPL: freq <= 0 ? HDF_FAILURE\n(thermal_interface_impl.cpp:119-122)
IMPL -> MIT: CpuRequest(freq)\n(thermal_interface_impl.cpp:124)
MIT -> MIT: ExecuteCpuRequest(freq, SIM_CPU_FREQ_PATH)\n(thermal_device_mitigation.cpp:98-121)
MIT -> SYSFS: WriteSysfsFile(path, freqBuf)\n(thermal_device_mitigation.cpp:113)
SYSFS --> MIT: write 结果
MIT --> IMPL: HDF_SUCCESS / HDF_FAILURE

== 充电限流 ==
SA -> IMPL: SetBatteryCurrent(current)\n(thermal_interface_impl.cpp:149)
IMPL -> MIT: ChargerRequest(current)\n(thermal_interface_impl.cpp:156)
MIT -> SYSFS: ExecuteChargerRequest(current, ACTUAL_BATTERY_CURRENT_PATH)\n(thermal_device_mitigation.cpp:170-196)
MIT -> SYSFS: ExecuteChargerRequest(current, SIM_BATTERY_CURRENT_PATH)\n(thermal_device_mitigation.cpp:138)
MIT --> IMPL: 结果

== CPU 隔离 ==
SA -> IMPL: IsolateCpu(num)\n(thermal_interface_impl.cpp:174)
IMPL -> MIT: IsolateCpu(num)\n(thermal_interface_impl.cpp:181)
MIT -> CFG: GetIsolateCpuNodePath(flag_, "soc", path)\n(thermal_device_mitigation.cpp:256)
CFG --> MIT: path (actual/sim 组路径)
MIT -> SYSFS: WriteSysfsFile(isolateCpuPath, num)\n(thermal_device_mitigation.cpp:273)
@enduml
```

关键要点：缓解动作的 sysfs 节点路径部分由代码常量约定（thermal_device_mitigation.cpp:40-44），CPU 隔离路径由配置 `isolate` 段决定（thermal_hdf_config.cpp:312-334）；输入参数 ≤0 时直接返回 `HDF_FAILURE`（thermal_interface_impl.cpp:119、:135、:151、:176）；`ChargerRequest` 同时写实际节点（`/sys/class/power_supply/battery/input_current_limited`）与模拟节点（thermal_device_mitigation.cpp:132-143）。

## 消费方

| 消费方 | 调用方式 | 关键接口 |
|---|---|---|
| thermal_manager SA 3303 | HDI Proxy（`drivers_interface_thermal:libthermal_proxy_1.1`）→ IPC → 本部件 stub | `Register(callback)` 注册温度回调、`GetThermalZoneInfo()` 主动拉取、`SetCpuFreq`/`SetGpuFreq`/`SetBatteryCurrent`/`IsolateCpu` 下发缓解动作、`RegisterFanCallback` 风扇回调 |

本部件不直接面向应用；应用侧通过 thermal_manager NAPI（`@ohos.thermal`）间接消费温控数据，数据链路为：应用 → thermal_manager → HDI Proxy → **本部件** → sysfs → 内核。

## 典型使用场景

| 场景 | 触发链路 | 涉及模块 |
|---|---|---|
| 温控服务订阅温度 | thermal_manager `Register(callback)` → `ThermalInterfaceImpl::Register` → `SetThermalEventCb` + `StartTimerThread` → 定时器线程启动周期上报 | thermal_interface_impl.cpp:190-200、thermal_hdf_timer.cpp:128-133 |
| 温控服务主动拉取温度 | thermal_manager `GetThermalZoneInfo(event)` → `UpdateThermalZoneData()` + `GetCallbackInfo()` → 同步返回当前温度快照 | thermal_interface_impl.cpp:165-172 |
| 高温 CPU 限频 | thermal_manager 策略决策 → `SetCpuFreq(freq)` → `CpuRequest` → 写 `/data/service/el0/thermal/cooling/cpu/freq` | thermal_device_mitigation.cpp:123-130 |
| 高温 GPU 限频 | thermal_manager → `SetGpuFreq(freq)` → `GpuRequest` → 写 `/data/service/el0/thermal/cooling/gpu/freq` | thermal_device_mitigation.cpp:145-168 |
| 充电高温限流 | thermal_manager → `SetBatteryCurrent(current)` → `ChargerRequest` → 写实际节点 + 模拟节点 | thermal_device_mitigation.cpp:132-143 |
| CPU 核隔离 | thermal_manager → `IsolateCpu(num)` → `GetIsolateCpuNodePath` → 写 isolate 节点 | thermal_device_mitigation.cpp:248-281、thermal_hdf_config.cpp:312-334 |
| 风扇设备数据订阅 | thermal_manager `RegisterFanCallback(callback)` → `SetFanEventCb` + `StartTimerThread` → fan polling 组周期上报 | thermal_interface_impl.cpp:212-222、thermal_zone_manager.cpp:221-224 |
| 温控日志采集 | DFX 定时器节拍 → `ThermalDfx::DoWork()` → CreateLogFile + CompressFile + HiSysEvent | thermal_hdf_timer.cpp:105-107、thermal_dfx.cpp:548-557 |
| 模拟温度测试 | XML `sim_tz=1` → `SetSimluationFlag()` → 从模拟节点读温度而非真实 sysfs | thermal_hdf_timer.cpp:57-71、thermal_simulation_node.cpp:51-66 |

## 演进方向

从代码结构可见的演进脉络（非承诺，仅现状推断）：

- **HDI 版本随动**：当前实现 V1_1（`#include "v1_1/ithermal_interface.h"`，thermal_interface_impl.h:20），HDI 接口升级由 `drivers/interface/thermal` 仓主导，本仓只消费；新增 HDI 方法需同步 IDL 声明并实现 stub（AGENTS.md:157）。
- **模拟环境完善**：`ThermalSimulationNode` 在 `/data/service/el0/thermal/sensor/` 与 `/cooling/` 下创建完整模拟节点树（thermal_simulation_node.cpp:43-50），配合 `sim_tz` 配置开关（thermal_hdi_config.xml:19）实现无真机温区的开发测试环境，说明对可测试性有持续投入。
- **DFX 能力增强**：`ThermalDfx` 支持系统参数动态调节日志间隔/宽度/开关（`persist.thermal.log.*`，thermal_dfx.cpp:65-67），文件自动压缩与轮转（MAX_FILE_NUM=10，thermal_dfx.cpp:52），并通过 HiSysEvent 上报数据量（`DATA_SIZE_HISYSEVENT_ENABLE` 门控），反映对温控故障可观测性的重视。
- **产品配置差异化**：XML 携带 `product="lya"` 属性（thermal_hdi_config.xml:16），通过 config_policy 的 `GetOneCfgFile` 实现产品级覆盖（thermal_interface_impl.cpp:62-72），说明产品形态差异主要落在配置而非代码。
- **特性开关细化**：4 个 `declare_args` 开关（thermal.gni:15-20）将 config_policy、c_utils、hisysevent、hitrace 解耦为可选特性，适配 small 系统裁剪需求（BUILD.gn:69-77 的 else 分支仅保留最小依赖）。
