# drivers_peripheral_power 技术机制

> 每个机制按"问题 → 触发时机 → 执行流程（含 plantuml 时序图）→ 数据流 → 边界与陷阱"展开。实体静态职责见 [power-Entity.md](power-Entity.md)，结构总览见 [architecture.md](architecture.md)，术语见 [glossary.md](glossary.md)，业务背景见 [business-context.md](business-context.md)。

## 机制一：HDI 方法响应机制

### 解决的问题
上层 powermgr_service 通过 HDI Proxy 发起电源操作请求，如何在 HDF 驱动框架内正确路由到 PowerInterfaceImpl 实现，并完成 HdfSBuf ↔ MessageParcel 的 IPC 序列化转换。

### 触发时机
任何 HDI 方法调用（StartSuspend/HoldRunningLock 等）经 Proxy 发送 IPC 到 power_host 进程时。

### 执行流程
```plantuml
@startuml
participant PMS as "powermgr_service\n(HDI Proxy)"
participant HDF as "HDF 框架"
participant DISP as "PowerInterfaceDriverDispatch\n(power_interface_driver.cpp:34)"
participant HOST as "HdfPowerInterfaceHost\n{ioService, stub}"
participant STUB as "power_interface_stub\n(V1_4 生成)"
participant IMPL as "PowerInterfaceImpl"

PMS -> HDF: SendRequest(cmdId, data, reply)
HDF -> DISP: Dispatch(client, cmdId, data, reply)
DISP -> DISP: CONTAINER_OF(client->device->service,\n  HdfPowerInterfaceHost, ioService)\n(:37)
DISP -> DISP: SbufToParcel(data→dataParcel)\nSbufToParcel(reply→replyParcel)\n(:43-50)
DISP -> HOST: stub->SendRequest(cmdId, *dataParcel, *replyParcel, option)\n(:52)
HOST -> STUB: 按 cmdId 分发
STUB -> IMPL: 对应 override 方法\n(如 StartSuspend :188)
IMPL --> STUB: HDF_SUCCESS
STUB --> HOST: ret
HOST --> DISP: ret
DISP --> HDF: ret
HDF --> PMS: reply
@enduml
```

### 数据流
Proxy 构造 MessageParcel → HDF 转 HdfSBuf → Dispatch 用 SbufToParcel 转回 MessageParcel → stub->SendRequest（生成 stub 按 cmdId 调 PowerInterfaceImpl override）→ 返回值原路回。

### 边界与陷阱
- SbufToParcel 失败返 HDF_ERR_INVALID_PARAM（power_interface_driver.cpp:45/:49），不继续分发。
- stub 由 ObjectCollector::GetOrNewObject(serviceImpl, GetDescriptor()) 缓存（:82-83），descriptor 必须与生成 stub 的接口描述符一致，否则 SendRequest 找不到处理者。
- PowerInterfaceImpl 无实例数据，全部状态文件级 static（power_interface_impl.cpp:77-97），多个 Proxy 调用共享同一份全局状态——并发安全靠 g_mutex / RunningLockImpl::mutex_。
- Bind 时 `IPowerInterface::Get(true)`（power_interface_driver.cpp:75）触发 PowerInterfaceImplGetInstance（power_interface_impl.cpp:116），Get(true) 表示取服务端实现实例；若 Init 失败则 delete 返 nullptr（:124-127），Bind 失败（:78-80）。

## 机制二：运行锁计数与超时机制

### 解决的问题
多个上层实体可持有同类型运行锁，需要按类型聚合计数（counter 0→1 写锁、1→0 解锁），且支持超时自动释放，避免锁泄漏致设备永不休眠。

### 触发时机
HoldRunningLock/UnholdRunningLock HDI 调用（power_interface_impl.cpp:584/:590）；超时定时器到期回调 Unhold（running_lock_impl.cpp:74）。

### 执行流程
```plantuml
@startuml
participant IMPL as "PowerInterfaceImpl"
participant RL as "RunningLockImpl\n(mutex_)"
participant RLC as "RunningLockCounter"
participant RLT as "RunningLockTimerHandler"
participant SYS as "SystemOperation"
participant SYSFS as "/sys/power/wake_lock"
participant CB as "IPowerRunningLockCallback"

== Hold ==
IMPL -> RL: Hold(info)\n(running_lock_impl.cpp:43)
RL -> RL: lock_guard(mutex_)\nFillRunningLockInfo\nIsValidType\n(:46-55)
RL -> RLC: lockCounters_[type]->Increase(filledInfo)\n(:67)
alt name 不存在
  RLC -> RLC: ++counter_\n(running_lock_counter.cpp:37)
  alt counter_ 0→1
    RLC -> SYS: WriteWakeLock(tag_)\n(:39)
    SYS -> SYSFS: echo tag > wake_lock
  end
  RLC -> RLC: runninglockInfos_[name]=info\n(:41)
end
alt timeoutMs > 0
  RL -> RLT: RegisterRunningLockTimer(filledInfo, unholdFunc)\n(:70-75)
  RLT -> RLT: Utils::Timer Register(callback, timeoutMs)\n(running_lock_timer_handler.cpp:49)
end
RL -> CB: NotifyChanged(...ADD)\n(:77)

== 超时到期（Timer 线程）==
RLT -> RL: unholdFunc() → Unhold(filledInfo)\n(running_lock_impl.cpp:74)
RL -> RL: lock_guard(mutex_)\n(:84)
RL -> RLT: UnregisterRunningLockTimer\n(:99-101)
RL -> RLC: Decrease(filledInfo)\n(:103)
alt counter_ 1→0
  RLC -> SYS: WriteWakeUnlock(tag_)\n(:55)
  SYS -> SYSFS: echo tag > wake_unlock
end
RL -> CB: NotifyChanged(...REMOVE)\n(:105)
@enduml
```

