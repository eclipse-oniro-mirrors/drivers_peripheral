# drivers_peripheral_thermal 实体清单

> 每个实体按"职责 → 代码位置 → 数据结构 → 接口 → 协作关系"展开，行号基于当前主干（git hash 7970145eb4e6ecba8d8fd65ef7bda19f97239c50）。总览见 [architecture.md](architecture.md)；跨实体运行机制见 [thermal-Technology.md](thermal-Technology.md)；术语见 [glossary.md](glossary.md)。

## 实体一：ThermalInterfaceImpl（HDI 接口实现）

### 职责与能力
HDI 接口的实现主体，继承 `IThermalInterface`（`class ThermalInterfaceImpl : public IThermalInterface`，thermal_interface_impl.h:26）。负责 9 个 HDI 方法的落地：温度回调注册/注销、风扇回调注册/注销、温度主动拉取、CPU 限频、GPU 限频、充电限流、CPU 核隔离；并在构造时 `Init()` 编排全部子组件的创建与初始化（thermal_interface_impl.cpp:53-56、:58-115）。通过 `extern "C"` 工厂函数 `ThermalInterfaceImplGetInstance` 暴露给 HDF 框架（thermal_interface_impl.cpp:48-51）。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/include/thermal_interface_impl.h | 类声明（:26-53），9 个 override 方法 + Init/StartTimerThread 私有方法 + mutex_ |
| interfaces/hdi_service/src/thermal_interface_impl.cpp | 构造+Init（:53-115）、9 方法实现（:117-232）、StartTimerThread（:234-250）、工厂函数（:48-51）、全局组件声明（:41-46） |

### 数据结构
全局静态组件（thermal_interface_impl.cpp:39-46）：
- `g_isHdiStart`（bool，:39）：定时器线程启动标志，防重入。
- `theramalCb_`（sptr<IThermalCallback>，:41）：全局温度回调缓存（注意拼写，实际未使用，回调经 ThermalZoneManager 管理）。
- `callbackInfo_`（shared_ptr<HdfThermalCallbackInfo>，:42）：全局温度缓存（实际未使用）。
- `hdfTimer_`（shared_ptr<ThermalHdfTimer>，:43）：轮询定时器。
- `simulation_`（shared_ptr<ThermalSimulationNode>，:44）：模拟节点管理器。
- `mitigation_`（shared_ptr<ThermalDeviceMitigation>，:45）：缓解动作执行器。
- `thermalZoneMgr_`（shared_ptr<ThermalZoneManager>，:46）：温区管理器。

成员：`std::mutex mutex_`（thermal_interface_impl.h:52），仅保护 StartTimerThread。

XML 路径常量（thermal_interface_impl.cpp:37-38）：`HDI_XML_PATH = "etc/thermal_config/thermal_hdi_config.xml"`、`VENDOR_HDI_XML_PATH = "/vendor/etc/thermal_config/thermal_hdi_config.xml"`。

### 接口清单
| 方法 | 行号 | 功能 |
|---|---|---|
| `SetCpuFreq(int32_t freq)` | :31/117-131 | freq≤0 拒绝 → mitigation_->CpuRequest(freq) |
| `SetGpuFreq(int32_t freq)` | :33/133-147 | freq≤0 拒绝 → mitigation_->GpuRequest(freq) |
| `SetBatteryCurrent(int32_t current)` | :35/149-163 | current≤0 拒绝 → mitigation_->ChargerRequest(current) |
| `GetThermalZoneInfo(HdfThermalCallbackInfo& event)` | :37/165-172 | thermalZoneMgr_->UpdateThermalZoneData() → GetCallbackInfo() → event.info |
| `IsolateCpu(int32_t num)` | :39/174-188 | num≤0 拒绝 → mitigation_->IsolateCpu(num) |
| `Register(const sptr<IThermalCallback>&)` | :41/190-200 | SetThermalEventCb + StartTimerThread → g_isHdiStart ? SUCCESS : FAILURE |
| `Unregister()` | :43/202-210 | DelThermalEventCb |
| `RegisterFanCallback(const sptr<IFanCallback>&)` | :45/212-222 | SetFanEventCb + StartTimerThread |
| `UnregisterFanCallback()` | :47/224-232 | DelFanEventCb |
| `Init()` | :51/58-115 | 配置解析（三级兜底）→ 创建 4 组件 → NodeInit → ZoneMgr Init/CalculateMaxCd/Update → DumpPollingInfo → mitigation SetFlag |
| `StartTimerThread()` | :50/234-250 | mutex 保护，g_isHdiStart 防重入，hdfTimer_->Init() |

### 协作关系
被 `ThermalInterfaceImplGetInstance` 工厂创建（:48-51），被 HDF 驱动入口通过 `IThermalInterface::Get(true)` 获取（thermal_interface_driver.cpp:74）；`Init()` 编排 ThermalHdfConfig（配置解析）、ThermalSimulationNode（节点创建）、ThermalZoneManager（温区初始化）、ThermalHdfTimer（定时器+模拟标志）、ThermalDeviceMitigation（限频标志设置）。温度采集与上报机制见 [thermal-Technology.md](thermal-Technology.md) 机制一；缓解动作执行机制见机制二。

## 实体二：ThermalInterfaceDriver（HDF 驱动入口）

