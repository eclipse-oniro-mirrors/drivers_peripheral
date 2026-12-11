# 架构设计及约束

## 架构设计

### 设计原则

| 原则 | 描述 | 理由 |
|---|---|---|
| 分层解耦 | HDI Service（IPC 边界）→ VDI/HDI Impl（实现层）→ HAL（硬件抽象）→ chipset（厂商驱动）严格分层，上层不直接调用 chipset | 接口（IDL）由接口团队维护，本仓实现方通过 `hdi-gen` 生成 stub；分层使芯片适配可独立替换（见 `AGENTS.md` 架构不变量） |
| VDI 动态加载 | `SensorIfService` 通过 `HdfLoadVdi` 在运行期加载 `libhdi_sensor_impl.z.so` 或 `libhdi_product_sensor_impl.z.so`（`sensor_if_service.cpp:83`） | 同一 HDI Service 二进制可切换标准实现与 product 实现，避免编译期耦合；版本通过 `HdfGetVdiVersion` 校验必须为 1（`sensor_if_service.cpp:99`） |
| 多客户端投票 | `SensorClientsManager` 单例按 serviceId（调用方 pid）管理多客户端，对同一 sensorHandle 聚合最优配置（最小采样间隔）后下发一次 | 多个 SA 客户端订阅同一传感器时避免重复开关硬件；客户端退出后自动回退配置（`sensor_clients_manager.h:41`） |
| 回调聚合 | VDI 层对同一 groupId 只向 HAL 注册一次 `TradtionalSensorDataCallback`/`MedicalSensorDataCallback`，HAL→VDI 单回调再扇出到多个 `ISensorCallbackVdi` | 减少 HAL 层注册次数；`CALLBACK_CTOUNT_THRESHOLD=1` 时才真正 `Unregister`（`sensor_impl.cpp:379`） |
| 数据单位统一换算 | HAL `ConvertSensorData`（`sensor_channel.c:112`）按 `g_sensorCovertCoff` 系数表将原始 int32 数据转为 float 标准单位（加速度 m/s²、陀螺仪 rad/s 等） | chipset 上报原始寄存器值，上层需统一物理单位 |
| 安全边界 | 医疗传感器 groupId（类型 ID 128–160）独立分组，`SensorGroupType` 区分传统/医疗；IPC 回调通过 `CallBackDeathRecipient` 监听死亡并清理 | 医疗传感器有特殊权限要求（`AGENTS.md` 架构不变量）；客户端异常退出需回收资源避免泄漏 |

### 逻辑架构