### 数据流
RunningLockInfo{name, type, timeoutMs, pid, uid} → FillRunningLockInfo 补默认值（type=0→TASK、timeoutMs=0→3000，running_lock_impl.cpp:193-198）→ 按类型入 lockCounters_（懒创建 Counter，:58-65）→ Increase 写 runninglockInfos_ + counter_ → 首次写 wake_lock。GetRunningLockTag 映射：PHONE→PhoneExt（:206）、其余→同名 tag（:208-216）。GetRunningLockTagInner（HoldLock/UnholdLock 用）：PHONE→Phone（:227），其余同名。

### 边界与陷阱
- **counter_ 与 runninglockInfos_ 一致性**：counter_ 是 runninglockInfos_.size() 的影子计数，Increase/Decrease 同步维护；若两者错配（如 erase 漏）会导致锁泄漏或误解锁。
- **同名锁去重**：Increase 时 name 已存在且 timeoutMs>=0 只更新 timeoutMs 不 ++counter_（running_lock_counter.cpp:34），不重复写 wake_lock；但 timeoutMs<0 且已存在则返 HDF_FAILURE（:29-33）——负超时表示永久锁，重复持永久锁被拒。
- **超时回调线程安全**：unholdFunc 在 Utils::Timer 内部线程执行，调 Unhold 会重新获取 mutex_（running_lock_impl.cpp:84），与调用线程串行——Unhold 不持有其他锁，无死锁风险。
- **timer 重复注册**：同 type+name 重复 RegisterRunningLockTimer 先注销旧 timer 再注册新的（running_lock_timer_handler.cpp:44-48），避免重复回调。
- **Clean 不重置 counter_**：RunningLockCounter::Clean 只 clear runninglockInfos_（:63），不重置 counter_、不写 wake_unlock——解锁由 RunningLockImpl::Clean 统一遍历 WriteWakeUnlock（running_lock_impl.cpp:144）。
- **Decrease 不存在返 NOT_SUPPORT**：running_lock_counter.cpp:51，不递减 counter_，防止减穿。
- **HoldLock/UnholdLock 绕过计数器**：直接 WriteWakeLock/WakeUnlock（running_lock_impl.cpp:118/:130），用于 background runninglock 的 Ext 接口，不计数——上层需自行保证配对。
- **ChangedType 枚举与 runninglockNotifyStr_ 数组**在 running_lock_counter.h:45-57 定义但 Increase/Decrease 未使用（NotifyChanged 的 tag 由 RunningLockImpl 传入硬编码字符串），待核实是否为预留扩展点。

## 机制三：休眠/唤醒机制（S3 自动挂起）

### 解决的问题
系统空闲后需周期性尝试进入 S3 挂起，但要保证休眠-唤醒原子性（休眠过程中若有新唤醒事件需取消），且唤醒后通知上层恢复状态。

### 触发时机
powermgr_service 调 StartSuspend（power_interface_impl.cpp:188）启动守护线程；StopSuspend（:419）停止重试。

