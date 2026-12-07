# 架构设计及约束

## 架构设计

### 设计原则

| 原则 | 描述 | 理由 |
|---|---|---|
| HDI 服务与 VDI 实现解耦 | `DisplayComposerService`/`AllocatorService`/`MapperService` 通过 `dlopen`/`dlsym` 动态加载厂商 VDI 库（`libdisplay_composer_vdi_impl.z.so`、`libdisplay_buffer_vdi_impl.z.so`），HDI 服务层不直接包含硬件逻辑 | 允许厂商在不修改 HDI service 代码的情况下替换 VDI 实现；`display_config.gni:28` 中 `drivers_peripheral_display_vdi_default` 开关控制是否优先加载默认 VDI 库 |
| Composer 与 Buffer 独立服务 | 两个 HDI 服务有各自的服务入口（`display_composer_driver.cpp`、`allocator_driver.cpp`/`mapper_driver.cpp`）、版本序列和 VDI 接口 | 图层合成与内存分配的生命周期、并发模型、调用频率差异大；独立部署避免相互阻塞；版本演进独立（composer v1_0–v1_5、buffer v1_0–v1_4 全部活跃） |
| 批量命令通过共享内存队列（SMQ）传输 | 图层属性设置等高频操作不逐条 IPC，而是通过 `SharedMemQueue<int32_t>` 批量传输，由 `HdiDisplayCmdResponser` 统一解析执行 | 减少 IPC 开销，提升渲染帧率；入口 `InitCmdRequest`/`CmdRequest`/`GetCmdReply`（`display_composer_service.cpp:863`） |
| HAL 层仅做硬件抽象 | `hal/` 目录不承载框架业务逻辑，仅封装对内核 HDF 显示驱动的 ioctl 调用 | 厂商 HAL 适配与框架代码隔离，降低耦合；AGENTS.md 明确禁止在 `hal/` 中写框架业务逻辑 |
| 特性开关驱动条件编译 | 5 个 `declare_args()` 开关通过 `display_defines` 宏列表控制条件编译 | community/vdi_default/hicollie/bootstrap_hotplug/p7885 五种构建变体覆盖社区版、默认 VDI、超时看门狗、热插拔检测、特定硬件平台等场景 |

### 逻辑架构

```plantuml
@startuml
skinparam componentStyle rectangle

package "上层（RenderService / Graphic Framework）" {
    [proxy (hdi-gen 生成)]
}

package "HDI Service 层" {
    package "Composer HDI Service" {
        [DisplayComposerService\n(V1_6::IDisplayComposer)] as CompSvc
        [DisplayComposerDriver\n(HDF_INIT 入口)] as CompDrv
    }
    package "Buffer HDI Service" {
        [AllocatorService\n(V1_4::IAllocator)] as AllocSvc
        [MapperService\n(V1_3::IMapper)] as MapSvc
        [MetadataService] as MetaSvc
    }
}

package "VDI Base 层（默认实现）" {
    package "composer/vdi_base" {
        [DisplayComposerVdiImpl] as CompVdi
        [HdiSession] as Session
        [HdiDisplay] as Display
        [HdiLayer] as Layer
        [HdiNetLinkMonitor] as Netlink
        [DRM 对象\n(drm_device/drm_crtc/\ndrm_plane/drm_connector)] as DRM
    }
    package "buffer/vdi_base" {
        [DisplayBufferVdiImpl] as BufVdi
        [hi_gbm / display_gralloc_gbm] as GBM
    }
}

package "HAL 层" {
    [disp_hal.c\n(HalFuncs)] as HalFuncs
    [hal/default/\ndisplay_layer.c\ndisplay_gralloc.c\ndisplay_gfx.c] as HalDefault
}

package "内核 / 硬件" {
    [内核 HDF 显示驱动\n(hdf_disp)] as Kernel
    [DRM / GBM 驱动] as DrmDriver
}

[proxy (hdi-gen 生成)] --> CompSvc : IPC
[proxy (hdi-gen 生成)] --> AllocSvc : IPC
[proxy (hdi-gen 生成)] --> MapSvc : IPC
[proxy (hdi-gen 生成)] --> MetaSvc : IPC

CompDrv --> CompSvc : Bind + Dispatch
CompSvc --> CompVdi : dlopen + dlsym\n(vdiAdapter_)
CompSvc --> [DeviceCacheManager] : 缓存管理
AllocSvc --> BufVdi : dlopen + dlsym
MapSvc --> BufVdi : dlopen + dlsym

CompVdi --> Session : 转发调用
Session --> Display : CallDisplayFunction
Session --> Layer : CallLayerFunction
Session --> Netlink : 热插拔监听
Display --> DRM : DRM ioctl
DRM --> DrmDriver

BufVdi --> GBM : GBM 分配/映射
GBM --> DrmDriver

HalFuncs --> Kernel : HdfIoServiceBind
HalDefault --> Kernel : HDF ioctl

@enduml
```

