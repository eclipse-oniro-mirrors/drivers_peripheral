# drivers_peripheral_power 术语表

> 按拼音/字母排序。首次接触某个术语时先查此表，再按"读取"栏深入。背景见 [business-context.md](business-context.md)，结构见 [architecture.md](architecture.md)，实体展开见 [power-Entity.md](power-Entity.md)，机制展开见 [power-Technology.md](power-Technology.md)。

## 业务术语

| 术语 | 英文/标识符 | 含义 | 读取 |
|---|---|---|---|
| 唤醒 | Wakeup / OnWakeup | 系统从休眠态恢复到唤醒态，内核写 state 成功后设备唤醒，本部件回调 OnWakeup 通知上层 | power_interface_impl.cpp:237、:403-406 |
| 唤醒计数 | wakeup_count | Linux 内核 wakeup source 计数，休眠前先读后写保证"读写期间无新唤醒事件"，实现原子休眠 | power_interface_impl.cpp:62、:222-231 |
| 强制休眠 | ForceSuspend / ForceSuspendEx | 绕过常规状态机直接触发休眠；ForceSuspendEx 支持 auto（走 StartSuspend）与 ignore_wakelock（忽略运行锁直接写 state）两种模式 | power_interface_impl.cpp:427-433、:709-755 |
| 强制休眠忽略锁 | ForceSuspendIgnoringWakelock | 仅 enable_force_suspend_ignoring_wakelock 开关编译，同步写 tag(mem/ulsr) 到 /sys/power/state，不经守护线程 | power_interface_impl.cpp:723-755 |
| 内核 wakelock | wake_lock / wake_unlock | Linux 内核电源锁，写 wake_lock 阻止休眠、写 wake_unlock 允许休眠；本部件两种用法：SuspendBlock 直接写（内核原生）、RunningLock 经计数器管理 | power_interface_impl.cpp:60-61、system_operation.cpp:28-29 |
| 场景电源配置 | PowerSceneConfig | 一个场景名对应两个 sysfs 节点路径（get 读 / set 写），由 power_config.json 声明，上层 SetPowerConfig/GetPowerConfig 按场景名查表 | power_config.h:34-37、power_config.cpp:159-195 |
| S3 挂起 | Suspend / STR（Suspend To RAM） | 挂起到内存，写 "mem" 到 /sys/power/state，内核保存上下文到内存后低功耗 | power_interface_impl.cpp:58、:370-376 |
| S4 休眠 | Hibernate / STD（Suspend To Disk） | 休眠到磁盘，需 swap 文件，写 "disk" 到 /sys/power/state，上下文保存到磁盘后断电；仅 enable_s4 编译 | hibernate.cpp:91、:541-573 |
| 休眠 | Suspend / Hibernate | 系统进入低功耗状态的总称，含 S3（mem）与 S4（disk）两种 | power_interface_impl.cpp:188/:435 |
| 休眠守护线程 | AutoSuspendLoop | 周期性尝试休眠的后台线程，StartSuspend 时创建并 detach，按 waitTime_ 间隔读 wakeup_count 并写 state | power_interface_impl.cpp:209-244 |
| 休眠重试 | suspend retry | 休眠失败后增大 waitTime_ 指数退避（×2，上限 MAX_WAIT_TIME），StopSuspend 置 g_suspendRetry=false 停止 | power_interface_impl.cpp:226/:379/:422 |
| 休眠标签 | SuspendTag | 带 tag 的休眠实验（如 "ulsr"），写 tag 而非 "mem" 到 state，用于唤醒源可达性测试 | power_interface_impl.cpp:99-105、:300-334 |
| 运行锁 | RunningLock | 持锁阻止系统休眠的机制，按类型计数管理，写 wake_lock/wake_unlock 到 sysfs | running_lock_impl.h:33、running_lock_impl.cpp:43-79 |
| 运行锁计数器 | RunningLockCounter | 每种 RunningLockType 一个，维护 name→RunningLockInfo 表与 counter_ 计数，counter 0→1 写锁、1→0 解锁 | running_lock_counter.h:28、running_lock_counter.cpp:25-59 |
| 运行锁超时回收 | RunningLockTimerHandler | timeoutMs>0 的运行锁注册定时器，到期自动调 Unhold 释放，基于 OHOS::Utils::Timer | running_lock_timer_handler.h:29、running_lock_timer_handler.cpp:34-59 |
| 运行锁类型 | RunningLockType | 枚举：BACKGROUND_PHONE/NOTIFICATION/AUDIO/SPORT/NAVIGATION/TASK 六种有效值，每种映射一个 wakelock tag | running_lock_impl.cpp:175-177、:202-244 |
| 运行锁信息 | RunningLockInfo | HDI 结构体 {name, type, timeoutMs, pid, uid}，跨进程传递的运行锁描述 | running_lock_impl.cpp:186-192 |
| 运行锁回调 | IPowerRunningLockCallback | 上层注册的回调接口，锁变更时收 HandleRunningLockMessage（含 LOCKID/PID/UID/TYPE/NAME/TAG/TIMESTAMP） | running_lock_impl.h:49-50、running_lock_impl.cpp:261-283 |