### 执行流程
```plantuml
@startuml
participant PMS as "powermgr_service"
participant IMPL as "PowerInterfaceImpl"
participant LOOP as "AutoSuspendLoop\n(守护线程)"
participant WC as "/sys/power/wakeup_count"
participant STATE as "/sys/power/state"
participant CB as "g_callback\n(IPowerHdiCallback)"

PMS -> IMPL: StartSuspend()\n(:188)
alt enable_force_suspend_ignoring_wakelock 编译
  IMPL --> PMS: skip (HDF_SUCCESS)\n(:191-192)
else 正常路径
  IMPL -> IMPL: lock_guard(g_mutex)\ng_suspendRetry=true\n(:196)
  alt g_suspending 已在运行
    IMPL -> IMPL: g_powerState=INACTIVE\ng_suspendCv.notify_one()\n(:198-200)
  else 首次启动
    IMPL -> LOOP: new thread(AutoSuspendLoop)\ndetach\n(:203-204)
    loop while true
      LOOP -> LOOP: sleep_for(waitTime_)\n(:221)
      LOOP -> WC: ReadWakeCount()\n(:222)
      alt count 为空
        LOOP -> LOOP: continue\n(:223-225)
      end
      alt !g_suspendRetry
        LOOP -> LOOP: g_suspendCv.wait(suspendLock)\n(:226-228)
      end
      LOOP -> WC: WriteWakeCount(count)\n(:229)
      alt 写入失败
        LOOP -> LOOP: continue\n(:230)
      end
      LOOP -> CB: NotifyCallback(CMD_ON_SUSPEND)\n→ OnSuspend()\n(:233)
      LOOP -> LOOP: g_powerState=SLEEP\n(:234)
      LOOP -> STATE: DoSuspend()\necho mem > state\n(:235, :370-376)
      note right of STATE: 内核 STR\n唤醒后继续
      LOOP -> LOOP: g_powerState=AWAKE\n(:236)
      LOOP -> CB: NotifyCallback(CMD_ON_WAKEUP)\n→ OnWakeup()\n(:237)
    end
  end
end

PMS -> IMPL: StopSuspend()\n(:419)
IMPL -> IMPL: g_suspendRetry=false\ng_powerState=AWAKE\n(:422-423)
note right of LOOP: 下次循环 sleep 后\n阻塞于 g_suspendCv.wait
@enduml
```

### 数据流
wakeup_count（内核字符串）→ ReadWakeCount（持久 fd，power_interface_impl.cpp:537-546）→ WriteWakeCount（写回同值，:548-555）→ 写成功表示无新唤醒 → DoSuspend 写 "mem"（:370-376）。g_powerState 状态机：AWAKE →（StartSuspend 已运行时）INACTIVE → SLEEP（写 state 前）→ AWAKE（写 state 后/唤醒后）。

### 边界与陷阱
- **wakeup_count 协议**：先读后写，写成功保证"读到写到真正休眠"之间无新唤醒事件；WriteWakeCount 失败则 continue 不休眠（:230），避免在唤醒事件进行中休眠致丢失。
- **持久 fd**：wakeupCountFd（:83）首次 open 后复用，避免反复 open/close（:539-541/:550-552）；fd < 0 时重新 open。
- **指数退避**：DoSuspend 失败时 `waitTime_ = min(waitTime_ * 2, MAX_WAIT_TIME)`（:379），成功后复位 DEFAULT_WAIT_TIME（:382）。三档常量：FASTER 100ms/5763ms（:64/:71）、SLOWER 500ms（:66）、默认 1000ms/1min（:68/:73）。
- **enable_force_suspend_ignoring_wakelock 旁路**：该开关编译时 StartSuspend 直接返回跳过守护线程（:190-192），改用 ForceSuspendIgnoringWakelock 同步休眠（机制七）。
- **StopSuspend 不加锁**：:419-425 无 lock_guard，仅设 g_suspendRetry=false（atomic）+ g_powerState=AWAKE；守护线程下次 sleep 后阻塞于 g_suspendCv.wait（:227）。g_powerState 非原子，依赖时序——StopSuspend 写后守护线程在 g_powerState=AWAKE 后才读到 SLEEP 的分支不会命中（因 g_suspendRetry 已 false）。
- **detach 线程不可控**：g_daemon->detach（:204）后无法 join，进程退出时线程强制终止；g_suspending 标志在循环退出后置 false（:242），但 while(true) 正常不退出。
- **回调空指针保护**：NotifyCallback 检查 g_callback != nullptr（:388）。
- **SUSPEND_WITH_TAG 路径**：DoSuspend 检查 g_suspendTag 非空走 DoSuspendWithTag（:364-368），写 tag 而非 "mem"，并回写 ulsr_result 参数（机制六）。

## 机制四：S4 休眠到磁盘机制（Hibernate）

### 解决的问题
S3 挂起到内存仍耗电，S4 休眠到磁盘可断电保存完整内存镜像，但需 swap 文件、resume offset 等复杂准备，且 swap 文件占空间需按需创建/删除。

### 触发时机
powermgr_service 调 Hibernate（power_interface_impl.cpp:435）；仅 `drivers_peripheral_power_enable_s4` 编译开关开启（:437/:135-137）。

