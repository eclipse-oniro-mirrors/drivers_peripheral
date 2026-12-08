# drivers_peripheral_battery 业务上下文

> 面向新成员：读本文即可理解 drivers_peripheral_battery 为什么存在、为谁服务、解决什么问题。技术实现细节见 [architecture.md](architecture.md)，实体与机制详解见 [battery-Entity.md](battery-Entity.md) 与 [battery-Technology.md](battery-Technology.md)。

## 业务定位

drivers_peripheral_battery 是 OpenHarmony HDF（Hardware Driver Foundation）子系统下的电池信息 HDI 驱动部件，部件名 `@ohos/drivers_peripheral_battery`（bundle.json:2），归属 `hdf` 子系统（bundle.json:14），适配 standard 与 small 两类系统（bundle.json:15）。其核心角色是**电池数据的 sysfs 层采集与 HDI 服务提供者**——在内核 power_supply 驱动与上层 battery_manager 系统服务之间架起桥梁，对外暴露 `IBatteryInterface` V2_0 接口（battery_interface_impl.h:30）。

提供三件核心价值：

1. **电池属性同步查询**：通过 HDI 方法（GetCapacity、GetVoltage、GetTemperature、GetBatteryInfo 等 14 个查询方法）实时读取 `/sys/class/power_supply/` 下各节点，返回电量、电压、温度、健康状态、充电状态、插入类型、技术类型等信息（battery_interface_impl.cpp:113-226；机制详见 [battery-Technology.md](battery-Technology.md) 机制二）。
2. **uevent 事件驱动的异步推送**：通过 netlink socket 监听内核 `NETLINK_KOBJECT_UEVENT` 事件，匹配 `SUBSYSTEM=power_supply` 后读取 sysfs 全量数据，经 `IBatteryCallback::Update` 推送给已注册的上层消费者（battery_thread.cpp:164-223；机制详见机制一）。
3. **充电控制与场景化配置下发**：通过 `SetChargingLimit`（限流/限压）、`SetBatteryConfig`/`GetBatteryConfig`/`IsBatteryConfigSupported`（场景化充电配置）向 sysfs 写入控制值，配置由 `battery_config.json` 的 charger/charge_scene 段驱动（battery_interface_impl.cpp:228-356）。

部件编译产出两个共享库——`libbattery_interface_service_2.0`（HDI 实现主体）与 `libbattery_driver`（HDF 驱动入口，moduleName=`battery_interface_service`），经 HDF_INIT 宏注册到 HDF 框架（battery_interface_driver.cpp:107-118），由 HDF 加载并对外发布为 `battery_interface_service` 设备节点，上层经 `IBatteryInterface::Get(true)` 获取代理（battery_interface_driver.cpp:77）。

## 核心业务流程

设备从"内核 power_supply 状态变化"到"上层 SA 收到电池更新"的完整闭环：

```plantuml
@startuml
participant KERN as "内核 power_supply 驱动\n(sysfs + uevent)"
participant THR as "BatteryThread\n(battery_thread 线程)"
participant PROV as "PowerSupplyProvider"
participant CB as "IBatteryCallback\n(battery_manager SA 注册)"
participant SA as "battery_manager\n系统服务"

KERN -> THR: NETLINK_KOBJECT_UEVENT\n(SUBSYSTEM=power_supply)
THR -> THR: UeventCallback: recv(msg)\n(battery_thread.cpp:164)
THR -> THR: MatchPowerUevent(msg)\n(:225 匹配 SUBSYSTEM 或 uevent 配置)
THR -> THR: CheckPowerUevent → powerUeventMap_\n(:241 正则匹配)
THR -> PROV: UpdateInfoByReadSysFile(&BatterydInfo)\n(battery_thread.cpp:194)
PROV -> PROV: ParseCapacity/Voltage/Temperature/...\n(power_supply_provider.cpp:457-484)
PROV -> PROV: CopyBatteryInfo → g_batteryInfo\n(:531 全局缓存)
PROV --> THR: BatterydInfo 填充完毕
THR -> THR: 组装 BatteryInfo event\n(battery_thread.cpp:195-209)
THR -> CB: g_callback->Update(event)\n(:212 异步推送)
CB -> SA: 电池信息更新通知
SA -> SA: 更新 BatteryInfo 缓存\n触发档位/低电等策略

note right of THR: 亦支持定时轮询:\n充电中 epollInterval_=2000ms\n(battery_thread.cpp:108-116)
@enduml
```

关键节奏：uevent 由内核主动推送（非轮询），但充电状态下额外启用 2 秒定时器（`TIMER_FAST_SEC * SEC_TO_MSEC`，battery_thread.cpp:37-38、:108-116），确保充电数据持续刷新；非充电状态 `epollInterval_=-1`（纯 uevent 驱动，:114）。HDI 同步查询方法（GetCapacity 等）不依赖线程，直接读 sysfs 返回（battery_interface_impl.cpp:113-116）。

## 消费方（HDI 调用方）

| 消费方 | 调用方式 | 典型方法 |
|---|---|---|
| battery_manager 系统服务 | `IBatteryInterface::Get(true)` 获取代理，注册 `IBatteryCallback` 接收异步推送，同步查询走 HDI 方法 | Register、GetBatteryInfo、GetCapacity、SetChargingLimit |
| thermal_manager 系统服务 | 经 battery_manager SA 间接消费（thermal SA 的 sa_profile 声明依赖 `libbattery_proxy_2.0`） | 间接消费电池温度/电流数据 |
| 充电管理相关业务 | 通过 SetBatteryConfig/IsBatteryConfigSupported 做场景化充电控制 | SetBatteryConfig、GetChargeType |
| 测试套件 | `hdi_interface_test.cpp` 通过 `IBatteryInterface::Get(true)` 获取代理直接调用 HDI 方法验证 | 全部 21 方法 |

