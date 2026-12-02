# drivers_peripheral_thermal 技术机制

> 每个机制按"问题 → 触发时机 → 执行流程 → 数据流 → 边界与陷阱"展开。实体静态职责见 [thermal-Entity.md](thermal-Entity.md)，架构总览见 [architecture.md](architecture.md)，业务背景见 [business-context.md](business-context.md)，术语见 [glossary.md](glossary.md)。

## 机制一：thermal zone 温度采集与上报

### 解决的问题
内核 thermal framework 的温区温度如何从 sysfs 进入用户态 HDI 驱动，并按可配置的轮询节奏批量推送给上层 thermal_manager 服务。

### 触发时机
上层 thermal_manager 调用 `Register(callback)` 注册温度回调后（thermal_interface_impl.cpp:190-200），`ThermalHdfTimer` 轮询线程每个 `maxCd_` 毫秒周期触发 `ReportThermalZoneData(reportTime_)`（thermal_hdf_timer.cpp:135-138）。此外，上层也可通过 `GetThermalZoneInfo(event)` 主动拉取（thermal_interface_impl.cpp:165-172）。

### 执行流程
```plantuml
@startuml
participant TIMER as "ThermalHdfTimer\n(轮询线程)"
participant ZONE as "ThermalZoneManager"
participant UTILS as "ThermalHdfUtils"
participant SYSFS as "sysfs\n/sys/class/thermal/*"
participant CB as "IThermalCallback\n(上层)"

TIMER -> ZONE: ReportThermalZoneData(reportTime_)\n(thermal_hdf_timer.cpp:137)
ZONE -> ZONE: lock(mutex_)\n(thermal_zone_manager.cpp:200)
loop 每个 polling (thermal/fan)
  ZONE -> ZONE: 创建空 HdfThermalCallbackInfo
  loop 每个 group
    ZONE -> ZONE: CollectCallbackInfo(info, sensorInfo, reportTime)\n(thermal_zone_manager.cpp:178)
    alt reportTime % multiple_ == 0
      loop 每个 thermalDataList_ 项
        ZONE -> UTILS: ReadNodeToInt(tempPath)\n(thermal_zone_manager.cpp:189)
        UTILS -> SYSFS: LoadStringFromFile(path)\n(thermal_hdf_utils.cpp:47)
        SYSFS --> UTILS: 温度文本
        UTILS --> ZONE: int32_t (0.001℃)
        ZONE -> ZONE: info.info.emplace_back({type, temp})\n(thermal_zone_manager.cpp:191)
      end
    end
  end
  alt info 非空
    ZONE -> CB: CallbackOnEvent(name, info)\n(thermal_zone_manager.cpp:208)
    alt name == "thermal"
      CB -> CB: thermalCb_->OnThermalDataEvent(info)\n(thermal_zone_manager.cpp:219)
    else name == "fan"
      CB -> CB: fanCb_->OnFanDataEvent(info)\n(thermal_zone_manager.cpp:223)
    end
  end
end
@enduml
```

### 数据流
`thermalDataList_`（list<ReportedThermalData{type, tempPath}>，由 `UpdateThermalZoneInfo` 从 XML 配置 + sysfs 枚举填充，thermal_zone_manager.cpp:88-113）→ `ThermalHdfUtils::ReadNodeToInt(tempPath)` 读 sysfs → `ThermalZoneInfo{type, temp}` → `HdfThermalCallbackInfo.info`（vector<ThermalZoneInfo>）→ `IThermalCallback::OnThermalDataEvent`。

温区枚举阶段（`InitThermalZoneSysfs`，thermal_zone_manager.cpp:55-71）：遍历 `/sys/class/thermal/thermal_zone0~199/type`，用 `ReadNode` 读 type 文本，建立 `tznMap_[type] = idx` 映射（:67），遇到不可读即 break（:64-65）。后续 `UpdateThermalZoneInfo` 按 XML 配置的 type 在 `tznMap_` 查序号，拼 `/sys/class/thermal/thermal_zone{idx}/temp` 路径（:97-101）。

