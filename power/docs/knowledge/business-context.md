# drivers_peripheral_power 业务上下文

> 面向新成员：读本文即可理解 drivers_peripheral_power 为什么存在、为谁服务、解决什么问题。静态结构见 [architecture.md](architecture.md)，实体与机制详解见 [power-Entity.md](power-Entity.md) 与 [power-Technology.md](power-Technology.md)，编码规范见 [coding-standards.md](coding-standards.md)，术语速查见 [glossary.md](glossary.md)。

## 业务定位

drivers_peripheral_power 是 OpenHarmony 电源管理子系统的**南向 HDI 驱动部件**，注册于 `hdf` 子系统（bundle.json:14），部件名 `@ohos/drivers_peripheral_power`（bundle.json:2）。它不是电源管理服务（powermgr_service）本身，而是为 power_manager SA（上层决策方）提供底层电源操作能力的"执行者"层：

> 本目录只做 HDI 实现 + sysfs/节点交互……不直接处理亮灭屏 UI 逻辑。（AGENTS.md:16）

与上层 `base/powermgr/powermgr_service` 的关系是**决策与执行分离**：何时休眠、何时亮灭屏由 powermgr_service 的状态机决策，本部件负责把决策落地为内核 sysfs 写入（AGENTS.md:144-146 不变式）。对外提供四件核心价值：

1. **系统休眠/唤醒执行**：通过 `echo mem > /sys/power/state` 触发内核进入 S3（STR，挂起到内存），配合 wakeup_count 协议保证休眠-唤醒原子性；守护线程 `AutoSuspendLoop` 在无运行锁时周期性重试休眠（power_interface_impl.cpp:209-244）。见 [power-Technology.md](power-Technology.md) 机制三。
2. **运行锁管理**：Hold/Unhold 运行锁阻止系统休眠（写 `/sys/power/wake_lock`），支持按类型计数、超时自动释放、回调通知上层（running_lock_impl.cpp）。见机制二。
3. **休眠到磁盘（S4 / Hibernate）**：条件编译开启（`drivers_peripheral_power_enable_s4`）时，创建 swap 文件、mkswap、swapon、写 resume offset，执行 `echo disk > /sys/power/state`（hibernate.cpp:541-573 DoHibernate）。见机制四。
4. **场景化电源配置**：通过 power_config.json 声明场景名→sysfs 节点映射，上层可按场景读写节点（如唤醒原因 wakeuo_cause），支持 config_policy 产品级覆盖（power_config.cpp:75-101）。见机制五。

消费方（HDI 调用方）单一明确：**powermgr_service** 通过 HDI Proxy（drivers_interface_power 生成的 libpower_proxy_1.*.z.so）调用本部件的 Stub 实现（AGENTS.md:21-26 架构图、AGENTS.md:94 上层服务定位）。应用层 `@ohos.power` 不直接触达本部件，而是经 powermgr_service 中转。本部件运行在 `power_host` 进程（HDF 驱动宿主），init 参数的 DAC 属主即 `power_host`（power.para.dac:14-16）。

## 核心业务流程

### 运行锁申请/释放流程

设备持锁防休眠的完整链路：

```plantuml
@startuml
participant PMS as "powermgr_service\n(Proxy 调用方)"
participant IMPL as "PowerInterfaceImpl\n(HDI Stub)"
participant RL as "RunningLockImpl\n(静态门面)"
participant RLC as "RunningLockCounter\n(计数器)"
participant SYS as "SystemOperation"
participant CB as "IPowerRunningLockCallback\n(上层回调)"
participant SYSFS as "/sys/power/wake_lock"

PMS -> IMPL: HoldRunningLock(info)\n(power_interface_impl.cpp:584)
IMPL -> IMPL: PowerXCollie("Power_HoldRunningLock")\n(:586)
IMPL -> RL: Hold(info)\n(:587)
RL -> RL: lock_guard(mutex_)\nFillRunningLockInfo\n(:46-51)
RL -> RLC: lockCounters_[type]->Increase(info)\n(:67)
RLC -> RLC: runninglockInfos_[name]=info\ncounter_ 0→1?\n(running_lock_counter.cpp:37-41)
alt counter_ 首次 0→1
  RLC -> SYS: WriteWakeLock(tag)\n(:39)
  SYS -> SYSFS: echo tag > wake_lock\n(system_operation.cpp:36-37)
end
alt timeoutMs > 0
  RL -> RL: timerHandler_->RegisterRunningLockTimer\n(:70-75)
end
RL -> CB: NotifyChanged(...ADD)\n(:77)
CB -> PMS: HandleRunningLockMessage(message)
@enduml
```

