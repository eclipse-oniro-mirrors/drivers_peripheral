# drivers_peripheral_power 实体清单

> 每个实体按"职责 → 代码位置 → 数据结构 → 接口 → 协作关系"展开，行号基于 git hash `7970145eb4e6ecba8d8fd65ef7bda19f97239c50`。总览见 [architecture.md](architecture.md)；跨实体运行机制见 [power-Technology.md](power-Technology.md)；术语见 [glossary.md](glossary.md)；编码规范见 [coding-standards.md](coding-standards.md)。

## 实体一：PowerInterfaceImpl（HDI 接口实现主体）

### 职责与能力
电源 HDI 接口（V1_4::IPowerInterface）的唯一实现类，落地全部 HDI 方法：休眠控制（StartSuspend/StopSuspend/ForceSuspend/Hibernate）、运行锁（Hold/Unhold/Ext）、内核 wakelock（SuspendBlock/Unblock）、回调注册（RegisterCallback/RunningLockCallback/CallbackExt）、场景配置（Set/GetPowerConfig）、唤醒原因（GetWakeupReason）、带 tag 休眠（SetSuspendTag/ForceSuspendEx）。类本身无实例数据成员，全部运行态状态用文件级 static 全局承载（power_interface_impl.h:103-110），由 `extern "C" PowerInterfaceImplGetInstance` 工厂创建（power_interface_impl.cpp:116-129）。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/src/power_interface_impl.h | 类声明（:30 继承 V1_4::IPowerInterface）、21 个 HDI 方法 override（:36-79）、两个 DeathRecipient 内部类（:81-101）、private 辅助方法（:104-109） |
| interfaces/hdi_service/src/power_interface_impl.cpp | 工厂 GetInstance（:116）、Init（:131）、RegisterCallback/UnRegister（:141-170）、StartSuspend+AutoSuspendLoop（:188-244）、DoSuspend/DoSuspendWithTag（:300-384）、NotifyCallback（:386-417）、StopSuspend/ForceSuspend/Hibernate（:419-444）、SuspendBlock/Unblock（:446-472）、DeathRecipient（:474-510）、运行锁转发（:584-612）、GetWakeupReason（:614-635）、Set/GetPowerConfig（:637-691）、ForceSuspendEx/ForceSuspendIgnoringWakelock（:709-755） |

### 数据结构
类无成员变量（power_interface_impl.h:103-110）。运行态状态全部为文件级 static（power_interface_impl.cpp:57-109）：路径常量（:57-62 SUSPEND_STATE/LOCK_PATH 等）、重试间隔（:64-76 waitTime_）、互斥与同步（:77-79 g_mutex/g_suspendMutex/g_suspendCv）、守护线程（:80 g_daemon）、原子标志（:81-82 g_suspending/g_suspendRetry）、持久 fd（:83 wakeupCountFd）、电源状态（:84 g_powerState）、回调句柄（:95-97 g_callback/g_deathRecipient/g_isHdiStart）、tag 休眠态（:99-109 g_suspendTag/g_wakeupTag/g_callbackExt 等）。

### 接口清单
- 休眠控制：StartSuspend :188（创建守护线程）、StopSuspend :419（停止重试）、ForceSuspend :427（转 StartSuspend）、ForceSuspendEx :709（auto/ignore_wakelock 分流）、Hibernate :435（转 Hibernate::DoHibernate）。
- 运行锁转发：HoldRunningLock :584→RunningLockImpl::Hold、UnholdRunningLock :590→Unhold、HoldRunningLockExt :596→HoldLock、UnholdRunningLockExt :605→UnholdLock；每个入口创建 PowerXCollie 护栏。
- 内核 wakelock：SuspendBlock :446（写 wake_lock）、SuspendUnblock :460（写 wake_unlock）。
- 回调注册：RegisterCallback :141、UnRegister :162、RegisterRunningLockCallback :172（转 RunningLockImpl）、UnRegisterRunningLockCallback :182、RegisterPowerCallbackExt :258、UnRegisterPowerCallbackExt :279（后两者仅 SUSPEND_WITH_TAG 编译）。
- 配置与诊断：SetSuspendTag :247、GetWakeupReason :614、SetPowerConfig :637、GetPowerConfig :667、PowerDump :573。
- Init :131（ParseConfig + 条件 Hibernate::Init）。

