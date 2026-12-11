# 业务背景

## 应用定位

### 核心职责

本仓（`drivers/peripheral/sensor`）实现 OpenHarmony 传感器 HDI（Hardware Driver Interface）外设驱动，面向上层 SensorService 提供统一的传感器数据采集与控制能力。依据 `README_zh.md` 与 `interfaces/include/sensor_if.h`，核心职责包括：

- **传感器信息查询**：枚举系统中所有已注册传感器，返回名称、厂商、版本、类型、量程、精度、功耗、最短/最长采样周期、FIFO 容量等元数据（`SensorInterface::GetAllSensors`，`sensor_if.h:74`）。
- **传感器使能/去使能**：按 sensorId 使能或去使能传感器，只有使能后订阅者才能收到数据（`Enable`/`Disable`，`sensor_if.h:86`/`sensor_if.h:97`）。
- **参数配置**：设置采样间隔与上报间隔（`SetBatch`，`sensor_if.h:110`）、数据上报模式（`SetMode`，`sensor_if.h:123`，支持 DEFAULT/REALTIME/ON_CHANGE/ONE_SHOT/FIFO_MODE）、量程精度等可选项（`SetOption`，`sensor_if.h:135`）。
- **数据订阅/去订阅**：注册/注销数据回调，按 groupId 区分传统传感器（TRADITIONAL_SENSOR_TYPE=0）与医疗传感器（MEDICAL_SENSOR_TYPE=1），类型 ID 128–160 属医疗传感器，需特殊权限（`Register`/`Unregister`，`sensor_if.h:151`/`sensor_if.h:167`）。
- **SDC（Sensor Direct Channel）能力**：为低时延场景提供直通通道，按 rateLevel 计算采样间隔并直接写入共享内存（`SetSdcSensor`/`GetSdcSensorInfo`，`sensor_if_service.cpp:979`/`sensor_if_service.cpp:1071`）。
- **传感器插拔检测**：v3_0 新增 `RegSensorPlugCallBack`/`UnRegSensorPlugCallBack`（`sensor_if_service.cpp:1202`/`sensor_if_service.cpp:1226`），在 product 模式下回调硬件插拔事件。
- **传感器数据转换**：`hdi_service_3.0/convert_sensor/` 提供旧版接口转换适配层（`SensorConvertImpl::ConvertSensorData`，`sensor_convert_impl.cpp:55`）。

处理对象为 `SensorTypeTag`（`sensor_type.h:73`）定义的 50+ 类传感器，包括加速度计、陀螺仪、磁力计、环境光、接近、气压、湿度、温度、Hall、计步器、PPG、气体等，以及 256+ 的融合/虚拟传感器（方向、重力、线性加速度、旋转矢量等）。

### 职责边界（本组件不负责）

- **接口定义**：HDI IDL 接口定义在 `drivers/interface/sensor/`（v3_0/v3_1 + convert/v1_0），由接口团队维护，本仓是实现方，不反向修改 IDL（见 `AGENTS.md` 非本项目维护的目录）。
- **proxy/stub 生成代码**：由 `hdi-gen` 工具从 IDL 生成，属构建产物，不在本仓源码树中，不手动修改。
- **上层业务逻辑**：SensorService SA（传感器服务框架、权限校验、数据分发到应用）由 `miscservices/sensor` 等上层组件承担，本仓只提供 HDI 实现。
- **内核侧传感器驱动**：HAL 通过 `HdfIoService`（ioctl 等价的 Dispatch）对接 HDF 框架注册的内核/用户态传感器设备驱动（chipset），内核侧与 chipset 驱动由芯片厂商维护。
- **芯片型号选型与硬件原理图**：`chipset/` 下各型号驱动（BMI160/BMI270/APDS9960 等）由芯片厂商提供与维护，每种传感器类型独立适配，不交叉混改。
- **LiteOS 小系统专用 HAL 入口**：`ohos_lite` 定义时 BUILD.gn 走 `hal:hdi_sensor` 分支（`BUILD.gn:19`），其实现复用同一 `hal/src/` 源文件，但依赖 `hilog_lite` 而非 `hilog`。

## 系统上下文

