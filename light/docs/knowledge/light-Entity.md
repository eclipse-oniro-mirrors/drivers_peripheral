# 业务实体知识

灯光模块核心业务实体的完整知识定义，涵盖静态概念、动态运行、规则约束与代码映射。

## 灯光接口实例（LightInterface）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | LightInterface（灯光接口 / C API 句柄） |
| 实体定义 | 对外暴露的 C API 函数指针结构体，是 HAL 层唯一的对外门面。lite 系统上层直接使用，standard 系统由 VDI 实现层内部调用。封装灯光设备的查询与控制操作，通过单例模式提供。 |
| 核心特征 | 四个函数指针成员：`GetLightInfo`、`TurnOnLight`、`TurnOnMultiLights`、`TurnOffLight`；由 `NewLightInterfaceInstance()` 创建并返回静态单例地址 |
| 类型/分类 | C 结构体（`struct LightInterface`），非面向对象，无继承 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | 上层调用 `NewLightInterfaceInstance()` → 首次调用初始化 mutex、绑定 ioService、填充函数指针 → 返回 `&lightDevInstance` → 调用各方法 → 调用 `FreeLightInterfaceInstance()` 释放 ioService 与内存 |
| 状态流转 | 未初始化（`initState=false`）→ 已初始化（`initState=true`，ioService 已绑定，mutex 已 init）→ 已释放（`initState=false`，ioService 已 recycle，mutex 已 destroy，lightInfoEntry 已 free）。`FreeLightInterfaceInstance` 幂等（`initState=false` 时直接返回成功） |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | 单例：`lightDevInstance` 为 static 变量，整个进程共享一个实例；`GetLightInfo` 首次查询后缓存 `lightInfoEntry`，后续直接返回缓存；`lightId` 必须 < `LIGHT_ID_BUTT(4)`；`flashMode` 校验范围 0-1（不含 GRADIENT） |
| 并发约束 | `LightDevice.mutex` 保护所有 ioService dispatch 与 lightInfoEntry 读写；单例无引用计数，`FreeLightInterfaceInstance` 后所有持有旧指针的调用方将访问已释放的 ioService |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | standard 系统：`LightInterfaceImpl`（`hdi_impl/light_interface_impl.cpp:33,46,84,112,142`）每次方法调用都 `NewLightInterfaceInstance()` 获取单例；lite 系统：上层服务直接调用 |
| 下游影响 | 持有 `LightDevice` 单例（含 `ioService`、`lightInfoEntry`、`mutex`、`g_lightState`、`g_lightEffect`）；dispatch 消息到厂商灯光驱动 |
| 平级关联 | `GetLightDump`（`hal/src/light_dump.c`）通过 `GetLightDevicePriv()`、`GetLightState()`、`GetLightEffect()` 访问同一单例的状态数据做诊断输出 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct LightInterface`（`interfaces/include/light_if.h:55`）；`struct LightDevice`（`hal/include/light_controller.h:39`）；`lightDevInstance`（`light_controller.c:389`，static） |
| 核心方法 | `NewLightInterfaceInstance()`（`light_controller.c:387`）创建/返回单例；`FreeLightInterfaceInstance()`（`light_controller.c:415`）释放；`GetLightInfo()`（`light_controller.c:130`）；`OnLight()`（`light_controller.c:197`）；`OnMultiLights()`（`light_controller.c:280`）；`OffLight()`（`light_controller.c:344`） |

## 灯光设备（LightDevice）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | LightDevice（灯光设备 / HAL 内部状态持有者） |
| 实体定义 | HAL 层进程级单例结构，持有灯光设备的运行时状态：ioService 句柄、灯光信息缓存、互斥锁、初始化标志。是所有灯光操作的上下文载体。 |
| 核心特征 | `initState`(bool)：是否已初始化；`lightNum`(uint32_t)：灯光数量；`lightInfoEntry`(LightInfo*)：灯光信息缓存指针；`ioService`(HdfIoService*)：HDF ioService 句柄；`mutex`(OsalMutex)：操作互斥锁 |
| 类型/分类 | C 结构体（`struct LightDevice`），进程级静态单例 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `NewLightInterfaceInstance` 初始化 mutex → `HdfIoServiceBind("hdf_light")` 绑定服务 → `initState=true`；`GetLightInfo` 首次 dispatch 后填充 `lightNum` 与 `lightInfoEntry`；`FreeLightInterfaceInstance` recycle ioService、free lightInfoEntry、destroy mutex |
| 状态流转 | `initState=false` + `ioService=NULL` + `lightInfoEntry=NULL` → `initState=true` + `ioService!=NULL`（mutex init）→ `initState=false` + `ioService=NULL` + `lightInfoEntry=NULL`（mutex destroy） |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | 单例：`GetLightDevicePriv()` 返回 static `lightDeviceData` 地址；`lightInfoEntry` 在 `ReadLightInfo` 中先 free 旧值再 calloc 新值（`light_controller.c:90-93`）；`lightNum > 0` 时 `GetLightInfo` 走缓存路径不再 dispatch |
| 并发约束 | `mutex` 串行化所有 ioService dispatch 与 lightInfoEntry 读写；`initState` 无原子保护，依赖单线程初始化假设 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `LightInterface` 单例的方法函数指针指向操作 `LightDevice` 的内部函数 |
| 下游影响 | `ioService` 指向厂商注册的 `"hdf_light"` 驱动服务；`lightInfoEntry` 被 `GetLightInfo` 返回给上层（指针所有权不转移） |
| 平级关联 | `g_lightEffect`（`light_controller.c:36`）与 `g_lightState[LIGHT_ID_BUTT]`（`light_controller.c:37`）是独立全局变量，由 `OnLight`/`OnMultiLights`/`OffLight` 更新，供 `light_dump.c` 读取 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct LightDevice`（`hal/include/light_controller.h:39-45`） |
| 核心方法 | `GetLightDevicePriv()`（`light_controller.c:39`）；`GetLightState()`（`light_controller.c:56`）返回 `g_lightState`；`GetLightEffect()`（`light_controller.c:51`）返回 `&g_lightEffect` |

