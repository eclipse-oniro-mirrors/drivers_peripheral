# 架构设计及约束

## 架构设计

### 设计原则

| 原则 | 描述 | 理由 |
|---|---|---|
| HDI 接口与实现分离 | IDL 定义在 `drivers/interface/light`，本仓实现 HDI service stub；不反向修改 IDL | 接口由接口团队统一评审维护，保证跨设备 ABI 一致；实现方可独立迭代 |
| VDI 动态加载解耦 | HDI service 通过 `HdfLoadVdi("libhdi_light_impl.z.so")` 动态加载 VDI 实现，版本校验后才调用 | 将框架层（`liblight_interface_service_1.0`）与设备实现层（`libhdi_light_impl`）解耦，支持按 `community` 特性开关裁剪 |
| 单实例 + 互斥保护 | HAL 层 `LightDevice` 使用静态单例（`GetLightDevicePriv`），所有 ioService 操作用 `OsalMutex` 串行化 | 灯光设备是共享资源，多调用方并发下发会导致 sbuf 交错与硬件状态不一致 |
| 入参前置校验 | HAL 层 `OnLightValidityJudgment`/`OnMultiLightsValidityJudgment` 在 IPC 下发前校验 lightId、flashMode、count 范围 | 避免无效参数穿透到底层驱动引发未定义行为，快速返回错误码供上层重试 |
| community 默认开启 | `light.gni` 中 `drivers_peripheral_light_feature_community = true`，控制 VDI 实现（`libhdi_light_impl`）是否构建 | 与显示/音频不同，灯光作为基础指示设备在社区版默认需要完整功能 |
| 适配 lite 与 standard 双系统 | `BUILD.gn` 按 `ohos_lite` 分支：lite 直接构建 HAL `hdi_light`；standard 构建 service+driver+impl | lite 系统无 IPC/VDI 框架，上层直接调 C API；standard 走完整 HDI 分层 |

### 逻辑架构

本组件分为四层，从上至下依次为 HDF 驱动入口/HDI 服务、VDI 实现、HAL 框架、底层厂商驱动。standard 系统完整四层，lite 系统仅 HAL 层。

```plantuml
@startuml
skinparam componentStyle rectangle
package "上层服务" {
    component "battery_manager" as BM
    component "notification" as NF
}
component "proxy\n(drivers/interface/light IDL 生成)\nILightInterface" as Proxy

package "drivers/peripheral/light" {
    component "hdi_service/\nlight_if_driver.cpp\nHdfLightInterfaceHost + g_lightinterfaceDriverEntry\n(HDF_INIT 注册)" as Driver
    component "hdi_service/\nlight_if_service.cpp\nLightIfService : ILightInterface\nLightInterfaceImplGetInstance()" as Service
    component "hdi_impl/\nlight_interface_impl.cpp\nLightInterfaceImpl : ILightInterfaceVdi\n(community 时构建)" as Impl
    component "hal/\nlight_controller.c\nLightInterface {GetLightInfo/TurnOnLight/TurnOffLight/TurnOnMultiLights}\nNewLightInterfaceInstance()" as HAL
    component "hal/\nlight_dump.c\nGetLightDump()" as Dump
    component "utils/\nlight_uhdf_log.h\nLOG_DOMAIN=0xD002516" as Utils
}

component "厂商灯光驱动\nHCS: hdf_light\nHdfIoService dispatcher" as Vendor
component "LED 硬件\n(GPIO/PWM)" as LED

BM --> Proxy
NF --> Proxy
Proxy --> Driver : IPC SendRequest
Driver --> Service : ILightInterface::Get(true)\n-> LightInterfaceImplGetInstance()
Service --> Impl : HdfLoadVdi(libhdi_light_impl.z.so)\n-> lightVdiImpl_->*()
Impl --> HAL : NewLightInterfaceInstance()\n-> LightInterface->*()
HAL --> Vendor : SendLightMsg()\nioService->dispatcher->Dispatch()
Vendor --> LED
Dump --> HAL : GetLightState()/GetLightEffect()\nGetLightDevicePriv()
@enduml
```

