# 技术术语知识

灯光模块核心技术框架和机制的知识定义，涵盖价值认知、原理、使用方式和代码关联。

## HDF 驱动注册与生命周期管理

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | HDF 框架需要在驱动宿主进程启动时自动发现并加载灯光 HDI service，并将 IPC 服务注册到 HDF 服务管理，使 proxy 能通过 `ILightInterface::Get()` 获取代理。手动注册易遗漏资源释放与空指针防护。 |
| 技术目标 | 提供标准化的驱动注册入口（Bind/Init/Release 生命周期），自动管理 `IDeviceIoService` 与 IPC stub 的绑定与释放，保证进程退出时资源回收 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | 通过 `HDF_INIT` 宏将 `HdfDriverEntry` 结构体（含 `moduleName`、`moduleVersion`、`Bind`/`Init`/`Release` 函数指针）注册到 HDF 框架的驱动表。HDF 在 devhost 进程启动时按 HCS 配置匹配 `moduleName="light_service"` 并依次调用 `Bind`→`Init`，进程退出时调用 `Release`。`Bind` 创建 `HdfLightInterfaceHost`，设置 `ioService.Dispatch`，通过 `ILightInterface::Get(true)` 获取 service 实例（触发 `LightInterfaceImplGetInstance`），经 `ObjectCollector::GetOrNewObject` 注册为 IPC stub。IPC 到达时 `LightInterfaceDriverDispatch` 将 `HdfSBuf` 转 `MessageParcel` 后 `stub->SendRequest` 转发。 |
| 关键流程 | HDF 加载 → `HdfLightInterfaceDriverBind`（new host → set Dispatch → Get service → register stub → set deviceObject->service）→ `HdfLightInterfaceDriverInit`（空操作打日志）→ proxy IPC → `LightInterfaceDriverDispatch` → SbufToParcel → stub->SendRequest → LightIfService 方法 → 退出时 `HdfLightInterfaceDriverRelease`（delete host） |