## 灯光信息（LightInfo）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | LightInfo（灯光信息 / `struct LightInfo`） |
| 实体定义 | 描述单个逻辑灯光设备的基本属性，是上层选择控制目标的依据。由底层厂商驱动通过 sbuf 回复，HAL 层反序列化后缓存于 `LightDevice.lightInfoEntry`。 |
| 核心特征 | `lightId`(uint32_t)：灯光枚举标识；`lightNumber`(uint32_t)：逻辑控制器内物理灯数量；`lightName`[16]：逻辑灯名；`lightType`(int32_t)：灯光类型（1=单色/2=RGB/3=WRGB） |
| 类型/分类 | C 结构体；VDI 对应 `HdfLightInfoVdi`（`ilight_type_vdi.h:42`）；IDL 对应 `HdfLightInfo`（含 `std::string lightName`，IDL 生成） |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `GetLightInfo`(HAL) dispatch `LIGHT_IO_CMD_GET_INFO_LIST` → 底层 reply 写入 `lightNum` + N 组 `{lightId, lightName, lightNumber, lightType}` → `ReadLightInfo` 反序列化到 `lightInfoEntry` 数组 → VDI 层逐条转 `HdfLightInfoVdi` → service 层转 `HdfLightInfo`(IDL) 返回上层 |
| 状态流转 | 底层动态配置（可随 HCS 变更），HAL 首次查询后缓存，进程内不变。`ReadLightInfo` 每次调用先释放旧缓存再分配新内存 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `lightName` 最大 `NAME_MAX_LEN=16` 字节（`light_type.h:47`）；`lightType` 取值 1-3（`HdfLightType` 枚举）；VDI 层校验 `count <= MAX_LIGHT_COUNT(32)`（`light_interface_impl.cpp:60`） |
| 并发约束 | `lightInfoEntry` 读写受 `LightDevice.mutex` 保护；缓存返回路径（`lightNum > 0`）不持锁直接返回指针，假设返回后上层不修改 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `LightDevice.lightInfoEntry` 持有数组，`LightDevice.lightNum` 持有数量；`GetLightInfo` 返回该数组指针给 `LightInterfaceImpl` |
| 下游影响 | 上层（battery_manager/notification）根据 `lightId` 与 `lightType` 决定调用 `TurnOnLight` 还是 `TurnOnMultiLights`，以及颜色模式（single/RGB/WRGB） |
| 平级关联 | `LightEffect` 的颜色字段解释依赖 `LightInfo.lightType`（单色用 singleColor，RGB 用 rgbColor，WRGB 用 wrgbColor） |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct LightInfo`（`interfaces/include/light_type.h:195-200`）；`HdfLightInfoVdi`（`interfaces/v1_0/ilight_type_vdi.h:42-47`） |
| 核心方法 | `ReadLightInfo()`（`hal/src/light_controller.c:80`）反序列化；`LightInterfaceImpl::GetLightInfo()`（`hdi_impl/light_interface_impl.cpp:44`）转换；`LightIfService::GetLightInfo()`（`hdi_service/light_if_service.cpp:82`）IDL 返回 |

## 灯光效果（LightEffect）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | LightEffect（灯光效果 / `struct LightEffect`） |
| 实体定义 | 点灯操作的核心入参，封装颜色与闪烁模式。`TurnOnLight` 接收此结构，HAL 层序列化为 `HdfSBuf` 下发到底层驱动执行。 |
| 核心特征 | `lightColor`(LightColor)：颜色，内含 `ColorValue` 联合体（singleColor/wrgbColor/rgbColor）；`flashEffect`(LightFlashEffect)：闪烁参数（flashMode + onTime + offTime） |
| 类型/分类 | C 结构体（POD）；VDI 对应 `HdfLightEffectVdi`；IDL 对应 `HdfLightEffect`（可能含非 POD 成员） |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | 上层构造 `HdfLightEffect`(IDL) → service 层逐字段转 `HdfLightEffectVdi`（`light_if_service.cpp:123-133`）→ VDI 层转 `LightEffect`(C)（`light_interface_impl.cpp:91-100`）→ HAL 层 `HdfSbufWriteBuffer(msg, effect, sizeof(*effect))` 整块写入 sbuf（`light_controller.c:236`）→ 底层驱动反序列化执行 |
| 状态流转 | 效果为一次性入参，无持久状态。`OnLight` 成功后 `g_lightEffect` 被更新为最近一次效果（`light_controller.c:250`），供 dump 查询 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `flashMode` 校验范围 0-1（`LIGHT_FLASH_NONE` 与 `LIGHT_FLASH_BLINK`），`LIGHT_FLASH_GRADIENT`(2) 在 HAL 校验中被拒绝（`light_controller.c:183`）；blink 模式下 `onTime`/`offTime` 不可为 0（`light_controller.c:188-192`）；颜色字段解释依赖 `LightInfo.lightType` |
| 并发约束 | `OnLight` 持 `mutex` 期间序列化 effect 到 sbuf；`g_lightEffect` 更新在 mutex 释放后（`light_controller.c:250`），dump 读取无锁（推断：dump 为诊断路径，容忍短暂不一致） |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `LightInterface.TurnOnLight` 签名接收 `LightEffect*`（`light_if.h:84`）；IDL `TurnOnLight` 接收 `HdfLightEffect` |
| 下游影响 | 底层驱动按 `flashMode` 与 color 值驱动 LED（GPIO 电平/PWM 占空比）；`g_lightEffect` 供 `ShowLightEffectInfo`（`light_dump.c:82`）诊断输出 |
| 平级关联 | `LightFlashEffect`（`light_type.h:117`）与 `LightColor`/`ColorValue`（`light_type.h:158-174`）是其组成构件 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct LightEffect`（`interfaces/include/light_type.h:183-186`）；`HdfLightEffectVdi`（`interfaces/v1_0/ilight_type_vdi.h:86-89`） |
| 核心方法 | `OnLight()`（`hal/src/light_controller.c:197`）校验并序列化；`OnLightValidityJudgment()`（`light_controller.c:176`）前置校验 |

