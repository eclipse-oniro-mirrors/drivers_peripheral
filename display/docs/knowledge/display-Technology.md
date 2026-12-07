# 技术术语知识

display 模块核心技术框架和机制的知识定义，涵盖价值认知、原理、使用方式和代码关联。

## VDI 动态加载机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | HDI service 层需要在标准框架代码中对接不同芯片厂商的显示硬件实现，但又不能为每个厂商维护独立分支；切换厂商实现需要重新编译框架代码 |
| 技术目标 | 解耦 HDI service 与厂商实现，允许运行时通过动态库替换 VDI 实现；支持默认 VDI 库优先加载、厂商库回退的两级选择策略 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | HDI service 构造时通过 `dlopen` 加载 VDI 动态库（`.z.so`），通过 `dlsym` 按名称获取 VDI 创建/销毁函数和各操作函数指针。Composer 使用函数指针表 `DisplayComposerVdiAdapter`（结构体含 60+ 函数指针），Buffer 使用虚函数接口 `IDisplayBufferVdi`（`CreateDisplayBufferVdi`/`DestroyDisplayBufferVdi` 工厂函数创建实例）。库选择：`display_config.gni` 中 `drivers_peripheral_display_vdi_default` 为 true 时添加 `COMPOSER_VDI_DEFAULT_LIBRARY_ENABLE`/`BUFFER_VDI_DEFAULT_LIBRARY_ENABLE` 宏，代码中优先 `dlopen` 默认库（`libdisplay_composer_vdi_impl_default.z.so`），失败后回退厂商库（`libdisplay_composer_vdi_impl.z.so`） |
| 关键流程 | 构造函数 → `LoadVdiSo`（`dlopen` 默认库 → 失败则 `dlopen` 厂商库）→ Composer: `LoadVdiAdapter`（分 3 批 `dlsym` 填充 `vdiAdapter_`，每项 `CHECK_NULLPOINTER_RETURN_VALUE` 校验）→ Buffer: `LoadVdi`（`dlsym` 获取 `CreateDisplayBufferVdi`/`DestroyDisplayBufferVdi`，调用 `createVdi_()` 创建实例）→ IPC 调用通过 `vdiAdapter_->XXX` / `vdiImpl_->XXX` 转发 → 析构时 Composer: `delete vdiAdapter_` + `dlclose`；Buffer: `destroyVdi_(vdiImpl_)` + `dlclose` |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | 无独立公开 API；机制在 HDI service 构造/析构时内部触发。Composer: `DisplayComposerService::LoadVdiSo`（`composer/hdi_service/src/display_composer_service.cpp:312`）+ `LoadVdiAdapter`（`:107`）+ `LoadVdiFuncPart1/2/3`（`:155`/`:206`/`:257`）。Buffer: `AllocatorService::LoadVdi`（`buffer/hdi_service/src/allocator_service.cpp:75`）+ `MapperService::LoadVdi`（`buffer/hdi_service/src/mapper_service.cpp:70`）。VDI 库必须导出 C 符号 `CreateComposerVdi`/`DestroyComposerVdi`（`composer/hdi_service/include/idisplay_composer_vdi.h:85`）或 `CreateDisplayBufferVdi`/`DestroyDisplayBufferVdi`（`buffer/hdi_service/include/idisplay_buffer_vdi.h:173`） |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `DisplayComposerService` — `composer/hdi_service/include/display_composer_service.h:47`；`AllocatorService` — `buffer/hdi_service/include/allocator_service.h:29`；`DisplayComposerVdiImpl` — `composer/vdi_base/include/display_composer_vdi_impl.h:30`；`DisplayBufferVdiImpl` — `buffer/vdi_base/include/display_buffer_vdi_impl.h:29` |
| 核心成员 | `DisplayComposerService::libHandle_`（`void*`，dlopen 句柄）、`vdiAdapter_`（`DisplayComposerVdiAdapter*`，函数指针表）；`AllocatorService::libHandle_`/`vdiImpl_`/`createVdi_`/`destroyVdi_` |
| 核心方法 | `LoadVdiSo`（`display_composer_service.cpp:312`）；`LoadVdi`（`allocator_service.cpp:75`）；`ExitService`（`display_composer_service.cpp:94`）；`~AllocatorService`（`allocator_service.cpp:61`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | VDI 库必须与 HDI service 运行在同一进程（驱动宿主进程）；`dlopen` 使用 `RTLD_LAZY` 延迟符号解析；库文件名由编译宏硬编码（`DISPLAY_COMPOSER_VDI_LIBRARY` / `DISPLAY_BUFFER_VDI_LIBRARY`） |
| 并发约束 | `dlopen`/`dlclose` 在构造/析构时单线程执行；运行期 `vdiAdapter_` 函数指针只读；Buffer 侧析构需 `mutex_` 保护，确保 `destroyVdi_` 先于 `dlclose` |
| 安全约束 | VDI 库路径由编译时宏确定，不接受运行期注入；`dlerror` 返回的错误信息仅用于日志，不作为控制流依据 |

