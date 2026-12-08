# drivers_peripheral_battery 实体清单

> 每个实体按"职责 → 代码位置 → 数据结构 → 接口 → 协作关系"展开，行号基于当前主干（git hash 7970145eb4e6ecba8d8fd65ef7bda19f97239c50）。总览见 [architecture.md](architecture.md)；跨实体运行机制见 [battery-Technology.md](battery-Technology.md)。

## 实体一：BatteryInterfaceDriver（HDF 驱动入口）

### 职责与能力
HDF 驱动入口实体，负责把 BatteryInterfaceImpl 实现注册到 HDF 框架并对外发布为 `battery_interface_service` 设备节点。通过 `HDF_INIT` 宏声明 `HdfDriverEntry`（moduleName=`battery_interface_service`，moduleVersion=1），Bind 回调创建 `HdfBatteryInterfaceHost` 容器（IDeviceIoService + IPC stub），Dispatch 回调把 HDF 协议的 HdfSBuf 转 IPC 的 MessageParcel 后透传给 stub。无独立 Init 逻辑（Init 回调直接返回 HDF_SUCCESS）。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/src/battery_interface_driver.cpp | 全部实现：HdfBatteryInterfaceHost 结构体 :25-28、Dispatch :31-54、Init :56-59、Bind :61-94、Release :96-105、g_batteryInterfaceDriverEntry :107-113、HDF_INIT :118 |

### 数据结构
- `HdfBatteryInterfaceHost`（:25-28）：`{struct IDeviceIoService ioService; sptr<IRemoteObject> stub}`，HDF 设备服务与 IPC stub 的绑定容器。
- `g_batteryInterfaceDriverEntry`（:107-113）：`HdfDriverEntry{moduleVersion=1, moduleName="battery_interface_service", Bind, Init, Release}`，HDF_INIT 宏展开为 `.init` 段注册。

### 接口清单
- `HdfBatteryInterfaceDriverBind`（:61）：创建 HdfBatteryInterfaceHost → 设置 Dispatch → `IBatteryInterface::Get(true)` 获取实现 → `ObjectCollector::GetOrNewObject` 创建 stub → 挂到 `deviceObject->service`。
- `BatteryInterfaceDriverDispatch`（:31）：`SbufToParcel` 双向转换 → `hdfBatteryInterfaceHost->stub->SendRequest(cmdId, ...)`。
- `HdfBatteryInterfaceDriverInit`（:56）：空实现，返回 HDF_SUCCESS。
- `HdfBatteryInterfaceDriverRelease`（:96）：CONTAINER_OF 取回 HdfBatteryInterfaceHost 并 delete。

### 协作关系
Bind 时 `IBatteryInterface::Get(true)` 触发 `BatteryInterfaceImplGetInstance` 工厂函数（battery_interface_impl.cpp:30-44）创建实例并 Init，再经 ObjectCollector 包装为 IPC stub。上游是 HDF 设备加载器；下游是上层 SA 经 `IBatteryInterface::Get(true)` 获取 proxy 后调用 HDI 方法。机制详见 [battery-Technology.md](battery-Technology.md) 机制五。

## 实体二：BatteryInterfaceImpl（HDI 接口实现主体）

### 职责与能力
`IBatteryInterface` V2_0 的实现类，落地全部 21 个 HDI 方法（battery_interface_impl.h:30-56）。编排三大组件：PowerSupplyProvider（sysfs 读写）、BatteryThread（uevent 监听）、BatteryConfig（配置管理）。管理回调注册/注销与死亡通知。Init 方法完成组件初始化序列（provider 创建→路径初始化→配置解析→线程创建→回调注入→线程启动）。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/include/battery_interface_impl.h | 类声明 :30-74，BatteryDeathRecipient 嵌套类 :58-66，成员 :68-73 |
| interfaces/hdi_service/src/battery_interface_impl.cpp | 工厂 :30-44、Init :46-73、Register :75-95、UnRegister :97-104、ChangePath :106-111、Get 系列 :113-199、GetBatteryInfo :201-226、SetChargingLimit :228-238、GetChargeType :240-257、SetBatteryConfig :259-283、GetBatteryConfig :285-312、IsBatteryConfigSupported :314-356、DeathRecipient 相关 :358-397 |

