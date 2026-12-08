# drivers_peripheral_power API场景用法

面向SDD需求开发的场景知识：**需求场景 → API组合 → 用法骨架 → 约束检查点**。每节回答"要做X需求，用哪些API、怎么组合、坑在哪"。本部件为HDI接口实现侧，场景聚焦"如何实现/扩展HDI接口"。

> 源码基线：`1fb34ef1367a321d7344b1ca8f1fbeb380964adc`。单API契约见 [API实体知识](drivers_peripheral_power-Api.md)；新增API规范见 [api-conventions.md](api-conventions.md)。

## 场景：实现HDI休眠/唤醒接口供power_manager调用

| 子维度 | 内容 |
|---|---|
| 需求描述 | power_manager 服务通过HDI客户端调用 `IPowerInterface` 的休眠/唤醒方法控制系统电源状态。设计时需确定：调用方为power_manager（系统服务）、无额外权限要求（HDF鉴权）、StartSuspend为异步受理（返回值不表示已休眠）。 |
| 涉及API | [PowerInterfaceImpl](drivers_peripheral_power-Api.md).StartSuspend / StopSuspend / ForceSuspend / RegisterCallback / PowerDump / Hibernate |
| 用法骨架 | 见下方代码块 |
| 约束检查点 | 1. `Init()` 必须成功（PowerConfig解析）；2. StartSuspend后AutoSuspendLoop线程detach运行，重复调用仅设置g_powerState=INACTIVE并notify；3. StopSuspend仅停止重试（g_suspendRetry=false），不中断已进入的休眠；4. RegisterCallback仅首次生效（g_isHdiStart全局标志）；5. Hibernate仅在 `drivers_peripheral_power_enable_s4` 为true时可用，否则返回 `HDF_FAILURE`；6. 休眠重试间隔由 `DEFAULT_WAIT_TIME` 控制，受 `faster_retry_of_sleep`/`slower_retry_of_sleep` feature影响；7. DeathRecipient在客户端死亡时自动UnRegister并清理RunningLock |
| 常见错误 | StartSuspend后系统不休眠 → 根因：wake_lock未释放或有运行锁持有 → 正确做法：检查RunningLockImpl计数与wake_lock节点；休眠失败反复重试 → 根因：wakeup_count写入失败或sysfs节点权限不足 → 正确做法：检查 /sys/power/wakeup_count 读写权限；Hibernate返回 `HDF_FAILURE` → 根因：`drivers_peripheral_power_enable_s4` feature未开启 → 正确做法：在 `power.gni` 中设为true并重新编译 |

```cpp
// 实现侧：休眠/唤醒核心逻辑
// 文件：interfaces/hdi_service/src/power_interface_impl.cpp

int32_t PowerInterfaceImpl::StartSuspend()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_suspendRetry = true;
    if (g_suspending) {
        g_powerState = PowerHdfState::INACTIVE;
        g_suspendCv.notify_one();  // 已在休眠循环中，仅通知重试
        return HDF_SUCCESS;
    }
    g_suspending = true;
    g_daemon = std::make_unique<std::thread>(&AutoSuspendLoop);
    g_daemon->detach();  // 后台异步执行
    return HDF_SUCCESS;  // 返回"受理成功"，非"已休眠"
}

// AutoSuspendLoop 循环核心：
// while (true) {
//     sleep(waitTime_);
//     wakeupCount = ReadWakeCount();
//     if (!g_suspendRetry) g_suspendCv.wait(suspendLock);
//     WriteWakeCount(wakeupCount);
//     NotifyCallback(CMD_ON_SUSPEND);  // 回调通知power_manager
//     DoSuspend();  // echo mem > /sys/power/state
//     NotifyCallback(CMD_ON_WAKEUP);
// }
```

## 场景：持有/释放运行锁阻止系统休眠

| 子维度 | 内容 |
|---|---|
| 需求描述 | 上层服务（如播放器、下载器）需要阻止系统休眠时，通过power_manager调用HoldRunningLock/UnholdRunningLock。设计时需确定：运行锁为计数式（多次Hold需对应多次Unhold）、委托RunningLockImpl写内核wake_lock、超时运行锁由TimerHandler自动释放。 |
| 涉及API | [PowerInterfaceImpl](drivers_peripheral_power-Api.md).HoldRunningLock / UnholdRunningLock / HoldRunningLockExt / UnholdRunningLockExt；[RunningLockImpl](drivers_peripheral_power-Api.md).Hold / Unhold / HoldLock / UnholdLock |
| 用法骨架 | 见下方代码块 |
| 约束检查点 | 1. `RunningLockInfo.type` 必须为有效RunningLockType；2. Hold计数增加，Unhold计数减少，归零才写wake_unlock；3. HoldRunningLockExt（deprecated）额外需lockid与bundleName参数；4. RunningLockImpl全部静态方法，内部 `mutex_` 保护；5. DeathRecipient触发时 `RunningLockImpl::Clean()` 清理全部运行锁 |
| 常见错误 | Unhold后系统仍不休眠 → 根因：其他进程或本进程其他锁仍持有wake_lock → 正确做法：检查 /sys/power/wake_lock 内容与RunningLockImpl::GetCount；Hold返回失败 → 根因：type与当前PowerHdfState冲突 → 正确做法：检查 `IsValidType` 逻辑 |