消费方注册回调的典型链路：上层 SA 调用 `IBatteryInterface::Register(callback)` → BatteryInterfaceImpl 保存 `batteryCallback_`（battery_interface_impl.cpp:75-95）→ `loop_->InitCallback(batteryCallback_)` 把回调写入线程全局 `g_callback`（battery_thread.cpp:53-56）→ uevent 线程通过 `g_callback->Update(event)` 推送（:212）。回调方异常退出时，`BatteryDeathRecipient::OnRemoteDied` 触发 `UnRegister` 清理（battery_interface_impl.cpp:390-397）。

## 典型使用场景

| 场景 | 触发链路 | 涉及模块 |
|---|---|---|
| 应用查询电池电量 | ArkTS `@ohos.batteryInfo` → battery_manager SA → HDI GetCapacity → PowerSupplyProvider::ParseCapacity → sysfs `/capacity` | battery_interface_impl.cpp:113-116、power_supply_provider.cpp:752-765 |
| 电池状态实时推送 | 内核 uevent → BatteryThread::UeventCallback → UpdateBatteryInfo → g_callback->Update → battery_manager SA → NAPI 回调 | battery_thread.cpp:164-223 |
| 充电中周期刷新 | epoll timer 2s → LoopingThreadEntry → UpdateBatteryInfo → 推送 | battery_thread.cpp:108-116、:264-288 |
| 限流充电 | battery_manager → HDI SetChargingLimit → PowerSupplyProvider::SetChargingLimit → 写 current_limit/voltage_limit 节点 | battery_interface_impl.cpp:228-238、power_supply_provider.cpp:1049-1075 |
| 场景化充电配置 | 业务 SetBatteryConfig("wireless", value) → BatteryConfig 查 chargeSceneConfigMap → PowerSupplyProvider::SetConfigByPath | battery_interface_impl.cpp:259-283、battery_config.h:48-54 |
| 查询充电类型 | HDI GetChargeType → BatteryConfig 取 chargeTypePath → PowerSupplyProvider::ParseChargeType → sysfs 读 + 枚举转换 | battery_interface_impl.cpp:240-257、power_supply_provider.cpp:934-945 |
| 电池健康状态 | HDI GetHealthState → ParseHealthState → sysfs `/health` → HealthStateEnumConverter（Good/Cold/Warm/Cool/Hot/Overheat...） | battery_interface_impl.cpp:128-138、power_supply_provider.cpp:137-160 |
| 无电池产品适配 | InitBatteryPath 检测 sysfs 不存在 → InitDefaultSysfs 创建 mock 节点 → IsBatterylessProduct 判定 DTS | power_supply_provider.cpp:585-601、:977-992、:1022-1047 |
| 切换 sysfs 路径 | HDI ChangePath → PowerSupplyProvider::SetSysFilePath → InitPowerSupplySysfs 重新扫描 | battery_interface_impl.cpp:106-111、power_supply_provider.cpp:550-557、:603-641 |
| uevent 自定义动作 | uevent 配置匹配 BATTERY_UNDER_VOLTAGE=N → 返回 action 字符串（shutdown/reboot/sendcommonevent） | battery_config.json:55-61、battery_thread.cpp:241-256 |

## 演进方向

从代码结构可见的演进脉络（非承诺，仅现状推断）：

- **HDI 版本 V2_0 稳定演进**：当前接口版本为 V2_0（battery_interface_impl.h:24、:30），依赖 `drivers_interface_battery:libbattery_stub_2.0`（interfaces/hdi_service/BUILD.gn:41）。相比早期 V1_0（头文件保护宏仍保留 `OHOS_HDI_BATTERY_V1_0_BATTERYINTERFACEIMPL_H`，battery_interface_impl.h:80），已新增 SetBatteryConfig/GetBatteryConfig/IsBatteryConfigSupported 三个场景化配置方法（:54-56），以及 GetChargeType（:52），充电控制能力持续增强。
- **配置拆分趋势**：battery_config.cpp 支持 `charge_config.json` 独立拆分文件（:31、:90-98），先解析拆分文件再合并主配置，说明 charge_scene/uevent 段正从主配置独立出来，便于产品差异化定制充电策略。
- **看门狗可控化**：hicollie 特性开关默认关闭（battery.gni:17），BUILD.gn 注释 "xcollie has a bug, disable it"（interfaces/hdi_service/BUILD.gn:57），但代码中 SetBatteryConfig/GetBatteryConfig/IsBatteryConfigSupported 三处已埋点 `BatteryXCollie` 护栏（battery_interface_impl.cpp:261、:287、:316），待 hicollie 修复后可按需开启。
- **安全加固持续投入**：sanitize cfi+cfi_cross_dso（interfaces/hdi_service/BUILD.gn:17-21、:78-82）、branch_protector_ret=pac_ret（:22、:83）、fdsan 文件描述符保护（power_supply_provider.cpp:28、battery_thread.cpp:27）、sysfs 路径 realpath 校验限制 `/sys` 和 `/data` 前缀（battery_config.cpp:364-373），多层防护。
- **无电池产品支持**：`IsBatterylessProduct` 通过读取 `/proc/device-tree/power_host_cfg/battery_less` 判定无电池产品（power_supply_provider.cpp:59、:977-992），为 PC 桌面等无电池设备提供 mock 数据适配（:994-1020）。
