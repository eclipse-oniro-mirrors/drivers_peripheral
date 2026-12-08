# drivers_peripheral_battery 术语表

> 按拼音/字母排序。首次接触某个术语时先查此表，再按"读取"栏深入。

## 业务术语

| 术语 | 英文/标识符 | 含义 | 读取 |
|---|---|---|---|
| 充电场景配置 | charge_scene / ChargeSceneConfig | 场景化充电控制配置，含 support/get/set 三类路径，由 battery_config.json charge_scene 段驱动 | battery_config.h:48-54、battery_config.json:40-54 |
| 充电状态 | chargeState / BatteryChargeState | 电池充电状态枚举：NONE(0)/ENABLE/DISABLE/FULL/RESERVED，由 sysfs status 节点字符串转换 | power_supply_provider.h:46-52 |
| 充电类型 | chargeType / ChargeType | 充电类型枚举：有线普通/快充/超级快充 + 无线普通/快充/超级快充（7 值），由 sysfs charger_type 节点数字转换 | power_supply_provider.h:64-72 |
| 充电限值 | ChargingLimit | 限流/限压控制结构体，含 type(TYPE_CURRENT/TYPE_VOLTAGE)、protocol、value 三字段，通过 SetChargingLimit 下发 | battery_interface_impl.cpp:228-238、power_supply_provider.cpp:1049-1075 |
| 电量 | capacity | 电池剩余电量百分比（0-100），sysfs capacity 节点直读 | power_supply_provider.cpp:112-115、:752-765 |
| 健康状态 | healthState / BatteryHealthState | 电池健康状态枚举：UNKNOWN(0)/GOOD/OVERHEAT/OVERVOLTAGE/COLD/DEAD/RESERVED（7 值），由 sysfs health 节点字符串转换 | power_supply_provider.h:35-43、:137-160 |
| 插入类型 | pluggedType / BatteryPluggedType | 电源插入类型枚举：NONE(0)/AC/USB/WIRELESS/BUTT（5 值），由 sysfs type 节点字符串转换 | power_supply_provider.h:55-61、:387-411 |
| 无电池产品 | batteryless / IsBatterylessProduct | 无电池设备（如 PC 桌面），通过 DTS `/proc/device-tree/power_host_cfg/battery_less` 值为 "1" 判定，启用 mock 数据路径 | power_supply_provider.cpp:59、:977-992 |
| uevent 动作 | uevent action | uevent 配置中匹配到特定事件后返回的动作字符串（shutdown/reboot/sendcommonevent），供上层 SA 响应 | battery_config.json:55-61、battery_thread.cpp:241-256 |
| 总能量 | totalEnergy | 电池总能量（sysfs charge_full 节点），单位与硬件一致 | power_supply_provider.cpp:117-120、:767-780 |
| 在线状态 | online | 充电器是否在线（sysfs online 节点，1=在线 0=离线），GetPluggedTypeName 遍历各 power_supply 子目录的 online 节点定位当前充电器 | power_supply_provider.cpp:340-385 |

## 技术标识

