# drivers_peripheral_power 编码规范

> 从现有代码归纳，修改代码前先对齐本节。通用背景见 [business-context.md](business-context.md)，静态结构见 [architecture.md](architecture.md)，术语见 [glossary.md](glossary.md)。

## 命名规范

| 项 | 约定 | 示例 |
|---|---|---|
| 类/结构体 | PascalCase | `PowerInterfaceImpl`（power_interface_impl.h:30）、`RunningLockCounter`（running_lock_counter.h:28）、`Hibernate`（hibernate.h:27） |
| 名空间 | 嵌套 `OHOS::HDI::Power::V1_X` | V1_4（power_interface_impl.h:29）、V1_2（running_lock_impl.h:32、power_config.h:31、hibernate.h:26）；utils 层 PowerXCollie 在 `OHOS::HDI::Power`（power_xcollie.h:22-24，不带版本号） |
| 函数/方法 | PascalCase | `HoldRunningLock`（power_interface_impl.h:59）、`WriteWakeLock`（system_operation.h:27）、`DoHibernate`（hibernate.h:36） |
| 静态方法（门面） | 全 static，PascalCase | `RunningLockImpl::Hold`（running_lock_impl.h:35）、`SystemOperation::WriteWakeLock`（system_operation.h:27） |
| 成员变量 | trailing underscore | `swapFileReady_`（hibernate.h:65）、`swapMutex_`（hibernate.h:66）、`sceneConfigMap_`（power_config.h:52）、`instance_`（power_config.h:54）；RunningLockCounter 用 const 成员 `type_`/`tag_`（running_lock_counter.h:58-59） |
| 静态成员 | trailing underscore 同成员 | `RunningLockImpl::mutex_`（running_lock_impl.h:59）、`PowerConfig::instance_`（power_config.h:54）、`Hibernate::staticSwapFileSize`（hibernate.h:67，static 成员用全小写无下划线——例外） |
| 文件级静态全局 | `g_` 前缀 | `g_callback`/`g_deathRecipient`/`g_isHdiStart`（power_interface_impl.cpp:95-97）、`g_suspending`/`g_suspendRetry`/`g_daemon`/`g_powerState`（:81-84）、`g_mutex`/`g_suspendMutex`/`g_suspendCv`（:77-79） |
| 常量 | `constexpr` + UPPER_SNAKE | `SUSPEND_STATE`/`LOCK_PATH`/`WAKEUP_COUNT_PATH`（power_interface_impl.cpp:58-62）、`WAKE_LOCK_PATH`（system_operation.cpp:28）、`DEFAULT_TIMEOUT`（running_lock_impl.cpp:35） |
| 编译宏 | UPPER_SNAKE，部件名前缀 | `DRIVERS_PERIPHERAL_POWER_ENABLE_S4`（power_interface_impl.cpp:45）、`DRIVER_PERIPHERAL_POWER_SUSPEND_WITH_TAG`（:48）、`HICOLLIE_ENABLE`（power_xcollie.cpp:18） |
| 运行锁 tag 字符串 | `OHOS.RunningLock.Background.Xxx` | `RUNNINGLOCK_TAG_BACKGROUND_PHONE`="OHOS.RunningLock.Background.Phone"（running_lock_impl.cpp:28）等 8 个（:27-34） |
| 枚举值 | UPPER_SNAKE | `RunningLockState::RUNNINGLOCK_STATE_DISABLE/ENABLE`（running_lock_counter.h:51-53）、`ChangedType::NOTIFY_RUNNINGLOCK_ADD`（:46-49） |
| C 驱动入口结构 | Hdf 前缀 + PascalCase | `HdfPowerInterfaceHost`（power_interface_driver.cpp:28）、`HdfPowerInterfaceDriverBind`（:61）、`g_powerinterfaceDriverEntry`（:106，变量用 camelCase） |

## 头文件与依赖