## HDI 服务（LightIfService）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | LightIfService（HDI 服务 / `: ILightInterface`） |
| 实体定义 | standard 系统 HDI 服务实现类，继承 IDL 生成的 `ILightInterface` 纯虚基类，实现四个灯光控制方法。构造时加载 VDI 库，方法调用转发给 `lightVdiImpl_`，并做 IDL↔VDI 类型转换与 HiTrace 打点。 |
| 核心特征 | `lightVdiImpl_`(ILightInterfaceVdi*)：VDI 实现指针；`vdi_`(HdfVdiObject*)：VDI 库句柄；构造函数调用 `GetLightVdiImpl()` 加载 VDI |
| 类型/分类 | C++ 类，继承 `ILightInterface`（IDL 生成纯虚基类）；通过 `LightInterfaceImplGetInstance()`（extern C）工厂函数创建 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `HdfLightInterfaceDriverBind` 调用 `ILightInterface::Get(true)` → `LightInterfaceImplGetInstance()` → `new LightIfService()` → 构造函数 `GetLightVdiImpl()` 加载 VDI → `Init()` 调用 `lightVdiImpl_->Init()` → 返回实例注册为 stub → proxy IPC 调用方法 → 转发到 VDI |
| 状态流转 | 构造中（加载 VDI）→ 可用（`lightVdiImpl_ != nullptr`，`vdi_ != nullptr`）→ 析构（`HdfCloseVdi(vdi_)`）。`GetLightVdiImpl` 失败时 `lightVdiImpl_` 为 nullptr，后续方法返回 `HDF_FAILURE` |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | VDI 版本必须为 1（`light_if_service.cpp:52`）；每个方法入口校验 `lightVdiImpl_ == nullptr`；`Init()` 失败时 `LightInterfaceImplGetInstance` delete 实例返回 nullptr（`light_if_service.cpp:201-206`） |
| 并发约束 | IPC stub 可能被多线程并发调用；`lightVdiImpl_` 在构造后只读，无需额外锁；底层 HAL 层 `mutex` 串行化硬件操作 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `HdfLightInterfaceHost`（`light_if_driver.cpp:27`）持有 `stub`（IRemoteObject）引用；`ILightInterface::Get(true)` 获取实例 |
| 下游影响 | `lightVdiImpl_` 指向 `LightInterfaceImpl` 实例（VDI 层）；`vdi_` 持有 `libhdi_light_impl.z.so` 引用计数 |
| 平级关联 | HiTrace 打点（`StartTrace`/`FinishTrace`，`HITRACE_TAG_HDF`）包裹 VDI 调用 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `LightIfService`（`hdi_service/light_if_service.h:27`） |
| 核心方法 | `GetLightVdiImpl()`（`light_if_service.cpp:42`）加载 VDI；`Init()`（`light_if_service.cpp:68`）；`GetLightInfo()`（`light_if_service.cpp:82`）；`TurnOnLight()`（`light_if_service.cpp:115`）；`TurnOnMultiLights()`（`light_if_service.cpp:145`）；`TurnOffLight()`（`light_if_service.cpp:176`）；`LightInterfaceImplGetInstance()`（`light_if_service.cpp:193`） |