### 执行流程
```plantuml
@startuml
participant IMPL as "PowerInterfaceImpl"
participant HIB as "Hibernate\n(单例)"
participant SWAP as "swap 文件\n/data/power/swapfile"
participant RESUME as "/sys/power/resume\nresume_offset"
participant STATE as "/sys/power/state"

IMPL -> HIB: DoHibernate()\n(hibernate.cpp:541)
HIB -> HIB: InitSwap()\n(:543)
note right of HIB: 锁 swapMutex_\n检查 swapFileReady_\nCheckSwapFile→CreateSwapFile\nMkSwap→WriteOffsetAndResume

alt supportSpaceOpt_=true (默认)
  HIB -> SWAP: [若已存在] RemoveSwapFile\n(:140-142 Init 时)
  note right of HIB: Init 时删旧 swap\nDoHibernate 时重建
else supportSpaceOpt_=false
  HIB -> HIB: [Init 时] 异步线程 InitSwap\n(:138-139)
end

HIB -> HIB: EnableSwap()\nswapon\n(:546, :437-447)
HIB -> RESUME: WriteResume()\n写 /dev/partition\n(:551, :500-521)
HIB -> RESUME: WriteOffset()\n写 resume_offset\n(:555, :476-498)
HIB -> STATE: WritePowerState()\necho disk > state\n(:559, :523-539)
note right of STATE: 内核 STD\n断电/恢复后继续
HIB -> HIB: swapoff\n(:564)
alt supportSpaceOpt_=true
  HIB -> HIB: swapFileReady_=false\nAsyncRemoveSwapFile\n(:568-571)
end
@enduml
```

### 数据流
swap 文件路径（init 参数 const.hdi_power.swap_file_path，hibernate.cpp:85）→ GetSwapFileSize 按内存一半算（:163-187，ConvertMemKB2GB 向上取偶 GB ÷2）→ CreateSwapFile（HMFS_IOC_SWAPFILE_PREALLOC ioctl 预分配，:384-398）→ MkSwap（手写 swap header：version+pages+UUID+SWAPSPACE2 magic，:265-322）→ GetResumeOffset（FIEMAP ioctl 取首物理块偏移，:575-617）→ GetResumeInfo（/proc/mounts 查 /data 设备名，:189-220）→ WriteResume 写 /dev/partition → WriteOffset 写 resume_offset → WritePowerState 写 "disk"。

### 边界与陷阱
- **空间优化策略**：supportSpaceOpt_（默认 true，hibernate.h:68）从 HCS `dynamic_swapfile/s4_skip_space_optimization` 读取（:110-131 GetSupportSpaceOptConfig）。true 时 Init 删已有 swap（:140-142）、DoHibernate 后异步删（:568-571 AsyncRemoveSwapFile）；false 时 Init 异步预创建并保留（:138-139），DoHibernate 直接复用。
- **swap 文件大小**：GetSwapFileSize 缓存 staticSwapFileSize（:165-168），首次按 sysinfo.totalram 算（:170-187），sysinfo 失败时兜底 SWAP_FILE_SIZE=16GB（:174）。大小向上取偶 GB 再 ÷2（:154-160 ConvertMemKB2GB，SWAP_FACTOR=2）。
- **磁盘空间预检**：supportSpaceOpt_ 时 CheckSwapFile 需创建则 CheckDiskSpace（:243），要求可用空间 ≥ swapFileSize×2（:629），不足则 do nothing 返 FAILURE（:245）。
- **fd 安全**：MkSwap/CreateSwapFile/GetResumeOffset 用裸 fd + fdsan_exchange_owner_tag + fdsan_close_with_tag（:272/:320/:389/:396/:582/:587/:598/:609/:615），防 fd 泄漏与重复关闭。FDSAN tag DRIVERS_PERIPHERAL_POWER_FDSAN_TAG=0XD002903（:46）。
- **swap 文件大小变化**：CheckSwapFileSize 检测大小不符则删旧重建（:336-342），防内存变化后 swap 失效。
- **异步删除竞态**：AsyncRemoveSwapFile 在新线程加 swapMutex_ 检查 swapFileReady_（:420-422），若已被下一次 InitSwap 重建则跳过删除（:423-425）。
- **DoHibernate 失败路径**：WriteResume/WriteOffset/WritePowerState 任一失败 break（:551-562），仍执行 swapoff（:564）+ 异步删 swap（:568-571），不留残留 swap。
- **InitSwap 幂等**：swapFileReady_ 已 true 且 supportSpaceOpt_ 关闭时直接返回 SUCCESS（:226-230）；supportSpaceOpt_ 开启时先 RemoveSwapFile 再重建（:231-235）。
- **不编译时返回**：Hibernate 非编译时 power_interface_impl.cpp:441-443 返回 HDF_FAILURE + "not supported" 日志。

## 机制五：配置加载机制

### 解决的问题
场景化电源节点（如唤醒原因）路径因产品/板级差异不同，需配置化而非硬编码，且支持产品级覆盖。

### 触发时机
PowerInterfaceImpl::Init（power_interface_impl.cpp:131-134）调 PowerConfig::ParseConfig；SetPowerConfig/GetPowerConfig 调 GetPowerSceneConfigMap 查表（:640/:670）。