- **头文件在 src/ 下**：本部件实现头文件（power_interface_impl.h、power_config.h、hibernate.h、running_lock_impl.h、running_lock_counter.h、running_lock_timer_handler.h、system_operation.h）全部位于 `interfaces/hdi_service/src/`，不在 `include/`。test 编译时直接引用 src 目录（test/unittest/BUILD.gn:25 `include_dirs = ["${power_hdi_service_path}/src", ...]`）。只有公共工具头 `power_hdf_log.h`、`power_xcollie.h` 在 `utils/include/`（BUILD.gn:24）。新增实现类头文件应放 src/，公共工具才放 utils/include/。
- include guard 用 `OHOS_HDI_POWER_V1_X_XXX_H` 格式，版本号随 HDI 接口版本（power_interface_impl.h:16 `OHOS_HDI_POWER_V1_4_POWERINTERFACEIMPL_H`、power_config.h:16 `OHOS_HDI_POWER_V1_2_POWER_CONFIG_H`）。
- HDI 接口头来自外部仓 `drivers_interface_power`：`#include "v1_4/ipower_interface.h"`（power_interface_impl.h:23）、`"v1_2/running_lock_types.h"`（:24）、`"v1_2/power_types.h"`（power_interface_impl.cpp:28）；驱动壳用生成 stub `"v1_4/power_interface_stub.h"`（power_interface_driver.cpp:20）。版本号必须与 BUILD.gn external_deps 的 `libpower_stub_1.2/1.3/1.4` 匹配（BUILD.gn:37-39、:116-118），禁止降版本。
- 复用 utils 层公共件：日志 `power_hdf_log.h`（间接 include hdf_log.h，设 LOG_DOMAIN）、看门狗 `power_xcollie.h`（power_interface_impl.cpp:27）；不自造日志/看门狗。
- 仓外依赖必须在 bundle.json deps.components 声明（现 12 项，bundle.json:32-45）并在 BUILD.gn external_deps 引用；特性开关经 power.gni declare_args 控制（power.gni:14-27）。

## IPC 与智能指针

- HDI 回调对象一律 `sptr<IXxxCallback>`：`sptr<IPowerHdiCallback> g_callback`（power_interface_impl.cpp:95）、`sptr<IPowerRunningLockCallback> g_iPowerRunningLockCallback`（running_lock_impl.cpp:41）、`sptr<V1_3::IPowerHdiCallbackExt> g_callbackExt`（power_interface_impl.cpp:107）。
- 死亡通知用嵌套 `IRemoteObject::DeathRecipient` 子类：`PowerDeathRecipient`（power_interface_impl.h:81-90）、`PowerDeathRecipientExt`（:92-101），构造时持有 `wptr<PowerInterfaceImpl>` 弱引用避免环引用（:83/:94）；OnRemoteDied 时调 UnRegister + RunningLockImpl::Clean（:504-510/:292-298）。
- 回调对象转 IRemoteObject 用 `OHOS::HDI::hdi_objcast<T>()`（power_interface_impl.cpp:154、:165、:271、:284），而非裸 AsObject。
- stub 获取用 `ObjectCollector::GetInstance().GetOrNewObject(serviceImpl, descriptor)`（power_interface_driver.cpp:82-83），不手写 stub 注册。
- 实例对象用 `new (std::nothrow)` 创建并检查（power_interface_driver.cpp:65 HdfPowerInterfaceHost、power_interface_impl.cpp:119 PowerInterfaceImpl）；RunningLockCounter 用 `std::make_shared`（running_lock_impl.cpp:59）。
- 定时器用 `std::unique_ptr<OHOS::Utils::Timer>`（running_lock_timer_handler.h:43），持有所有权；守护线程用 `std::unique_ptr<std::thread>`（power_interface_impl.cpp:80）+ detach。
- fd 用 `UniqueFd` RAII 封装（power_interface_impl.cpp:83/370/452、system_operation.cpp:36/49、hibernate.cpp:456/483/502/525），hibernate 中裸 fd 用 `fdsan_exchange_owner_tag` + `fdsan_close_with_tag` 防 fd 泄漏（hibernate.cpp:272/320/389/396/582/587/598/609/615）。

## 错误处理与日志

