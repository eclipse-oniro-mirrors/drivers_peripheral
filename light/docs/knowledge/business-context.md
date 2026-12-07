# 业务背景

## 应用定位

### 核心职责

灯光 HDI 外设驱动（`drivers/peripheral/light`）为 OpenHarmony 上层灯光硬件服务层提供统一的 LED 灯控制能力接口，核心职责包括：

- **获取灯光设备信息**：枚举系统中所有逻辑灯及其类型、名称、物理灯数量，供上层选择控制目标。
- **点亮/熄灭单灯**：按 `LightId` 指定目标，设置颜色（单色/RGB/WRGB）与闪烁模式（常亮/闪烁/渐变），驱动底层 LED 硬件产生对应效果。
- **多灯协同控制**：通过 `TurnOnMultiLights` 一次下发多组颜色参数，控制同一逻辑灯下的多个子灯。
- **运行态诊断**：注册 DevHost dump 回调，支持 `hidumper` 查询当前灯光通道状态与效果参数，用于故障定位。

本组件是 HDF（Hardware Driver Foundation）驱动框架下的外设实现方，基于 HDI（Hardware Driver Interface）分层实现"一次开发，多系统部署"的跨系统能力。处理对象是逻辑灯光设备（电池指示灯、通知灯、闹钟灯），输入为上层服务的控制指令，输出为对底层 LED 驱动的硬件操作命令。

源码依据：`bundle.json:13`（组件名 `drivers_peripheral_light`，subsystem `hdf`）；`README_zh.md:13`（简介）；`interfaces/include/light_if.h:55-111`（`LightInterface` 结构体定义核心操作）。

### 职责边界（本组件不负责）

以下职责由其他模块承担，本组件不负责：

- **HDI IDL 接口定义**：由 `drivers/interface/light/` 的接口团队维护，本仓仅是实现方，不反向修改 IDL 源文件（`.idl`）。proxy/stub 代码由 `hdi-gen` 工具自动生成，不在本仓源码树。
- **厂商灯光硬件驱动**：`hal/` 下提供 HAL 框架与 default 实现，底层具体 LED 驱动（如 GPIO/PWM 控制器驱动，HCS 中注册为 `"hdf_light"` 服务）由芯片厂商维护。本仓 HAL 通过 `HdfIoServiceBind("hdf_light")` 对接，不直接操作硬件寄存器。
- **上层业务逻辑**：电池指示灯策略（何时亮红灯/绿灯/呼吸）、通知灯策略（按通知优先级选择灯与效果）由 `battery_manager`、`notification` 子系统实现，本组件只接收并执行控制指令。
- **HCS 设备配置**：逻辑灯数量、默认亮度、灯光类型等由产品 HCS 配置文件定义，本组件在运行时从底层驱动读取，不解析 HCS。
- **Lite 系统的复杂效果**：`LIGHT_FLASH_GRADIENT`（渐变/呼吸）在 HAL `OnLightValidityJudgment` 中仅校验 `LIGHT_FLASH_NONE` 与 `LIGHT_FLASH_BLINK`（`light_controller.c:183`），渐变模式的底层执行依赖厂商驱动实现。

## 系统上下文

```plantuml
@startuml
skinparam componentStyle rectangle
actor "battery_manager\n(电池指示灯策略)" as BatteryMgr
actor "notification\n(通知子系统)" as Notif
component "proxy\n(drivers/interface/light IDL 生成)" as Proxy #LightBlue
component "HDI Service\nhdi_service/light_if_service.cpp\nLightIfService" as HDIService #LightGreen
component "VDI Impl\nhdi_impl/light_interface_impl.cpp\nLightInterfaceImpl" as VDIImpl #LightYellow
component "HAL\nhal/src/light_controller.c\nLightInterface" as HAL #LightCoral
component "厂商灯光驱动\n(HCS: hdf_light)\nLED GPIO/PWM" as VendorDriver #WhiteSmoke
database "HDF 框架\nhdf_core" as HDF
participant "hidumper\n(诊断工具)" as Dumper

BatteryMgr --> Proxy : IPC 调用
Notif --> Proxy : IPC 调用
Proxy --> HDIService : 跨进程 IPC
HDIService --> VDIImpl : HdfLoadVdi(libhdi_light_impl.z.so)
VDIImpl --> HAL : NewLightInterfaceInstance()\nC API 调用
HAL --> VendorDriver : HdfIoService dispatcher\n(LIGHT_IO_CMD_*)
VendorDriver --> LED : 硬件操作
HDF ..> HDIService : 注册 HdfDriverEntry\n(HDF_INIT)
HDF ..> VendorDriver : 加载厂商驱动
Dumper --> HAL : GetLightDump()\nDevHostRegisterDumpHost
@enduml
```