### 数据结构
成员即组件拓扑（battery_interface_impl.h:67-73）：
- `std::mutex mutex_`（:68）：注册/注销互斥锁。
- `std::unique_ptr<PowerSupplyProvider> powerSupplyProvider_`（:69）：sysfs 读写层。
- `std::unique_ptr<BatteryThread> loop_`（:70）：uevent 监听线程。
- `sptr<IBatteryCallback> batteryCallback_`（:71）：上层注册的回调。
- 匿名命名空间全局：`g_deathRecipient`（cpp:26）、`g_isHdiStart`（:27，atomic_bool 防重入）。
- 嵌套类 `BatteryDeathRecipient`（:58-66）：`wptr<BatteryInterfaceImpl> interfaceImpl_`，OnRemoteDied 调 UnRegister。

### 接口清单
- **生命周期**：Init :34（provider 创建+路径初始化+配置解析+线程创建+启动）、BatteryInterfaceImplGetInstance :30（extern "C" 工厂）。
- **回调管理**：Register(callback) :35（保存回调→InitCallback→创建 DeathRecipient→AddBatteryDeathRecipient→g_isHdiStart=true）、UnRegister :36（RemoveDeathRecipient→清空 callback→g_isHdiStart=false）。
- **路径管理**：ChangePath(path) :37（SetSysFilePath + InitPowerSupplySysfs 重扫）。
- **同步查询（14 方法）**：GetCapacity :38、GetTotalEnergy :39、GetCurrentAverage :40、GetCurrentNow :41、GetRemainEnergy :42、GetBatteryInfo :43、GetVoltage :44、GetTemperature :45、GetHealthState :46、GetPluggedType :47、GetChargeState :48、GetPresent :49、GetTechnology :50。
- **充电控制**：SetChargingLimit :51、GetChargeType :52。
- **场景化配置**：SetBatteryConfig :54、GetBatteryConfig :55、IsBatteryConfigSupported :56（均带 BatteryXCollie 护栏）。

### 协作关系
Init 链路（battery_interface_impl.cpp:46-73）：make_unique PowerSupplyProvider → InitBatteryPath + InitPowerSupplySysfs → BatteryConfig::ParseConfig → make_unique BatteryThread → InitCallback（若 callback 已存在）→ StartThread(this)。Register 时若 g_isHdiStart=false 则注入回调到线程并挂死亡通知（:82-92）。GetBatteryInfo 走 provider_->GetBatteryInfo() 全量读取（:208），其余 Get 系列走对应 Parse* 单项读取。SetChargingLimit/GetChargeType 从 BatteryConfig 取 ChargerConfig 路径（:231、:243）。配置方法从 BatteryConfig 取 ChargeSceneConfigMap（:268-269、:295-296、:324-325）。实体交互详见 [battery-Technology.md](battery-Technology.md) 机制二、三。

## 实体三：PowerSupplyProvider（sysfs 读写核心）

