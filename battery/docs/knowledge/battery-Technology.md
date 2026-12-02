# drivers_peripheral_battery 技术机制

> 每个机制按"问题 → 触发时机 → 执行流程 → 数据流 → 边界与陷阱"展开。实体静态职责见 [battery-Entity.md](battery-Entity.md)，架构总览见 [architecture.md](architecture.md)。

## 机制一：uevent 监听与异步推送链路

### 解决的问题
内核 power_supply 驱动状态变化（充电/放电/电量变化/温度变化等）如何低延迟、事件驱动地进入用户态 HDI 层，并异步推送给上层 SA，而非依赖上层轮询。

### 触发时机
内核 power_supply 状态变化时经 netlink `NETLINK_KOBJECT_UEVENT` 广播 uevent 消息，BatteryThread 的 epoll 事件循环收到 ueventFd_ 可读事件后触发 UeventCallback（battery_thread.cpp:164）。充电状态下额外由 timer fd 周期触发（2 秒间隔，:108-116）。

### 执行流程
```plantuml
@startuml
participant KERN as "内核 power_supply\n(uevent 广播)"
participant EPOLL as "BatteryThread\nLoopingThreadEntry"
participant UCB as "UeventCallback"
participant PROV as "PowerSupplyProvider\n(provider_)"
participant CACHE as "g_batteryInfo\n(全局缓存)"
participant CB as "g_callback\n(IBatteryCallback)"

KERN -> EPOLL: netlink uevent msg\n(SUBSYSTEM=power_supply)
EPOLL -> EPOLL: epoll_wait → events\n(battery_thread.cpp:277)
EPOLL -> UCB: callbacks_[ueventFd_]\n(:285)
UCB -> UCB: recv(ueventFd_, msg, 2KB)\n(:168)
UCB -> UCB: MatchPowerUevent(msg)\n(:225 匹配 SUBSYSTEM=power_supply)
alt 匹配 SUBSYSTEM=power_supply
  UCB -> UCB: powerUevent = "SUBSYSTEM=power_supply"
else 匹配自定义 uevent 配置
  UCB -> UCB: CheckPowerUevent → powerUeventMap_ 正则匹配\n(:241-256)
end
UCB -> PROV: UpdateInfoByReadSysFile(&BatterydInfo)\n(:194)
PROV -> PROV: ParseCapacity/Voltage/Temperature/...\n(power_supply_provider.cpp:457-484)
PROV -> CACHE: CopyBatteryInfo → g_batteryInfo\n(:531-548)
PROV --> UCB: BatterydInfo 填充完毕
UCB -> UCB: 组装 BatteryInfo event\n(battery_thread.cpp:195-209)
UCB -> CB: g_callback->Update(event)\n(:212)
CB --> CB: 推送给 battery_manager SA
@enduml
```

### 数据流
netlink uevent msg（`SUBSYSTEM=power_supply` + POWER_SUPPLY_CAPACITY=xx 等 KV 对）→ BatterydInfo（16 字段，经 Parse* Assigner 或 UpdateInfoByReadSysFile 填充）→ BatteryInfo（HDI 结构体，字段拷贝 battery_thread.cpp:195-209）→ g_callback->Update 跨进程 IPC 推送。

