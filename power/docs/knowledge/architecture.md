# drivers_peripheral_power 架构说明

> 本文描述静态结构：分层、目录、数据模型、构建元数据。运行动态机制见 [power-Technology.md](power-Technology.md)，业务背景见 [business-context.md](business-context.md)，编码规范见 [coding-standards.md](coding-standards.md)，术语速查见 [glossary.md](glossary.md)。

git hash：`7970145eb4e6ecba8d8fd65ef7bda19f97239c50`。本部件仓根目录为 `drivers_peripheral/`，部件子目录为 `power/`，下文所有路径相对 `power/` 子目录（如 `interfaces/hdi_service/src/power_interface_impl.cpp`）。

## 总体架构

### 分层结构

```plantuml
@startuml
package "上层服务（消费方）" {
  [powermgr_service\n(PowerMgrService SA 3301)] as PMS
  [powermgr 应用层\n@ohos.power / inner_api] as APP
}

package "HDI 接口层 drivers_interface_power\n（外部仓，IDL 生成）" {
  [IPowerInterface V1_4\n: IPowerHdiCallback\n: IPowerRunningLockCallback\n: IPowerHdiCallbackExt] as IDL
  [生成 libpower_stub_1.2/1.3/1.4\n+ libpower_proxy_1.*] as STUB
}

package "HDF 驱动入口层" {
  [HdfPowerInterfaceDriverEntry\nmoduleName="power_interface_service"\nHDF_INIT] as DRV
  [HdfPowerInterfaceHost\n{IDeviceIoService, sptr stub}] as HOST
  [PowerInterfaceDriverDispatch\nSbufToParcel→SendRequest] as DISP
}

package "HDI 接口实现层" {
  [PowerInterfaceImpl\n: V1_4::IPowerInterface\n(PowerInterfaceImplGetInstance)] as IMPL
  [PowerDeathRecipient\nPowerDeathRecipientExt] as DR
}

package "运行锁管理层" {
  [RunningLockImpl\n(静态门面, mutex_)] as RL
  [RunningLockCounter\n(type→计数+Infos表)] as RLC
  [RunningLockTimerHandler\n(Utils::Timer 超时回收)] as RLT
}

package "休眠管理层" {
  [Hibernate\n(swap file → disk)] as HIB
  [AutoSuspendLoop\n(守护线程, wakeup_count)] as LOOP
}

package "配置管理层" {
  [PowerConfig\n(singleton, cJSON)] as CFG
  [power_config.json\n(scene→get/set path)] as JSON
}

package "系统操作层" {
  [SystemOperation\n(WriteWakeLock/WakeUnlock)] as SYS
}

package "utils 层" {
  [power_hdf_log.h\n(LOG_DOMAIN 0xD002511)] as LOG
  [PowerXCollie\n(看门狗护栏)] as XCL
}

package "内核 / sysfs" {
  [/sys/power/state] as S_STATE
  [/sys/power/wake_lock] as S_LOCK
  [/sys/power/wake_unlock] as S_UNLOCK
  [/sys/power/wakeup_count] as S_COUNT
  [/sys/power/resume\n/sys/power/resume_offset\n/sys/hibernate/resume] as S_RESUME
}

APP --> PMS
PMS --> IDL : HDI IPC(Proxy)
IDL --> STUB
STUB --> DRV : HDF Bind
DRV --> HOST
HOST --> DISP : cmdId
DISP --> IMPL : ObjectCollector stub
IMPL --> RL : Hold/Unhold
IMPL --> LOOP : StartSuspend
IMPL --> HIB : Hibernate
IMPL --> CFG : ParseConfig
IMPL --> DR : 死亡通知
RL --> RLC : Increase/Decrease
RL --> RLT : RegisterTimer
RL --> SYS : WriteWakeLock/Unlock
RLC --> SYS : 计数0→1写锁
LOOP --> S_COUNT : read/write
LOOP --> S_STATE : echo mem
HIB --> S_RESUME : offset/resume
HIB --> S_STATE : echo disk
SYS --> S_LOCK
SYS --> S_UNLOCK
CFG --> JSON : GetOneCfgFile
IMPL --> XCL
IMPL --> LOG
@enduml
```

要点：