### 职责与能力
HDF 驱动入口，向 HDF 框架注册 `moduleName = "thermal_interface_service"` 的驱动（thermal_interface_driver.cpp:105-111）。负责将 HDI 实现实例包装为 HDF `IDeviceIoService`，建立 Sbuf↔Parcel 桥接的 IPC 分发通道。三个回调：Bind（创建 host + 获取 stub）、Init（空实现）、Release（释放 host）。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/src/thermal_interface_driver.cpp | 全文（:1-119），HdfThermalInterfaceHost 结构（:27-30）、Dispatch（:33-52）、Bind（:60-91）、Init（:54-58）、Release（:93-103）、驱动入口（:105-116） |

### 数据结构
`HdfThermalInterfaceHost`（thermal_interface_driver.cpp:27-30）：
- `struct IDeviceIoService ioService`：HDF 服务接口（Dispatch/Open/Release 三个函数指针）。
- `OHOS::sptr<OHOS::IRemoteObject> stub`：IPC stub 对象。

全局：`g_thermalinterfaceDriverEntry`（:105-111），moduleVersion=1，moduleName="thermal_interface_service"。

### 接口清单
| 方法 | 行号 | 功能 |
|---|---|---|
| `ThermalInterfaceDriverDispatch` | :33-52 | CONTAINER_OF 取 host → SbufToParcel 转换 → stub->SendRequest(cmdId, ...) |
| `HdfThermalInterfaceDriverInit` | :54-58 | 空实现，仅日志 |
| `HdfThermalInterfaceDriverBind` | :60-91 | new HdfThermalInterfaceHost → 设 Dispatch/Open/Release → IThermalInterface::Get(true) → ObjectCollector::GetOrNewObject → deviceObject->service |
| `HdfThermalInterfaceDriverRelease` | :93-103 | CONTAINER_OF 取 host → delete |
| `HDF_INIT(g_thermalinterfaceDriverEntry)` | :116 | 宏注册驱动入口 |

### 协作关系
`Bind` 中 `IThermalInterface::Get(true)` 触发 `ThermalInterfaceImplGetInstance` 工厂（thermal_interface_driver.cpp:74 → thermal_interface_impl.cpp:48-51），`ObjectCollector::GetOrNewObject` 将实现包装为 stub（:81-82）；Dispatch 把 HDF Sbuf 转为 MessageParcel 后委托 stub 的 `SendRequest`（:51），stub 根据 cmdId 分发到 `ThermalInterfaceImpl` 的对应方法。注册机制展开见 [thermal-Technology.md](thermal-Technology.md) 机制六。

## 实体三：ThermalZoneManager（温区管理核心）

### 职责与能力
温度采集与上报的核心引擎。负责三件事：(1) 扫描 sysfs 枚举所有 thermal_zone（type→序号映射）；(2) 按 XML polling 配置组织采集组，计算各 group 的上报倍数（multiple_）与全局 GCD（maxCd_）；(3) 按 reportTime 周期性采集温度并通过 IThermalCallback/IFanCallback 分发上报。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/include/thermal_zone_manager.h | 类声明（:46-136），两个 sysfs 结构体（:32-44），全部公有方法（:51-116） |
| interfaces/hdi_service/src/thermal_zone_manager.cpp | Init（:48-53）、InitThermalZoneSysfs（:55-71）、UpdateDataType（:73-86）、UpdateThermalZoneInfo（:88-113）、UpdateThermalZoneData（:115-129）、CalculateMaxCd（:131-162）、GetIntervalCommonDivisor（:164-176）、CollectCallbackInfo（:178-196）、ReportThermalZoneData（:198-213）、CallbackOnEvent（:215-228）、GetCallbackInfo（:230-250）、DumpPollingInfo（:252-273） |

### 数据结构
常量（thermal_zone_manager.cpp:41-45）：
- `THERMAL_ZONE_TEMP_PATH = "/sys/class/thermal/thermal_zone%d/temp"`（:41）
- `THERMAL_ZONE_TYPE_PATH = "/sys/class/thermal/thermal_zone%d/type"`（:42）
- `MAX_THERMAL_ZONE_NUM = 200`（:43）

成员（thermal_zone_manager.h:126-135）：
- `tzSysPathInfo_`（ThermalZoneSysfsPathInfo）：单温区路径（未充分使用）。
- `lTzSysPathInfo_`（list<ThermalZoneSysfsPathInfo>）：多温区路径列表。
- `tzInfoList_`（vector<ThermalZoneInfo>）：温度信息列表。
- `pollingMap_`（ThermalHdfConfig::PollingMap）：从配置获取的轮询配置。
- `thermalCb_`（sptr<IThermalCallback>，:130）：温度回调。
- `fanCb_`（sptr<IFanCallback>，:131）：风扇回调。
- `maxCd_`（int32_t，:132）：GCD 轮询粒度。
- `maxReportTime_`（int32_t，:133）：最大上报次数。
- `tznMap_`（map<string, int32_t>，:134）：type→thermal_zone 序号映射。
- `mutex_`（:135）：保护 pollingMap_ 多线程访问。

