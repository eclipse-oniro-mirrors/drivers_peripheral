# sensor API清单

本模块全部对外API面的盘点。本模块覆盖3类API面（Inner API C、Inner API C++ VDI、HDI接口实现），加上配置声明面共4类、5个API组；HDI 接口定义本体位于跨仓 `drivers/interface/sensor/`，本仓是其 stub/VDI 实现方。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498`。每组的契约详情见 [API实体知识](sensor-Api.md)；本页只回答"有什么、给谁用、多稳定"。

## API分类总览

| API类别 | 覆盖内容（目录/头文件） | 主要消费者 | 稳定性 | 详细条目 |
|---|---|---|---|---|
| Inner API（C） | `interfaces/include/sensor_if.h`、`interfaces/include/sensor_type.h` | lite 系统 SensorService、本仓 VDI 实现（hdi_impl） | 自由演进（仓内可变更，方法表追加不改既有偏移） | 传感器公共C接口 |
| Inner API（C++ VDI） | `interfaces/v1_0/isensor_interface_vdi.h`、`interfaces/v1_0/isensor_callback_vdi.h` | 本仓 HDI 服务层（hdi_service_3.0）调用 VDI 实现（hdi_impl） | 自由演进（仓内 VDI 边界） | 传感器VDI接口 |
| HDI接口实现 | `hdi_service_3.0/sensor_if_service.h`（实现 `drivers/interface/sensor/v3_0`、`v3_1` IDL） | 上层 SensorService SA（经 hdi-gen 生成的 proxy 调用） | HDI版本化（IDL 在跨仓 `drivers/interface/sensor`，本仓实现方） | 传感器HDI服务 |
| HDI接口实现（转换适配） | `hdi_service_3.0/convert_sensor/hdi_impl/include/sensor_convert_impl.h`（实现 `drivers/interface/sensor/convert/v1_0` IDL） | 调用转换接口的传感器数据消费方 | HDI版本化 | 传感器转换适配 |
| 配置声明格式 | `sensor.gni`、`bundle.json`、`hdi_service_3.0/libsensor_interface_service_3.1.versionscript`、`hdi_service_3.0/libsensor_driver.versionscript`、`hal/hdi_sensor.versionscript` | 构建系统、特性开关消费方、版本符号边界 | 自由演进（特性开关可随版本翻转；versionscript 仅追加符号） | 配置与构建声明 |

## 各API面明细

### 1. Inner API（C）

| 头文件 | 库（BUILD.gn目标） | 接口组/类 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `interfaces/include/sensor_if.h` | `hal:hdi_sensor` | `SensorInterface` 结构体 + `NewSensorInterfaceInstance`/`FreeSensorInterfaceInstance` | 取传感器列表/使能/去使能/批采/模式/选项/订阅/读数据/SDC信息 | 传感器公共C接口 |
| `interfaces/include/sensor_type.h` | `hal:hdi_sensor` | `SensorTypeTag`、`SensorModeType`、`SensorInformation`、`SensorEvents`、`SensorStatus`、`RecordDataCallback`、`SdcSensorInfo` | 类型/枚举/事件数据载体 | 传感器公共C接口 |

### 2. Inner API（C++ VDI）

| 头文件 | 库（BUILD.gn目标） | 接口组/类 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `interfaces/v1_0/isensor_interface_vdi.h` | `hdi_impl:libhdi_sensor_impl` | `OHOS::HDI::Sensor::V1_1::ISensorInterfaceVdi` | HDI 服务通过 VDI 调用底层实现（v1_1 与 v3_0 双套方法） | 传感器VDI接口 |
| `interfaces/v1_0/isensor_callback_vdi.h` | `hdi_impl:libhdi_sensor_impl` | `OHOS::HDI::Sensor::V1_1::ISensorCallbackVdi` | 数据上报回调抽象，由 hdi_service_3.0 实现、hdi_impl 调用 | 传感器VDI接口 |

### 3. HDI 接口实现

| IDL文件（interface） | 版本 | 服务端实现 | 客户端形态 | 条目 |
|---|---|---|---|---|
| `drivers/interface/sensor/v3_0/ISensorInterface.idl` | 3.0 | `hdi_service_3.0/sensor_if_service.cpp`（`SensorIfService` 继承 `V3_1::ISensorInterface`，v3_1 通过 `proxy_deps`/`stub_deps` 复用 v3_0） | 跨仓 `libsensor_proxy_3.0`/`libsensor_proxy_3.1`（hdi-gen 生成） | 传感器HDI服务 |
| `drivers/interface/sensor/v3_0/ISensorCallback.idl` | 3.0 | `hdi_service_3.0/sensor_callback_vdi.cpp`（`SensorCallbackVdi` 实现 `ISensorCallbackVdi`，桥接 v3_0 `ISensorCallback`） | 跨仓 `libsensor_proxy_3.0` | 传感器HDI服务 |
| `drivers/interface/sensor/v3_0/ISensorPlugCallback.idl` | 3.0 | `hdi_service_3.0/sensor_if_service.cpp`（`RegSensorPlugCallBack`/`UnRegSensorPlugCallBack`） | 跨仓 `libsensor_proxy_3.0` | 传感器HDI服务 |
| `drivers/interface/sensor/v3_1/ISensorInterface.idl` | 3.1 | `hdi_service_3.0/sensor_if_service.cpp`（v3_1 扩展：`EnableWithCallbackId`/`DisableWithCallbackId`/`SetBatchWithCallbackId`/`RegisterWithCallbackId`/`UnregisterWithCallbackId` 等） | 跨仓 `libsensor_proxy_3.1`（依赖 v3_0 proxy/stub） | 传感器HDI服务 |
| `drivers/interface/sensor/convert/v1_0/ISensorConvertInterfaces.idl` | 1.0 | `hdi_service_3.0/convert_sensor/hdi_impl/src/sensor_convert_impl.cpp`（`SensorConvertImpl`） | 跨仓 `libsensor_convert_proxy_1.0` | 传感器转换适配 |

### 4. SA IPC接口码

| 接口码枚举 | 交易（Stub分发） | 说明 | 条目 |
|---|---|---|---|
| 跨仓生成（`drivers/interface/sensor/v3_0`、`v3_1` 的 `sensor_stub_3.0.map`/`sensor_stub_3.1.map`） | 由 hdi-gen 生成的 `SensorInterfaceStub::OnRemoteRequest` 分发 | 本仓不直接持有 IPC 码枚举文件，stub 库以 `external_deps` 形式引入 `drivers_interface_sensor:libsensor_stub_3.0`/`libsensor_stub_3.1` | 传感器HDI服务 |

### 5. 配置声明格式

| 格式 | 典型文件位置 | 声明对象 | 解析方 | 条目 |
|---|---|---|---|---|
| GN 特性开关 | `sensor.gni` | `drivers_peripheral_sensor_feature_community`、`drivers_peripheral_sensor_feature_lite_support_test`、`drivers_peripheral_sensor_feature_model`、`drivers_peripheral_sensor_feature_tv_flag` | 构建系统 + `bundle.json` features 列表 | 配置与构建声明 |
| 部件清单 | `bundle.json` | `inner_kits`（`hdi_sensor`/`libsensor_vdi_config`）、`features`、`deps.components`、`adapted_system_type` | 构建系统 | 配置与构建声明 |
| 版本符号边界 | `hdi_service_3.0/libsensor_interface_service_3.1.versionscript`、`hdi_service_3.0/libsensor_driver.versionscript`、`hal/hdi_sensor.versionscript` | 各 so 对外导出符号集合 | 链接器（生成 so 时裁剪符号） | 配置与构建声明 |

## 消费者视图

| API面 | 已知主要消费方 | 跨仓同步点（如有） |
|---|---|---|
| Inner API（C）`SensorInterface` | lite 系统 SensorService（直接 `NewSensorInterfaceInstance`）；本仓 `hdi_impl/sensor_impl.cpp`（`SensorImpl` 持有 `const SensorInterface *sensorInterface` 转调） | `sensor_type.h` 中 `SensorTypeTag` 枚举值需与跨仓 IDL `drivers/interface/sensor/v3_0/SensorTypes.idl` 保持语义一致 |
| Inner API（C++ VDI） | 本仓 `hdi_service_3.0/sensor_if_service.cpp`（`SensorIfService` 经 `HdfLoadVdi` 加载 `libhdi_sensor_impl.z.so` 或 `libhdi_product_sensor_impl.z.so` 取 `ISensorInterfaceVdi`） | 无跨仓同步；VDI 边界在仓内 |
| HDI 接口实现 | 上层 SensorService SA（跨仓 `interface/sdk_c` 的 `@ohos.sensor` d.ts → SensorService → hdi-gen proxy → 本仓 stub） | IDL 在 `drivers/interface/sensor`，修改需走 HDI 接口评审并同步 proxy/stub 重生成；`ISensorCallback`/`ISensorPlugCallback` 修改影响 v3_0 与 v3_1 双版本（v3_1 经 `proxy_deps`/`stub_deps` 复用 v3_0 回调） |
| 传感器转换适配 | 调用 `ISensorConvertInterfaces` 的消费方（注册并通过 `ConvertSensorData` 转换数据） | IDL 在 `drivers/interface/sensor/convert/v1_0`，独立适配层 |
| 配置声明 | 构建系统、芯片厂商、版本符号裁剪 | `bundle.json` 的 `features` 与 `sensor.gni` 必须一致；新增 `inner_kits` 需评审 |

## 稳定性与变更边界

- **自由演进**：`interfaces/include/sensor_if.h`/`sensor_type.h`（C 内部 API，方法表追加不改既有偏移；`SensorTypeTag` 已发布枚举值位置不可调整，新增必须追加）；`interfaces/v1_0/` VDI 接口（仓内边界）；`sensor.gni` 特性开关（可随版本翻转，但 `community` 默认 true、影响范围广，翻转需评估构建影响）。
- **需跨仓同步**：本仓 HDI 服务实现与 `drivers/interface/sensor` IDL 必须匹配——IDL 变更后由 hdi-gen 重生成 proxy/stub，本仓 stub 实现需同步实现新方法；`ISensorCallback.idl`/`ISensorPlugCallback.idl` 变更同时影响 v3_0 与 v3_1；`SensorTypeTag` 枚举语义需在 C 头、IDL、上层 SensorService 三处一致；`versionscript` 文件仅追加符号、不删改既有符号。
- **版本化/评审冻结**：跨仓 IDL（`drivers/interface/sensor/v3_0/`、`drivers/interface/sensor/v3_1/`、`drivers/interface/sensor/convert/v1_0/`）标记 `innerapi_tags = ["chipsetsdk", "platformsdk_indirect"]`，走 HDI 版本管理与系统 API 评审；IDL 方法签名是 ABI 契约，新增必须追加、不删改重排。
