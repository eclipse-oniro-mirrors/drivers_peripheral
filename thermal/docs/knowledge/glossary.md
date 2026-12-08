# drivers_peripheral_thermal 术语表

> 按拼音/字母排序。首次接触某个术语时先查此表，再按"读取"栏深入。架构总览见 [architecture.md](architecture.md)，业务背景见 [business-context.md](business-context.md)，实体详解见 [thermal-Entity.md](thermal-Entity.md)，机制展开见 [thermal-Technology.md](thermal-Technology.md)。

## 业务术语

| 术语 | 英文/标识符 | 含义 | 读取 |
|---|---|---|---|
| 风扇轮询 | polling name="fan" | XML 中独立于温度轮询的风扇数据采集组，按 interval 周期读 fan speed 并通过 IFanCallback 上报 | thermal_hdi_config.xml:39-50 |
| 限流 | ChargerRequest / SetBatteryCurrent | 充电电流限制，写 /sys/class/power_supply/battery/input_current_limited（实际）+ 模拟节点 | thermal_device_mitigation.cpp:132-143 |
| 限频 | CpuRequest / GpuRequest / SetCpuFreq / SetGpuFreq | CPU/GPU 最高频率限制，写 cooling 节点 | thermal_device_mitigation.cpp:40-41、:123-168 |
| 模拟模式 | sim_tz / isSim | XML base 段 sim_tz=1 时启用模拟模式，温度从模拟节点读取而非真实 sysfs，限频/隔离路径也走 sim 组 | thermal_hdi_config.xml:19、thermal_hdf_timer.cpp:57-71 |
| 缓解动作 | mitigation | 温控降频/限流/隔离等执行动作的总称，由 ThermalDeviceMitigation 承载 | thermal_device_mitigation.h:26 |
| 热区 | thermal zone | Linux thermal framework 的温区概念，sysfs 下 /sys/class/thermal/thermal_zoneN/，含 type 和 temp 节点 | thermal_zone_manager.cpp:41-42 |
| 热区类型替换 | replace | XML thermal_zone 的 replace 属性，允许将内核 type 名替换为上层约定 type（如 soc-thermal → soc） | thermal_hdi_config.xml:24、thermal_zone_manager.cpp:73-86 |
| 上报倍数 | multiple_ | group 的 interval 与 maxCd_ 的比值，决定该 group 每隔几个 maxCd_ 周期上报一次温度 | thermal_zone_manager.cpp:154、sensor_info_config.h:63 |
| 上报周期 | reportTime_ | 轮询线程的递增计数器，从 0 到 maxReportTime_ 循环，配合 multiple_ 判定上报时机 | thermal_hdf_timer.cpp:85、:140-146 |
| 温度单位 | 0.001℃ | sysfs thermal_zone/temp 返回值的单位，如 40000 表示 40℃，与 thermal_manager 约定一致 | thermal_zone_manager.cpp:189 |
| 温区号映射 | tznMap_ | type→thermal_zone 序号的映射表，InitThermalZoneSysfs 扫描 sysfs 建立 | thermal_zone_manager.cpp:67、:134 |
| CPU 核隔离 | IsolateCpu | 将指定数量的 CPU 核离线，写 isolate 节点，路径由 XML isolate 段配置 | thermal_device_mitigation.cpp:248-281 |
| 最大公约数 | maxCd_ | 所有 group interval 的 GCD，作为轮询线程的最小睡眠粒度 | thermal_zone_manager.cpp:131-162、thermal_hdf_utils.cpp:61-72 |
| 最大上报次数 | maxReportTime_ | 所有 group multiple_ 的最大值，reportTime_ 到此值后归零 | thermal_zone_manager.cpp:158、thermal_hdf_timer.h:64 |

## 技术标识