```plantuml
@startuml
title 传感器 HDI 驱动逻辑架构（标准系统）

package "HDI Service 层\n(hdi_service_3.0/, 当前活跃 v3_0/v3_1)" {
    class SensorIfService <<ISensorInterface V3_1>> {
        +Init() : int32_t
        +Enable(deviceSensorInfo) : int32_t
        +Disable(deviceSensorInfo) : int32_t
        +SetBatch(...) : int32_t
        +Register(groupId, callbackObj) : int32_t
        +SetSdcSensor(...) : int32_t
        -EnableSensorInternal(handle, serviceId) : int32_t
        -AdjustSensorConfig(...) : void
        -OnRemoteDied(object) : void
        -sensorVdiImplV1_1_ : ISensorInterfaceVdi*
    }
    class SensorClientsManager <<单例>> {
        +GetInstance() : SensorClientsManager*
        +ReportDataCbRegister(...) : void
        +IsUpadateSensorState(...) : bool
        +OpenSensor(handle, serviceId) : void
        +GetSensorBestConfig(...) : void
        +ReportEachClient(event) : string
    }
    class SensorCallbackVdi <<ISensorCallbackVdi>> {
        +OnDataEventVdi(eventVdi) : int32_t
        +OnDataEvent(event) : int32_t
        +HandleCallbackDeath() : IRemoteObject*
    }
    class CallBackDeathRecipient <<DeathRecipient>> {
        +OnRemoteDied(object) : void
    }
    class SensorIfService_Driver <<HdfDriverEntry>> {
        Bind/Init/Release
    }
}

package "HDI Impl/VDI 层\n(hdi_impl/)" {
    class SensorImpl <<ISensorInterfaceVdi>> {
        +Init() : int32_t
        +Enable(sensorId) : int32_t
        +Register(groupId, callbackObj) : int32_t
        -sensorInterface : SensorInterface*
    }
}

package "HAL 层\n(hal/)" {
    class SensorDevManager <<单例 C>> {
        sensorInfoEntry : SensorInformation*
        sensorSum : int32_t
        recordDataCb[2] : RecordDataCallback
        mutex / eventMutex : OsalMutex
        serviceGroup : HdfIoServiceGroup*
    }
    class SensorController <<SensorInterface 实现>> {
        Enable/Disable/SetBatch/...
        SendSensorMsg(sensorId, msg, reply)
    }
    class SensorChannel {
        OnSensorEventReceived(listener, service, id, data)
        ConvertSensorData(event)
        Register/Unregister(groupId, cb)
    }
}

package "chipset 层\n(chipset/<type>/, 厂商维护)" {
    class Bmi160Driver <<HdfDriverEntry>> {
        moduleName = "HDF_SENSOR_ACCEL_BMI160"
        ReadBmi160Data(cfg, event)
        InitBmi160(data)
    }
}

SensorIfService_Driver --> SensorIfService : Bind 时 Get(true)\n获取 ISensorInterface 实现
SensorIfService --> SensorImpl : HdfLoadVdi(libhdi_sensor_impl.z.so)\n获取 sensorVdiImplV1_1_
SensorIfService --> SensorClientsManager : 管理多客户端配置/状态
SensorIfService --> SensorCallbackVdi : 包装 V3_0 ISensorCallback
SensorIfService --> CallBackDeathRecipient : 监听客户端死亡
SensorImpl --> SensorController : sensorInterface->Enable/SetBatch/Register\n(NewSensorInterfaceInstance)
SensorController --> SensorDevManager : GetSensorDevManager()
SensorChannel --> SensorDevManager : eventMutex 保护回调
SensorChannel --> SensorController : SetSensorIdBySensorType
SensorDevManager --> chipset : HdfIoServiceGroup 监听硬件事件
Bmi160Driver --> SensorController : AccelRegisterChipOps(ops)\n通过 sensor_device_manager 框架

@enduml
```

调用层级说明（自上而下）：

1. **HDI Service 驱动入口**（`hdi_service_3.0/sensor_if_driver.cpp`）：`HdfDriverEntry`（moduleName=`sensor_service`）在 `HdfSensorInterfaceDriverBind` 中通过 `ISensorInterface::Get(true)` 获取 `SensorIfService` 实例并注册 stub，将 HDF `Dispatch` 转为 IPC `SendRequest`（`sensor_if_driver.cpp:51`）。
2. **HDI Service 实现**（`hdi_service_3.0/sensor_if_service.cpp`）：`SensorIfService` 实现 `V3_1::ISensorInterface`，构造时 `GetSensorVdiImpl` 加载 VDI 库（`sensor_if_service.cpp:78`）；`Init` 调用 VDI `Init` 并拉取一次 `GetAllSensorInfo`（`sensor_if_service.cpp:113`）。多客户端配置由 `SensorClientsManager` 单例托管，IPC 调用以 `HdfRemoteGetCallingPid()` 作为 serviceId。
3. **HDI Impl/VDI**（`hdi_impl/sensor_impl.cpp`）：`SensorImpl` 实现 `ISensorInterfaceVdi`，`Init` 调 `NewSensorInterfaceInstance`（HAL 入口）获取 C 风格 `SensorInterface*` 并注册 dump（`sensor_impl.cpp:98`）。`Register` 按 groupId 聚合 `ISensorCallbackVdi`，仅初次向 HAL 注册 `TradtionalSensorDataCallback`/`MedicalSensorDataCallback`。
4. **HAL**（`hal/src/`）：
   - `sensor_manager.c`：`NewSensorInterfaceInstance` 单例初始化 `SensorDevManager`，通过 `HdfGetServiceNameByDeviceClass(DEVICE_CLASS_SENSOR)` 枚举所有 HDF 传感器服务并加入 `managerHead` 链表（`sensor_manager.c:50`）。
   - `sensor_controller.c`：实现 `SensorInterface` 的所有函数指针（`GetSensorDeviceMethods`，`sensor_controller.c:495`），每个操作经 `SendSensorMsg`→`ioService->dispatcher->Dispatch(SENSOR_IO_CMD_OPS, ...)` 下发（`sensor_controller.c:239`）。
   - `sensor_channel.c`：`Register`/`Unregister` 管理 `recordDataCb[groupId]`，首注册时 `AddSensorDevServiceGroup` 建立 `HdfIoServiceGroup` 并注册 `OnSensorEventReceived` 监听器（`sensor_channel.c:191`）。事件回调中按 `sensorId ∈ [128,160)` 判定医疗分组，单位换算后扇出回调。
   - `sensor_dump.c`：注册 devhost dump host，支持 `-l`/`-d` 查询。
