# drivers_peripheral_battery API场景用法

面向SDD需求开发的场景知识：**需求场景 → API组合 → 用法骨架 → 约束检查点**。每节回答"要做X需求，用哪些API、怎么组合、坑在哪"。本部件为HDI接口实现侧，场景聚焦"如何实现/扩展HDI接口"。

> 源码基线：`1fb34ef1367a321d7344b1ca8f1fbeb380964adc`。单API契约见 [API实体知识](drivers_peripheral_battery-Api.md)；新增API规范见 [api-conventions.md](api-conventions.md)。

## 场景：实现HDI电池信息查询接口供battery_manager调用

| 子维度 | 内容 |
|---|---|
| 需求描述 | battery_manager 服务通过HDI客户端调用 `IBatteryInterface` 的查询方法获取电池数据。设计时需确定：调用方为battery_manager（系统服务）、无额外权限要求（HDF鉴权）、查询为同步返回。 |
| 涉及API | [BatteryInterfaceImpl](drivers_peripheral_battery-Api.md).GetBatteryInfo / GetCapacity / GetVoltage / GetTemperature / GetHealthState / GetPluggedType / GetChargeState / GetPresent / GetTechnology / GetTotalEnergy / GetCurrentAverage / GetCurrentNow / GetRemainEnergy / GetChargeType / SetChargingLimit |
| 用法骨架 | 见下方代码块 |
| 约束检查点 | 1. `Init()` 必须成功执行（Provider路径初始化、Config解析、Thread启动）；2. sysfs power_supply节点存在且可读；3. 单个Parse*方法失败返回HDF_FAILURE但GetBatteryInfo会继续填充其他字段；4. `SetChargingLimit` 的currentPath/voltagePath来自BatteryConfig，需确认配置存在；5. GetChargeType依赖chargerConfig.chargeTypePath，路径为空时无法解析 |
| 常见错误 | 返回值全0 → 根因：sysfs节点路径未正确初始化或节点不存在 → 正确做法：检查 `InitPowerSupplySysfs()` 返回值与 sysfs power_supply 目录下实际节点；枚举值为UNKNOWN(0) → 根因：sysfs字符串与枚举转换表不匹配 → 正确做法：在 `HealthStateEnumConverter`、`ChargeStateEnumConverter` 中补充映射 |

```cpp
// 实现侧：BatteryInterfaceImpl 如何委托 PowerSupplyProvider 读取数据
// 文件：interfaces/hdi_service/src/battery_interface_impl.cpp

int32_t BatteryInterfaceImpl::Init()
{
    // 1. 创建数据源 Provider，初始化 sysfs 路径
    powerSupplyProvider_ = std::make_unique<PowerSupplyProvider>();
    powerSupplyProvider_->InitBatteryPath();
    powerSupplyProvider_->InitPowerSupplySysfs();

    // 2. 解析配置
    BatteryConfig::GetInstance().ParseConfig();

    // 3. 启动 uevent 监听线程
    loop_ = std::make_unique<BatteryThread>();
    loop_->StartThread(this);

    return HDF_SUCCESS;
}

// 查询方法：委托 Provider 读 sysfs，同步返回
int32_t BatteryInterfaceImpl::GetBatteryInfo(BatteryInfo& info)
{
    BatterydInfo batteryInfo = powerSupplyProvider_->GetBatteryInfo();
    info.capacity = batteryInfo.capacity_;
    info.voltage = batteryInfo.voltage_;
    // ... 逐字段映射 BatterydInfo → BatteryInfo
    return HDF_SUCCESS;
}
```

## 场景：注册回调接收uevent电池事件通知

| 子维度 | 内容 |
|---|---|
| 需求描述 | battery_manager 注册回调后，电池状态变化（uevent）时由HDI实现侧异步推送通知。设计时需确定：回调为异步推送（在BatteryThread线程触发）、单实例仅支持一个回调、Register返回值是"受理成功"非"已收到事件"。 |
| 涉及API | [BatteryInterfaceImpl](drivers_peripheral_battery-Api.md).Register / UnRegister；[PowerSupplyProvider](drivers_peripheral_battery-Api.md).ParseUeventToBatterydInfo / GetBatteryInfo |
| 用法骨架 | 见下方代码块 |
| 约束检查点 | 1. callback为nullptr时返回 `HDF_ERR_INVALID_PARAM`；2. 重复Register被忽略（`g_isHdiStart` 全局标志，仅首次生效）；3. DeathRecipient在客户端进程死亡时自动UnRegister；4. BatteryThread通过epoll监听uevent fd + timer fd，事件在BatteryThread线程回调；5. UnRegister前需确保callback非nullptr（否则RemoveBatteryDeathRecipient返回 `HDF_ERR_INVALID_PARAM`） |
| 常见错误 | 注册后收不到事件 → 根因：Init()中BatteryThread未成功启动（loop_为nullptr）或uevent socket打开失败 → 正确做法：检查 `OpenUeventSocket()` 返回值与内核netlink权限；重复注册不生效 → 根因：`g_isHdiStart` 已为true → 正确做法：先UnRegister再Register |