### 执行流程
```plantuml
@startuml
participant IMPL as "PowerInterfaceImpl::Init"
participant CFG as "PowerConfig\n(singleton)"
participant CP as "config_policy\n(GetOneCfgFile)"
participant FILE as "power_config.json"
participant JSON as "cJSON"

IMPL -> CFG: ParseConfig()\n(power_config.cpp:75)
CFG -> CP: GetOneCfgFile("etc/power_config/power_config.json")\n(:78)
alt path 为空
  CFG -> CFG: path = ""\n(:81)
end
CFG -> CFG: OpenFile(ifsConf, path)\n(:86, :103-119)
alt GetOneCfgFile 路径打开失败
  CFG -> FILE: open VENDOR_POWER_CONFIG_PATH\n/vendor/etc/power_config/power_config.json\n(:115)
end
CFG -> JSON: ParseJsonStream(ifsConf)\ncJSON_Parse\n(:90, :57-73)
alt parse 失败/空值
  CFG --> IMPL: return false\n(:92-95)
end
CFG -> CFG: ParseConfInner(config)\n(:97)
CFG -> CFG: GetValue(config, "scene")\nParseSceneConfig(sceneNode)\n(:124-125, :159-195)
loop 遍历 scene 数组
  CFG -> CFG: GetValue(item, "get.path")\nGetValue(item, "set.path")\n(:180-181)
  CFG -> CFG: sceneConfigMap_[key]={getPath, setPath}\n(:192)
end
CFG -> JSON: cJSON_Delete(config)\n(:98)
CFG --> IMPL: return true
@enduml
```

### 数据流
power_config.json（scene 对象，每场景含 get.path/set.path 字符串）→ cJSON_Parse → ParseSceneConfig 遍历 → sceneConfigMap_（map<string, {getPath, setPath}>）。样例配置（power_config.json:1-12）仅 wakeuo_cause 场景，path 均空，由产品 vendor 配置覆盖。

### 边界与陷阱
- **三级兜底**：GetOneCfgFile（config_policy，:78）→ path 为空时用空串（:81）→ OpenFile 打开失败转 VENDOR_POWER_CONFIG_PATH（:115）→ 仍失败返 false。注意 POWER_CONFIG_EXCEPTION_PATH=""（:28）非 nullptr，OpenFile 空路径跳过直接试 vendor（:106）。
- **键深度限制**：SplitKey 按 "." 分割，深度 1-5（:31/:131），超范围返 false（:131）；GetValue 支持多级导航（:149-155）。
- **空值校验**：ParseJsonStream 检查 cJSON_IsNull/Object(无 child)/Array(size=0)（:66-71）；IsValidJsonString 检查 IsString + valuestring 非空（:197-200）；IsValidJsonObject 检查 IsObject（:202-204）。
- **场景名拼写**：样例配置场景名 "wakeuo_cause"（power_config.json:3，原文拼写非 wakeup），GetWakeupReason 查 "wakeuo_cause"（power_interface_impl.cpp:619）——改配置场景名须同步改代码硬编码。
- **wakeup_cause_path 开关**：仅该开关开启时 power_config.json 才安装（BUILD.gn:142-144），且 GetWakeupReason 才走配置读取路径（:616-634），否则返回 HDF_FAILURE + "not config"（:631-634）。
- **GetWakeupReason 重试**：读失败（HDF_ERR_BAD_FD 或 reason="0\n"）时重试最多 3 次（:113/:618-628）。
- **单例线程安全**：GetInstance/DestroyInstance 用静态 mutex_（power_config.cpp:39/:48），但 ParseConfig 本身不加锁——多线程并发 ParseConfig 可能重复解析，当前由 Init 单次调用保证。
- **config_policy 编译开关**：drivers_peripheral_power_config_policy（默认 true，power.gni:21）控制 config_policy 依赖链接（BUILD.gn:61-63）；关闭时 GetOneCfgFile 不可用，退化为 vendor 兜底。

## 机制六：HDF 驱动注册机制

### 解决的问题
PowerInterfaceImpl 是普通 C++ 类，需通过 HDF 驱动框架注册为可被 Proxy 发现的服务，并桥接 HDF C 风格 IDeviceIoService 与 IPC MessageParcel。

### 触发时机
HDF 框架加载驱动时（设备启动 / 驱动装载阶段）。

