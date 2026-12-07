# 业务实体知识

display 模块核心业务实体的完整知识定义，涵盖静态概念、动态运行、规则约束与代码映射。

## 显示合成服务（DisplayComposerService）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 显示合成服务（DisplayComposerService） |
| 实体定义 | Composer HDI 服务的服务端实现，接收上层 RenderService 通过 proxy 发起的 IPC 请求，校验参数后转发到动态加载的 VDI 实现，并管理回调注册和客户端缓冲区缓存 |
| 核心特征 | 继承 `V1_6::IDisplayComposer`；持有 `vdiAdapter_`（VDI 函数指针表）、`libHandle_`（dlopen 句柄）、`cacheMgr_`（设备缓存管理器）、`cmdResponser_`/`cmdResponserMap_`（命令响应器）；通过 `extern "C" DisplayComposerImplGetInstance` 工厂函数创建 |
| 类型/分类 | HDI 服务实体 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `HdfDisplayComposerDriverBind`（`display_composer_driver.cpp:92`）通过 `IDisplayComposer::Get(true)` 获取实例 → 构造函数 `LoadVdiSo` + `LoadVdiAdapter` + `CreateResponser` + `HidumperInit` + `BootstrapDisplayDiscovery` → IPC dispatch 转发到 `stub->SendRequest` → 析构时 `ExitService` 释放 VDI 和库句柄 |
| 状态流转 | 构造中（加载 VDI/适配器/响应器）→ 就绪（设置 `bootevent.composer_host.ready=true`）→ 服务中（处理 IPC）→ 释放中（`g_stop=true` 阻止新请求，`delete vdiAdapter_` + `dlclose`） |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | 所有 IPC 方法必须先检查 `vdiAdapter_` 非空；可选 VDI 接口（如 `GetPanelPowerStatus`）函数指针为空时返回 `HDF_ERR_NOT_SUPPORT`；`CreateLayer` 成功后必须同步在 `DeviceCache` 中 `AddLayerCache`，`DestroyLayer` 后必须 `RemoveLayerCache` |
| 并发约束 | `exitMutex_` 保护析构退出；`cbMutex_` 保护所有回调指针读写；`g_respMapMutex`（`std::shared_mutex`）保护 `cmdResponserMap_`，读用 `shared_lock`，写用 `unique_lock`；`g_rwLock`（`pthread_rwlock_t`）在 driver 层保护 dispatch 与 release |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | 上层 RenderService 通过 `drivers/interface/display` IDL 生成的 proxy 发起 IPC；`DisplayComposerDriverDispatch`（`display_composer_driver.cpp:46`）分发到本服务 |
| 下游影响 | 通过 `vdiAdapter_` 转发到 `DisplayComposerVdiImpl`（`composer/vdi_base/include/display_composer_vdi_impl.h:30`）；通过 `cacheMgr_` 管理 `DeviceCache`/`LayerCache` |
| 平级关联 | 与 `AllocatorService`/`MapperService`（Buffer HDI 服务）平行运行于同一驱动宿主进程，但为独立 HDI 服务 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `DisplayComposerService` — `composer/hdi_service/include/display_composer_service.h:47` |
| 核心方法 | 构造 `DisplayComposerService()`（`display_composer_service.cpp:51`）；`LoadVdiSo`（`:312`）；`LoadVdiAdapter`（`:107`）；`CreateResponser`（`:336`）；`OnHotPlug`（`:363`）；`OnVBlank`（`:424`）；`CreateLayer`（`:724`）；`DestroyLayer`（`:746`）；`GetResponser`（`:959`） |