### 协作关系
由 PowerInterfaceDriverBind 经 `IPowerInterface::Get(true)` 拉起（power_interface_driver.cpp:75），Get 内部调 PowerInterfaceImplGetInstance（power_interface_impl.cpp:116）。Init 时加载 PowerConfig（:133-134）并条件初始化 Hibernate（:135-137）。运行锁全部委托 RunningLockImpl（:587/:593/:602/:611）。休眠走 AutoSuspendLoop 守护线程（:203-204 detach）。回调经 NotifyCallback 分发（:386）。完整时序见 [power-Technology.md](power-Technology.md) 机制一、三、六。

## 实体二：PowerInterfaceDriver（HDF 驱动入口）

### 职责与能力
HDF 驱动注册与 IPC 桥接：向 HDF 框架注册驱动入口（moduleName "power_interface_service"），Bind 时创建 HdfPowerInterfaceHost 宿主结构、拉起 PowerInterfaceImpl 实现、通过 ObjectCollector 获取 stub，把 HDF 的 HdfSBuf 消息转换为 MessageParcel 后转发给 stub->SendRequest。纯 C 风格驱动壳，不含业务逻辑。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/src/power_interface_driver.cpp | HdfPowerInterfaceHost 结构体（:28-31）、Dispatch（:34-53）、Init（:55-59）、Bind（:61-92）、Release（:94-104）、g_powerinterfaceDriverEntry（:106-112）、HDF_INIT（:117） |

### 数据结构
`HdfPowerInterfaceHost`（power_interface_driver.cpp:28-31）：`{struct IDeviceIoService ioService; sptr<IRemoteObject> stub}`——ioService 提供 HDF Dispatch/Open/Release 回调（:71-73 Dispatch 设函数、Open/Release 置 NULL），stub 持有业务实现的对象代理。`g_powerinterfaceDriverEntry`（:106-112）：`{moduleVersion=1, moduleName="power_interface_service", Bind/Init/Release}`。

### 接口清单
- HdfPowerInterfaceDriverBind :61（核心）：new HdfPowerInterfaceHost → 设 Dispatch → `IPowerInterface::Get(true)` 拉实现 → ObjectCollector::GetOrNewObject 取 stub → 挂到 deviceObject->service。
- PowerInterfaceDriverDispatch :34：CONTAINER_OF 取 host → SbufToParcel 转 data/reply → stub->SendRequest(cmdId)。
- HdfPowerInterfaceDriverInit :55（空实现，仅日志）。
- HdfPowerInterfaceDriverRelease :94：CONTAINER_OF 取 host → delete。

### 协作关系
HDF_INIT 宏（power_interface_driver.cpp:117）在驱动加载时注册 g_powerinterfaceDriverEntry；HDF 框架调 Bind 时经 `IPowerInterface::Get(true)` 触发 PowerInterfaceImplGetInstance（power_interface_impl.cpp:116），形成"驱动壳→实现"的单向依赖。stub 的 descriptor 为 `V1_4::IPowerInterface::GetDescriptor()`（:83），与生成 stub 的 IPC 码值对齐。编译为独立库 libpower_driver（BUILD.gn:105-134）。机制见 [power-Technology.md](power-Technology.md) 机制六。

## 实体三：PowerConfig（配置管理单例）

### 职责与能力
解析 power_config.json 的 scene 段，构建场景名→{getPath, setPath} 的映射表，供 PowerInterfaceImpl 的 SetPowerConfig/GetPowerConfig 查表读写 sysfs 节点。单例模式（GetInstance + mutex_ 线程安全），继承 NoCopyable。支持 config_policy 产品级覆盖 + vendor 兜底。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/src/power_config.h | 类声明（:32 NoCopyable）、PowerSceneConfig 结构体（:34-37）、GetInstance/DestroyInstance/ParseConfig/GetPowerSceneConfigMap（:38-41）、private 解析方法（:44-51）、成员（:52-54） |
| interfaces/hdi_service/src/power_config.cpp | 单例（:34-50）、ParseConfig 三级兜底（:75-101）、OpenFile（:103-119）、ParseConfInner/ParseSceneConfig（:121-195）、GetValue/SplitKey（:128-157） |
| interfaces/hdi_service/profile/power_config.json | 样例配置（:1-12，仅 wakeuo_cause 场景，path 为空） |