| 术语 | 含义 | 读取 |
|---|---|---|
| BaseInfoConfig | base 段配置容器，持有 vector<BaseItem> | base_info_config.h:35-43 |
| BaseItem | base 段单项 {tag, value}，支持 operator==(string) | base_info_config.h:26-33 |
| callbackInfo_ | 全局 HdfThermalCallbackInfo 缓存（static，实际未使用） | thermal_interface_impl.cpp:42 |
| CallbackOnEvent | 按 polling name 分发到 thermalCb_ 或 fanCb_ 的分发器 | thermal_zone_manager.cpp:215-228 |
| CollectCallbackInfo | 按 multiple_ 取模判断是否采集，逐温区读温度填充 callbackInfo | thermal_zone_manager.cpp:178-196 |
| DfxTraceInfo | tracing 段单项 {title, valuePath}，DFX 日志列定义 | thermal_hdf_config.h:40-43 |
| g_isHdiStart | 全局 bool，标记定时器线程是否已启动，防重入 | thermal_interface_impl.cpp:39、:241-247 |
| GroupMap | map<string, shared_ptr<SensorInfoConfig>>，polling 内的 group 映射 | thermal_hdf_config.h:51 |
| HdfThermalInterfaceHost | HDF 驱动宿主结构 {IDeviceIoService, sptr<IRemoteObject> stub} | thermal_interface_driver.cpp:27-30 |
| HdfThermalCallbackInfo | HDI 温度上报数据（info: vector<ThermalZoneInfo>），来自 drivers_interface_thermal V1_1 | thermal_hdf_timer.h:60-62 |
| IThermalCallback | 温度数据 HDI 回调接口，OnThermalDataEvent | thermal_zone_manager.h:25、:130 |
| IFanCallback | 风扇数据 HDI 回调接口，OnFanDataEvent | thermal_zone_manager.h:26、:131 |
| IsolateInfoConfig | isolate 段配置容器，持有 groupName_ + vector<IsolateNodeInfo> | isolate_info_config.h:32-46 |
| IsolateInfoMap | map<string, shared_ptr<IsolateInfoConfig>>，isolate group 映射 | thermal_hdf_config.h:87 |
| IsolateNodeInfo | isolate 段单项 {type, path} | isolate_info_config.h:27-30 |
| PollingMap | map<string, GroupMap>，polling 名到 group 映射的顶层容器 | thermal_hdf_config.h:52 |
| ReportedThermalData | 运行期温度采集项 {type, tempPath}，SensorInfoConfig::thermalDataList_ 的元素 | sensor_info_config.h:46-49 |
| SensorInfoConfig | 单 polling group 配置容器，持有 groupName_/interval_/xmlTzInfoList_/xmlTnInfoList_ + public multiple_/thermalDataList_ | sensor_info_config.h:51-70 |
| THERMAL_HILOG* | 日志宏族（F/E/W/I/D），module 取 COMP_HDI，域 0xD002943 | thermal_log.h:88-102 |
| ThermalDfx | 温控 DFX 单例，日志文件创建/压缩/轮转 + HiSysEvent + 系统参数监听 | thermal_dfx.h:33-72 |
| ThermalDeviceMitigation | 缓解动作执行器，CpuRequest/GpuRequest/ChargerRequest/IsolateCpu | thermal_device_mitigation.h:26-46 |
| ThermalHdfConfig | XML 配置解析单例，ThermalHDIConfigInit/ParseThermalHdiXMLConfig | thermal_hdf_config.h:49-98 |
| ThermalHdfTimer | 轮询线程调度器，LoopingThreadEntry + reportTime_ + DFX 节拍 | thermal_hdf_timer.h:35-68 |
| ThermalHdfUtils | 工具类（全 static），ReadNode/ReadNodeToInt/TrimStr/GetMaxCommonDivisor | thermal_hdf_utils.h:25-36 |
| ThermalInterfaceImpl | HDI 接口实现，继承 IThermalInterface，9 个 HDI 方法落地 | thermal_interface_impl.h:26-53 |
| ThermalInterfaceImplGetInstance | extern "C" 工厂函数，new ThermalInterfaceImpl() | thermal_interface_impl.cpp:48-51 |
| ThermalSimulationNode | 模拟节点创建器，在 /data/service/el0/thermal/ 下创建 sensor/cooling 节点树 | thermal_simulation_node.h:27-40 |
| ThermalZoneInfo | HDI 单温度项 {type: string, temp: int32_t}，来自 V1_1 thermal_types.h | thermal_zone_manager.cpp:187 |
| ThermalZoneManager | 温区管理核心，sysfs 枚举/温度采集/按 polling 分组上报 | thermal_zone_manager.h:46-136 |
| ThermalZoneSysfsPathInfo | 单温区 sysfs 路径信息 {name, temperturePath, typePath, fd} | thermal_zone_manager.h:32-37 |
| XMLThermal | XML 根节点属性 {version, product} | thermal_hdf_config.h:35-38 |
| XMLThermalNodeInfo | thermal_node 配置项 {type, path} | sensor_info_config.h:37-44 |
| XMLThermalZoneInfo | thermal_zone 配置项 {type, replace, isReplace} | sensor_info_config.h:27-35 |
| XmlTraceConfig | tracing 段 outpath 配置 {outPath} | thermal_hdf_config.h:45-47 |
| fdsan 标签 | DRIVERS_PERIPHERAL_THERMAL_FDSAN_TAG = 0XD002943，fd 操作防双重关闭 | thermal_device_mitigation.cpp:30、thermal_simulation_node.cpp:29 |

## 事件与配置

| 术语 | 含义 | 读取 |
|---|---|---|
| USER_DATA_SIZE | HiSysEvent STATISTIC 事件（FILEMANAGEMENT 域），上报温控日志目录大小与分区剩余空间，DATA_SIZE_HISYSEVENT_ENABLE 门控 | thermal.yaml:16-22、thermal_dfx.cpp:517-531 |
| persist.thermal.log.enable | 系统参数，控制温控 DFX 日志开关（默认 true） | thermal.para:14、thermal_dfx.cpp:65 |
| persist.thermal.log.interval | 系统参数，控制 DFX 日志采集间隔（默认 5000ms，最小 100ms） | thermal.para:15、thermal_dfx.cpp:66 |
| persist.thermal.log.width | 系统参数，控制 DFX 日志列宽（默认 20，最小 20） | thermal.para:16、thermal_dfx.cpp:67 |
| thermal.para | 系统参数默认值文件，安装到 /vendor/etc/param/ | etc/thermal.para、etc/BUILD.gn:17-23 |
| thermal.para.dac | 参数 DAC 权限文件，persist.thermal.log.* 归属 power_host:power_host:504 | etc/thermal.para.dac:14、etc/BUILD.gn:25-31 |
| thermal_hdi_config.xml | HDI 驱动配置文件（base/polling/tracing/isolate 四段），安装到 /vendor/etc/thermal_config/ | profile/thermal_hdi_config.xml、profile/BUILD.gn:16-22 |
| thermal.yaml | HiSysEvent schema 定义文件（FILEMANAGEMENT 域 USER_DATA_SIZE 事件） | thermal.yaml:14-22 |
