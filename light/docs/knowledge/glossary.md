# 术语表

## HDI（Hardware Driver Interface / 硬件驱动接口）
OpenHarmony 定义的硬件驱动接口规范，通过 IDL（接口定义语言）在 `drivers/interface/<module>/` 定义接口，由 `hdi-gen` 工具生成 proxy（客户端）与 stub（服务端）代码，实现跨进程 IPC 调用。本仓是 `drivers/interface/light` 的实现方。代理对象 `ILightInterface` 由 IDL 生成，本仓 `LightIfService` 继承并实现其纯虚方法。代码位置：`hdi_service/light_if_service.h:27`（`LightIfService : ILightInterface`）。

## VDI（Vendor Driver Interface / 厂商驱动接口）
HDF 框架的动态库加载机制，将 HDI service 层与设备实现层解耦。VDI 库（如 `libhdi_light_impl.z.so`）通过 `HdfLoadVdi` 动态加载，通过 `HDF_VDI_INIT` 宏注册 `VdiWrapperLight` wrapper，内含 `CreateVdiInstance`/`DestoryVdiInstance` 回调与版本号。service 层校验版本后通过 `lightVdiImpl_` 指针调用。代码位置：`interfaces/v1_0/ilight_interface_vdi.h:30-45`（`HDI_LIGHT_VDI_LIBNAME`、`ILightInterfaceVdi`、`VdiWrapperLight`）；`hdi_impl/light_interface_impl.cpp:189-199`（`HDF_VDI_INIT`）。

## HAL（Hardware Abstraction Layer / 硬件抽象层）
本仓 `hal/` 目录，提供 C API `LightInterface` 供 VDI 实现层调用，内部通过 `HdfIoServiceBind("hdf_light")` 对接厂商注册的灯光驱动服务，序列化 `HdfSBuf` 消息并 dispatch。HAL 层不含框架业务逻辑（如 VDI 加载、效果转换、Trace 打点）。代码位置：`hal/src/light_controller.c`，公共头 `interfaces/include/light_if.h`。

## LightInterface（灯光接口 / `struct LightInterface`）
本仓对外暴露的 C API 函数指针结构体，包含 `GetLightInfo`、`TurnOnLight`、`TurnOnMultiLights`、`TurnOffLight` 四个方法。通过 `NewLightInterfaceInstance()` 获取单例，`FreeLightInterfaceInstance()` 释放。lite 系统上层直接使用此 C API；standard 系统 VDI 实现层（`LightInterfaceImpl`）内部调用它。与 IDL 生成的 `ILightInterface`（C++ 纯虚类）不同，后者经 IPC。代码位置：`interfaces/include/light_if.h:55-111`。

## LightDevice（灯光设备 / `struct LightDevice`）
HAL 层内部单例结构，持有 `initState`（是否已初始化）、`lightNum`（灯光数量）、`lightInfoEntry`（灯光信息数组缓存）、`ioService`（HDF ioService 句柄）、`mutex`（互斥锁）。通过 `GetLightDevicePriv()` 获取。代码位置：`hal/include/light_controller.h:39-45`，`hal/src/light_controller.c:39-49`。

## LightInfo（灯光信息 / `struct LightInfo`）
描述单个逻辑灯光设备的基本信息：`lightId`（枚举值，1=BATTERY/2=NOTIFICATIONS/3=ATTENTION）、`lightNumber`（物理灯数量）、`lightName`（逻辑名，最大 `NAME_MAX_LEN=16` 字节）、`lightType`（`HdfLightType`：1=单色/2=RGB/3=WRGB）。由 `GetLightInfo` 返回，上层据此选择控制目标。代码位置：`interfaces/include/light_type.h:195-200`。VDI 对应类型 `HdfLightInfoVdi` 在 `interfaces/v1_0/ilight_type_vdi.h:42-47`。

## LightId（灯光标识 / `enum LightId`）
逻辑灯光设备枚举：`LIGHT_ID_NONE(0)`、`LIGHT_ID_BATTERY(1)`（电源/电池指示灯）、`LIGHT_ID_NOTIFICATIONS(2)`（通知灯）、`LIGHT_ID_ATTENTION(3)`（闹钟灯）、`LIGHT_ID_BUTT(4)`（无效边界值，用于数组大小与范围校验）。VDI 对应 `HdfLightIdVdi`（`ilight_type_vdi.h:29-34`）。代码位置：`interfaces/include/light_type.h:70-81`。

## LightEffect（灯光效果 / `struct LightEffect`）
点灯效果参数，包含 `lightColor`（`LightColor`，内含 `ColorValue` 联合体）与 `flashEffect`（`LightFlashEffect`）。是 `TurnOnLight` 的核心入参。代码位置：`interfaces/include/light_type.h:183-186`。