### 数据结构
`PowerSceneConfig`（power_config.h:34-37）：`{std::string getPath, std::string setPath}`——一个场景对应读/写两个 sysfs 节点路径。`sceneConfigMap_`（:52，`map<string, PowerSceneConfig>`）。静态成员：`instance_`（:54 shared_ptr）、`mutex_`（:53）。解析常量（power_config.cpp:26-31）：POWER_CONFIG_PATH `etc/power_config/power_config.json`、VENDOR_POWER_CONFIG_PATH `/vendor/etc/power_config/power_config.json`、MAX_DEPTH=5/MIN_DEPTH=1（键深度限制）。

### 接口清单
- GetInstance :38（mutex_ 保护，懒创建）。
- DestroyInstance :39（置 nullptr，测试用）。
- ParseConfig :40（GetOneCfgFile → OpenFile → ParseJsonStream → ParseConfInner → cJSON_Delete）。
- GetPowerSceneConfigMap :41（返回 sceneConfigMap_ const 引用）。
- private：OpenFile（config_policy 失败转 vendor）、ParseJsonStream（cJSON_Parse + 空值校验）、SplitKey（按 "." 分割，深度 1-5）、GetValue（多级键导航）、ParseSceneConfig（遍历 scene 数组，取 get.path/set.path）、IsValidJsonString/IsValidJsonObject。

### 协作关系
由 PowerInterfaceImpl::Init 调用 ParseConfig（power_interface_impl.cpp:133-134）；SetPowerConfig/GetPowerConfig 调 GetPowerSceneConfigMap 查表（:640/:670）。配置安装由 profile/BUILD.gn:17-23 ohos_prebuilt_etc 到 /vendor/etc/power_config/。三级兜底链：GetOneCfgFile（config_policy）→ VENDOR_POWER_CONFIG_PATH → 空路径（power_config.cpp:75-119）。机制见 [power-Technology.md](power-Technology.md) 机制五。

## 实体四：Hibernate（S4 休眠管理）

### 职责与能力
S4（休眠到磁盘）实现：管理 swap 文件全生命周期（创建/检查/mkswap/swapon/swapoff/删除）、计算 resume offset、写 resume/resume_offset 节点、写 "disk" 到 /sys/power/state。单例（GetInstance 静态局部变量）。支持空间优化策略（supportSpaceOpt_：true 则每次休眠后异步删 swap，false 则预创建并保留）。仅 `drivers_peripheral_power_enable_s4` 编译开关开启时编入（BUILD.gn:81-84）。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/src/hibernate.h | 类声明（:27，删拷贝构造/赋值）、GetInstance（:38-42）、Init/DoHibernate（:35-36）、private swap 管理方法（:46-63）、成员（:65-68） |
| interfaces/hdi_service/src/hibernate.cpp | swap 路径常量（:85-91）、Init（:133-143）、GetSwapFileSize/ConvertMemKB2GB（:145-187）、InitSwap（:222-263）、MkSwap（:265-322）、CheckSwapFile/CreateSwapFile/RemoveSwapFile（:324-416）、EnableSwap（:437-447）、WriteOffsetAndResume/WriteOffset/WriteResume/WritePowerState（:449-539）、DoHibernate（:541-573）、GetResumeOffset（:575-617）、CheckDiskSpace（:619-636） |

### 数据结构
成员（hibernate.h:65-68）：`swapFileReady_`（atomic_bool，swap 就绪标志）、`swapMutex_`（mutex）、`staticSwapFileSize`（static unsigned long long，大小缓存）、`supportSpaceOpt_`（bool，默认 true）。路径常量（hibernate.cpp:85-91）：SWAP_FILE_PATH（init 参数 const.hdi_power.swap_file_path，默认 /data/power/swapfile）、SWAP_DIR_PATH（默认 /data/power）、HIBERNATE_RESUME `/sys/hibernate/resume`、SYS_POWER_RESUME `/sys/power/resume`、SYS_POWER_RESUME_OFFSET `/sys/power/resume_offset`、HIBERNATE_STATE_PATH `/sys/power/state`、HIBERNATE_STATE "disk"。swap 文件大小常量 SWAP_FILE_SIZE=16GB（:67），实际按内存一半计算（GetSwapFileSize :163-187）。

