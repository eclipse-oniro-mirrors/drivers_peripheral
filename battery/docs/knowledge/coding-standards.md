# drivers_peripheral_battery 编码规范

> 从现有代码归纳，修改代码前先对齐本节。通用背景见 [business-context.md](business-context.md)，架构总览见 [architecture.md](architecture.md)。

## 命名规范

| 项 | 约定 | 示例 |
|---|---|---|
| 类/结构体 | PascalCase | `BatteryInterfaceImpl`（battery_interface_impl.h:30）、`PowerSupplyProvider`（power_supply_provider.h:32）、`BatteryConfig`（battery_config.h:34） |
| 成员变量 | trailing underscore | `powerSupplyProvider_`、`batteryCallback_`、`loop_`（battery_interface_impl.h:69-71）；`batterySysfsInfo_`、`nodeNames_`、`path_`、`index_`（power_supply_provider.h:122、:162-166） |
| 函数/方法 | PascalCase | `Init`、`Register`、`GetCapacity`、`ParseCapacity`（battery_interface_impl.h:34-56、power_supply_provider.h:80） |
| 常量 | `constexpr` + UPPER_SNAKE | `MAX_SYSFS_SIZE`（power_supply_provider.cpp:35）、`POWER_SUPPLY_BASE_PATH`（:42）、`UEVENT_MSG_LEN`（battery_thread.cpp:36）、`TIMER_FAST_SEC`（:37） |
| 全局/静态 | `g_` 前缀 | `g_batteryInfo`（power_supply_provider.cpp:63）、`g_callback`（battery_thread.cpp:41）、`g_deathRecipient`、`g_isHdiStart`（battery_interface_impl.cpp:26-27）、`g_batteryInterfaceDriverEntry`（battery_interface_driver.cpp:107） |
| 名空间 | `OHOS::HDI::Battery::V2_0` | 全仓统一（battery_interface_impl.h:26-29）；`BatteryXCollie` 在 `OHOS::HDI::Battery`（battery_xcollie.h:22-24，无 V2_0） |
| 枚举 | UPPER_SNAKE | `BATTERY_HEALTH_GOOD`（power_supply_provider.h:37）、`CHARGE_STATE_ENABLE`（:48）、`PLUGGED_TYPE_USB`（:58）、`EVENT_UEVENT_FD`（battery_thread.h:33） |
| 内部静态 inline 工具 | PascalCase Assigner/Converter 后缀 | `CapacityAssigner`、`HealthStateEnumConverter`（power_supply_provider.h:126-140） |

## 头文件与依赖

- 公共数据结构头文件 `batteryd_api.h` 放 `interfaces/include/`，供 HDI 实现层与 utils 层共享（battery_interface_impl.h:21、power_supply_provider.h:25 均 include）。
- HDI 接口版本依赖写死 `#include "v2_0/ibattery_interface.h"`（battery_interface_impl.h:24）、`"v2_0/ibattery_callback.h"`（battery_thread.h:25），驱动入口引用 `"v2_0/battery_interface_stub.h"`（battery_interface_driver.cpp:19）；版本由 `drivers_interface_battery` 仓主导，本仓只消费 stub/proxy 生成物。
- utils 层头文件（`battery_log.h`、`battery_xcollie.h`、`hdf_battery_json_utils.h`）放 `utils/include/`，BUILD.gn include_dirs 显式声明 `"../../utils/include"`（interfaces/hdi_service/BUILD.gn:27）。
- 配置解析依赖 cJSON，经 `#include <cJSON.h>` 引入（battery_config.h:26）；JSON 校验统一走 `HdfBatteryJsonUtils` 工具（`hdf_battery_json_utils.h:25-49`），不裸调 cJSON 判断。
- 新增仓外依赖必须同步 bundle.json 的 deps.components（bundle.json:23-35）与 battery.gni 的 declare_args 特性开关（battery.gni:14-18）+ BUILD.gn 的 external_deps 条件分支（interfaces/hdi_service/BUILD.gn:47-61）。

## IPC 与智能指针