释放（UnholdRunningLock）走对称链路：counter 1→0 时 WriteWakeUnlock、清理定时器、NotifyChanged(...REMOVE)（running_lock_impl.cpp:81-108）。关键约束见 [power-Technology.md](power-Technology.md) 机制二"边界与陷阱"。

### 休眠/唤醒流程（S3 自动挂起）

```plantuml
@startuml
participant PMS as "powermgr_service"
participant IMPL as "PowerInterfaceImpl"
participant LOOP as "AutoSuspendLoop\n(守护线程)"
participant WC as "/sys/power/wakeup_count"
participant STATE as "/sys/power/state"
participant CB as "g_callback\n(IPowerHdiCallback)"

PMS -> IMPL: StartSuspend()\n(power_interface_impl.cpp:188)
IMPL -> IMPL: g_suspending=true\ng_daemon=new thread(AutoSuspendLoop)\ndetach\n(:202-204)
loop while g_suspendRetry
  LOOP -> LOOP: sleep_for(waitTime_)\n(:221)
  LOOP -> WC: ReadWakeCount()\n(:222)
  LOOP -> LOOP: g_suspendCv.wait (若无 retry)\n(:226-228)
  LOOP -> WC: WriteWakeCount(count)\n(:229)
  LOOP -> CB: NotifyCallback(CMD_ON_SUSPEND)\n→ OnSuspend()\n(:233)
  LOOP -> LOOP: g_powerState=SLEEP\n(:234)
  LOOP -> STATE: DoSuspend → echo mem\n(:235, :370-376)
  note right of STATE: 内核进入 STR
  LOOP -> LOOP: g_powerState=AWAKE\n(:236)
  LOOP -> CB: NotifyCallback(CMD_ON_WAKEUP)\n→ OnWakeup()\n(:237)
end
PMS -> IMPL: StopSuspend()\n(:419)
IMPL -> IMPL: g_suspendRetry=false\n(:422)
@enduml
```

关键节奏：wakeup_count 先读后写是 Linux 内核 wakeup count 协议——读到的 count 写回成功表示"此后到真正休眠之间无新唤醒事件"，保证休眠原子性（power_interface_impl.cpp:537-555）。休眠失败时 waitTime_ 指数退避翻倍（×2，上限 MAX_WAIT_TIME，:379），成功后复位 DEFAULT_WAIT_TIME（:382）。

## 消费方（HDI 调用方）

| 消费方 | 调用方式 | 调用方法 | 证据 |
|---|---|---|---|
| powermgr_service（SA） | HDI Proxy（libpower_proxy_1.*） | StartSuspend/StopSuspend/ForceSuspend/Hibernate/SuspendBlock/SuspendUnblock/HoldRunningLock/UnholdRunningLock/RegisterCallback | AGENTS.md:65、AGENTS.md:94 |
| powermgr_service（SA） | HDI Proxy V1_4 扩展 | HoldRunningLockExt/UnholdRunningLockExt/SetSuspendTag/RegisterPowerCallbackExt/ForceSuspendEx/GetWakeupReason/SetPowerConfig/GetPowerConfig | power_interface_impl.h:63-79 |
| powermgr_service（回调接收） | 注册 IPowerHdiCallback / IPowerRunningLockCallback / IPowerHdiCallbackExt | OnSuspend/OnWakeup/HandleRunningLockMessage/OnSuspendWithTag/OnWakeupWithTag | power_interface_impl.cpp:386-417、:280-282 |

应用层（@ohos.power）不直接调用本部件——它通过 powermgr_service 的 ArkTS/C++ API 触发，由 SA 状态机决策后下发 HDI 调用。

## 典型使用场景