### 边界与陷阱
- **g_callback 无锁竞态**：`g_callback` 是全局 `static sptr<IBatteryCallback>`（battery_thread.cpp:41），`InitCallback` 写入（:53-56）与 uevent 线程读取（:211-215）无锁保护，依赖 sptr 原子引用计数，但 Register 与 uevent 回调并发写 g_callback 存在竞态窗口——Register 在 mutex_ 锁内写 batteryCallback_ 并调 InitCallback 写 g_callback（battery_interface_impl.cpp:83-84），而 uevent 线程不加锁读 g_callback。
- **uevent 消息截断**：recv 长度 >= UEVENT_MSG_LEN(2KB) 时丢弃（:169），过大的 uevent 不会被处理。
- **provider_ 双实例**：BatteryThread::Init 创建独立 provider_（battery_thread.cpp:142-146），与 BatteryInterfaceImpl 的 powerSupplyProvider_ 是两个实例（battery_interface_impl.cpp:48），各自独立扫描 sysfs，不共享 fd 缓存。
- **epollInterval_ 语义**：充电状态（非 NONE/RESERVED）设 2000ms，否则 -1（纯 uevent 驱动，:108-116），但 UpdateWaitInterval 默认返回 HDF_FAILURE（:159-162），基类不提供 timer fd 注册——**timer fd 注册逻辑（SetTimerInterval）声明于头文件但 .cpp 未实现**，待核实（battery_thread.h:58 声明 SetTimerInterval，battery_thread.cpp 无对应实现）。
- **uevent 匹配优先级**：MatchPowerUevent 先匹配 `SUBSYSTEM=power_supply`（:228），再查 powerUeventMap_ 自定义配置（:232），二者命中其一即返回。

## 机制二：sysfs 读写与 fd 缓存机制

### 解决的问题
高频 HDI 查询（每秒可能数十次 Get* 调用）如何避免反复 open/read/close sysfs 文件的开销，同时保证数据实时性。

### 触发时机
HDI 同步查询方法（GetCapacity、GetVoltage 等 14 个）被上层调用时，经 PowerSupplyProvider::Parse* → ReadBatterySysfsToBuff → ReadSysfsFile 读取（power_supply_provider.cpp:752-945）；BatteryThread::UpdateBatteryInfo 走 UpdateInfoByReadSysFile 全量读取（:457-484）。

### 执行流程
```plantuml
@startuml
participant HDI as "HDI 方法\n(GetCapacity 等)"
participant PROV as "PowerSupplyProvider"
participant CACHE as "nodeCacheFiles_\n(fd 缓存表)"
participant SYSFS as "sysfs 文件"

HDI -> PROV: ParseCapacity(&capacity)\n(power_supply_provider.cpp:752)
PROV -> PROV: ReadBatterySysfsToBuff(capacityPath, buf)\n(:756)
PROV -> PROV: ReadSysfsFile(path, buf, size)\n(:284)
alt fd 已缓存
  PROV -> CACHE: find(path) → fd\n(:290-293)
  PROV -> SYSFS: pread(fd, buf, size-1, 0)\n(:297)
else fd 未缓存
  PROV -> SYSFS: open(path, O_RDONLY)\n(:307)
  PROV -> SYSFS: fdsan_exchange_owner_tag(fd)\n(:312)
  PROV -> SYSFS: read(fd, buf, size-1)\n(:313)
  PROV -> CACHE: insert(path, fd)\n(:322)
end
PROV -> PROV: buf[readSize]='\0' + Trim(buf)\n(:302-304/318-319)
PROV -> PROV: ParseInt(buf) → value\n(:761)
PROV --> HDI: *capacity = value\n(:762)
@enduml
```

### 数据流
sysfs 文件路径（如 `/sys/class/power_supply/battery/capacity`）→ fd 缓存查找 → pread/read 读取字符串 → Trim 去换行 → ParseInt/Assigner 转换 → int32_t 返回值。fd 缓存 key=路径字符串，value=int32_t fd（power_supply_provider.h:164）。