```plantuml
@startuml
title 传感器 HDI 驱动系统上下文

box "上层（SensorService）" #LightBlue
    participant "SensorService SA\n(miscservices/sensor)" as SA
end box

box "drivers/interface/sensor\n(IDL, 接口团队维护)" #LightGreen
    participant "hdi-gen 生成的\nproxy/stub" as Proxy
end box

box "drivers/peripheral/sensor\n(本仓)" #White
    participant "HDI Service\n(hdi_service_3.0/)" as HDISvc
    participant "HDI Impl/VDI\n(hdi_impl/)" as VDI
    participant "HAL\n(hal/)" as HAL
end box

box "HDF 框架 + chipset" #LightYellow
    participant "HdfIoService\n(Dispatch/ioctl)" as IoSvc
    participant "chipset 驱动\n(BMI160/APDS9960/...)" as Chip
    participant "传感器硬件" as HW
end box

SA -> Proxy : IPC 调用 ISensorInterface 方法
Proxy -> HDISvc : SendRequest(cmdId)\nsensor_if_driver.cpp:51
HDISvc -> VDI : sensorVdiImplV1_1_->Enable/SetBatch/...\n(经 HdfLoadVdi 加载 libhdi_sensor_impl.z.so)
VDI -> HAL : SensorInterface->Enable/SetBatch/Register\n(sensor_impl.cpp:170, NewSensorInterfaceInstance)
HAL -> IoSvc : ioService->dispatcher->Dispatch\nSENSOR_IO_CMD_OPS / SENSOR_IO_CMD_GET_INFO_LIST\n(sensor_controller.c:239/186)
IoSvc -> Chip : HDF 设备驱动接收 ioctl 命令
Chip -> HW : I2C/SPI 读寄存器

HW --> Chip : 原始数据
Chip --> IoSvc : 上报传感器事件 (HdfSBuf)
IoSvc --> HAL : OnSensorEventReceived 回调\n(sensor_channel.c:133)
HAL --> VDI : recordDataCb[groupType](event)\n(sensor_channel.c:172)
VDI --> HDISvc : SensorCallbackVdi::OnDataEventVdi\n(sensor_impl.cpp:63)
HDISvc --> SA : ISensorCallback::OnDataEvent IPC 回调
@enduml
```

数据流存在两条主路径：

- **控制路径（下行）**：SA → proxy → `SensorInterfaceDriverDispatch`（`sensor_if_driver.cpp:33`）→ `SensorIfService::Enable/SetBatch/...`（`sensor_if_service.cpp`）→ `sensorVdiImplV1_1_`（VDI 接口，`hdi_impl/sensor_impl.cpp`）→ `SensorInterface`（HAL，`hal/src/sensor_controller.c`）→ `HdfIoService::Dispatch` → chipset。
- **数据路径（上行）**：硬件产生数据 → chipset 填充 `SensorEvents` → HDF 事件上报 → `OnSensorEventReceived`（`sensor_channel.c:133`）按 sensorId 判定 groupType（128–160 为医疗，其余为传统）→ `ConvertSensorData` 单位换算 → `CopyEventData` 缓存最近 10 条用于 dump → `recordDataCb[groupType]` 回调 → `TradtionalSensorDataCallback`/`MedicalSensorDataCallback`（`sensor_impl.cpp:69`/`sensor_impl.cpp:81`）→ `ReportSensorEventsData`（`sensor_impl.cpp:39`）分发到已注册的 `ISensorCallbackVdi` → `SensorCallbackVdi::OnDataEventVdi`（`sensor_callback_vdi.cpp:44`）→ `ReportEachClient`（`sensor_clients_manager.cpp`）按 serviceId 分发到各 SA 客户端。

## 核心输入