```plantuml
@startuml
participant "HDF 框架" as HDF
participant "light_if_driver.cpp" as Driver
participant "ILightInterface::Get" as Get
participant "light_if_service.cpp" as Service
participant "ObjectCollector" as OC
participant "proxy" as Proxy

HDF -> Driver : HdfLightInterfaceDriverBind(deviceObject)
Driver -> Driver : new HdfLightInterfaceHost
Driver -> Driver : ioService.Dispatch = LightInterfaceDriverDispatch
Driver -> Get : ILightInterface::Get(true)
Get -> Service : LightInterfaceImplGetInstance()
Service -> Service : new LightIfService() \n-> GetLightVdiImpl() -> Init()
Get --> Driver : ILightInterface* impl
Driver -> OC : GetOrNewObject(impl, descriptor)
OC --> Driver : IRemoteObject* stub
Driver -> Driver : deviceObject->service = &ioService
HDF -> Driver : HdfLightInterfaceDriverInit (日志)
Proxy -> Driver : IPC SendRequest(cmdId)
Driver -> Driver : LightInterfaceDriverDispatch
Driver -> Driver : SbufToParcel(data/reply)
Driver -> OC : stub->SendRequest(cmdId, data, reply)
OC -> Service : LightIfService 方法
@enduml
```

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | 无独立公开 API。驱动注册通过 `HDF_INIT(g_lightinterfaceDriverEntry)` 宏（`light_if_driver.cpp:116`）在库加载时自动注册。HDF 框架按 HCS 配置匹配 `moduleName="light_service"` 触发生命周期回调。上层通过 `ILightInterface::Get()` 获取 proxy。 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct HdfLightInterfaceHost`（`hdi_service/light_if_driver.cpp:27`）；`struct HdfDriverEntry`（HDF 框架定义） |
| 核心成员 | `g_lightinterfaceDriverEntry`（`light_if_driver.cpp:105`）：`moduleName="light_service"`、`moduleVersion=1`、Bind/Init/Release 指针；`hdfLightInterfaceHost->ioService.Dispatch`、`hdfLightInterfaceHost->stub` |
| 核心方法 | `HdfLightInterfaceDriverBind()`（`light_if_driver.cpp:61`）；`HdfLightInterfaceDriverInit()`（`light_if_driver.cpp:53`）；`HdfLightInterfaceDriverRelease()`（`light_if_driver.cpp:93`）；`LightInterfaceDriverDispatch()`（`light_if_driver.cpp:32`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | `HDF_INIT` 宏依赖 HDF 框架，lite 系统不构建此驱动（`BUILD.gn:15-18`，lite 仅构建 `hal:hdi_light`） |
| 并发约束 | `Bind` 在单线程加载阶段调用；`Dispatch` 可被多 IPC 线程并发调用，`stub` 为 `sptr` 引用计数对象保证线程安全 |
| 安全约束 | `Bind` 失败时必须 delete `hdfLightInterfaceHost`（`light_if_driver.cpp:76,84`），否则内存泄漏；`Release` 须判空 `deviceObject->service`（`light_if_driver.cpp:96`）；`SbufToParcel` 失败返回 `HDF_ERR_INVALID_PARAM`（`light_if_driver.cpp:43,47`） |

## VDI 动态加载机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | HDI service 层（`liblight_interface_service_1.0`）与设备实现层需要解耦：不同产品可能裁剪实现（community 开关），且实现层可独立编译迭代。静态链接会导致裁剪困难与构建耦合。 |
| 技术目标 | 通过动态库加载（`dlopen` 语义）在运行时按需加载 VDI 实现库，支持版本校验与 `community` 特性开关裁剪，实现 service 与 impl 的编译期与运行期解耦 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | VDI 实现库 `libhdi_light_impl.z.so` 通过 `HDF_VDI_INIT` 宏注册全局 `VdiWrapperLight`（含 `HdfVdiBase base` 与 `ILightInterfaceVdi *lightModule`）。service 层 `HdfLoadVdi(HDI_LIGHT_VDI_LIBNAME)` 加载 .so 并获取 `HdfVdiObject`，`HdfGetVdiVersion` 校验版本为 1，将 `vdi_->vdiBase` 强转为 `VdiWrapperLight*`，取 `lightModule` 指针。`HdfVdiBase` 含 `CreateVdiInstance`/`DestoryVdiInstance` 回调，HDF 框架调用 `CreateVdiInstance` 创建 `LightInterfaceImpl` 实例。service 层析构时 `HdfCloseVdi(vdi_)` 卸载。 |
| 关键流程 | service 构造 → `GetLightVdiImpl()` → `HdfLoadVdi("libhdi_light_impl.z.so")` → `HdfGetVdiVersion == 1` 校验 → `reinterpret_cast<VdiWrapperLight*>(vdi_->vdiBase)` → `lightVdiImpl_ = vdiWrapperLight->lightModule` → 方法调用 `lightVdiImpl_->*()` → 析构 `HdfCloseVdi(vdi_)` |

```plantuml
@startuml
participant "LightIfService\n构造函数" as Ctor
participant "HDF VDI 框架" as Vdi
participant "libhdi_light_impl.z.so" as So
participant "LightInterfaceImpl" as Impl

Ctor -> Vdi : HdfLoadVdi("libhdi_light_impl.z.so")
Vdi -> So : dlopen + 查找 HDF_VDI_INIT 符号
Vdi -> So : CreateVdiInstance(vdiBase)
So -> Impl : new LightInterfaceImpl()
So --> Vdi : lightModule = impl
Vdi --> Ctor : HdfVdiObject* vdi_
Ctor -> Vdi : HdfGetVdiVersion(vdi_)
Vdi --> Ctor : 1 (校验通过)
Ctor -> Ctor : lightVdiImpl_ = vdiWrapperLight->lightModule

