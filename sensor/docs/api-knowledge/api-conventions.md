# sensor API设计与变更约束

新增或修改本模块API前必读。本页是**API层面的模块铁律**；本仓无 docs/knowledge/ 目录，通用编码约束见 `AGENTS.md`，不重复。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498`。本页规则必须从当前代码/构建配置中核实得出；社区通用规范仅在与本仓实际一致时引用。

## 命名与风格

- **C 接口**：`interfaces/include/sensor_if.h` 用 `SensorInterface` 结构体（函数指针表），方法名首字母大写驼峰（`GetAllSensors`、`Enable`、`Disable`、`SetBatch`、`SetMode`、`SetOption`、`Register`、`Unregister`、`ReadData`、`GetSdcSensorInfo`）；取实例用 `NewSensorInterfaceInstance`/`FreeSensorInterfaceInstance`。
- **C++ VDI 接口**：`interfaces/v1_0/isensor_interface_vdi.h` 用 `ISensorInterfaceVdi`（`I` 前缀），命名空间 `OHOS::HDI::Sensor::V1_1`；回调 `ISensorCallbackVdi`，方法 `OnDataEventVdi`/`OnDataEvent`/`HandleCallbackDeath`。
- **HDI 服务**：`hdi_service_3.0/sensor_if_service.h` 用 `SensorIfService`（无 `I` 前缀，是 `V3_1::ISensorInterface` 的实现类）；命名空间 `OHOS::HDI::Sensor::V3_0`（注意实现类放在 V3_0 命名空间但继承 V3_1 接口，见 `sensor_if_service.h:31-37`）。
- **HDF 模块名**：`moduleName = "sensor_service"`（`hdi_service_3.0/sensor_if_driver.cpp:107`），HDI 服务统一用此名注册到 HDF 框架。
- **日志域**：`LOG_DOMAIN = 0xD002516`（`utils/include/sensor_uhdf_log.h`），全仓一致，新增文件复用此值；日志 tag 用 `uhdf_sensor_service`（hdi_impl）/`hdi`（hdi_service_3.0）/`uhdf_sensor_service`（hal）。
- **头文件放置规则**：对外 C 头放 `interfaces/include/`；C++ VDI 头放 `interfaces/v1_0/`；HDI 服务实现头放 `hdi_service_3.0/`（不入 `interfaces/`）；HAL 内部头放 `hal/include/`（不入 `interfaces/`）；工具头放 `utils/include/`。
- **chipset 驱动命名**：以芯片型号命名（如 `accel_bmi160.c`、`accel_bmi270.c`、`accel_mic6200.c`、`accel_mxc6655xa.c`），按传感器类型分目录（`chipset/accel/`、`chipset/gyro/`、`chipset/als/` 等），不用通用名。

## 错误码

- 本模块错误码定义头文件：`interfaces/include/sensor_type.h` 中 `enum SensorStatus`（`SENSOR_SUCCESS`=0、`SENSOR_FAILURE`=-1、`SENSOR_NOT_SUPPORT`=-2、`SENSOR_INVALID_PARAM`=-3、`SENSOR_INVALID_SERVICE`=-4、`SENSOR_NULL_PTR`=-5）。
- HDI 服务层额外使用 `hdf_base.h` 的 `HDF_SUCCESS`/`HDF_FAILURE`/`HDF_ERR_INVALID_PARAM`（VDI 加载失败、`sensorVdiImplV1_1_==nullptr` 等场景）。
- 新增错误码规则：在 `enum SensorStatus` **追加**新值（不复用已有值），与公共错误码（HDF 系列）的关系保持"业务码用 SensorStatus、框架码用 HDF_"区分；跨仓 IDL 错误码在 `drivers/interface/sensor` 定义，本仓不新增 IDL 错误码。
- 关键区分：`SENSOR_NOT_SUPPORT`（传感器不存在/`sensorId` 无效，如 `Enable` 不在列表的 ID）vs `SENSOR_INVALID_PARAM`（参数越界，如 `groupId` 超出 TRADITIONAL_SENSOR_TYPE 与 MEDICAL_SENSOR_TYPE 范围）vs `SENSOR_INVALID_SERVICE`（`InitSensorManager` 取 HDF service 失败）。

## 权限与安全

- **本仓不做 `ohos.permission.*` 校验**：HDI 服务层、VDI 层、C 层均无权限声明（`bundle.json` `syscap`=[]）；权限校验在上层 SensorService SA 侧，本仓作为 HDI 实现方默认信任上层调用。
- **系统API边界**：本仓所有接口仅对系统内部暴露（`inner_kits`），不对三方应用直接开放；`innerapi_tags` 在跨仓 IDL 标记 `["chipsetsdk","platformsdk_indirect"]`，本仓实现继承此边界。
- **医疗传感器**：`SensorTypeTag` 中类型 ID 128-160（`SENSOR_TYPE_MEDICAL_BEGIN`-`SENSOR_TYPE_MEDICAL_END`）的医疗传感器涉及医疗合规性与权限校验，新增/修改需同步 sensorservice 的权限逻辑（AGENTS.md 明确约束）。
- **IPC入口**：HDI 服务由 HDF 框架的 `HdfDeviceIoService` 暴露，`serviceId=HdfRemoteGetCallingPid()` 用于多客户端区分；本仓不直接校验 token，由 HDF 框架隐式隔离。
- **敏感信息约束**：日志中不输出原始数据内容（`sensor_impl.cpp` 的 `ReportSensorEventsData` 仅记录 sensorId/timestamp 等，不 dump data 指针解引用内容）；`SensorHdiDump` 的 dump 输出受 `SENSOR_DEBUG` 宏控制（`build_variant == "root"` 时定义，见 `hdi_service_3.0/BUILD.gn:32-34`）。

## 兼容性与版本

- **IPC与序列化**：HDI 接口码由跨仓 hdi-gen 按 IDL 方法顺序生成（`drivers/interface/sensor/v3_0/sensor_stub_3.0.map`、`drivers/interface/sensor/v3_1/sensor_stub_3.1.map`）；**IDL 方法顺序是 ABI 契约，禁止删改重排，新增必须追加**；序列化结构（`HdfSensorInformation`、`HdfSensorEvents`、`DeviceSensorInfo`、`SensorHandle` 等）字段顺序同样不可调整。
- **枚举与ID**：`SensorTypeTag` 枚举值已发布即固定，新增必须追加、不删改重排（跨仓 `drivers/interface/sensor/v3_0/SensorTypes.idl` 与 `drivers/interface/sensor/v3_1/SensorTypes.idl` 需同步）；医疗传感器 ID 128-160 区间已划定，新增医疗传感器在此区间内追加；`SensorHandle` 四元组（deviceId/sensorType/sensorId/location）是 product 模式的匹配键，非 product 模式仅按 `sensorType` 匹配（见 `interfaces/v1_0/isensor_interface_vdi.h` 中 `SensorHandle::operator==`）。
- **HDI版本化**：v3_0 是含完整回调（`ISensorCallback`+`ISensorPlugCallback`）的基线版本，v3_1 通过 `proxy_deps`/`stub_deps` 复用 v3_0 回调（`drivers/interface/sensor/v3_1/BUILD.gn` 中 `proxy_deps=["../v3_0:libsensor_proxy_3.0"]`、`stub_deps=["../v3_0:libsensor_stub_3.0"]`、`no_other_header_files=true`）；新功能优先在 v3_1 开发，v3_0 仅维护兼容；**不要在 v3_1 目录新增 `ISensorCallback.idl` 或 `ISensorPlugCallback.idl`**（破坏复用机制）。
- **转换层独立性**：`drivers/interface/sensor/convert/v1_0/` 传感器转换适配层与主接口解耦，独立 IDL、独立 BUILD.gn、独立 so；修改主接口不一定需要修改转换层，但需评估转换层是否引用主接口类型。
- **legacy 版本**：跨仓 `drivers/interface/sensor/v1_0`、`v1_1`、`v2_0`、`v2_1` 是 legacy（不在活跃构建），本仓 `hdi_service/`（旧版 v1_0/v2_0 时代）对应 legacy，**不要降级使用旧版 `hdi_service/`**——新功能在 `hdi_service_3.0/` 开发（AGENTS.md 明确约束）。
- **原生套件/公共API**：本仓不直接维护 原生套件/d.ts（`@ohos.sensor` d.ts 在跨仓 `interface/sdk_c`），本仓是 HDI 实现方；d.ts API 评审走 `interface/sdk_c` 流程，本仓不涉及。

## syscap与产品适配

- `bundle.json` `syscap`=[]（本仓无 syscap 声明；原生套件/d.ts syscap 在跨仓 `interface/sdk_c` 声明）。
- `adapted_system_type`=["standard","small"]：standard 系统构建 `hdi_service_3.0:hdi_sensor_service_3.0`（HD I服务+VDI），small（lite）系统构建 `hal:hdi_sensor`（直接 C 接口，见 `BUILD.gn:18-30` 的 `if (defined(ohos_lite))` 分支）。
- 特性开关（`sensor.gni`）与 API 行为关系：
  - `drivers_peripheral_sensor_feature_community`（默认 true）：控制 `convert_sensor:libsensor_convert_interfaces_service_1.0` 与 `hdi_impl:libhdi_sensor_impl` 是否构建（`BUILD.gn:24-29`）；关闭后 HDI 服务无法加载 VDI（`HdfLoadVdi` 失败）。
  - `drivers_peripheral_sensor_feature_model`（默认 false）：控制 standard 系统测试目标集合是否构建（`test/BUILD.gn` 中 `if (drivers_peripheral_sensor_feature_model)` 分支）。
  - `drivers_peripheral_sensor_feature_lite_support_test`（默认 false）：控制 lite 系统测试是否构建（`test/BUILD.gn` lite 分支 `if (drivers_peripheral_sensor_feature_lite_support_test)`）。
  - `drivers_peripheral_sensor_feature_tv_flag`（默认 false）：TV 平台标志，影响特性可用性。
- `ohos_lite` 条件编译：lite 系统 HAL 不含 `sensor_dump.c`（`hal/BUILD.gn:27-31` 的 sources 仅含 `sensor_channel.c`/`sensor_controller.c`/`sensor_manager.c`，standard 才含 `sensor_dump.c`），且依赖 `hilog_lite:hilog_shared` 而非 `hilog:libhilog`。

## DFX要求

- **HiTrace**：`utils/include/sensor_trace.h` 提供 `SENSOR_TRACE`/`SENSOR_TRACE_PID`/`SENSOR_TRACE_MSG`/`SENSOR_TRACE_PID_MSG`/`SENSOR_TRACE_START`/`SENSOR_TRACE_FINISH` 宏，tag 为 `HITRACE_TAG_HDF`；新增传感器数据路径需添加 trace 埋点（AGENTS.md 明确要求）；`sensor_if_service.cpp` 已在 `SetBatchConfig`/`UpdateSensorModeConfig`/`EnableSensorInternal` 等关键路径埋点。
- **HiLog**：`utils/include/sensor_uhdf_log.h` 定义 `LOG_DOMAIN=0xD002516`，全仓复用；日志 tag 按子目录区分（`uhdf_sensor_service`/`hdi`/`uhdf_sensor_service`）；日志级别用 `HDF_LOGI`/`HDF_LOGE`/`HDF_LOGD`。
- **HiSysEvent**：本仓无 `hisysevent.yaml`，无 HiSysEvent 埋点要求（事件上报由上层 SensorService SA 负责）。
- **dump 支持**：`hdi_service_3.0/sensor_hdi_dump.cpp` 提供 `SensorHdiDump` 类与 `GetSensorDump` 函数，通过 `DevHostRegisterDumpHost(GetSensorDump)` 注册（`#ifdef SENSOR_DEBUG` 时启用，见 `sensor_if_service.cpp:128-130`）；`SensorShowList`/`SensorShowData`/`SensorShowClient` 输出传感器列表、数据、客户端信息；新增传感器数据维度需在 `sensor_hdi_dump.h` 的 `enum`（MEM_X/MEM_XY/MEM_XYZ/MEM_UNCALIBRATED/MEM_POSTURE/MEM_SPE_RGB）中追加。
- **打印限频**：`SensorClientsManager::IsSensorNeedPrint`/`ReSetSensorPrintTime` 控制数据打印频率，避免日志淹没；`COMMON_REPORT_FREQUENCY`=1000000000ns（1s）。

