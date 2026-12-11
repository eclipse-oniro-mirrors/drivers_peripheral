# 业务实体知识

传感器驱动模块核心业务实体的完整知识定义，涵盖静态概念、动态运行、规则约束与代码映射。

## 传感器句柄（SensorHandle）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | SensorHandle（传感器句柄） |
| 实体定义 | 唯一标识一个可用传感器实例的四元组，是所有配置/使能/数据上报的寻址键。其等价与哈希语义随运行模式切换而变化，决定多设备/多实例是否可区分 |
| 核心特征 | 继承自 `V3_0::DeviceSensorInfo`，字段：`deviceId`、`sensorType`、`sensorId`、`location`（`isensor_interface_vdi.h:30`）。product 模式比较全部四元组，非 product 仅比较 `sensorType`；`std::hash<SensorHandle>` 同步切换（`isensor_interface_vdi.h:59`）。`SENSOR_HANDLE_TO_STRING`/`SENSOR_HANDLE_TO_C_STR` 宏用于日志（`isensor_interface_vdi.h:76`） |
| 类型/分类 | product 模式（多设备/多实例可区分）vs 非 product 模式（仅按 sensorType 区分） |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | HDI Service 层从 `DeviceSensorInfo` 入参构造（`sensor_if_service.cpp:718`）；`GetAllSensorInfo` 时从 VDI `HdfSensorInformationVdi.sensorHandle` 填充（`sensor_if_service.cpp:697`）；非 product 模式退化为 `{DEFAULT_DEVICE_ID(-1), it.sensorId, DEFAULT_SENSOR_ID(0), DEFAULT_LOCATION(1)}`（`sensor_if_service.cpp:700`，`isensor_callback_vdi.h:26`）。作为 `SensorClientsManager` 各 `unordered_map<SensorHandle, ...>` 的 key |
| 状态流转 | 无独立状态机；其使能状态由 `SensorClientsManager::sensorUsed_`（handle→serviceId 集合）与 HAL `sensorStatusList[sensorId]` 共同表达 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | product 模式由 `libhdi_product_sensor_impl.z.so` 加载成功时 `GetSensorProductMode()=true`（`sensor_if_service.cpp:86`）；`SetDelay`（`sensor_if_service.cpp:282`）按四元组全匹配查 `hdfSensorInformations` 并 clamp 到 `[minDelay, maxDelay]` |
| 并发约束 | 作为 map key 时其 hash/比较无锁安全要求，但所在 map（如 `sensorConfig_`）由对应 mutex（`sensorConfigMutex_`）保护 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `SensorIfService`（`hdfSensorInformations`、`sdcIntervalMap_`、`callbackMap` 间接）、`SensorClientsManager`（`sensorUsed_`/`sensorConfig_`/`sdcSensorConfig_`/`sensorPrintTimes_`）持有 |
| 下游影响 | VDI `Enable`/`Disable`/`SetBatch`/`SetMode`/`SetOption`/`SetSaBatch` 的入参；HAL 层经 `GetSensorServiceBySensorId`（`sensor_controller.c:217`）按 sensorId 定位 `HdfIoService` |
| 平级关联 | 与 `SensorInformation`（元数据）通过 sensorId 关联；与 `SensorEvents.deviceSensorInfo` 同构 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct SensorHandle : V3_0::DeviceSensorInfo`（`interfaces/v1_0/isensor_interface_vdi.h:30`）；`std::hash<SensorHandle>` 特化（`isensor_interface_vdi.h:57`） |
| 核心方法 | `GetSensorProductMode()`（`isensor_interface_vdi.h:24`）控制等价语义；`SensorIfService::Enable`（`sensor_if_service.cpp:716`）构造并使用 |

## 传感器信息（HdfSensorInformation / SensorInformation）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 传感器信息（HdfSensorInformation / SensorInformation / SensorBasicInformation） |
| 实体定义 | 传感器的静态能力描述，含名称、厂商、版本、类型、量程、精度、功耗、采样周期范围、FIFO 容量，用于上层枚举可用传感器并选择订阅参数 |
| 核心特征 | 三层结构：HAL 内核契约 `SensorBasicInformation`（`sensor_controller.h:42`，maxRange/accuracy/power 为 int32）；HAL 对外 `SensorInformation`（`sensor_type.h:179`，对应字段为 float）；VDI `HdfSensorInformationVdi`（`isensor_interface_vdi.h:90`，含 `SensorHandle`）；V3_0 `HdfSensorInformation`（含 `DeviceSensorInfo`） |
| 类型/分类 | 不区分类型；加速度计在 `SetSensorIdClassification`（`sensor_controller.c:79`）按 `HDI_SENSOR_GRAVITY` 系数换算量程/精度/功耗 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | HAL `GetSensorInfo`（`sensor_controller.c:153`）持 `manager->mutex`，初次调用时遍历 `managerHead` 链表对每个 `HdfIoService` 发 `SENSOR_IO_CMD_GET_INFO_LIST`，`GetSensorInfoFromReply`（`sensor_controller.c:92`）反序列化并 `SetSensorIdClassification` 建立 sensorId→ioService 映射。结果缓存于 `manager->sensorInfoEntry`，后续直接返回。VDI `GetAllSensorInfo`（`sensor_impl.cpp:110`）拷贝为 `HdfSensorInformationVdi` vector；HDI Service `GetAllSensorInfo`（`sensor_if_service.cpp:665`）再转为 V3_0 结构并 `CopySensorInfo` 到 `SensorClientsManager::sensorInfo_` |
| 状态流转 | 生命周期内不变；`ReleaseAllSensorInfo`（`sensor_controller.c:41`）释放 `sensorInfoEntry` 与 `sensorIdListHead` |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `SENSOR_NAME_MAX_LEN=32`、`SENSOR_VERSION_MAX_LEN=16`（`sensor_type.h:51`）；`sensorSum` 上限 `SENSOR_TYPE_MAX`（`sensor_controller.c:175`）；`SetDelay` 用 `minDelay`/`maxDelay`（`maxDelay!=0` 时）clamp 采样间隔（`sensor_if_service.cpp:294`） |
| 并发约束 | HAL 读写由 `SensorDevManager::mutex` 保护（`sensor_controller.c:159`）；HDI Service 层 `sensorInfoMutex_` 保护 `SensorClientsManager::sensorInfo_` |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `SensorIfService::hdfSensorInformations`（`sensor_if_service.h:112`）缓存全量；`SensorClientsManager::sensorInfo_`（`sensor_clients_manager.h:109`） |
| 下游影响 | `SetDelay` 据其 minDelay/maxDelay 校正请求间隔；`GetDeviceSensorInfo`（`sensor_if_service.cpp:1155`）按 deviceId 过滤 |
| 平级关联 | sensorId 与 `SensorHandle` 关联；`SensorBasicInformation` 是内核/chipset 与 HAL 的契约 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `SensorInformation`（`interfaces/include/sensor_type.h:179`）；`SensorBasicInformation`（`hal/include/sensor_controller.h:42`）；`HdfSensorInformationVdi`（`interfaces/v1_0/isensor_interface_vdi.h:90`） |
| 核心方法 | `GetSensorInfo`（`hal/src/sensor_controller.c:153`）；`GetAllSensorInfo`（`hdi_impl/sensor_impl.cpp:110`，`hdi_service_3.0/sensor_if_service.cpp:665`）；`ReleaseAllSensorInfo`（`sensor_controller.c:41`） |

## 传感器事件（HdfSensorEvents / SensorEvents）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 传感器事件（HdfSensorEvents / SensorEvents / HdfSensorEventsVdi） |
| 实体定义 | 一次传感器数据上报的载荷，含时间戳、模式、选项与原始/换算后数据，是数据路径上每层转换的核心载体 |
| 核心特征 | HAL `SensorEvents`（`sensor_type.h:203`，`data` 为 `uint8_t*` 指向 sbuf）；VDI `HdfSensorEventsVdi`（`isensor_callback_vdi.h:37`，`data` 为 `std::vector<uint8_t>` 拷贝）；V3_0 `HdfSensorEvents`（含 `DeviceSensorInfo` + `std::vector<uint8_t> data`） |
| 类型/分类 | 不分类；按 sensorId 归入传统/医疗分组决定分发路径 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | HAL `OnSensorEventReceived`（`sensor_channel.c:133`）持 `eventMutex` 反序列化 sbuf 两段，`ConvertSensorData`（`sensor_channel.c:112`）按 `g_sensorCovertCoff` 原地 int32→float 换算，`CopyEventData`（`sensor_channel.c:79`）缓存到 `g_listDump` 环形缓冲。`recordDataCb[groupType]` 调 VDI 回调。`ReportSensorEventsData`（`sensor_impl.cpp:39`）持 `g_mutex` 将 `SensorEvents` 拷贝为 `HdfSensorEventsVdi` 并扇出给 `g_groupIdCallBackMap[sensorType]`。`SensorCallbackVdi::OnDataEventVdi`（`sensor_callback_vdi.cpp:44`）转为 V3_0 `HdfSensorEvents`，`OnDataEvent`（`sensor_callback_vdi.cpp:63`）调 `CopyEventData`+`ReportEachClient` 分发 |
| 状态流转 | 无状态；每帧独立。`CopyEventData` 写入环形 dump 缓冲（`g_listDump`，MAX_DUMP_DATA_SIZE=10，`sensor_channel.c:60`） |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `event->data` 与 `event` 均 NULL 校验（`sensor_channel.c:81`，`sensor_impl.cpp:71`）；分组由 `sensorId ∈ [128,160)` 判定（`sensor_channel.c:162`）；`option` 在 HAL 强制设为 `SENSOR_STATUS_ACCURACY_HIGH`（`sensor_channel.c:167`） |
| 并发约束 | HAL 段持 `SensorDevManager::eventMutex`（`sensor_channel.c:143`）保护 `recordDataCb` 读取与 sbuf 解析；VDI 段持 `g_mutex`（`sensor_impl.cpp:41`）保护 `g_groupIdCallBackMap`；`SensorsDataPack` 由 `sensorsDataPackMutex_` 保护（`sensor_clients_manager.h:79`） |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `SensorCallbackVdi` 转换并 `ReportEachClient` 给各 SA 客户端的 `ISensorCallback::OnDataEvent` |
| 下游影响 | `g_listDump`/`SensorsDataPack` 供 dump `-d` 输出 |
| 平级关联 | `g_sensorCovertCoff`（`sensor_channel.c:40`）定义换算系数，决定数据物理单位 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `SensorEvents`（`interfaces/include/sensor_type.h:203`）；`HdfSensorEventsVdi`（`interfaces/v1_0/isensor_callback_vdi.h:37`）；`SensorDumpDate`/`SensorDatePack`（`hal/include/sensor_channel.h:57`/`67`）；`SensorsDataPack`（`hdi_service_3.0/sensor_clients_manager.h:35`） |
| 核心方法 | `OnSensorEventReceived`（`hal/src/sensor_channel.c:133`）；`ConvertSensorData`（`sensor_channel.c:112`）；`ReportSensorEventsData`（`hdi_impl/sensor_impl.cpp:39`）；`SensorCallbackVdi::OnDataEvent`（`hdi_service_3.0/sensor_callback_vdi.cpp:63`） |

## 传感器客户端信息（SensorClientInfo）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 传感器客户端信息（SensorClientInfo） |
| 实体定义 | 单个 SA 客户端（由 serviceId 即调用方 pid 标识）的订阅上下文，持有其回调对象与每个 sensorHandle 的采样/上报间隔配置 |
| 核心特征 | `sensorConfigMap_`（`sensor_client_info.h:32`，SensorHandle→SensorConfig）、`periodCountMap_`/`curCountMap_`（周期计数）、`callbackObj_`（`V3_0::ISensorCallback`）、`oneway`（异步回调标志） |
| 类型/分类 | 由 groupId（0/1）组织在 `SensorClientsManager::clients_`（`unordered_map<int32_t groupId, unordered_map<int serviceId, SensorClientInfo>>`，`sensor_clients_manager.h:103`） |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `Register`/`RegisterAsync`（`sensor_if_service.cpp:847`/`1112`）时 `ReportDataCbRegister` 创建/更新 SensorClientInfo 并 `SetReportDataCb`；`SetBatch` 时 `SetClientSenSorConfig` 写 `sensorConfigMap_`；`Disable` 时 `DeleteClientSenSorConfig` 移除；`ReportEachClient` 遍历各 client 按 `curCountMap_`/`periodCountMap_` 节流后回调 |
| 状态流转 | 创建（初次 Register）→ 配置（SetBatch/Enable）→ 移除（Unregister 或 death recipient）。`oneway` 由 RegisterAsync 设 true，影响回调是否异步 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `IsNotNeedReportData`（`sensor_clients_manager.h:54`）按 `periodCountMap_` 与 `curCountMap_` 判定是否本帧上报，实现周期合并 |
| 并发约束 | `clients_` 由 `clientsMutex_` 保护（`sensor_clients_manager.h:74`） |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `SensorClientsManager::clients_` 持有；`SensorCallbackVdi::sensorClientInfo_`（`sensor_callback_vdi.h:46`） |
| 下游影响 | `GetClientSenSorBestConfig` 聚合产生 `BestSensorConfig` 驱动硬件实际配置 |
| 平级关联 | `SensorConfig`/`BestSensorConfig`（`sensor_client_info.h:40`/`sensor_clients_manager.h:113`） |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `SensorClientInfo`（`hdi_service_3.0/sensor_client_info.h:27`）；`SensorConfig`（`sensor_client_info.h:40`）；`BestSensorConfig`（`sensor_clients_manager.h:113`） |
| 核心方法 | `SetReportDataCb`（`sensor_client_info.h:31`）；`ReportDataCbRegister`/`SetClientSenSorConfig`/`GetClientSenSorBestConfig`（`sensor_clients_manager.h:44`/`86`/`89`） |

## 回调映射（callbackMap / g_groupIdCallBackMap）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 回调映射（HDI Service callbackMap / VDI g_groupIdCallBackMap） |
| 实体定义 | 两层回调注册表：HDI Service 层 `callbackMap`（groupId→`vector<sptr<IRemoteObject>>`，`sensor_if_service.h:109`）管理 SA 客户端远程对象；VDI 层 `g_groupIdCallBackMap`（sensorType→`vector<sptr<ISensorCallbackVdi>>`，`sensor_impl.cpp:35`）管理对 HAL 的单注册多扇出 |
| 核心特征 | HDI Service 层 key 是 groupId(0/1)，value 是远程 callback 对象列表；VDI 层 key 是 sensorType（与 `TRADITIONAL_SENSOR_TYPE`/`MEDICAL_SENSOR_TYPE` 对应），value 是 `SensorCallbackVdi` 包装列表 |
| 类型/分类 | 两级：SA 客户端级（callbackMap，含 death recipient）+ HAL 注册级（g_groupIdCallBackMap，按 groupId 聚合） |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `Register`：`AddCallbackMap` 加 death recipient 并 push 到 `callbackMap[groupId]`；若该 groupId 初次注册则 `GetSensorCb(REGISTER_SENSOR)` 创建 `SensorCallbackVdi` 并 `sensorVdiImplV1_1_->Register`，VDI 层 `SensorImpl::Register` push 到 `g_groupIdCallBackMap[sensorType]`，仅初次向 HAL 注册 `TradtionalSensorDataCallback`。`Unregister`：`RemoveCallbackMap` 移除并 `DisableUnusedSensors`，VDI 层 `UnregisterImpl` 在 size>1 时只 erase，size==1 时才调 HAL `Unregister`。死亡：`OnRemoteDied` 遍历清理 |
| 状态流转 | 空 → 注册（push）→ 多客户端追加 → 逐个移除 → 空（最后移除触发 HAL Unregister） |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `CALLBACK_CTOUNT_THRESHOLD=1`（`sensor_impl.cpp:33`，`sensor_if_service.cpp:47`）：VDI 层 vector size>1 时 Unregister 不触达 HAL；HDI Service 层 `RemoveCallbackFromMap` size>1 时 erase 单项，否则 erase 整个 key（`sensor_if_service.cpp:396`） |
| 并发约束 | `callbackMap` 由 `sensorServiceMutex_` 保护；`g_groupIdCallBackMap` 由 `g_mutex` 保护，且 `Register`/`Unregister` 分段加锁避免与 `eventMutex` 嵌套 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `SensorIfService` 持 `callbackMap`；`g_callBackDeathRecipientMap`（`sensor_if_service.cpp:49`）关联 death recipient |
| 下游影响 | VDI `g_groupIdCallBackMap` 决定数据扇出目标；HAL `recordDataCb[groupId]` 决定是否实际向 HAL 注册监听 |
| 平级关联 | `SensorCallbackVdi` 是两层映射的桥梁对象 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `GroupIdCallBackMap`（`hdi_service_3.0/sensor_if_service.h:35`）；`GroupIdCallBackMap` VDI 版（`hdi_impl/sensor_impl.cpp:34`） |
| 核心方法 | `AddCallbackMap`/`RemoveCallbackMap`/`ValidateCallbackMap`/`RemoveCallbackFromMap`（`sensor_if_service.cpp:312`/`343`/`362`/`383`）；`SensorImpl::Register`/`UnregisterImpl`（`sensor_impl.cpp:254`/`345`） |