**各层职责与源码位置：**

| 层 | 核心类/结构 | 源码位置 | 职责 |
|---|---|---|---|
| HDF 驱动入口 | `g_lightinterfaceDriverEntry` (`HdfDriverEntry`)、`HdfLightInterfaceHost` | `hdi_service/light_if_driver.cpp:27,105-111` | HDF 框架注册入口，Bind 时创建 `HdfLightInterfaceHost`，获取 `ILightInterface` 实例并注册 stub |
| HDI 服务 | `LightIfService` (`: ILightInterface`) | `hdi_service/light_if_service.h:27`、`light_if_service.cpp:27-209` | 实现 IDL 生成的 `ILightInterface` 接口，加载 VDI，做 `HdfLightEffect`↔`HdfLightEffectVdi` 字段转换，加 HiTrace 打点 |
| VDI 实现 | `LightInterfaceImpl` (`: ILightInterfaceVdi`)、`g_lightVdi` (`VdiWrapperLight`) | `hdi_impl/light_interface_impl.h:26`、`light_interface_impl.cpp:26-199` | VDI 接口实现，调用 HAL C API，注册 dump 回调；通过 `HDF_VDI_INIT` 导出 wrapper |
| HAL 框架 | `LightDevice`、`LightInterface`、`g_lightEffect`/`g_lightState` | `hal/include/light_controller.h:39-45`、`hal/src/light_controller.c:36-438` | C API 单例，持有 `HdfIoService`，序列化 `HdfSBuf` 消息 dispatch 到厂商驱动，记录状态 |
| 诊断 | `GetLightDump` | `hal/src/light_dump.c:183`、`hal/include/light_dump.h:29` | 注册到 DevHost，支持 `-h`/`-c` 输出灯通道与效果信息 |

**上下游调用关系：**
- 上游：proxy（IPC 客户端）→ `HdfLightInterfaceDriverDispatch`（`light_if_driver.cpp:32`）→ stub `SendRequest` → `LightIfService` 方法
- 下游：`LightIfService` → `lightVdiImpl_->*()`（`light_if_service.cpp:74,92,136,167,184`）→ `LightInterfaceImpl` → `NewLightInterfaceInstance()` → `SendLightMsg` → `ioService->dispatcher->Dispatch`
- 横向：`DevHostRegisterDumpHost(GetLightDump)`（`light_interface_impl.cpp:39`）注册诊断回调

### 非功能设计

| 场景类别 | 方案设计 |
|---|---|
| 并发安全 | `LightDevice.mutex`（`OsalMutex`）保护所有 `SendLightMsg` 调用与 `GetLightInfo` 的 sbuf 读写；`GetLightInfo` 首次查询后缓存 `lightInfoEntry`，后续直接返回缓存避免重复 IPC（`light_controller.c:139-143`） |
| 可靠性-初始化 | `NewLightInterfaceInstance` 使用 `initState` 标志防重复初始化（`light_controller.c:392-393`）；`FreeLightInterfaceInstance` 幂等释放（`light_controller.c:419-422`） |
| 可靠性-VDI 版本 | `LightIfService::GetLightVdiImpl` 校验 VDI version==1（`light_if_service.cpp:52-56`），版本不匹配返回 `HDF_FAILURE` |
| 可靠性-空指针防护 | 每层入口校验 `lightVdiImpl_ == nullptr`（service）、`lightInterface == nullptr`（impl）、`priv->ioService == NULL`（hal） |
| 性能-Trace | `LightIfService` 在 GetLightInfo/TurnOnLight/TurnOnMultiLights/TurnOffLight 四个方法用 `StartTrace(HITRACE_TAG_HDF)`/`FinishTrace` 包裹 VDI 调用（`light_if_service.cpp:91,97,135,140,166,171,183,188`） |
| 资源回收 | `HdfSbufRecycle` 在每个错误分支释放 sbuf；`LightIfService` 析构调用 `HdfCloseVdi`（`light_if_service.cpp:37-39`）；`FreeLightInterfaceInstance` 调用 `HdfIoServiceRecycle` 与 `OsalMemFree` |
| 内存边界 | HAL `OnMultiLightsValidityJudgment` 校验 `count <= MULTI_LIGHT_MAX_NUMBER(48)`（`light_controller.c:272`）；impl `GetLightInfo` 校验 `count <= MAX_LIGHT_COUNT(32)`（`light_interface_impl.cpp:60`） |
| 裁剪能力 | `community` 开关控制 `libhdi_light_impl` 是否构建（`BUILD.gn:22-24`）；`model` 开关控制 benchmark/fuzz/unittest 是否构建（`test/BUILD.gn:35-41`）；`lite_support_test` 控制 lite 系统测试（`test/BUILD.gn:23`） |

