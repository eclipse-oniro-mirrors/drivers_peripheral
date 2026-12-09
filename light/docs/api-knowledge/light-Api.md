# light API实体知识

按API组组织，每组一张五维表：**接口定义、语义与场景、规格与约束、知识关联、代码与符号**。路径相对仓根；涉及的运行机制细节见 [../knowledge/](../knowledge/)（如存在），本页聚焦"对外契约"。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498`。API分组与总览见 [api-inventory.md](api-inventory.md)；只摘录本模块**对外承诺**的方法，内部辅助函数不入本页。

## HDI Service（ILightInterface 实现）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | 跨仓生成头文件 ilight_interface.h（由 `drivers/interface/light/v1_0/ILightInterface.idl` 经hdi-gen生成，跨仓不在本仓，include于 `hdi_service/light_if_service.h`）；本仓实现库 `liblight_interface_service_1.0`（`hdi_service/BUILD.gn`）、驱动入库 `liblight_driver`（`hdi_service/BUILD.gn`） |
| 关键方法 | `GetLightInfo(std::vector<HdfLightInfo>& info)` — 查询系统中所有灯光信息；`TurnOnLight(int32_t lightId, const HdfLightEffect& effect)` — 按灯ID开灯并设效果；`TurnOnMultiLights(int32_t lightId, const std::vector<HdfLightColor>& colors)` — 按灯ID开启多子灯；`TurnOffLight(int32_t lightId)` — 按灯ID关灯 |
| 数据类型 | `HdfLightInfo`（lightName/lightId/lightNumber/lightType，IDL定义于 `drivers/interface/light/v1_0/LightTypes.idl`）；`HdfLightEffect`（lightColor + flashEffect）；`HdfLightColor`（union ColorValue）；`HdfLightFlashEffect`（flashMode/onTime/offTime）；`HdfLightId`（BATTERY=1, NOTIFICATIONS=2, ATTENTION=3, BUTT=4）；`HdfLightFlashMode`（NONE=0, BLINK=1, GRADIENT=2, BUTT=3） |
| 获取方式 | 消费方通过 `ILightInterface::Get()` 取proxy代理（跨进程IPC）；本仓服务端由 `LightInterfaceImplGetInstance`（`hdi_service/light_if_service.cpp`）构造 `LightIfService` 实例，经 `HdfLightInterfaceDriverBind` 绑定到HDF设备服务 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 灯光HDI服务端实现，接收上层proxy的IPC调用并转发至VDI实现层。返回值为同步执行结果——`TurnOnLight`/`TurnOffLight`返回时灯光硬件操作已下发（但硬件完成时序由底层驱动决定）。`GetLightInfo`返回灯光列表，空列表时返回 `HDF_FAILURE` |
| 典型调用流程 | 上层取proxy → proxy封包IPC → `LightInterfaceDriverDispatch`（`hdi_service/light_if_driver.cpp`）转MessageParcel → stub `OnRemoteRequest` 分发 → `LightIfService` 对应方法 → `lightVdiImpl_` 转发VDI实现 → VDI调HAL C接口 → `HdfIoService` Dispatch下发内核驱动 |
| 前置条件 | HDF设备服务 `hdf_light` 已注册并绑定；`libhdi_light_impl.z.so` 已加载（VDI版本校验为1）；`LightIfService` 构造时 `GetLightVdiImpl` 成功 |
| 后置状态 | 开灯成功后灯光硬件点亮并更新 `g_lightState`；关灯后灯光熄灭并更新状态；`TurnOnLight` 失败时不改变灯光状态（校验在前，下发在后） |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无显式ohos.permission声明；HDF IPC入口由HDF框架管控，消费方需在同一设备进程空间内 |
| 错误码 | `HDF_SUCCESS`(0)成功；`HDF_FAILURE`(-1)通用失败（VDI未加载、灯光信息为空等）；灯光业务码 `LIGHT_NOT_SUPPORT`(-1, 灯ID不支持)、`LIGHT_NOT_FLASH`(-2, 闪烁模式不支持)、`LIGHT_NOT_BRIGHTNESS`(-3, 亮度不支持)——定义于 `interfaces/include/light_type.h` 的 `LightStatus` 枚举 |
| 线程与并发 | `LightIfService` 无实例级锁；VDI层 `LightInterfaceImpl` 每次调用通过 `NewLightInterfaceInstance` 取单例（`hal/src/light_controller.c`），HAL层用 `OsalMutex` 保护IO操作；`StartTrace`/`FinishTrace`（`HITRACE_TAG_HDF`）标注关键路径 |
| 容量与配额 | `GetLightInfo` 在VDI层校验 `count > MAX_LIGHT_COUNT`(32) 时返回失败（`hdi_impl/light_interface_impl.cpp`）；`lightName` 最大长度 `LIGHT_NAME_MAX_LEN`(16) |
| 稳定性等级 | HDI版本化：跨仓IDL `drivers/interface/light/v1_0/ILightInterface.idl` 方法签名与 `LightTypes.idl` struct字段顺序为ABI契约，禁删改重排；本仓实现侧可自由演进但需匹配IDL。详见 [api-conventions.md](api-conventions.md) |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | 跨仓 `drivers/interface/light/v1_0/` IDL生成的proxy/stub头文件；`hdf_core` 的HDF设备服务框架（`HdfDeviceObject`、`HdfSBuf`、`IDeviceIoService`）；VDI动态加载框架（`HdfLoadVdi`/`HdfGetVdiVersion`/`HdfCloseVdi`） |
| 下游影响 | 调用VDI实现层 `ILightInterfaceVdi` 完成实际灯光操作；改变灯光硬件状态、更新dump信息（`g_lightState`/`g_lightEffect`） |
| 平级关联 | VDI Interface（`ILightInterfaceVdi`）为本组的直接下游契约；HAL C Interface（`LightInterface`）为VDI层的再下游——三者构成"HDI服务→VDI实现→HAL硬件"调用链 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | 跨仓 `drivers/interface/light/v1_0/ILightInterface.idl`；生成头文件 ilight_interface.h（跨仓不在本仓） |
| 实现入口 | `hdi_service/light_if_service.cpp`（`LightIfService`类，实现所有方法）；`hdi_service/light_if_driver.cpp`（`HdfLightInterfaceDriverBind`/`HdfLightInterfaceDriverInit`/`HdfLightInterfaceDriverRelease`，`HDF_INIT`入口） |
| IPC接口码/协议 | 跨仓生成stub light_interface_stub.h（不在本仓，include于 `test/fuzztest/light_fuzzer/light_fuzzer.cpp`）；接口token `u"ohos.hdi.light.v1_0.ILightInterface"`；IPC dispatch经 `LightInterfaceDriverDispatch` 转MessageParcel |
| 测试参考 | `test/unittest/hdi/hdf_light_hdi_test.cpp`（`HdfLightHdiTest`，通过 `ILightInterface::Get()` 测试全流程，可作标准用法范例）；`test/fuzztest/light_fuzzer/light_fuzzer.cpp`（fuzz测试，验证stub的 `OnRemoteRequest`）；`test/performance/hdi/hdf_light_hdi_performance_test.cpp`（性能测试） |

## VDI Interface（ILightInterfaceVdi）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/v1_0/ilight_interface_vdi.h` + `interfaces/v1_0/ilight_type_vdi.h`（本仓）；实现库 `libhdi_light_impl`（`hdi_impl/BUILD.gn`），产物名 `libhdi_light_impl.z.so`（由 `HDI_LIGHT_VDI_LIBNAME` 宏定义） |
| 关键方法 | `Init()` — 初始化灯光模块（注册dump回调）；`GetLightInfo(std::vector<HdfLightInfoVdi>& info)` — 查询灯光信息；`TurnOnLight(int32_t lightId, const HdfLightEffectVdi& effect)` — 开灯设效果；`TurnOnMultiLights(int32_t lightId, const std::vector<HdfLightColorVdi>& colors)` — 开多子灯；`TurnOffLight(int32_t lightId)` — 关灯 |
| 数据类型 | `HdfLightInfoVdi`（lightName[LIGHT_NAME_MAX_LEN]/lightId/lightNumber/lightType）；`HdfLightEffectVdi`（lightColor + flashEffect）；`HdfLightColorVdi`（union ColorValueVdi）；`HdfLightFlashEffectVdi`（flashMode/onTime/offTime）；`VdiWrapperLight`（包裹 `HdfVdiBase` + `ILightInterfaceVdi*`）；枚举 `HdfLightIdVdi`、`HdfLightTypeVdi`、`HdfLightFlashModeVdi` |
| 获取方式 | hdi_service通过 `HdfLoadVdi(HDI_LIGHT_VDI_LIBNAME)` 加载动态库 → `HdfGetVdiVersion` 校验版本(=1) → 从 `VdiWrapperLight` 取 `lightModule` 指针；VDI实例由 `CreateLightVdiInstance`（`hdi_impl/light_interface_impl.cpp`）构造，经 `HDF_VDI_INIT(g_lightVdi)` 注册 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 本仓内hdi_service与hdi_impl之间的动态加载契约。hdi_service为消费方，hdi_impl为实现方。VDI层将HDI层的C++类型（`HdfLightEffect`等）转换为VDI类型（`HdfLightEffectVdi`等）后调用；VDI实现再转换为HAL C类型（`LightEffect`等）调HAL接口。返回值为同步执行结果 |
| 典型调用流程 | `LightIfService::TurnOnLight` → 类型转换 `HdfLightEffect`→`HdfLightEffectVdi` → `lightVdiImpl_->TurnOnLight` → `LightInterfaceImpl::TurnOnLight` → 类型转换 `HdfLightEffectVdi`→`LightEffect` → `NewLightInterfaceInstance()` 取HAL单例 → `lightInterface->TurnOnLight(lightId, &lightEffect)` |
| 前置条件 | `libhdi_light_impl.z.so` 已构建（`drivers_peripheral_light_feature_community=true`时）；HAL层 `NewLightInterfaceInstance` 成功（`HdfIoServiceBind("hdf_light")` 成功） |
| 后置状态 | VDI层每次调用均通过 `NewLightInterfaceInstance` 取HAL单例（初次调用初始化，后续返回缓存实例）；`Init` 注册dump回调 `GetLightDump` |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无；VDI为同进程内动态加载，无IPC权限管控 |
| 错误码 | `HDF_SUCCESS`(0)成功；`HDF_FAILURE`(-1)失败（HAL单例获取失败、`strcpy_s`失败、count超限等）；灯光业务码透传HAL层返回值（`LIGHT_NOT_SUPPORT`等） |
| 线程与并发 | VDI层无线程安全机制（无锁）；依赖HAL层 `OsalMutex` 保护并发；`NewLightInterfaceInstance` 为幂等调用（`initState`标志保护） |
| 容量与配额 | `GetLightInfo` 校验 `count > MAX_LIGHT_COUNT`(32) 返回失败（`hdi_impl/light_interface_impl.cpp`）；`TurnOnMultiLights` 使用VLA `LightColor lightColor[num]`，无显式上限校验（依赖HAL层校验 `MULTI_LIGHT_MAX_NUMBER`=48） |
| 稳定性等级 | 自由演进：VDI为本仓内契约（`interfaces/v1_0/`），无跨仓兼容承诺；但VDI版本号(`moduleVersion`=1)需与hdi_service的 `HdfGetVdiVersion` 校验一致。详见 [api-conventions.md](api-conventions.md) |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `hdf_core` VDI框架（`HdfVdiBase`、`HDF_VDI_INIT`、`HdfLoadVdi`）；HAL C接口（`light_if.h`）；`devhost_dump_reg.h`（dump注册） |
| 下游影响 | 调用HAL C接口 `LightInterface` 方法操作硬件；`Init` 时注册 `GetLightDump` 到devhost dump框架 |
| 平级关联 | HDI Service（`ILightInterface`）为本组的直接上游；HAL C Interface（`LightInterface`）为直接下游——VDI层做类型转换桥接HDI类型与HAL类型 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/v1_0/ilight_interface_vdi.h`（`ILightInterfaceVdi`抽象类、`VdiWrapperLight`结构体、`HDI_LIGHT_VDI_LIBNAME`宏）；`interfaces/v1_0/ilight_type_vdi.h`（VDI类型定义） |
| 实现入口 | `hdi_impl/light_interface_impl.cpp`（`LightInterfaceImpl`类，实现全部方法；`CreateLightVdiInstance`/`DestoryLightVdiInstance` 工厂函数；`g_lightVdi` 全局VDI注册变量；`HDF_VDI_INIT` 宏注册） |
| IPC接口码/协议 | 无（VDI为同进程内C++虚函数调用，非IPC） |
| 测试参考 | `test/unittest/hdi/hdf_light_hdi_test.cpp`（间接覆盖VDI层，通过HDI接口调用）；`test/unittest/hdf_test/hdf_light_hdiService_test.cpp`（HDI服务层测试） |

## HAL C Interface（LightInterface）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/include/light_if.h` + `interfaces/include/light_type.h`（本仓，bundle.json inner_kits暴露）；实现库 `hdi_light`（`hal/BUILD.gn`），标准系统产物 `hdi_light.z.so` |
| 关键方法 | `GetLightInfo(struct LightInfo **lightInfo, uint32_t *count)` — 查询所有灯光信息（双指针出参+计数）；`TurnOnLight(uint32_t lightId, struct LightEffect *effect)` — 按灯ID开灯设效果；`TurnOnMultiLights(uint32_t lightId, const struct LightColor *colors, const uint32_t count)` — 按灯ID开多子灯；`TurnOffLight(uint32_t lightId)` — 按灯ID关灯。入口函数：`NewLightInterfaceInstance(void)` — 创建/获取单例；`FreeLightInterfaceInstance(void)` — 释放单例资源 |
| 数据类型 | `LightInterface`（C结构体函数指针表）；`LightInfo`（lightId/lightNumber/lightName[NAME_MAX_LEN]/lightType）；`LightEffect`（lightColor + flashEffect）；`LightColor`（union ColorValue）；`LightFlashEffect`（flashMode/onTime/offTime）；`RGBColor`（r/g/b/reserved, 各uint8_t）；`WRGBColor`（w/r/g/b, 各uint8_t）；枚举 `LightId`（NONE=0, BATTERY=1, NOTIFICATIONS=2, ATTENTION=3, BUTT=4）、`HdfLightType`（SINGLE_COLOR=1, RGB_COLOR=2, WRGB_COLOR=3）、`LightFlashMode`（NONE=0, BLINK=1, GRADIENT=2, BUTT=3）、`LightStatus`（SUCCESS=0, NOT_SUPPORT=-1, NOT_FLASH=-2, NOT_BRIGHTNESS=-3） |
| 获取方式 | `NewLightInterfaceInstance()` 返回 `const struct LightInterface *` 单例（初次调用初始化 `OsalMutex` + `HdfIoServiceBind("hdf_light")`，后续返回缓存实例） |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 灯光硬件抽象层C接口，封装HDF IO Service通信细节。`GetLightInfo` 返回缓存信息（初次查询后缓存于 `lightInfoEntry`）；`TurnOnLight` 先校验参数再下发IO命令，成功后更新 `g_lightState[lightId]=LIGHT_ON` 和 `g_lightEffect`；`TurnOffLight` 下发关灯命令后更新 `g_lightState[lightId]=LIGHT_OFF` |
| 典型调用流程 | `NewLightInterfaceInstance` → 初次调用初始化 → `GetLightInfo` → `HdfSbufObtainDefaultSize` → `SendLightMsg(LIGHT_IO_CMD_GET_INFO_LIST)` → `ReadLightInfo` 解析reply → 缓存到 `lightInfoEntry`；`TurnOnLight` → `OnLightValidityJudgment` 校验 → `OsalMutexLock` → 封装sbuf(lightId + `LIGHT_OPS_IO_CMD_ENABLE` + effect) → `SendLightMsg(LIGHT_IO_CMD_OPS)` → 更新状态 |
| 前置条件 | `HdfIoServiceBind("hdf_light")` 成功（内核灯光驱动已注册HDF设备服务 `hdf_light`）；`lightId < LIGHT_ID_BUTT`(4)；`flashMode` 在 `LIGHT_FLASH_NONE`(0)~`LIGHT_FLASH_BLINK`(1) 范围内（`LIGHT_FLASH_GRADIENT` 被校验拒绝） |
| 后置状态 | 开灯成功后 `g_lightState[lightId]=1`、`g_lightEffect` 被更新；关灯后 `g_lightState[lightId]=0`；`FreeLightInterfaceInstance` 释放IO Service绑定和灯光信息内存，销毁互斥锁 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无显式权限声明；HDF IO Service访问由HDF框架管控 |
| 错误码 | `LIGHT_SUCCESS`(0)成功；`LIGHT_NOT_SUPPORT`(-1)灯ID不支持（`lightId >= LIGHT_ID_BUTT`）；`LIGHT_NOT_FLASH`(-2)闪烁模式不支持（`flashMode`超范围或BLINK模式下onTime/offTime为0）；`LIGHT_NOT_BRIGHTNESS`(-3)亮度不支持；`HDF_FAILURE`(-1)通用失败（IO Service未绑定、sbuf操作失败等）；`HDF_ERR_INVALID_PARAM`(-2)参数无效（`colors`为NULL、`count`为0或超 `MULTI_LIGHT_MAX_NUMBER`=48）；`HDF_DEV_ERR_NO_MEMORY`(-12)sbuf分配失败 |
| 线程与并发 | `LightDevice` 内 `OsalMutex` 保护所有IO操作（`GetLightInfo`/`OnLight`/`OnMultiLights`/`OffLight` 均加锁）；`NewLightInterfaceInstance` 用 `initState` 标志做幂等初始化（但非线程安全——初次并发调用存在竞态，实际由VDI层单线程调用规避） |
| 容量与配额 | `NAME_MAX_LEN`=16（`lightName`最大长度）；`MULTI_LIGHT_MAX_NUMBER`=48（多灯最大数量，`hal/src/light_controller.c`）；灯光ID范围0~3（`LIGHT_ID_BUTT`=4为边界） |
| 稳定性等级 | 自由演进：inner_kits暴露的 `light_if.h`/`light_type.h` 为仓内C接口，无跨仓HDI版本约束；但作为 `bundle.json` inner_kits头文件，签名变更需评估下游编译。详见 [api-conventions.md](api-conventions.md) |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `hdf_core` 的 `HdfIoServiceBind`/`HdfSBuf`/`OsalMutex`/`OsalMem`；`bounds_checking_function` 的 `strcpy_s`/`memcpy_s`/`memset_s`/`sprintf_s` |
| 下游影响 | 通过 `HdfIoService` Dispatch下发IO命令到内核灯光驱动；IO命令码 `LIGHT_IO_CMD_GET_INFO_LIST`(0)/`LIGHT_IO_CMD_OPS`(1)；操作码 `LIGHT_OPS_IO_CMD_ENABLE`(0)/`LIGHT_OPS_IO_CMD_DISABLE`(1)/`LIGHT_OPS_IO_CMD_ENABLE_MULTI_LIGHTS`(2) |
| 平级关联 | VDI Interface（`ILightInterfaceVdi`）为本组的直接上游消费方；dump接口 `GetLightDump`（`hal/src/light_dump.c`）复用本组的 `g_lightState`/`g_lightEffect`/`GetLightDevicePriv` 状态 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/include/light_if.h`（`LightInterface`结构体、`NewLightInterfaceInstance`/`FreeLightInterfaceInstance`声明）；`interfaces/include/light_type.h`（全部类型与枚举定义） |
| 实现入口 | `hal/src/light_controller.c`（`NewLightInterfaceInstance`/`FreeLightInterfaceInstance`/`GetLightInfo`/`OnLight`/`OnMultiLights`/`OffLight`/`SendLightMsg`/`ReadLightInfo`/`OnLightValidityJudgment`/`OnMultiLightsValidityJudgment`）；`hal/include/light_controller.h`（`LightDevice`结构体、`LightIoCmd`/`LightOpsCmd`枚举、`GetLightDevicePriv`/`GetLightState`/`GetLightEffect`） |
| IPC接口码/协议 | HDF IO Service协议：命令码定义于 `hal/include/light_controller.h` 的 `LightIoCmd`/`LightOpsCmd` 枚举；sbuf序列化格式为(lightId:int32 + opsCmd:int32 + payload:buffer/int32) |
| 测试参考 | `test/unittest/common/hdf_light_test.cpp`（`HdfLightTest`，通过 `NewLightInterfaceInstance` 直接测试C API，可作标准用法范例）；`test/benchmarktest/hdf_light_benchmark_test.cpp`（基准测试） |