- **两库分离**：HDF 驱动壳 `libpower_driver`（仅 `power_interface_driver.cpp`，interfaces/hdi_service/BUILD.gn:105-134）与 HDI 业务实现 `libpower_interface_service_1.4`（7 个源文件，BUILD.gn:16-101）编译为两个独立共享库，驱动壳在 Bind 时通过 `IPowerInterface::Get(true)` 拉起实现（power_interface_driver.cpp:75）。
- **头文件在 src/ 下**：本部件所有实现头文件（power_interface_impl.h、power_config.h、hibernate.h、running_lock_impl.h 等）放在 `interfaces/hdi_service/src/` 而非 `include/`，与常规布局相反（test/unittest/BUILD.gn:25 直接引用 `src` 头目录）；公共工具头才在 `utils/include/`。
- **无数据成员的服务对象**：PowerInterfaceImpl 类本身无实例数据成员（power_interface_impl.h:103-110 只有两个 private 方法签名），全部运行态状态用文件级 `static` 全局变量承载（power_interface_impl.cpp:77-97），跨实例共享。
- **运行锁三段式**：RunningLockImpl（静态门面）→ RunningLockCounter（计数与锁信息表）→ SystemOperation（sysfs 落地），外加 RunningLockTimerHandler 做超时自动释放。
- **版本嵌套**：业务实现类大多在 `V1_2` 名空间，只有 PowerInterfaceImpl 在 `V1_4`（实现 V1_4 接口，向下兼容 V1_2/V1_3 类型）。

### 目录结构

| 目录 | 职责 |
|---|---|
| interfaces/hdi_service/src/ | HDI 实现：power_interface_impl.h/.cpp（接口落地）、power_interface_driver.cpp（HDF 入口）、power_config.h/.cpp（配置）、hibernate.h/.cpp（S4 休眠）、running_lock_impl.h/.cpp（运行锁门面）、running_lock_counter.h/.cpp（计数器）、running_lock_timer_handler.h/.cpp（超时定时器）、system_operation.h/.cpp（sysfs 封装）。**头文件也在本目录** |
| interfaces/hdi_service/profile/ | power_config.json（场景节点配置，安装到 /vendor/etc/power_config/）+ BUILD.gn（ohos_prebuilt_etc 安装目标） |
| interfaces/hdi_service/BUILD.gn | 两个 ohos_shared_library（libpower_interface_service_1.4、libpower_driver）+ group hdf_power |
| utils/include/ | 公共头：power_hdf_log.h（LOG_DOMAIN）、power_xcollie.h（看门狗类声明） |
| utils/ | power_xcollie.cpp（PowerXCollie 实现，HICOLLIE_ENABLE 条件编译） |
| etc/para/ | init 启动参数：power.para（swap_file_path / swap_dir_path / ulsr_result）、power.para.dac（DAC 权限）+ BUILD.gn |
| test/unittest/src/ | 单元测试：hdf_power_hdi_test.cpp（HDI 接口 330 行）、hdf_power_runninglock_test.cpp（运行锁 954 行） |
| test/unittest/mock/ | mock_system_operation.cpp（桩 sysfs）、mock_wakelock_name.h/.cpp（内存态锁名表） |
| test/fuzztest/ | 三个 fuzzer：power_fuzzer、powerhdi_fuzzer、powerhdistub_fuzzer |
| power.gni | 11 个 declare_args 特性开关 |
| bundle.json | 部件元数据（subsystem=hdf） |
| BUILD.gn | 顶层 group power_entry，聚合 interfaces/hdi_service:hdf_power |

## 关键数据结构

### HDI 类型（来自外部仓 drivers_interface_power）