## 架构约束

- **IDL 不可反向修改**
  - **what**：接口定义在 `drivers/interface/light/v1_0/` 的 `.idl` 文件，由接口团队维护；本仓 `hdi_service` 实现 `ILightInterface`（由 IDL 生成的纯虚基类 `v1_0/ilight_interface.h`），不得修改 IDL 源文件或手改 `hdi-gen` 生成的 proxy/stub 代码
  - **why**：IDL 变更需走 HDI 接口评审流程，保证跨设备 ABI 一致；手改生成代码会在下次 `hdi-gen` 时被覆盖，且破坏版本兼容性

- **HAL 层不含框架业务逻辑**
  - **what**：`hal/` 只做硬件抽象与 `HdfSBuf` 序列化，VDI 加载、效果转换、HiTrace 打点等框架逻辑在 `hdi_service`/`hdi_impl` 层
  - **why**：HAL 是厂商适配边界，承载框架逻辑会导致厂商适配时引入不一致，且 lite 系统（无 VDI）与 standard 系统行为分叉

- **community 特性开关默认 true 且变更须同步 bundle.json**
  - **what**：`light.gni:2` `drivers_peripheral_light_feature_community = true`；`bundle.json:15-19` features 列表须与 gni 一致
  - **why**：灯光作为基础指示设备社区版默认需要完整功能；开关翻转不同步 bundle.json 会导致构建系统特征检测失败或裁剪不一致。与显示/音频 community 默认 false 不同，是本项目特定行为

- **VDI 版本必须为 1**
  - **what**：`LightIfService::GetLightVdiImpl` 强校验 `HdfGetVdiVersion(vdi_) == 1`（`light_if_service.cpp:52`），版本不匹配直接返回失败
  - **why**：VDI 接口（`ILightInterfaceVdi`）与 wrapper（`VdiWrapperLight`）按 v1.0 ABI 约定，版本不符的 VDI 库 ABI 不兼容，强转调用会导致内存损坏

- **c_utils 条件依赖**
  - **what**：`light.gni:8-10` 检查 `global_parts_info.commonlibrary_c_utils` 是否存在，设置 `c_utils_enable`；各 BUILD.gn 在 `c_utils_enable` 时才添加 `c_utils:utils` 依赖
  - **why**：部分精简系统不含 c_utils 部件，硬依赖会导致链接失败

- **lightId 必须小于 LIGHT_ID_BUTT(4)**
  - **what**：HAL 层 `OnLightValidityJudgment` 与 `OffLight` 校验 `lightId >= LIGHT_ID_BUTT` 返回错误（`light_controller.c:178,346`）；`g_lightState` 数组大小为 `LIGHT_ID_BUTT`
  - **why**：`g_lightState` 以 lightId 为下标，越界会内存越写；底层驱动按枚举值分发