## 显示会话（HdiSession）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 显示会话（HdiSession） |
| 实体定义 | Composer VDI 层的单例管理器，发现并管理所有显示设备和设备接口，监听内核热插拔事件，将 VDI 调用分发到对应的 `HdiDisplay`/`HdiLayer` 实例 |
| 核心特征 | 单例模式（`GetInstance`）；持有 `mHdiDisplays`（`unordered_map<uint32_t, shared_ptr<HdiDisplay>>`）、`mHdiDevices`（`vector<shared_ptr<HdiDeviceInterface>>`）、`mNetLinkMonitor`、`mHotPlugCallBacks` |
| 类型/分类 | VDI 层管理实体 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `Init` → `HdiDeviceInterface::DiscoveryDevice` 发现设备 → 每个设备 `DiscoveryDisplay` 枚举显示 → 插入 `mHdiDisplays` → 启动 `HdiNetLinkMonitor` → 热插拔事件触发 `DoHotPlugCallback` → 遍历 `mHotPlugCallBacks` 调用回调 |
| 状态流转 | 未初始化 → `Init` 发现设备并填充 map → 运行中（接受 VDI 调用 + netlink 监听）→ 热插拔时增删 `mHdiDisplays` 条目 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `CallDisplayFunction`/`CallLayerFunction` 模板方法通过 `devId` 查找 `mHdiDisplays`，找不到返回 `DISPLAY_FAILURE`；`devId == INVALIDE_DISPLAY_ID` 直接失败 |
| 并发约束 | `mHotPlugCbMutex` 保护 `mHotPlugCallBacks`；注册线程 `emplace` 与 netlink 线程迭代并发时必须持锁，否则 rehash 导致迭代器失效（UAF） |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `DisplayComposerVdiImpl` 将 VDI 调用转发到 `HdiSession::CallDisplayFunction`/`CallLayerFunction` |
| 下游影响 | 管理 `HdiDisplay` 实例（每个显示设备一个）；`HdiDisplay` 管理 `HdiLayer` 实例 |
| 平级关联 | `HdiNetLinkMonitor` 负责内核 netlink 事件监听；`HdiDeviceInterface`（如 DRM 设备）负责底层硬件交互 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `HdiSession` — `composer/vdi_base/include/hdi_session.h:32` |
| 核心方法 | `Init`（`hdi_session.h:34`）；`GetInstance`（`:35`）；`CallDisplayFunction`（`:38`）；`CallLayerFunction`（`:50`）；`RegHotPlugCallback`（`:64`）；`DoHotPlugCallback`（`:65`） |

## 显示设备（HdiDisplay）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 显示设备（HdiDisplay） |
| 实体定义 | 表示一个物理或虚拟显示输出，管理该设备上的所有图层、显示模式、电源状态、Vsync 等；是 DRM connector+crtc 的用户态抽象 |
| 核心特征 | 持有图层列表（`HdiLayer`）、显示能力（`DisplayCapability`）、显示模式列表、电源状态、Vsync 回调；关联 DRM 对象（`drm_connector`/`drm_crtc`/`drm_plane`） |
| 类型/分类 | VDI 层设备实体 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `HdiSession::Init` 发现设备时创建 → `HdiDeviceInterface::DiscoveryDisplay` 返回 `unordered_map<devId, HdiDisplay>` → VDI 调用经 `CallDisplayFunction` 定位到具体实例 → 热插拔断开时销毁 |
| 状态流转 | 创建（绑定 DRM 资源）→ 可用（接受图层操作）→ 热插拔断开 → 销毁（释放 DRM 资源） |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | 每个显示设备有唯一的 `devId`；图层操作必须在该设备的图层列表中找到对应 `HdiLayer`；`PrepareDisplayLayers` 预处理图层后返回是否需要刷新帧缓冲 |
| 并发约束 | 显示设备内部操作受 `HdiSession` 调用线程模型约束；DRM ioctl 调用本身由内核串行化 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `HdiSession::mHdiDisplays` 以 `devId` 为键持有；`CallDisplayFunction` 按 `devId` 查找 |
| 下游影响 | 管理 `HdiLayer` 实例；通过 DRM 对象操作硬件（`drm_crtc`/`drm_plane`/`drm_connector`） |
| 平级关联 | 同一 `HdiDeviceInterface` 下可能有多个 `HdiDisplay`（多输出设备） |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `HdiDisplay` — `composer/vdi_base/include/hdi_display.h` |
| 核心方法 | `GetHdiLayer`（被 `HdiSession::CallLayerFunction` 调用）；显示设备操作方法（能力查询、模式设置、电源、Vsync、合成提交等） |