- `RunningLockInfo`：运行锁信息结构体，含 name（string）、type（RunningLockType）、timeoutMs（int32_t）、pid、uid（running_lock_types.h，HDI 仓）；在本仓 `running_lock_impl.cpp:186-192` 用聚合初始化方式重建（`FillRunningLockInfo`）。
- `RunningLockType`：运行锁类型枚举，有效值 RUNNINGLOCK_BACKGROUND_PHONE / NOTIFICATION / AUDIO / SPORT / NAVIGATION / TASK 六种（running_lock_impl.cpp:175-177 IsValidType 判定）。
- `PowerHdfState`：电源状态枚举 AWAKE / INACTIVE / SLEEP（power_interface_impl.cpp:84 初始化为 AWAKE，:198/:234/:236 切换）。
- `IPowerHdiCallback`：休眠/唤醒回调接口（OnSuspend/OnWakeup），由上层注册（power_interface_impl.h:36 RegisterCallback）。
- `IPowerRunningLockCallback`：运行锁变更回调接口（HandleRunningLockMessage），由上层注册（power_interface_impl.h:38-39）。
- `IPowerHdiCallbackExt`（V1_3）：带 tag 的休眠/唤醒扩展回调（OnSuspendWithTag/OnWakeupWithTag，power_interface_impl.h:75）。

### 配置数据模型

| 结构 | 定义 | 说明 |
|---|---|---|
| PowerSceneConfig | power_config.h:34-37 | `{getPath, setPath}`，一个场景对应两个 sysfs 节点路径（读/写） |
| sceneConfigMap_ | power_config.h:52 | `map<string, PowerSceneConfig>`，场景名→节点配置，由 ParseSceneConfig 填充（power_config.cpp:159-195） |

样例配置 power_config.json:1-12 仅声明一个场景 `wakeuo_cause`（原文拼写），get/set path 均为空串，由产品在 vendor 配置中覆盖。

### 休眠（S4）数据模型

- `swapFileReady_`（hibernate.h:65，`atomic_bool`）：swap 文件就绪标志，InitSwap 成功后置 true。
- `swapMutex_`（hibernate.h:66）：swap 操作互斥锁。
- `staticSwapFileSize`（hibernate.h:67，`static unsigned long long`）：swap 文件大小缓存，首次按内存大小计算（hibernate.cpp:163-187 GetSwapFileSize）。
- `supportSpaceOpt_`（hibernate.h:68，默认 true）：空间优化开关，从 HCS `dynamic_swapfile/s4_skip_space_optimization` 读取（hibernate.cpp:110-131）。

### 运行锁数据模型

- `lockCounters_`（running_lock_impl.h:62，`map<RunningLockType, shared_ptr<RunningLockCounter>>`）：按类型分桶的计数器表，懒创建（running_lock_impl.cpp:56-65）。
- `runninglockInfos_`（running_lock_counter.h:61，`map<string, RunningLockInfo>`）：同一类型下按 name 去重的锁信息表，counter_ 为其 size 的影子计数（running_lock_counter.cpp:37/53）。
- `runninglockTimerMap_`（running_lock_timer_handler.h:44，`map<RunningLockType, map<string, uint32_t>>`）：定时器 ID 二级映射表（类型→名称→timerId）。

### 挂起守护线程模型

文件级静态状态（power_interface_impl.cpp:77-97）：

| 变量 | 行号 | 类型 | 含义 |
|---|---|---|---|
| g_mutex | :77 | mutex | 回调注册/锁操作互斥 |
| g_suspendMutex | :78 | mutex | 挂起循环互斥（配合 cv） |
| g_suspendCv | :79 | condition_variable | 挂起等待/唤醒信号 |
| g_daemon | :80 | unique_ptr<thread> | 挂起守护线程句柄 |
| g_suspending | :81 | atomic_bool | 守护线程运行标志 |
| g_suspendRetry | :82 | atomic_bool | 重试使能标志（StopSuspend 置 false） |
| wakeupCountFd | :83 | UniqueFd | wakeup_count 节点持久 fd |
| g_powerState | :84 | PowerHdfState | 当前电源状态（初始 AWAKE） |
| g_callback | :95 | sptr<IPowerHdiCallback> | 上层回调句柄 |
| waitTime_ | :76 | chrono::milliseconds | 当前重试间隔（指数退避） |

## 构建元数据

### bundle.json（bundle.json:1-63）

- 部件名 `@ohos/drivers_peripheral_power`（:2），description `power_hdf`（:3），version `3.1`（:4）。
- subsystem `hdf`（:14），adapted_system_type `["standard", "small"]`（:28），rom `981KB`（:29），ram `6000KB`（:30）。
- deps.components：bounds_checking_function、cJSON、c_utils、config_policy、drivers_interface_power、hdf_core、hicollie、hilog、hisysevent、libxml2、ipc、init 共 12 项（:32-45）。
- features 11 项（:15-27）与 power.gni declare_args 一一对应。
- build.sub_component 三个目标（:51-54）：`etc/para:power_para`、`etc/para:power_para_dac`、`:power_entry`。