## 共享内存队列命令响应机制（SMQ / CmdRequest）

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 图层属性设置（Alpha/Region/Crop/Zorder/Buffer 等）是高频操作，每帧需设置多个图层的多个属性；逐条 IPC 调用开销过大，影响渲染帧率 |
| 技术目标 | 通过共享内存队列批量传输图层操作命令，减少 IPC 次数；支持多显示设备并行处理（per-devId responser） |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | 上层创建 `SharedMemQueue<int32_t>` 请求队列和回复队列 → `InitCmdRequest` 将请求队列传递给服务端 → `CmdRequest`/`DoCmdRequest` 触发服务端从队列读取命令 → `HdiDisplayCmdResponser` 解析命令并调用对应 VDI 函数 → 结果写入回复队列 → `GetCmdReply` 返回回复队列。版本化实现（`V1_1`/`V1_2`/.../`V1_6::HdiDisplayCmdResponser`），每个版本有独立的命令解析逻辑。并行显示场景下 `InitSMQInfo` 为每个 `devId` 创建独立的 responser 实例存入 `cmdResponserMap_` |
| 关键流程 | `InitCmdRequest(request)` → `cmdResponser_->InitCmdRequest(request)`；`InitSMQInfo(devId, request, reply)` → 查找或创建 per-devId responser → `InitCmdRequest` + `GetCmdReply`；`DoCmdRequest(devId, inEleCnt, inFds, outEleCnt, outFds)` → `GetResponser(devId)->CmdRequest(...)` |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `InitCmdRequest(const SharedMemQueue<int32_t>&)`、`CmdRequest(uint32_t inEleCnt, const vector<HdifdInfo>& inFds, uint32_t& outEleCnt, vector<HdifdInfo>& outFds)`、`GetCmdReply(SharedMemQueue<int32_t>&)` — 声明在 `V1_6::IDisplayComposer` 中；`InitSMQInfo(devId, request, reply)`、`DoCmdRequest(devId, ...)` — v1_3+ 新增。调用前提：上层已创建 `SharedMemQueue`；资源收尾：reply 队列由上层管理生命周期 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `HdiDisplayCmdResponser`（`V1_6` 版本）— 由 `V1_6::HdiDisplayCmdResponser::Create(vdiAdapter_, cacheMgr_)` 创建 |
| 核心成员 | `DisplayComposerService::cmdResponser_`（`shared_ptr<V1_6::HdiDisplayCmdResponser>`，默认 responser）；`cmdResponserMap_`（`unordered_map<uint32_t, shared_ptr<V1_6::HdiDisplayCmdResponser>>`，per-devId responser） |
| 核心方法 | `CreateResponser`（`display_composer_service.cpp:336`）；`InitCmdRequest`（`:863`）；`CmdRequest`（`:887`）；`GetCmdReply`（`:876`）；`InitSMQInfo`（`:899`）；`DoCmdRequest`（`:945`）；`GetResponser`（`:959`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | `SharedMemQueue` 的元素类型为 `int32_t`，fd 通过 `HdifdInfo`/`HdifdParcelable` 独立传递；responser 实例的创建依赖 `DeviceCacheManager::GetInstance()` 和 `vdiAdapter_` 非空 |
| 并发约束 | `cmdResponserMap_` 读写必须在 `g_respMapMutex`（`std::shared_mutex`）保护下：热插拔线程（`PrepareParallelResponser`）插入/删除条目，IPC 线程（`InitSMQInfo`/`GetResponser`）读写条目；读操作用 `shared_lock`，写操作用 `unique_lock` |
| 安全约束 | 非并行模式（`isSupportParallelPresenting_ == false`）下所有 `devId` 共用 `cmdResponser_`，不查 map |