## 图层（HdiLayer）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 图层（HdiLayer） |
| 实体定义 | 表示显示设备上的一个硬件图层，包含图层缓冲区、区域、裁剪、Z 序、Alpha、混合类型、变换模式、合成类型、可见性等属性；对应 DRM plane |
| 核心特征 | 由 `LayerInfo`（`interfaces/include/display_type.h:287`：width/height/type/bpp/pixFormat）创建；持有关联的 `BufferHandle`、`IRect`（区域/裁剪）、`LayerAlpha`、`BlendType`、`TransformType`、`CompositionType` |
| 类型/分类 | VDI 层图层实体；图层类型分 `LAYER_TYPE_GRAPHIC`/`LAYER_TYPE_OVERLAY`/`LAYER_TYPE_SIDEBAND`/`LAYER_TYPE_POINTER`（`display_type.h:75`） |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `CreateLayer`（VDI）→ `HdiDisplay` 创建 `HdiLayer` 并返回 `layerId` → 上层通过 `SetLayerBuffer`/`SetLayerRegion`/`SetLayerZorder` 等设置属性 → `Commit` 时合成到显示输出 → `DestroyLayer` 释放 |
| 状态流转 | 创建 → 可见性/区域/缓冲区/Alpha 等属性可设置 → `PrepareDisplayLayers` 预处理 → `Commit` 提交合成 → `DestroyLayer` 销毁 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `layerId` 在同一 `devId` 下唯一；Z 序值范围 0–255（`display_layer.h:226`）；合成类型由上层指定（`CompositionType`），硬件合成器据此决定是否硬件合成 |
| 并发约束 | 图层操作通过 `HdiSession::CallLayerFunction` 模板方法定位，需先找到 `HdiDisplay` 再找到 `HdiLayer`；多图层操作通过 SMQ 批量提交 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `HdiDisplay` 持有图层列表，通过 `GetHdiLayer(layerId)` 获取；HDI service 层 `CreateLayer`/`DestroyLayer` 同步更新 `DeviceCache`/`LayerCache` |
| 下游影响 | `Commit` 时图层缓冲区提交到 DRM plane 进行硬件合成 |
| 平级关联 | 同一显示设备上多个图层按 Z 序叠加；客户端缓冲区缓存（`LayerCache`）管理每层缓冲区 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `HdiLayer` — `composer/vdi_base/include/hdi_layer.h` |
| 核心方法 | 图层属性设置方法（Alpha/Region/Crop/Zorder/PreMulti/TransformMode/DirtyRegion/VisibleRegion/Buffer/CompositionType/BlendType 等） |

## 缓冲区分配服务（AllocatorService）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 缓冲区分配服务（AllocatorService） |
| 实体定义 | Buffer HDI 的分配器服务，实现 `V1_4::IAllocator`，通过 VDI 库分配 DMA-buf 缓冲区，将调用方 PID 写入 DMA-buf 名称，返回 `NativeBuffer` 包装的 `BufferHandle` |
| 核心特征 | 持有 `vdiImpl_`（`IDisplayBufferVdi*`）、`libHandle_`、`createVdi_`/`destroyVdi_` 函数指针；通过 `extern "C" AllocatorImplGetInstance` 工厂创建 |
| 类型/分类 | HDI 服务实体 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | 构造时 `LoadVdi` + `createVdi_()` → `AllocMem(info, handle)` 调用 `vdiImpl_->AllocMem` 分配 → `WriteAllocPidToDma` 写入 PID → 包装为 `NativeBuffer` 返回 → 析构时 `destroyVdi_` + `dlclose` |
| 状态流转 | 构造中（加载 VDI）→ 就绪（处理分配请求）→ 析构中（`mutex_` 保护，先 `destroyVdi_` 再 `dlclose`） |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `AllocMem` 失败时使用静态计数器（`allocMemErrorCount % HDF_BUFFER_MAX_ERROR_COUNT`）避免日志洪泛；分配成功后必须 `WriteAllocPidToDma` 写入调用方 PID 便于追踪 |
| 并发约束 | `mutex_` 保护析构过程中的 VDI 释放与库卸载；`NativeBuffer` 引用计数归零时通过 lambda 调用 `FreeMemVdi`，此回调在任意线程触发 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | 上层通过 `V1_4::IAllocator` proxy 发起 IPC |
| 下游影响 | 通过 `vdiImpl_` 转发到 `DisplayBufferVdiImpl`（`buffer/vdi_base/include/display_buffer_vdi_impl.h:29`） |
| 平级关联 | `MapperService` 负责映射/释放/缓存刷新，`MetadataService` 负责元数据 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `AllocatorService` — `buffer/hdi_service/include/allocator_service.h:29` |
| 核心方法 | `AllocMem`（`buffer/hdi_service/src/allocator_service.cpp:134`）；`LoadVdi`（`:75`）；`WriteAllocPidToDma`（`:117`）；`FreeMemVdi`（`:125`）；`CloneDmaBufferHandle`（`:174`） |

