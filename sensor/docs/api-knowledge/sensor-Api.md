# sensor API实体知识

按API组组织，每组一张五维表：**接口定义、语义与场景、规格与约束、知识关联、代码与符号**。路径相对仓根；本仓无 docs/knowledge/ 目录，机制/术语如有需要由本页直接给出最小说明，不跨目录引用。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498`。API分组与总览见 [api-inventory.md](api-inventory.md)；只摘录本模块**对外承诺**的方法，内部辅助函数不入本页。

## 传感器公共C接口（SensorInterface）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/include/sensor_if.h`、`interfaces/include/sensor_type.h`（`hal:hdi_sensor`，由 `bundle.json` `inner_kits` 声明，`header_files` 为 `sensor_if.h`、`sensor_type.h`，`header_base` 为 `interfaces/include`） |
| 关键方法 | `NewSensorInterfaceInstance(void)` 取 `const struct SensorInterface *` 实例；`FreeSensorInterfaceInstance(void)` 释放；结构体方法表：`GetAllSensors`、`Enable`、`Disable`、`SetBatch`、`SetMode`、`SetOption`、`Register`、`Unregister`、`ReadData`、`GetSdcSensorInfo`（详见 `interfaces/include/sensor_if.h` 中 `struct SensorInterface`） |
| 数据类型 | `SensorTypeTag` 枚举（`interfaces/include/sensor_type.h`，1=ACCELEROMETER … 128-160=医疗传感器区间 … 283=FUSION_PRESSURE、`SENSOR_TYPE_MAX`）；`SensorModeType`（DEFAULT/REALTIME/ON_CHANGE/ONE_SHOT/FIFO_MODE）；`SensorAccuracyType`、`SensorRangeType`、`SensorGroupType`（TRADITIONAL=0/MEDICAL=1）；`SensorInformation`（含 `sensorName`/`vendorName`/`firmwareVersion`/`hardwareVersion`/`sensorTypeId`/`sensorId`/`maxRange`/`accuracy`/`power`/`minDelay`/`maxDelay`/`fifoMaxEventCount`）；`SensorEvents`（`sensorId`/`version`/`timestamp`/`option`/`mode`/`data`/`dataLen`）；`SdcSensorInfo`（`offset`/`sensorId`/`ddrSize`/`minRateLevel`/`maxRateLevel`/`memAddr`/`reserved`）；`RecordDataCallback` typedef（`int32_t (*)(const struct SensorEvents*)`）；`SensorStatus`（SUCCESS=0/FAILURE=-1/NOT_SUPPORT=-2/INVALID_PARAM=-3/INVALID_SERVICE=-4/NULL_PTR=-5） |
| 获取方式 | 调 `NewSensorInterfaceInstance()` 返回静态 `SensorInterface` 单例指针（`hal/src/sensor_manager.c`）；多次调用幂等，由 `SensorDevManager::initState` 守护；`FreeSensorInterfaceInstance()` 释放管理器资源并清空回调表 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 对内核传感器驱动的最低层 C 抽象。`GetAllSensors` 同步返回当前已注册到 HDF 的传感器信息列表；`Enable`/`Disable`/`SetBatch`/`SetMode`/`SetOption` 经 HAL ioctl 同步下发到内核；`Register`/`Unregister` 登记数据回调（按 `groupId` 区分传统/医疗）；`ReadData` 同步拉取事件（小系统/轮询场景）；`GetSdcSensorInfo` 取 SDC（低延迟直写 DDR）传感器信息。返回值 0 表示"操作已下发"，硬件实际生效需结合后续回调或读取确认 |
| 典型调用流程 | `NewSensorInterfaceInstance()` → `GetAllSensors(&info, &count)` 列举 → `Register(groupId, cb)` 登记回调 → `SetBatch(sensorId, sampleNs, reportNs)` → `Enable(sensorId)` → 内核经 HDF 事件通道回调 `cb` → `Disable(sensorId)` → `Unregister(groupId, cb)` → `FreeSensorInterfaceInstance()` |
| 前置条件 | HDF 已加载传感器内核驱动（`HDF_INIT` 注册 `sensor_service` 模块的 chipset 驱动）；调用方持有有效 `sensorId`（来自 `GetAllSensors`）；`Register` 必须先于 `Enable`；`groupId` 取 `TRADITIONAL_SENSOR_TYPE`(0) 或 `MEDICAL_SENSOR_TYPE`(1)，超出范围返回 `SENSOR_INVALID_PARAM` |
| 后置状态 | `Enable` 成功后内核开始采样；`Disable` 成功后停止；`FreeSensorInterfaceInstance` 释放 `SensorDevManager` 资源、销毁 mutex、清空 `recordDataCb[2]`；失败路径（如 `InitSensorManager` 失败）返回 NULL，调用方不应继续使用实例 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无（C 接口层不做权限校验，权限校验在上层 SensorService SA 侧）；本接口面向系统内部，不应直接对三方应用暴露 |
| 错误码 | `interfaces/include/sensor_type.h` 中 `enum SensorStatus`：`SENSOR_SUCCESS`=0、`SENSOR_FAILURE`=-1、`SENSOR_NOT_SUPPORT`=-2（如 `Enable` 不存在的 `sensorId`）、`SENSOR_INVALID_PARAM`=-3（如 `groupId` 越界）、`SENSOR_INVALID_SERVICE`=-4（`InitSensorManager` 取 HDF service 失败）、`SENSOR_NULL_PTR`=-5 |
| 线程与并发 | `SensorDevManager::mutex`（`OsalMutex`）保护管理器状态；`eventMutex` 保护事件回调；回调由 HDF 事件监听线程触发（`GetSensorListener()`），调用方不应在回调中长时间阻塞；`NewSensorInterfaceInstance` 非原子，建议主线程初始化期调用一次 |
| 容量与配额 | `CALLBACK_TYPE_COUNT`=2（`hal/include/sensor_manager.h`），`recordDataCb` 数组按 `groupId` 0/1 索引，每组一个回调槽；同名 `groupId` 反复 `Register` 会覆盖既有回调 |
| 稳定性等级 | 自由演进（仓内 C 内部 API）；但 `SensorTypeTag` 枚举值一旦发布即 ABI，新增必须追加、不删改重排 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | HDF 内核传感器驱动（chipset 仓 chipset/ 下各芯片 .c 适配）；`hdf_core` 的 `HdfIoService`/`HdfIoServiceGroup` 事件通道；`osal_mutex` |
| 下游影响 | `Register` 的回调由 HAL `sensor_channel.c::Register` 登记到 `SensorDevManager`，内核事件经 `SensorDevManager::recordDataCb` 上报；`Enable`/`SetBatch` 等通过 `hal/src/sensor_controller.c::SensorIoCmd` ioctl 下发到内核 |
| 平级关联 | 本组是 `SensorImpl`（VDI 实现）的底层依赖——`hdi_impl/sensor_impl.cpp` 持有 `const SensorInterface *sensorInterface` 并转调其方法；上层 HDI 服务 `SensorIfService` 不直接调用本组，而是经 VDI 间接调用 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/include/sensor_if.h`、`interfaces/include/sensor_type.h` |
| 实现入口 | `hal/src/sensor_manager.c`（`NewSensorInterfaceInstance`、`FreeSensorInterfaceInstance`，`GetSensorDevManager` 单例）；`hal/src/sensor_controller.c`（`GetSensorDeviceMethods` 填充 `SensorInterface` 方法表、`ReleaseAllSensorInfo`、`GetSensorStatus`）；`hal/src/sensor_channel.c`（`Register`/`Unregister` 数据通道、`GetSensorListener`、`ConvertSensorData`） |
| IPC接口码/协议 | 无（进程内 C 函数表）；与内核的协议是 `hal/include/sensor_controller.h` 中 `enum SensorIoCmd`（`SENSOR_IO_CMD_GET_INFO_LIST`=0、`SENSOR_IO_CMD_OPS`=1）与 `enum SensorOpsIoCmd`（ENABLE=0/DISABLE=1/SET_BATCH=2/SET_MODE=3/SET_OPTION=4/READ_DATA=5），经 `ioctl` 下发 |
| 测试参考 | `test/unittest/common/hdf_sensor_test.cpp`（lite/standard 共用，`test/unittest/BUILD.gn` 中 `hdf_unittest_sensor`/`hdf_peripheral_sensor_test` 目标）；`test/unittest/hdi/hdf_sensor_test.cpp`（基于 `SensorInterface` 的 C 接口测试） |

## 传感器VDI接口（ISensorInterfaceVdi/ISensorCallbackVdi）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/v1_0/isensor_interface_vdi.h`、`interfaces/v1_0/isensor_callback_vdi.h`（`hdi_impl:libhdi_sensor_impl`，BUILD.gn `external_deps` 中由 hdi_service_3.0 引入） |
| 关键方法 | `ISensorInterfaceVdi`（`OHOS::HDI::Sensor::V1_1` 命名空间）：v1_1 系列默认实现为 `HDF_SUCCESS` 空实现（"only in Hdi return"），由子类 `SensorImpl` 覆盖——`Init`、`GetAllSensorInfo`、`Enable`、`Disable`、`SetBatch`、`SetMode`、`SetOption`、`Register`、`Unregister`、`SetSaBatch`；v3_0 扩展：`GetDeviceSensorInfo`、`GetSdcSensorInfo`、`Enable(SensorHandle)`、`Disable(SensorHandle)`、`SetBatch(SensorHandle,...)`、`SetMode(SensorHandle,...)`、`SetOption(SensorHandle,...)`、`RegSensorPlugCallBack`、`UnRegSensorPlugCallBack`、`SetSaBatch(SensorHandle,...)`。`ISensorCallbackVdi`：`OnDataEventVdi`、`OnDataEvent`（v3_0 `HdfSensorEvents`）、`HandleCallbackDeath` |
| 数据类型 | `HdfSensorInformationVdi`（含 `SensorHandle sensorHandle`）；`SdcSensorInfoVdi`；`HdfSensorEventsVdi`（含 `deviceSensorInfo`、`std::vector<uint8_t> data`）；`SensorInterval`（`samplingInterval`/`reportInterval`）；`SensorHandle`（继承 `V3_0::DeviceSensorInfo`，`operator==`/`operator<` 按 product mode 区分：product mode 比较 deviceId+sensorType+sensorId+location，非 product mode 仅比较 sensorType）；`WrapperSensorVdi`（`HdfVdiBase base` + `ISensorInterfaceVdi *sensorModule`，用于 `HdfLoadVdi` 取实例）；常量 `HDI_SENSOR_VDI_LIBNAME`=`libhdi_sensor_impl.z.so`、`HDI_SENSOR_PRODUCT_VDI_LIBNAME`=`libhdi_product_sensor_impl.z.so`、`DEFAULT_DEVICE_ID`=-1、`DEFAULT_SENSOR_ID`=0、`DEFAULT_LOCATION`=1、`ONE_MILLION`=1000000 |
| 获取方式 | HDI 服务侧 `SensorIfService::GetSensorVdiImpl()`（`hdi_service_3.0/sensor_if_service.cpp`）先 `HdfLoadVdi(HDI_SENSOR_PRODUCT_VDI_LIBNAME)`，成功则 `GetSensorProductMode()=true`（多设备多传感器感知模式），否则回退 `HdfLoadVdi(HDI_SENSOR_VDI_LIBNAME)`；`HdfGetVdiVersion` 校验版本=1；`vdi_->vdiBase` 强转为 `WrapperSensorVdi*`，取 `sensorModule` 即 `ISensorInterfaceVdi*` |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | VDI（Vendor Driver Interface）是 HDI 服务层与底层实现间的二进制边界。`SensorImpl`（`hdi_impl/sensor_impl.h`）实现该接口，内部转调 C 层 `SensorInterface`；HDI 服务 `SensorIfService` 经 `HdfLoadVdi` 动态加载 so 取实例，按 product mode 选择 `SensorHandle` 重载或 `int32_t sensorId` 重载。返回值语义同 C 层：0=已下发，硬件实际生效由回调或读取确认 |
| 典型调用流程 | `SensorIfService` 构造 → `GetSensorVdiImpl()` 加载 VDI so → `sensorVdiImplV1_1_->Init()` → `GetAllSensorInfo(hdfSensorInformations)` 缓存传感器列表 → 后续按需调 `Enable`/`SetBatch`/`Register` 等；数据上报路径：内核事件 → HAL `TradtionalSensorDataCallback`/`MedicalSensorDataCallback` → `ReportSensorEventsData` 查 `g_groupIdCallBackMap` → 各 `ISensorCallbackVdi::OnDataEventVdi` |
| 前置条件 | VDI so 已构建并安装（`hdi_impl:libhdi_sensor_impl`，standard 系统产物；product 模式需 `libhdi_product_sensor_impl.z.so`）；`HdfLoadVdi` 返回非空且 `vdiBase` 非空；版本=1；`SensorImpl` 构造时 `sensorInterface=NULL`，需先 `Init()` 调 `NewSensorInterfaceInstance()` 取 C 实例 |
| 后置状态 | `SensorImpl::Init` 成功后持有有效 `SensorInterface*`；`Register` 成功后将 `ISensorCallbackVdi` 存入 `g_groupIdCallBackMap[groupId]`；`Unregister` 从 map 移除；`SensorImpl` 析构时 `FreeSensorInterfaceInstance()` 释放 C 实例 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无（VDI 是 so 加载边界，进程内调用，无 IPC token 校验） |
| 错误码 | 复用 `SensorStatus`（来自 `sensor_type.h`，经 `sensor_if.h` 引入）；`SensorImpl` 转调 C 层返回值原样上抛；`sensorInterface==nullptr` 时返回 `SENSOR_FAILURE` |
| 线程与并发 | `hdi_impl/sensor_impl.cpp` 用 `g_mutex`（保护 `g_groupIdCallBackMap` 读写）、`g_registerMutex`（保护 `Register`/`Unregister` 序列）；`OnDataEventVdi` 由 HDF 事件线程触发，回调实现需自行保证线程安全；`HdfLoadVdi` 加载由 `SensorIfService` 构造期单线程执行 |
| 容量与配额 | `CALLBACK_CTOUNT_THRESHOLD`=1（`hdi_impl/sensor_impl.cpp` 匿名命名空间，用于回调数量阈值判断）；`g_groupIdCallBackMap` 按 `groupId` 分桶，每桶 `std::vector<sptr<ISensorCallbackVdi>>`，无硬上限 |
| 稳定性等级 | 自由演进（仓内 VDI 边界，`interfaces/v1_0/` 不在 `bundle.json` `inner_kits`）；但 `SensorHandle` 的 `operator==`/`hash` 行为受 `GetSensorProductMode()` 影响，product 模式与非 product 模式下相等性语义不同，跨模式消费者需注意 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | C 层 `SensorInterface`（本仓 `interfaces/include/sensor_if.h`）；`hdf_core` 的 `HdfLoadVdi`/`HdfGetVdiVersion`/`HdfCloseVdi`；`hdf_core` 的 `HdfDevEventlistener` 事件机制 |
| 下游影响 | `SensorIfService` 通过本 VDI 间接控制传感器硬件；`OnDataEventVdi` 是数据上报到 HDI 服务的入口；`HandleCallbackDeath` 返回 `IRemoteObject*` 供 `SensorIfService` 注册死亡通知 |
| 平级关联 | 与 `SensorIfService`（HDI 服务）互补——VDI 是"如何调底层"，HDI 服务是"如何对上层暴露"；product 模式 VDI（`libhdi_product_sensor_impl.z.so`）支持多设备多传感器（`SensorHandle` 四元组），非 product 模式（`libhdi_sensor_impl.z.so`）仅按 `sensorType` 区分 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/v1_0/isensor_interface_vdi.h`、`interfaces/v1_0/isensor_callback_vdi.h` |
| 实现入口 | VDI 实现：`hdi_impl/sensor_impl.h`、`hdi_impl/sensor_impl.cpp`（`SensorImpl` 类，`Init`/`GetAllSensorInfo`/`Enable`/`Disable`/`SetBatch`/`SetMode`/`SetOption`/`Register`/`Unregister`/`GetSdcSensorInfo`）；回调实现：`hdi_service_3.0/sensor_callback_vdi.h`、`hdi_service_3.0/sensor_callback_vdi.cpp`（`SensorCallbackVdi` 实现 `ISensorCallbackVdi`，桥接到 `V3_0::ISensorCallback`） |
| IPC接口码/协议 | 无（进程内 VDI so 调用，非 IPC）；VDI 加载协议：`HdfLoadVdi(libname)` → `vdiBase` → `WrapperSensorVdi::sensorModule` |
| 测试参考 | `test/unittest/hdi/hdf_sensor_hdi_test.cpp`（通过 `V3_0::ISensorInterface::Get()` 测试 HDI 服务，间接覆盖 VDI 路径）；`test/unittest/sensor_test_multi_clients/`（多客户端场景）；`test/fuzztest/sensor_fuzzer`（VDI 入口 fuzz） |

## 传感器HDI服务（SensorIfService）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `hdi_service_3.0/sensor_if_service.h`（`hdi_service_3.0:libsensor_interface_service_3.1`，sources 含 `sensor_if_service.cpp`/`sensor_callback_vdi.cpp`/`sensor_client_info.cpp`/`sensor_clients_manager.cpp`/`sensor_hdi_dump.cpp`）；驱动入口 `hdi_service_3.0/sensor_if_driver.cpp`（`hdi_service_3.0:libsensor_driver`，`HDF_INIT` 注册 `sensor_service` 模块） |
| 关键方法 | `SensorIfService` 继承 `V3_1::ISensorInterface`（v3_1 接口）：`Init`、`GetAllSensorInfo`、`Enable(DeviceSensorInfo)`、`Disable(DeviceSensorInfo)`、`SetBatch(DeviceSensorInfo,int64_t,int64_t)`、`SetMode(DeviceSensorInfo,int32_t)`、`SetOption(DeviceSensorInfo,uint32_t)`、`Register(int32_t groupId, ISensorCallback)`、`Unregister`、`ReadData`、`SetSdcSensor`、`GetSdcSensorInfo`、`RegisterAsync`、`UnregisterAsync`、`GetDeviceSensorInfo`、`RegSensorPlugCallBack`、`UnRegSensorPlugCallBack`；v3_1 扩展：`EnableWithCallbackId`、`DisableWithCallbackId`、`SetBatchWithCallbackId`、`RegisterWithCallbackId`、`UnregisterWithCallbackId`；内部辅助：`SetBatchSenior`、`AdjustSensorConfig`、`SetBatchConfig`、`EnableSensorInternal`、`VoteEnable`、`VoteInterval`（非对外承诺，不入本组方法清单） |
| 数据类型 | 跨仓 `V3_0::HdfSensorInformation`、`V3_0::HdfSensorEvents`、`V3_0::DeviceSensorInfo`、`V3_0::SensorHandle`、`V3_0::SdcSensorInfo`、`V3_0::ISensorCallback`、`V3_0::ISensorPlugCallback`（IDL 定义在 `drivers/interface/sensor/v3_0/SensorTypes.idl`、`ISensorCallback.idl`、`ISensorPlugCallback.idl`）；`GroupIdCallBackMap`=`std::unordered_map<int32_t, std::vector<sptr<IRemoteObject>>>`（`sensor_if_service.h`） |
| 获取方式 | 上层 SensorService SA 经 hdi-gen 生成的 `V3_1::ISensorInterface::Get()`（或 `Get(true)`）取 proxy，proxy 经 IPC 调到本仓 stub；驱动侧 `HdfSensorInterfaceDriverBind`（`sensor_if_driver.cpp`）创建 `HdfSensorInterfaceHost`，`ObjectCollector::GetOrNewObject(serviceImpl, GetDescriptor())` 取 stub 对象绑定到 `HdfDeviceObject` |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 对上层 SensorService SA 暴露的 HDI 服务。`GetAllSensorInfo` 返回缓存的传感器列表（`Init` 时填充 `hdfSensorInformations`）；`Enable`/`Disable`/`SetBatch`/`SetMode`/`SetOption` 经 VDI 下发并维护多客户端配置（`SensorClientsManager`）；`Register`/`Unregister` 登记 `ISensorCallback` 到 `callbackMap[groupId]`，按 `serviceId`（`HdfRemoteGetCallingPid`）区分客户端；`SetSdcSensor`/`GetSdcSensorInfo` 管理 SDC 低延迟传感器；`RegSensorPlugCallBack`/`UnRegSensorPlugCallBack` 管理热插拔回调（v3_0 新增）。返回 0=受理成功，**受理成功≠硬件已生效**（硬件生效经 VDI ioctl 异步完成） |
| 典型调用流程 | 上层 `ISensorInterface::Get()` → `Register(TRADITIONAL_SENSOR_TYPE, cb)` → `SetBatch(deviceSensorInfo, sampleNs, reportNs)` → `Enable(deviceSensorInfo)` → 内核采样 → VDI `OnDataEventVdi` → `SensorCallbackVdi::OnDataEvent` → `ISensorCallback::OnDataEvent` 回到上层 → `Disable` → `Unregister`。多客户端：`SetBatchSenior` 按 SA/SDC 模式聚合，`VoteEnable`/`VoteInterval` 取最短间隔，`SensorClientsManager::IsUpadateSensorState` 判断是否真正开关传感器 |
| 前置条件 | `sensor_service` HDF 模块已加载（`HDF_INIT(g_sensorinterfaceDriverEntry)`，`moduleName="sensor_service"`）；`SensorIfService` 构造时 `GetSensorVdiImpl()` 成功加载 VDI so；`Init()` 调 `sensorVdiImplV1_1_->Init()` 与 `GetAllSensorInfo` 填充缓存；`Enable` 前需先 `Register`；`groupId` 在 `TRADITIONAL_SENSOR_TYPE`(0)/`MEDICAL_SENSOR_TYPE`(1) 范围 |
| 后置状态 | `Register` 成功后 `callbackMap[groupId]` 追加 `IRemoteObject*`，并 `AddSensorDeathRecipient` 监听客户端死亡；`Enable` 成功后 `SensorClientsManager::OpenSensor` 记录使用，`sensorUsed_` 更新；失败路径 `RollbackRegisterFailure`/`IsUpadateSensorState(...,DISABLE_SENSOR)` 回滚；`OnRemoteDied` 客户端死亡时清理其回调与配置 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | HDI 服务层不做 `ohos.permission.*` 校验（权限在上层 SensorService SA 校验）；IPC 入口由 HDF 框架的 token/calling pid 隐式隔离；`serviceId=HdfRemoteGetCallingPid()` 用于多客户端区分 |
| 错误码 | 复用 `SensorStatus`（`SENSOR_SUCCESS`/`SENSOR_NOT_SUPPORT`/`SENSOR_INVALID_PARAM` 等）；VDI 返回非 0 时原样上抛；`GetSensorVdiImpl` 失败返回 `HDF_FAILURE`；`sensorVdiImplV1_1_==nullptr` 时返回 `HDF_FAILURE`；`SetDelay` 按 `minDelay`/`maxDelay` 钳制采样间隔 |
| 线程与并发 | `SensorIfService::sensorServiceMutex_` 保护 `callbackMap` 等服务状态；`SensorClientsManager` 多 mutex（`clientsMutex_`/`sensorUsedMutex_`/`sensorConfigMutex_`/`sdcSensorConfigMutex_`/`sensorInfoMutex_`/`sensorsDataPackMutex_`/`sensorPrintTimesMutex_`）；回调 `OnDataEvent` 由 VDI 事件线程触发，经 `SensorClientsManager::ReportEachClient` 分发到各客户端 proxy，oneway 模式由 `ReportDataCbOneWay` 控制 |
| 容量与配额 | `CALLBACK_CTOUNT_THRESHOLD`=1（`sensor_if_service.cpp`）；`COMMON_REPORT_FREQUENCY`=1000000000ns（1s，用于打印限频）；`MAX_DUMP_DATA_SIZE`=10（`sensor_clients_manager.h`，dump 缓存事件数）；`SensorClientsManager` 单例（`GetInstance()`），`clients_` 按 `groupId`→`serviceId`→`SensorClientInfo` 三级 map，无硬上限 |
| 稳定性等级 | HDI 版本化（IDL 在跨仓 `drivers/interface/sensor/v3_0`/`v3_1`，`innerapi_tags=["chipsetsdk","platformsdk_indirect"]`）；本仓实现需匹配 IDL，IDL 变更走 HDI 接口评审，新增方法必须追加 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | VDI 接口 `ISensorInterfaceVdi`（本仓 `interfaces/v1_0/`）；`hdf_core` 的 `HdfLoadVdi`/`HdfRemoteGetCallingPid`/`ObjectCollector`/`DevHostRegisterDumpHost`；`ipc:ipc_single` |
| 下游影响 | `Enable`/`Disable`/`SetBatch` 经 VDI 影响内核采样；`Register` 的 `ISensorCallback` 在数据上报时被调用；`RegSensorPlugCallBack` 的 `ISensorPlugCallback` 在传感器插拔时被调用；`#ifdef SENSOR_DEBUG` 时 `RegisteDumpHost` 注册 dump host（`GetSensorDump`） |
| 平级关联 | `SensorClientsManager`（多客户端配置聚合，本组私有依赖）；`SensorCallbackVdi`（v3_0 `ISensorCallback` ↔ VDI `ISensorCallbackVdi` 桥接）；`SensorClientInfo`（每客户端每传感器配置）；`CallBackDeathRecipient`（客户端死亡清理） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `hdi_service_3.0/sensor_if_service.h`（`SensorIfService` 类）；跨仓 IDL：`drivers/interface/sensor/v3_0/ISensorInterface.idl`、`drivers/interface/sensor/v3_1/ISensorInterface.idl` |
| 实现入口 | `hdi_service_3.0/sensor_if_service.cpp`（`SensorIfService` 全部方法实现）；`hdi_service_3.0/sensor_if_driver.cpp`（`HdfSensorInterfaceDriverBind`/`Init`/`Release`/`Dispatch`，`HDF_INIT(g_sensorinterfaceDriverEntry)`，`moduleName="sensor_service"`）；`hdi_service_3.0/sensor_clients_manager.cpp`（`SensorClientsManager` 单例）；`hdi_service_3.0/sensor_client_info.cpp`；`hdi_service_3.0/sensor_callback_vdi.cpp`（`SensorCallbackVdi`）；`hdi_service_3.0/sensor_hdi_dump.cpp`（`SensorHdiDump`、`GetSensorDump`） |
| IPC接口码/协议 | 跨仓 stub 库 `drivers_interface_sensor:libsensor_stub_3.0`/`libsensor_stub_3.1`（hdi-gen 生成 `SensorInterfaceStub::OnRemoteRequest` 分发，码值由 IDL 方法顺序决定）；本仓 `external_deps` 引入 stub 库，不直接持有码枚举文件 |
| 测试参考 | `test/unittest/hdi/hdf_sensor_hdi_test.cpp`（`V3_0::ISensorInterface::Get()` 全功能测试，`GetSensorList0001`/`RegisterSensorDataCb0001`/`EnableSensor0001`/`SetSensorBatch0001` 等）；`test/unittest/hdi_test/sensor_hdi_full_test.cpp`；`test/unittest/sensor_test_multi_clients/`（多客户端 SetBatch/SDC）；`test/unittest/sensorhub_dump_test/`（dump）；19 个 fuzztest（`test/fuzztest/`）；`test/benchmarktest/sensor_benchmark_test.cpp` |