## 热插拔检测机制（Hotplug / Netlink Monitor）

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 显示设备（如 HDMI、USB-C DP）可在运行时连接/断开，上层 RenderService 需要及时感知变化以重新枚举显示设备和调整渲染策略 |
| 技术目标 | 通过监听内核 DRM netlink 事件，在显示设备连接/断开时通知上层；支持服务启动时的 bootstrap 热插拔检测 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `HdiNetLinkMonitor` 监听内核 DRM subsystem 的 netlink 消息 → 收到设备变更事件后通知 `HdiSession` → `HdiSession::HandleHotplug(plugIn)` 处理设备增删 → `DoHotPlugCallback(devId, connect)` 遍历 `mHotPlugCallBacks` 调用回调 → `DisplayComposerVdiImpl::RegHotPlugCallback` 注册的静态回调 `OnHotPlug` 被调用 → `DisplayComposerService::OnHotPlug` 更新 `DeviceCacheManager`（连接时 `AddDeviceCache`）并转发到上层 `IHotPlugCallback` |
| 关键流程 | Bootstrap: `DisplayComposerService` 构造 → `BootstrapDisplayDiscovery`（`DISPLAY_COMSPOER_BOOTSTRAP_HOTPLUG` 宏控制）→ `vdiAdapter_->RegHotPlugCallback(OnHotPlug, this)`。运行期: netlink 事件 → `HdiSession::DoHotPlugCallback` → `OnHotPlug(outputId, connected, data)` → `cacheMgr->AddDeviceCache(outputId)`（连接时）→ `hotPlugCb_->OnHotPlug(outputId, connected)` → `PrepareParallelResponser(outputId, connected, compService)` |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `RegHotPlugCallback(const sptr<IHotPlugCallback>& cb)` — 上层注册热插拔回调。调用前提：`vdiAdapter_->RegHotPlugCallback` 非空；`drivers_peripheral_display_bootstrap_hotplug` 控制是否启动时自动注册。资源收尾：回调在 `cbMutex_` 保护下存储 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `HdiNetLinkMonitor` — `composer/vdi_base/include/hdi_netlink_monitor.h`；`HdiSession` — `composer/vdi_base/include/hdi_session.h:32` |
| 核心成员 | `HdiSession::mNetLinkMonitor`（`shared_ptr<HdiNetLinkMonitor>`）；`mHotPlugCallBacks`（`unordered_map<HotPlugCallback, void*>`）；`mHotPlugCbMutex`（`std::mutex`，保护 callbacks map） |
| 核心方法 | `BootstrapDisplayDiscovery`（`display_composer_service.cpp:347`）；`OnHotPlug`（`:363`）；`PrepareParallelResponser`（`:396`）；`HdiSession::RegHotPlugCallback`（`hdi_session.h:64`）；`DoHotPlugCallback`（`:65`）；`HandleHotplug`（`:66`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | Bootstrap 热插拔注册由 `DISPLAY_COMSPOER_BOOTSTRAP_HOTPLUG` 宏控制（`drivers_peripheral_display_bootstrap_hotplug` 开关）；netlink 监听依赖内核 DRM subsystem 支持 |
| 并发约束 | `mHotPlugCallBacks` 必须在 `mHotPlugCbMutex` 保护下访问：注册线程的 `emplace` 可能触发 `unordered_map` rehash，导致 netlink 线程迭代器失效（UAF）；`OnHotPlug` 中通过 `cbMutex_` 保护 `hotPlugCb_` 的读取 |
| 安全约束 | 热插拔回调在 netlink 线程触发，上层回调实现需注意线程安全；`OnHotPlug` 中 `data` 为 `DisplayComposerService*` 指针，需校验非空 |