### 职责与能力
sysfs 层的唯一读写实体。负责 power_supply 目录枚举、节点路径格式化、电池属性解析（Parse* 系列 14 方法）、uevent 字符串解析、限值写入、场景配置读写、fd 缓存管理、mock 路径创建（无电池产品适配）。内部维护 BatterySysfsInfo 路径表、nodeNamePathMap_ 映射表、nodeCacheFiles_ fd 缓存表。通过 CopyBatteryInfo 写全局 g_batteryInfo 缓存。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/include/power_supply_provider.h | 类声明 :32-169，4 个枚举 :35-72，BatterySysfsInfo :107-122，私有方法 :124-168 |
| interfaces/hdi_service/src/power_supply_provider.cpp | 构造/析构 :76-91，ParseInt/Trim/Assigner 系列 :93-237，FormatPath/FormatSysfsPaths :239-282，ReadSysfsFile :284-326，GetPluggedTypeName :340-385，枚举转换器 :387-411、:137-207，UpdateInfoByReadSysFile :457-484，ParseUeventToBatterydInfo :486-529，CopyBatteryInfo :531-548，InitBatteryPath :585-601，InitPowerSupplySysfs :603-641，InitChargerSysfs :643-663，TraversalNode :665-707，CheckSubfolderNode :709-750，Parse* 系列 :752-951，mock 创建 :953-1047，SetChargingLimit :1049-1075，SetConfigByPath :1077-1105，GetConfigByPath :1107-1127，CheckPathExists :1129-1139 |

### 数据结构
- `BatterySysfsInfo batterySysfsInfo_`（h:122）：12 条 sysfs 路径 + uevent 路径。
- `std::vector<std::string> nodeNames_`（h:162）：power_supply 目录下子文件夹名列表。
- `std::map<std::string, std::string> nodeNamePathMap_`（h:163）：节点名→所属 power_supply 目录名映射（16 个预定义 key，:667-682）。
- `std::map<std::string, int32_t> nodeCacheFiles_`（h:164）：sysfs 文件 fd 缓存表（path→fd）。
- `std::string path_`（h:165）：sysfs 基路径，默认 `/sys/class/power_supply`（cpp:42、:78）。
- `int32_t index_`（h:166）：已枚举节点计数。
- `std::mutex mutex_`、`std::mutex nodeNamePathMapMutex_`（h:167-168）：fd 缓存锁与映射表锁。
- 全局 `BatterydInfo g_batteryInfo`（cpp:63）：电池信息缓存。
- 常量：`POWER_SUPPLY_BASE_PATH="/sys/class/power_supply"`（cpp:42）、`MOCK_POWER_SUPPLY_BASE_PATH="/data/service/el0/battery"`（:43）、`MAX_SYSFS_SIZE=64`（:35）、`MAX_BUFF_SIZE=128`（:36）。

### 接口清单
- **初始化**：InitPowerSupplySysfs :77（opendir + readdir 枚举 + TraversalNode + FormatSysfsPaths）、InitDefaultSysfs :78（创建 mock 路径）、InitChargerSysfs :79（从配置取路径 + CreateFile 创建限值文件）、InitBatteryPath :98（检测 sysfs 存在性 → 走真实/默认/mock 路径）、SetSysFilePath :97。
- **同步解析（14 方法）**：ParseCapacity :80、ParseTotalEnergy :81、ParseCurrentAverage :82、ParseCurrentNow :83、ParseRemainEnergy :84、ParseVoltage :85、ParseTemperature :86、ParseHealthState :87、ParsePluggedType :88、ParseChargeState :89、ParseChargeCounter :90、ParsePresent :91、ParseTechnology :92、ParseChargeType :93。
- **批量读取**：GetBatteryInfo :94（UpdateInfoByReadSysFile 全量）、UpdateInfoByReadSysFile :96（调 14 个 Parse* + pluggedMaxCurrent/Voltage + technology + CopyBatteryInfo）、ParseUeventToBatterydInfo :95（uevent 字符串解析）。
- **写入控制**：SetChargingLimit :99-100（按 type 选 currentPath/voltagePath，拼接 protocol+value 写入）、SetConfigByPath :102（O_TRUNC|O_WRONLY 写入）、GetConfigByPath :103（ReadBatterySysfsToBuff 读取）、CheckPathExists :104（access F_OK）。
- **私有工具**：ParseInt :124、Trim :125、12 个 Assigner :126-139（uevent 赋值函数）、4 个 EnumConverter :133/135/140/149（字符串→枚举）、ReadSysfsFile :146（fd 缓存 + pread）、ReadBatterySysfsToBuff :147、GetPluggedTypeName :148、PluggedTypeEnumConverter :149、FormatPath :144、FormatSysfsPaths :145、TraversalNode :142、CheckSubfolderNode :143、CreateFile :153、OverrideFile :154、CreateMock* 系列 :155-158、IsBatterylessProduct :161。