### 接口清单
| 方法 | 行号(.h) | 行号(.cpp) | 功能 |
|---|---|---|---|
| `Init()` | :111 | :48-53 | 加锁 → InitThermalZoneSysfs → GetPollingConfig |
| `UpdateThermalZoneData()` | :112 | :115-129 | 加锁遍历 pollingMap_ 调 UpdateThermalZoneInfo → CalculateMaxCd |
| `CalculateMaxCd()` | :113 | :131-162 | 收集所有 interval → GCD → 设 multiple_ → maxReportTime_ |
| `ReportThermalZoneData(int32_t)` | :114 | :198-213 | 加锁遍历 pollingMap_ → CollectCallbackInfo → CallbackOnEvent |
| `GetCallbackInfo()` | :115 | :230-250 | 同步采集所有非 fan 组温度返回 |
| `DumpPollingInfo()` | :116 | :252-273 | 遍历输出 polling/group/zone/node/data 信息 |
| `SetThermalEventCb/GetThermalEventCb/DelThermalEventCb` | :71-84 | — | inline 回调管理 |
| `SetFanEventCb/GetFanEventCb/DelFanEventCb` | :86-99 | — | inline 回调管理 |
| `GetMaxReportTime/GetMaxCd` | :101-109 | — | inline getter |

### 协作关系
由 `ThermalInterfaceImpl::Init()` 创建（thermal_interface_impl.cpp:87-89）并调用 `Init()`/`CalculateMaxCd()`/`UpdateThermalZoneData()`/`DumpPollingInfo()`（:105-112）；`Register` 时注入回调（:196）；`ThermalHdfTimer` 每周期调 `ReportThermalZoneData(reportTime_)`（thermal_hdf_timer.cpp:137）；`GetThermalZoneInfo` 时调 `UpdateThermalZoneData()` + `GetCallbackInfo()`（thermal_interface_impl.cpp:167-169）。温度采集机制见 [thermal-Technology.md](thermal-Technology.md) 机制一；轮询调度机制见机制四。

## 实体四：ThermalHdfConfig（配置解析单例）

### 职责与能力
XML 配置解析的唯一入口（单例，`ThermalHdfConfig::GetInstance()`，thermal_hdf_config.h:57）。解析 `thermal_hdi_config.xml` 的四段（base/polling/tracing/isolate），产出内存模型：BaseInfoConfig、PollingMap（GroupMap→SensorInfoConfig）、traceInfo_（DfxTraceInfo 列表）、IsolateInfoMap。提供隔离节点路径查询接口。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/include/thermal_hdf_config.h | 类声明（:49-98），XMLThermal/DfxTraceInfo/XmlTraceConfig 结构体（:35-47），类型别名（:51-52、:87） |
| interfaces/hdi_service/src/thermal_hdf_config.cpp | GetInstance（:32-36）、ThermalHDIConfigInit（:38-44）、ParseThermalHdiXMLConfig（:46-93）、ParseBaseNode（:95-119）、GetXmlNodeName（:121-132）、ParsePollingNode（:134-181）、ParsePollingSubNode（:183-198）、ParseTracingNode（:200-211）、ParseTracingSubNode（:213-248）、GetThermalZoneNodeInfo（:250-264）、ParseIsolateNode（:266-293）、ParseIsolateSubNode（:295-310）、GetIsolateCpuNodePath（:312-334） |

### 数据结构
成员（thermal_hdf_config.h:92-97）：
- `baseConfig_`（shared_ptr<BaseInfoConfig>，:92）
- `pollingMap_`（PollingMap，:93）
- `thermal_`（XMLThermal，:94）：{version, product}
- `traceConfig_`（XmlTraceConfig，:95）：{outPath}
- `traceInfo_`（vector<DfxTraceInfo>，:96）
- `isolateInfoMap_`（IsolateInfoMap，:97）

常量：`DEFAULT_POLLING_INTERVAL = 30000`（thermal_hdf_config.cpp:29），interval 属性缺失时的默认值。

### 接口清单
| 方法 | 行号(.h) | 行号(.cpp) | 功能 |
|---|---|---|---|
| `GetInstance()` | :57 | :32-36 | 静态局部变量单例 |
| `ThermalHDIConfigInit(path)` | :59 | :38-44 | 创建 baseConfig_ → ParseThermalHdiXMLConfig |
| `ParseThermalHdiXMLConfig(path)` | :60 | :46-93 | xmlReadFile → 取根节点 version/product → 遍历子节点分发 |
| `ParseBaseNode(node)` | :61 | :95-119 | 解析 base 段 item → BaseItem → SetBase |
| `ParsePollingNode(node)` | :62 | :134-181 | 解析 polling 段 → group name/interval → SensorInfoConfig → GroupMap |
| `ParsePollingSubNode(node, tn)` | :63 | :183-198 | 解析 thermal_node → {type, path} |
| `ParseTracingNode(node)` | :64 | :200-211 | 设 outPath → 遍历子节点 |
| `ParseTracingSubNode(node)` | :65 | :213-248 | 解析 title(name/path) + value(path) → DfxTraceInfo |
| `ParseConfigInfo(cur, tzList, tnList)` | :66-67 | — | 通用子节点解析（声明存在） |
| `GetXmlNodeName(node, default)` | :68 | :121-132 | 取 name 属性，缺失返回 default |
| `GetThermalZoneNodeInfo(tz, node)` | :69 | :250-264 | 取 type + replace 属性 |
| `ParseIsolateNode(node)` | :88 | :266-293 | 解析 isolate 段 → group name → IsolateInfoConfig |
| `ParseIsolateSubNode(node, tn)` | :89 | :295-310 | 解析 thermal_node → {type, path} |
| `GetIsolateCpuNodePath(isSim, type, path)` | :90 | :312-334 | groupName = isSim?"sim":"actual" → 查 IsolateInfoMap → 匹配 type → path |
| `GetBaseConfig/GetTracingInfo/GetXmlTraceConfig/GetPollingConfig` | :70-85 | — | inline getter |

