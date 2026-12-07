# 编码铁律

## 并发模型与锁顺序

- **禁止**在持有 VDI 层 `g_mutex` 时调用 HAL 层 `sensorInterface->Register`/`Unregister`（其内部获取 `SensorDevManager::eventMutex`），**必须**先释放 `g_mutex` 再调用 HAL。同样**禁止**在持有 `g_mutex` 时执行任何可能触发 `eventMutex` 的路径。依据 `hdi_impl/sensor_impl.cpp:267`（Register）与 `hdi_impl/sensor_impl.cpp:352`（UnregisterImpl）的 FCT bug1 修复注释：数据上报路径 `OnSensorEventReceived`(eventMutex) → `ReportSensorEventsData`(g_mutex) 与 IPC 注册路径 g_mutex→eventMutex 锁序相反，嵌套会 AB-BA 死锁。正确做法是分段加锁：查表/改表用 `std::lock_guard` 临界区，调 HAL 在临界区外。
- **禁止**在 `hdi_service_3.0/` 的 HDI 方法中省略 `sensorServiceMutex_` 串行化。所有 `V3_1::ISensorInterface` 覆写方法（`Enable`/`Disable`/`SetBatch`/`Register`/`SetSdcSensor` 等）**必须**在入口 `std::unique_lock<std::mutex> lock(sensorServiceMutex_)`，保护 `callbackMap`、`sdcIntervalMap_`、`hdfSensorInformations` 与 VDI 调用的串行性（`sensor_if_service.cpp:724` 等）。
- **禁止**跨 `SensorClientsManager` 多个 mutex 持锁嵌套调用会回调本类的方法。`SensorClientsManager` 用 6 个独立 mutex（`clientsMutex_`/`sensorUsedMutex_`/`sensorConfigMutex_`/`sdcSensorConfigMutex_`/`sensorInfoMutex_`/`sensorsDataPackMutex_`，`sensor_clients_manager.h:74`）分治，每个只保护对应数据结构，访问时按需加锁、不可一次持全部锁。

## 错误处理与资源回收

- **禁止**忽略 IPC 客户端死亡导致的资源泄漏，**必须**为每个注册的 `ISensorCallback` 远程对象添加 `CallBackDeathRecipient`。依据 `sensor_if_service.cpp:443`（`AddSensorDeathRecipient`）与 `callback_death_recipient.h:27`：死亡回调 `OnRemoteDied` 需遍历 `callbackMap` 清理并 `DisableUnusedSensors`，否则已退出的 SA 客户端仍占用传感器导致硬件无法关闭。
- **禁止**在 `SendSensorMsg`/`HdfSbufObtain` 失败路径上不回收 `HdfSBuf`，**必须**成对 `HdfSbufRecycle`。依据 `hal/src/sensor_controller.c` 中每个操作（`EnableSensor`/`DisableSensor`/`SetSensorBatch` 等）的错误分支均显式 `HdfSbufRecycle(msg)`；`ReadData` 使用 `goto ERROR` 统一回收 msg 与 reply（`sensor_controller.c:483`）。
- **禁止**在 `Register` 成功但后续步骤失败时不回滚，**必须**调用 `RollbackRegisterFailure` 撤销 `AddCallbackMap` 与 death recipient。依据 `sensor_if_service.cpp:826`：VDI `Register` 失败后需从 `callbackMap` 移除并 `RemoveSensorDeathRecipient`，否则状态不一致。
- **禁止**在 chipset 驱动 `Init` 失败时不释放已分配资源，**必须**在 `Release` 中 `AccelReleaseCfgData` + `OsalMemFree`。依据 `accel_bmi160.c:210`（`Bmi160ReleaseDriver`）。

## IPC 回调与生命周期

- **禁止**重复向 VDI 层 `Register` 同一 groupId 的 HAL 回调。`SensorImpl::Register` 中 `g_groupIdCallBackMap[groupId]` 已存在时直接 `push_back` 新 `ISensorCallbackVdi` 并返回成功，**不**再调用 `sensorInterface->Register`（`sensor_impl.cpp:289`）。只有该 groupId 首次注册才向 HAL 注册 `TradtionalSensorDataCallback`/`MedicalSensorDataCallback`。
- **禁止**在 `Unregister` 时当 vector size > `CALLBACK_CTOUNT_THRESHOLD`(1) 时调用 HAL `Unregister`，**只能** `erase` 当前回调；仅当剩最后一个时才调 HAL `Unregister` 并 `erase(groupId)`（`sensor_impl.cpp:379`）。违反会导致其他仍订阅的客户端丢失数据。
- **禁止**用裸 `IRemoteObject*` 作为 `callbackMap` 的 key，**必须**用 `sptr<IRemoteObject>` 管理引用计数，并通过 `g_callBackDeathRecipientMap`（`sensor_if_service.cpp:49`）建立 `IRemoteObject* → CallBackDeathRecipient` 映射以便移除。

