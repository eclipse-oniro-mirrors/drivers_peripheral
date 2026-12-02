# drivers_peripheral_thermal 编码规范

> 从现有代码归纳，修改代码前先对齐本节。通用背景见 [business-context.md](business-context.md)，架构见 [architecture.md](architecture.md)，术语见 [glossary.md](glossary.md)，实体见 [thermal-Entity.md](thermal-Entity.md)。

## 命名规范

| 项 | 约定 | 示例 |
|---|---|---|
| 类/结构体 | PascalCase | `ThermalInterfaceImpl`（thermal_interface_impl.h:26）、`ThermalZoneManager`（thermal_zone_manager.h:46）、`ThermalHdfConfig`（thermal_hdf_config.h:49） |
| 结构体（数据） | PascalCase | `BaseItem`（base_info_config.h:26）、`XMLThermalZoneInfo`（sensor_info_config.h:27）、`IsolateNodeInfo`（isolate_info_config.h:27） |
| 成员变量 | trailing underscore | `bastList_`（base_info_config.h:42）、`interval_`（sensor_info_config.h:67）、`flag_`（thermal_device_mitigation.h:44）、`isRunning_`（thermal_hdf_timer.h:66） |
| 函数/方法 | PascalCase（公有）/ camelCase（私有局部） | 公有 `SetCpuFreq`（thermal_interface_impl.h:31）、`UpdateThermalZoneData`（thermal_zone_manager.h:112）；私有 `StartTimerThread`（thermal_interface_impl.h:50） |
| 常量 | `const` + UPPER_SNAKE | `SIM_CPU_FREQ_PATH`（thermal_device_mitigation.cpp:40）、`THERMAL_ZONE_TEMP_PATH`（thermal_zone_manager.cpp:41）、`DEFAULT_POLLING_INTERVAL`（thermal_hdf_config.cpp:29） |
| constexpr | `constexpr` + UPPER_SNAKE | `MAX_FILE_NUM`（thermal_dfx.cpp:52）、`DEFAULT_WIDTH`（thermal_dfx.cpp:58）、`INVALID_NUM`（thermal_hdf_utils.cpp:30） |
| 全局/静态 | `g_` 前缀 | `g_isHdiStart`（thermal_interface_impl.cpp:39）、`g_thermalinterfaceDriverEntry`（thermal_interface_driver.cpp:105）、`g_firstReport`（thermal_dfx.cpp:69）、`g_saveLogFile`（thermal_dfx.cpp:71） |
| 静态成员指针 | `static` + trailing underscore | `theramalCb_`、`callbackInfo_`、`hdfTimer_`、`simulation_`、`mitigation_`、`thermalZoneMgr_`（thermal_interface_impl.cpp:41-46） |
| 名空间 | `OHOS::HDI::Thermal::V1_1` | 全仓统一（thermal_interface_impl.cpp:31-34 等） |
| 枚举 | PascalCase | `EventType { EVENT_UEVENT_FD, EVENT_TIMER_FD }`（thermal_hdf_timer.h:31-34） |
| 宏定义 | UPPER_SNAKE | `#define HDF_LOG_TAG ThermalDeviceMitigation`（thermal_device_mitigation.cpp:31）、`#define DRIVERS_PERIPHERAL_THERMAL_FDSAN_TAG 0XD002943`（thermal_device_mitigation.cpp:30） |
| 类型别名 | PascalCase + using | `GroupMap`（thermal_hdf_config.h:51）、`PollingMap`（thermal_hdf_config.h:52）、`IsolateInfoMap`（thermal_hdf_config.h:87） |

**注意**：thermal_interface_impl.cpp:41 的 `theramalCb_` 存在拼写错误（应为 `thermalCb_`），但该全局变量实际未被使用（温度回调经 `ThermalZoneManager::thermalCb_` 管理，thermal_zone_manager.h:130），属历史遗留。

## 头文件与依赖