### 协作关系
`ThermalInterfaceImpl::Init()` 首先调用 `ThermalHDIConfigInit`（thermal_interface_impl.cpp:66/76），配置成功后才创建其余组件；`ThermalZoneManager::Init()` 调 `GetPollingConfig()`（thermal_zone_manager.cpp:52）；`ThermalHdfTimer::SetSimluationFlag()` 调 `GetBaseConfig()->GetBaseItem()`（thermal_hdf_timer.cpp:59）；`ThermalDeviceMitigation::IsolateCpu()` 调 `GetIsolateCpuNodePath()`（thermal_device_mitigation.cpp:256）；`ThermalDfx::Init()` 调 `GetXmlTraceConfig()`（thermal_dfx.cpp:576）和 `GetTracingInfo()`（thermal_dfx.cpp:383、:405）。XML 加载机制见 [thermal-Technology.md](thermal-Technology.md) 机制三。

## 实体五：ThermalDeviceMitigation（缓解动作执行器）

### 职责与能力
温控缓解动作的执行器，负责将上层下发的限频/限流/隔离值写入 sysfs 节点。支持 CPU 限频（CpuRequest）、GPU 限频（GpuRequest）、充电限流（ChargerRequest，同时写实际+模拟节点）、电池电流（BatteryCurrentRequest）、电池电压（BatteryVoltageRequest）、CPU 核隔离（IsolateCpu）。所有写操作经 fdsan 标签保护，经 mutex 串行化。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/include/thermal_device_mitigation.h | 类声明（:26-46），全部公有方法 |
| interfaces/hdi_service/src/thermal_device_mitigation.cpp | 全文（:1-285），常量（:30-46）、WriteSysfsFd（:47-59）、OpenSysfsFile（:61-76）、WriteSysfsFile（:78-90）、SetFlag（:92-96）、ExecuteCpuRequest（:98-121）、CpuRequest（:123-130）、ChargerRequest（:132-143）、GpuRequest（:145-168）、ExecuteChargerRequest（:170-196）、BatteryCurrentRequest（:198-221）、BatteryVoltageRequest（:223-246）、IsolateCpu（:248-281） |

### 数据结构
常量路径（thermal_device_mitigation.cpp:40-44）：
- `SIM_CPU_FREQ_PATH = "/data/service/el0/thermal/cooling/cpu/freq"`（:40）
- `GPU_FREQ_PATH = "/data/service/el0/thermal/cooling/gpu/freq"`（:41）
- `SIM_BATTERY_CURRENT_PATH = "/data/service/el0/thermal/cooling/battery/current"`（:42）
- `BATTERY_VOLTAGE_PATH = "/data/service/el0/thermal/cooling/battery/voltage"`（:43）
- `ACTUAL_BATTERY_CURRENT_PATH = "/sys/class/power_supply/battery/input_current_limited"`（:44）

成员：`flag_`（bool，thermal_device_mitigation.h:44，模拟模式标志）、`mutex_`（:45，写操作串行锁）。

宏：`DRIVERS_PERIPHERAL_THERMAL_FDSAN_TAG = 0XD002943`（:30）、`MAX_PATH = 256`（:38）、`MAX_BUF_PATH = 256`（:39）。

### 接口清单
| 方法 | 行号(.h) | 行号(.cpp) | 功能 |
|---|---|---|---|
| `ExecuteCpuRequest(freq, path)` | :30 | :98-121 | access 检查 → snprintf → WriteSysfsFile |
| `CpuRequest(freq)` | :31 | :123-130 | ExecuteCpuRequest(freq, SIM_CPU_FREQ_PATH) |
| `GpuRequest(freq)` | :32 | :145-168 | snprintf → WriteSysfsFile(GPU_FREQ_PATH) |
| `IsolateCpu(num)` | :33 | :248-281 | GetIsolateCpuNodePath → snprintf → WriteSysfsFile |
| `ChargerRequest(current)` | :35 | :132-143 | ExecuteChargerRequest(ACTUAL) + ExecuteChargerRequest(SIM) |
| `ExecuteChargerRequest(current, path)` | :36 | :170-196 | access → snprintf → WriteSysfsFile |
| `BatteryCurrentRequest(current)` | :37 | :198-221 | WriteSysfsFile(SIM_BATTERY_CURRENT_PATH) |
| `BatteryVoltageRequest(voltage)` | :38 | :223-246 | WriteSysfsFile(BATTERY_VOLTAGE_PATH) |
| `WriteSysfsFd(fd, buf, size)` | :39 | :47-59 | 循环 write 直到写完 |
| `OpenSysfsFile(path, flags)` | :40 | :61-76 | open + fdsan_exchange_owner_tag |
| `WriteSysfsFile(path, buf, size)` | :41 | :78-90 | 先 truncate → OpenSysfsFile → WriteSysfsFd → fdsan_close |
| `SetFlag(flag)` | :42 | :92-96 | flag_ = flag |