### 接口清单
- GetInstance :38（静态局部单例）。
- Init :35（读 HCS supportSpaceOpt → 关闭则异步 InitSwap、开启则删已有 swap）。
- DoHibernate :36（InitSwap → EnableSwap → WriteResume → WriteOffset → WritePowerState → swapoff → 异步删 swap）。
- private：InitSwap（锁内检查/创建/mkswap/写 offset+resume）、MkSwap（手写 swap header：version/pages/UUID/SWAPSPACE2 magic）、CreateSwapFile（HMFS_IOC_SWAPFILE_PREALLOC ioctl 预分配）、RemoveSwapFile/AsyncRemoveSwapFile（swapoff + remove）、EnableSwap（swapon）、WriteOffsetAndResume/WriteOffset/WriteResume/WritePowerState（写各节点）、GetResumeOffset（FIEMAP ioctl 取物理块偏移）、GetResumeInfo（/proc/mounts 查 /data 分区设备）、GetSwapFileSize/ConvertMemKB2GB/CheckDiskSpace（大小计算与磁盘空间校验）。

### 协作关系
由 PowerInterfaceImpl::Init 条件初始化（power_interface_impl.cpp:135-137）、Hibernate 方法转发 DoHibernate（:439）。swap 路径来自 init 参数（hibernate.cpp:85-86）。支持空间优化策略从 HCS `dynamic_swapfile/s4_skip_space_optimization` 读取（:110-131 GetSupportSpaceOptConfig）。fd 安全用 fdsan tag（DRIVERS_PERIPHERAL_POWER_FDSAN_TAG 0XD002903，:46）。机制见 [power-Technology.md](power-Technology.md) 机制四。

## 实体五：RunningLockImpl（运行锁静态门面）

### 职责与能力
运行锁管理的对外门面（全静态方法）：Hold/Unhold（计数式运行锁，经 RunningLockCounter）、HoldLock/UnholdLock（直接 wakelock 式，不经计数器）、Clean（批量清理）、GetCount/SetDefaultTimeOutMs（查询/配置）、RegisterRunningLockCallback（回调注册）。持 mutex_ 保证计数操作原子性。维护 lockCounters_（类型→计数器）与 timerHandler_（超时定时器）两张静态表。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/src/running_lock_impl.h | 类声明（:33）、9 个静态方法（:35-54）、private（:57-62：IsValidType/FillRunningLockInfo/mutex_/defaultTimeOutMs_/timerHandler_/lockCounters_） |
| interfaces/hdi_service/src/running_lock_impl.cpp | tag 常量（:27-34）、静态成员初始化（:37-41）、Hold（:43-79）、Unhold（:81-108）、HoldLock/UnholdLock（:110-132）、Clean（:134-148）、GetCount（:150-159）、SetDefaultTimeOutMs（:161-167）、IsValidType（:169-182）、FillRunningLockInfo（:184-200）、GetRunningLockTag/GetRunningLockTagInner（:202-244）、Register/UnRegisterCallback（:246-259）、NotifyChanged（:261-283） |

### 数据结构
静态成员（running_lock_impl.h:59-62、.cpp:37-40）：`mutex_`（互斥锁）、`defaultTimeOutMs_`=3000（:35/:38）、`timerHandler_`（unique_ptr<RunningLockTimerHandler>，懒创建）、`lockCounters_`（map<RunningLockType, shared_ptr<RunningLockCounter>>，懒填充）。文件级 `g_iPowerRunningLockCallback`（:41，sptr<IPowerRunningLockCallback>）。tag 常量（:27-34）：8 个 `OHOS.RunningLock.Background.Xxx` 字符串。

### 接口清单
- Hold(info, lockid=0, bundleName="") :43（锁内校验→Fill→查/建 Counter→Increase→超时注册 timer→NotifyChanged ADD）。
- Unhold(info, ...) :81（锁内校验→查 Counter→UnregisterTimer→Decrease→NotifyChanged REMOVE）。
- HoldLock(info, ...) :110（锁内校验→SystemOperation::WriteWakeLock(GetRunningLockTagInner)）。
- UnholdLock(info, ...) :122（锁内校验→SystemOperation::WriteWakeUnlock(tagInner)）。
- Clean :134（锁内清 timerHandler→遍历 lockCounters_ WriteWakeUnlock+Clean→clear）。
- GetCount(type) :150、SetDefaultTimeOutMs :161。
- GetRunningLockTag(type) :202（PHONE→PhoneExt、其余同名）、GetRunningLockTagInner(type) :224（PHONE→Phone、其余同名）。
- RegisterRunningLockCallback/UnRegister :246-259。
- NotifyChanged(info, lockid, bundleName, tag) :261（拼 message→g_iPowerRunningLockCallback->HandleRunningLockMessage）。