### 边界与陷阱
- **MAX_THERMAL_ZONE_NUM = 200**（thermal_zone_manager.cpp:43）：sysfs 温区枚举上限，超过即不采集；实际设备温区数通常远小于此。
- **温区类型替换**：XML `<thermal_zone type="soc-thermal" replace="soc"/>` 的 replace 属性允许将内核 type 替换为上层约定 type（`UpdateDataType`，thermal_zone_manager.cpp:73-86），isReplace=true 时用 replace 值作为上报 type。
- **thermal_node 与 thermal_zone 双路径**：`UpdateThermalZoneInfo` 先处理 thermal_zone（从 tznMap_ 查序号拼路径），再处理 thermal_node（直接用 XML path，access 检查存在性，thermal_zone_manager.cpp:104-112）。
- **fan 组排除**：`GetCallbackInfo()`（主动拉取路径）跳过 polling.first=="fan" 的组（thermal_zone_manager.cpp:236-238），只返回温度数据不返回风扇数据。
- **读取失败返回 INVALID_NUM=-100000**（thermal_hdf_utils.cpp:30）：`ReadNodeToInt` 失败时返回此值，上层需识别此哨兵值。
- **pollingMap_ 多线程访问需加锁**（thermal_zone_manager.cpp:118-119 注释）：`UpdateThermalZoneData` 与 `ReportThermalZoneData` 均加 `mutex_` 保护。

## 机制二：缓解动作执行（CPU 限频/隔离等）

### 解决的问题
上层 thermal_manager 策略决策出限频/限流/隔离值后，如何安全、幂等地写入 sysfs 节点，且不写越界值。

### 触发时机
上层 HDI Proxy 调用 `SetCpuFreq(freq)` / `SetGpuFreq(freq)` / `SetBatteryCurrent(current)` / `IsolateCpu(num)`（thermal_interface_impl.h:31/33/35/39）。

### 执行流程
```plantuml
@startuml
participant SA as "thermal_manager\n(Proxy)"
participant IMPL as "ThermalInterfaceImpl"
participant MIT as "ThermalDeviceMitigation"
participant CFG as "ThermalHdfConfig"
participant SYSFS as "sysfs\n/cooling/* · /power_supply/*"

== CPU 限频 ==
SA -> IMPL: SetCpuFreq(freq)\n(thermal_interface_impl.cpp:117)
IMPL -> IMPL: freq <= 0 ?\n→ HDF_FAILURE\n(:119-122)
IMPL -> MIT: CpuRequest(freq)\n(:124)
MIT -> MIT: ExecuteCpuRequest(freq, SIM_CPU_FREQ_PATH)\n(thermal_device_mitigation.cpp:125)
MIT -> MIT: access(path) ?\n(:103)
MIT -> MIT: lock(mutex_)\n(:106)
MIT -> MIT: snprintf_s(nodeBuf, freqBuf)\n(:107-112)
MIT -> SYSFS: WriteSysfsFile(path, freqBuf)\n(:113)
MIT -> MIT: OpenSysfsFile(O_RDWR)\n+ fdsan_exchange_owner_tag\n(:82, :74)
MIT -> SYSFS: write(fd, buf, size)\n循环直到写完\n(:47-59)
MIT -> MIT: fdsan_close_with_tag\n(:88)
SYSFS --> MIT: 写入结果
MIT --> IMPL: HDF_SUCCESS / HDF_FAILURE

== CPU 核隔离 ==
SA -> IMPL: IsolateCpu(num)\n(thermal_interface_impl.cpp:174)
IMPL -> IMPL: num <= 0 ?\n→ HDF_FAILURE\n(:176)
IMPL -> MIT: IsolateCpu(num)\n(:181)
MIT -> CFG: GetIsolateCpuNodePath(flag_, "soc", path)\n(:256)
CFG -> CFG: groupName = flag_ ? "sim" : "actual"\n(thermal_hdf_config.cpp:314)
CFG -> CFG: 查 IsolateInfoMap[groupName]\n遍历匹配 type="soc"\n(:317-330)
CFG --> MIT: path
MIT -> MIT: snprintf + lock + WriteSysfsFile\n(:262-280)
MIT --> IMPL: 结果
@enduml
```

### 数据流
- **CPU 限频**：freq(int32_t) → freqBuf("%u") → 写 `/data/service/el0/thermal/cooling/cpu/freq`（thermal_device_mitigation.cpp:40、:110、:113）。
- **GPU 限频**：freq → 写 `/data/service/el0/thermal/cooling/gpu/freq`（:41、:152、:160）。
- **充电限流**：current → 先写 `/sys/class/power_supply/battery/input_current_limited`（实际节点），再写 `/data/service/el0/thermal/cooling/battery/current`（模拟节点）（:44/:42、:132-143、:170-196）。
- **CPU 隔离**：num → `GetIsolateCpuNodePath(flag_, "soc", path)` 查 isolate 配置 → 写 isolate 节点（:256、:273）。
- **电池电压**：voltage → 写 `/data/service/el0/thermal/cooling/battery/voltage`（:43、:223-246）。