### 边界与陷阱
- **fd 缓存不过期**：nodeCacheFiles_ 一旦缓存永不淘汰，直到 PowerSupplyProvider 析构时统一 fdsan_close_with_tag（power_supply_provider.cpp:82-91）。若 sysfs 节点被内核重建（如重插电池），缓存的 fd 指向旧文件，pread 可能读到过期数据——ChangePath 会重建 provider 路径但不清 fd 缓存。
- **pread vs read**：缓存路径用 pread（偏移 0，:297），保证多次读取从文件头开始；非缓存路径用 read（:313），首次读取后 fd 加入缓存，后续走 pread 分支。
- **电压单位转换**：sysfs voltage_now 单位 μV，VoltageAssigner 除以 UVOL_TO_MVOL(1000) 转 mV（power_supply_provider.cpp:129），其余数值字段（capacity/temperature/chargeCounter 等）不做单位转换。
- **fd 缓存锁粒度**：ReadSysfsFile 内两段独立 lock_guard（读缓存 :289、写缓存 :321），中间 open+read 不持锁，多线程并发首次读同一路径时可能重复 open（但 insert 不会覆盖已有 key，多余的 fd 泄漏——**待核实：nodeCacheFiles_.insert 对已存在 key 不覆盖，重复 open 的 fd 不会被缓存也不被 close**）。
- **fdsan 标签统一**：所有 open 的 fd 统一打 `DRIVERS_PERIPHERAL_BATTERY_FDSAN_TAG(0XD002923)` 标签（:312、:1093），析构与 SetConfigByPath 写完均用 fdsan_close_with_tag 回收（:87、:1098、:1101）。

## 机制三：HDI 方法响应机制

### 解决的问题
上层 SA 经 HDI proxy 调用 21 个方法时，如何高效、安全地返回电池数据或下发控制指令，且每个方法有独立的错误处理与看门狗保护。

### 触发时机
上层 SA 调用 `IBatteryInterface::Get(true)` 获取 proxy 后，经 IPC 调用具体方法 → HDF Dispatch → stub->SendRequest → BatteryInterfaceImpl 对应方法（battery_interface_driver.cpp:31-54 → battery_interface_impl.cpp 各方法）。

### 执行流程
```plantuml
@startuml
participant SA as "battery_manager SA"
participant PROXY as "IBatteryInterface proxy"
participant DISP as "BatteryInterfaceDriverDispatch"
participant STUB as "battery_interface_stub"
participant IMPL as "BatteryInterfaceImpl"
participant PROV as "PowerSupplyProvider"
participant CFG as "BatteryConfig"

== 同步查询类（GetCapacity 等） ==
SA -> PROXY: GetCapacity()
PROXY -> DISP: SendRequest(cmdId, data, reply)\n(battery_interface_driver.cpp:53)
DISP -> STUB: SbufToParcel → stub->SendRequest\n(:44-53)
STUB -> IMPL: GetCapacity(capacity)\n(battery_interface_impl.cpp:113)
IMPL -> PROV: ParseCapacity(&capacity)\n(:115)
PROV --> IMPL: HDF_SUCCESS + capacity
IMPL --> SA: HDF_SUCCESS + capacity

== 全量查询类（GetBatteryInfo） ==
SA -> IMPL: GetBatteryInfo(info)\n(:201)
IMPL -> PROV: GetBatteryInfo()\n(:208)
PROV -> PROV: UpdateInfoByReadSysFile(&g_batteryInfo)\n(power_supply_provider.cpp:947-949)
IMPL -> IMPL: BatterydInfo → BatteryInfo 字段拷贝\n(:209-223)
IMPL --> SA: HDF_SUCCESS + info

== 控制下发类（SetBatteryConfig） ==
SA -> IMPL: SetBatteryConfig(sceneName, value)\n(:259)
IMPL -> IMPL: BatteryXCollie("Battery_SetBatteryConfig")\n(:261 看门狗)
IMPL -> CFG: GetChargeSceneConfigMap()\n(:268-269)
IMPL -> IMPL: find(sceneName) → setPath\n(:275-277)
IMPL -> PROV: SetConfigByPath(setPath, value)\n(:278)
PROV --> IMPL: HDF_SUCCESS
IMPL --> SA: HDF_SUCCESS
@enduml
```