## 变更检查清单

### 新增API

- [ ] 声明位置符合"命名与风格"规则：C 接口放 `interfaces/include/`，C++ VDI 放 `interfaces/v1_0/`，HDI 服务实现放 `hdi_service_3.0/`，HAL 内部放 `hal/include/`，chipset 放 `chipset/<类型>/`
- [ ] 错误码已在 `interfaces/include/sensor_type.h` 的 `enum SensorStatus` 追加（不复用已有值）
- [ ] 权限/syscap/适配范围已评估并声明（本仓 `syscap`=[]，权限在 SA 侧；医疗传感器需评估权限校验）
- [ ] HDI 接口新增方法已在跨仓 `drivers/interface/sensor/v3_0/ISensorInterface.idl` 或 `drivers/interface/sensor/v3_1/ISensorInterface.idl` 末尾追加（走接口评审，不手改生成代码）
- [ ] 新增 `SensorTypeTag` 枚举值已在 `interfaces/include/sensor_type.h` 与跨仓 `SensorTypes.idl` 同步追加（不删改重排）
- [ ] 新增芯片驱动已放在 `chipset/<传感器类型>/` 对应目录，以芯片型号命名
- [ ] 新增传感器数据路径已在 `utils/include/sensor_trace.h` 的 trace 宏覆盖范围内，必要时新增埋点
- [ ] 单测/接口测试已新增（`test/unittest/hdi/hdf_sensor_hdi_test.cpp` 或对应目录；fuzztest 在 `test/fuzztest/`），标注测试目标名
- [ ] [api-inventory.md](api-inventory.md) 与 [sensor-Api.md](sensor-Api.md) 已同步新条目
- [ ] 特性开关变更已同步 `sensor.gni` `declare_args` 与 `bundle.json` `features` 列表