## 技术标识

| 术语 | 含义 | 读取 |
|---|---|---|
| AutoSuspendLoop | 文件级静态函数，休眠守护线程主循环；读 wakeup_count → wait → 写 count → NotifyCallback(ON_SUSPEND) → DoSuspend → NotifyCallback(ON_WAKEUP) | power_interface_impl.cpp:209-244 |
| CMD_ON_SUSPEND / CMD_ON_WAKEUP | 回调分发码值，NotifyCallback switch 分支 | power_interface_impl.cpp:392/:403 |
| DEFAULT_WAIT_TIME / MAX_WAIT_TIME / WAIT_TIME_FACTOR | 休眠重试间隔常量（1000ms/1min/×2），FASTER/SLOWER 编译宏覆盖 | power_interface_impl.cpp:64-75 |
| DoSuspend | 实际写 "mem"（或 tag）到 /sys/power/state 的函数 | power_interface_impl.cpp:362-384 |
| DoSuspendWithTag | 带 tag 的休眠写入，含重试计数（MAX_RETRY_COUNT=5）与 ulsr_result 参数回写 | power_interface_impl.cpp:300-334 |
| GetOrNewObject | ObjectCollector 方法，Bind 时把 serviceImpl 包装为 stub 对象 | power_interface_driver.cpp:82-83 |
| g_powerinterfaceDriverEntry | HDF 驱动注册结构体，moduleName="power_interface_service" | power_interface_driver.cpp:106-112 |
| HdfPowerInterfaceHost | 驱动宿主结构体 {IDeviceIoService ioService, sptr<IRemoteObject> stub}，CONTAINER_OF 取回 | power_interface_driver.cpp:28-31 |
| HDF_INIT | HDF 驱动注册宏，展开为静态构造注册 g_powerinterfaceDriverEntry | power_interface_driver.cpp:117 |
| Hibernate | S4 休眠单例，管理 swap 文件创建/mkswap/swapon/写 offset/resume/写 disk state | hibernate.h:27、hibernate.cpp:541-573 |
| HMFS_IOC_SWAPFILE_PREALLOC | HMFS 文件系统 ioctl，预分配 swap 文件空间（HMFS_IOCTL_MAGIC 0xf5） | hibernate.cpp:57、:390 |
| IPowerHdiCallback | 休眠/唤醒回调接口（V1_2），上层注册后收 OnSuspend/OnWakeup | power_interface_impl.h:36、power_interface_impl.cpp:95 |
| IPowerHdiCallbackExt | 扩展回调接口（V1_3），收 OnSuspendWithTag/OnWakeupWithTag，仅 SUSPEND_WITH_TAG 编译 | power_interface_impl.h:75、power_interface_impl.cpp:107 |
| IPowerInterface | 电源 HDI 主接口（V1_4），PowerInterfaceImpl 继承实现 | power_interface_impl.h:30 |
| LOG_DOMAIN | 电源 HDF 日志域，固定 0xD002511 | power_hdf_log.h:24 |
| mkswap | Hibernate 内部方法，手写 swap header（UUID + SWAPSPACE2 magic）到 swap 文件 | hibernate.cpp:265-322 |
| NotifyCallback | 按 code 分发休眠/唤醒回调（含 Ext 回调）的静态函数 | power_interface_impl.cpp:386-417 |
| PowerConfig | 配置管理单例（NoCopyable），解析 power_config.json scene 段为 sceneConfigMap_ | power_config.h:32、power_config.cpp:75-101 |
| PowerDeathRecipient / PowerDeathRecipientExt | IPC 死亡通知类，上层退出时触发 UnRegister + RunningLockImpl::Clean | power_interface_impl.h:81-101、power_interface_impl.cpp:504-510/:292-298 |
| PowerHdfState | 电源状态枚举 AWAKE/INACTIVE/SLEEP，g_powerState 承载 | power_interface_impl.cpp:84/:198/:234/:236 |
| PowerInterfaceDriverDispatch | HDF Dispatch 入口，SbufToParcel 转换后调 stub->SendRequest | power_interface_driver.cpp:34-53 |
| PowerInterfaceImpl | HDI 接口实现类，: V1_4::IPowerInterface，全部方法落地 | power_interface_impl.h:30 |
| PowerInterfaceImplGetInstance | extern "C" 工厂函数，new + Init，Bind 时由 IPowerInterface::Get(true) 调用 | power_interface_impl.cpp:116-129 |
| PowerXCollie | 看门狗护栏类（RAII），构造时 SetTimer、析构时 CancelTimer，需 HICOLLIE_ENABLE | power_xcollie.h:25、power_xcollie.cpp:25-53 |
| ReadWakeCount / WriteWakeCount | 读写 /sys/power/wakeup_count，用持久 fd wakeupCountFd | power_interface_impl.cpp:537-555 |
| RunningLockImpl | 运行锁静态门面，Hold/Unhold/Clean/GetCount 全静态，持 mutex_ | running_lock_impl.h:33 |
| RunningLockTimerHandler | 超时定时器管理，基于 OHOS::Utils::Timer，维护 type→name→timerId 二级 map | running_lock_timer_handler.h:29 |
| swapFileReady_ | Hibernate 成员，atomic_bool，swap 文件就绪标志，InitSwap 成功置 true | hibernate.h:65、hibernate.cpp:226/:261 |
| SystemOperation | sysfs 操作封装类（全静态），WriteWakeLock/WriteWakeUnlock 写 /sys/power/wake_lock/unlock | system_operation.h:25、system_operation.cpp:31-55 |
| UniqueFd | RAII fd 封装（来自 unique_fd.h），自动 close，防 fd 泄漏 | power_interface_impl.cpp:83/:370/:452 |
| ULSR_RESULT_PARAM | "persist.hdi_power.ulsr_result"，ULSR 休眠实验结果回写参数 | power_interface_impl.cpp:102、:253/:320/:331/:745 |
| wakeupCountFd | 文件级静态 UniqueFd，持久持有 wakeup_count 节点 fd，避免反复 open | power_interface_impl.cpp:83/:540/:551 |