- 返回值统一 `int32_t`，成功 `HDF_SUCCESS`，失败用 HDF 错误码：`HDF_FAILURE`（power_interface_impl.cpp:373/455）、`HDF_ERR_INVALID_PARAM`（:450/:464、running_lock_impl.cpp:49/54）、`HDF_ERR_NOT_SUPPORT`（power_interface_impl.cpp:643/673、running_lock_impl.cpp:97）、`HDF_ERR_BAD_FD`（power_interface_impl.cpp:687）。不用裸 -1。
- 日志用 `HDF_LOGI/D/W/E` 宏（来自 hdf_log.h，经 power_hdf_log.h 间接 include），LOG_DOMAIN 固定 `0xD002511`（power_hdf_log.h:24）。格式串中隐私参数标 `%{public}s`/`%{public}d`（power_interface_impl.cpp:249、running_lock_impl.cpp:279），敏感路径如 errno 也标 public 以便调试（:372）。
- 看门狗护栏：关键 HDI 入口创建 `Power::PowerXCollie powerXcollie("Power_HoldRunningLock")`（power_interface_impl.cpp:586/:592/:601/:610、:507/:295），作用域结束自动 CancelTimer（power_xcollie.cpp:39-42）。默认超时 5 秒（power_xcollie.h:27），需 HICOLLIE_ENABLE 编译宏才生效（power_xcollie.cpp:29/#else id_=-1 :33-34）。
- 文件操作用 `SaveStringToFd`/`LoadStringFromFd`（来自 file_ex.h，power_interface_impl.cpp:25 include），检查返回 bool（:376/:453/:467）；裸 fd 读取用 `LoadStringFd` 自封装（:512-535），带 MAX_FILE_LENGTH=32MB 上限保护（:57/:520）。
- 开关路径写"not supported"日志并返回成功或特定码：如 SetSuspendTag 非编译时返回 HDF_SUCCESS（power_interface_impl.cpp:338-340）、Hibernate 非编译时返回 HDF_FAILURE（:441-443）、ForceSuspendIgnoringWakelock 非编译时返回 HDF_ERR_NOT_SUPPORT（:753）。

## 并发规范

- **运行锁全局互斥**：`RunningLockImpl::mutex_`（static，running_lock_impl.h:59）保护 lockCounters_/timerHandler_/defaultTimeOutMs_，所有 Hold/Unhold/Clean/GetCount/SetDefaultTimeOutMs 入口均 `lock_guard`（running_lock_impl.cpp:46/84/113/125/137/152/163/249/256）。这是运行锁计数正确性的核心保证。
- **挂起状态用原子量**：g_suspending、g_suspendRetry 为 `atomic_bool`（power_interface_impl.cpp:81-82），无需加锁跨线程读写；g_powerState 为普通枚举（:84）由守护线程独占写、StartSuspend/StopSuspend 读，依赖时序而非锁（StopSuspend :419-425 不加锁）。
- **挂起循环用 mutex + condition_variable**：g_suspendMutex + g_suspendCv（:78-79），AutoSuspendLoop 持 unique_lock 等待（:211/:227），StopSuspend 通过 g_suspendRetry=false 使循环在下次 sleep 后阻塞于 wait（:422）。
- **回调注册用 g_mutex**：RegisterCallback/RegisterPowerCallbackExt/UnRegister/UnRegisterPowerCallbackExt 均 `lock_guard(g_mutex)`（:143/260/281、:162），保护 g_callback/g_deathRecipient/g_isHdiStart。
- **配置单例用 mutex_**：PowerConfig::GetInstance/DestroyInstance 用静态 mutex_ 保护 instance_（power_config.cpp:39/48）；RunningLockTimerHandler 无独立锁，依赖外层 RunningLockImpl::mutex_ 串行化（running_lock_timer_handler.cpp 全方法无锁，调用方已持锁）。
- **定时器回调线程**：RunningLockTimerHandler 基于 `OHOS::Utils::Timer`（running_lock_timer_handler.h:21/43），回调在 Timer 内部线程执行，绑定的 unholdFunc 调 `RunningLockImpl::Unhold`（running_lock_impl.cpp:74）会再次获取 mutex_——定时器线程与调用线程通过 mutex_ 串行，无死锁（Unhold 不持有其他锁）。
- **Hibernate swap 操作**：swapMutex_（hibernate.h:66）保护 InitSwap/AsyncRemoveSwapFile（hibernate.cpp:225/421），swapFileReady_ 用 atomic_bool（:65）跨线程可见；Init 中 `supportSpaceOpt_=false` 时异步线程 InitSwap（:138-139 detach）。
- **守护线程优先级**：`DRIVERS_PERIPHERAL_POWER_HOST_SCHED_PRIORITY` 开启时 AutoSuspendLoop 设 SCHED_FIFO priority=1（power_interface_impl.cpp:212-219），保证休眠线程低优先级但不饿死。