## DRM 硬件合成机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 需要将多个图层（应用 UI、视频、光标等）合成为最终显示画面，CPU/GPU 合成开销大且延迟高；需利用显示控制器的硬件图层（plane）实现零拷贝合成 |
| 技术目标 | 通过 DRM/KMS 的 atomic commit 将多个图层的缓冲区直接绑定到硬件 plane，由显示控制器硬件合成并输出；支持 Vsync 同步和 release fence |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `HdiDeviceInterface::DiscoveryDevice`（静态）发现 DRM 设备 → `drm_device.cpp` 初始化 DRM（打开 `/dev/dri/cardX`）→ `drm_connector.cpp` 枚举连接器 → `drm_encoder.cpp` 绑定编码器 → `drm_crtc.cpp` 绑定 CRTC → `drm_plane.cpp` 枚举硬件 plane → `HdiDisplay` 绑定 connector+crtc+plane → `HdiLayer` 对应一个 plane → `Commit` 时通过 DRM atomic commit 提交所有 plane 的 framebuffer 和属性 → 硬件合成输出 |
| 关键流程 | 设备发现: `HdiDeviceInterface::DiscoveryDevice` → `DiscoveryDisplay` → 创建 `HdiDisplay`。合成提交: `DisplayComposerVdiImpl::Commit(devId, fence)` → `HdiSession::CallDisplayFunction(devId, &HdiDisplay::Commit, fence)` → `HdiDisplay::Commit` 构造 atomic commit 请求 → `drmModeAtomicCommit` ioctl → 返回 out fence |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `Commit(uint32_t devId, int32_t& fence)` — 提交合成。`PrepareDisplayLayers(uint32_t devId, bool& needFlushFb)` — 预处理图层，决定是否需要客户端刷新帧缓冲。`SetLayerBuffer(devId, layerId, BufferHandle, fence)` — 设置图层缓冲区和 acquire fence。调用前提：已 `CreateLayer` 并设置图层属性；资源收尾：返回的 out fence 需上层同步等待 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `HdiDisplay` — `composer/vdi_base/include/hdi_display.h`；`HdiLayer` — `composer/vdi_base/include/hdi_layer.h`；`HdiDrmComposition` — `composer/vdi_base/include/hdi_drm_composition.h`；`HdiGfxComposition` — `composer/vdi_base/include/hdi_gfx_composition.h`；`HdiComposer` — `composer/vdi_base/include/hdi_composer.h` |
| 核心成员 | DRM 对象: `drm_device.cpp`/`drm_crtc.cpp`/`drm_plane.cpp`/`drm_connector.cpp`/`drm_encoder.cpp`/`drm_display.cpp`；`HdiSession::mHdiDisplays`（设备 map）、`mHdiDevices`（设备接口列表） |
| 核心方法 | `DisplayComposerVdiImpl::Commit`（`composer/vdi_base/include/display_composer_vdi_impl.h:57`）；`HdiSession::CallDisplayFunction`（`hdi_session.h:38`）；`HdiDeviceInterface::DiscoveryDevice`（`hdi_device_interface.h:28`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | 硬件 plane 数量有限（由 DRM 驱动决定），超过 plane 数量的图层需回退到 GPU/CPU 合成；DRM atomic commit 需内核 DRM 驱动支持 atomic modesetting |
| 并发约束 | DRM ioctl 由内核串行化；`HdiSession::CallDisplayFunction` 按 `devId` 查找 `mHdiDisplays`，非线程安全的查找需调用方保证不在热插拔时并发 |
| 安全约束 | `BufferHandle` 的 fd 需为有效的 DMA-buf fd；`acquire fence` 需为有效的 sync file fd 或 -1 |