## 核心输入

| 输入类型 | 来源 | 主要参数/数据 | 触发时机 |
|---|---|---|---|
| `GetLightInfo` IPC 调用 | 上层灯光服务经 proxy | 出参 `vector<HdfLightInfo>& info` | 系统启动后首次查询、灯列表变更 |
| `TurnOnLight` IPC 调用 | battery_manager/notification | `lightId`(1-3)、`HdfLightEffect`(RGB/WRGB颜色 + flashMode + onTime/offTime) | 电量变化、通知到达、闹钟触发 |
| `TurnOnMultiLights` IPC 调用 | notification 子系统 | `lightId`、`vector<HdfLightColor>`(多组颜色) | 多通道灯同步控制 |
| `TurnOffLight` IPC 调用 | 上层服务 | `lightId` | 状态结束、熄灯 |
| HDF Bind/Init 回调 | HDF 框架 | `HdfDeviceObject*` | 进程启动、HDF 加载驱动 |
| dump 请求 | hidumper | `HdfSBuf* data`(argv: -h/-c) | 运维诊断 |
| 底层灯信息 reply | 厂商驱动 `"hdf_light"` | `lightNum` + N 组 `{lightId, lightName, lightNumber, lightType}` | `GetLightInfo` 首次查询时由底层回复 |

源码依据：`hdi_service/light_if_service.cpp:82-191`（四个 HDI 方法）；`hdi_service/light_if_driver.cpp:61-91`（Bind 回调）；`hal/src/light_controller.c:130-174`（GetLightInfo 读取底层 reply）；`hal/src/light_dump.c:140-181`（dump 入口）。

## 核心输出

| 输出类型 | 接收方 | 业务作用 | 源码位置 |
|---|---|---|---|
| `HdfLightInfo` 列表 | 上层服务 | 供上层枚举可用灯光，决策控制目标 | `hdi_service/light_if_service.cpp:104-112` |
| LIGHT_IO_CMD_GET_INFO_LIST 消息 | 厂商驱动 | 请求底层返回灯光设备信息 | `hal/src/light_controller.c:153` |
| LIGHT_IO_CMD_OPS + ENABLE 消息 | 厂商驱动 | 驱动 LED 点亮并应用效果 | `hal/src/light_controller.c:243` |
| LIGHT_IO_CMD_OPS + DISABLE 消息 | 厂商驱动 | 驱动 LED 熄灭 | `hal/src/light_controller.c:375` |
| LIGHT_IO_CMD_OPS + ENABLE_MULTI_LIGHTS 消息 | 厂商驱动 | 多灯协同点亮 | `hal/src/light_controller.c:324` |
| `g_lightState[lightId]` 状态更新 | dump 诊断 | 记录各灯当前亮/灭状态 | `hal/src/light_controller.c:255,339,382` |
| `g_lightEffect` 效果记录 | dump 诊断 | 记录最近一次效果参数 | `hal/src/light_controller.c:250,333` |
| dump 文本 | hidumper 输出 | 展示灯通道状态与效果 | `hal/src/light_dump.c:34-119` |
| HiTrace 打点 | trace 分析 | GetLightInfo/TurnOnLight/TurnOffLight 耗时追踪 | `hdi_service/light_if_service.cpp:91,97,135,140,166,171,183,188` |
