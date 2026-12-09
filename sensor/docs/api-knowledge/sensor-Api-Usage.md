# sensor API场景用法

面向SDD需求开发的场景知识：**需求场景 → API组合 → 用法骨架 → 约束检查点**。每节回答"要做X需求，用哪些API、怎么组合、坑在哪"。场景选取标准：SDD需求开发中反复出现的调用模式（消费方接入、能力扩展、状态订阅、配置变更等）。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498`。单API契约见 [API实体知识](sensor-Api.md)；新增API规范见 [api-conventions.md](api-conventions.md)。

## 场景：作为上层服务接入传感器数据采集

| 子维度 | 内容 |
|---|---|
| 需求描述 | 上层 SensorService SA 需订阅传感器数据并按指定采样间隔采集。SDD设计时需先确定：①调用方身份（SA，经 HDI proxy）；②权限（HDI 服务层不校验，权限在 SA 侧）；③同步/异步边界（Enable/SetBatch 同步受理，数据经 `ISensorCallback::OnDataEvent` 异步回调） |
| 涉及API | [传感器HDI服务. GetAllSensorInfo / Register / SetBatch / Enable / Disable / Unregister](sensor-Api.md#传感器HDI服务SensorIfService) |
| 用法骨架 | 见下方代码块（基于 `test/unittest/hdi/hdf_sensor_hdi_test.cpp` 的 `GetSensorList0001`/`RegisterSensorDataCb0001`/`EnableSensor0001`/`SetSensorBatch0001` 用例骨架） |
| 约束检查点 | ①`Register` 必须先于 `Enable`，`groupId` 取 `TRADITIONAL_SENSOR_TYPE`(0) 或 `MEDICAL_SENSOR_TYPE`(1)，越界返回 `SENSOR_INVALID_PARAM`；②`SetBatch` 的 `SensorHandle` 四元组（deviceId/sensorType/sensorId/location）需来自 `GetAllSensorInfo` 返回的 `deviceSensorInfo`，product 模式下四元组全匹配、非 product 模式仅按 `sensorType` 匹配；③`Enable` 返回 0 是"受理成功"，硬件实际生效需等回调到达；④`Disable` 后仍需 `Unregister` 清理回调与死亡通知；⑤多客户端并发时 `SensorClientsManager` 按 `serviceId`(calling pid) 区分配置，`VoteEnable`/`VoteInterval` 取最短间隔 |
| 常见错误 | 表现：`Enable` 后无数据回调 → 根因：未先 `Register` 或 `groupId` 错误 → 正确做法：先 `Register(TRADITIONAL_SENSOR_TYPE, cb)` 再 `Enable`。表现：`SetBatch` 返回 `SENSOR_NOT_SUPPORT` → 根因：`SensorHandle` 不在 `GetAllSensorInfo` 列表中 → 正确做法：用返回的 `deviceSensorInfo` 构造 `SensorHandle`。表现：客户端死亡后传感器仍采 → 根因：死亡通知未清理 → 正确做法：`CallBackDeathRecipient` 已在 `AddSensorDeathRecipient` 注册，`OnRemoteDied` 会清理，不要绕过 `Unregister` |

```cpp
// 基于 test/unittest/hdi/hdf_sensor_hdi_test.cpp
#include "v3_0/isensor_interface.h"
#include "sensor_callback_impl.h"
using namespace OHOS::HDI::Sensor::V3_0;

sptr<ISensorInterface> sensorInterface = ISensorInterface::Get();
sptr<ISensorCallback> traditionalCallback = new SensorCallbackImpl();
std::vector<HdfSensorInformation> info;