### 执行流程
```plantuml
@startuml
participant HDF as "HDF 框架"
participant ENTRY as "g_powerinterfaceDriverEntry\n(HDF_INIT 注册)"
participant BIND as "HdfPowerInterfaceDriverBind"
participant GET as "IPowerInterface::Get(true)"
participant FACTORY as "PowerInterfaceImplGetInstance\n(extern C)"
participant IMPL as "PowerInterfaceImpl"
participant OC as "ObjectCollector"
participant DEV as "deviceObject"

HDF -> ENTRY: 加载 moduleName="power_interface_service"\n(power_interface_driver.cpp:106-117)
HDF -> BIND: Bind(deviceObject)\n(:61)
BIND -> BIND: new HdfPowerInterfaceHost\n(:65)
BIND -> BIND: ioService.Dispatch=PowerInterfaceDriverDispatch\nOpen/Release=NULL\n(:71-73)
BIND -> GET: IPowerInterface::Get(true)\n(:75)
GET -> FACTORY: PowerInterfaceImplGetInstance()\n(power_interface_impl.cpp:116)
FACTORY -> IMPL: new PowerInterfaceImpl()\n(:119)
FACTORY -> IMPL: Init()\n(:124)
note right of IMPL: PowerConfig::ParseConfig\n条件 Hibernate::Init\n(:131-139)
FACTORY --> GET: service (IMPL*)
GET --> BIND: serviceImpl
BIND -> OC: GetOrNewObject(serviceImpl, GetDescriptor())\n(:82-83)
OC --> BIND: stub (sptr<IRemoteObject>)
BIND -> BIND: hdfPowerInterfaceHost->stub = stub\n(:82)
BIND -> DEV: deviceObject->service = &ioService\n(:90)
BIND --> HDF: HDF_SUCCESS
@enduml
```

### 数据流
g_powerinterfaceDriverEntry（static HdfDriverEntry）→ HDF 框架调 Bind → new HdfPowerInterfaceHost → IPowerInterface::Get(true) → PowerInterfaceImplGetInstance（new + Init）→ ObjectCollector::GetOrNewObject 缓存 stub → ioService.Dispatch 设函数 → deviceObject->service 挂载。

### 边界与陷阱
- **moduleName 固定**："power_interface_service"（power_interface_driver.cpp:108），与 HCS 配置的驱动名对应；改名须同步 HCS 装载配置（AGENTS.md:175 已知易错点）。
- **Get(true) 语义**：true 表示取服务端实现实例（调 PowerInterfaceImplGetInstance），非 Proxy；若 Init 失败 Get 返 nullptr，Bind 失败（:76-80 delete host + HDF_FAILURE）。
- **stub 缓存**：ObjectCollector::GetOrNewObject 按 descriptor 缓存，重复 Get 返回同一 stub（:82-83）；descriptor 为 `V1_4::IPowerInterface::GetDescriptor()`，与生成 stub 对齐。
- **Dispatch 转换**：SbufToParcel 把 HdfSBuf 转 MessageParcel*（:43/:47），失败返 HDF_ERR_INVALID_PARAM；成功后 stub->SendRequest(cmdId) 走标准 IPC 分发（:52）。
- **Init 空实现**：HdfPowerInterfaceDriverInit（:55-59）仅日志无逻辑，真正初始化在 PowerInterfaceImpl::Init。
- **Release 安全**：deviceObject->service 为 nullptr 时日志告警返回（:97-100），CONTAINER_OF 取 host 后 delete（:102-103）。
- **两库分离**：libpower_driver（仅 power_interface_driver.cpp，BUILD.gn:105-134）与 libpower_interface_service_1.4（7 源文件，:16-101）独立编译，驱动壳运行时依赖实现库的 PowerInterfaceImplGetInstance 符号——实现库缺失则 Bind 失败。
- **shlib_type=hdi**：libpower_driver 声明 shlib_type "hdi"（BUILD.gn:130），标识为 HDI 驱动库，影响安装路径与依赖链。

## 机制七：强制休眠与忽略锁休眠机制

### 解决的问题
常规 AutoSuspendLoop 是异步周期性休眠，某些场景需同步立即休眠；且需支持绕过运行锁检查的强制休眠（如灭屏强制休眠、唤醒源测试）。

### 触发时机
powermgr_service 调 ForceSuspend（power_interface_impl.cpp:427）或 ForceSuspendEx（:709）；enable_force_suspend_ignoring_wakelock 开关编译。

### 执行流程
```plantuml
@startuml
participant PMS as "powermgr_service"
participant IMPL as "PowerInterfaceImpl"
participant FS as "ForceSuspend\n(转 StartSuspend)"
participant FEX as "ForceSuspendEx"
participant FSIWL as "ForceSuspendIgnoringWakelock"
participant STATE as "/sys/power/state"
participant CB as "NotifyCallback"

== ForceSuspend（异步）==
PMS -> IMPL: ForceSuspend()\n(:427)
IMPL -> FS: StartSuspend()\n(:431)
note right of FS: 转 AutoSuspendLoop\n(机制三)

== ForceSuspendEx mode="auto" ==
PMS -> IMPL: ForceSuspendEx("auto", tag)\n(:709)
IMPL -> FS: ForceSuspend()\n(:714)

== ForceSuspendEx mode="ignore_wakelock" ==
PMS -> IMPL: ForceSuspendEx("ignore_wakelock", tag)\n(:716)
IMPL -> FSIWL: ForceSuspendIgnoringWakelock(tag)\n(:717)
alt 非编译
  FSIWL --> PMS: HDF_ERR_NOT_SUPPORT\n(:753)
else 编译
  alt tag != "mem" && tag != "ulsr"
    FSIWL --> PMS: HDF_ERR_INVALID_PARAM\n(:729)
  else
    FSIWL -> FSIWL: [SUSPEND_WITH_TAG] g_suspendTag=tag\n(:733)
    FSIWL -> CB: NotifyCallback(CMD_ON_SUSPEND)\n(:735)
    FSIWL -> FSIWL: g_powerState=SLEEP\n(:736)
    FSIWL -> STATE: WriteSuspendState(tag)\necho tag > state\n(:737, :694-706)
    FSIWL -> FSIWL: g_powerState=AWAKE\n(:741)
    alt SUSPEND_WITH_TAG
      FSIWL -> FSIWL: g_wakeupTag=tag\nulsr_result=success/fail\n(:743-746)
    end
    FSIWL -> CB: NotifyCallback(CMD_ON_WAKEUP)\n(:748)
  end
end
@enduml
```