### 协作关系
由 `ThermalInterfaceImpl::Init()` 创建（thermal_interface_impl.cpp:91-93），`SetFlag(simulation_flag)` 注入模拟模式（:113）；被 `SetCpuFreq`/`SetGpuFreq`/`SetBatteryCurrent`/`IsolateCpu` 调用（:124、:140、:156、:181）；`IsolateCpu` 依赖 `ThermalHdfConfig::GetIsolateCpuNodePath()` 查询路径（thermal_device_mitigation.cpp:256）。缓解动作执行机制见 [thermal-Technology.md](thermal-Technology.md) 机制二。

## 实体六：ThermalHdfTimer（轮询定时器调度器）

### 职责与能力
温度采集与 DFX 的节拍调度器。持有一个独立轮询线程（`callbackThread_`），以 `maxCd_`（温区 GCD）与 DFX interval 的 GCD 为最小粒度循环 sleep，按取模判断是否到温度上报周期或 DFX 执行周期。管理模拟模式标志（isSim_），从 base 配置 `sim_tz` 读取。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/include/thermal_hdf_timer.h | 类声明（:35-68），EventType 枚举（:31-34），Callback 类型别名（:37） |
| interfaces/hdi_service/src/thermal_hdf_timer.cpp | 构造（:40-46）、析构（:48-55）、SetSimluationFlag（:57-71）、SetSimFlag/GetSimluationFlag（:73-81）、TimerProviderCallback（:83-89）、LoopingThreadEntry（:91-116）、Run（:118-121）、StartThread（:123-126）、Init（:128-133）、ReportThermalData（:135-138）、ResetCount（:140-146） |

### 数据结构
成员（thermal_hdf_timer.h:57-67）：
- `callbackHandler_`（map<int32_t, Callback>，:57）：fd→回调映射（声明存在）。
- `node_`（shared_ptr<ThermalSimulationNode>，:58）：模拟节点引用。
- `thermalZoneMgr_`（shared_ptr<ThermalZoneManager>，:59）：温区管理器引用。
- `tzInfoEventV1_`/`tzInfoEventV2_`/`tzInfoEvent_`（HdfThermalCallbackInfo，:60-62）：温度事件缓存（声明存在）。
- `multipleList_`（vector<int32_t>，:63）：倍数列表（声明存在）。
- `reportTime_`（int32_t，:64）：当前上报计数。
- `isSim_`（int32_t，:65，默认 0）：模拟模式标志。
- `isRunning_`（atomic_bool，:66，默认 true）：线程运行标志。
- `callbackThread_`（unique_ptr<thread>，:67）：轮询线程。

常量：`THERMAL_SIMULATION_TAG = "sim_tz"`（thermal_hdf_timer.cpp:38）。

### 接口清单
| 方法 | 行号(.h) | 行号(.cpp) | 功能 |
|---|---|---|---|
| `Init()` | :43 | :128-133 | ThermalDfx::Init() → StartThread() |
| `ReportThermalData()` | :44 | :135-138 | thermalZoneMgr_->ReportThermalZoneData(reportTime_) |
| `LoopingThreadEntry()` | :45 | :91-116 | 计算温区与 DFX 的 GCD → while(isRunning_) sleep(gcd) → 取模判断执行 DFX/report |
| `Run()` | :46 | :118-121 | 创建 thread 执行 LoopingThreadEntry |
| `StartThread()` | :47 | :123-126 | 调 Run() |
| `ResetCount()` | :48 | :140-146 | reportTime_ == maxReportTime_ 时归零 |
| `SetSimluationFlag()` | :49 | :57-71 | 从 base 配置查 sim_tz → StrToInt → isSim_ |
| `GetSimluationFlag()` | :50 | :78-81 | return isSim_ |
| `SetSimFlag(flag)` | :51 | :73-76 | isSim_ = flag |
| `DumpSensorConfigInfo()` | :52 | — | 声明存在 |

### 协作关系
由 `ThermalInterfaceImpl::Init()` 创建（thermal_interface_impl.cpp:95-98），构造参数为 simulation_ 和 thermalZoneMgr_；`SetSimluationFlag()` 在 Init 后调用（:97）；`Register`/`RegisterFanCallback` 时由 `StartTimerThread()` 触发 `Init()`（thermal_interface_impl.cpp:242）；析构时置 `isRunning_=false`、join 线程、`ThermalDfx::DestroyInstance()`（thermal_hdf_timer.cpp:48-55）。轮询调度机制见 [thermal-Technology.md](thermal-Technology.md) 机制四；DFX 节拍机制见机制七。

## 实体七：ThermalSimulationNode（模拟节点创建器）

### 职责与能力
在无真机温区的开发/测试环境中创建完整的模拟 sysfs 节点树。在 `/data/service/el0/thermal/sensor/` 下为 9 种传感器类型（battery/charger/pa/ap/ambient/cpu/soc/shell/gpu）创建 `{type, temp}` 节点；为 fan 创建 `{type, speed}` 节点；在 `/data/service/el0/thermal/cooling/` 下为 cpu/charger/gpu/battery 创建限频节点（freq/current/voltage）。配合 `sim_tz=1` 配置实现模拟模式温度采集与限频执行。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/include/thermal_simulation_node.h | 类声明（:27-40），NodeInit + 5 私有方法 |
| interfaces/hdi_service/src/thermal_simulation_node.cpp | 全文（:1-250），常量（:36-50）、NodeInit（:51-66）、CreateNodeDir（:68-82）、CreateNodeFile（:84-99）、AddSensorTypeTemp（:101-150）、AddFanSensorNode（:152-182）、AddMitigationDevice（:184-233）、WriteFile（:235-246） |