## LightColor / ColorValue（灯光颜色 / `struct LightColor` / `union ColorValue`）
灯光颜色表示，`ColorValue` 为联合体支持三种模式：`singleColor`（int32_t 单色）、`wrgbColor`（`WRGBColor`：w/r/g/b 各 uint8_t）、`rgbColor`（`RGBColor`：r/g/b + reserved 各 uint8_t）。`LightColor` 包装该联合体。`TurnOnMultiLights` 接收 `LightColor` 数组。代码位置：`interfaces/include/light_type.h:130-174`。

## LightFlashEffect（闪烁效果 / `struct LightFlashEffect`）
闪烁参数：`flashMode`（`LightFlashMode`：0=常亮/1=闪烁/2=渐变/3=无效）、`onTime`（亮灯时长 ms）、`offTime`（熄灯时长 ms）。HAL 层 `OnLightValidityJudgment` 校验 `flashMode` 仅支持 0-1，且 blink 模式下 onTime/offTime 不可为 0。代码位置：`interfaces/include/light_type.h:99-121`，校验逻辑 `hal/src/light_controller.c:183-192`。

## HdfSBuf（HDF 序列化缓冲区）
HDF 框架的 IPC 消息序列化容器，提供 `HdfSbufWriteInt32`/`HdfSbufReadUint32`/`HdfSbufWriteBuffer`/`HdfSbufReadString` 等读写接口。本仓 HAL 层用它序列化 lightId、cmd、effect 后 dispatch 到厂商驱动；service 层通过 `SbufToParcel` 转换为 `MessageParcel` 走 IPC。分配用 `HdfSbufObtainDefaultSize`/`HdfSbufObtain`，回收用 `HdfSbufRecycle`。代码位置：`hal/src/light_controller.c:61-78`（`SendLightMsg`）。

## LightIoCmd / LightOpsCmd（灯光 IO 命令枚举）
HAL 层与厂商驱动的消息协议枚举。`LightIoCmd`：`LIGHT_IO_CMD_GET_INFO_LIST(0)`（获取灯列表）、`LIGHT_IO_CMD_OPS(1)`（操作命令）、`LIGHT_IO_CMD_END`。`LightOpsCmd`：`LIGHT_OPS_IO_CMD_ENABLE(0)`（点亮）、`LIGHT_OPS_IO_CMD_DISABLE(1)`（熄灭）、`LIGHT_OPS_IO_CMD_ENABLE_MULTI_LIGHTS(2)`（多灯）、`LIGHT_OPS_IO_CMD_END`。dispatch 时先写 lightId，再写 ops cmd，再写 payload。代码位置：`hal/include/light_controller.h:26-37`。

## community（社区版特性开关）
`light.gni` 中 `drivers_peripheral_light_feature_community`，默认 `true`。控制 VDI 实现库 `libhdi_light_impl` 是否构建（`BUILD.gn:22-24`），以及 community 专属 HDI 单元测试（`test/BUILD.gn:43-48`）。与显示/音频 community 默认 false 不同，灯光作为基础指示设备社区版默认需要完整功能。

## model（模型特性开关）
`light.gni` 中 `drivers_peripheral_light_feature_model`，默认 `false`。控制 benchmark/fuzz/unittest（`test/BUILD.gn:35-41`）是否构建。开启时构建 `hdf_light_benchmark_test`、`hdf_fuzztest_light`、`hdf_unittest_light`。

## DevHost（驱动宿主进程）
HDF 框架的驱动宿主进程，灯光 HDI service 与厂商驱动运行于此进程。`DevHostRegisterDumpHost` 注册进程级 dump 回调（`hdi_impl/light_interface_impl.cpp:39`），供 `hidumper` 工具查询灯光运行态。

## HCS（HDF Configuration Source / HDF 配置源）
HDF 框架的设备配置描述格式，厂商灯光驱动通过 HCS 注册为 `"hdf_light"` 服务并配置灯光参数（数量、类型、默认亮度等）。本仓 HAL 通过 `HdfIoServiceBind("hdf_light")` 绑定该服务（`light_controller.c:30,402`），不直接解析 HCS。

## HdfLightEffect / HdfLightInfo / HdfLightColor（IDL 生成类型）
由 `drivers/interface/light` 的 IDL 生成的 C++ 数据类型，用于 `ILightInterface` 方法签名。与本仓 VDI 层定义的 `HdfLightEffectVdi`/`HdfLightInfoVdi`/`HdfLightColorVdi`（`ilight_type_vdi.h`）字段镜像但命名空间不同，service 层做字段级转换。代码位置：IDL 生成头 `v1_0/ilight_interface.h`（不在本仓），service 转换逻辑 `hdi_service/light_if_service.cpp:123-133,104-110,154-163`。