## 缓冲区映射服务（MapperService）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 缓冲区映射服务（MapperService） |
| 实体定义 | Buffer HDI 的映射器服务，实现 `V1_3::IMapper`，提供 `Mmap`/`Unmap`/`FlushCache`/`InvalidateCache`/`FreeMem`/`GetImageLayout`/`AllocMem`/`IsSupportAllocPassthrough`/`ReAllocMem` 等操作 |
| 核心特征 | 与 `AllocatorService` 类似持有 `vdiImpl_`/`libHandle_`/`createVdi_`/`destroyVdi_`；通过 `extern "C" MapperImplGetInstance` 工厂创建；实现 `V1_3::IMapper` 接口 |
| 类型/分类 | HDI 服务实体 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | 构造时 `LoadVdi` + `createVdi_()` → `Mmap`/`Unmap`/`FlushCache`/`InvalidateCache`/`FreeMem` 等 IPC 调用转发到 `vdiImpl_` → 析构时 `destroyVdi_` + `dlclose` |
| 状态流转 | 构造中（加载 VDI）→ 就绪 → 析构中（`mutex_` 保护释放） |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `FreeMem` 通过 `NativeBuffer::Move()` 获取 `BufferHandle` 所有权后调用 VDI 释放；`Mmap`/`Unmap`/`FlushCache`/`InvalidateCache` 通过 `GetBufferHandle()` 获取只读引用 |
| 并发约束 | `mutex_` 保护析构过程；`NativeBuffer` 引用计数管理确保映射期间不被释放 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | 上层通过 `V1_3::IMapper` proxy 发起 IPC |
| 下游影响 | 通过 `vdiImpl_` 转发到 `DisplayBufferVdiImpl`（`buffer/vdi_base/include/display_buffer_vdi_impl.h:29`） |
| 平级关联 | `AllocatorService` 负责分配，`MetadataService` 负责元数据 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `MapperService` — `buffer/hdi_service/include/mapper_service.h:32` |
| 核心方法 | `Mmap`（`buffer/hdi_service/src/mapper_service.cpp:125`）；`Unmap`（`:138`）；`FlushCache`（`:151`）；`InvalidateCache`（`:164`）；`FreeMem`（`:113`）；`GetImageLayout`（`:177`）；`ReAllocMem`（`:233`） |