### 协作关系
由 PowerInterfaceImpl 持锁方法转发（power_interface_impl.cpp:587/:593/:602/:611）。Hold 委托 RunningLockCounter::Increase/Decrease（:67/:103），counter 0→1 时 Counter 内部调 SystemOperation::WriteWakeLock（running_lock_counter.cpp:39）。超时委托 RunningLockTimerHandler（:75/:100）。回调经 g_iPowerRunningLockCallback 上报（:281）。Clean 在 DeathRecipient::OnRemoteDied 时调用（power_interface_impl.cpp:509/:297）。机制见 [power-Technology.md](power-Technology.md) 机制二。

## 实体六：RunningLockCounter（运行锁计数器）

### 职责与能力
单类型运行锁的计数与锁信息表管理：Increase 时 name 不存在则 counter_++ 且首次 0→1 写 wake_lock，name 存在则更新 timeoutMs；Decrease 时 name 存在则 counter_-- 且 1→0 写 wake_unlock 并 erase。维护 name→RunningLockInfo 映射表实现按 name 去重。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/src/running_lock_counter.h | 类声明（:28）、构造（:30-31）、Increase/Decrease/Clean/GetCount/GetType（:33-43）、private 枚举与成员（:45-61） |
| interfaces/hdi_service/src/running_lock_counter.cpp | Increase（:25-43）、Decrease（:45-59）、Clean（:61-64） |

### 数据结构
成员（running_lock_counter.h:58-61）：`type_`（const RunningLockType）、`tag_`（const string，wakelock 名）、`counter_`（uint32_t，初始 0）、`runninglockInfos_`（map<string, RunningLockInfo>）。private 枚举：ChangedType{ADD/REMOVE/OVERTIME/BUTT}（:45-49）、RunningLockState{DISABLE=0/ENABLE=1}（:51-53）、runninglockNotifyStr_ 数组（:55-57，DUBAI_TAG 三串）。注意：counter_ 实际是 runninglockInfos_.size() 的影子，Increase erase/Decrease erase 同步维护。

### 接口清单
- Increase(info) :25（find name：存在且 timeoutMs<0 返 FAILURE、存在则更新 timeoutMs；不存在则 ++counter_，counter_==1 时 WriteWakeLock(tag_)，emplace）。
- Decrease(info) :45（find name：不存在返 NOT_SUPPORT；存在则 --counter_，counter_==0 时 WriteWakeUnlock(tag_)，erase）。
- Clean() :61（runninglockInfos_.clear()，注意不重置 counter_、不写 wake_unlock——由 RunningLockImpl::Clean 负责统一解锁）。
- GetCount() :36（返回 counter_）、GetType() :40（返回 type_）。

### 协作关系
由 RunningLockImpl::Hold 在 lockCounters_ 不命中时懒创建（running_lock_impl.cpp:58-65，make_shared(type, tag)）。WriteWakeLock/WakeUnlock 委托 SystemOperation（running_lock_counter.cpp:39/:55）。runninglockInfos_ 按 name 去重保证同名锁不重复计数。ChangedType 枚举与 runninglockNotifyStr_ 数组当前未被 Increase/Decrease 使用（定义但待核实是否为预留，机制二边界说明）。机制见 [power-Technology.md](power-Technology.md) 机制二。

## 实体七：RunningLockTimerHandler（运行锁超时定时器）

### 职责与能力
为 timeoutMs>0 的运行锁注册超时定时器，到期自动触发回调（通常为 Unhold）释放锁。基于 OHOS::Utils::Timer（MiscServices 定时器封装），维护 type→name→timerId 二级映射表。同 type+name 重复注册时先注销旧 timer 再注册新的。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/src/running_lock_timer_handler.h | 类声明（:29）、Register/Unregister/Clean（:34-36）、private（:38-44） |
| interfaces/hdi_service/src/running_lock_timer_handler.cpp | 析构 Shutdown（:27-32）、RegisterRunningLockTimer（:34-59）、UnregisterRunningLockTimer（:61-72）、GetRunningLockTimerId（:74-85）、Add/RemoveRunningLockTimerMap（:87-116）、UnregisterTimer（:118-123）、Clean（:125-135） |