```cpp
// 实现侧：运行锁委托 RunningLockImpl
// 文件：interfaces/hdi_service/src/power_interface_impl.cpp

int32_t PowerInterfaceImpl::HoldRunningLock(const RunningLockInfo &info)
{
    Power::PowerXCollie powerXcollie("Power_HoldRunningLock");
    return RunningLockImpl::Hold(info);  // 静态委托
}

// RunningLockImpl::Hold 内部：
// 1. IsValidType(info.type) 校验
// 2. FillRunningLockInfo(info) 填充
// 3. lockCounters_[type]->Increase() 计数+1
// 4. SystemOperation::WriteWakeLock(tag) 写 /sys/power/wake_lock
// 5. 若有超时 → timerHandler_->AddTimer()
```

## 场景：通过power_config与feature开关扩展电源场景控制

| 子维度 | 内容 |
|---|---|
| 需求描述 | 厂商或上层服务需要按场景动态设置/读取电源配置（如唤醒原因路径），或启用带标签休眠、S4休眠等高级特性。设计时需确定：场景名由 `power_config.json` 中scene段定义、feature开关在 `power.gni` 中声明并影响编译与API行为。 |
| 涉及API | [PowerInterfaceImpl](drivers_peripheral_power-Api.md).SetPowerConfig / GetPowerConfig / GetWakeupReason / SetSuspendTag / RegisterPowerCallbackExt；[PowerConfig](drivers_peripheral_power-Api.md).GetPowerSceneConfigMap |
| 用法骨架 | 见下方代码块 |
| 约束检查点 | 1. `sceneConfigMap` 为空时返回 `HDF_ERR_NOT_SUPPORT`（配置文件中无scene段）；2. sceneName未定义时返回 `HDF_FAILURE`；3. `GetWakeupReason` 仅在 `drivers_peripheral_power_wakeup_cause_path` 为true时可用，且读取 `wakeuo_cause` 场景配置，失败重试3次；4. `SetSuspendTag`/`RegisterPowerCallbackExt`/`UnRegisterPowerCallbackExt` 仅在 `drivers_peripheral_power_suspend_with_tag` 为true时有实际功能，否则为no-op返回 `HDF_SUCCESS`；5. `power.para` 中 `const.hdi_power.swap_file_path` 为S4 swap文件路径 |
| 常见错误 | GetWakeupReason返回 `HDF_FAILURE` → 根因：`drivers_peripheral_power_wakeup_cause_path` 未开启或配置路径为空 → 正确做法：开启feature并在power_config.json中配置 `wakeuo_cause` 场景的get路径；SetSuspendTag无效 → 根因：`drivers_peripheral_power_suspend_with_tag` 未开启 → 正确做法：在 `power.gni` 中设为true |

```cpp
// power_config.json 场景配置格式（可扩展）：
// {
//     "scene": {
//         "wakeuo_cause": {
//             "get": { "path": "/sys/..." },
//             "set": { "path": "" }
//         }
//     }
// }

// power.gni feature 开关（影响编译与API行为）：
// declare_args() {
//     drivers_peripheral_power_suspend_with_tag = false    // 带标签休眠+Ext回调
//     drivers_peripheral_power_enable_s4 = false            // S4休眠
//     drivers_peripheral_power_wakeup_cause_path = false    // 唤醒原因读取
//     drivers_peripheral_power_faster_retry_of_sleep = false // 100ms重试间隔
// }

// 实现侧：按 sceneName 路由到配置中的 get/set 路径
int32_t PowerInterfaceImpl::SetPowerConfig(const std::string& sceneName,
    const std::string& value)
{
    auto sceneMap = PowerConfig::GetInstance().GetPowerSceneConfigMap();
    if (sceneMap.empty()) return HDF_ERR_NOT_SUPPORT;
    auto it = sceneMap.find(sceneName);
    if (it == sceneMap.end()) return HDF_FAILURE;
    // 打开 setPath 文件写入 value
}
```