### 修改API

- [ ] 签名/语义/返回值变化的影响域已核对（上游 SensorService SA、本仓 VDI/HAL、下游 chipset 驱动）
- [ ] 兼容性评估完成：IDL 方法顺序/枚举值顺序/序列化字段顺序未调整（ABI 契约）；若不兼容需明确说明
- [ ] `ISensorCallback.idl`/`ISensorPlugCallback.idl` 变更已评估 v3_0 与 v3_1 双版本影响（v3_1 经 `proxy_deps`/`stub_deps` 复用 v3_0 回调）
- [ ] 序列化/协议变更的两侧（Proxy/Stub）已由 hdi-gen 重生成同步（不手改生成代码）
- [ ] `versionscript` 已导出符号仅追加不删改
- [ ] 相关知识条目（本目录 `sensor-Api.md` 对应节）已更新到新语义

### 删除/废弃API

- [ ] 消费方已确认（无消费或已迁移）；deprecated 标注与替代说明已给出
- [ ] `drivers/interface/sensor` IDL 方法删除需走 HDI 接口评审（本仓不直接删 IDL）；`SensorTypeTag` 枚举值不可删除（ABI）
- [ ] [api-inventory.md](api-inventory.md) 稳定性边界声明未违反：`versionscript` 已导出符号不可删、`inner_kits` 头文件路径不可随意移除（除非评审通过）
- [ ] legacy 版本（`hdi_service/` 旧版）的"删除"不主动执行——新功能在 `hdi_service_3.0/` 开发，旧版保持不动
