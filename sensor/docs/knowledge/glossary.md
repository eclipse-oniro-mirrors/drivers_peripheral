# 术语表

## 传感器类型标签（SensorTypeTag / `sensor_type.h:73`）

枚举值，定义传感器的业务类别，是 sensorId 与 SensorHandle 的核心字段。物理传感器类型 ID 1–19、255 为上限；128–160 区间为医疗传感器（`SENSOR_TYPE_MEDICAL_BEGIN`/`SENSOR_TYPE_MEDICAL_END`）；256+ 为融合/虚拟传感器（方向、重力、线性加速度、旋转矢量、未校准类、计步、姿态、心率等）。`OnSensorEventReceived`（`sensor_channel.c:162`）据此划分 `MEDICAL_SENSOR_TYPE`/`TRADITIONAL_SENSOR_TYPE` 分组，医疗组需上层独立权限校验。该枚举是 ABI 契约，变更需评估下游 SensorService 与芯片厂商 SDK。

## 传感器分组（SensorGroupType / groupId / `sensor_type.h:165`）

将传感器分为传统传感器（`TRADITIONAL_SENSOR_TYPE=0`，sensorId 不在 128–160）与医疗传感器（`MEDICAL_SENSOR_TYPE=1`，sensorId 在 128–160）。`Register`/`Unregister` 以 groupId 为键管理回调，VDI 层 `g_groupIdCallBackMap`（`sensor_impl.cpp:35`）按 groupId 聚合多个 `ISensorCallbackVdi`，HAL 层 `recordDataCb[2]`（`sensor_manager.h:41`）按 groupId 存储单回调。groupId 越界（< 0 或 > 1）返回 `SENSOR_INVALID_PARAM`。

## 传感器信息（SensorInformation / `sensor_type.h:179`）

传感器的静态元数据结构，含 sensorName、vendorName、firmwareVersion、hardwareVersion、sensorTypeId、sensorId、maxRange、accuracy、power、minDelay、maxDelay、fifoMaxEventCount。HAL 层 `GetSensorInfo`（`sensor_controller.c:153`）从 HDF 服务的 `SENSOR_IO_CMD_GET_INFO_LIST` 回复中反序列化 `SensorBasicInformation`（内核定义，`sensor_controller.h:42`，maxRange/accuracy/power 为 int32）并转为 float 字段的 `SensorInformation`。加速度计类型在 `SetSensorIdClassification`（`sensor_controller.c:79`）中按 `HDI_SENSOR_GRAVITY` 等系数换算量程/精度/功耗。HDI Service 通过 `GetAllSensorInfo`（`sensor_if_service.cpp:665`）将其转为 `HdfSensorInformationVdi` 再转为 `V3_0::HdfSensorInformation`。

## 传感器事件数据（SensorEvents / HdfSensorEvents / `sensor_type.h:203`）

传感器上报的数据单元，含 sensorId、version、timestamp(ns)、option、mode、data(uint8_t*)、dataLen。HAL 层 `OnSensorEventReceived`（`sensor_channel.c:133`）从 HDF 事件 sbuf 反序列化两段（SensorEvents 头 + data buffer），`data` 指向 sbuf 内部缓冲。VDI 层 `HdfSensorEventsVdi`（`isensor_callback_vdi.h:37`）将 `data` 改为 `std::vector<uint8_t>` 拷贝以跨 IPC 传递。V3_0 的 `HdfSensorEvents` 额外含 `DeviceSensorInfo deviceSensorInfo` 四元组。

## 传感器句柄（SensorHandle / `isensor_interface_vdi.h:30`）

继承自 `V3_0::DeviceSensorInfo` 的四元组标识：`deviceId`、`sensorType`、`sensorId`、`location`。product 模式下 `operator==`/`std::hash` 比较全部四元组，非 product 模式仅比较 `sensorType`（`isensor_interface_vdi.h:31`/`isensor_interface_vdi.h:59`）。该模式由 `GetSensorProductMode()`（`isensor_interface_vdi.h:24`）全局标志决定，在 `SensorIfService::GetSensorVdiImpl` 加载 product VDI 时置 true（`sensor_if_service.cpp:86`）。`SensorClientsManager` 与 `SensorIfService` 的所有 `unordered_map<SensorHandle, ...>` 依赖此 hash 语义。

## HDI（Hardware Driver Interface / `sensor_if.h`）

硬件驱动接口，本仓对外提供 C 风格 `SensorInterface` 结构体（函数指针表，`sensor_if.h:60`）与 IDL 生成的 C++ `ISensorInterface`（V3_1）。`SensorInterface` 通过 `NewSensorInterfaceInstance`（`sensor_manager.c:150`）获取单例，由 HAL 层 `GetSensorDeviceMethods`（`sensor_controller.c:495`）填充函数指针。HDI Service 层 `SensorIfService`（`sensor_if_service.h:37`）实现 IDL 的 C++ 接口，经 `sensor_if_driver.cpp` 的 `HdfDriverEntry` 注册为 HDF 服务供 proxy IPC 调用。

## VDI（Vendor Driver Interface / `isensor_interface_vdi.h`）