### 数据流
ForceSuspendEx(mode, tag) → mode 分流：auto→ForceSuspend（异步 StartSuspend）、ignore_wakelock→ForceSuspendIgnoringWakelock（同步直接写 state）。tag 限 "mem"/"ulsr"（:727）。WriteSuspendState 封装 open+SaveStringToFd（:694-706）。

### 边界与陷阱
- **ForceSuspend 不真正强制**：:427-433 注释 "force suspend changed into active suspend"，实际转 StartSuspend 走正常 AutoSuspendLoop，受运行锁约束——名不副实，真正的强制休眠在 ForceSuspendEx ignore_wakelock。
- **ignore_wakelock 旁路 AutoSuspendLoop**：该开关编译时 StartSuspend 直接返回跳过守护线程（:190-192），全局改用 ForceSuspendIgnoringWakelock 同步模式——两种模式互斥，不能同时启用 AutoSuspendLoop 与 ignore_wakelock。
- **tag 校验**：仅 "mem"/"ulsr" 合法（:727-730），其他返 HDF_ERR_INVALID_PARAM。
- **同步阻塞**：ForceSuspendIgnoringWakelock 在调用线程同步写 state（:737），写 state 时内核进入休眠，唤醒后继续——调用方线程会被阻塞整个休眠-唤醒周期。
- **ULSR 结果回写**：tag=="ulsr" 时 SetParameter(ULSR_RESULT_PARAM, success/fail)（:745），上层可通过读 persist.hdi_power.ulsr_result 获取结果。
- **回调前后状态**：写 state 前 g_powerState=SLEEP（:736）+ NotifyCallback(ON_SUSPEND)（:735），写后 g_powerState=AWAKE（:741）+ NotifyCallback(ON_WAKEUP)（:748）——即使 WriteSuspendState 失败也走 AWAKE+ON_WAKEUP（:738-741 条件在 ret==SUCCESS 内才日志，但 :741/:748 无条件执行）。
- **DoSuspendWithTag（AutoSuspendLoop 内）**：与 ForceSuspendIgnoringWakelock 不同——DoSuspendWithTag 在守护线程内执行（power_interface_impl.cpp:300-334），有 MAX_RETRY_COUNT=5 重试与指数退避（:312/:314）；ForceSuspendIgnoringWakelock 无重试，一次写入。

## 机制八：看门狗护栏与 DFX 机制

### 解决的问题
HDI 方法若卡死（如 sysfs 写入阻塞、回调 IPC 无响应）会导致上层电源操作永久阻塞，整机不可用；需超时检测与恢复。

### 触发时机
关键 HDI 方法入口（HoldRunningLock/UnholdRunningLock/Ext/OnRemoteDied）构造 PowerXCollie（power_interface_impl.cpp:586/:592/:601/:610/:507/:295）。

### 执行流程
1. 入口构造 `Power::PowerXCollie powerXcollie("Power_HoldRunningLock")`（局部变量，RAII）。
2. 构造时 HICOLLIE_ENABLE 编译则 `HiviewDFX::XCollie::GetInstance().SetTimer(logTag_, 5, nullptr, nullptr, LOG|RECOVERY)`（power_xcollie.cpp:30-31），获取 id_；非编译 id_=-1（:33）。
3. 方法正常返回，局部变量析构 → CancelPowerXCollie → CancelTimer(id_)（:48），取消超时。
4. 若方法卡死超 5 秒未返回，hicollie 触发 XCOLLIE_FLAG_LOG（打日志）+ XCOLLIE_FLAG_RECOVERY（恢复，可能杀进程）。

### 数据流
logTag 字符串（如 "Power_HoldRunningLock"）→ SetTimer(tag, 5s, flags=LOG|RECOVERY) → id_ → 方法返回 → CancelTimer(id_)。