- **HDI 接口版本**：统一依赖 V1_1，头文件引用 `"v1_1/ithermal_interface.h"`（thermal_interface_impl.h:20）、`"v1_1/thermal_types.h"`（thermal_zone_manager.h:24）、`"v1_1/ithermal_callback.h"`（thermal_zone_manager.h:25）、`"v1_1/ifan_callback.h"`（thermal_zone_manager.h:26）；版本由 `drivers_interface_thermal` 仓主导，本仓只消费，禁止降版本或直接引用 v1_0（AGENTS.md:157）。
- **内部依赖**：所有头文件位于 `interfaces/hdi_service/include/`，实现文件位于 `interfaces/hdi_service/src/`，BUILD.gn 的 `include_dirs = [ "include" ]`（BUILD.gn:24）。
- **XML 解析**：依赖 `libxml2`（`<libxml/xpath.h>`、`<libxml/tree.h>`、`<libxml/parser.h>`，thermal_hdf_config.h:23-25），外部依赖 `libxml2:libxml2`（BUILD.gn:47）。
- **文件操作**：读取 sysfs 用 `LoadStringFromFile`（file_ex.h，thermal_hdf_utils.cpp:20、:47）；目录操作用 `ForceCreateDirectory`（directory_ex.h，thermal_dfx.cpp:29）。
- **安全函数**：统一用 `securec.h` 的 `sprintf_s`/`snprintf_s`/`memcpy_s`（thermal_zone_manager.cpp:26、:60、thermal_device_mitigation.cpp:25），外部依赖 `bounds_checking_function:libsec_shared`（BUILD.gn:54，由 `c_utils` 开关门控）。
- **字符串工具**：用 `string_ex.h` 的 `StrToInt`/`TrimStr`（thermal_hdf_config.cpp:22、:152、thermal_hdf_utils.cpp:22），不自造转换函数。
- **新增仓外依赖**必须同步 bundle.json 的 deps.components（bundle.json:25-38）与 thermal.gni part 检测。

## IPC 与智能指针

- **HDF 驱动中的 sptr 用法**：`HdfThermalInterfaceHost` 持有 `OHOS::sptr<OHOS::IRemoteObject> stub`（thermal_interface_driver.cpp:29），由 `ObjectCollector::GetInstance().GetOrNewObject(serviceImpl, IThermalInterface::GetDescriptor())` 创建（thermal_interface_driver.cpp:81-82），包装实现实例为 IPC stub。
- **HDI 回调对象一律 sptr**：`IThermalCallback`/`IFanCallback` 均以 `sptr<>` 传递和存储（thermal_interface_impl.h:41、:45，thermal_zone_manager.h:130-131），SetThermalEventCb/SetFanEventCb 接收 `const sptr<IThermalCallback>&`（thermal_zone_manager.h:71、:86）。
- **内部组件用 shared_ptr**：`ThermalHdfConfig` 的 `baseConfig_`（`shared_ptr<BaseInfoConfig>`，thermal_hdf_config.h:92）、PollingMap 中的 `shared_ptr<SensorInfoConfig>`（thermal_hdf_config.h:51）、IsolateInfoMap 中的 `shared_ptr<IsolateInfoConfig>`（thermal_hdf_config.h:87）；`ThermalInterfaceImpl::Init()` 创建的 5 个全局组件均为 `static std::shared_ptr<>`（thermal_interface_impl.cpp:42-46）。
- **工厂函数**：`extern "C" IThermalInterface *ThermalInterfaceImplGetInstance(void)` 返回裸指针 `new (std::nothrow) ThermalInterfaceImpl()`（thermal_interface_impl.cpp:48-51），由 `IThermalInterface::Get(true)` 获取并管理生命周期。
- **RAII 管理资源**：XML 文档用 `std::unique_ptr<xmlDoc, decltype(&xmlFreeDoc)>`（thermal_hdf_config.cpp:48-49）；zlib 用 `std::unique_ptr<gzFile_s, decltype(&gzclose)>`（thermal_dfx.cpp:175）；线程用 `std::unique_ptr<std::thread>`（thermal_hdf_timer.h:67）。

## 错误处理与日志

### 错误码