### 协作关系
由 BatteryInterfaceImpl::Init 创建（battery_interface_impl.cpp:48）并 InitBatteryPath + InitPowerSupplySysfs 初始化（:53-54）。HDI 方法经 PowerSupplyProvider 的 Parse* 读 sysfs（:115、:120、:125 等）。BatteryThread 也持有独立 provider_（battery_thread.h:66），在 Init 中创建（battery_thread.cpp:142-146）。枚举转换器与 HDI 枚举对齐（h:34/45/54/63 注释）。sysfs 读写机制详见 [battery-Technology.md](battery-Technology.md) 机制二；uevent 解析机制详见机制一。

## 实体四：BatteryConfig（配置管理单例）

### 职责与能力
配置管理实体，继承 NoCopyable（battery_config.h:34）。以单例模式（GetInstance + mutex_ + instance_）解析 `battery_config.json` 与可选 `charge_config.json` 拆分文件。用 cJSON 解析 light/charger/charge_scene/uevent 四段，产出 LightConfig 列表、ChargerConfig、ChargeSceneConfigMap、UeventMap 四组内存模型。支持三级配置路径兜底（config_policy → vendor → 空路径）。路径安全校验限制 `/sys` 与 `/data` 前缀。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/include/battery_config.h | 类声明 :34-86，LightConfig :36-40，ChargerConfig :42-46，ChargeSceneConfig :48-54，UeventMap :33，私有方法 :63-79，成员 :80-85 |
| interfaces/hdi_service/src/battery_config.cpp | 单例 :48-58，ParseJsonStream :60-76，ParseConfig :78-123，getter :125-143，DestroyInstance :145-149，OpenFile :151-166，ParseConfInner :168-173，ParseConfSplit :175-180，ParseChargerConfig :182-204，ParseLightConfig+SaveJsonResult :206-268，ParseChargeSceneConfig 系列 :270-373，ParseUeventConfig :375-414，SplitKey+GetValue :416-446 |

### 数据结构
- `LightConfig`（h:36-40）：`{int32_t beginSoc, endSoc, uint32_t rgb}`，rgb = R<<16 | G<<8 | B（cpp:263-264）。
- `ChargerConfig`（h:42-46）：`{string currentPath, voltagePath, chargeTypePath}`。
- `ChargeSceneConfig`（h:48-54）：`{string supportPath, type, expectValue, getPath, setPath}`。
- `UeventMap = map<string, vector<pair<string,string>>>`（h:33）：key=子系统名（如 "SUBSYSTEM=hw_power"），value={正则匹配式, 动作字符串}。
- 成员：`lightConfig_`（h:80，vector<LightConfig>）、`chargerConfig_`（h:81）、`chargeSceneConfigMap_`（h:82，map）、`ueventMap_`（h:85）。
- 静态：`instance_`（h:84，shared_ptr）、`mutex_`（h:83）。
- 常量：`BATTERY_CONFIG_PATH="etc/battery/battery_config.json"`（cpp:29）、`VENDOR_BATTERY_CONFIG_PATH`（:30）、`VENDOR_BATTERY_SPLIT_CONFIG_PATH="/vendor/etc/battery/charge_config.json"`（:31）、`MAX_DEPTH=5`/`MIN_DEPTH=1`（:41-42，键路径深度限制）。