**各层职责与核心类**：

| 层 | 职责 | 核心类 / 文件 | 上下游 |
|---|---|---|---|
| HDI Service 层 | 接收上层 IPC 请求，参数校验，转发到 VDI；管理回调注册；管理客户端缓冲区缓存 | `DisplayComposerService`（`composer/hdi_service/include/display_composer_service.h:47`）、`AllocatorService`（`buffer/hdi_service/include/allocator_service.h:29`）、`MapperService`（`buffer/hdi_service/include/mapper_service.h:32`） | 上游 proxy；下游 VDI |
| VDI Base 层 | 默认 VDI 实现，通过 DRM/GBM 对接 Linux 显示驱动框架 | `DisplayComposerVdiImpl`（`composer/vdi_base/include/display_composer_vdi_impl.h:30`）、`DisplayBufferVdiImpl`（`buffer/vdi_base/include/display_buffer_vdi_impl.h:29`）、`HdiSession`（`composer/vdi_base/include/hdi_session.h:32`） | 上游 HDI Service；下游 DRM/GBM |
| HAL 层 | 厂商硬件抽象，封装电源/背光/面板信息查询 | `HalFuncs`（`hal/disp_hal.h:37`）、`hal/default/display_layer.c`、`hal/default/display_gralloc.c`、`hal/default/display_gfx.c` | 上游 VDI/旧版 C API；下游内核 HDF 驱动 |

### 非功能设计

| 场景类别 | 方案设计 |
|---|---|
| 可靠性 — HiCollie 超时看门狗 | 非 community 构建时 `drivers_peripheral_display_hicollie_enable` 自动为 true（`display_config.gni:35`），在 `DisplayComposerDriverDispatch` 中对每次 IPC 请求设置 8 秒超时定时器（`HICOLLIE_TIMEOUT`），超时触发 `CmdTimeOut` 日志（`composer/hdi_service/src/display_composer_driver.cpp:30`） |
| 并发 — Composer 读写锁保护服务生命周期 | `g_rwLock`（`pthread_rwlock_t`）保护 dispatch 与 release 之间的并发；release 时置 `g_stop = true` 阻止新请求（`display_composer_driver.cpp:43`） |
| 并发 — cmdResponserMap 共享互斥 | `g_respMapMutex`（`std::shared_mutex`）保护并行显示的 `cmdResponserMap_`，热插拔线程插入/删除与 `InitSMQInfo`/`GetResponser` 读/写并发访问（`display_composer_service.cpp:44`） |
| 并发 — 热插拔回调互斥 | `mHotPlugCbMutex`（`std::mutex`）保护 `HdiSession::mHotPlugCallBacks`，防止注册线程 `emplace` 触发 rehash 导致 netlink 线程迭代器失效（UAF）（`composer/vdi_base/include/hdi_session.h:76`） |
| 并发 — HAL 函数表惰性初始化 | `g_halFuncsMutex`（`pthread_mutex_t`）序列化 `GetHalFuncs` 的惰性初始化，修复并发首次调用的 DCL 竞态（`hal/disp_hal.c:194`） |
| 资源安全 — VDI 库生命周期管理 | `DisplayComposerService` 析构时 `dlclose` VDI 库句柄并 `delete vdiAdapter_`（`display_composer_service.cpp:88`）；`AllocatorService`/`MapperService` 析构时调用 `destroyVdi_` 释放 VDI 实例再 `dlclose`（`allocator_service.cpp:61`） |
| 性能 — 批量命令共享内存队列 | 高频图层操作通过 `SharedMemQueue<int32_t>` 批量传输，避免逐条 IPC；由 `HdiDisplayCmdResponser` 统一解析（`display_composer_service.cpp:336`） |
| 性能 — DMA-buf 进程标识 | `AllocatorService::WriteAllocPidToDma` 通过 `ioctl(fd, DMA_BUF_SET_NAME_A, pidStr)` 将调用方 PID 写入 DMA-buf 名称，便于内存追踪（`allocator_service.cpp:117`） |
| 性能 — NativeBuffer 引用计数释放 | `NativeBuffer::SetBufferHandle` 注册 lambda 析构回调，引用计数归零时自动调用 `FreeMemVdi`（`allocator_service.cpp:168`） |