### 边界与陷阱
- **输入校验**：freq/current/num ≤0 直接返回 `HDF_FAILURE`（thermal_interface_impl.cpp:119、:135、:151、:176），不写 sysfs。
- **节点存在性检查**：`ExecuteCpuRequest`/`ExecuteChargerRequest` 先 `access(path, 0)` 检查节点存在（thermal_device_mitigation.cpp:103、:175），不存在直接返回 `HDF_FAILURE`。
- **fdsan 保护**：所有 fd 操作经 `fdsan_exchange_owner_tag`/`fdsan_close_with_tag` 配对（:74/:88、:93/:94），标签 `0XD002943`。
- **WriteSysfsFile 先 truncate**：打开前先用 `fstream` 清空文件（:80-81），再 open(O_RDWR) 写入，避免残留数据。
- **ChargerRequest 双写**：充电限流同时写实际节点和模拟节点（:132-143），实际节点写失败仅日志不阻断（:136），模拟节点写失败才返回失败（:140）。
- **隔离路径由配置决定**：`GetIsolateCpuNodePath` 的 `isSim` 参数来自 `mitigation_->flag_`（thermal_interface_impl.cpp:113 SetFlag），flag_=true 时走 sim 组路径（模拟节点），flag_=false 时走 actual 组路径（真实节点）。
- **type 固定为 "soc"**：`IsolateCpu` 硬编码 `type = "soc"`（thermal_device_mitigation.cpp:253），XML isolate 段必须配置 `type="soc"` 的节点（thermal_hdi_config.xml:65/68）。

## 机制三：XML 配置加载

### 解决的问题
温区类型、轮询间隔、限频节点路径、模拟开关、DFX 列定义等全部产品差异如何从一份 XML 配置加载到内存模型，且支持产品级覆盖。

### 触发时机
`ThermalInterfaceImpl` 构造时 `Init()` 调用 `ThermalHdfConfig::GetInstance().ThermalHDIConfigInit(path)`（thermal_interface_impl.cpp:66 或 :76）。

### 执行流程
```plantuml
@startuml
participant IMPL as "ThermalInterfaceImpl"
participant CFG as "ThermalHdfConfig"
participant CP as "config_policy\n(GetOneCfgFile)"
participant XML as "libxml2\nxmlReadFile"

IMPL -> CFG: ThermalHDIConfigInit(path)\n(thermal_hdf_config.cpp:38)
CFG -> CFG: 创建 baseConfig_\n(:40-42)
CFG -> CFG: ParseThermalHdiXMLConfig(path)\n(:46)

alt HAS_THERMAL_CONFIG_POLICY_PART
  IMPL -> CP: GetOneCfgFile("etc/thermal_config/thermal_hdi_config.xml")\n(thermal_interface_impl.cpp:64)
  CP --> IMPL: 产品配置路径 or null
else 兜底
  IMPL -> IMPL: path = VENDOR_HDI_XML_PATH\n(/vendor/etc/thermal_config/...)\n(:76)
end

CFG -> XML: xmlReadFile(path, XML_PARSE_NOBLANKS)\n(thermal_hdf_config.cpp:49)
XML --> CFG: xmlDocPtr

CFG -> CFG: 取根节点 <thermal>\n读 version/product 属性\n(:55-75)
CFG -> CFG: 遍历子节点\n(:77-91)
alt <base>
  CFG -> CFG: ParseBaseNode → BaseItem 列表 → baseConfig_->SetBase\n(:95-119)
else <polling>
  CFG -> CFG: ParsePollingNode\n每 <group> 创建 SensorInfoConfig\n设 name/interval/tzList/tnList\n→ GroupMap → pollingMap_\n(:134-181)
else <tracing>
  CFG -> CFG: ParseTracingNode\n设 outPath\n每 <node> 解析 title/value\n→ traceInfo_\n(:200-248)
else <isolate>
  CFG -> CFG: ParseIsolateNode\n每 <group> 创建 IsolateInfoConfig\n设 name/nodeList\n→ isolateInfoMap_\n(:266-293)
end
@enduml
```