## 事件与配置

| 术语 | 含义 | 读取 |
|---|---|---|
| const.hdi_power.swap_file_path | init 参数，swap 文件路径，默认 /data/power/swapfile | etc/para/power.para:14、hibernate.cpp:85 |
| const.hdi_power.swap_dir_path | init 参数，swap 目录路径，默认 /data/power | etc/para/power.para:15、hibernate.cpp:86 |
| dynamic_swapfile | HCS 配置节点，含 s4_skip_space_optimization 布尔项控制空间优化策略 | hibernate.cpp:124-127 |
| persist.hdi_power.ulsr_result | init 参数，ULSR 休眠实验结果（空/success/fail），DAC 0775 可写 | etc/para/power.para:16、power.para.dac:16、power_interface_impl.cpp:102 |
| power_config.json | 场景节点配置（scene→get/set path），安装到 /vendor/etc/power_config/ | interfaces/hdi_service/profile/power_config.json:1-12、profile/BUILD.gn:17-23 |
| power.para / power.para.dac | init 启动参数声明与 DAC 权限，属主 power_host | etc/para/power.para:14-16、power.para.dac:14-16 |
| power.gni declare_args | 11 个特性开关（wakeup_cause_path/suspend_with_tag/enable_s4 等） | power.gni:14-27 |
| bundle.json features | 部件特性清单，与 power.gni 一一对应 | bundle.json:15-27 |
| SWAP_FILE_SIZE | swap 文件大小常量 16GB（17179869184），仅 supportSpaceOpt_ 关闭时用固定值兜底 | hibernate.cpp:67/:174 |
| /sys/power/state | 内核电源状态节点，写 "mem"→S3、写 "disk"→S4、写 tag→带标签休眠 | power_interface_impl.cpp:59、hibernate.cpp:90 |
| /sys/power/wakeup_count | 内核唤醒计数节点，休眠原子性协议 | power_interface_impl.cpp:62 |
| /sys/power/wake_lock / wake_unlock | 内核 wakelock 阻塞/释放节点 | power_interface_impl.cpp:60-61、system_operation.cpp:28-29 |
| /sys/power/resume / resume_offset | S4 恢复设备与偏移写入节点 | hibernate.cpp:88-89、hibernate.cpp:500-521/:476-498 |
| /sys/hibernate/resume | S4 恢复信息写入节点（offset:device 格式） | hibernate.cpp:87、hibernate.cpp:449-474 |

相关机制展开见 [power-Technology.md](power-Technology.md)；实体职责见 [power-Entity.md](power-Entity.md)。