| 场景 | 触发链路 | 涉及模块 |
|---|---|---|
| 屏幕超时后系统休眠 | powermgr 决策 → StartSuspend → AutoSuspendLoop 周期读 wakeup_count → echo mem > /sys/power/state | power_interface_impl.cpp:188-244、:362-384 |
| 应用持有运行锁阻止休眠 | @ohos.power.runningLock → powermgr → HoldRunningLock → RunningLockImpl::Hold → counter+1 → WriteWakeLock | running_lock_impl.cpp:43-79、running_lock_counter.cpp:25-43 |
| 运行锁超时自动释放 | Hold 时 timeoutMs>0 → RegisterRunningLockTimer → 定时到期回调 Unhold | running_lock_impl.cpp:70-76、running_lock_timer_handler.cpp:34-59 |
| 强制休眠（忽略运行锁） | ForceSuspendEx(mode="ignore_wakelock", tag) → WriteSuspendState → echo tag > /sys/power/state | power_interface_impl.cpp:709-755、:694-706 |
| S4 休眠到磁盘 | Hibernate → InitSwap(创建swap) → EnableSwap → WriteResume/WriteOffset → echo disk > /sys/power/state | hibernate.cpp:541-573（需 enable_s4 编译开关） |
| 读取唤醒原因 | GetWakeupReason → GetPowerConfig("wakeuo_cause") → 读配置的 getPath 节点（带重试） | power_interface_impl.cpp:614-635、:667-691 |
| 带 tag 的休眠实验（ULSR） | SetSuspendTag("ulsr") → AutoSuspendLoop 走 DoSuspendWithTag → 写 tag 到 state → SetParameter(ulsr_result) | power_interface_impl.cpp:247-256、:300-334 |
| 场景节点读写 | SetPowerConfig/GetPowerConfig → 查 sceneConfigMap → 写/读 setPath/getPath | power_interface_impl.cpp:637-691、power_config.cpp:159-195 |
| 上层服务异常退出清理 | DeathRecipient::OnRemoteDied → UnRegister + RunningLockImpl::Clean | power_interface_impl.cpp:504-510、running_lock_impl.cpp:134-148 |
| 内核 wakelock 直接阻塞 | SuspendBlock(name) → echo name > /sys/power/wake_lock（不经计数器，内核原生 wakelock） | power_interface_impl.cpp:446-458 |

## 演进方向

从代码结构与 HDI 版本嵌套可见的演进脉络（非承诺，仅现状推断）：

- **HDI 版本递进 V1_2 → V1_4**：运行锁、配置、休眠等核心实现在 V1_2 名空间（running_lock_impl.h:32、power_config.h:31、hibernate.h:26），PowerInterfaceImpl 在 V1_4（power_interface_impl.h:29）并实现 V1_3 扩展回调（IPowerHdiCallbackExt，:75）与 V1_4 新方法（ForceSuspendEx/HoldRunningLockExt 等，:63-79），说明接口在持续扩展，旧实现被新版本包装复用。HDI IDL 定义在上游 `drivers/interface/power` 仓（AGENTS.md:104）。
- **强制休眠路径分化**：`drivers_peripheral_power_enable_force_suspend_ignoring_wakelock` 开关（power.gni:27）开启后跳过 AutoSuspendLoop（power_interface_impl.cpp:190-192），改用 ForceSuspendIgnoringWakelock 直接写 state（:723-755），说明存在"绕过运行锁检查的同步强制休眠"需求，与原有异步守护线程模式并存。
- **休眠重试节奏可调**：FASTER_RETRY_OF_SLEEP（手机平板 100ms/5763ms）、SLOWER_RETRY_OF_SLEEP（PC 500ms）、默认 1000ms 三档（power_interface_impl.cpp:63-74），适配不同设备形态的休眠延迟敏感性。
- **S4 休眠按需编译**：hibernate.cpp 仅在 enable_s4 开启时编译（BUILD.gn:81-84），swap 文件路径与目录可通过 init 参数 `const.hdi_power.swap_file_path` / `swap_dir_path` 配置（hibernate.cpp:85-86、power.para:14-15），空间优化策略可由 HCS `dynamic_swapfile/s4_skip_space_optimization` 控制（hibernate.cpp:124-127），说明 S4 是按产品形态选配的高级能力。
- **测试覆盖**：单测两个（HDI 接口 330 行 + 运行锁 954 行）、fuzzer 三个（power/powerhdi/powerhdistub），运行锁单测通过 mock_system_operation 桩掉 sysfs 写入（test/unittest/mock/），HDI 单测通过 `#define private public` 突破封装（hdf_power_hdi_test.cpp:15-16）直接验证内部状态。