### 数据结构
常量路径（thermal_simulation_node.cpp:43-50）：
- `THERMAL_DIR = "/data/service/el0/thermal/sensor/"`（:43）
- `THERMAL_NODE_DIR = "/data/service/el0/thermal/sensor/%s"`（:44）
- `THERMAL_TYPE_DIR = "/data/service/el0/thermal/sensor/%s/type"`（:45）
- `THERMAL_TEMP_DIR = "/data/service/el0/thermal/sensor/%s/temp"`（:46）
- `MITIGATION_DIR = "/data/service/el0/thermal/cooling"`（:47）
- `MITIGATION_NODE_DIR = "/data/service/el0/thermal/cooling/%s"`（:48）
- `MITIGATION_NODE_FILE = "%s/%s"`（:49）

传感器类型集合：battery/charger/pa/ap/ambient/cpu/soc/shell/gpu（:110-118），限频设备：cpu(freq)/charger(current)/gpu(freq)/battery(current,voltage)（:187-192）。

宏：`DRIVERS_PERIPHERAL_THERMAL_FDSAN_TAG = 0XD002943`（:29）、`MAX_PATH = 256`（:36）。

### 接口清单
| 方法 | 行号(.h) | 行号(.cpp) | 功能 |
|---|---|---|---|
| `NodeInit()` | :32 | :51-66 | AddSensorTypeTemp → AddFanSensorNode → AddMitigationDevice |
| `CreateNodeDir(dir)` | :34 | :68-82 | access 检查 → mkdir(0775) |
| `CreateNodeFile(filePath)` | :35 | :84-99 | access 检查 → open(O_CREAT\|O_RDWR) → fdsan |
| `AddSensorTypeTemp()` | :36 | :101-150 | 9 种传感器各建 {type,temp} 目录文件 + 写初值 0 |
| `AddFanSensorNode()` | :37 | :152-182 | 建 fan/{type,speed} + 写初值 |
| `AddMitigationDevice()` | :38 | :184-233 | 建 cooling/{cpu,charger,gpu,battery}/{freq,current,voltage} |
| `WriteFile(path, buf, size)` | :39 | :235-246 | open(O_RDWR\|O_CREAT) → fdsan → write |

### 协作关系
由 `ThermalInterfaceImpl::Init()` 创建（thermal_interface_impl.cpp:83-85）并调用 `NodeInit()`（:100）；构造参数传给 `ThermalHdfTimer`（thermal_interface_impl.cpp:96），Timer 持有引用但实际不直接调用（声明存在）；模拟节点路径与 `ThermalHdfConfig` 的 polling sim 组配置（thermal_hdi_config.xml:27-36）和 `ThermalDeviceMitigation` 的 SIM_* 路径常量（thermal_device_mitigation.cpp:40-43）对齐。模拟节点机制见 [thermal-Technology.md](thermal-Technology.md) 机制五。

## 实体八：ThermalDfx（温控 DFX 单例）

### 职责与能力
温控可观测性引擎（单例 + NoCopyable）。负责三件事：(1) 定期创建温控日志文件，按 tracing 配置的列从 sysfs 读取温度数据写入；(2) 日志文件超阈值（10MB）自动 gzip 压缩并轮转（最多 10 个）；(3) 通过 HiSysEvent 上报日志目录大小与分区剩余空间（DATA_SIZE_HISYSEVENT_ENABLE 门控）。支持系统参数 `persist.thermal.log.*` 动态调节间隔/宽度/开关。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/include/thermal_dfx.h | 类声明（:33-72），继承 NoCopyable，公开 Init/DoWork/GetInterval/GetInstance/DestroyInstance |
| interfaces/hdi_service/src/thermal_dfx.cpp | 全文（:1-582），单例（:76-92）、时间工具（:94-124）、构造/析构（:126-134）、CanonicalizeSpecPath（:136-163）、Compress（:165-202）、CompressFile（:204-255）、RemoveLogFile（:257-286）、CompressAllFile（:288-308）、PrepareWriteDfxLog（:310-322）、CreateLogFile（:324-360）、ProcessLogInfo（:362-375）、WriteToEmptyFile（:377-397）、WriteToFile（:399-420）、参数回调（:422-458）、GetIntParameter/GetBoolParameter（:460-473）、GetInterval（:475-478）、GetDeviceValidSize/GetDirectorySize（:480-515）、WriteDataHisysevent/ReportDataHisysevent（:517-546）、DoWork（:548-557）、Init（:559-578） |

### 数据结构
成员（thermal_dfx.h:66-71）：
- `beginTimeMs_`（int64_t，:66）：HiSysEvent 上报起始时间。
- `width_`（atomic_uint8_t，:67）：日志列宽，默认 20。
- `interval_`（atomic_uint32_t，:68）：DFX 采集间隔，默认 5000ms。
- `enable_`（atomic_bool，:69）：开关，默认 true。
- `mutexInstance_`（static mutex，:70）：保护单例。
- `instance_`（static shared_ptr<ThermalDfx>，:71）：单例实例。

常量（thermal_dfx.cpp:52-73）：`MAX_FILE_NUM=10`、`MAX_FILE_SIZE=10MB`、`DEFAULT_WIDTH=20`、`DEFAULT_INTERVAL=5000`、`MIN_INTERVAL=100`、`TWENTY_FOUR_HOURS`、参数键 `persist.thermal.log.enable/width/interval`（:65-67）。