## 内存与缓冲区安全

- **禁止**使用未检查长度的 `memcpy`/`strcpy`，**必须**用 `bounds_checking_function` 的 `memcpy_s`/`memset_s`/`sprintf_s`。依据 `sensor_controller.c:122`（`GetSensorInfoFromReply`）、`sensor_channel.c:86`（`CopyEventData`）、`sensor_dump.c:80`（`sprintf_s`）；仓内 cflags 强制 `-Wall -Wextra -Werror`，`hal/BUILD.gn` 标准/小系统均依赖 `bounds_checking_function:libsec_shared`（`hal/BUILD.gn:43`/`hal/BUILD.gn:107`）。
- **禁止**对 `event->data`/`event` 本身不做 NULL 校验即解引用。**必须**先 `CHECK_NULL_PTR_RETURN_VALUE(event, SENSOR_NULL_PTR)`；HAL 层统一用 `sensor_common.h:22` 的 `CHECK_NULL_PTR_RETURN_VALUE`/`CHECK_NULL_PTR_RETURN` 宏。依据 `sensor_channel.c:81`、`sensor_controller.c:156`、`accel_bmi160.c:35`。
- **禁止**用 `event->data`（`uint8_t*`）直接当 `int32_t*`/`float*` 访问而不校验 `dataLen` 对齐。`ConvertSensorData`（`sensor_channel.c:112`）按 `dataLen / sizeof(int32_t)` 计算轴数并原地转换；`DataToStr`（`sensor_callback_vdi.cpp:117`）校验 `dataLen < sizeof(float)` 或 `> DATA_LEN(256)` 时拒绝。
- **禁止**在 `ConvertSensorData` 之外修改 `event->data` 的类型语义而不更新 `g_sensorCovertCoff` 系数表。系数表（`sensor_channel.c:40`）按 `sensorTypeId` 定义每轴换算系数（如加速度 `ACCEL_ACCURACY = g/1000/1000`），新增传感器类型必须补表项否则数据单位错误。

## 构建与特性开关

- **禁止**修改 `sensor.gni` 的 `declare_args` 不同步 `bundle.json` 的 `features` 列表。两者必须一一对应：`drivers_peripheral_sensor_feature_model`、`drivers_peripheral_sensor_feature_community`、`drivers_peripheral_sensor_feature_lite_support_test`、`drivers_peripheral_sensor_feature_tv_flag`（`sensor.gni:1` 与 `bundle.json:15`）。`community` 默认 `true`，其余默认 `false`。
- **禁止**在标准系统构建中省略 `hdi_impl:libhdi_sensor_impl` 与 `convert_sensor` 依赖。`BUILD.gn:24` 中 `drivers_peripheral_sensor_feature_community` 为真时必须同时包含 `hdi_service_3.0/convert_sensor:libsensor_convert_interfaces_service_1.0` 与 `hdi_impl:libhdi_sensor_impl`，否则 VDI 库缺失导致 `HdfLoadVdi` 失败。
- **禁止**新增 chipset 驱动不放在 `chipset/<传感器类型>/` 对应目录，**禁止**以通用名命名（必须用芯片型号如 `bmi160`、`apds9960`）。依据 `AGENTS.md` 项目特定陷阱与 `accel_bmi160.c:226`（`moduleName = "HDF_SENSOR_ACCEL_BMI160"`）。
- **禁止**在 `hal/` 中引入 `ipc`/`c_utils` 等 `hdi_service_3.0/` 专属依赖。`hal/BUILD.gn` 标准系统仅依赖 `bounds_checking_function`/`hdf_core`/`hilog`（`hal/BUILD.gn:106`），小系统仅 `hilog_lite`（`hal/BUILD.gn:43`），以保证小系统可独立构建。

## 可观测性埋点

- **禁止**在新增 HDI 方法或 VDI 调用路径上省略 HiTrace 埋点。**必须**用 `utils/include/sensor_trace.h` 的 `SENSOR_TRACE`/`SENSOR_TRACE_PID`/`SENSOR_TRACE_MSG`/`SENSOR_TRACE_START`+`SENSOR_TRACE_FINISH` 宏对（tag=`HITRACE_TAG_HDF`）。依据 `sensor_if_service.cpp` 中所有方法入口均有 `SENSOR_TRACE_*`，VDI 调用前后配对 `SENSOR_TRACE_START("sensorVdiImplV1_1_->Enable")`/`SENSOR_TRACE_FINISH`（`sensor_if_service.cpp:202`）。
- **禁止**用非本仓 LOG_DOMAIN。**必须** `#include "sensor_uhdf_log.h"`，其固定 `LOG_DOMAIN = 0xD002516`（`sensor_uhdf_log.h:24`）；HDI Service 用 `#define HDF_LOG_TAG hdi`，回调用 `cb`，VDI 用 `uhdf_sensor_service`，chipset 用 `khdf_sensor_accel_driver` 等模块专属 tag。