厂商驱动接口，本仓中指 HDI Service 与 HDI Impl 之间的动态加载边界。`SensorIfService` 构造时 `HdfLoadVdi("libhdi_product_sensor_impl.z.so")` 或回退 `HdfLoadVdi("libhdi_sensor_impl.z.so")`（`sensor_if_service.cpp:83`/`sensor_if_service.cpp:90`），获取 `WrapperSensorVdi*`（`isensor_interface_vdi.h:226`）并取 `sensorModule` 即 `ISensorInterfaceVdi*`。`SensorImpl`（`sensor_impl.h:29`）实现该接口，通过 `HDF_VDI_INIT(g_sensorVdi)`（`sensor_impl.cpp:454`）导出 VDI 实例。版本通过 `HdfGetVdiVersion` 校验必须为 1。

## SDC（Sensor Direct Channel / SdcSensorInfo / `sensor_type.h:220`）

传感器直通通道，面向低时延场景。`SdcSensorInfo` 含 offset、sensorId、ddrSize、minRateLevel、maxRateLevel、memAddr，描述共享内存直传配置。`SetSdcSensor`（`sensor_if_service.cpp:979`）按 `rateLevel` 计算 `samplingInterval = 1e9/rateLevel`（`CalculateSamplingInterval`，`sensor_if_service.cpp:1011`），通过 `VoteEnable`/`VoteInterval`（`sensor_if_service.cpp:946`/`sensor_if_service.cpp:961`）多服务投票后 `EnableSdcSensor`/`DisableSdcSensor`。SDC 与 SA（普通 SA 通道）配置在 `SensorClientsManager` 中分两套 map（`sensorConfig_` vs `sdcSensorConfig_`）独立维护，`AdjustSensorConfig` 取两者最小采样间隔合并下发（`sensor_if_service.cpp:219`）。

## 传感器插拔回调（PlugCallback / RegSensorPlugCallBack / `sensor_if_service.cpp:1202`）

v3_0 IDL 新增的传感器热插拔回调接口。`RegSensorPlugCallBack`/`UnRegSensorPlugCallBack` 仅在 product 模式下转发到 VDI 实现（`sensor_if_service.cpp:1211`），非 product 模式直接返回成功但不生效。对应 IDL 在 `drivers/interface/sensor/v3_0/ISensorPlugCallback.idl`。该能力用于动态传感器（如 USB 传感器）的上下线通知。

## 传感器转换（Convert / SensorConvertImpl / `sensor_convert_impl.cpp`）

`hdi_service_3.0/convert_sensor/` 提供的传感器数据转换适配层，实现 `ISensorConvertInterfaces`（`sensor_convert_impl.h:29`）。`ConvertSensorData`（`sensor_convert_impl.cpp:55`）当前为占位实现返回 `HDF_ERR_NOT_SUPPORT`，用于旧版接口转换预留。对应 IDL 在 `drivers/interface/sensor/convert/v1_0`。该层由 `BUILD.gn:26` 在 community 特性下构建为 `libsensor_convert_interfaces_service_1.0`。

## 传感器模式（SensorModeType / `sensor_type.h:151`）

数据上报模式枚举：`SENSOR_MODE_DEFAULT`(0)、`SENSOR_MODE_REALTIME`(1，每次一组)、`SENSOR_MODE_ON_CHANGE`(2，状态变化上报)、`SENSOR_MODE_ONE_SHOT`(3，仅一次)、`SENSOR_MODE_FIFO_MODE`(4，按缓存大小)。由 `SetMode`（`sensor_if.h:123`）设置，经 `SensorIfService::SetMode`（`sensor_if_service.cpp:766`）透传 VDI→HAL→chipset。

## 传感器状态列表（sensorStatusList / `sensor_controller.c:35`）

全局 `int32_t[SENSOR_TYPE_MAX]` 数组，记录每个 sensorId 的使能状态（`SENSOR_STATUS_ENABLE=1`/`SENSOR_STATUS_DISENABLE=0`）。`EnableSensor`/`DisableSensor`（`sensor_controller.c:273`/`sensor_controller.c:306`）在 Dispatch 成功后更新对应下标；`GetSensorStatus`（`sensor_controller.c:36`）供 dump（`sensor_dump.c:67`）查询显示。注意该数组以 sensorId 为下标，仅对 sensorId < `SENSOR_TYPE_MAX`(256) 有效。

## 死亡通知（CallBackDeathRecipient / `callback_death_recipient.h:27`）

IPC 客户端死亡监听器，继承 `IRemoteObject::DeathRecipient`。`AddSensorDeathRecipient`（`sensor_if_service.cpp:443`）为每个注册的 `ISensorCallback` 远程对象 `AddDeathRecipient`，并记入 `g_callBackDeathRecipientMap`（`sensor_if_service.cpp:49`）。客户端进程死亡时 `OnRemoteDied`（`sensor_if_service.cpp:485`）遍历 `callbackMap` 移除并 `DisableUnusedSensors`，防止传感器无法关闭与资源泄漏。

## 特性开关（sensor.gni / `sensor.gni:1`）

编译期特性开关，通过 GN `declare_args` 定义 4 个：`drivers_peripheral_sensor_feature_community`（默认 true，控制 hdi_impl 与 convert_sensor 构建）、`drivers_peripheral_sensor_feature_lite_support_test`（默认 false）、`drivers_peripheral_sensor_feature_model`（默认 false）、`drivers_peripheral_sensor_feature_tv_flag`（默认 false，TV 平台标志）。必须与 `bundle.json` 的 `component.features` 列表一致。