### 数据流
HDI 方法分三类数据流：
1. **单项查询**（GetCapacity/Voltage/Temperature/HealthState/PluggedType/ChargeState/Present/Technology/TotalEnergy/CurrentAverage/CurrentNow/RemainEnergy，14 个）：HDI 方法 → PowerSupplyProvider::Parse* → ReadSysfsFile → sysfs 单节点 → 枚举/数值转换 → 返回。
2. **全量查询**（GetBatteryInfo）：→ PowerSupplyProvider::GetBatteryInfo → UpdateInfoByReadSysFile（调 14 个 Parse* + pluggedMaxCurrent/Voltage + technology）→ CopyBatteryInfo 写 g_batteryInfo → BatterydInfo→BatteryInfo 字段拷贝。
3. **控制下发**（SetChargingLimit/SetBatteryConfig/GetBatteryConfig/IsBatteryConfigSupported/ChangePath）：→ BatteryConfig 取配置路径 → PowerSupplyProvider::SetConfigByPath/GetConfigByPath/CheckPathExists/SetChargingLimit → sysfs 写入/读取。

### 边界与陷阱
- **GetBatteryInfo 不判 batteryCallback_**：GetBatteryInfo 只判 powerSupplyProvider_ 非空（battery_interface_impl.cpp:203），不依赖回调注册状态，可在 Register 前调用。
- **枚举转换失败返回值**：ParsePluggedType 返回 PLUGGED_TYPE_BUTT 时返回 HDF_ERR_NOT_SUPPORT（power_supply_provider.cpp:873-876），ParseHealthState/ParseChargeState 无此保护——枚举转换器找不到匹配串时返回默认值（UNKNOWN/RESERVED，:159/184），不报错。
- **SetBatteryConfig 看门狗**：SetBatteryConfig/GetBatteryConfig/IsBatteryConfigSupported 三处创建 BatteryXCollie 栈对象（battery_interface_impl.cpp:261/287/316），方法返回自动析构取消；但 hicollie 默认关闭（battery.gni:17），未启用时为空操作。
- **IsBatteryConfigSupported 的 type 分支**：type="dir" 走 CheckPathExists（access F_OK，:342）；type="file" 走 GetConfigByPath + expectValue 比对（:343-347）；其他 type 直接 value=false（:348-351）。
- **SetChargingLimit 拼接格式**：每条 ChargingLimit 拼为 `protocol value\n`（power_supply_provider.cpp:1066），多条拼成一个字符串写入同一节点，内核驱动需按行解析。

## 机制四：配置加载与三级兜底机制

### 解决的问题
不同产品的电池配置（充电限值路径、充电场景、指示灯、uevent 动作）差异如何通过配置文件而非代码分支实现，且保证产品级覆盖、厂商级兜底、默认级容错三级可用。

### 触发时机
BatteryInterfaceImpl::Init（battery_interface_impl.cpp:57）、PowerSupplyProvider::InitChargerSysfs（power_supply_provider.cpp:646）、BatteryThread::InitUevent（battery_thread.cpp:121）三处调用 BatteryConfig::ParseConfig，单例模式保证只解析一次（GetInstance，battery_config.h:55）。

### 执行流程
```plantuml
@startuml
participant CALLER as "调用方\n(Init/InitChargerSysfs/InitUevent)"
participant CFG as "BatteryConfig::GetInstance()"
participant CP as "config_policy\nGetOneCfgFile"
participant FS as "文件系统"
participant MEM as "内存模型"

CALLER -> CFG: ParseConfig()\n(battery_config.cpp:78)
CFG -> CP: GetOneCfgFile("etc/battery/battery_config.json")\n(:81)
alt config_policy 找到
  CP --> CFG: path = 产品级路径
else 未找到
  CP --> CFG: path = nullptr/空\n(:82-84)
end

CFG -> FS: 尝试 open charge_config.json\n(VENDOR_BATTERY_SPLIT_CONFIG_PATH :90)
alt charge_config.json 存在
  FS --> CFG: isOpen=true
  CFG -> CFG: ParseJsonStream → ParseConfSplit\n(charge_scene + uevent, :93-96)
  CFG -> FS: OpenFile(path) → open battery_config.json\n(:101)
  CFG -> CFG: ParseJsonStream → ParseConfInner\n(light + charger, :104-107)
else 不存在
  CFG -> FS: OpenFile(path) → open battery_config.json\n(:110)
  CFG -> CFG: ParseJsonStream → ParseConfInner + ParseConfSplit\n(:113-117)
end

CFG -> MEM: lightConfig_ / chargerConfig_ /\nchargeSceneConfigMap_ / ueventMap_\n(ParseConfInner :168 + ParseConfSplit :175)
CFG --> CALLER: true
@enduml
```