note over Ctor,Impl : 析构时:
Ctor -> Vdi : HdfCloseVdi(vdi_)
Vdi -> So : DestoryVdiInstance -> delete impl
Vdi -> So : dlclose
@enduml
```

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `HdfLoadVdi(const char* libName)`（HDF 框架，`light_if_service.cpp:46`）加载 VDI 库；`HdfGetVdiVersion(HdfVdiObject*)`（`light_if_service.cpp:52`）获取版本；`HdfCloseVdi(HdfVdiObject*)`（`light_if_service.cpp:38`）关闭。调用前提：community 开关为 true 且 `libhdi_light_impl.z.so` 已构建安装。资源收尾：service 析构调 `HdfCloseVdi`。无独立公开 API，VDI 加载在 `LightIfService` 构造函数自动触发。 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `ILightInterfaceVdi`（`interfaces/v1_0/ilight_interface_vdi.h:32`，纯虚基类）；`VdiWrapperLight`（`ilight_interface_vdi.h:42`，wrapper 结构）；`LightInterfaceImpl`（`hdi_impl/light_interface_impl.h:26`，实现类） |
| 核心成员 | `HDI_LIGHT_VDI_LIBNAME`（`ilight_interface_vdi.h:30`，`"libhdi_light_impl.z.so"`）；`g_lightVdi`（`light_interface_impl.cpp:189`，全局 wrapper，`base.moduleVersion=1`、`base.moduleName="light_service"`）；`LightIfService::lightVdiImpl_`、`LightIfService::vdi_`（`light_if_service.h:39-40`） |
| 核心方法 | `LightIfService::GetLightVdiImpl()`（`light_if_service.cpp:42`）加载与校验；`CreateLightVdiInstance()`（`light_interface_impl.cpp:155`）创建实例；`DestoryLightVdiInstance()`（`light_interface_impl.cpp:172`）销毁实例；`HDF_VDI_INIT(g_lightVdi)`（`light_interface_impl.cpp:199`）注册 |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | VDI 仅在 standard 系统（`is_standard_system`）且 `community=true` 时构建（`BUILD.gn:22-24`，`hdi_impl/BUILD.gn:17`）；lite 系统无 VDI 机制 |
| 并发约束 | `LightIfService` 构造在 `Bind` 单线程阶段加载 VDI；`lightVdiImpl_` 构造后只读，无需锁；`vdi_` 引用计数由 HDF 框架管理 |
| 安全约束 | VDI 版本必须为 1（`light_if_service.cpp:52-56`），不符返回 `HDF_FAILURE`；`vdi_ == nullptr || vdi_->vdiBase == nullptr` 校验（`light_if_service.cpp:47`）；`lightVdiImpl_ == nullptr` 校验（`light_if_service.cpp:59-62`）；析构必须 `HdfCloseVdi` 否则 .so 引用泄漏 |

## HdfSBuf IPC 消息序列化协议

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | HAL 层与厂商灯光驱动（注册为 `"hdf_light"` 服务的 `HdfIoService`）之间需要传递结构化数据（lightId、操作命令、effect 结构），需要统一的序列化协议。 |
| 技术目标 | 提供类型安全的序列化/反序列化接口，支持 int32/uint32/string/binary buffer，保证 HAL↔厂商驱动间消息格式一致与边界安全 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `HdfSBuf` 是 HDF 框架的序列化缓冲区，提供 `HdfSbufWriteInt32`/`HdfSbufReadUint32`/`HdfSbufWriteBuffer`/`HdfSbufReadString` 等读写接口。HAL 层按约定的消息格式（先 lightId，再 opsCmd，再 payload）序列化为 sbuf，通过 `ioService->dispatcher->Dispatch(&ioService->object, cmd, msg, reply)` 发送。厂商驱动在 dispatch 回调中按相同格式反序列化。`HdfSbufObtainDefaultSize`/`HdfSbufObtain(size)` 分配，`HdfSbufRecycle` 释放。 |
| 关键流程 | GetLightInfo：`SendLightMsg(LIGHT_IO_CMD_GET_INFO_LIST, NULL, reply)` → 厂商驱动写 reply（lightNum + N×{lightId, lightName, lightNumber, lightType}）→ `ReadLightInfo` 反序列化。TurnOnLight：写 lightId(Int32) + LIGHT_OPS_IO_CMD_ENABLE(Int32) + effect(buffer) → `SendLightMsg(LIGHT_IO_CMD_OPS, msg, NULL)`。TurnOffLight：写 lightId + LIGHT_OPS_IO_CMD_DISABLE。TurnOnMultiLights：写 lightId + LIGHT_OPS_IO_CMD_ENABLE_MULTI_LIGHTS + colors(buffer) + count(Int32)。 |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `HdfSbufObtainDefaultSize()`（`light_controller.c:146,215,354`）分配默认大小 sbuf；`HdfSbufObtain(size)`（`light_controller.c:294`）分配指定大小 sbuf；`HdfSbufWriteInt32(sbuf, val)`（`light_controller.c:222,229,300,306,318,361,368`）写 int32；`HdfSbufWriteBuffer(sbuf, data, size)`（`light_controller.c:236,312`）写二进制；`HdfSbufReadUint32`/`HdfSbufReadInt32`/`HdfSbufReadString`（`light_controller.c:85,104,109,115,120`）读 reply；`HdfSbufRecycle(sbuf)` 释放。调用前提：`ioService` 已通过 `HdfIoServiceBind("hdf_light")` 绑定。 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct HdfSBuf`（HDF 框架定义）；`struct HdfIoService`（HDF 框架定义，含 `dispatcher->Dispatch`） |
| 核心成员 | `LightDevice.ioService`（`light_controller.h:43`）持有 `HdfIoService*`；`LightIoCmd` 枚举（`light_controller.h:26`：GET_INFO_LIST=0, OPS=1）；`LightOpsCmd` 枚举（`light_controller.h:32`：ENABLE=0, DISABLE=1, ENABLE_MULTI_LIGHTS=2） |
| 核心方法 | `SendLightMsg()`（`light_controller.c:61`）统一 dispatch 入口；`ReadLightInfo()`（`light_controller.c:80`）反序列化灯光信息；`OnLight()`（`light_controller.c:197`）序列化点亮消息；`OffLight()`（`light_controller.c:344`）序列化熄灭消息；`OnMultiLights()`（`light_controller.c:280`）序列化多灯消息 |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | sbuf 分配可能失败（返回 NULL），所有调用须判空；`HdfSbufObtainDefaultSize` 分配大小由框架默认值决定，大 payload（如多灯）须用 `HdfSbufObtain(sizeof(LightColor)*count)` 预分配 |
| 并发约束 | sbuf 非线程安全，每次调用分配独立 sbuf；所有 sbuf 操作受 `LightDevice.mutex` 保护，避免并发 dispatch 导致 ioService 内部状态不一致 |
| 安全约束 | 每个 `HdfSbufObtain*` 后所有返回路径（含错误分支）必须 `HdfSbufRecycle`，否则内核 sbuf 资源泄漏（`light_controller.c` 中每处分配后均有对应 recycle）；`HdfSbufReadString` 返回的指针指向 sbuf 内部，`strcpy_s` 复制后不得跨调用持有（`light_controller.c:109-110`）；`SendLightMsg` 校验 `ioService->dispatcher->Dispatch` 非空（`light_controller.c:65-68`） |