### 数据结构
成员（running_lock_timer_handler.h:43-44）：`handlerTimer_`（unique_ptr<OHOS::Utils::Timer>，懒创建，name="RunningLock.Timer.Handler"，:25/:38）、`runninglockTimerMap_`（map<RunningLockType, map<string, uint32_t>>，二级映射）。timerId 哨兵值 `OHOS::Utils::TIMER_ERR_DEAL_FAILED`（:45/:50/:66/:76，来自 common_timer_errors.h）。

### 接口清单
- RegisterRunningLockTimer(info, callback, once=true) :34（懒建 Timer→查旧 timerId→有则 UnregisterTimer→Register(callback, timeoutMs, once)→失败则清旧 map 项、成功则 AddRunningLockTimerMap）。
- UnregisterRunningLockTimer(info) :61（查 timerId→有则 UnregisterTimer + RemoveRunningLockTimerMap）。
- Clean() :125（Shutdown Timer→清所有 map→handlerTimer_=nullptr）。
- private：GetRunningLockTimerId(type, name) :74（二级 map 查找）、AddRunningLockTimerMap :87（二级 map 插入/更新）、RemoveRunningLockTimerMap :104（二级 map 擦除，空则删外层）、UnregisterTimer(timerId) :118（handlerTimer_->Unregister）。

### 协作关系
由 RunningLockImpl::Hold 在 timeoutMs>0 时调用（running_lock_impl.cpp:70-75），callback 为 `std::bind(&RunningLockImpl::Unhold, filledInfo, lockid, bundleName)`（:74）——定时器到期在 Timer 线程触发 Unhold，经 mutex_ 串行。Unhold 时调 UnregisterRunningLockTimer（:99-101）。Clean 由 RunningLockImpl::Clean 调用（:139）。无独立锁，依赖外层 RunningLockImpl::mutex_ 串行化（全方法无锁）。机制见 [power-Technology.md](power-Technology.md) 机制二。

## 实体八：SystemOperation（sysfs 操作封装）

### 职责与能力
封装内核 wakelock 节点写入：WriteWakeLock（写 /sys/power/wake_lock）、WriteWakeUnlock（写 /sys/power/wake_unlock）。全静态、无状态，是运行锁计数器到 sysfs 的唯一落点。测试时被 mock_system_operation.cpp 替换为内存态桩。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/src/system_operation.h | 类声明（:25）、WriteWakeLock/WriteWakeUnlock（:27-28） |
| interfaces/hdi_service/src/system_operation.cpp | 路径常量（:28-29）、WriteWakeLock（:31-42）、WriteWakeUnlock（:44-55） |

### 数据结构
路径常量（system_operation.cpp:28-29）：`WAKE_LOCK_PATH="/sys/power/wake_lock"`、`WAKE_UNLOCK_PATH="/sys/power/wake_unlock"`。无成员变量（全静态方法）。

### 接口清单
- WriteWakeLock(name) :31（空名校验→open wake_lock O_RDWR→SaveStringToFd→失败返 HDF_FAILURE）。
- WriteWakeUnlock(name) :44（空名校验→open wake_unlock O_RDWR→SaveStringToFd→失败返 HDF_FAILURE）。

### 协作关系
被 RunningLockCounter::Increase/Decrease 调用（running_lock_counter.cpp:39/:55）、RunningLockImpl::HoldLock/UnholdLock/Clean 调用（running_lock_impl.cpp:118/:130/:144）。测试时 mock_system_operation.cpp 替换为 MockWakeLockName 内存表（test/unittest/mock/mock_system_operation.cpp:25-35）。注意：power_interface_impl.cpp 的 SuspendBlock/Unblock 直接写 sysfs（:452/:466），不经 SystemOperation——这是内核原生 wakelock 路径，与计数式运行锁分用不同实现。机制见 [power-Technology.md](power-Technology.md) 机制二、七。

## 实体九：PowerXCollie（看门狗护栏）