### 数据流
battery_config.json（light/temperature/soc/charger/charge_scene/uevent 六段）+ 可选 charge_config.json（charge_scene/uevent 拆分）→ cJSON_Parse → ParseConfInner（light→lightConfig_、charger→chargerConfig_）+ ParseConfSplit（charge_scene→chargeSceneConfigMap_、uevent→ueventMap_）→ 四组内存模型。键路径用 SplitKey 按 "." 分割（最多 5 层，battery_config.cpp:416-420），GetValue 逐层 cJSON_GetObjectItemCaseSensitive 查找（:422-446）。

### 边界与陷阱
- **拆分文件优先**：charge_config.json 存在时先解析其 charge_scene/uevent（:90-98），再解析主配置的 light/charger（:101-108）；不存在时合并解析主配置全部四段（:110-118）——**拆分文件只覆盖 charge_scene/uevent，light/charger 始终从主配置取**。
- **三级兜底链**：GetOneCfgFile（config_policy 产品覆盖）→ VENDOR_BATTERY_CONFIG_PATH（`/vendor/etc/battery/battery_config.json`，:30）→ 空路径（BATTERY_CONFIG_EXCEPTION_PATH=""，:32，OpenFile 内跳过空路径直接走 vendor，:154）。
- **路径安全校验**：ChargeSceneConfig 的 support/set/get 路径经 IsValidSysPath 用 realpath 解析后限定 `/sys`（前 4 字节 strncmp）或 `/data`（前 5 字节）前缀（:364-373），防止配置注入任意路径。
- **JSON 空解析保护**：ParseJsonStream 用 HdfBatteryJsonUtils::IsEmptyJsonParse 判空（:70），空 Object/Array/null 返回 nullptr 并 cJSON_Delete，避免下游解析空节点。
- **light rgb 打包**：rgb 三元组 [R,G,B] 打包为 uint32_t（R<<16 | G<<8 | B，:263-264），soc 二元组 [begin,end] 拆为 beginSoc/endSoc（:261-262），数组长度校验 MAX_SOC_RANGE=2 / MAX_RGB_RANGE=3（:237/248）。
- **uevent 配置正则匹配**：ueventMap_ 的 value 是 `vector<pair<正则式, 动作>>`，CheckPowerUevent 用 `std::regex_match` 匹配（battery_thread.cpp:247-248），配置中的正则语法需与 C++ std::regex 兼容。

## 机制五：HDF 驱动注册与 IPC 桥接机制

### 解决的问题
BatteryInterfaceImpl 是纯 C++ 对象（继承 IBatteryInterface），如何注册到 HDF 框架并对外发布为设备服务，使上层 SA 能经 HDI proxy 跨进程调用其方法。

### 触发时机
HDF 设备加载阶段（系统启动时），HDF 框架扫描 `.init` 段中 HDF_INIT 注册的 HdfDriverEntry，依次调用 Bind → Init → 发布服务。

