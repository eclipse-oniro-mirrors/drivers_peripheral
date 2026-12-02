# drivers_peripheral_power API实体知识

按API组组织，每组一张五维表：**接口定义、语义与场景、规格与约束、知识关联、代码与符号**。路径相对仓根；本部件为HDI接口实现侧仓，HDI接口定义在跨仓 `drivers/interface/power/`。

> 源码基线：`1fb34ef1367a321d7344b1ca8f1fbeb380964adc`。API分组与总览见 [api-inventory.md](api-inventory.md)；本页聚焦"对外契约"——HDI接口实现侧的方法语义与实现支撑类。

## PowerInterfaceImpl（HDI接口实现侧）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/hdi_service/src/power_interface_impl.h`（`libpower_interface_service_1.4`） |
| 关键方法 | `Init()` — 解析配置并初始化（含条件Hibernate初始化）；`RegisterCallback(const sptr<IPowerHdiCallback>&)` — 注册休眠/唤醒状态回调；`RegisterRunningLockCallback(const sptr<IPowerRunningLockCallback>&)` — 注册运行锁回调（deprecated）；`UnRegisterRunningLockCallback()` — 注销运行锁回调（deprecated）；`SetSuspendTag(const std::string&)` — 设置休眠标签（条件编译）；`StartSuspend()` — 启动自动休眠循环；`StopSuspend()` — 停止休眠重试；`ForceSuspend()` — 强制休眠（转为主动休眠）；`ForceSuspendEx(const std::string& mode, const std::string& tag)` — 扩展强制休眠（V1_4新增，@since 7.0）；`Hibernate()` — S4休眠（条件编译）；`SuspendBlock(const std::string&)` — 写wake_lock（deprecated）；`SuspendUnblock(const std::string&)` — 写wake_unlock（deprecated）；`PowerDump(std::string&)` — dump系统电源状态信息；`HoldRunningLock(const RunningLockInfo&)` — 持有运行锁；`UnholdRunningLock(const RunningLockInfo&)` — 释放运行锁；`HoldRunningLockExt(const RunningLockInfo&, uint64_t, const std::string&)` — 扩展持有运行锁（deprecated）；`UnholdRunningLockExt(const RunningLockInfo&, uint64_t, const std::string&)` — 扩展释放运行锁（deprecated）；`GetWakeupReason(std::string&)` — 获取唤醒原因（条件编译）；`SetPowerConfig(const std::string&, const std::string&)` — 按场景名设置电源配置；`GetPowerConfig(const std::string&, std::string&)` — 按场景名读取电源配置；`RegisterPowerCallbackExt(const sptr<IPowerHdiCallbackExt>&)` — 注册带标签的休眠/唤醒回调（条件编译）；`UnRegisterPowerCallbackExt(const sptr<IPowerHdiCallbackExt>&)` — 注销Ext回调（条件编译） |
| 数据类型 | `RunningLockInfo`（跨仓生成的 running_lock_types.h，含name/type）；`PowerHdfState`（跨仓生成的 power_types.h，AWAKE/INACTIVE/SLEEP）；`RunningLockType`（跨仓枚举）；`IPowerHdiCallback`（跨仓回调接口，OnSuspend/OnWakeup）；`IPowerHdiCallbackExt`（V1_3回调接口，OnSuspendWithTag/OnWakeupWithTag）；`IPowerRunningLockCallback`（跨仓回调接口，deprecated） |
| 获取方式 | HDF框架通过 `PowerInterfaceImplGetInstance()`（`interfaces/hdi_service/src/power_interface_impl.cpp` 中 `extern "C"` 工厂函数）创建实例并调用 `Init()`；HDF驱动Bind时通过 `IPowerInterface::Get(true)` 获取实现 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 实现跨仓 `IPowerInterface` V1_4（继承V1_3全部方法）。`StartSuspend` 启动后台AutoSuspendLoop线程，返回值是"受理成功"——实际休眠在循环中异步执行；`StopSuspend` 仅停止重试标志，不中断已进入的休眠；`HoldRunningLock`/`UnholdRunningLock` 委托 `RunningLockImpl` 管理计数；`Hibernate` 在 `drivers_peripheral_power_enable_s4` 开启时执行S4休眠，否则返回 `HDF_FAILURE` |
| 典型调用流程 | StartSuspend → 设置g_suspending=true → 创建AutoSuspendLoop线程(detach) → 循环：读wakeup_count → 写wakeup_count → NotifyCallback(CMD_ON_SUSPEND) → DoSuspend(写/sys/power/state) → NotifyCallback(CMD_ON_WAKEUP)。HoldRunningLock → RunningLockImpl::Hold → 写/sys/power/wake_lock |
| 前置条件 | `Init()` 已执行（PowerConfig解析完成）；sysfs电源节点存在（/sys/power/state、/sys/power/wake_lock、/sys/power/wake_unlock、/sys/power/wakeup_count）；`RegisterCallback` 需在StartSuspend前调用以接收回调 |
| 后置状态 | StartSuspend后g_suspending=true，AutoSuspendLoop线程持续运行直到进程退出；StopSuspend后g_suspendRetry=false但线程不退出；HoldRunningLock成功后wake_lock计数+1；UnholdRunningLock成功后计数-1，计数为0时允许休眠 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无ohos.permission声明；HDI调用经HDF框架鉴权，消费方为系统服务power_manager；sysfs电源节点需HDF进程有读写权限 |
| 错误码 | `HDF_SUCCESS`(0)成功；`HDF_FAILURE`(-1)通用失败（如sysfs写入失败、feature未启用时Hibernate/GetWakeupReason）；`HDF_ERR_INVALID_PARAM`(-3)参数无效（如SuspendBlock/SuspendUnblock的name为空）；`HDF_ERR_NOT_SUPPORT`(-7)场景配置不支持（如sceneConfigMap为空）；`HDF_ERR_BAD_FD`(-4)文件打开失败（GetPowerConfig路径不存在）。错误码定义在 `hdf_base.h` |
| 线程与并发 | `g_mutex` 保护回调注册与SuspendBlock/Unblock；`g_suspendMutex`+`g_suspendCv` 保护AutoSuspendLoop循环；AutoSuspendLoop为独立detach线程；`HoldRunningLock`/`UnholdRunningLock` 委托RunningLockImpl（内部mutex保护） |
| 容量与配额 | 单实例单回调（`g_callback` 全局单值，RegisterCallback仅首次生效）；Ext回调同样单值（`g_callbackExt`）；休眠重试间隔由 `DEFAULT_WAIT_TIME` 控制（100ms/500ms/1000ms，由feature开关决定），最大 `MAX_WAIT_TIME`（5763ms/60s） |
| 稳定性等级 | HDI版本化：实现 `IPowerInterface` V1_4，接口签名由跨仓IDL冻结。详见 [api-conventions.md](api-conventions.md) |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | 跨仓 `drivers/interface/power/v1_2/`、`drivers/interface/power/v1_3/` 与 `drivers/interface/power/v1_4/` 生成stub与接口头（`libpower_stub_1.2`、`libpower_stub_1.3`、`libpower_stub_1.4`）；HDF框架（`hdf_core`）提供驱动注册与IPC分发；init系统参数服务（`etc/para/power.para`） |
| 下游影响 | power_manager 服务通过HDI客户端调用本实现控制系统休眠/唤醒；休眠/唤醒状态经回调通知power_manager触发状态更新；运行锁阻止系统休眠 |
| 平级关联 | `RunningLockImpl` 为运行锁支撑；`Hibernate` 为S4休眠支撑（条件编译）；`PowerConfig` 为场景配置支撑 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/hdi_service/src/power_interface_impl.h` |
| 实现入口 | `interfaces/hdi_service/src/power_interface_impl.cpp`（`PowerInterfaceImplGetInstance` 工厂函数 + 全部方法实现 + AutoSuspendLoop/DoSuspend/NotifyCallback） |
| IPC接口码/协议 | HDI Stub由跨仓生成的 `v1_4/power_interface_stub.h`（`drivers_interface_power:libpower_stub_1.4`）提供；驱动入口 `interfaces/hdi_service/src/power_interface_driver.cpp`（moduleName为 `power_interface_service`） |
| 测试参考 | `test/unittest/src/hdf_power_hdi_test.cpp`（接口测试）、`test/unittest/src/hdf_power_runninglock_test.cpp`（运行锁测试）、`test/fuzztest/power_fuzzer/`（Fuzz测试） |

## RunningLockImpl（运行锁实现）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/hdi_service/src/running_lock_impl.h`（`libpower_interface_service_1.4`） |
| 关键方法 | `Hold(const RunningLockInfo&, uint64_t lockid=0, const std::string& bundleName="")` — 持有运行锁；`Unhold(const RunningLockInfo&, ...)` — 释放运行锁；`HoldLock(const RunningLockInfo&, ...)` — 扩展持有（供HoldRunningLockExt调用）；`UnholdLock(const RunningLockInfo&, ...)` — 扩展释放；`Clean()` — 清理全部运行锁；`GetCount(RunningLockType)` — 获取指定类型锁计数；`GetRunningLockTag(RunningLockType)` — 获取wake_lock标签；`SetDefaultTimeOutMs(int32_t)` — 设置默认超时；`RegisterRunningLockCallback(const sptr<IPowerRunningLockCallback>&)` — 注册运行锁回调；`NotifyChanged(...)` — 通知运行锁状态变化 |
| 数据类型 | `RunningLockInfo`（跨仓生成的 running_lock_types.h）；`RunningLockType`（跨仓枚举）；`RunningLockCounter`（`interfaces/hdi_service/src/running_lock_counter.h`，计数器）；`RunningLockTimerHandler`（`interfaces/hdi_service/src/running_lock_timer_handler.h`，超时处理） |
| 获取方式 | 全静态方法，由 `PowerInterfaceImpl` 直接调用 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 管理运行锁的持有/释放计数，写内核wake_lock/wake_unlock节点阻止/允许系统休眠。`Hold` 增加计数并写wake_lock；`Unhold` 减少计数，计数归零时写wake_unlock；`HoldLock`/`UnholdLock` 为扩展接口（带lockid与bundleName，用于后台运行锁管理） |
| 典型调用流程 | Hold → 校验type有效性 → FillRunningLockInfo填充信息 → RunningLockCounter计数+1 → 写/sys/power/wake_lock → 若有超时则启动RunningLockTimerHandler定时器 |
| 前置条件 | sysfs wake_lock/wake_unlock节点存在；`lockCounters_` 已初始化 |
| 后置状态 | Hold成功后wake_lock计数+1，系统被阻止休眠；Unhold成功后计数-1，归零时系统允许休眠；Clean清零全部计数并写wake_unlock |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无（sysfs节点由内核权限控制） |
| 错误码 | `HDF_SUCCESS` 成功；`HDF_FAILURE` 类型无效或写入失败 |
| 线程与并发 | `mutex_` 静态互斥锁保护全部操作 |
| 容量与配额 | 无硬性上限（内核wake_lock有数量限制但本层不校验） |
| 稳定性等级 | 自由演进：本部件内部实现支撑类，无对外兼容承诺 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | Linux内核wake_lock机制（/sys/power/wake_lock、/sys/power/wake_unlock）；`RunningLockCounter`、`RunningLockTimerHandler` |
| 下游影响 | Hold/Unhold改变系统休眠能力；NotifyChanged通知IPowerRunningLockCallback |
| 平级关联 | `SystemOperation`（`interfaces/hdi_service/src/system_operation.h`）提供WriteWakeLock/WriteWakeUnlock静态方法 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/hdi_service/src/running_lock_impl.h` |
| 实现入口 | `interfaces/hdi_service/src/running_lock_impl.cpp` |
| IPC接口码/协议 | 无（纯进程内调用） |
| 测试参考 | `test/unittest/src/hdf_power_runninglock_test.cpp`（运行锁测试）、`test/unittest/mock/mock_wakelock_name.cpp`（mock） |

## Hibernate（S4休眠，条件编译）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/hdi_service/src/hibernate.h`（`libpower_interface_service_1.4`，仅 `drivers_peripheral_power_enable_s4` 为true时编译） |
| 关键方法 | `Init()` — 初始化swap文件；`DoHibernate()` — 执行S4休眠 |
| 数据类型 | 无对外类型（内部使用 `std::atomic_bool swapFileReady_`、`std::mutex initMutex_`） |
| 获取方式 | `Hibernate::GetInstance()` 单例 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 实现S4（hibernation）休眠：创建swap文件、写入resume offset、触发内核hibernation。`Init` 检查并创建swap文件；`DoHibernate` 写入power_state触发S4。仅当 `drivers_peripheral_power_enable_s4` feature开启时可用 |
| 典型调用流程 | PowerInterfaceImpl::Init → Hibernate::GetInstance().Init() → 检查swap文件 → 若不存在则CreateSwapFile → EnableSwap。Hibernate() → DoHibernate → WriteOffsetAndResume → WritePowerState |
| 前置条件 | `drivers_peripheral_power_enable_s4` 为true；swap文件路径由 `etc/para/power.para` 的 `const.hdi_power.swap_file_path` 定义；内核支持hibernation |
| 后置状态 | Init成功后 `swapFileReady_=true`；DoHibernate后系统进入S4休眠，唤醒后恢复执行 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无（需root权限写swap文件与power_state） |
| 错误码 | `HDF_SUCCESS` 成功；`HDF_FAILURE` swap文件创建失败或内核不支持 |
| 线程与并发 | `initMutex_` 保护Init；`swapFileReady_` 原子标志避免重复初始化 |
| 容量与配额 | 无硬性配额 |
| 稳定性等级 | 自由演进：条件编译特性，行为由feature开关控制 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | Linux内核hibernation机制；init系统参数（swap文件路径） |
| 下游影响 | `PowerInterfaceImpl::Hibernate()` 委托本类执行S4休眠 |
| 平级关联 | 与S3（StartSuspend/DoSuspend写/sys/power/state "mem"）互补，S4持久化内存到swap文件 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/hdi_service/src/hibernate.h` |
| 实现入口 | `interfaces/hdi_service/src/hibernate.cpp`（仅 `DRIVERS_PERIPHERAL_POWER_ENABLE_S4` 定义时编译） |
| IPC接口码/协议 | 无（纯进程内调用） |
| 测试参考 | 待核实（S4功能依赖硬件与内核支持，单测覆盖有限） |

## PowerConfig与配置声明（配置声明）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/hdi_service/src/power_config.h`（`libpower_interface_service_1.4`）；配置文件 `interfaces/hdi_service/profile/power_config.json`、`etc/para/power.para` |
| 关键方法 | `PowerConfig::GetInstance()` — 单例获取；`ParseConfig()` — 解析power_config.json；`GetPowerSceneConfigMap()` — 获取场景配置映射（getPath/setPath） |
| 数据类型 | `PowerSceneConfig`（getPath/setPath）；`sceneConfigMap_`（map<string, PowerSceneConfig>） |
| 获取方式 | `PowerConfig::GetInstance()` 单例，在 `PowerInterfaceImpl::Init()` 中调用 `ParseConfig()` |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 解析 `power_config.json` 配置文件，为PowerInterfaceImpl提供场景配置映射。scene配置驱动 `SetPowerConfig`/`GetPowerConfig` 两个HDI方法的路由——按sceneName查找对应get/set路径。`power.para` 提供系统参数（swap文件路径），由init系统参数服务加载 |
| 典型调用流程 | Init() → PowerConfig::GetInstance().ParseConfig() → cJSON解析JSON → 填充sceneConfigMap_ → SetPowerConfig/GetPowerConfig 按sceneName查找路径 → 打开文件读写 |
| 前置条件 | `power_config.json` 存在且为合法JSON；cJSON库可用 |
| 后置状态 | 配置解析后常驻内存（单例）；`power.para` 由init加载为系统参数常驻 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无 |
| 错误码 | `ParseConfig()` 返回bool；`SetPowerConfig` 场景不存在返回 `HDF_FAILURE`，配置空返回 `HDF_ERR_NOT_SUPPORT`，文件打开失败返回 `HDF_FAILURE`；`GetPowerConfig` 文件打开失败返回 `HDF_ERR_BAD_FD` |
| 线程与并发 | `mutex_` 保护单例创建；解析后只读访问 |
| 容量与配额 | 无硬性配额 |
| 稳定性等级 | 自由演进：JSON结构与para参数可随版本变更；feature开关（`power.gni` 中10项）控制API行为 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | cJSON库；配置文件由 `interfaces/hdi_service/profile/BUILD.gn` 安装（条件：`drivers_peripheral_power_wakeup_cause_path` 为true时安装 `power_hdi_service_config`）；`etc/para/BUILD.gn` 安装para文件 |
| 下游影响 | `PowerInterfaceImpl` 的场景配置路由依赖本配置；`GetWakeupReason` 依赖 `wakeuo_cause` 场景配置（条件编译） |
| 平级关联 | `power.gni` 中的feature开关控制多种行为：`suspend_with_tag`（带标签休眠+Ext回调）、`enable_s4`（S4休眠）、`wakeup_cause_path`（唤醒原因）、`faster_retry_of_sleep`/`slower_retry_of_sleep`（重试间隔）、`host_sched_priority`（线程优先级） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/hdi_service/src/power_config.h` |
| 实现入口 | `interfaces/hdi_service/src/power_config.cpp` |
| 配置文件 | `interfaces/hdi_service/profile/power_config.json`、`etc/para/power.para` |
| IPC接口码/协议 | 无（纯进程内调用） |
| 测试参考 | `test/unittest/src/hdf_power_hdi_test.cpp`（含配置相关测试） |