- 返回值统一 `int32_t`，成功 `HDF_SUCCESS`（0），失败返回具体 HDF 错误码（`HDF_FAILURE`、`HDF_ERR_INVALID_PARAM`、`HDF_ERR_IO`、`HDF_ERR_INVALID_OBJECT`），不用裸 -1。
- 输入校验：`freq <= 0` / `current <= 0` / `num <= 0` 直接返回 `HDF_FAILURE`（thermal_interface_impl.cpp:119、:135、:151、:176）；空指针检查 `thermalZoneMgr_ == nullptr || callbackObj == nullptr`（thermal_interface_impl.cpp:192、:214）。
- XML 解析失败：`xmlReadFile` 返回 nullptr 时返回 `HDF_ERR_INVALID_OBJECT`（thermal_hdf_config.cpp:50-53）。
- sysfs 节点不存在：`access(path.c_str(), 0) != NUM_ZERO` 时返回 `HDF_FAILURE`（thermal_device_mitigation.cpp:103、:175）。

### 日志

- 日志宏定义在 `thermal_log.h`，共 5 级：`THERMAL_HILOGF/E/W/I/D(module, format, ...)`（thermal_log.h:88-102），module 取 `COMP_HDI`（thermal_log.h:54）。
- 日志域 `DOMAIN_HDI = 0xD002943`（thermal_log.h:62），标签 `"ThermalHdi"`（thermal_log.h:73）；调试时 `hilog -bD -D 0xD002943` 开启（AGENTS.md:183）。
- 格式化约定：数值用 `%{public}d`（thermal_interface_impl.cpp:78、:120），路径与 type 用 `%{public}s`（thermal_zone_manager.cpp:70、:190），敏感路径用 `%{private}s`（thermal_hdf_config.cpp:247）。
- 部分文件额外定义 `#define HDF_LOG_TAG`（thermal_device_mitigation.cpp:31、base_info_config.cpp:17、sensor_info_config.cpp:17、isolate_info_config.cpp:17），供 `hdf_log.h` 使用。

### fdsan 保护

- fd 操作统一使用 fdsan 标签保护：`DRIVERS_PERIPHERAL_THERMAL_FDSAN_TAG = 0XD002943`（thermal_device_mitigation.cpp:30、thermal_simulation_node.cpp:29）。
- 打开文件后 `fdsan_exchange_owner_tag(fd, FDSAN_PARAM, TAG)`，关闭时 `fdsan_close_with_tag(fd, TAG)`（thermal_device_mitigation.cpp:74、:88；thermal_simulation_node.cpp:93-94、:242-244）。

## 并发规范

### 线程模型

- **单一轮询线程**：`ThermalHdfTimer` 持有 `std::unique_ptr<std::thread> callbackThread_`（thermal_hdf_timer.h:67），由 `StartThread() → Run()` 创建（thermal_hdf_timer.cpp:120-126），执行 `LoopingThreadEntry()` 死循环（thermal_hdf_timer.cpp:91-116）。
- **线程退出**：`isRunning_` 为 `std::atomic_bool`（thermal_hdf_timer.h:66），析构函数置 `false` 并 `join()`（thermal_hdf_timer.cpp:48-55）。
- **节拍调度**：`LoopingThreadEntry` 以 `maxCd_`（各 group interval 的 GCD）与 DFX interval 的 GCD 为最小睡眠单位（thermal_hdf_timer.cpp:94），用取模判断是否到温度上报周期或 DFX 执行周期（:103-110），二者同时到期时重置计数器（:112-114）。
- **线程启动时机**：`StartTimerThread()` 用 `std::mutex` 保护，`g_isHdiStart` 防重入（thermal_interface_impl.cpp:234-250），只在首次 `Register` 或 `RegisterFanCallback` 时启动（:197、:219）。

### 锁使用