### 数据流
thermal_hdi_config.xml → xmlReadFile（libxml2）→ 遍历 DOM 树 → 四段解析：
- **base 段**：`<item tag="sim_tz" value="1"/>` → `BaseItem{tag, value}` → `BaseInfoConfig::bastList_`。
- **polling 段**：`<polling name="thermal">` → PollingMap["thermal"]；`<group name="actual" interval="30000">` → GroupMap["actual"] = SensorInfoConfig；`<thermal_zone type="soc-thermal"/>` → XMLThermalZoneInfo；`<thermal_node type="soc" path="..."/>` → XMLThermalNodeInfo。
- **tracing 段**：`<tracing outpath="...">` → XmlTraceConfig.outPath；`<node>` 内 `<title path="..." name="..."/>` + `<value path="..."/>` → DfxTraceInfo{title, valuePath}。
- **isolate 段**：`<group name="actual">` → IsolateInfoMap["actual"] = IsolateInfoConfig；`<thermal_node type="soc" path="..."/>` → IsolateNodeInfo{type, path}。

### 边界与陷阱
- **三级兜底链**：`HAS_THERMAL_CONFIG_POLICY_PART` 时 `GetOneCfgFile` 产品级覆盖（thermal_interface_impl.cpp:64）→ 命中即解析（:66）；未命中或无该 part 时走 `VENDOR_HDI_XML_PATH = "/vendor/etc/thermal_config/thermal_hdi_config.xml"`（:38、:76）。配置安装路径由 profile/BUILD.gn:17-19 的 `relative_install_dir = "thermal_config"` 决定。
- **DEFAULT_POLLING_INTERVAL = 30000**（thermal_hdf_config.cpp:29）：interval 属性缺失或解析失败时的默认值（毫秒），即 30 秒。
- **polling name 默认 "thermal"**、**group name 默认 "actual"**（thermal_hdf_config.cpp:136、:143）：XML 未写 name 属性时使用默认值。
- **tracing outPath 代码覆盖**：`ParseTracingNode` 硬编码 `this->traceConfig_.outPath = "/data/vendor/log/thermal/thermal-log"`（thermal_hdf_config.cpp:202），XML 中的 outpath 属性会被代码覆盖（待核实：XML thermal_hdi_config.xml:52 的 outpath="/data/log/thermal/thermal-log" 与代码硬编码值不一致，运行时以代码值为准）。
- **replace 属性可选**：`GetThermalZoneNodeInfo` 中 replace 为 nullptr 时 isReplace 保持 false（thermal_hdf_config.cpp:258-263）。
- **XML 解析失败返回 HDF_ERR_INVALID_OBJECT**（thermal_hdf_config.cpp:50-53、:56-59）：xmlReadFile 或 GetRootElement 失败时立即返回，Init() 传播为 HDF_FAILURE。

## 机制四：定时轮询调度

### 解决的问题
多个轮询组（thermal/fan × actual/sim）有不同的 interval，如何用单一线程高效调度，避免每个组独立起线程；同时 DFX 采集也有独立间隔，如何与温度上报共存于同一线程。

### 触发时机
`Register`/`RegisterFanCallback` 时 `StartTimerThread()` → `hdfTimer_->Init()`（thermal_interface_impl.cpp:242）→ `StartThread()` → `Run()` → 创建线程执行 `LoopingThreadEntry()`（thermal_hdf_timer.cpp:120-126）。

### 执行流程
```plantuml
@startuml
participant IMPL as "ThermalInterfaceImpl"
participant TIMER as "ThermalHdfTimer"
participant ZONE as "ThermalZoneManager"
participant DFX as "ThermalDfx"

IMPL -> TIMER: Init()\n(thermal_hdf_timer.cpp:128)
TIMER -> DFX: GetInstance().Init()\n(:130)
TIMER -> TIMER: StartThread() → Run()\n创建 thread\n(:131, :120)
TIMER -> TIMER: LoopingThreadEntry()\n(:91)

TIMER -> DFX: GetInterval()\n(:93)
TIMER -> ZONE: GetMaxCd()\n(:94)
TIMER -> TIMER: gcd = GetMaxCommonDivisor(maxCd, dfxInterval)\n(:94)
TIMER -> TIMER: dfxInterval==0 || gcd==0 ? → return\n(:95-98)

loop while(isRunning_)
  TIMER -> TIMER: sleep_for(gcd ms)\n(:101)
  TIMER -> TIMER: loopingTimes++\n(:102)
  TIMER -> TIMER: dfxTask = loopingTimes % (dfxInterval/gcd)\n(:103)
  TIMER -> TIMER: reportTask = loopingTimes % (maxCd/gcd)\n(:104)
  alt dfxTask == 0
    TIMER -> DFX: DoWork()\n(:106)
  end
  alt reportTask == 0
    TIMER -> TIMER: TimerProviderCallback()\n(:109)
    TIMER -> TIMER: reportTime_++\n(:85)
    TIMER -> ZONE: ReportThermalZoneData(reportTime_)\n(:86-137)
    TIMER -> TIMER: ResetCount()\n(reportTime_==maxReportTime_ ? 归零)\n(:87, :140-146)
  end
  alt dfxTask==0 && reportTask==0
    TIMER -> TIMER: loopingTimes = 0\n(:112-113)
  end
end
@enduml
```