## GBM 缓冲区分配机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 显示缓冲区需要通过 DMA-buf 分配以支持硬件直接访问（GPU/显示控制器/相机/编解码器），但 DMA-buf 分配接口复杂且厂商差异大 |
| 技术目标 | 通过 GBM（Generic Buffer Management）框架统一封装 DMA-buf 分配，将 `AllocInfo`（width/height/usage/format）映射为 GBM 创建参数，返回含 fd 的 `BufferHandle` |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `DisplayBufferVdiImpl::AllocMem(info, handle)` → 将 `AllocInfo` 转换为 GBM 参数 → `HdiGbmCreateDevice(drmFd)` 创建 GBM 设备 → `HdiGbmBoCreate(gbm, width, height, format, usage)` 创建缓冲区对象 → 从 `gbm_bo` 获取 stride/size/fd → 构造 `BufferHandle` 返回。usage 映射：`HBM_USE_MEM_DMA` → `GBM_BO_USE_SCANOUT`/`GBM_BO_USE_RENDERING` 等。`FreeMem` 调用 `HdiGbmBoDestroy` 释放 |
| 关键流程 | 分配: `AllocatorService::AllocMem` → `vdiImpl_->AllocMem` → `DisplayBufferVdiImpl::AllocMem` → `hi_gbm.cpp`/`display_gralloc_gbm.cpp` → GBM API。映射: `MapperService::Mmap` → `vdiImpl_->Mmap` → `DisplayBufferVdiImpl::Mmap` → `mmap(buffer->fd)` |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `AllocMem(const AllocInfo& info, BufferHandle*& handle)` — 分配。`FreeMem(const BufferHandle& handle)` — 释放。`Mmap(const BufferHandle& handle)` — 映射到进程地址空间。`FlushCache(const BufferHandle& handle)` — 刷新缓存到内存。`InvalidateCache(const BufferHandle& handle)` — 使缓存失效从内存更新。调用前提：`AllocInfo` 的 format 在 `PixelFormat` 枚举范围内；资源收尾：`FreeMem` 必须在 `BufferHandle` 不再被任何进程引用时调用 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `DisplayBufferVdiImpl` — `buffer/vdi_base/include/display_buffer_vdi_impl.h:29`；GBM 类型: `gbm_device`/`gbm_bo` — `buffer/vdi_base/include/hi_gbm.h:23` |
| 核心成员 | `DisplayBufferVdiImpl` 持有 GBM 设备（通过 `HdiGbmCreateDevice` 创建）；`gbm_bo_flags` 枚举定义缓冲区用途标志（`hi_gbm.h:26`） |
| 核心方法 | `DisplayBufferVdiImpl::AllocMem`（`buffer/vdi_base/src/display_buffer_vdi_impl.cpp`）；`DisplayBufferVdiImpl::FreeMem`；`DisplayBufferVdiImpl::Mmap`；`HdiGbmCreateDevice`/`HdiGbmBoCreate`/`HdiGbmBoDestroy`（`buffer/vdi_base/include/hi_gbm.h:87`）；`display_gralloc_gbm.cpp` 实现 |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | GBM 需要打开 DRM 设备 fd（`/dev/dri/cardX`）；分配的缓冲区 fd 为 DMA-buf，跨进程传递通过 fd 传递机制；stride 和 size 由 GBM/DRM 驱动决定，调用方不可假设 |
| 并发约束 | GBM 分配/释放本身不是线程安全的，VDI 实现需内部加锁；`NativeBuffer` 引用计数确保释放安全 |
| 安全约束 | `BufferHandle` 的 fd 可能被多个进程持有（通过 IPC 传递），`FreeMem` 仅在最后一个引用释放时触发（通过 `NativeBuffer` 析构回调 lambda）；`WriteAllocPidToDma` 将分配方 PID 写入 DMA-buf 名称用于追踪 |

## HiCollie 超时监控机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | HDI IPC 调用可能因 VDI 实现缺陷、硬件死锁或资源争用而长时间阻塞，导致上层 RenderService 卡帧甚至系统假死 |
| 技术目标 | 为每次 Composer IPC 请求设置超时定时器，超时后记录日志但不中断（NOOP），便于事后定位阻塞点；仅在非 community 构建中启用 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `display_config.gni:35` 中 `if (!drivers_peripheral_display_community)` 自动将 `drivers_peripheral_display_hicollie_enable` 设为 true 并添加 `DISPLAY_HICOLLIE_ENABLE` 宏 → `display_composer_driver.cpp` 条件编译 `#include "xcollie/xcollie.h"` → `DisplayComposerDriverDispatch` 中每次 IPC 请求前 `XCollie::GetInstance().SetTimer("HDI::Display::Composer::SendRequest", HICOLLIE_TIMEOUT, &CmdTimeOut, &cmdId, XCOLLIE_FLAG_LOG | XCOLLIE_FLAG_NOOP)` → 请求完成后 `CancelTimer(id)` |
| 关键流程 | IPC 进入 dispatch → 设置 8 秒定时器（`HICOLLIE_TIMEOUT = 8`）→ `stub->SendRequest` 执行实际 HDI 调用 → 取消定时器 → 返回结果。超时场景：`SendRequest` 超过 8 秒未返回 → `CmdTimeOut` 回调记录 `cmdid:timeout` 日志（NOOP，不中断调用） |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | 无独立 API；机制在 `DisplayComposerDriverDispatch` 内部自动触发。开启条件：非 community 构建自动启用（`display_config.gni:35`）；关闭条件：community 构建或手动设 `drivers_peripheral_display_hicollie_enable = false`（但非 community 会强制覆盖为 true） |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `OHOS::HiviewDFX::XCollie`（外部 `hicollie` 组件） |
| 核心成员 | `HICOLLIE_TIMEOUT`（`8`，秒）— `display_composer_driver.cpp:30` |
| 核心方法 | `DisplayComposerDriverDispatch`（`display_composer_driver.cpp:46`）；`CmdTimeOut`（`:32`）；`SetTimer`（`:75`）；`CancelTimer`（`:80`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | 超时定时器使用 `XCOLLIE_FLAG_NOOP`，仅记录日志不中断调用；`HICOLLIE_TIMEOUT` 固定为 8 秒，不可运行期调整 |
| 并发约束 | `SetTimer`/`CancelTimer` 在每次 IPC dispatch 中成对调用，由 `g_rwLock` 读锁保护；多线程并发 dispatch 各自维护独立的 timer id |
| 安全约束 | `CmdTimeOut` 回调中 `cmdid` 为 `static_cast<uint32_t*>(data)`，需确保 `data` 有效；community 构建中不得引入 `hicollie` 依赖（会导致链接失败） |