5. **chipset**（`chipset/<type>/`）：每个芯片型号（如 `accel_bmi160.c`）实现 `HdfDriverEntry`，在 `Init` 中通过 `AccelRegisterChipOps` 注册 `ReadData` 回调，由上层框架按周期调度读取寄存器并上报 `SensorReportEvent`。

### 非功能设计

| 场景类别 | 方案设计 |
|---|---|
| 并发安全（IPC 多客户端） | `SensorIfService::sensorServiceMutex_` 串行化所有 HDI 方法（`sensor_if_service.h:90`）；`SensorClientsManager` 用 6 个独立 mutex（`clientsMutex_`/`sensorUsedMutex_`/`sensorConfigMutex_`/`sdcSensorConfigMutex_`/`sensorInfoMutex_`/`sensorsDataPackMutex_`）分别保护不同数据结构，降低锁粒度（`sensor_clients_manager.h:74`） |
| 死锁预防（AB-BA） | `SensorImpl::Register`/`UnregisterImpl` 显式分段加锁：先持 `g_mutex` 查表，释放后再调用 HAL `Register`（持 `eventMutex`），避免 IPC 线程持 `g_mutex` 同时数据线程持 `eventMutex` 反向调 `g_mutex` 形成 AB-BA（`sensor_impl.cpp:267` 注释明确记录 FCT bug1 修复） |
| 资源安全（IPC 死亡回收） | `CallBackDeathRecipient`（`callback_death_recipient.h:27`）监听每个 `ISensorCallback` 远程对象，`OnRemoteDied` 触发 `RemoveCallbackMap` + `DisableUnusedSensors` + 回退 VDI `Unregister`（`sensor_if_service.cpp:485`） |
| 性能（低时延 SDC） | `SetSdcSensor` 按 rateLevel 计算 `samplingInterval = 1e9/rateLevel`（`sensor_if_service.cpp:1011`），通过 `VoteEnable`/`VoteInterval` 多服务投票取最小间隔，经 `SetBatchSenior(SDC)` 配置直通通道；SDC 与 SA 通道配置独立维护（`sdcSensorConfig_` vs `sensorConfig_`） |
| 可观测性（HiTrace） | `utils/include/sensor_trace.h` 定义 `SENSOR_TRACE`/`SENSOR_TRACE_PID`/`SENSOR_TRACE_MSG` 等宏（基于 `HITRACE_TAG_HDF`），关键路径如 `Enable`/`SetBatch`/VDI 调用均埋点（`sensor_if_service.cpp:202` 等）；`SensorCallbackVdi::PrintCount` 按频率校验实际上报速率并告警（`sensor_callback_vdi.cpp:165`） |
| 数据可观测（dump） | HAL `g_listDump` 环形缓存最近 10 条事件（`sensor_channel.c:60`）；HDI Service `SensorsDataPack` 同样缓存 10 条（`sensor_clients_manager.h:33`）；`sensor_hdi_dump.cpp` 提供 devhost 级 dump（需 `SENSOR_DEBUG` 宏，`sensor_if_service.cpp:128`） |
| 内存安全 | 全仓启用 `branch_protector_ret = "pac_ret"`（各 BUILD.gn）；cflags 统一 `-Wall -Wextra -Werror -fno-strict-aliasing`；使用 `bounds_checking_function:libsec_shared`（`memcpy_s`/`sprintf_s`）；HAL 用 `CHECK_NULL_PTR_RETURN_VALUE` 宏（`sensor_common.h:22`） |
| 兼容性（产品模式切换） | `GetSensorProductMode()`（`isensor_interface_vdi.h:24`）全局标志决定 `SensorHandle` 比较/哈希是否使用完整四元组（deviceId/sensorType/sensorId/location）还是仅 sensorType；product 模式优先加载 `libhdi_product_sensor_impl.z.so`（`sensor_if_service.cpp:83`） |