```cpp
// 实现侧：回调注册与uevent事件推送链路
// 文件：interfaces/hdi_service/src/battery_interface_impl.cpp

int32_t BatteryInterfaceImpl::Register(const sptr<IBatteryCallback>& callback)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (callback == nullptr) {
        return HDF_ERR_INVALID_PARAM;
    }
    if (!g_isHdiStart) {  // 仅首次注册生效
        batteryCallback_ = callback;
        loop_->InitCallback(batteryCallback_);
        g_deathRecipient = new BatteryDeathRecipient(this);
        AddBatteryDeathRecipient(batteryCallback_);
        g_isHdiStart = true;
    }
    return HDF_SUCCESS;
}

// BatteryThread 在 uevent 到达时调用：
// void BatteryThread::UpdateBatteryInfo(void* service, const std::string& powerUevent)
//   → PowerSupplyProvider::ParseUeventToBatterydInfo()
//   → IBatteryCallback::Update(info)  // 异步推送给注册方
```

## 场景：通过charge_scene配置扩展充电场景控制

| 子维度 | 内容 |
|---|---|
| 需求描述 | 厂商或上层服务需要按充电场景（如无线快充）动态设置/读取充电配置参数。设计时需确定：场景名由 `battery_config.json` 中 `charge_scene` 段定义、配置缺失返回 `HDF_ERR_NOT_SUPPORT`、Set/Get/IsSupported三个方法按sceneName路由到不同路径。 |
| 涉及API | [BatteryInterfaceImpl](drivers_peripheral_battery-Api.md).SetBatteryConfig / GetBatteryConfig / IsBatteryConfigSupported；[BatteryConfig](drivers_peripheral_battery-Api.md).GetChargeSceneConfigMap；[PowerSupplyProvider](drivers_peripheral_battery-Api.md).SetConfigByPath / GetConfigByPath / CheckPathExists |
| 用法骨架 | 见下方代码块 |
| 约束检查点 | 1. `chargeSceneConfigMap` 为空时返回 `HDF_ERR_NOT_SUPPORT`（配置文件中无charge_scene段）；2. sceneName未在配置中定义时返回 `HDF_ERR_NOT_SUPPORT`；3. `IsBatteryConfigSupported` 的type字段决定检查方式："dir"检查路径存在性，"file"读取文件值与expectValue比较，其他类型返回false；4. Set/Get路径来自配置的setPath/getPath，路径为空字符串时操作无意义；5. BatteryXCollie超时监控（默认行为由 `drivers_peripheral_battery_feature_hicollie` 控制） |
| 常见错误 | SetBatteryConfig返回 `HDF_ERR_NOT_SUPPORT` → 根因：`battery_config.json` 中charge_scene段为空或sceneName不匹配 → 正确做法：在配置文件中添加对应场景条目（含support/get/set路径）；IsBatteryConfigSupported总返回false → 根因：type字段未设为"dir"或"file"，或support路径不存在 → 正确做法：配置正确的type与support路径 |

```cpp
// battery_config.json 中 charge_scene 配置格式（可扩展）：
// {
//     "charge_scene": {
//         "wireless": {
//             "support": { "path": "/sys/...", "type": "dir", "expect_value": "" },
//             "get":     { "path": "/sys/..." },
//             "set":     { "path": "/sys/..." }
//         }
//     }
// }

// 实现侧：按 sceneName 路由到配置中的 get/set/support 路径
int32_t BatteryInterfaceImpl::SetBatteryConfig(const std::string& sceneName,
    const std::string& value)
{
    auto& batteryConfig = BatteryConfig::GetInstance();
    auto sceneMap = batteryConfig.GetChargeSceneConfigMap();
    if (sceneMap.empty()) {
        return HDF_ERR_NOT_SUPPORT;
    }
    auto it = sceneMap.find(sceneName);
    if (it != sceneMap.end()) {
        return powerSupplyProvider_->SetConfigByPath(it->second.setPath, value);
    }
    return HDF_ERR_NOT_SUPPORT;
}
```