### 接口清单
- **单例**：GetInstance :55（locked create）、DestroyInstance :56。
- **解析**：ParseConfig :57（三级兜底 + 拆分文件优先解析）。
- **getter**：GetLightConfig :58（vector<LightConfig>）、GetChargerConfig :59（ChargerConfig）、GetChargeSceneConfigMap :60（map）、GetUeventList :61（UeventMap）。
- **私有解析**：ParseConfInner :65（light + charger）、ParseConfSplit :66（charge_scene + uevent）、ParseLightConfig :67、ParseChargeSceneConfig :68 + IsValidChargeSceneConfig :69 + ParseChargeSceneSupport/Set/Get :70-72、ParseChargerConfig :74、ParseUeventConfig :75、ParseJsonStream :76、OpenFile :64、SplitKey :77 + GetValue :78、SaveJsonResult :79、IsValidSysPath :73。

### 协作关系
单例被三处调用 ParseConfig：BatteryInterfaceImpl::Init（battery_interface_impl.cpp:57）、PowerSupplyProvider::InitChargerSysfs（power_supply_provider.cpp:646）、BatteryThread::InitUevent（battery_thread.cpp:121）。BatteryInterfaceImpl::SetChargingLimit/GetChargeType 取 GetChargerConfig（:231、:243）；SetBatteryConfig/GetBatteryConfig/IsBatteryConfigSupported 取 GetChargeSceneConfigMap（:269、:296、:325）。BatteryThread::InitUevent 取 GetUeventList 填充 powerUeventMap_（battery_thread.cpp:122）。配置加载机制详见 [battery-Technology.md](battery-Technology.md) 机制四。

## 实体五：BatteryThread（uevent 监听线程）

### 职责与能力
epoll + netlink uevent 监听线程实体。通过 `NETLINK_KOBJECT_UEVENT` socket 接收内核 power_supply 事件，用 epoll 事件循环（含 uevent fd 与可选 timer fd）驱动 `UeventCallback`。回调内 recv uevent 消息 → MatchPowerUevent 匹配 SUBSYSTEM 或自定义 uevent 配置 → UpdateBatteryInfo 读 sysfs 全量数据 → 组装 BatteryInfo → g_callback->Update 推送。充电状态下启用 2 秒定时器周期刷新。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/hdi_service/include/battery_thread.h | 类声明 :37-70，EventType 枚举 :32-35，成员 :60-69 |
| interfaces/hdi_service/src/battery_thread.cpp | 析构 :43-51，InitCallback :53-56，OpenUeventSocket :58-88，RegisterCallback :90-106，UpdateEpollInterval :108-116，InitUevent :118-138，Init :140-157，UpdateWaitInterval :159-162，UeventCallback :164-183，UpdateBatteryInfo :185-223，MatchPowerUevent :225-239，CheckPowerUevent :241-256，LoopingThreadEntry :258-289，StartThread :291-295，Run :297-301 |

### 数据结构
- `int32_t ueventFd_`（h:61，初值 INVALID_FD=-1）：netlink socket fd。
- `int32_t epFd_`（h:62）：epoll 实例 fd。
- `int32_t epollInterval_`（h:63，初值 -1）：epoll_wait 超时，充电时 2000ms，否则 -1（纯 uevent 驱动）。
- `std::map<int32_t, Callback> callbacks_`（h:64-65）：fd→回调函数指针表（Callback = function<void(BatteryThread*, void*)>）。
- `std::unique_ptr<PowerSupplyProvider> provider_`（h:66）：线程独立 provider 实例。
- `UeventMap powerUeventMap_`（h:67）：uevent 配置映射表。
- `std::unique_ptr<std::thread> batteryThread_`（h:68）：工作线程。
- `std::atomic_bool isRunning_`（h:69，初值 true）：运行标志。
- 全局 `static sptr<IBatteryCallback> g_callback`（cpp:41）。
- 常量：`UEVENT_BUFF_SIZE=64*1024`（:34）、`UEVENT_MSG_LEN=2*1024`（:36）、`TIMER_FAST_SEC=2`（:37）、`SEC_TO_MSEC=1000`（:38）、`POWER_SUPPLY="SUBSYSTEM=power_supply"`（:39）。