- HDF 驱动入口中 stub 对象用 `sptr<IRemoteObject>`（battery_interface_driver.cpp:27），经 `ObjectCollector::GetInstance().GetOrNewObject(serviceImpl, IBatteryInterface::GetDescriptor())` 创建（:84-85），实现 HDI→IPC 的桥接。
- 回调对象一律 `sptr<IBatteryCallback>`（battery_interface_impl.h:35、:71），注册时经 `hdi_objcast<IBatteryCallback>(callback)` 转 `IRemoteObject` 后挂死亡通知（battery_interface_impl.cpp:364-365）。
- 死亡通知用嵌套类 `BatteryDeathRecipient : IRemoteObject::DeathRecipient`，持有 `wptr<BatteryInterfaceImpl>` 弱引用避免环（battery_interface_impl.h:58-66）。
- 组件对象用 `std::unique_ptr`（`powerSupplyProvider_`、`loop_`，battery_interface_impl.h:69-70；`provider_`，battery_thread.h:66），生命周期随 BatteryInterfaceImpl。
- 实现实例工厂用 `extern "C" BatteryInterfaceImplGetInstance`（battery_interface_impl.cpp:30-44），裸 `new` 返回，由 ObjectCollector 管理——HDI 服务实例不走 sptr，由 HDF 框架托管。
- 线程对象用 `std::unique_ptr<std::thread>`（battery_thread.h:68），析构时 `join`（battery_thread.cpp:47-49）。

## 错误处理与日志

- 返回值用 `int32_t` HDF 错误码（`hdf_base.h`）：成功 `HDF_SUCCESS`（=0），文件 IO 失败 `HDF_ERR_IO`（power_supply_provider.cpp:300、:310、:316），参数错误 `HDF_ERR_INVALID_PARAM`（battery_interface_impl.cpp:80），内存分配失败 `HDF_ERR_MALLOC_FAIL`（:51、:62），不支持 `HDF_ERR_NOT_SUPPORT`（:272、:282、:355），fd 无效 `HDF_ERR_BAD_FD`（battery_thread.cpp:127、:135、:151），通用失败 `HDF_FAILURE`（battery_interface_impl.cpp:206、:236、:248；battery_interface_driver.cpp:65、:81、:89）。不用裸 -1。
- 日志用宏 `BATTERY_HILOGD/I/W/E/F(domain, format, ...)`，domain 取 `COMP_HDI`、`COMP_DRV`、`FEATURE_BATT_INFO`、`LABEL_TEST`（battery_log.h:53-64）。敏感字段标 `%{public}` 明确可见性，如 `sceneName.c_str()`（battery_interface_impl.cpp:281、:309、:353），路径值 `path.c_str()`（power_supply_provider.cpp:1079）。
- 日志域 ID `0xD002923`（BATTERY_HDI_DOMAIN_ID_START，battery_log.h:48），标签 "BatteryHdi"/"BatteryDrv"/"BatteryInfo"/"BatteryTest"（:77-82）。
- 关键 HDI 入口创建看门狗护栏：`Battery::BatteryXCollie batteryXcollie("Battery_SetBatteryConfig");`（battery_interface_impl.cpp:261、:287、:316），工具在 battery_xcollie.h:25-38，默认超时 5 秒（:27），HICOLLIE_ENABLE 门控（battery_xcollie.cpp:29-34）。
- 文件描述符保护：所有 open 的 fd 经 `fdsan_exchange_owner_tag(fd, 0, DRIVERS_PERIPHERAL_BATTERY_FDSAN_TAG)` 设标签（power_supply_provider.cpp:312、battery_thread.cpp:73），close 时 `fdsan_close_with_tag(fd, TAG)`（power_supply_provider.cpp:87、battery_thread.cpp:50），防止 fd 被 double-close 或误用。tag 值 `0XD002923`（power_supply_provider.cpp:28、battery_thread.cpp:27）。
- 写操作先判空再落值：`SetConfigByPath` 先 `path.empty()` 判空（power_supply_provider.cpp:1082-1085），`SetChargingLimit` 先 `chargerLimitList.empty()` 判空（:1053-1056）。

## 并发规范