## 传感器转换适配（SensorConvertImpl）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `hdi_service_3.0/convert_sensor/hdi_impl/include/sensor_convert_impl.h`（`hdi_service_3.0/convert_sensor:libsensor_convert_interfaces_service_1.0`，sources 见 `hdi_service_3.0/convert_sensor/BUILD.gn`，对应源文件 `hdi_service_3.0/convert_sensor/hdi_impl/src/sensor_convert_impl.cpp`；`innerapi_tags=["passthrough"]`） |
| 关键方法 | `SensorConvertImpl`（`OHOS::HDI::SensorExtra::Convert::V1_0`）继承 `ISensorConvertInterfaces`（IDL 在跨仓 `drivers/interface/sensor/convert/v1_0/ISensorConvertInterfaces.idl`）：`Init()`、`ConvertSensorData(const HdfDeviceStatusPolicy& status, const HdfSensorData& inSensorData, HdfSensorData& outSensorData)` |
| 数据类型 | 跨仓 `HdfDeviceStatusPolicy`、`HdfSensorData`（IDL 定义在 `drivers/interface/sensor/convert/v1_0/ISensorConvertTypes.idl`）；`V3_0::HdfSensorInformation` 等 v3_0 类型（`#include "v3_0/sensor_types.h"`） |
| 获取方式 | 由调用方（消费 `ISensorConvertInterfaces` 的组件）经 hdi-gen proxy 取实例；本仓 `SensorConvertImpl` 是 stub 实现 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 独立于主传感器接口的转换适配层，用于将传感器原始数据按 `HdfDeviceStatusPolicy` 转换为标准 `HdfSensorData`，提供向后兼容的转换能力。`Init` 初始化转换层，`ConvertSensorData` 同步转换数据 |
| 典型调用流程 | 调用方取 `ISensorConvertInterfaces` proxy → `Init()` → 收到原始数据时 `ConvertSensorData(status, inData, outData)` → 用 `outData` 上报 |
| 前置条件 | `libsensor_convert_interfaces_service_1.0` 已加载；`drivers_interface_sensor:sensor_convert_idl_headers_1.0` 与 `libsensor_stub_3.0` 可用 |
| 后置状态 | `ConvertSensorData` 不修改 `inSensorData`，仅填充 `outSensorData`；无持久状态 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无（passthrough 模式 innerapi，进程内调用） |
| 错误码 | 复用 `HDF_SUCCESS`/`HDF_FAILURE`（来自 `hdf_base.h`）；具体由 IDL 定义 |
| 线程与并发 | `innerapi_tags=["passthrough"]` 表明进程内直通调用，无 IPC；调用方需保证 `ConvertSensorData` 不与同实例的 `Init` 并发 |
| 容量与配额 | 无（转换层无状态、无缓冲） |
| 稳定性等级 | HDI 版本化（IDL 在跨仓 `drivers/interface/sensor/convert/v1_0/`，`innerapi_tags=["passthrough"]`）；IDL 变更走 HDI 接口评审，向后兼容 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | 跨仓 `drivers_interface_sensor:sensor_convert_idl_headers_1.0`、`libsensor_stub_3.0`；`hdf_core:libhdf_utils`；`hilog:libhilog`；`c_utils:utils` |
| 下游影响 | 转换后的 `HdfSensorData` 由调用方上报；不影响主传感器接口的数据路径 |
| 平级关联 | 与主传感器 HDI 服务（`SensorIfService`）解耦——独立 IDL、独立 BUILD.gn、独立 so；仅在 `BUILD.gn` 通过 `community` 特性开关一起构建 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `hdi_service_3.0/convert_sensor/hdi_impl/include/sensor_convert_impl.h`；跨仓 IDL：`drivers/interface/sensor/convert/v1_0/ISensorConvertInterfaces.idl`、`drivers/interface/sensor/convert/v1_0/ISensorConvertTypes.idl` |
| 实现入口 | `hdi_service_3.0/convert_sensor/hdi_impl/src/sensor_convert_impl.cpp`（`SensorConvertImpl::Init`、`ConvertSensorData`） |
| IPC接口码/协议 | 无（passthrough，进程内调用） |
| 测试参考 | `test/unittest/sensor_convert_interface_test/sensor_convert_interface_test.cpp`（`SensorConvertInterfaceTest` 目标）；`test/fuzztest/sensorconvertsensordata_fuzzer`、`test/fuzztest/sensortransformsensordata_fuzzer` |