### 边界与陷阱
- **HICOLLIE_ENABLE 条件**：drivers_peripheral_power_hicollie 开关（power.gni:20，默认 false）+ BUILD.gn:56-59 链接 hicollie + defines HICOLLIE_ENABLE。BUILD.gn:55 注释 "xcollie has a bug, disable it"——默认关闭，看门狗实际不生效（id_=-1 空操作）。
- **无回调**：SetTimer 第三/四参 nullptr（:31），超时不调自定义回调，纯靠 hicollie 默认 LOG|RECOVERY 行为。
- **isCanceled_ 守护**：CancelPowerXCollie 检查 isCanceled_（:46），防重复 Cancel；析构一定调一次。
- **日志域**：power_hdf_log.h 设 LOG_DOMAIN=0xD002511（:24），所有 HDF_LOG* 用此域；PowerXCollie 自身日志用 HDF_LOGD（:35/:51）。
- **未覆盖路径**：StartSuspend/StopSuspend/SuspendBlock/Hibernate 等方法未加 PowerXCollie（仅运行锁与死亡通知加），这些路径卡死无超时保护——AGENTS.md:17 风险面提到休眠路径误触发致设备不可用。
- **DeathRecipient 内护栏**：OnRemoteDied 也加 PowerXCollie（:507/:295），防清理过程卡死。

## 机制九：IPC 死亡通知与清理机制

### 解决的问题
上层 powermgr_service 异常退出后，本部件持有的 g_callback/g_callbackExt 成为死代理，继续推送会 IPC 异常；运行锁状态也需清理，否则设备永不休眠。

### 触发时机
上层回调对象（IPowerHdiCallback/IPowerHdiCallbackExt）死亡时，HDF 框架回调 DeathRecipient::OnRemoteDied。

### 执行流程
```plantuml
@startuml
participant HDF as "HDF 框架"
participant DR as "PowerDeathRecipient\n(或 Ext)"
participant IMPL as "PowerInterfaceImpl"
participant RL as "RunningLockImpl"
participant CB as "g_callback\n(死代理)"

== 注册阶段 ==
IMPL -> CB: RegisterCallback(callback)\n(power_interface_impl.cpp:141)
IMPL -> DR: new PowerDeathRecipient(this)\n(:150)
IMPL -> CB: hdi_objcast(callback)→remote\nAddDeathRecipient(remote, g_deathRecipient)\n(:154-155)

== 死亡触发 ==
HDF -> DR: OnRemoteDied(object)\n(:504)
DR -> DR: PowerXCollie("Power_OnRemoteDied")\n(:507)
DR -> IMPL: powerInterfaceImpl_->UnRegister()\n(:508)
IMPL -> CB: RemovePowerDeathRecipient\n(:165-166)
IMPL -> IMPL: g_callback=nullptr\ng_isHdiStart=false\n(:167-168)
DR -> RL: RunningLockImpl::Clean()\n(:509)
RL -> RL: lock_guard(mutex_)\ntimerHandler_->Clean()\n(:138-139)
RL -> RL: 遍历 lockCounters_\nWriteWakeUnlock + Clean\n(:142-146)
RL -> RL: lockCounters_.clear()\n(:147)
@enduml
```

### 数据流
RegisterCallback → new DeathRecipient(wptr<this>) → hdi_objcast 转 remote → AddDeathRecipient。死亡 → OnRemoteDied → UnRegister（清 g_callback + RemoveDeathRecipient）→ RunningLockImpl::Clean（清 timer + 遍历解锁 + clear counters）。

### 边界与陷阱
- **wptr 弱引用**：DeathRecipient 持 wptr<PowerInterfaceImpl>（power_interface_impl.h:83/:94），避免 DeathRecipient 与 PowerInterfaceImpl 互持致无法析构；OnRemoteDied 经 powerInterfaceImpl_ 调方法（:508/:296），若 PowerInterfaceImpl 已析构则 wptr 为空——当前实现未判空，待核实是否有风险。
- **两套 DeathRecipient**：PowerDeathRecipient（g_callback，:81-90/:504-510）与 PowerDeathRecipientExt（g_callbackExt，:92-101/:292-298），分别管理 V1_2 与 V1_3 回调；Ext 版仅 SUSPEND_WITH_TAG 编译。
- **Clean 全量解锁**：RunningLockImpl::Clean 遍历 lockCounters_ 对每个 type WriteWakeUnlock（running_lock_impl.cpp:144），保证上层退出后所有运行锁释放，设备可休眠——这是防止锁泄漏的最后防线。
- **g_isHdiStart 守护**：RegisterCallback 用 g_isHdiStart 防重注册（:144/:156），UnRegister 置 false（:168）允许重新注册。
- **RemovePowerDeathRecipient**：UnRegister 先 RemoveDeathRecipient 再置空（:165-167），顺序正确防悬垂。
- **Ext 死亡也调 Clean**：PowerDeathRecipientExt::OnRemoteDied 同样调 RunningLockImpl::Clean（:297）——两个 DeathRecipient 任一触发都会清运行锁，可能重复 Clean（Clean 本身幂等，clear 已空 map 无害）。