// 1. 列举传感器
int32_t ret = sensorInterface->GetAllSensorInfo(info);
// 2. 登记回调（groupId=0 传统传感器）
ret = sensorInterface->Register(TRADITIONAL_SENSOR_TYPE, traditionalCallback);
// 3. 设置采样间隔（SensorHandle 来自 info 中的 deviceSensorInfo）
SensorHandle handle = {-1, info[0].deviceSensorInfo.sensorType, 0, 1};
ret = sensorInterface->SetBatch(handle, 200000000, 1);  // 200ms 采样，1ns 上报
// 4. 使能（受理返回，硬件异步生效）
ret = sensorInterface->Enable(handle);
// ... 在 SensorCallbackImpl::OnDataEvent 中接收数据 ...
// 5. 去使能并清理
ret = sensorInterface->Disable(handle);
ret = sensorInterface->Unregister(TRADITIONAL_SENSOR_TYPE, traditionalCallback);
```

## 场景：新增芯片厂商传感器驱动适配

| 子维度 | 内容 |
|---|---|
| 需求描述 | 芯片厂商需为新传感器型号（如新型加速度计）适配驱动。SDD设计时需先确定：①传感器类型（对应 `SensorTypeTag` 枚举）；②放置目录（`chipset/<类型>/`）；③是否涉及医疗传感器（类型 ID 128-160，需权限校验）；④是否需新增 `SensorTypeTag` 枚举（跨仓同步） |
| 涉及API | [传感器公共C接口. SensorInterface](sensor-Api.md#传感器公共C接口SensorInterface)（HAL 层 `GetSensorDeviceMethods` 填充方法表，chipset 驱动通过 HDF 注册到内核）；[配置与构建声明. chipset 目录](sensor-Api.md#配置与构建声明sensorgnibundlejsonversionscript) |
| 用法骨架 | 见下方代码块（参考 `chipset/accel/accel_bmi160.c` 等既有芯片驱动模式） |
| 约束检查点 | ①新芯片驱动必须放在 `chipset/<传感器类型>/` 对应目录，**不要交叉修改不同传感器类型**（AGENTS.md 明确禁止）；②以芯片型号命名文件（如 `chipset/accel/accel_bmi160.c`，不用通用名）；③`SensorTypeTag` 新增类型需跨仓同步 `drivers/interface/sensor/v3_0/SensorTypes.idl` 与 `drivers/interface/sensor/v3_1/SensorTypes.idl`，且必须追加、不删改重排；④医疗传感器（128-160）需同步 sensorservice 权限校验；⑤HiTrace：新数据路径需在 `utils/include/sensor_trace.h` 的 `SENSOR_TRACE` 宏覆盖范围内，必要时新增 trace 埋点 |
| 常见错误 | 表现：新驱动放在错误目录 → 根因：未按传感器类型分目录 → 正确做法：加速度计放 `chipset/accel/`，陀螺仪放 `chipset/gyro/`。表现：交叉修改不同类型驱动导致构建/运行问题 → 根因：违反"每种类型独立适配"约束 → 正确做法：只改目标类型目录。表现：枚举值冲突 → 根因：复用已有 `SensorTypeTag` 值 → 正确做法：追加新值，不复用 |

```cpp
// 参考 chipset/accel/accel_bmi160.c 模式
// 1. 在 chipset/<类型>/ 新建 <type>_<chip>.c/.h
// 2. 实现 HDF 驱动入口（HDF_INIT 注册），通过 SensorInterface 方法表与 HAL 对接
// 3. 在 hal/src/sensor_controller.c 的 ioctl 命令（SENSOR_OPS_IO_CMD_*）下处理新传感器
// 4. 新增 SensorTypeTag 时同步 drivers/interface/sensor/v3_0/SensorTypes.idl + drivers/interface/sensor/v3_1/SensorTypes.idl
```

## 场景：修改传感器接口（新增 HDI 方法）

| 子维度 | 内容 |
|---|---|
| 需求描述 | 需求要求在传感器 HDI 接口新增方法（如新参数配置项）。SDD设计时需先确定：①目标版本（v3_0 基线还是 v3_1 扩展，v3_1 复用 v3_0 回调）；②是否影响 `ISensorCallback`/`ISensorPlugCallback`（影响双版本）；③是否影响 ABI（IDL 方法顺序固定，新增必须追加） |
| 涉及API | [传感器HDI服务. SensorIfService](sensor-Api.md#传感器HDI服务SensorIfService)；跨仓 `drivers/interface/sensor/v3_0/ISensorInterface.idl`、`drivers/interface/sensor/v3_1/ISensorInterface.idl` |
| 用法骨架 | 见下方流程（跨仓 IDL 修改 + 本仓实现同步） |
| 约束检查点 | ①**不要直接修改 `drivers/interface/sensor` 的 IDL 文件**——IDL 变更需走 HDI 接口评审（AGENTS.md 明确禁止）；②**不要手改 hdi-gen 生成的 proxy/stub 代码**——修改 `.idl` 后由构建系统重生成；③v3_1 通过 `proxy_deps`/`stub_deps` 复用 v3_0 回调，修改 `ISensorCallback.idl`/`ISensorPlugCallback.idl` 影响 v3_0 与 v3_1 双版本，必须双版本验证；④新增方法必须追加到 IDL 末尾，不删改重排已有方法（ABI 契约）；⑤本仓 `SensorIfService` 需同步实现新方法 override；⑥`innerapi_tags=["chipsetsdk","platformsdk_indirect"]` 标签影响芯片 SDK 与平台 SDK，变更需确认下游；⑦医疗传感器（128-160）相关变更需评估权限校验 |
| 常见错误 | 表现：手改生成代码 → 根因：直接编辑 proxy/stub .cpp → 正确做法：改 `.idl` 源文件后重生成。表现：只改 v3_0 忘 v3_1 → 根因：忽略 `proxy_deps`/`stub_deps` 复用 → 正确做法：双版本构建验证。表现：枚举值/字段顺序错乱 → 根因：调整已有顺序 → 正确做法：只追加，不重排 |

```text
// 流程（跨仓 + 本仓）
// 1. 跨仓 drivers/interface/sensor/v3_1/ISensorInterface.idl 末尾追加新方法（走接口评审）
// 2. 构建系统 hdi-gen 重生成 libsensor_proxy_3.1 / libsensor_stub_3.1
// 3. 本仓 hdi_service_3.0/sensor_if_service.h/cpp 同步 override 新方法
// 4. 跑 ./build.sh --product-name rk3568 --build-target drivers_interface_sensor
// 5. 跑 ./build.sh --product-name rk3568 --build-target drivers_peripheral_sensor
// 6. 跑 ./build.sh --product-name rk3568 --build-target hdf_test_sensor
// 7. 新增单测到 test/unittest/hdi/hdf_sensor_hdi_test.cpp，新增 fuzztest 到 test/fuzztest/
// 8. 同步更新本目录 sensor-Api.md 与 api-inventory.md 对应条目
```

## 场景：多客户端共享同一传感器的采样间隔仲裁

| 子维度 | 内容 |
|---|---|
| 需求描述 | 多个 SA 客户端同时订阅同一传感器，各自指定不同采样间隔，HDI 服务需仲裁出"最短间隔"实际下发硬件。SDD设计时需先确定：①多客户端场景的 `serviceId` 区分（calling pid）；②SA 与 SDC 两种模式的仲裁规则；③客户端退出时的回滚策略 |
| 涉及API | [传感器HDI服务. SetBatchSenior / VoteEnable / VoteInterval / EnableSensorInternal](sensor-Api.md#传感器HDI服务SensorIfService)；`SensorClientsManager`（`SetSensorBestConfig`/`GetSensorBestConfig`/`IsUpadateSensorState`/`IsNeedOpenSensor`/`IsNeedCloseSensor`） |
| 用法骨架 | 见下方说明（基于 `hdi_service_3.0/sensor_if_service.cpp` 的 `SetBatchSenior`/`AdjustSensorConfig`/`EnableSensorInternal` 实现） |
| 约束检查点 | ①`SetBatchSenior` 按 `mode`（SA=0/SDC=1）分别更新 `SensorClientsManager` 的客户端配置与 SDC 配置；②`AdjustSensorConfig` 取 SA 与 SDC 中较短的采样/上报间隔（`std::min`）作为实际下发值；③`EnableSensorInternal` 经 `IsUpadateSensorState` 判断是否真正调 VDI `Enable`——若传感器已开且新客户端不需要更短间隔，则不重复 enable（返回 `HDF_SUCCESS`）；④`Enable` 失败时 `IsUpadateSensorState(...,DISABLE_SENSOR)` 回滚状态；⑤客户端死亡由 `CallBackDeathRecipient` + `OnRemoteDied` 清理，`DisableUnusedSensors` 关闭无人使用的传感器；⑥`SetDelay` 按 `SensorInformation.minDelay`/`maxDelay` 钳制采样间隔到合法范围 |
| 常见错误 | 表现：多客户端间隔未取最短 → 根因：未走 `SetBatchSenior` 而是直接 `SetBatch` → 正确做法：上层应调 `SetBatch`（HD I服务内部转 `SetBatchSenior` 走仲裁）。表现：客户端退出后传感器未关 → 根因：死亡通知未注册或未清理 → 正确做法：确保走 `Register` 流程（自动 `AddSensorDeathRecipient`） |

```text
// 仲裁流程（基于 sensor_if_service.cpp）
// 客户端 A: SetBatch(handle, 100ms, 1)  → Enable(handle)
//   → SetBatchSenior(serviceId=A, handle, SA, 100ms, 1)
//   → AdjustSensorConfig: saInterval=100ms, sdcInterval=100ms → 实际 100ms
//   → EnableSensorInternal: IsUpadateSensorState=true → VDI Enable
// 客户端 B: SetBatch(handle, 50ms, 1)  → Enable(handle)
//   → SetBatchSenior(serviceId=B, handle, SA, 50ms, 1)
//   → AdjustSensorConfig: saInterval=50ms(std::min(100,50)) → 实际 50ms
//   → EnableSensorInternal: IsUpadateSensorState=false(已开) → 不重复 Enable，返回 SUCCESS
// 客户端 B 退出: Unregister → OnRemoteDied
//   → DisableUnusedSensors: 无人使用 → VDI Disable
//   → 客户端 A 配置仍保留，但实际间隔回到 100ms（需 A 重新 SetBatch 触发仲裁）
```

## 场景：特性开关翻转与构建配置变更

| 子维度 | 内容 |
|---|---|
| 需求描述 | 需求要求翻转某特性开关（如 `community` 关闭、`tv_flag` 开启）或新增 `inner_kits` 声明。SDD设计时需先确定：①翻转影响范围（哪些子目标构建/不构建）；②是否需同步 `bundle.json` `features` 列表；③是否影响下游 SDK 依赖 |
| 涉及API | [配置与构建声明. sensor.gni / bundle.json / versionscript](sensor-Api.md#配置与构建声明sensorgnibundlejsonversionscript) |
| 用法骨架 | 见下方检查清单 |
| 约束检查点 | ①`sensor.gni` `declare_args` 默认值必须与 `bundle.json` `features` 列表一致；②`community` 默认 true，关闭后 `convert_sensor`/`hdi_impl` 不构建，HDI 服务将无法加载 VDI（`HdfLoadVdi` 失败返回 `HDF_FAILURE`）——非 product 模式下 HDI 服务不可用；③`model` 默认 false，开启后 standard 系统测试集合（benchmark/fuzz/多客户端测试等）才构建；④`tv_flag` 影响 TV 平台特性可用性；⑤`versionscript` 仅追加符号、不删改既有符号（ABI）；⑥新增 `inner_kits` 需评审下游依赖，头文件路径必须真实存在；⑦翻转后需跑全量构建 + 测试验证 |
| 常见错误 | 表现：翻转 `community` 后 HDI 服务启动失败 → 根因：`hdi_impl:libhdi_sensor_impl` 未构建 → 正确做法：`community` 开启或在 product 模式下用 `libhdi_product_sensor_impl.z.so`。表现：`bundle.json` 与 `sensor.gni` 不一致 → 根因：只改一处 → 正确做法：两处同步 |

```text
// 检查清单
// 1. 修改 sensor.gni 的 declare_args 默认值
// 2. 同步 bundle.json 的 features 数组
// 3. 评估 BUILD.gn 中该开关的所有 if 分支（仓根 BUILD.gn + test/BUILD.gn）
// 4. 跑 ./build.sh --product-name rk3568 --build-target drivers_peripheral_sensor
// 5. 跑 ./build.sh --product-name rk3568 --build-target hdf_test_sensor
// 6. 验证 bundle.json 的 inner_kits 头文件路径存在
// 7. 若新增 inner_kits，评估下游 SDK 依赖并走评审
```