| 输入类别 | 来源 | 主要参数/触发时机 | 入口符号 |
|---|---|---|---|
| 接口调用 Enable | SensorService proxy IPC | `DeviceSensorInfo{deviceId,sensorType,sensorId,location}`，使能传感器 | `SensorIfService::Enable`（`sensor_if_service.cpp:716`） |
| 接口调用 Disable | SensorService proxy IPC | `DeviceSensorInfo`，去使能 | `SensorIfService::Disable`（`sensor_if_service.cpp:734`） |
| 接口调用 SetBatch | SensorService proxy IPC | `DeviceSensorInfo` + `samplingInterval`(ns) + `reportInterval`(ns) | `SensorIfService::SetBatch`（`sensor_if_service.cpp:746`） |
| 接口调用 SetMode/SetOption | SensorService proxy IPC | `DeviceSensorInfo` + mode/option | `sensor_if_service.cpp:766`/`sensor_if_service.cpp:796` |
| 接口调用 Register/Unregister | SensorService proxy IPC | groupId(0/1) + `ISensorCallback` 远程对象 | `sensor_if_service.cpp:847`/`sensor_if_service.cpp:885` |
| 接口调用 SetSdcSensor | SensorService proxy IPC | `DeviceSensorInfo` + enabled + rateLevel | `SensorIfService::SetSdcSensor`（`sensor_if_service.cpp:979`） |
| 接口调用 RegSensorPlugCallBack | SensorService proxy IPC | `ISensorPlugCallback`（仅 product 模式生效） | `sensor_if_service.cpp:1202` |
| 传感器硬件事件 | HDF IoServiceGroup 事件上报 | `SensorEvents` + data buffer，硬件按配置周期上报 | `OnSensorEventReceived`（`sensor_channel.c:133`） |
| IPC 客户端死亡通知 | DeathRecipient | 远程 callback 对象销毁时触发清理 | `SensorIfService::OnRemoteDied`（`sensor_if_service.cpp:485`） |
| Dump 请求 | `hidumper` / devhost dump | 参数 `-h`/`-l`/`-d` | `DevHostSensorDump`（`sensor_dump.c:196`）/ `GetSensorDump`（`sensor_hdi_dump.h:59`） |
| 特性开关配置 | `sensor.gni` 编译期 | community/model/lite_support_test/tv_flag 四个开关 | `sensor.gni:1` |

## 核心输出

| 输出类别 | 接收方 | 业务作用 | 关键符号 |
|---|---|---|---|
| 传感器信息列表 | SensorService | 供上层枚举可用传感器并展示/选择 | `GetAllSensorInfo`（`sensor_if_service.cpp:665`）返回 `vector<HdfSensorInformation>` |
| 传感器数据事件 | SensorService（经 `ISensorCallback::OnDataEvent`） | 上报 `HdfSensorEvents`（含 sensorId、timestamp、data、mode），供应用消费 | `SensorCallbackVdi::OnDataEvent`（`sensor_callback_vdi.cpp:63`）→ `ReportEachClient` |
| 使能/配置结果码 | SensorService | 返回 `SENSOR_SUCCESS`(0) 或负值错误码，驱动上层重试/报错 | `EnableSensorInternal`（`sensor_if_service.cpp:193`）返回 int32_t |
| SDC 传感器信息 | SensorService | 返回 `SdcSensorInfo`（offset/ddrSize/memAddr 等），用于直通共享内存配置 | `GetSdcSensorInfo`（`sensor_if_service.cpp:1071`） |
| ioctl 命令 | HDF 设备驱动（chipset 侧） | `SENSOR_IO_CMD_GET_INFO_LIST`(0)/`SENSOR_IO_CMD_OPS`(1) + 子命令 ENABLE/DISABLE/SET_BATCH/SET_MODE/SET_OPTION/READ_DATA | `sensor_controller.c:239`（`SendSensorMsg`） |
| Dump 文本 | hidumper / 调试终端 | `-l` 打印传感器列表与状态，`-d` 打印最近 10 条数据 | `SensorShowList`（`sensor_dump.c:53`）/ `SensorShowData`（`sensor_dump.c:149`） |
| HiTrace 埋点 | trace 分析工具 | 关键方法进出埋点（`SENSOR_TRACE`/`StartTrace`/`FinishTrace`），用于性能分析 | `sensor_trace.h:22`–`34`；`sensor_impl.cpp:122` 等多处 |
| 日志 | hilog | `HDF_LOGI/E/D` 带调用 pid 与 sensorHandle，用于问题定位 | `sensor_uhdf_log.h:24`（LOG_DOMAIN=0xD002516） |