### 数据流
XML 各 group interval → `CalculateMaxCd()` 计算所有 interval 的 GCD（`maxCd_`，thermal_zone_manager.cpp:131-162）→ 每个 group 的 `multiple_ = interval / maxCd_`（:154）→ `maxReportTime_ = max(multiple_)`（:158）→ 轮询线程以 `gcd(maxCd_, dfxInterval)` 为最小睡眠粒度，`reportTime_` 从 0 递增到 `maxReportTime_` 循环 → `CollectCallbackInfo` 按 `reportTime_ % multiple_ == 0` 判断该 group 是否本周期上报（thermal_zone_manager.cpp:185）。

### 边界与陷阱
- **maxCd_ = 0 时静默退出**：`CalculateMaxCd` 中 `maxCd_ == 0` 直接 return（thermal_zone_manager.cpp:147-149），轮询线程中 `GetMaxCd()` 返回 0 会导致 `gcd = 0`，`LoopingThreadEntry` 打印 error 并 return（thermal_hdf_timer.cpp:95-98），线程立即退出不再采集。
- **pollingMap_ 为空时 CalculateMaxCd 报错**：`pollingMap_.empty()` 时打印 "configured sensor info is empty" 并 return（thermal_zone_manager.cpp:135-138）。
- **g_isHdiStart 防重入**：`StartTimerThread` 用 mutex + `g_isHdiStart` 保证线程只启动一次（thermal_interface_impl.cpp:240-247），第二次 Register 不会重复启动。
- **线程退出无回调**：`isRunning_` 置 false 后线程在下一次 sleep 结束后退出（thermal_hdf_timer.cpp:100），最多延迟 gcd 毫秒；析构 join 等待退出（:51-53）。
- **DFX 与温度上报可能不同步**：二者周期不同（maxCd_ vs dfxInterval），取模判断独立（:103-104），同时到期时才重置 loopingTimes（:112-114），否则 loopingTimes 持续递增（可能溢出，但 int32_t 在实际间隔下溢出周期极长）。
- **reportTime_ 归零条件**：`ResetCount` 中 `reportTime_ == maxReportTime_` 才归零（thermal_hdf_timer.cpp:142），精确匹配而非取模，依赖 `TimerProviderCallback` 的 `reportTime_++`（:85）与 `maxReportTime_` 的精确性。

## 机制五：模拟节点机制

### 解决的问题
无真机温区或无真实限频节点的开发/测试环境如何构造完整的模拟数据通路，使温度采集与限频执行可在模拟模式下端到端运行。

### 触发时机
`ThermalInterfaceImpl::Init()` 中 `simulation_->NodeInit()`（thermal_interface_impl.cpp:100）创建模拟节点树；`SetSimluationFlag()` 从 base 配置读 `sim_tz` 决定是否启用模拟模式（:97、thermal_hdf_timer.cpp:57-71）。

### 执行流程
```plantuml
@startuml
participant IMPL as "ThermalInterfaceImpl"
participant SIM as "ThermalSimulationNode"
participant FS as "文件系统\n/data/service/el0/thermal/"
participant TIMER as "ThermalHdfTimer"
participant CFG as "ThermalHdfConfig"

IMPL -> SIM: NodeInit()\n(thermal_simulation_node.cpp:51)
SIM -> SIM: AddSensorTypeTemp()\n(:53)
loop 9 种传感器 (battery/charger/pa/ap/ambient/cpu/soc/shell/gpu)
  SIM -> FS: mkdir /sensor/{type}/\n(CreateNodeDir :71)
  SIM -> FS: create {type}/type, {type}/temp\n(CreateNodeFile :88)
  SIM -> FS: write type="{type}", temp="0"\n(WriteFile :141, :147)
end
SIM -> SIM: AddFanSensorNode()\n(:57)
SIM -> FS: mkdir /sensor/fan/ → create type, speed → write\n(:152-182)
SIM -> SIM: AddMitigationDevice()\n(:61)
loop 4 种设备 (cpu/charger/gpu/battery)
  SIM -> FS: mkdir /cooling/{device}/\n(:199-203)
  SIM -> FS: create freq/current/voltage → write "0"\n(:205-231)
end

IMPL -> TIMER: SetSimluationFlag()\n(thermal_interface_impl.cpp:97)
TIMER -> CFG: GetBaseConfig()->GetBaseItem()\n(thermal_hdf_timer.cpp:59)
TIMER -> TIMER: find "sim_tz" → StrToInt → isSim_\n(:64-66)
IMPL -> IMPL: mitigation_->SetFlag(isSim_)\n(thermal_interface_impl.cpp:113)
@enduml
```