### 执行流程
```plantuml
@startuml
participant HDF as "HDF 设备加载器"
participant DRV as "battery_interface_driver\n(g_batteryInterfaceDriverEntry)"
participant HOST as "HdfBatteryInterfaceHost\n{IDeviceIoService, stub}"
participant OC as "ObjectCollector"
participant IMPL as "BatteryInterfaceImpl\n(extern C GetInstance)"
participant SA as "上层 SA\nIBatteryInterface::Get(true)"

HDF -> DRV: Bind(deviceObject)\n(battery_interface_driver.cpp:61)
DRV -> HOST: new HdfBatteryInterfaceHost\n(:67)
DRV -> HOST: ioService.Dispatch = BatteryInterfaceDriverDispatch\n(:73)
DRV -> IMPL: IBatteryInterface::Get(true)\n(:77)
IMPL -> IMPL: BatteryInterfaceImplGetInstance()\n(battery_interface_impl.cpp:30)
IMPL -> IMPL: new BatteryInterfaceImpl + Init()\n(:33-38)
IMPL --> DRV: serviceImpl (BatteryInterfaceImpl*)
DRV -> OC: GetOrNewObject(serviceImpl, GetDescriptor())\n(:84)
OC --> DRV: sptr<IRemoteObject> stub
DRV -> HOST: stub = stub\n(:85)
DRV -> HDF: deviceObject->service = &ioService\n(:92)

HDF -> DRV: Init(deviceObject)\n(:56)
DRV --> HDF: HDF_SUCCESS (空实现)

== 上层调用 ==
SA -> OC: IBatteryInterface::Get(true)\n(proxy 获取)
SA -> HOST: proxy->GetCapacity()\n(IPC 请求)
HOST -> DRV: Dispatch(client, cmdId, data, reply)\n(:31)
DRV -> DRV: SbufToParcel(data, &dataParcel)\n(:44)
DRV -> DRV: SbufToParcel(reply, &replyParcel)\n(:48)
DRV -> HOST: stub->SendRequest(cmdId, *dataParcel, *replyParcel)\n(:53)
HOST -> IMPL: BatteryInterfaceImpl::GetCapacity\n(stub 分发)
IMPL --> SA: IPC reply
@enduml
```

### 数据流
HdfDriverEntry（moduleName=`battery_interface_service`）→ Bind 创建 HdfBatteryInterfaceHost → IBatteryInterface::Get(true) 触发 extern "C" 工厂创建 BatteryInterfaceImpl + Init → ObjectCollector 包装为 IPC stub → 挂到 deviceObject->service。上层 SA 经 IBatteryInterface::Get(true) 获取 proxy → IPC 请求 → HDF Dispatch → SbufToParcel → stub->SendRequest → BatteryInterfaceImpl 方法。

### 边界与陷阱
- **Bind 失败清理**：IBatteryInterface::Get(true) 返回 nullptr 时 delete hdfBatteryInterfaceHost 并返回 HDF_FAILURE（battery_interface_driver.cpp:78-82）；stub 创建失败同理（:86-90）。
- **Dispatch 不判 cmdId**：BatteryInterfaceDriverDispatch 透传 cmdId 给 stub->SendRequest（:53），由生成 stub 内部按 cmdId 分发到对应方法，Dispatch 层不做 cmdId 合法性校验。
- **双库分离**：libbattery_driver（仅 battery_interface_driver.cpp，shlib_type="hdi"）与 libbattery_interface_service_2.0（impl/provider/config/thread/utils）分离编译（interfaces/hdi_service/BUILD.gn:77 vs :16），driver 库依赖 service 库经 ObjectCollector 间接关联。
- **Init 空实现**：HdfBatteryInterfaceDriverInit 直接返回 HDF_SUCCESS（:56-59），所有初始化在 BatteryInterfaceImpl::Init 完成——HDF Init 回调不做任何事，实际初始化在 Bind 时经 Get(true) → GetInstance → Init 链路完成。
- **Release 只删 Host**：HdfBatteryInterfaceDriverRelease 经 CONTAINER_OF 取回 HdfBatteryInterfaceHost 并 delete（:96-105），不显式释放 BatteryInterfaceImpl 实例——实例由 ObjectCollector 生命周期管理。

## 机制六：sysfs 节点枚举与路径格式化机制

### 解决的问题
不同硬件平台的 power_supply 目录结构差异（节点名大小写、子目录名、节点归属）如何自动适配，使 Parse* 系列方法能正确定位各属性对应的 sysfs 文件。

### 触发时机
PowerSupplyProvider::InitPowerSupplySysfs（power_supply_provider.cpp:603）在 BatteryInterfaceImpl::Init（:54）和 BatteryThread::Init（battery_thread.cpp:145）时调用，以及 ChangePath（battery_interface_impl.cpp:109）重新扫描时。