### 接口清单
- **生命周期**：StartThread(service) :41（Init + Run）、InitCallback(callback) :42（写 g_callback）。
- **线程入口**：LoopingThreadEntry(arg) :44（epoll_wait 事件循环 → CycleMatters → HandleStates → callbacks 分发）、Run(service) :45（make_unique thread + setname "battery_thread"）。
- **事件处理**：UeventCallback(service) :57（recv → MatchPowerUevent → UpdateBatteryInfo）、UpdateBatteryInfo(service, powerUevent) :46（组装 BatteryInfo → g_callback->Update）、MatchPowerUevent(msg, powerUevent) :53（匹配 SUBSYSTEM=power_supply 或 CheckPowerUevent）、CheckPowerUevent(msg, powerUevent) :54（powerUeventMap_ 正则匹配）。
- **可覆盖钩子**：HandleStates() :47（空默认）、UpdateWaitInterval() :48（默认返回 HDF_FAILURE）、CycleMatters() :50（空默认）、UpdateEpollInterval(chargeState) :49（充电状态设 2000ms，否则 -1）。
- **私有工具**：OpenUeventSocket :52（socket + setsockopt + bind）、Init :55（provider 创建 + epoll_create1 + InitUevent）、InitUevent :56（ParseConfig + GetUeventList + OpenUeventSocket + RegisterCallback）、RegisterCallback(fd, et) :59（epoll_ctl EPOLL_CTL_ADD）、SetTimerInterval :58。

### 协作关系
由 BatteryInterfaceImpl::Init 创建（battery_interface_impl.cpp:59）并 StartThread(this) 启动（:70）。Register 时 InitCallback 注入 g_callback（:66/84）。线程内 provider_ 独立于 BatteryInterfaceImpl 的 provider_（各自 make_unique，battery_thread.cpp:142 vs battery_interface_impl.cpp:48）。epoll 事件循环驱动 UeventCallback → UpdateBatteryInfo → g_callback->Update 推送给上层 SA。uevent 监听机制详见 [battery-Technology.md](battery-Technology.md) 机制一。

## 实体六：BatterydInfo（电池信息数据结构）

### 职责与能力
电池信息的统一内部表示结构体，16 个字段覆盖全部电池属性。作为 PowerSupplyProvider 解析产物的容器（Parse* 系列写入、ParseUeventToBatterydInfo 批量写入、UpdateInfoByReadSysFile 全量写入），全局实例 `g_batteryInfo` 作为缓存供 GetBatteryInfo 返回。注释标注 "Keep it same as the inner kit battery_info.h"（interfaces/include/batteryd_api.h:21），与上层 SA 的 BatteryInfo 字段一一对应。

### 代码位置
| 文件 | 内容 |
|---|---|
| interfaces/include/batteryd_api.h | 结构体定义 :22-39 |

### 数据结构
```
struct BatterydInfo {
    int32_t capacity_;          // :23 电量百分比
    int32_t voltage_;           // :24 电压(mV，sysfs μV/1000)
    int32_t temperature_;       // :25 温度(0.1℃)
    int32_t healthState_;       // :26 健康状态枚举
    int32_t pluggedType_;       // :27 插入类型枚举
    int32_t pluggedMaxCurrent_; // :28 最大充电电流
    int32_t pluggedMaxVoltage_; // :29 最大充电电压
    int32_t chargeState_;       // :30 充电状态枚举
    int32_t chargeCounter_;     // :31 充电计数
    int32_t totalEnergy_;       // :32 总能量
    int32_t curAverage_;        // :33 平均电流
    int32_t curNow_;            // :34 当前电流
    int32_t remainEnergy_;      // :35 剩余能量
    int8_t present_;            // :36 电池在场标志
    std::string technology_;    // :37 技术类型(Li-ion等)
    std::string uevent_;        // :38 uevent 原始字符串
};
```
全局实例 `g_batteryInfo`（power_supply_provider.cpp:63）。