### 数据流
模拟节点路径约定（thermal_simulation_node.cpp:43-49）：
- 传感器：`/data/service/el0/thermal/sensor/{type}/{type,temp}`，初值 type=类型名、temp=0。
- 风扇：`/data/service/el0/thermal/sensor/fan/{type,speed}`，初值 speed=0。
- 限频：`/data/service/el0/thermal/cooling/{cpu,charger,gpu,battery}/{freq,current,voltage}`，初值 0。

模拟模式启用后：
- 温度采集：XML polling sim 组的 `thermal_node path` 指向模拟 sensor 节点（thermal_hdi_config.xml:28-35），`ThermalZoneManager` 读这些路径获取模拟温度。
- 限频执行：`ThermalDeviceMitigation` 的 SIM_*_PATH 常量指向模拟 cooling 节点（thermal_device_mitigation.cpp:40-43），`flag_=true` 时 `IsolateCpu` 走 sim 组 isolate 路径。

### 边界与陷阱
- **sim_tz 默认值**：XML 默认 `sim_tz=1`（thermal_hdi_config.xml:19），即默认启用模拟模式；真机部署需改为 `sim_tz=0` 或通过产品配置覆盖。
- **sim_tz 未配置时 isSim_=0**：`SetSimluationFlag` 中 `find` 未找到 sim_tz 时 isSim_ 保持默认 0（thermal_hdf_timer.cpp:68-70），即默认非模拟模式。
- **节点创建幂等**：`CreateNodeDir`/`CreateNodeFile` 均先 access 检查存在性（thermal_simulation_node.cpp:70、:87），已存在则跳过。
- **fdsan 保护**：`CreateNodeFile`/`WriteFile` 均使用 fdsan 标签（:93-94、:242-244），与 ThermalDeviceMitigation 共享同一标签 `0XD002943`。
- **模拟节点与限频常量对齐**：`ThermalSimulationNode` 创建的 cooling 路径（`/cooling/cpu/freq` 等）必须与 `ThermalDeviceMitigation` 的 SIM_CPU_FREQ_PATH 等常量完全一致（thermal_device_mitigation.cpp:40-43），否则限频写入失败。
- **fan 模拟节点**：`AddFanSensorNode` 创建 fan/speed 节点（thermal_simulation_node.cpp:152-182），与 XML fan polling sim 组的 `thermal_node type="fan" path=".../fan/speed"` 对齐（thermal_hdi_config.xml:48）。

## 机制六：HDF 驱动注册

### 解决的问题
HDI 接口实现如何注册到 HDF 框架，使上层 Proxy 的 IPC 调用能正确路由到 `ThermalInterfaceImpl` 的方法。

### 触发时机
HDF 框架加载驱动库时（`libthermal_driver.so`），根据 `HDF_INIT` 注册的 `HdfDriverEntry` 调用 Bind → Init →（运行期）Dispatch。

### 执行流程
```plantuml
@startuml
participant HDF as "HDF 框架"
participant DRV as "thermal_interface_driver.cpp"
participant OBJ as "ObjectCollector"
participant FACTORY as "ThermalInterfaceImplGetInstance"
participant IMPL as "ThermalInterfaceImpl"

HDF -> DRV: HdfThermalInterfaceDriverBind(deviceObject)\n(thermal_interface_driver.cpp:60)
DRV -> DRV: new HdfThermalInterfaceHost\n(:64)
DRV -> DRV: 设 ioService.Dispatch/Open/Release\n(:70-72)
DRV -> FACTORY: IThermalInterface::Get(true)\n(:74)
FACTORY -> IMPL: new ThermalInterfaceImpl()\n(thermal_interface_impl.cpp:50)
IMPL -> IMPL: Init() 配置解析+组件创建\n(:55-115)
FACTORY --> DRV: serviceImpl (IThermalInterface*)

DRV -> OBJ: GetOrNewObject(serviceImpl, IThermalInterface::GetDescriptor())\n(:81-82)
OBJ --> DRV: sptr<IRemoteObject> stub

DRV -> DRV: deviceObject->service = &host->ioService\n(:89)

HDF -> DRV: HdfThermalInterfaceDriverInit(deviceObject)\n(:54)
DRV -> DRV: 仅日志，return HDF_SUCCESS\n(:56-57)

note over HDF,DRV: 运行期 IPC 到达时
HDF -> DRV: ThermalInterfaceDriverDispatch(client, cmdId, data, reply)\n(:33)
DRV -> DRV: CONTAINER_OF 取 host\n(:36)
DRV -> DRV: SbufToParcel(data→dataParcel, reply→replyParcel)\n(:42-49)
DRV -> DRV: host->stub->SendRequest(cmdId, dataParcel, replyParcel)\n(:51)
note right: stub (ThermalInterfaceStub)\n按 cmdId 分发到\nThermalInterfaceImpl 方法
@enduml
```