### 执行流程
```plantuml
@startuml
participant INIT as "InitPowerSupplySysfs"
participant DIR as "/sys/class/power_supply\n(opendir + readdir)"
participant TRAV as "TraversalNode"
participant SUB as "CheckSubfolderNode\n(逐子目录扫描)"
participant MAP as "nodeNamePathMap_\n(16 预定义 key)"
participant FMT as "FormatSysfsPaths"
participant SYSFS as "BatterySysfsInfo\n(12 条路径)"

INIT -> DIR: opendir(path_)\n(:609)
loop readdir 遍历
  DIR -> INIT: entry (DT_DIR|DT_LNK)\n(:625)
  INIT -> INIT: nodeNames_.emplace_back(entry->d_name)\n(:630, 最多 MAX_SYSFS_SIZE=64)
end
INIT -> TRAV: TraversalNode()\n(:635)

TRAV -> MAP: 预插入 16 个空 key\n(type/online/capacity/voltage_now/...)\n(:667-682)
TRAV -> TRAV: 优先处理 "battery" 子目录\n(:686-692 erase)
TRAV -> TRAV: 优先处理 "Battery" 子目录\n(:694-702 erase)
TRAV -> SUB: 其余子目录逐个 CheckSubfolderNode\n(:704-706)

loop 每个子目录
  SUB -> DIR: opendir(path_/nodeName)\n(:718)
  loop readdir 遍历文件
    SUB -> MAP: 匹配 entry->d_name → 填入 nodeName\n(:738-747)
  end
end

TRAV --> INIT: nodeNamePathMap_ 填充完毕
INIT -> FMT: FormatSysfsPaths()\n(:636)
FMT -> SYSFS: 12 条路径格式化\n"{path_}/{nodeName}/{subNode}"\n(:258-281)
@enduml
```

### 数据流
`/sys/class/power_supply/` 子目录列表（nodeNames_）→ CheckSubfolderNode 逐目录扫描文件 → nodeNamePathMap_（节点名→所属子目录名，16 key）→ FormatSysfsPaths（`{path_}/{nodeNamePathMap_[subNode]}/{subNode}`）→ BatterySysfsInfo 12 条完整路径。

### 边界与陷阱
- **优先级：battery > Battery > 其他**：TraversalNode 先处理小写 "battery"（:686-692），再处理大写 "Battery"（:694-702），最后处理其余子目录（:704-706），保证标准电池目录优先填充 nodeNamePathMap_。
- **nodeNamePathMap_ 只填不覆盖**：CheckSubfolderNode 内 `if (nodeNamePathMap_[iter.first].empty())` 才填入（:744），已有值的 key 不覆盖——第一个包含该节点的子目录"占位"，后续子目录的同名节点被忽略。
- **type 节点排除 battery 子目录**：type 节点匹配时 `strcasecmp(path, "battery") != 0` 才填入（:739），电池子目录自身的 type 节点不计入 pluggedType 判定（type 用于充电器类型识别）。
- **InitBatteryPath 三级路径**：先检测 `/sys/class/power_supply/battery`（小写，:587-589），再检测 `/sys/class/power_supply/Battery`（大写，:593-597），都不存在则 InitDefaultSysfs 创建 mock 路径（:598），最后 InitChargerSysfs 创建充电限值文件（:600）。
- **MAX_SYSFS_SIZE=64 截断**：power_supply 子目录超过 64 个时只取前 64 个（:626-629），多出的被忽略并打日志 "too many power supply types"。
- **mock 路径创建**：无 sysfs 时 InitDefaultSysfs 在 `/data/service/el0/battery/` 下创建 battery/ohos_charger/ohos-fgu 三个 mock 目录及若干 mock 节点文件（:1022-1047），path_ 切换为 MOCK_POWER_SUPPLY_BASE_PATH（:1046）。无电池产品（IsBatterylessProduct）capacity 覆盖为 "100"（:999），有电池产品为 "11"（:1002）。

## 机制七：uevent 字符串解析与枚举转换机制