### 接口清单
纯数据结构，无方法。写入方：PowerSupplyProvider 的 Parse* Assigner 系列（:112-237）、UpdateInfoByReadSysFile（:457-484）、ParseUeventToBatterydInfo（:486-529）、CopyBatteryInfo（:531-548）。读取方：GetBatteryInfo（:947-951 返回 g_batteryInfo）、BatteryThread::UpdateBatteryInfo（battery_thread.cpp:188-209 组装为 BatteryInfo event）。

### 协作关系
PowerSupplyProvider 解析 sysfs/uevent 后经 CopyBatteryInfo 写入 g_batteryInfo（:531-548）；GetBatteryInfo 经 UpdateInfoByReadSysFile 刷新后返回（:947-951）；BatteryThread::UpdateBatteryInfo 从 provider_ 读取后组装为 HDI BatteryInfo 推送（battery_thread.cpp:194-209）。字段拷贝映射见 battery_interface_impl.cpp:209-223（BatterydInfo→BatteryInfo）与 battery_thread.cpp:195-209。

## 实体七：BatteryXCollie（看门狗封装）

### 职责与能力
HDI 方法入口的看门狗护栏封装类。构造时调 `HiviewDFX::XCollie::SetTimer` 设定超时定时器（默认 5 秒），析构时 CancelTimer 取消。用于防止 HDI 方法长时间阻塞无响应导致系统卡死。HICOLLIE_ENABLE 宏门控——未启用时构造/析构为空操作（id_=-1），不影响调用方逻辑。

### 代码位置
| 文件 | 内容 |
|---|---|
| utils/include/battery_xcollie.h | 类声明 :25-38，XCOLLIE_DEFAULT_TIMEOUT_SECONDS=5 :27 |
| utils/battery_xcollie.cpp | 构造 :25-37，析构 :39-42，CancelBatteryXCollie :44-53 |

### 数据结构
- `int32_t id_`（h:35）：XCollie 定时器 ID（HICOLLIE_ENABLE 时有效，否则 -1）。
- `std::string logTag_`（h:36）：日志标签（如 "Battery_SetBatteryConfig"）。
- `bool isCanceled_`（h:37）：取消标志，防重复 CancelTimer。
- `XCOLLIE_DEFAULT_TIMEOUT_SECONDS = 5`（h:27）：默认超时。

### 接口清单
- `BatteryXCollie(logTag, timeoutSeconds=5)`（h:29）：构造即 SetTimer（flag = XCOLLIE_FLAG_LOG | XCOLLIE_FLAG_RECOVERY，cpp:31）。
- `~BatteryXCollie()`（h:30）：析构即 CancelBatteryXCollie。
- `CancelBatteryXCollie()`（h:33，private）：CancelTimer + isCanceled_=true。

### 协作关系
在 BatteryInterfaceImpl 的 SetBatteryConfig（:261）、GetBatteryConfig（:287）、IsBatteryConfigSupported（:316）三处以栈对象形式创建（"Battery_SetBatteryConfig" 等 tag），方法返回自动析构取消。HICOLLIE_ENABLE 由 battery.gni 的 `drivers_peripheral_battery_feature_hicollie` 开关控制（默认 false，battery.gni:17），BUILD.gn 条件分支定义该宏（interfaces/hdi_service/BUILD.gn:58-61）。编译为 libbattery_interface_service_2.0 的一部分（sources 含 battery_xcollie.cpp，:30）。

## 实体八：HdfBatteryJsonUtils（cJSON 校验工具）

### 职责与能力
cJSON 节点校验工具命名空间，提供 5 个 inline 函数统一 JSON 节点类型与有效性判断，避免各处裸调 cJSON 判断函数造成不一致。BatteryConfig 的全部 JSON 解析路径均经此工具校验。