- HDI 方法注册/注销用 `std::mutex mutex_`（battery_interface_impl.h:68），`Register`/`UnRegister` 全程 `lock_guard`（battery_interface_impl.cpp:77、:99）。
- sysfs 文件 fd 缓存用 `std::mutex mutex_`（power_supply_provider.h:167），`ReadSysfsFile` 内两段锁（读缓存 :289、写缓存 :321），析构时加锁清理（:84）。
- 节点名路径映射表用 `std::mutex nodeNamePathMapMutex_`（power_supply_provider.h:168），`ParsePluggedMaxCurrent`/`ParsePluggedMaxVoltage` 查 `nodeNamePathMap_` 时加锁（:418、:440）。
- uevent 线程独立运行于 `std::thread`（battery_thread.h:68），线程名 `pthread_setname_np(..., "battery_thread")`（battery_thread.cpp:300）；运行标志 `std::atomic_bool isRunning_`（battery_thread.h:69），析构置 false 后 join（battery_thread.cpp:46-49）。
- 回调对象跨线程共享用全局 `static sptr<IBatteryCallback> g_callback`（battery_thread.cpp:41），由 `InitCallback` 写入（:53-56），uevent 线程读后调 `Update`（:211-215）——**此处无锁，依赖 sptr 原子引用计数，但 Register 与 uevent 回调并发写 g_callback 存在竞态窗口**（见 [battery-Technology.md](battery-Technology.md) 机制一边界）。
- epoll 事件循环不阻塞 uevent 回调：`UeventCallback` 内只做 recv→匹配→读 sysfs→推送，不做长计算（battery_thread.cpp:164-183）。

## 配置与兼容

- 充电行为调配置不调代码：改 `battery_config.json`（schema 见 [architecture.md](architecture.md) 配置视角图），新增 charge_scene 字段必须向后兼容（旧配置可忽略该键）。
- 特性开关只经 battery.gni 的 declare_args（:14-18），配套 BUILD.gn 条件分支（interfaces/hdi_service/BUILD.gn:47-61）：`drivers_peripheral_battery_feature_config_policy` 控制 `config_policy:configpolicy_util` 依赖，`drivers_peripheral_battery_feature_c_utils` 控制 `c_utils:utils` + `bounds_checking_function:libsec_shared` 依赖，`drivers_peripheral_battery_feature_hicollie` 控制 `hicollie:libhicollie` 依赖 + `HICOLLIE_ENABLE` 宏定义。
- 配置路径兜底链不可破坏：`GetOneCfgFile`（config_policy 产品覆盖）→ `VENDOR_BATTERY_CONFIG_PATH`（`/vendor/etc/battery/battery_config.json`）→ 空路径（battery_config.cpp:78-85、:151-166）。
- sysfs 路径安全校验：`IsValidSysPath` 用 `realpath` 解析后限定 `/sys`（前 4 字节）或 `/data`（前 5 字节）前缀（battery_config.cpp:364-373），防止配置注入任意路径写入。
- 枚举映射表与 HDI 枚举对齐：PowerSupplyProvider 内部枚举注释 "Keep it same as the BatteryHealthState in battery_info.h"（power_supply_provider.h:34）、"Keep it same as the ChargeType in charger.h"（:63），改枚举值需同步 HDI 接口定义。

## 测试规范

- 单测统一 HWTEST_F 宏 + Gtest；测试入口在 `interfaces/hdi_service/test/unittest/src/`（hdi_service_test.cpp、hdi_battery_config_test.cpp、hdi_interface_test.cpp）。
- 单测通过 `-Dprivate=public -Dprotected=public` 编译宏突破访问控制（unittest/BUILD.gn:36-37），或 `#define private public`（hdi_interface_test.cpp:19-21）直接测试私有方法。
- 测试用 `IBatteryInterface::Get(true)` 获取真实 HDI 代理做接口级验证（hdi_interface_test.cpp:39），mock 数据通过创建 `/data/service/el0/battery/` 下 sysfs 文件注入（:58-68）。
- 新增 HDI 方法必须配套 fuzzer：现有 2 个——`batteryhdi_fuzzer`（HDI 方法模糊测试）与 `batteryhdistub_fuzzer`（stub 分发模糊测试），聚合在 test/fuzztest/BUILD.gn（test/BUILD.gn:26-31）。