### 解决的问题
内核 uevent 消息以 `KEY=VALUE\0` 序列形式传输，sysfs 节点值以字符串形式存储（如 health="Good"、status="Charging"、type="USB"），如何高效解析为 BatterydInfo 结构体字段与标准枚举值。

### 触发时机
BatteryThread::UpdateBatteryInfo 走 UpdateInfoByReadSysFile 读取各 Parse* 方法（power_supply_provider.cpp:457-484）；ParseUeventToBatterydInfo 解析 uevent 原始消息（:486-529，由 BatteryAssigner 表驱动）；各 EnumConverter 在 ParseHealthState/ParseChargeState/ParsePluggedType/ParseChargeType 中被调用（:137-207、:387-411）。

### 执行流程
```plantuml
@startuml
participant UEV as "uevent 消息\n(KEY=VALUE\\0 序列)"
participant PARSE as "ParseUeventToBatterydInfo"
participant ASG as "BatteryAssigner 表\n(12 条)"
participant ENUM as "EnumConverter\n(4 个)"
participant INFO as "BatterydInfo"

PARSE -> ASG: static batteryAssigners[]\n{prefix, prefixLen, Assigner}\n(:488-502)
loop 遍历 msg 每个 \\0 分隔段
  PARSE -> ASG: strncmp(msg, prefix, prefixLen)\n(:506)
  alt 匹配到前缀
    ASG -> INFO: Assigner(msg+prefixLen, info)\n(:509)
    opt 需要 enum 转换
      ASG -> ENUM: HealthStateEnumConverter/ChargeStateEnumConverter\n(:137-185)
      ENUM -> ENUM: StringEnumMap[] 线性查找\n(:153-157/178-182)
      ENUM --> ASG: enumVal
    end
  end
end
PARSE -> INFO: 补充 pluggedType/pluggedMaxCurrent/Voltage/technology\n(:516-526)
PARSE -> INFO: CopyBatteryInfo → g_batteryInfo\n(:528)
@enduml
```

### 数据流
uevent `POWER_SUPPLY_CAPACITY=75\0POWER_SUPPLY_VOLTAGE_NOW=4123456\0...` → BatteryAssigner 表 12 条前缀匹配（BATTERY_KEY_CAPACITY 等，:45-56）→ Assigner 函数（CapacityAssigner 等，:112-237）→ BatterydInfo 字段。字符串枚举经 StringEnumMap 线性查找转换为 int32_t 枚举值。电压字段除以 1000 转 mV（VoltageAssigner :129）。

### 边界与陷阱
- **JEITA 规范映射**：HealthStateEnumConverter 中 "Warm"/"Cool" 映射为 BATTERY_HEALTH_GOOD、"Hot" 映射为 BATTERY_HEALTH_OVERHEAT（power_supply_provider.cpp:142-144，注释标注 JEITA specification），非直觉映射需注意。
- **PluggedType 映射宽松**：USB/USB_PD_DRP→USB；Mains/UPS/USB_ACA/USB_C/USB_CDP/USB_DCP/USB_HVDCP/USB_PD→AC（:389-400），多种 USB 子类型统一映射为 AC。
- **PluggedType 未匹配返回 BUTT**：找不到匹配串返回 PLUGGED_TYPE_BUTT（:401/410），ParsePluggedType 据此返回 HDF_ERR_NOT_SUPPORT（:873-876），其他枚举转换器返回默认值不报错。
- **ChargeType 数字映射**：charge_type 节点值为数字字符串 "0"~"6"（:189-197），而非英文名称，与其他枚举器的字符串匹配模式不同。
- **Assigner 表终止哨兵**：batteryAssigners[] 末尾 `{nullptr, 0, nullptr}`（:501），遍历时 `for (int32_t i = 0; batteryAssigners[i].prefix; ++i)` 靠 nullptr 终止。
- **uevent 消息分隔符**：msg 段间以 `\0` 分隔，`while (*msg++) {}` 跳到下一段（:513），末尾双 `\0` 标记消息结束（battery_thread.cpp:175-176）。