## VDI 实现（LightInterfaceImpl）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | LightInterfaceImpl（VDI 实现 / `: ILightInterfaceVdi`） |
| 实体定义 | VDI 层实现类，继承本仓定义的 `ILightInterfaceVdi` 纯虚基类。每个方法内部调用 HAL C API（`NewLightInterfaceInstance()` 获取的 `LightInterface`），是 standard 系统连接 HDI service 与 HAL 的桥梁。编译为独立动态库 `libhdi_light_impl.z.so`，由 service 层动态加载。 |
| 核心特征 | 无成员变量（无状态类）；每次方法调用都 `NewLightInterfaceInstance()` 获取 HAL 单例；`Init()` 中注册 dump 回调 |
| 类型/分类 | C++ 类，继承 `ILightInterfaceVdi`（`interfaces/v1_0/ilight_interface_vdi.h:32`）；通过 `HDF_VDI_INIT` + `VdiWrapperLight` 注册到 HDF VDI 框架 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | service 层 `HdfLoadVdi("libhdi_light_impl.z.so")` → HDF 调用 `CreateLightVdiInstance`（`light_interface_impl.cpp:155`）→ `new LightInterfaceImpl()` 赋值到 `lightVdi->lightModule` → service 层通过 `lightVdiImpl_` 调用方法 → 方法内 `NewLightInterfaceInstance()` 获取 HAL 单例 → 调用 C API |
| 状态流转 | 未创建 → 已创建（`lightModule != nullptr`）→ 已销毁（`DestoryLightVdiInstance` delete 实例，`lightModule = nullptr`，`light_interface_impl.cpp:172-187`） |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `Init()` 调用 `NewLightInterfaceInstance()` 初始化 HAL 单例并校验非空（`light_interface_impl.cpp:33-37`）；`Init()` 调用 `DevHostRegisterDumpHost(GetLightDump)` 注册诊断回调（`light_interface_impl.cpp:39`）；`GetLightInfo` 校验 `count <= MAX_LIGHT_COUNT(32)`（`light_interface_impl.cpp:60`） |
| 并发约束 | 无成员变量，无内部状态，线程安全依赖 HAL 层 `mutex` |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `LightIfService` 通过 `lightVdiImpl_` 持有其实例指针；`VdiWrapperLight` wrapper 持有 `lightModule` 指针 |
| 下游影响 | `NewLightInterfaceInstance()` 触发 HAL 单例初始化（绑定 `"hdf_light"` ioService） |
| 平级关联 | `g_lightVdi`（`light_interface_impl.cpp:189`）是全局 `VdiWrapperLight` 实例，通过 `HDF_VDI_INIT` 注册 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `LightInterfaceImpl`（`hdi_impl/light_interface_impl.h:26`）；`VdiWrapperLight`（`interfaces/v1_0/ilight_interface_vdi.h:42`） |
| 核心方法 | `Init()`（`light_interface_impl.cpp:31`）；`GetLightInfo()`（`light_interface_impl.cpp:44`）；`TurnOnLight()`（`light_interface_impl.cpp:81`）；`TurnOnMultiLights()`（`light_interface_impl.cpp:109`）；`TurnOffLight()`（`light_interface_impl.cpp:139`）；`CreateLightVdiInstance()`（`light_interface_impl.cpp:155`）；`DestoryLightVdiInstance()`（`light_interface_impl.cpp:172`） |