### 代码位置
| 文件 | 内容 |
|---|---|
| utils/include/hdf_battery_json_utils.h | 命名空间 :24-50，5 个 inline 函数 |

### 数据结构
无成员，纯函数集合。

### 接口清单
- `IsEmptyJsonParse(jsonValue)`（:25-29）：null 或空 Object（child==nullptr）或空 Array（size==0）。
- `IsValidJsonObject(jsonValue)`（:31-34）：非空且 cJSON_IsObject。
- `IsValidJsonString(jsonValue)`（:36-39）：非空且 cJSON_IsString 且 valuestring!=nullptr。
- `IsValidJsonNumber(jsonValue)`（:41-44）：非空且 cJSON_IsNumber。
- `IsValidJsonArray(jsonValue)`（:46-49）：非空且 cJSON_IsArray。

### 协作关系
BatteryConfig::ParseJsonStream 用 IsEmptyJsonParse 判空（battery_config.cpp:70）；ParseChargerConfig/ParseLightConfig/ParseChargeSceneConfig/ParseUeventConfig 全量使用 IsValidJsonObject/IsValidJsonString/IsValidJsonNumber/IsValidJsonArray 做节点校验（:184、:208、:233、:272、:304-313、:326、:341、:354、:402）。头文件 include_dirs 声明在 BUILD.gn（interfaces/hdi_service/BUILD.gn:27 `"../../utils/include"`）。

## 实体九：battery_log.h（日志宏与域/标签系统）

### 职责与能力
统一日志输出基础设施。定义 4 个日志标签（COMP_HDI/COMP_DRV/FEATURE_BATT_INFO/LABEL_TEST）与对应域 ID，封装 HILOG_IMPL 为 BATTERY_HILOGF/E/W/I/D 五级宏。所有 #ifdef undef 防重复定义。

### 代码位置
| 文件 | 内容 |
|---|---|
| utils/include/battery_log.h | 域/标签枚举 :53-70，标签表 :77-82，域表 :89-94，5 级宏 :96-110 |

### 数据结构
- `BatteryManagerLogLabel`（h:53-64）：COMP_HDI=0、COMP_DRV=1、FEATURE_BATT_INFO=2、LABEL_TEST=3、LABEL_END。
- `BatteryManagerLogDomain`（h:66-70）：DOMAIN_HDI=0xD002923、DOMAIN_TEST=0xD000F00、DOMAIN_END=0xD002940。
- `BATTERY_LABEL_TAG[LABEL_END]`（h:77-82）：标签→字符串映射（"BatteryHdi"/"BatteryDrv"/"BatteryInfo"/"BatteryTest"）。
- `BATTERY_LABEL_DOMAIN[LABEL_END]`（h:89-94）：标签→域 ID 映射（前三者 DOMAIN_HDI，LABEL_TEST→DOMAIN_TEST）。

### 接口清单
5 级日志宏（h:96-110）：`BATTERY_HILOGF/E/W/I/D(domain, format, ...)`，展开为 `HILOG_IMPL(LOG_CORE, LOG_LEVEL, BATTERY_LABEL_DOMAIN[domain].domainId, BATTERY_LABEL_TAG[domain].tag, ##__VA_ARGS__)`。

### 协作关系
全仓统一使用（battery_interface_impl.cpp:50/68/79/88…、power_supply_provider.cpp:244/299/309…、battery_thread.cpp:45/70/126…、battery_xcollie.cpp:35/51）。domain 参数取枚举值（COMP_HDI 用于框架日志、FEATURE_BATT_INFO 用于业务信息日志、COMP_DRV 用于内核 kmsg 日志、LABEL_TEST 用于测试）。敏感字段用 `%{public}` 标可见性（编码规范见 [coding-standards.md](coding-standards.md)）。