## 配置与构建声明（sensor.gni/bundle.json/versionscript）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `sensor.gni`（GN `declare_args()` 段）；`bundle.json`（部件清单）；`hdi_service_3.0/libsensor_interface_service_3.1.versionscript`、`hdi_service_3.0/libsensor_driver.versionscript`、`hal/hdi_sensor.versionscript`（链接器版本脚本） |
| 关键方法 | 特性开关（`sensor.gni`）：`drivers_peripheral_sensor_feature_community`（默认 true，社区构建，控制 `convert_sensor`/`hdi_impl` 是否构建）、`drivers_peripheral_sensor_feature_lite_support_test`（默认 false，lite 测试）、`drivers_peripheral_sensor_feature_model`（默认 false，控制 standard 系统测试目标集合是否构建）、`drivers_peripheral_sensor_feature_tv_flag`（默认 false，TV 平台标志）。`bundle.json`：`name`=`@ohos/drivers_peripheral_sensor`、`version`=`4.0`、`subsystem`=`hdf`、`component.name`=`drivers_peripheral_sensor`、`syscap`=[]、`adapted_system_type`=["standard","small"]、`rom`=`650KB`、`ram`=`7600KB`、`deps.components`=[bounds_checking_function,ipc,hdf_core,hilog,hitrace,c_utils,drivers_interface_sensor,hilog_lite]、`build.sub_component`=[`//drivers/peripheral/sensor:sensor_entry`]、`build.test`=[`//drivers/peripheral/sensor/test:hdf_test_sensor`]、`build.inner_kits`（两条：`//drivers/peripheral/sensor/hal:hdi_sensor` 含 `sensor_if.h`/`sensor_type.h`；`//drivers/peripheral/sensor/hdi_service_3.0:libsensor_vdi_config`） |
| 数据类型 | GN 布尔特性开关；JSON 字段（`features` 数组与 `sensor.gni` 一一对应：community/lite_support_test/model/tv_flag） |
| 获取方式 | 构建系统解析 `bundle.json` 注册部件、读 `sensor.gni` 注入 `declare_args`、按 `versionscript` 裁剪 so 导出符号 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 构建期声明的"配置 API"——特性开关决定哪些子目标构建、`inner_kits` 决定哪些库与头对外导出、`versionscript` 决定 so 对外符号边界。`BUILD.gn`（仓根）按 `ohos_lite` 分支：lite 构建 `hal:hdi_sensor`，standard 构建 `hdi_service_3.0:hdi_sensor_service_3.0`，并在 `community` 开启时额外构建 `convert_sensor`/`hdi_impl` |
| 典型调用流程 | 构建系统读 `bundle.json` → 注册 `drivers_peripheral_sensor` 部件 → 读 `sensor.gni` 注入特性 → 顶层 `sensor_entry` group 按 `ohos_lite`/`community` 分支选 deps → 各 so 按 `versionscript` 裁剪符号 |
| 前置条件 | 特性开关翻转需同步 `bundle.json` `features` 列表与 `sensor.gni` `declare_args` 默认值 |
| 后置状态 | 翻转 `community` 默认值会影响 `convert_sensor`/`hdi_impl` 是否构建；翻转 `model` 会影响 standard 系统测试目标集合（`test/BUILD.gn` 中 `if (drivers_peripheral_sensor_feature_model)`）；新增 `inner_kits` 需评审下游依赖 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无（构建期配置） |
| 错误码 | 无（构建配置错误在 `gn gen` 阶段报错） |
| 线程与并发 | 无（构建期解析） |
| 容量与配额 | `versionscript` 仅追加符号、不删改既有符号（否则破坏下游链接）；`inner_kits` 头文件路径必须真实存在 |
| 稳定性等级 | 自由演进（特性开关可翻转，但 `community` 默认 true、影响广，翻转需评估）；`versionscript` 已导出符号不可删（ABI） |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `build` 框架（`ohos.gni`、`hdi.gni`、`test.gni`）；`hdf_core` 的 `hdf_core.gni` |
| 下游影响 | `community` 关闭时 `convert_sensor`/`hdi_impl` 不构建，HDI 服务将无法加载 VDI（`HdfLoadVdi` 失败）；`model` 关闭时 standard 系统测试集合不构建 |
| 平级关联 | 与跨仓 `drivers/interface/sensor/bundle.json` 互补——接口仓声明 IDL `inner_kits`，本仓声明实现 `inner_kits`；两者 `subsystem` 均为 `hdf` |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `sensor.gni`、`bundle.json`、`BUILD.gn` |
| 实现入口 | `BUILD.gn`（仓根 `group("sensor_entry")`）；`hal/BUILD.gn`、`hdi_service_3.0/BUILD.gn`、`hdi_impl/BUILD.gn`、`hdi_service_3.0/convert_sensor/BUILD.gn`、`test/BUILD.gn` |
| IPC接口码/协议 | 无 |
| 测试参考 | 翻转特性开关后跑 `./build.sh --product-name rk3568 --build-target drivers_peripheral_sensor`；`test/BUILD.gn` 中 `drivers_peripheral_sensor_feature_model` 控制测试集合 |