全局变量：`g_firstReport`（:69）、`g_firstCreate`（:70）、`g_saveLogFile`（deque<string>，:71）、`g_outPath`（:72）、`g_logTime`（:73）。

### 接口清单
| 方法 | 行号(.h) | 行号(.cpp) | 功能 |
|---|---|---|---|
| `Init()` | :38 | :559-578 | 读系统参数 → WatchParameter(3 键) → 设 g_outPath |
| `DoWork()` | :39 | :548-557 | enable_ 时 CreateLogFile + CompressFile + ReportDataHisysevent |
| `GetInterval()` | :40 | :475-478 | return interval_ |
| `GetInstance()` | :41 | :79-86 | 双检锁单例 |
| `DestroyInstance()` | :42 | :88-92 | instance_ = nullptr |
| `CreateLogFile()` | — | :324-360 | PrepareWriteDfxLog → 首次 RemoveLogFile/CompressAllFile → ProcessLogInfo |
| `WriteToFile(wStream, time)` | — | :399-420 | 写时间 + 遍历 DfxTraceInfo 读 sysfs 值 |
| `WriteToEmptyFile(wStream, time)` | — | :377-397 | 写表头 + WriteToFile |
| `Compress(dataFile, destFile)` | — | :165-202 | gzopen/gzwrite gzip 压缩 |
| `CompressFile()` | — | :204-255 | 超 10MB 压缩 + 轮转 |
| `WriteDataHisysevent()` | — | :517-531 | HiSysEventWrite(FILEMANAGEMENT, USER_DATA_SIZE) |
| `InfoChangedCallback(key, value, ctx)` | — | :422-441 | 参数变更分发到 Enable/Width/Interval 回调 |

### 协作关系
由 `ThermalHdfTimer::Init()` 调 `GetInstance().Init()`（thermal_hdf_timer.cpp:130）启动；由 `LoopingThreadEntry()` 按 DFX interval 取模调 `DoWork()`（:106）；由 `ThermalHdfTimer` 析构调 `DestroyInstance()`（thermal_hdf_timer.cpp:54）；依赖 `ThermalHdfConfig::GetTracingInfo()` 获取日志列定义（thermal_dfx.cpp:383、:405）、`GetXmlTraceConfig()` 获取输出路径（:576）；依赖 `ThermalHdfUtils::ReadNode()` 读 sysfs 值（:408）。DFX 机制见 [thermal-Technology.md](thermal-Technology.md) 机制七。

## 实体九：BaseInfoConfig（基础信息配置）

### 职责与能力
XML `<base>` 段的内存模型容器，存储键值对列表（`vector<BaseItem>`），供其他组件查询基础配置项（如 `sim_tz` 模拟开关）。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/include/base_info_config.h | BaseItem 结构体（:26-33）、BaseInfoConfig 类（:35-43） |
| interfaces/hdi_service/src/base_info_config.cpp | SetBase（:23-26）、GetBaseItem（:28-31） |

### 数据结构
`BaseItem`（base_info_config.h:26-33）：`{std::string tag, std::string value}` + `operator==(const std::string& tag)` 比较 tag。
成员：`std::vector<BaseItem> bastList_`（:42，注意拼写 bastList_）。

### 接口清单
- `SetBase(vector<BaseItem>&)`（:39 / .cpp:23-26）：赋值 bastList_。
- `GetBaseItem()`（:40 / .cpp:28-31）：返回 bastList_ 副本。

### 协作关系
由 `ThermalHdfConfig::ThermalHDIConfigInit()` 创建（thermal_hdf_config.cpp:41）；由 `ParseBaseNode()` 填充（:118 `baseConfig_->SetBase(vBase)`）；被 `ThermalHdfTimer::SetSimluationFlag()` 查询 `sim_tz` 项（thermal_hdf_timer.cpp:59-64，使用 `std::find` + `BaseItem::operator==`）。

## 实体十：SensorInfoConfig（传感器轮询组配置）

### 职责与能力
XML `<polling>` 段内单个 `<group>` 的内存模型容器。存储组名、轮询间隔、thermal_zone 配置列表、thermal_node 配置列表；运行期被 `ThermalZoneManager` 填充 `thermalDataList_`（实际采集路径列表）和 `multiple_`（上报倍数）。注意 `multiple_` 和 `thermalDataList_` 为 public 成员，供外部直接读写。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/include/sensor_info_config.h | XMLThermalZoneInfo（:27-35）、XMLThermalNodeInfo（:37-44）、ReportedThermalData（:46-49）、SensorInfoConfig 类（:51-70） |
| interfaces/hdi_service/src/sensor_info_config.cpp | 全部 getter/setter（:23-61） |

### 数据结构
`XMLThermalZoneInfo`（:27-35）：`{type, replace, isReplace=false}` + `operator==(string)`。
`XMLThermalNodeInfo`（:37-44）：`{type, path}` + `operator==(string)`。
`ReportedThermalData`（:46-49）：`{type, tempPath}`，运行期采集路径。