### power.gni declare_args 开关（power.gni:14-27）

| 开关 | 默认 | 编译宏 / 效果 | BUILD.gn 落点 |
|---|---|---|---|
| drivers_peripheral_power_wakeup_cause_path | false | `DRIVER_PERIPHERAL_POWER_WAKEUP_CAUSE_PATH`，启用唤醒原因读取 + 安装 power_config.json | BUILD.gn:65-67、:142-144 |
| drivers_peripheral_power_suspend_with_tag | false | `DRIVER_PERIPHERAL_POWER_SUSPEND_WITH_TAG`，带 tag 休眠 + Ext 回调 + init parameters 依赖 | BUILD.gn:69-71、:73-75 |
| drivers_peripheral_power_enable_s4 | false | `DRIVERS_PERIPHERAL_POWER_ENABLE_S4`，编译 hibernate.cpp + init parameters 依赖 | BUILD.gn:69-71、:81-84 |
| drivers_peripheral_power_faster_retry_of_sleep | false | `FASTER_RETRY_OF_SLEEP`，挂起重试 100ms/5763ms（手机平板） | power_interface_impl.cpp:64/71 |
| drivers_peripheral_power_slower_retry_of_sleep | false | `SLOWER_RETRY_OF_SLEEP`，挂起重试 500ms（PC） | power_interface_impl.cpp:66 |
| drivers_peripheral_power_hicollie | false | `HICOLLIE_ENABLE`，链接 hicollie 库启用看门狗 | BUILD.gn:56-59 |
| drivers_peripheral_power_config_policy | true | 链接 config_policy（GetOneCfgFile 产品配置覆盖） | BUILD.gn:61-63 |
| drivers_peripheral_power_c_utils | true | 链接 c_utils + bounds_checking_function | BUILD.gn:48-53 |
| drivers_peripheral_power_hisysevent | true | 链接 hisysevent（声明依赖） | bundle.json:41 |
| drivers_peripheral_power_host_sched_priority | false | `DRIVERS_PERIPHERAL_POWER_HOST_SCHED_PRIORITY`，守护线程设 SCHED_FIFO | power_interface_impl.cpp:212-219 |
| drivers_peripheral_power_enable_force_suspend_ignoring_wakelock | false | `DRIVERS_PERIPHERAL_POWER_ENABLE_FORCE_SUSPEND_IGNORING_WAKELOCK`，跳过 AutoSuspendLoop，启用忽略 wakelock 强制休眠 | BUILD.gn:94-96、power_interface_impl.cpp:190-192 |

### 产物库（interfaces/hdi_service/BUILD.gn）

| target | 类型 | 源文件 | 安装位置 |
|---|---|---|---|
| libpower_interface_service_1.4 | ohos_shared_library | power_xcollie.cpp + power_config.cpp + power_interface_impl.cpp + running_lock_counter.cpp + running_lock_impl.cpp + running_lock_timer_handler.cpp + system_operation.cpp（+ 条件 hibernate.cpp） | chipset_base_dir |
| libpower_driver | ohos_shared_library (shlib_type=hdi) | power_interface_driver.cpp | chipset_base_dir |

两者均启用 `cfi=true`、`cfi_cross_dso=true`、`branch_protector_ret="pac_ret"`（BUILD.gn:17-22、:106-111）。group `hdf_power`（:136-145）聚合二者，wakeup_cause_path 开启时追加 `profile:power_hdi_service_config`。

### init 参数（etc/para/）

power.para:14-16 声明三个系统参数：`const.hdi_power.swap_file_path`（默认 `/data/power/swapfile`）、`const.hdi_power.swap_dir_path`（默认 `/data/power`）、`persist.hdi_power.ulsr_result`（空串）。power.para.dac:14-16 设定 DAC 权限，前两者 `power_host:power_host:0444`，后者 `power_host:power_host:0775`。这些参数在 hibernate.cpp:85-86（swap 路径）与 power_interface_impl.cpp:102/320/331（ulsr_result）被读取。
