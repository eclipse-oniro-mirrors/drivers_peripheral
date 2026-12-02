# drivers_peripheral_thermal API实体知识

按API组组织，每组一张五维表：**接口定义、语义与场景、规格与约束、知识关联、代码与符号**。路径相对仓根；本部件为HDI接口实现侧仓，HDI接口定义在跨仓 `drivers/interface/thermal/`。

> 源码基线：`1fb34ef1367a321d7344b1ca8f1fbeb380964adc`。API分组与总览见 [api-inventory.md](api-inventory.md)；本页聚焦"对外契约"——HDI接口实现侧的方法语义与实现支撑类。

## ThermalInterfaceImpl（HDI接口实现侧）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/hdi_service/include/thermal_interface_impl.h`（`libthermal_interface_service_1.1`） |
| 关键方法 | `SetCpuFreq(int32_t freq)` — 设置CPU频率限制；`SetGpuFreq(int32_t freq)` — 设置GPU频率限制；`SetBatteryCurrent(int32_t current)` — 设置充电电流限制；`GetThermalZoneInfo(HdfThermalCallbackInfo& event)` — 获取温区温度数据；`IsolateCpu(int32_t num)` — 隔离指定数量CPU核心；`Register(const sptr<IThermalCallback>&)` — 注册温度事件回调；`Unregister()` — 注销温度回调；`RegisterFanCallback(const sptr<IFanCallback>&)` — 注册风扇故障回调；`UnregisterFanCallback()` — 注销风扇回调 |
| 数据类型 | `HdfThermalCallbackInfo`（跨仓生成的 thermal_types.h，含 `ThermalZoneInfo` 列表）；`IThermalCallback`（跨仓回调接口，温区事件通知）；`IFanCallback`（跨仓回调接口，风扇故障检测）；`ThermalZoneInfo`（温区信息，含type/temp） |
| 获取方式 | HDF框架通过 `ThermalInterfaceImplGetInstance()`（`interfaces/hdi_service/src/thermal_interface_impl.cpp` 中 `extern "C"` 工厂函数）创建实例，构造函数自动调用 `Init()` |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 实现跨仓 `IThermalInterface` V1_1 的全部方法。`SetCpuFreq`/`SetGpuFreq`/`SetBatteryCurrent` 委托 `ThermalDeviceMitigation` 写sysfs限流节点，freq/current为0或负数返回 `HDF_FAILURE`；`GetThermalZoneInfo` 委托 `ThermalZoneManager` 刷新并返回温区数据，同步返回；`Register` 注册回调并启动定时轮询线程——返回值基于 `g_isHdiStart` 标志，首次注册成功后为true |
| 典型调用流程 | 构造 → Init() → 解析XML配置 → 创建SimulationNode/ZoneManager/Mitigation/Timer → 初始化温区数据。SetCpuFreq → 校验freq>0 → mitigation_->CpuRequest(freq) → 写sysfs节点。Register → 设置回调 → StartTimerThread → hdfTimer_->Init() 启动轮询 |
| 前置条件 | `Init()` 成功（XML配置解析成功、ThermalZoneManager初始化完成）；温区sysfs节点存在（/sys/class/thermal/thermal_zone*）；仿真节点路径存在（当 sim_tz=1 时） |
| 后置状态 | Set*方法写sysfs后限流/隔离立即生效；Register后定时轮询线程运行，温区事件异步推送给回调方；Unregister停止回调但不停止定时线程 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无ohos.permission声明；HDI调用经HDF框架鉴权，消费方为系统服务thermal_manager；sysfs节点需HDF进程有读写权限 |
| 错误码 | `HDF_SUCCESS`(0)成功；`HDF_FAILURE`(-1)通用失败（freq/current/num为0或负数、mitigation为nullptr、回调对象为nullptr、g_isHdiStart为false）；`HDF_ERR_NOT_SUPPORT`(-7)待核实（IDL声明但不排除场景不支持）。错误码定义在 `hdf_base.h` |
| 线程与并发 | `mutex_` 保护StartTimerThread；ThermalHdfTimer为独立轮询线程，回调在该线程触发；mitigation_内部有mutex保护 |
| 容量与配额 | 单实例单回调（thermalCb_为单值，Register覆盖前一个）；单实例单风扇回调（fanCb_为单值） |
| 稳定性等级 | HDI版本化：实现 `IThermalInterface` V1_1，接口签名由跨仓IDL冻结。详见 [api-conventions.md](api-conventions.md) |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | 跨仓 `drivers/interface/thermal/v1_1/` 生成stub与接口头（`libthermal_stub_1.1`）；HDF框架（`hdf_core`）提供驱动注册与IPC分发；libxml2解析XML配置 |
| 下游影响 | thermal_manager 服务通过HDI客户端调用本实现获取温区数据与执行降频限流；温区事件经回调通知thermal_manager触发策略执行 |
| 平级关联 | `ThermalZoneManager` 为温区数据支撑；`ThermalDeviceMitigation` 为降频限流支撑；`ThermalHdfConfig` 为配置解析支撑 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/hdi_service/include/thermal_interface_impl.h` |
| 实现入口 | `interfaces/hdi_service/src/thermal_interface_impl.cpp`（`ThermalInterfaceImplGetInstance` 工厂函数 + 全部方法实现） |
| IPC接口码/协议 | HDI Stub由跨仓生成的 `thermal_interface_stub.h`（`drivers_interface_thermal:libthermal_stub_1.1`）提供；驱动入口 `interfaces/hdi_service/src/thermal_interface_driver.cpp`（moduleName为 `thermal_interface_service`） |
| 测试参考 | `test/unittest/hdf_thermal_hdi_test.cpp`（接口测试）、`test/fuzztest/thermalhdistub_fuzzer/`（Fuzz测试） |

## ThermalZoneManager（温区数据管理）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/hdi_service/include/thermal_zone_manager.h`（`libthermal_interface_service_1.1`） |
| 关键方法 | `Init()` — 初始化温区sysfs路径；`UpdateThermalZoneData()` — 刷新温区温度数据；`CalculateMaxCd()` — 计算轮询间隔最大公约数；`ReportThermalZoneData(int32_t reportTime)` — 上报温区数据到回调；`GetCallbackInfo()` — 获取回调信息（HdfThermalCallbackInfo）；`SetThermalEventCb(const sptr<IThermalCallback>&)` — 设置温度回调；`SetFanEventCb(const sptr<IFanCallback>&)` — 设置风扇回调；`DumpPollingInfo()` — dump轮询配置信息 |
| 数据类型 | `ThermalZoneSysfsPathInfo`（温区sysfs路径信息，含name/temperturePath/typePath/fd）；`ThermalZoneInfo`（跨仓类型，含type/temp）；`HdfThermalCallbackInfo`（跨仓类型，含info列表）；`PollingMap`（map<string, GroupMap>，轮询配置） |
| 获取方式 | 由 `ThermalInterfaceImpl::Init()` 通过 `std::make_shared` 创建，作为 `thermalZoneMgr_` 静态指针持有 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 管理温区sysfs节点的读取、轮询间隔计算与回调通知。`UpdateThermalZoneData` 读取所有配置的温区节点温度；`ReportThermalZoneData` 将温度数据通过IThermalCallback推送给thermal_manager；`CalculateMaxCd` 计算各轮询组间隔的最大公约数作为定时器基础间隔 |
| 典型调用流程 | Init → InitThermalZoneSysfs() 遍历 /sys/class/thermal/thermal_zone* → 匹配配置中的type → 记录path/fd。UpdateThermalZoneData → 遍历PollingMap → 读各温区temp节点 → 更新tzInfoList_。ReportThermalZoneData → 组装HdfThermalCallbackInfo → thermalCb_->OnThermalDataEvent(info) |
| 前置条件 | XML配置已解析（PollingMap非空）；温区sysfs节点存在；Init()已执行 |
| 后置状态 | 读取操作无副作用；回调通知触发thermal_manager策略执行 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无（sysfs节点由内核权限控制） |
| 错误码 | `HDF_SUCCESS` 成功；`HDF_FAILURE` 读取失败 |
| 线程与并发 | `mutex_` 保护数据访问；ThermalHdfTimer线程定时调用UpdateThermalZoneData/ReportThermalZoneData |
| 容量与配额 | 轮询间隔由XML配置的interval属性决定（如30000ms）；最大公约数作为基础定时器间隔 |
| 稳定性等级 | 自由演进：本部件内部实现支撑类 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | Linux内核thermal子系统（/sys/class/thermal/thermal_zone*）；`ThermalHdfConfig` 提供PollingMap配置 |
| 下游影响 | 为 `ThermalInterfaceImpl::GetThermalZoneInfo` 提供数据；定时推送温区事件给thermal_manager |
| 平级关联 | `ThermalHdfTimer`（`interfaces/hdi_service/include/thermal_hdf_timer.h`）驱动定时轮询；`ThermalSimulationNode`（`interfaces/hdi_service/include/thermal_simulation_node.h`）提供仿真温区节点 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/hdi_service/include/thermal_zone_manager.h` |
| 实现入口 | `interfaces/hdi_service/src/thermal_zone_manager.cpp` |
| IPC接口码/协议 | 无（纯进程内调用） |
| 测试参考 | `test/unittest/hdf_thermal_hdi_test.cpp`（含温区管理测试） |

## ThermalDeviceMitigation（降频限流与CPU隔离）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/hdi_service/include/thermal_device_mitigation.h`（`libthermal_interface_service_1.1`） |
| 关键方法 | `CpuRequest(uint32_t freq)` — CPU降频请求；`GpuRequest(uint32_t freq)` — GPU降频请求；`ChargerRequest(uint32_t current)` — 充电限流请求；`IsolateCpu(int32_t num)` — CPU核心隔离；`ExecuteCpuRequest(uint32_t freq, const std::string& path)` — 执行CPU降频写sysfs；`ExecuteChargerRequest(uint32_t current, const std::string& path)` — 执行充电限流写sysfs；`SetFlag(bool flag)` — 设置仿真标志 |
| 数据类型 | 无对外类型（内部使用 `bool flag_`、`std::mutex mutex_`） |
| 获取方式 | 由 `ThermalInterfaceImpl::Init()` 通过 `std::make_shared` 创建，作为 `mitigation_` 静态指针持有 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 执行热缓解动作：CPU/GPU降频、充电限流、CPU核心隔离。`CpuRequest`/`GpuRequest`/`ChargerRequest` 写sysfs cooling_device节点限制频率/电流；`IsolateCpu` 写isolate节点隔离CPU核心。仿真模式下（flag_=true）写仿真节点路径 |
| 典型调用流程 | SetCpuFreq(freq) → CpuRequest(freq) → ExecuteCpuRequest(freq, path) → WriteSysfsFile(path, freq)。IsolateCpu(num) → mitigation_->IsolateCpu(num) → 读isolate配置路径 → WriteSysfsFile |
| 前置条件 | sysfs cooling_device节点存在或仿真节点路径已创建；`flag_` 已通过SetFlag设置（仿真模式标志） |
| 后置状态 | 写sysfs后降频/限流/隔离立即生效于硬件 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无（sysfs节点由内核权限控制） |
| 错误码 | `HDF_SUCCESS` 成功；`HDF_FAILURE` 写入失败 |
| 线程与并发 | `mutex_` 保护全部操作 |
| 容量与配额 | 无硬性配额 |
| 稳定性等级 | 自由演进：本部件内部实现支撑类 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | Linux内核cooling_device子系统；`ThermalHdfConfig` 提供isolate节点路径配置 |
| 下游影响 | 降频/限流/隔离改变硬件运行状态，影响系统性能与温度 |
| 平级关联 | `ThermalSimulationNode` 提供仿真节点路径（仿真模式下替代真实sysfs） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/hdi_service/include/thermal_device_mitigation.h` |
| 实现入口 | `interfaces/hdi_service/src/thermal_device_mitigation.cpp` |
| IPC接口码/协议 | 无（纯进程内调用） |
| 测试参考 | `test/unittest/hdf_thermal_hdi_test.cpp`（含降频限流测试） |

## ThermalHdfConfig与thermal_hdi_config.xml（配置声明）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/hdi_service/include/thermal_hdf_config.h`（`libthermal_interface_service_1.1`）；配置文件 `interfaces/hdi_service/profile/thermal_hdi_config.xml` |
| 关键方法 | `ThermalHdfConfig::GetInstance()` — 单例获取；`ThermalHDIConfigInit(const std::string& path)` — 解析XML配置；`GetPollingConfig()` — 获取轮询配置（PollingMap）；`GetBaseConfig()` — 获取base配置（sim_tz标志等）；`GetIsolateCpuNodePath(bool isSim, const std::string& type, std::string& path)` — 获取CPU隔离节点路径；`GetTracingInfo()` — 获取tracing配置 |
| 数据类型 | `XMLThermal`（version/product）；`DfxTraceInfo`（title/valuePath）；`XmlTraceConfig`（outPath）；`PollingMap`（map<string, map<string, shared_ptr<SensorInfoConfig>>>）；`IsolateInfoMap`；`BaseInfoConfig`（`interfaces/hdi_service/include/base_info_config.h`）；`SensorInfoConfig`（`interfaces/hdi_service/include/sensor_info_config.h`）；`IsolateInfoConfig`（`interfaces/hdi_service/include/isolate_info_config.h`） |
| 获取方式 | `ThermalHdfConfig::GetInstance()` 单例，在 `ThermalInterfaceImpl::Init()` 中调用 `ThermalHDIConfigInit(path)` |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 解析 `thermal_hdi_config.xml` XML配置文件，为ThermalInterfaceImpl提供轮询配置、base配置、isolate配置、tracing配置。XML包含5个顶级节：base（仿真标志）、polling（温区轮询配置，分thermal与fan两组）、tracing（DFx追踪节点）、isolate（CPU隔离节点配置）。配置加载优先级：config_policy路径 > /vendor/etc/thermal_config/thermal_hdi_config.xml |
| 典型调用流程 | Init() → 若config_policy启用则GetOneCfgFile查找 → 否则直接读vendor路径 → ThermalHDIConfigInit(path) → libxml2解析XML → ParseBaseNode/ParsePollingNode/ParseTracingNode/ParseIsolateNode → 填充pollingMap_/baseConfig_/isolateInfoMap_/traceInfo_ |
| 前置条件 | `thermal_hdi_config.xml` 存在且为合法XML；libxml2库可用 |
| 后置状态 | 配置解析后常驻内存（单例），进程生命周期内不重新加载 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无 |
| 错误码 | `ThermalHDIConfigInit` 返回 `HDF_SUCCESS` 或 `HDF_FAILURE`（解析失败） |
| 线程与并发 | 单例创建无锁保护（C++局部静态线程安全）；解析后只读访问 |
| 容量与配额 | 无硬性配额 |
| 稳定性等级 | 自由演进：XML结构与内部解析类可随版本变更；XML字段可扩展，但已用节点名（base/polling/tracing/isolate及其子节点）应保持向后兼容以适配厂商配置覆盖 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | libxml2库；配置文件由 `interfaces/hdi_service/profile/BUILD.gn` 安装到chipset镜像（`thermal_hdf_config` 目标） |
| 下游影响 | `ThermalZoneManager` 的轮询配置依赖本配置；`ThermalDeviceMitigation` 的isolate节点路径依赖本配置；`ThermalSimulationNode` 的仿真标志依赖base配置的sim_tz |
| 平级关联 | `thermal.gni` 中的 `drivers_peripheral_thermal_feature_config_policy` 控制是否启用config_policy部件（启用后可从配置策略路径加载覆盖配置）；`etc/thermal.para` 提供日志系统参数（persist.thermal.log.enable/interval/width） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/hdi_service/include/thermal_hdf_config.h` |
| 实现入口 | `interfaces/hdi_service/src/thermal_hdf_config.cpp` |
| 配置文件 | `interfaces/hdi_service/profile/thermal_hdi_config.xml` |
| IPC接口码/协议 | 无（纯进程内调用） |
| 测试参考 | `test/unittest/hdf_thermal_hdi_test.cpp`（含配置相关测试） |