成员（:63-69）：
- `multiple_`（int32_t，:63，**public**）：interval/maxCd 倍数。
- `thermalDataList_`（list<ReportedThermalData>，:64，**public**）：实际采集路径列表。
- `groupName_`（string，:66，private）
- `interval_`（int32_t，:67，private）
- `xmlTzInfoList_`（vector<XMLThermalZoneInfo>，:68，private）
- `xmlTnInfoList_`（vector<XMLThermalNodeInfo>，:69，private）

### 接口清单
- `SetXMLThermalZoneInfo/GetXMLThermalZoneInfo`（:55/59 / .cpp:23-36）
- `SetXMLThermalNodeInfo/GetXMLThermalNodeInfo`（:56/60 / .cpp:28-41）
- `SetGroupName/GetGroupName`（:57/62 / .cpp:43-61）
- `SetGroupInterval/GetInterval`（:58/61 / .cpp:48-56）

### 协作关系
由 `ThermalHdfConfig::ParsePollingNode()` 每遇到一个 `<group>` 就 `make_shared<SensorInfoConfig>()` 创建（thermal_hdf_config.cpp:142），填充 groupName/interval/tzList/tnList 后插入 GroupMap；被 `ThermalZoneManager::UpdateThermalZoneInfo()` 读取 tzInfoList/tnInfoList 并填充 `thermalDataList_`（thermal_zone_manager.cpp:90-112）；被 `CalculateMaxCd()` 读 `GetInterval()` 并写 `multiple_`（:142、:154）；被 `CollectCallbackInfo()` 读 `multiple_` 和 `thermalDataList_`（:181、:186）；被 `DumpPollingInfo()` 读全部信息（:259-270）。

## 实体十一：IsolateInfoConfig（CPU 隔离节点配置）

### 职责与能力
XML `<isolate>` 段内单个 `<group>` 的内存模型容器。存储组名与隔离节点列表（`vector<IsolateNodeInfo>`），供 `ThermalDeviceMitigation::IsolateCpu()` 按 actual/sim 组查询隔离节点路径。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/include/isolate_info_config.h | IsolateNodeInfo 结构体（:27-30）、IsolateInfoConfig 类（:32-46） |
| interfaces/hdi_service/src/isolate_info_config.cpp | SetIsolateNodeInfo（:24-27）、GetIsolateNodeInfo（:29-32）、SetGroupName（:34-37）、GetGroupName（:39-42） |

### 数据结构
`IsolateNodeInfo`（isolate_info_config.h:27-30）：`{type, path}`。
成员：`groupName_`（string，:44）、`nodeInfoList_`（vector<IsolateNodeInfo>，:45）。

### 接口清单
- `SetGroupName/GetGroupName`（:37-38 / .cpp:34-42）
- `SetIsolateNodeInfo/GetIsolateNodeInfo`（:40-41 / .cpp:24-32）

### 协作关系
由 `ThermalHdfConfig::ParseIsolateNode()` 创建（thermal_hdf_config.cpp:271），填充 groupName/nodeInfo 后插入 IsolateInfoMap（:290）；被 `GetIsolateCpuNodePath()` 按 groupName 查询后遍历 `GetIsolateNodeInfo()` 匹配 type（:323-329）；最终被 `ThermalDeviceMitigation::IsolateCpu()` 调用（thermal_device_mitigation.cpp:256）。

## 实体十二：ThermalHdfUtils（工具函数集）

### 职责与能力
跨模块共享的静态工具类（全 static 方法，不可实例化）。提供 sysfs 节点读取（ReadNode/ReadNodeToInt）、字符串修剪（TrimStr）、最大公约数计算（GetMaxCommonDivisor）。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/include/thermal_hdf_utils.h | 类声明（:25-36），4 个 static 方法，delete 构造/赋值 |
| interfaces/hdi_service/src/thermal_hdf_utils.cpp | ReadNodeToInt（:33-43）、ReadNode（:45-50）、TrimStr（:52-59）、GetMaxCommonDivisor（:61-72） |

### 数据结构
常量：`INVALID_NUM = -100000`（thermal_hdf_utils.cpp:30），节点读取失败的返回值。

### 接口清单
| 方法 | 行号(.h) | 行号(.cpp) | 功能 |
|---|---|---|---|
| `ReadNodeToInt(path)` | :32 | :33-43 | ReadNode → StrToInt，失败返回 INVALID_NUM(-100000) |
| `ReadNode(path, out)` | :33 | :45-50 | LoadStringFromFile → TrimStr |
| `TrimStr(str)` | :34 | :52-59 | 删除 '\n' 和 '\r' |
| `GetMaxCommonDivisor(a, b)` | :35 | :61-72 | 递归辗转相除，b=0 返回 0 |

### 协作关系
被 `ThermalZoneManager::InitThermalZoneSysfs()` 调 ReadNode 读 type（thermal_zone_manager.cpp:64）；被 `CollectCallbackInfo()`/`GetCallbackInfo()` 调 ReadNodeToInt 读温度（:189、:243）；被 `CalculateMaxCd()`/`GetIntervalCommonDivisor()` 调 GetMaxCommonDivisor（:146、:173）；被 `ThermalHdfConfig::ParseTracingSubNode()` 调 ReadNode 读 title（thermal_hdf_config.cpp:223）；被 `ThermalDfx::WriteToFile()` 调 ReadNode 读 DFX 列值（thermal_dfx.cpp:408）；被 `ThermalHdfTimer::LoopingThreadEntry()` 调 GetMaxCommonDivisor 算 GCD（thermal_hdf_timer.cpp:94）。