## HDF 驱动入口（HdfLightInterfaceHost / g_lightinterfaceDriverEntry）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | HdfLightInterfaceHost + g_lightinterfaceDriverEntry（HDF 驱动入口） |
| 实体定义 | HDF 框架的驱动注册实体。`g_lightinterfaceDriverEntry`（`HdfDriverEntry`）通过 `HDF_INIT` 宏注册到 HDF 框架，HDF 在加载时调用 `Bind`/`Init`/`Release` 回调。`HdfLightInterfaceHost` 是 Bind 时创建的宿主结构，持有 `IDeviceIoService` 与 IPC stub。 |
| 核心特征 | `moduleName = "light_service"`，`moduleVersion = 1`；`HdfLightInterfaceHost` 含 `ioService`(IDeviceIoService) 与 `stub`(IRemoteObject sptr) |
| 类型/分类 | C 结构体（`HdfLightInterfaceHost`）+ C 全局变量（`g_lightinterfaceDriverEntry`） |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | HDF 框架启动 → 加载 `liblight_driver` → 调用 `HdfLightInterfaceDriverBind` → new `HdfLightInterfaceHost` → 设置 `ioService.Dispatch = LightInterfaceDriverDispatch` → `ILightInterface::Get(true)` 获取 service 实例 → `ObjectCollector::GetOrNewObject` 注册 stub → `deviceObject->service = &ioService` → proxy IPC 到达 → `LightInterfaceDriverDispatch` → `SbufToParcel` 转换 → `stub->SendRequest` → `LightIfService` 方法 |
| 状态流转 | 未绑定 → 已绑定（`deviceObject->service != nullptr`，`stub != nullptr`）→ 已释放（`HdfLightInterfaceDriverRelease` delete host，`light_if_driver.cpp:93-103`） |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `Bind` 失败时须 delete `hdfLightInterfaceHost`（`light_if_driver.cpp:76,84`）；`Init` 回调为空操作仅打日志（`light_if_driver.cpp:53-59`）；`Release` 须判空 `deviceObject->service`（`light_if_driver.cpp:96-98`） |
| 并发约束 | `ioService.Dispatch` 由 HDF 框架在 IPC 线程调用，可能并发；`stub` 为 `sptr` 引用计数对象，线程安全 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | HDF 框架通过 `HDF_INIT` 宏注册 `g_lightinterfaceDriverEntry`；proxy 通过 `deviceObject->service` 发现服务 |
| 下游影响 | `stub` 指向 `LightIfService` 实例（经 `ObjectCollector` 管理）；`Dispatch` 将 sbuf 转 Parcel 后转发到 stub |
| 平级关联 | `LightInterfaceDriverDispatch`（`light_if_driver.cpp:32`）是 IPC 到 service 的桥接函数 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct HdfLightInterfaceHost`（`hdi_service/light_if_driver.cpp:27-30`）；`struct HdfDriverEntry`（HDF 框架定义） |
| 核心方法 | `HdfLightInterfaceDriverBind()`（`light_if_driver.cpp:61`）；`HdfLightInterfaceDriverInit()`（`light_if_driver.cpp:53`）；`HdfLightInterfaceDriverRelease()`（`light_if_driver.cpp:93`）；`LightInterfaceDriverDispatch()`（`light_if_driver.cpp:32`）；`HDF_INIT` 注册（`light_if_driver.cpp:116`） |