## 配置与兼容

- **配置不调代码**：场景节点路径由 power_config.json 声明（power_config.cpp:159-195 解析），上层 SetPowerConfig/GetPowerConfig 按场景名查表读写（power_interface_impl.cpp:637-691），新增场景只需改 JSON。
- **配置三级兜底**：GetOneCfgFile（config_policy）→ VENDOR_POWER_CONFIG_PATH `/vendor/etc/power_config/power_config.json` → 空路径（power_config.cpp:75-119），产品级覆盖优先。
- **特性开关经 power.gni**：11 个 declare_args（power.gni:14-27），每个开关在 BUILD.gn 转为 defines 编译宏或 external_deps 条件链接（BUILD.gn:47-96），配套 bundle.json features 声明（bundle.json:15-27）。新增开关需三处同步：power.gni + BUILD.gn + bundle.json。
- **init 参数经 etc/para**：系统参数（swap 路径、ulsr_result）在 power.para 声明默认值（etc/para/power.para:14-16）、power.para.dac 声明权限（:14-16），代码侧用 `OHOS::system::GetParameter`/`SetParameter` 读写（hibernate.cpp:85-86、power_interface_impl.cpp:253/320/331/745）。
- **HDI 版本兼容**：PowerInterfaceImpl 实现 V1_4 接口（power_interface_impl.h:30），向下兼容 V1_2/V1_3 类型（include v1_2/v1_4 头文件，:23-24）；扩展回调（Ext）与非扩展回调分两个 DeathRecipient 类（:81/:92），新增 HDI 方法不改已有签名。
- **swap 文件路径可配**：默认 `/data/power/swapfile`，经 init 参数 `const.hdi_power.swap_file_path` 覆盖（hibernate.cpp:85），不支持硬编码。

## 测试规范

- 单测统一 `HWTEST_F` 宏 + Gtest（test/unittest/src/）；HDI 接口测试类 `HdfPowerHdiTest`（hdf_power_hdi_test.cpp:41），运行锁测试类 `HdfPowerRunningLockTest`（hdf_power_runninglock_test.cpp:34）。
- **sysfs 桩注入**：运行锁单测编译 mock_system_operation.cpp 替换 SystemOperation 实现（test/unittest/BUILD.gn:82），把 sysfs 写入转为 MockWakeLockName 内存表（mock_system_operation.cpp:25-35、mock_wakelock_name.h:26-34），不依赖真机节点。
- **封装突破**：HDI 接口测试用 `#define private public` / `#define protected public`（hdf_power_hdi_test.cpp:15-16）暴露私有成员以验证内部状态（如 Hibernate::supportSpaceOpt_）。
- **超时加速**：运行锁测试 SetUpTestCase 调 `SetDefaultTimeOutMs(100)`（hdf_power_runninglock_test.cpp:41），把默认 3000ms 降为 100ms 加速超时用例。
- fuzz 测试三个：power_fuzzer（桩 PowerInterfaceImpl，100 行）、powerhdi_fuzzer（111 行）、powerhdistub_fuzzer（104 行），均位于 test/fuzztest/（test/BUILD.gn:20-22）。power_fuzzer 构造时 SuspendBlock 防止设备真休眠（power_fuzz.cpp:39）。
- 新增 HDI 方法须同步单测用例（hdf_power_hdi_test.cpp）与对应 fuzzer。