### 数据流
`g_thermalinterfaceDriverEntry`（moduleName="thermal_interface_service"，thermal_interface_driver.cpp:105-111）→ HDF 框架匹配设备 → `Bind` 创建 host → `IThermalInterface::Get(true)` 触发工厂 `ThermalInterfaceImplGetInstance`（:48-51）→ `ObjectCollector::GetOrNewObject` 包装为 stub → `deviceObject->service = &host->ioService` → 运行期 `Dispatch` 把 Sbuf 转 MessageParcel → `stub->SendRequest(cmdId)` → stub 按 cmdId 分发到 `ThermalInterfaceImpl` 的 9 个方法。

### 边界与陷阱
- **moduleName 精确匹配**：`"thermal_interface_service"`（thermal_interface_driver.cpp:107）必须与 HDF 设备配置（HCS）中的 moduleName 一致，否则驱动不被加载。
- **Bind 失败路径**：host 创建失败（:65-68）、serviceImpl 获取失败（:75-79）、stub 创建失败（:83-87）均 delete host 并返回 HDF_FAILURE。
- **Init 空实现**：`HdfThermalInterfaceDriverInit` 仅日志（:56-57），实际初始化在 `ThermalInterfaceImpl` 构造时完成（Bind 阶段已触发）。
- **SbufToParcel 失败检查**：Dispatch 中 data/reply 的 SbufToParcel 均检查返回值（:42-49），失败返回 `HDF_ERR_INVALID_PARAM`。
- **Release 只 delete host**：`HdfThermalInterfaceDriverRelease` 通过 CONTAINER_OF 取 host 后 delete（:101-102），stub 的 sptr 引用计数管理生命周期。
- **两个独立编译目标**：`libthermal_driver`（驱动入口，BUILD.gn:86-121，shlib_type="hdi"）与 `libthermal_interface_service_1.1`（接口实现，BUILD.gn:16-82）分离编译，driver 通过 `IThermalInterface::Get(true)` 动态加载 service 库。

## 机制七：DFX 事件上报与日志采集

### 解决的问题
温控是"慢故障"高发区（温度停更、限频未生效），需要结构化的温控日志文件与 HiSysEvent 数据量上报，支撑故障定位与容量规划。

### 触发时机
`ThermalHdfTimer::LoopingThreadEntry()` 按 DFX interval 取模触发 `ThermalDfx::DoWork()`（thermal_hdf_timer.cpp:105-107）。

### 执行流程
```plantuml
@startuml
participant TIMER as "ThermalHdfTimer\n(轮询线程)"
participant DFX as "ThermalDfx"
participant CFG as "ThermalHdfConfig"
participant UTILS as "ThermalHdfUtils"
participant SYSFS as "sysfs"
participant FILE as "日志文件\n/data/log/thermal/"
participant HISEVT as "HiSysEvent\n(FILEMANAGEMENT)"

TIMER -> DFX: DoWork()\n(thermal_dfx.cpp:548)
alt enable_
  DFX -> DFX: CreateLogFile()\n(:551)
  DFX -> DFX: PrepareWriteDfxLog()\n检查 outPath + enable_\n(:310-322)
  alt 首次 g_firstCreate
    DFX -> FILE: RemoveLogFile() 清理+扫描旧文件\n(:257-286)
    DFX -> FILE: CompressAllFile() 压缩未压缩文件\n(:288-308)
    DFX -> DFX: g_firstCreate = false\n(:338)
  end
  DFX -> FILE: 打开 thermal.000.{logTime}\n(:340-358)
  alt 文件空
    DFX -> FILE: WriteToEmptyFile\n写表头: timestamp + tracing titles\n(:377-397)
  end
  DFX -> CFG: GetTracingInfo()\n(:405)
  loop 每条 DfxTraceInfo
    DFX -> UTILS: ReadNode(info.valuePath)\n(:408)
    UTILS -> SYSFS: LoadStringFromFile\n(thermal_hdf_utils.cpp:47)
    SYSFS --> UTILS: 节点值
    UTILS --> DFX: value
    DFX -> FILE: 写时间 + 值（列宽对齐）\n(:411-419)
  end

  DFX -> DFX: CompressFile()\n(:552)
  DFX -> FILE: 检查文件大小 > 10MB ?\n(:224-231)
  alt 超 10MB
    DFX -> FILE: Compress() gzip 压缩\n(:237)
    DFX -> FILE: remove 原文件\n(:242)
    DFX -> DFX: g_saveLogFile 轮转\n(>10 个删最旧)\n(:246-252)
  end

  alt DATA_SIZE_HISYSEVENT_ENABLE
    DFX -> DFX: ReportDataHisysevent()\n(:554)
    DFX -> DFX: 首次 or 满 24h ?\n(:535-546)
    DFX -> HISEVT: WriteDataHisysevent()\n(:517)
    DFX -> HISEVT: HiSysEventWrite(FILEMANAGEMENT, USER_DATA_SIZE,\n  COMPONENT_NAME="drivers_peripheral_thermal",\n  PARTITION_NAME="/data",\n  REMAIN_PARTITION_SIZE, FILE_OR_FOLDER_PATH, FILE_OR_FOLDER_SIZE)\n(:523-529)
  end
end
@enduml
```