## 单例与互斥并发模型

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 灯光设备是进程内共享资源，battery_manager、notification 等多个调用方可能并发下发灯光控制指令。若不加保护，ioService dispatch 与 lightInfoEntry 缓存读写会交错，导致 sbuf 数据污染与硬件状态不一致。 |
| 技术目标 | 提供进程级单例访问点，用互斥锁串行化所有硬件操作与缓存读写，保证灯光操作的原子性与一致性 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `LightDevice` 通过 `GetLightDevicePriv()` 返回 static 局部变量地址实现进程级单例。`NewLightInterfaceInstance()` 在初次调用时 `OsalMutexInit` 初始化互斥锁，`FreeLightInterfaceInstance()` 调用 `OsalMutexDestroy` 销毁。所有硬件操作（`GetLightInfo`/`OnLight`/`OffLight`/`OnMultiLights`）在入口 `OsalMutexLock(&priv->mutex)`、出口 `OsalMutexUnlock(&priv->mutex)`，串行化 `SendLightMsg` dispatch。`GetLightInfo` 初次查询后缓存 `lightInfoEntry`，后续 `lightNum > 0` 直接返回缓存（不持锁），避免重复 IPC。`LightInterface` 实例 `lightDevInstance` 也为 static，整个进程共享一份函数指针表。 |
| 关键流程 | 初次 `NewLightInterfaceInstance` → mutex init + ioService bind + 填充函数指针 + `initState=true` → 并发调用方法 → `OsalMutexLock` → dispatch → `OsalMutexUnlock` → `FreeLightInterfaceInstance` → ioService recycle + lightInfoEntry free + mutex destroy |