## VDI 适配器（DisplayComposerVdiAdapter / DisplayComposerVdiImpl）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | VDI 适配器（DisplayComposerVdiAdapter / DisplayComposerVdiImpl） |
| 实体定义 | Composer HDI service 与厂商 VDI 实现之间的桥接层；`DisplayComposerVdiAdapter` 是函数指针表结构体（在 `common/include/display_vdi_adapter_interface.h` 声明），`DisplayComposerVdiImpl` 是默认 VDI 实现（继承 `IDisplayComposerVdi`） |
| 核心特征 | `vdiAdapter_` 的各成员指针通过 `dlsym` 从 VDI SO 加载（`LoadVdiFuncPart1/2/3`）；`DisplayComposerVdiImpl` 将调用转发到 `HdiSession` |
| 类型/分类 | VDI 适配实体 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `DisplayComposerService::LoadVdiAdapter` 通过 `dlsym` 填充 `vdiAdapter_` 各字段 → IPC 方法调用 `vdiAdapter_->XXX` 转发到 VDI 库 → VDI 库内 `DisplayComposerVdiImpl` 转发到 `HdiSession` |
| 状态流转 | SO 加载 → 函数指针填充（3 批）→ 服务期使用 → 析构时 `delete vdiAdapter_` + `dlclose` |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `LoadVdiAdapter` 中 30+ 项 `CHECK_NULLPOINTER_RETURN_VALUE` 校验关键函数指针非空；可选接口（如 `RegSeamlessChangeCallback`、`SetDisplayModeAsync`）允许为空，调用时返回 `HDF_ERR_NOT_SUPPORT` |
| 并发约束 | `vdiAdapter_` 在构造后只读，无需额外锁保护；VDI 库内部线程安全由 VDI 实现负责 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `DisplayComposerService` 持有 `vdiAdapter_` 并通过 `dlsym` 填充 |
| 下游影响 | `DisplayComposerVdiImpl`（`composer/vdi_base/include/display_composer_vdi_impl.h:30`）转发到 `HdiSession` |
| 平级关联 | Buffer 侧有对应的 `IDisplayBufferVdi` + `DisplayBufferVdiImpl`（`buffer/vdi_base/include/display_buffer_vdi_impl.h:29`） |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `DisplayComposerVdiAdapter`（函数指针表）— `composer/hdi_service/include/display_composer_service.h:145`；`DisplayComposerVdiImpl` — `composer/vdi_base/include/display_composer_vdi_impl.h:30` |
| 核心方法 | `LoadVdiFuncPart1`（`display_composer_service.cpp:155`）；`LoadVdiFuncPart2`（`:206`）；`LoadVdiFuncPart3`（`:257`） |

## HAL 函数表（HalFuncs）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | HAL 函数表（HalFuncs） |
| 实体定义 | 旧版 C API 的 HAL 抽象层，封装显示设备的电源状态、背光、面板信息查询，通过 `HdfIoServiceBind("hdf_disp")` 向内核 HDF 显示驱动发送 ioctl 命令 |
| 核心特征 | 结构体含 5 个函数指针（`SetPowerStatus`/`GetPowerStatus`/`SetBacklight`/`GetBacklight`/`GetInfo`）；通过 `GetHalFuncs` 惰性初始化（互斥锁保护） |
| 类型/分类 | HAL 层实体 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `GetHalFuncs` 初次调用时 `malloc` + `memset_s` + 填充函数指针 → 调用方通过函数指针调用 → `DispCmdSend` 构造 `HdfSBuf` + `HdfIoServiceBind` + `Dispatch` → 回收 sbuf |
| 状态流转 | 未初始化 → `GetHalFuncs` 创建（`g_halFuncsMutex` 保护）→ 返回静态指针 → 进程生命周期内复用 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `DispEventProcess` 将 `devId` 和 `val` 编码为 `(devId << 16) | (val & 0xffff)` 单个 uint32 传输；`GetInfo` 通过 `HdfSbufReadBuffer` 读取 `struct DispInfo` 并 `memcpy_s` |
| 并发约束 | `g_halFuncsMutex`（`pthread_mutex_t`）序列化惰性初始化，修复并发初次调用的 DCL 竞态（`hal/disp_hal.c:194`） |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | 旧版 C API（`hal/default/display_layer.c` 等）和部分 VDI 实现通过 `GetHalFuncs` 获取函数表 |
| 下游影响 | 通过 `HdfIoServiceBind(DISP_SERVICE_NAME)`（`"hdf_disp"`）向内核 HDF 显示驱动发送 `DISP_CMD_GET_PANELINFO`/`DISP_CMD_SET_POWERSTATUS`/`DISP_CMD_SET_BACKLIGHT`/`DISP_CMD_GET_POWERSTATUS`/`DISP_CMD_GET_BACKLIGHT` 命令 |
| 平级关联 | `hal/default/` 下的 `display_layer.c`/`display_gralloc.c`/`display_gfx.c` 提供旧版 C API 的默认实现 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `HalFuncs` — `hal/disp_hal.h:37`；`DispPara` — `hal/disp_hal.h:31`；`enum DispCmd` — `hal/disp_hal.h:23` |
| 核心方法 | `GetHalFuncs`（`hal/disp_hal.c:196`）；`DispCmdSend`（`:26`）；`GetInfo`（`:49`）；`SetPowerStatus`（`:172`）；`SetBacklight`（`:182`） |