- `ThermalZoneManager::mutex_`（thermal_zone_manager.h:135）：保护 `pollingMap_` 的多线程访问，`Init`/`UpdateThermalZoneData`/`CalculateMaxCd`/`ReportThermalZoneData`/`GetCallbackInfo`/`DumpPollingInfo` 均加锁（thermal_zone_manager.cpp:50、:119、:133、:200、:233、:254）。
- `ThermalDeviceMitigation::mutex_`（thermal_device_mitigation.h:45）：保护 sysfs 写操作的串行化（thermal_device_mitigation.cpp:106、:151、:179、:204、:229、:272）。
- `ThermalInterfaceImpl::mutex_`（thermal_interface_impl.h:52）：仅保护 `StartTimerThread` 的 `g_isHdiStart` 状态切换（thermal_interface_impl.cpp:240）。
- `ThermalDfx::mutexInstance_`（thermal_dfx.h:70）：保护单例创建与销毁（thermal_dfx.cpp:81、:90）。
- DFX 参数用 `std::atomic` 类型：`width_`（atomic_uint8_t）、`interval_`（atomic_uint32_t）、`enable_`（atomic_bool）（thermal_dfx.h:67-69），无锁读取。

## 配置与兼容

- **温控行为调配置不调代码**：温区类型、轮询间隔、限频节点路径、模拟开关均由 `thermal_hdi_config.xml` 控制（profile/thermal_hdi_config.xml），新增字段必须向后兼容（AGENTS.md:144-145）。
- **特性开关只经 thermal.gni 的 declare_args**（thermal.gni:15-20），配套 `defines` 宏包裹源码（BUILD.gn:58 `HAS_THERMAL_CONFIG_POLICY_PART`、:63 `DATA_SIZE_HISYSEVENT_ENABLE`、:67 `THERMAL_HITRACE_ENABLE`），并同步 bundle.json features（bundle.json:18-23）。
- **XML 配置 schema**（thermal_hdi_config.xml）：
  - 根节点 `<thermal version="0.01" product="lya">`（:16）。
  - `<base>` 段：`<item tag="sim_tz" value="1"/>`，控制模拟模式开关（:18-20）。
  - `<polling name="thermal|fan">` 段：内含 `<group name="actual|sim" interval="30000">`，group 内 `<thermal_zone type="..." replace="..."/>` 和 `<thermal_node type="..." path="..."/>`（:22-50）。
  - `<tracing outpath="...">` 段：内含 `<node>` → `<title path="..." name="..."/>` + `<value path="..."/>`（:52-61）。
  - `<isolate>` 段：内含 `<group name="actual|sim">` → `<thermal_node type="..." path="..."/>`（:63-70）。
- **配置兜底链**：`HAS_THERMAL_CONFIG_POLICY_PART` 时 `GetOneCfgFile` 产品级覆盖 → 未命中走 `/vendor/etc/thermal_config/thermal_hdi_config.xml` 硬编码路径（thermal_interface_impl.cpp:37-38、:62-81）。
- **HDI 方法签名**与 `drivers/interface/thermal` IDL 严格对应，新增/改方法必须同步 IDL（AGENTS.md:157）。
- **IPC 码值**由 HDI 框架自动管理（`v1_1/thermal_interface_stub.h` 生成），本仓不手写 IPC 码。

## 测试规范

- 单测用 `gtest/gtest.h` + `testing::ext`（test/unittest/hdf_thermal_hdi_test.cpp:18、:35），测试入口在 test/unittest/BUILD.gn:20 `ohos_unittest("hdi_unittest_thermal")`。
- 回调 mock：测试中定义 `ThermalCallbackMock : IThermalCallback`、`FanCallbackMock : IFanCallback`（hdf_thermal_hdi_test.cpp:38-60），`OnThermalDataEvent`/`OnFanDataEvent` 返回 0 即可。
- Fuzz 测试：`thermalhdistub_fuzzer` 对 `ThermalInterfaceStub` 逐 code 遍历 `OnRemoteRequest`（thermalhdistub_fuzz.cpp:41-63），code 从 `CMD_THERMAL_INTERFACE_GET_VERSION` 到 `THERMAL_INTERFACE_STUB_FUNC_MAX_SIZE=10`（:57）。
- 编译测试：`./build.sh --product-name rk3568 --build-target drivers_peripheral_thermal_test`（AGENTS.md:238）。
