# drivers_peripheral_thermal API场景用法

面向SDD需求开发的场景知识：**需求场景 → API组合 → 用法骨架 → 约束检查点**。每节回答"要做X需求，用哪些API、怎么组合、坑在哪"。本部件为HDI接口实现侧，场景聚焦"如何实现/扩展HDI接口"。

> 源码基线：`1fb34ef1367a321d7344b1ca8f1fbeb380964adc`。单API契约见 [API实体知识](drivers_peripheral_thermal-Api.md)；新增API规范见 [api-conventions.md](api-conventions.md)。

## 场景：实现HDI温区数据查询接口供thermal_manager调用

| 子维度 | 内容 |
|---|---|
| 需求描述 | thermal_manager 服务通过HDI客户端调用 `IThermalInterface` 的查询方法获取温区温度数据。设计时需确定：调用方为thermal_manager（系统服务）、无额外权限要求（HDF鉴权）、GetThermalZoneInfo为同步返回（刷新后立即返回最新数据）。 |
| 涉及API | [ThermalInterfaceImpl](drivers_peripheral_thermal-Api.md).GetThermalZoneInfo / SetCpuFreq / SetGpuFreq / SetBatteryCurrent / IsolateCpu；[ThermalZoneManager](drivers_peripheral_thermal-Api.md).UpdateThermalZoneData / GetCallbackInfo；[ThermalDeviceMitigation](drivers_peripheral_thermal-Api.md).CpuRequest / GpuRequest / ChargerRequest / IsolateCpu |
| 用法骨架 | 见下方代码块 |
| 约束检查点 | 1. `Init()` 必须成功（XML解析、ZoneManager初始化、Simulation节点创建）；2. Set*方法的freq/current/num参数必须大于0，否则返回 `HDF_FAILURE`；3. GetThermalZoneInfo委托ZoneManager刷新数据后返回，数据可能为空（无配置温区时）；4. mitigation_为nullptr时Set*方法仍返回 `HDF_SUCCESS`（空操作）；5. 仿真模式（sim_tz=1）下读写仿真节点路径而非真实sysfs |
| 常见错误 | SetCpuFreq返回 `HDF_FAILURE` → 根因：freq为0或负数，或mitigation_->CpuRequest写sysfs失败 → 正确做法：检查参数有效性与cooling_device节点权限；GetThermalZoneInfo返回空数据 → 根因：XML配置中polling段为空或温区节点不存在 → 正确做法：检查thermal_hdi_config.xml的polling配置与 /sys/class/thermal/ 下实际节点 |

```cpp
// 实现侧：ThermalInterfaceImpl 如何委托各支撑类
// 文件：interfaces/hdi_service/src/thermal_interface_impl.cpp

int32_t ThermalInterfaceImpl::Init()
{
    // 1. 解析XML配置（优先config_policy，其次vendor路径）
    ret = ThermalHdfConfig::GetInstance().ThermalHDIConfigInit(path);
    if (ret != HDF_SUCCESS) return HDF_FAILURE;

    // 2. 创建支撑组件
    simulation_ = std::make_shared<ThermalSimulationNode>();
    thermalZoneMgr_ = std::make_shared<ThermalZoneManager>();
    mitigation_ = std::make_shared<ThermalDeviceMitigation>();
    hdfTimer_ = std::make_shared<ThermalHdfTimer>(simulation_, thermalZoneMgr_);

    // 3. 初始化仿真节点与温区数据
    simulation_->NodeInit();
    thermalZoneMgr_->Init();
    thermalZoneMgr_->CalculateMaxCd();
    thermalZoneMgr_->UpdateThermalZoneData();
    return HDF_SUCCESS;
}

// 查询方法：刷新温区数据后返回
int32_t ThermalInterfaceImpl::GetThermalZoneInfo(HdfThermalCallbackInfo& event)
{
    thermalZoneMgr_->UpdateThermalZoneData();
    event.info = thermalZoneMgr_->GetCallbackInfo().info;
    return HDF_SUCCESS;
}

// 降频方法：委托 mitigation
int32_t ThermalInterfaceImpl::SetCpuFreq(int32_t freq)
{
    if (freq <= 0) return HDF_FAILURE;
    return mitigation_->CpuRequest(freq);  // 写 sysfs cooling_device
}
```

## 场景：注册回调接收温区事件通知