```plantuml
@startuml
participant "调用方A" as A
participant "调用方B" as B
participant "LightInterface\n单例" as Singleton
participant "LightDevice\n(mutex)" as Dev
participant "ioService" as IO

A -> Singleton : TurnOnLight(lightId, effect)
Singleton -> Dev : OsalMutexLock(&mutex)
Singleton -> Dev : HdfSbufObtain + Write
Singleton -> IO : dispatcher->Dispatch(cmd, msg)
A -> Singleton : (阻塞，等待 mutex)
IO --> Singleton : ret
Singleton -> Dev : HdfSbufRecycle
Singleton -> Dev : OsalMutexUnlock(&mutex)
A --> Singleton : 返回 ret

B -> Singleton : TurnOffLight(lightId)
Singleton -> Dev : OsalMutexLock(&mutex)
Singleton -> Dev : HdfSbufObtain + Write
Singleton -> IO : dispatcher->Dispatch(cmd, msg)
IO --> Singleton : ret
Singleton -> Dev : HdfSbufRecycle
Singleton -> Dev : OsalMutexUnlock(&mutex)
B --> Singleton : 返回 ret
@enduml
```

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `GetLightDevicePriv()`（`light_controller.c:39`）获取单例；`NewLightInterfaceInstance()`（`light_controller.c:387`）初始化并返回 `LightInterface*`；`FreeLightInterfaceInstance()`（`light_controller.c:415`）释放。调用前提：初次调用前 `initState=false`。资源收尾：进程退出或不再使用时调 `FreeLightInterfaceInstance`。内部触发：VDI 层 `LightInterfaceImpl` 每个方法都调用 `NewLightInterfaceInstance()` 获取单例（`light_interface_impl.cpp:33,46,84,112,142`）。 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct LightDevice`（`hal/include/light_controller.h:39-45`）；`struct LightInterface`（`interfaces/include/light_if.h:55`） |
| 核心成员 | `LightDevice.initState`（bool，初始化标志）；`LightDevice.mutex`（`OsalMutex`）；`LightDevice.ioService`（`HdfIoService*`）；`LightDevice.lightInfoEntry`（`LightInfo*` 缓存）；`lightDevInstance`（`light_controller.c:389`，static `LightInterface`） |
| 核心方法 | `GetLightDevicePriv()`（`light_controller.c:39`）；`NewLightInterfaceInstance()`（`light_controller.c:387`，init mutex + bind + fill pointers）；`FreeLightInterfaceInstance()`（`light_controller.c:415`，recycle + free + destroy）；`OsalMutexLock`/`OsalMutexUnlock`（`light_controller.c:145,168,213,248,292,331,352,380`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | `OsalMutex` 是 OS 抽象互斥锁，阻塞式；持锁期间底层 dispatch 同步执行，若厂商驱动 dispatch 耗时过长会阻塞所有并发调用方 |
| 并发约束 | 所有 `SendLightMsg` 调用必须持锁；`lightInfoEntry` 读写必须持锁；`GetLightInfo` 缓存返回路径（`lightNum > 0`）不持锁（推断：缓存只读，容忍读不一致）；禁止持锁期间反向回调上层（死锁风险）；单例无引用计数，`FreeLightInterfaceInstance` 后旧指针悬垂 |
| 安全约束 | `OsalMutexLock`/`OsalMutexUnlock` 返回值在代码中用 `(void)` 忽略（`light_controller.c:145,149,157,168` 等），锁失败不中断流程（推断：OsalMutex 在正常系统不会失败，但严谨性可改进）；`initState` 无原子保护，依赖单线程初始化假设（`Bind` 阶段） |

## DevHost 诊断 Dump 机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 灯光驱动运行在 devhost 进程内，故障时需查询当前灯光通道状态（哪些灯亮着、效果参数）用于定位。手动查询无标准入口。 |
| 技术目标 | 注册进程级 dump 回调到 DevHost，支持 `hidumper` 工具通过标准接口查询灯光运行态信息 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `LightInterfaceImpl::Init()` 调用 `DevHostRegisterDumpHost(GetLightDump)`（`light_interface_impl.cpp:39`）将 `GetLightDump` 函数注册为 devhost 进程的 dump 回调。`hidumper` 触发时，DevHost 调用 `GetLightDump(data, reply)`，`data` 含 argv（参数个数）与参数字符串，`reply` 写入文本输出。支持 `-h`（帮助）与 `-c`（通道信息）。`-c` 调用 `DumpLightChannel` → `ShowLightInfo`（遍历 `lightInfoEntry`，读 `g_lightState`，格式化 lightId/state/lightNumber/lightName/lightType）+ `ShowLightEffectInfo`（读 `g_lightEffect`，格式化 r/g/b/flashMode/onTime/offTime）。 |
| 关键流程 | VDI Init → `DevHostRegisterDumpHost(GetLightDump)` → hidumper 触发 → `GetLightDump(data, reply)` → `LightDriverDump` 读 argv → `-h` 输出帮助 / `-c` 调用 `DumpLightChannel` → `ShowLightInfo` + `ShowLightEffectInfo` → `HdfSbufWriteString(reply, ...)` 写入文本 |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `GetLightDump(struct HdfSBuf* data, struct HdfSBuf* reply)`（`hal/include/light_dump.h:29`，`hal/src/light_dump.c:183`）。调用前提：VDI 已 Init 且 `lightInfoEntry` 已填充（否则 `ShowLightInfo` 返回失败）。无独立调用入口，由 DevHost 在 hidumper 触发时回调。`data` 格式：argv(uint32) + N×参数字符串。`reply` 格式：文本字符串。 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | 无独立类，为 C 函数集合 |
| 核心成员 | `g_dumpHelp`（`light_dump.c:29`，帮助文本常量）；`STRING_LEN=1024`（`light_dump.c:27`，格式化缓冲区大小）；复用 `g_lightState`、`g_lightEffect`、`GetLightDevicePriv()` |
| 核心方法 | `GetLightDump()`（`light_dump.c:183`）入口；`LightDriverDump()`（`light_dump.c:140`）参数解析与分发；`DumpLightChannel()`（`light_dump.c:121`）通道信息聚合；`ShowLightInfo()`（`light_dump.c:34`）灯状态格式化；`ShowLightEffectInfo()`（`light_dump.c:82`）效果参数格式化；`DevHostRegisterDumpHost`（`light_interface_impl.cpp:39`）注册调用 |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | dump 回调依赖 `devhost_dump_reg.h`（`light_dump.c:19`，`light_interface_impl.cpp:19`），为 devhost 进程级 API；lite 系统不构建 dump（`hal/BUILD.gn:26` lite 仅编译 `light_controller.c`） |
| 并发约束 | `ShowLightInfo`/`ShowLightEffectInfo` 读 `g_lightState`/`g_lightEffect`/`lightInfoEntry` 无锁（推断：dump 为诊断路径，容忍短暂不一致；持锁可能导致 dump 与正常操作互相阻塞） |
| 安全约束 | `sprintf_s` 与 `memset_s` 返回值须校验（`light_dump.c:55,61,68,94,100,108`）；`HdfSbufWriteString` 须校验返回值（`light_dump.c:73,113,155,169`）；`lightInfoEntry` 为 NULL 或 `lightNum == 0` 时 `ShowLightInfo` 返回失败（`light_dump.c:49-53`）；`GetLightState()`/`GetLightEffect()` 返回 NULL 须校验（`light_dump.c:43,89`） |