## 架构约束

- **hdi_service_3.0 为当前活跃服务**
  - **what**：所有新功能必须在 `hdi_service_3.0/`（对应 v3_0/v3_1 IDL）开发；`hdi_service/`（v1_0/v2_0）为旧版非活跃，BUILD.gn 标准系统仅构建 `hdi_service_3.0:hdi_sensor_service_3.0`（`BUILD.gn:22`）
  - **why**：旧版 `hdi_service/` 不在标准系统构建依赖图中，修改不会被编译验证，且其 IDL 已不再演进

- **HDI Service 是 IDL 的实现方，不得反向修改 IDL**
  - **what**：接口定义在 `drivers/interface/sensor/`，本仓通过 `drivers_interface_sensor:libsensor_stub_3.0/3.1` 依赖生成的 stub（`hdi_service_3.0/BUILD.gn:67`）
  - **why**：IDL 变更需走 HDI 接口评审，影响下游 SensorService 与芯片厂商 SDK（innerapi 标签 chipsetsdk/platformsdk_indirect）

- **HAL 层通过 HdfIoService Dispatch 对接硬件，不承载框架业务**
  - **what**：`hal/src/` 仅做 `SensorInterface` 函数指针到 `ioService->dispatcher->Dispatch` 的映射与事件监听扇出；多客户端投票、SDC、死亡监听等业务逻辑在 `hdi_service_3.0/`
  - **why**：HAL 需同时服务于 `ohos_lite` 小系统（仅 `hdi_sensor`，依赖 `hilog_lite`），业务逻辑下沉会导致小系统引入未声明依赖

- **chipset 按传感器类型独立目录，不交叉混改**
  - **what**：`chipset/accel/`、`chipset/gyro/`、`chipset/als/` 等独立，每个芯片型号一个 `HdfDriverEntry`（如 `HDF_SENSOR_ACCEL_BMI160`，`accel_bmi160.c:226`）
  - **why**：芯片驱动由厂商维护，交叉修改会破坏其它厂商构建

- **VDI 锁顺序：g_mutex 不得与 HAL eventMutex 嵌套**
  - **what**：`SensorImpl::Register`/`UnregisterImpl` 必须先释放 `g_mutex` 再调用 `sensorInterface->Register/Unregister`（后者持 `eventMutex`），数据上报路径 `OnSensorEventReceived`(eventMutex) → `ReportSensorEventsData`(g_mutex) 锁序相反（`sensor_impl.cpp:267`/`sensor_impl.cpp:352` 注释）
  - **why**：违反将导致 AB-BA 死锁（已修复的 FCT bug1）

- **SensorHandle 标识语义依赖 product 模式**
  - **what**：product 模式下 `SensorHandle::operator==` 比较四元组（deviceId/sensorType/sensorId/location），非 product 模式仅比较 sensorType（`isensor_interface_vdi.h:31`）；`std::hash<SensorHandle>` 同步切换
  - **why**：非 product 模式下上层不区分多设备/多实例，混用会导致 map key 冲突

- **医疗传感器类型 ID 128–160 需权限校验**
  - **what**：`SensorTypeTag` 中 `SENSOR_TYPE_MEDICAL_BEGIN=128`/`SENSOR_TYPE_MEDICAL_END=160`（`sensor_type.h:94`），`OnSensorEventReceived` 据此判定 `MEDICAL_SENSOR_TYPE` 分组（`sensor_channel.c:162`）
  - **why**：医疗传感器涉及敏感生理数据，上层需独立权限校验，类型枚举变更需同步评估合规性

- **特性开关变更必须同步 bundle.json**
  - **what**：`sensor.gni` 的 4 个 `declare_args`（community/lite_support_test/model/tv_flag）必须与 `bundle.json` 的 `features` 列表一致（`sensor.gni:1` vs `bundle.json:15`）
  - **why**：`bundle.json` features 是部件元数据，驱动构建系统分发与依赖分析；不一致会导致部分构建配置失效