## 架构约束

- **HDI service 是 IDL 的实现方，不得修改 IDL 源文件**
  - **what**：接口定义在 `drivers/interface/display/`（composer v1_0–v1_5、buffer v1_0–v1_4、graphic/common v1_0–v2_3），本仓实现服务端 stub；IDL 变更需走 HDI 接口评审
  - **why**：IDL 是跨进程 ABI 契约，直接修改会破坏 proxy/stub 兼容性，导致上层 RenderService/Graphic Framework 调用失败

- **Composer 和 Buffer 是两个独立的 HDI 服务，不得合并**
  - **what**：各有独立 HDF 驱动入口（`HDF_INIT(g_displaycomposerDriverEntry)` 与 `allocator_driver.cpp`/`mapper_driver.cpp` 中的注册）、独立 VDI 库、独立版本序列
  - **why**：合并会引入不必要的服务间耦合，且版本演进节奏不同；独立部署允许各自治理并发和资源生命周期

- **VDI 库通过 dlopen 动态加载，HDI service 不得硬编码硬件逻辑**
  - **what**：`DisplayComposerService::LoadVdiSo`（`display_composer_service.cpp:312`）和 `AllocatorService::LoadVdi`（`allocator_service.cpp:75`）通过 `dlopen`/`dlsym` 加载 VDI 库；`drivers_peripheral_display_vdi_default` 为 true 时优先加载 `_default` 后缀的默认 VDI 库
  - **why**：厂商 VDI 实现可在不修改 HDI service 代码的情况下替换；硬编码硬件逻辑会丧失厂商适配灵活性

- **所有版本（composer v1_0–v1_5、buffer v1_0–v1_4）全部活跃参与构建**
  - **what**：与音频 v1_0、编解码 v4_0 不同，显示所有历史版本同时参与构建
  - **why**：修改旧版本需注意向后兼容，跨版本交互必须通过版本化库显式选择；遗漏版本同步会导致部分产品构建失败

- **HiCollie 在非 community 构建中自动启用**
  - **what**：`display_config.gni:35` 中 `if (!drivers_peripheral_display_community)` 会将 `drivers_peripheral_display_hicollie_enable` 强制设为 true 并添加 `DISPLAY_HICOLLIE_ENABLE` 宏
  - **why**：community 构建为裁剪版，不包含 HiCollie 依赖；在 community 构建中手动启用 HiCollie 会导致链接失败

- **特性开关变更必须同步 `display_config.gni` 的 `display_defines` 与 `bundle.json` 的 features 列表**
  - **what**：`display_config.gni` 中的开关同时影响 `display_defines` 宏列表和 `bundle.json` 中的 features 声明
  - **why**：`display_defines` 控制条件编译宏（如 `COMPOSER_VDI_DEFAULT_LIBRARY_ENABLE`、`BUFFER_VDI_DEFAULT_LIBRARY_ENABLE`、`DISPLAY_HICOLLIE_ENABLE`），遗漏同步会导致编译宏不一致或构建配置不匹配

- **HAL 层不得承载框架业务逻辑**
  - **what**：`hal/disp_hal.c` 仅封装 `HdfIoServiceBind` + ioctl 调用；`hal/default/` 下的 `display_layer.c`/`display_gralloc.c`/`display_gfx.c` 仅做硬件抽象
  - **why**：HAL 是厂商适配层，混入框架逻辑会导致厂商适配困难且难以独立测试