## 客户端缓冲区缓存管理机制（DeviceCacheManager）

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 上层 RenderService 每帧需要为每个图层设置缓冲区，频繁分配/释放 `BufferHandle` 开销大；且 IPC 传递 `BufferHandle` 需要序列化 fd 等资源 |
| 技术目标 | 为每个显示设备和图层维护客户端缓冲区缓存，减少重复分配和 IPC 传递；热插拔时自动增删设备缓存 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `DeviceCacheManager::GetInstance()` 单例 → 每个 `devId` 对应一个 `DeviceCache` → 每个 `layerId` 对应一个 `LayerCache`。`CreateLayer` 成功后 `AddLayerCache(layerId, cacheCount)` 创建图层缓存并设置容量 → `DestroyLayer` 时 `RemoveLayerCache(layerId)` 移除 → `SetClientBufferCacheCount(devId, count)` 设置设备级缓存容量 → 热插拔连接时 `AddDeviceCache(outputId)` 添加设备缓存，断开时移除 |
| 关键流程 | 创建: `DisplayComposerService::CreateLayer` → `vdiAdapter_->CreateLayer`（VDI 创建图层）→ `cacheMgr_->DeviceCacheInstance(devId)` → `devCache->AddLayerCache(layerId, cacheCount)`。销毁: `DestroyLayer` → `vdiAdapter_->DestroyLayer` → `devCache->RemoveLayerCache(layerId)`。热插拔: `OnHotPlug` → `connected` 时 `cacheMgr->AddDeviceCache(outputId)` |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `SetClientBufferCacheCount(uint32_t devId, uint32_t count)` — 设置客户端缓冲区缓存容量。调用前提：`devId` 对应的 `DeviceCache` 已存在（设备已连接）；`CreateLayer` 已成功。资源收尾：`DestroyLayer`/热插拔断开自动清理 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `DeviceCacheManager`（外部 `cache_manager` 组件）、`DeviceCache`、`LayerCache` |
| 核心成员 | `DisplayComposerService::cacheMgr_`（`shared_ptr<DeviceCacheManager>`，`display_composer_service.h:147`） |
| 核心方法 | `CreateResponser`（`display_composer_service.cpp:336`，`DeviceCacheManager::GetInstance`）；`SetClientBufferCacheCount`（`:453`）；`CreateLayer`（`:724`，`AddLayerCache`）；`DestroyLayer`（`:746`，`RemoveLayerCache`）；`OnHotPlug`（`:363`，`AddDeviceCache`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | `DeviceCacheManager` 为单例（`GetInstance`），进程内共享；`DeviceCache` 和 `LayerCache` 的生命周期由 `DisplayComposerService` 管理 |
| 并发约束 | `cacheMgr_->GetCacheMgrMutex()`（`std::mutex`）保护所有设备缓存操作：`SetClientBufferCacheCount`、`AddLayerCache`、`RemoveLayerCache`、`AddDeviceCache` 均在持锁状态下操作 |
| 安全约束 | `DeviceCacheInstance(devId)` 返回的 `DeviceCache*` 需校验非空；热插拔断开时设备缓存的清理与正在进行的 IPC 操作可能竞态，需通过 `GetCacheMgrMutex` 序列化 |