### 职责与能力
RAII 式看门狗护栏：构造时 SetTimer 注册超时定时器（默认 5 秒），析构时 CancelTimer 取消。用于 HDI 方法入口防止卡死——若方法超时未返回，hicollie 触发 LOG + RECOVERY。需 HICOLLIE_ENABLE 编译宏才生效，否则空操作。

### 代码位置
| 文件 | 内容 |
|---|---|
| utils/include/power_xcollie.h | 类声明（:25）、XCOLLIE_DEFAULT_TIMEOUT_SECONDS=5（:27）、构造/析构（:29-30）、CancelPowerXCollie（:33）、成员（:35-37） |
| utils/power_xcollie.cpp | 构造（:25-37，HICOLLIE_ENABLE 条件 SetTimer）、析构（:39-42）、CancelPowerXCollie（:44-53） |

### 数据结构
成员（power_xcollie.h:35-37）：`id_`（int32_t，timer id）、`logTag_`（string，标签）、`isCanceled_`（bool）。常量：`XCOLLIE_DEFAULT_TIMEOUT_SECONDS=5`（:27）。flags：`XCOLLIE_FLAG_LOG | XCOLLIE_FLAG_RECOVERY`（power_xcollie.cpp:31）。

### 接口清单
- 构造 PowerXCollie(logTag, timeoutSeconds=5) :25（HICOLLIE_ENABLE 时 HiviewDFX::XCollie::GetInstance().SetTimer，否则 id_=-1）。
- 析构 ~PowerXCollie :39（调 CancelPowerXCollie）。
- CancelPowerXCollie :44（isCanceled_ 守护，HICOLLIE_ENABLE 时 CancelTimer(id_)）。

### 协作关系
由 PowerInterfaceImpl 各 HDI 入口创建（power_interface_impl.cpp:507/:586/:592/:601/:610/:295）：`Power::PowerXCollie powerXcollie("Power_HoldRunningLock")`，作用域结束自动取消。编译开关 drivers_peripheral_power_hicollie（power.gni:20）→ BUILD.gn:56-59 链接 hicollie + defines HICOLLIE_ENABLE。非启用时 id_=-1 不影响功能（power_xcollie.cpp:33）。日志经 HDF_LOGD（:35/:51）。机制见 [power-Technology.md](power-Technology.md) 机制八。

## 实体十：PowerDeathRecipient / PowerDeathRecipientExt（IPC 死亡通知）

### 职责与能力
监听上层回调对象（IPowerHdiCallback / IPowerHdiCallbackExt）的死亡事件，触发时清理回调句柄与运行锁状态，防止向已退出的上层推送。持有 wptr<PowerInterfaceImpl> 弱引用避免环引用。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/src/power_interface_impl.h | PowerDeathRecipient 声明（:81-90）、PowerDeathRecipientExt 声明（:92-101） |
| interfaces/hdi_service/src/power_interface_impl.cpp | PowerDeathRecipient::OnRemoteDied（:504-510）、PowerDeathRecipientExt::OnRemoteDied（SUSPEND_WITH_TAG :292-298 / 非编译 :356-359） |

### 数据结构
成员（power_interface_impl.h:89/:100）：`powerInterfaceImpl_`（wptr<PowerInterfaceImpl>，弱引用）。构造时传入（:83/:94）。

### 接口清单
- OnRemoteDied(object)（:86/:97 虚函数 override）。
- PowerDeathRecipient::OnRemoteDied :504（PowerXCollie 护栏→powerInterfaceImpl_->UnRegister()→RunningLockImpl::Clean()）。
- PowerDeathRecipientExt::OnRemoteDied :292（SUSPEND_WITH_TAG 编译时：PowerXCollie→UnRegisterPowerCallbackExt→RunningLockImpl::Clean；非编译 :356 仅日志）。

### 协作关系
RegisterCallback 时创建 PowerDeathRecipient 并 AddDeathRecipient 到 remote（power_interface_impl.cpp:150-155）；RegisterPowerCallbackExt 同理创建 Ext 版（:266-272）。死亡触发时经弱引用调 PowerInterfaceImpl 的 UnRegister/UnRegisterPowerCallbackExt 清理全局回调句柄，并 RunningLockImpl::Clean 清空所有运行锁（:509/:297）。机制见 [power-Technology.md](power-Technology.md) 机制六。