| 术语 | 含义 | 读取 |
|---|---|---|
| BatteryAssigner | uevent key→赋值函数指针表结构体 {prefix, prefixLen, Assigner函数指针}，ParseUeventToBatterydInfo 的驱动表 | power_supply_provider.cpp:70-74、:488-502 |
| BatteryConfig | 配置管理单例类，继承 NoCopyable，cJSON 解析 battery_config.json 与可选 charge_config.json | battery_config.h:34、:51-58 |
| BatteryDeathRecipient | IPC 死亡通知嵌套类，持有 wptr<BatteryInterfaceImpl>，回调方异常退出时触发 UnRegister | battery_interface_impl.h:58-66、:390-397 |
| BatteryInterfaceDriverDispatch | HDF Dispatch 函数，SbufToParcel 转 MessageParcel 后透传 stub->SendRequest | battery_interface_driver.cpp:31-54 |
| BatteryInterfaceImplGetInstance | extern "C" 工厂函数，new BatteryInterfaceImpl + Init，返回给 ObjectCollector | battery_interface_impl.cpp:30-44 |
| BatteryInterfaceImpl | HDI 接口实现主体，继承 IBatteryInterface V2_0，持有 provider_/loop_/batteryCallback_ | battery_interface_impl.h:30-74 |
| BatteryInterfaceDriver | HDF 驱动入口，HdfBatteryInterfaceHost 容器 + Bind/Init/Release 三回调 | battery_interface_driver.cpp:25-28、:107-113 |
| BatterySysfsInfo | sysfs 路径集合结构体，12 条节点路径 + uevent 路径，PowerSupplyProvider 私有成员 | power_supply_provider.h:107-122 |
| BatteryThread | epoll + netlink uevent 监听线程，基类含 uevent 回调/定时器/事件循环 | battery_thread.h:37-70 |
| BatterydInfo | 电池信息统一内部结构体，16 字段，全局实例 g_batteryInfo，注释标注与 inner kit battery_info.h 对齐 | interfaces/include/batteryd_api.h:22-39、power_supply_provider.cpp:63 |
| BatteryXCollie | 看门狗封装类，构造时 SetTimer（HICOLLIE_ENABLE 门控），析构时 CancelTimer，默认超时 5 秒 | battery_xcollie.h:25-38、battery_xcollie.cpp:25-53 |
| g_batteryInfo | 全局 BatterydInfo 缓存，CopyBatteryInfo 写入，GetBatteryInfo 返回 | power_supply_provider.cpp:63、:531-548、:947-951 |
| g_callback | 全局 sptr<IBatteryCallback>，InitCallback 写入，uevent 线程读后调 Update | battery_thread.cpp:41、:53-56、:211-215 |
| g_deathRecipient | 全局 BatteryDeathRecipient 单例，Register 时创建 | battery_interface_impl.cpp:26、:86 |
| g_isHdiStart | 全局 atomic_bool，防止 Register 重复初始化线程回调 | battery_interface_impl.cpp:27、:82、:92、:102 |
| HdfBatteryInterfaceHost | HDF 设备服务容器结构体 {IDeviceIoService, sptr<IRemoteObject> stub}，Bind 时创建 | battery_interface_driver.cpp:25-28 |
| HdfBatteryJsonUtils | cJSON 校验工具命名空间，IsEmptyJsonParse/IsValidJsonObject/IsValidJsonString/IsValidJsonNumber/IsValidJsonArray 五个 inline 函数 | utils/include/hdf_battery_json_utils.h:24-49 |
| HDI V2_0 | 电池 HDI 接口版本，include "v2_0/ibattery_interface.h"，stub 依赖 libbattery_stub_2.0 | battery_interface_impl.h:24、interfaces/hdi_service/BUILD.gn:41 |
| nodeCacheFiles_ | sysfs 文件 fd 缓存表 map<string, int32_t>，ReadSysfsFile 首次 open 后缓存，析构 fdsan_close_with_tag 回收 | power_supply_provider.h:164、:284-326、:82-91 |
| nodeNamePathMap_ | sysfs 节点名→所属 power_supply 目录名映射表 map<string, string>，TraversalNode 填充 | power_supply_provider.h:163、:665-707 |
| powerUeventMap_ | uevent 配置映射表 UeventMap，从 BatteryConfig::GetUeventList 获取，CheckPowerUevent 匹配用 | battery_thread.h:67、:118-122、:241-256 |
| PowerSupplyProvider | sysfs 读写核心类，节点枚举/Parse*系列/限值写入/路径格式化/枚举转换/mock 路径创建 | power_supply_provider.h:32-169 |
| StringEnumMap | 字符串→枚举值映射表结构体 {str, enumVal}，供各 EnumConverter 使用 | power_supply_provider.cpp:65-68 |
| DRIVERS_PERIPHERAL_BATTERY_FDSAN_TAG | fdsan 标签常量 0XD002923，所有 open 的 fd 统一打标签 | power_supply_provider.cpp:28、battery_thread.cpp:27 |
| battery_interface_service | HDF 驱动 moduleName，HDF_INIT 注册的设备节点名 | battery_interface_driver.cpp:109 |

## 事件与配置

| 术语 | 含义 | 读取 |
|---|---|---|
| battery_config.json | 运行态配置文件，含 light/temperature/soc/charger/charge_scene/uevent 六段，安装到 `/vendor/etc/battery/battery_config.json` | interfaces/hdi_service/profile/battery_config.json、profile/BUILD.gn:17-22 |
| charge_config.json | 可选拆分配置文件，优先解析其 charge_scene/uevent 段，路径 `/vendor/etc/battery/charge_config.json` | battery_config.cpp:31、:90-98 |
| BATTERY_UNDER_VOLTAGE | uevent 配置中的电池欠压事件，值为 1/2/3 分别映射 shutdown/reboot/sendcommonevent 动作 | battery_config.json:55-61 |
| SUBSYSTEM=power_supply | uevent 匹配主关键字，MatchPowerUevent 首先匹配此串判定为电源事件 | battery_thread.cpp:39、:225-239 |
| light 段 | 电量指示灯配置，low/normal/high 三档 {soc:[begin,end], rgb:[R,G,B]} | battery_config.json:2-15、battery_config.cpp:206-268 |
| charger 段 | 充电控制路径配置，current_limit.path / voltage_limit.path / type.path 指向 `/data/service/el0/battery/` 下三个限值文件 | battery_config.json:29-39、battery_config.cpp:182-204 |
| soc 段 | 电量阈值配置：shutdown(1)/critical(5)/warning(10)/low(20)/normal(90)/high(99)/full(100) | battery_config.json:20-28 |
| temperature 段 | 温度阈值配置：high(680)/low(-500)，单位 0.1℃ | battery_config.json:16-19 |
| EPOLLWAKEUP | timer fd 的 epoll 事件标志，防止休眠时定时器丢失 | battery_thread.cpp:96 |
| NETLINK_KOBJECT_UEVENT | netlink 协议类型，OpenUeventSocket 创建 socket 时指定 | battery_thread.cpp:68 |
| MOCK_POWER_SUPPLY_BASE_PATH | mock sysfs 基路径 `/data/service/el0/battery`，无 sysfs 时创建 mock 节点 | power_supply_provider.cpp:43 |

相关机制展开见 [battery-Technology.md](battery-Technology.md)；实体职责见 [battery-Entity.md](battery-Entity.md)。