| 子维度 | 内容 |
|---|---|
| 需求描述 | thermal_manager 注册回调后，温区温度变化时由HDI实现侧定时轮询并异步推送通知。设计时需确定：回调为异步推送（在ThermalHdfTimer线程触发）、单实例仅支持一个回调、Register返回值基于g_isHdiStart标志。 |
| 涉及API | [ThermalInterfaceImpl](drivers_peripheral_thermal-Api.md).Register / Unregister / RegisterFanCallback / UnregisterFanCallback；[ThermalZoneManager](drivers_peripheral_thermal-Api.md).SetThermalEventCb / SetFanEventCb / ReportThermalZoneData |
| 用法骨架 | 见下方代码块 |
| 约束检查点 | 1. callbackObj为nullptr时返回 `HDF_FAILURE`；2. thermalZoneMgr_为nullptr时返回 `HDF_FAILURE`；3. Register调用StartTimerThread，仅首次（g_isHdiStart为false时）初始化hdfTimer；4. Register返回值基于g_isHdiStart——若StartTimerThread成功则g_isHdiStart=true，返回 `HDF_SUCCESS`，否则返回 `HDF_FAILURE`；5. RegisterFanCallback与Register共用同一定时线程（StartTimerThread）；6. Unregister仅清除回调引用，不停止定时线程 |
| 常见错误 | Register返回 `HDF_FAILURE` → 根因：g_isHdiStart仍为false（StartTimerThread中hdfTimer_->Init()失败） → 正确做法：检查ThermalHdfTimer初始化与XML轮询配置；注册后收不到事件 → 根因：定时线程未启动或轮询间隔配置过大 → 正确做法：检查thermal_hdi_config.xml中polling的interval值 |

```cpp
// 实现侧：回调注册与定时轮询链路
// 文件：interfaces/hdi_service/src/thermal_interface_impl.cpp

int32_t ThermalInterfaceImpl::Register(const sptr<IThermalCallback>& callbackObj)
{
    if (thermalZoneMgr_ == nullptr || callbackObj == nullptr) {
        return HDF_FAILURE;
    }
    thermalZoneMgr_->SetThermalEventCb(callbackObj);  // 存储回调
    StartTimerThread();  // 启动定时轮询（仅首次初始化）
    return g_isHdiStart ? HDF_SUCCESS : HDF_FAILURE;
}

void ThermalInterfaceImpl::StartTimerThread()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!g_isHdiStart) {
        int32_t ret = hdfTimer_->Init();  // 初始化定时器线程
        if (ret != HDF_SUCCESS) return;
        g_isHdiStart = true;
    }
}

// ThermalHdfTimer 定时调用：
// thermalZoneMgr_->UpdateThermalZoneData()
// thermalZoneMgr_->ReportThermalZoneData(reportTime)
//   → IThermalCallback::OnThermalDataEvent(info)  // 异步推送
```

## 场景：通过thermal_hdi_config.xml配置温区轮询与降频策略

| 子维度 | 内容 |
|---|---|
| 需求描述 | 厂商需要定制温区轮询间隔、仿真节点路径、CPU隔离节点路径等热管理策略。设计时需确定：配置格式为XML（thermal_hdi_config.xml）、配置加载有优先级（config_policy > vendor路径）、配置影响轮询行为与降频路径。 |
| 涉及API | [ThermalHdfConfig](drivers_peripheral_thermal-Api.md).ThermalHDIConfigInit / GetPollingConfig / GetBaseConfig / GetIsolateCpuNodePath；[ThermalZoneManager](drivers_peripheral_thermal-Api.md).CalculateMaxCd / Init |
| 用法骨架 | 见下方代码块 |
| 约束检查点 | 1. XML路径优先级：config_policy路径（etc/thermal_config/thermal_hdi_config.xml）> vendor路径（/vendor/etc/thermal_config/thermal_hdi_config.xml）；2. config_policy需 `drivers_peripheral_thermal_feature_config_policy` 为true；3. polling节点分thermal与fan两组，每组含actual与sim两个子组，interval单位为毫秒；4. base节点中sim_tz=1启用仿真模式（读写仿真节点路径而非真实sysfs）；5. isolate节点配置CPU隔离的actual与sim路径；6. tracing节点配置DFx追踪的title与value路径 |
| 常见错误 | 配置加载失败 → 根因：XML路径不存在或格式错误 → 正确做法：检查 etc/thermal_config/thermal_hdi_config.xml 或 /vendor/etc/thermal_config/thermal_hdi_config.xml 存在性与XML合法性；轮询间隔不生效 → 根因：CalculateMaxCd计算的最大公约数与预期不符 → 正确做法：检查各polling组的interval值与公约数计算逻辑 |

```xml
<!-- thermal_hdi_config.xml 配置格式（可扩展） -->
<thermal version="0.01" product="lya">
    <base>
        <item tag="sim_tz" value="1"/>  <!-- 仿真模式开关 -->
    </base>
    <polling name="thermal">
        <group name="actual" interval="30000">  <!-- 真实温区，30s轮询 -->
            <thermal_zone type="soc-thermal"/>
            <thermal_zone type="gpu-thermal"/>
        </group>
        <group name="sim" interval="30000">  <!-- 仿真温区，30s轮询 -->
            <thermal_node type="soc" path="data/service/el0/thermal/sensor/soc/temp"/>
            <!-- ... 更多仿真节点 -->
        </group>
    </polling>
    <isolate>
        <group name="actual"><thermal_node type="soc"/></group>
        <group name="sim">
            <thermal_node type="soc" path="/data/service/el0/thermal/sensor/soc/isolate"/>
        </group>
    </isolate>
</thermal>
```