### 数据流
- **日志列定义**：XML `<tracing>` 段 `<node>` → `<title path="..." name="..."/>` + `<value path="..."/>` → `DfxTraceInfo{title, valuePath}`（thermal_hdf_config.cpp:213-248）→ `WriteToEmptyFile` 写表头（thermal_dfx.cpp:379-393）。
- **日志数据**：每条 DfxTraceInfo 的 valuePath → `ThermalHdfUtils::ReadNode(valuePath)` 读 sysfs → 写入日志行（thermal_dfx.cpp:407-418）。
- **日志路径**：`g_outPath` 来自 `XmlTraceConfig.outPath`（thermal_dfx.cpp:577），日志文件名 `thermal.000.{timestamp}`（:340）。
- **HiSysEvent**：`GetDeviceValidSize("/data")` 分区剩余 + `GetDirectorySize(g_outPath)` 日志目录大小 → `HiSysEventWrite(FILEMANAGEMENT, "USER_DATA_SIZE", ...)`（thermal_dfx.cpp:517-531），24 小时上报一次（:542-545）。

### 边界与陷阱
- **DATA_SIZE_HISYSEVENT_ENABLE 默认关闭**：thermal.gni:18 默认 `false`，BUILD.gn:61-64 条件编译，未启用时 `WriteDataHisysevent`/`ReportDataHisysevent` 为空实现（thermal_dfx.cpp:520、:553 的 `#ifdef` 门控）。
- **THERMAL_HITRACE_ENABLE 默认开启**：thermal.gni:19 默认 `true`，`CompressFile`/`CreateLogFile` 内有 `HitraceScopedEx` 打点（thermal_dfx.cpp:206-208、:326-328）。
- **系统参数动态调节**：`persist.thermal.log.enable/width/interval` 三参数经 `WatchParameter` 注册监听（thermal_dfx.cpp:569-574），`InfoChangedCallback` 分发到对应回调（:422-441），`width_` 最小 20（:446）、`interval_` 最小 100ms（:452）。
- **日志文件轮转**：最多 10 个压缩文件（`MAX_FILE_NUM=10`，thermal_dfx.cpp:52），超限删最旧（:246-251）；未压缩文件超 10MB 才压缩（:224-231）。
- **outPath 代码覆盖**：`ParseTracingNode` 硬编码 `outPath = "/data/vendor/log/thermal/thermal-log"`（thermal_hdf_config.cpp:202），但 `Init` 中 `g_outPath = config.outPath`（thermal_dfx.cpp:577）取的是代码值；XML 中 outpath="/data/log/thermal/thermal-log"（thermal_hdi_config.xml:52）与代码值不一致（待核实：运行时以代码硬编码值为准）。
- **参数 DAC 权限**：`persist.thermal.log.*` 归属 `power_host:power_host:504`（thermal.para.dac:14），只有 power_host 进程可写，thermal HDI 驱动运行在 thermal_host 进程（待核实：thermal_host 是否有写权限，或仅读+watch）。
- **g_firstCreate 静态全局**：首次 `CreateLogFile` 时清理旧文件（thermal_dfx.cpp:334-338），后续不重复清理；进程重启后重新触发首次清理。
