# 术语表

## 显示合成器（Composer / display_composer）
OpenHarmony 显示驱动的硬件图层合成子域，负责将多个图层合成为最终显示画面并提交到硬件显示控制器。本仓中由 `composer/` 目录实现，HDI 服务为 `DisplayComposerService`（继承 `V1_6::IDisplayComposer`），HDF 驱动入口名 `display_composer`（`composer/hdi_service/src/display_composer_driver.cpp:135`）。与 Buffer（Gralloc）是两个独立的 HDI 服务，各有独立版本序列。Composer 版本 v1_0–v1_5 全部活跃参与构建。

## 图形内存分配器（Gralloc / Graphics Allocator）
显示模块的图形内存管理子域，负责 DMA-buf 内存的分配、释放、映射、缓存刷新等。本仓中由 `buffer/` 目录实现，C API 声明在 `interfaces/include/display_gralloc.h`（`GrallocFuncs` 函数表含 `AllocMem`/`FreeMem`/`Mmap`/`MmapCache`/`Unmap`/`FlushCache`/`FlushMCache`/`InvalidateCache`/`IsSupportedAlloc`/`MmapYUV`），新版 HDI 服务拆分为 `AllocatorService`（分配）、`MapperService`（映射/释放）、`MetadataService`（元数据）三个独立服务。区别于 Composer：Gralloc 不涉及图层合成，仅管理内存。

## 厂商设备接口（VDI / Vendor Device Interface）
HDI service 与厂商硬件实现之间的抽象接口层。本仓的 `composer/hdi_service/include/idisplay_composer_vdi.h` 定义 `IDisplayComposerVdi` 抽象类，`buffer/hdi_service/include/idisplay_buffer_vdi.h` 定义 `IDisplayBufferVdi` 抽象类。HDI service 通过 `dlopen` 加载厂商提供的 VDI 动态库（`libdisplay_composer_vdi_impl.z.so`、`libdisplay_buffer_vdi_impl.z.so`），通过 `dlsym` 获取 `CreateComposerVdi`/`DestroyComposerVdi` 或 `CreateDisplayBufferVdi`/`DestroyDisplayBufferVdi` 符号创建 VDI 实例。`display_config.gni` 中 `drivers_peripheral_display_vdi_default` 为 true 时优先加载 `_default` 后缀的默认 VDI 库（`composer/hdi_service/include/idisplay_composer_vdi.h:33`、`buffer/hdi_service/include/idisplay_buffer_vdi.h:30`）。默认 VDI 实现在 `composer/vdi_base/` 和 `buffer/vdi_base/`。

## 硬件驱动接口（HDI / Hardware Driver Interface）
OpenHarmony 驱动框架中跨进程的硬件驱动接口标准。上层 RenderService/Graphic Framework 通过 `hdi-gen` 工具从 `drivers/interface/display/` 中的 IDL 文件生成的 proxy 发起 IPC 调用，本仓实现服务端 stub。HDI 接口按版本演进，每个版本有独立的 IDL 目录和生成的 C++ 命名空间（如 `V1_0`、`V1_1`...`V1_6`）。

## 矢量图形单元（VGU / Vector Graphics Unit）
2D 矢量硬件加速接口，声明在 `interfaces/include/display_vgu.h`，支持路径填充/描边、模糊滤镜等矢量操作。区别于 GFX（`display_gfx.h`）的位图操作（Blit/FillRect）；VGU 面向矢量路径，GFX 面向光栅位图。VGU 自 OpenHarmony 3.0 引入。

## 直接渲染管理器（DRM / Direct Rendering Manager）
Linux 内核显示驱动框架，提供 KMS（Kernel Mode Setting）和 DMA-buf 管理。本仓的 `composer/vdi_base/` 中通过 `drm_device.cpp`、`drm_crtc.cpp`、`drm_plane.cpp`、`drm_connector.cpp`、`drm_encoder.cpp` 等封装 DRM ioctl 调用，实现硬件图层合成。`buffer/vdi_base/` 中通过 GBM（Generic Buffer Management）基于 DRM 进行缓冲区分配。

## 通用缓冲区管理（GBM / Generic Buffer Management）
基于 DRM 的用户态缓冲区分配框架。本仓 `buffer/vdi_base/include/hi_gbm.h` 定义 `gbm_device`/`gbm_bo` 结构体和 `HdiGbmCreateDevice`/`HdiGbmBoCreate`/`HdiGbmBoDestroy` 等 API，`gbm_bo_flags` 枚举定义缓冲区用途（`GBM_BO_USE_SCANOUT`、`GBM_BO_USE_RENDERING`、`GBM_BO_USE_LINEAR` 等）。`display_gralloc_gbm.cpp` 实现 GBM 的分配/释放逻辑。

## 热插拔（Hotplug）
显示设备连接/断开的事件检测机制。本仓通过 `composer/vdi_base/src/hdi_netlink_monitor.cpp` 监听内核 DRM netlink 事件，由 `HdiSession::DoHotPlugCallback` 分发到已注册的回调。HDI service 层 `DisplayComposerService::OnHotPlug`（`composer/hdi_service/src/display_composer_service.cpp:363`）转发到上层 `IHotPlugCallback`。`display_config.gni` 中 `drivers_peripheral_display_bootstrap_hotplug` 控制是否在服务启动时主动注册热插拔回调（`BootstrapDisplayDiscovery`，`display_composer_service.cpp:347`）。

## 社区版构建（Community）
裁剪版构建配置，由 `display_config.gni` 中 `drivers_peripheral_display_community = true` 激活，添加 `DISPLAY_COMMUNITY` 编译宏。Community 构建禁用 HiCollie（超时看门狗），裁剪部分功能。非 community 构建时 HiCollie 自动启用（`display_config.gni:35-38`）。

## 显示设备标识（devId / outputId）
显示设备的唯一标识，类型为 `uint32_t`，范围 0–4（`interfaces/include/display_layer.h` 注释说明）。由 HDI 实现层生成，通过热插拔回调传递给上层 RenderService。在 DRM 适配中对应 DRM connector ID。`HdiSession::mHdiDisplays` 以 `devId` 为键管理 `HdiDisplay` 实例（`composer/vdi_base/include/hdi_session.h:70`）。

## 图层标识（layerId）
图层的唯一标识，类型为 `uint32_t`，由 `CreateLayer` 返回。在 `HdiDisplay` 中管理图层列表，`HdiSession::CallLayerFunction` 通过 `devId` + `layerId` 定位图层（`composer/vdi_base/include/hdi_session.h:50`）。

## 缓冲区句柄（BufferHandle）
显示缓冲区的核心数据结构，定义在 `buffer_handle.h`（外部依赖），包含 fd（DMA-buf 文件描述符）、width、height、stride、format、usage、size 等字段。通过 `AllocatorService::AllocMem` 分配，通过 `NativeBuffer` 包装后传递。`IDisplayBufferVdi` 的所有方法以 `BufferHandle&` 为参数（`buffer/hdi_service/include/idisplay_buffer_vdi.h:51`）。

## 垂直消隐（VBlank / Vsync）
显示控制器的垂直消隐信号，标志着一帧显示结束、下一帧开始的时机。上层通过 `RegDisplayVBlankCallback` 注册回调，在 Vsync 到来时触发渲染。`DisplayComposerService::OnVBlank`（`composer/hdi_service/src/display_composer_service.cpp:424`）接收 `sequence`（Vsync 序号）和 `ns`（纳秒时间戳）参数。

## 显示能力（DisplayCapability）
描述显示设备硬件能力的结构体，定义在 `interfaces/include/display_type.h:449`，包含设备名称、接口类型（`InterfaceType`）、物理尺寸、支持图层数、虚拟显示数、写回支持、属性数及属性数组。通过 `GetDisplayCapability` 查询（`display_composer_service.cpp:467`）。

## 合成类型（CompositionType）
指示图层的合成方式，定义在 `interfaces/include/display_type.h:497`：`COMPOSITION_CLIENT`（CPU/GPU 合成）、`COMPOSITION_DEVICE`（硬件合成）、`COMPOSITION_POINTER`、`COMPOSITION_VIDEO`、`COMPOSITION_DEVICE_CLEAR`、`COMPOSITION_CLIENT_CLEAR`、`COMPOSITION_TUNNEL`。上层通过 `SetLayerCompositionType` 指定期望的合成方式。

## 像素格式（PixelFormat）
显示缓冲区的像素排列格式，定义在 `interfaces/include/display_type.h:130`，涵盖 CLUT（调色板）、RGB、BGR、YUV（interleaved/semi-planar/planar/packed）等格式。`LayerInfo.pixFormat`（`display_type.h:292`）和 `BufferHandle.format` 使用此枚举。

## 缓冲区用途（DisplayBufferUsage / HBM_USE_*）
位掩码枚举，定义在 `interfaces/include/display_type.h:87`，标识缓冲区的使用场景：`HBM_USE_CPU_READ`/`HBM_USE_CPU_WRITE`（CPU 访问）、`HBM_USE_MEM_DMA`（DMA-buf）、`HBM_USE_HW_RENDER`（GPU 写）、`HBM_USE_HW_TEXTURE`（GPU 纹理）、`HBM_USE_HW_COMPOSER`（硬件合成）、`HBM_USE_PROTECTED`（安全缓冲区）等。`AllocInfo.usage` 使用此枚举。

## 命令响应器（HdiDisplayCmdResponser）
Composer HDI service 的批量命令处理组件，通过 `SharedMemQueue<int32_t>` 接收上层批量图层操作请求，解析并执行后通过回复队列返回结果。版本化实现（`V1_1`/`V1_2`/`V1_3`/`V1_4`/`V1_5`/`V1_6::HdiDisplayCmdResponser`）。由 `DisplayComposerService::CreateResponser` 创建（`composer/hdi_service/src/display_composer_service.cpp:336`），支持并行显示的 per-device responser（`cmdResponserMap_`）。

## 设备缓存管理器（DeviceCacheManager）
管理客户端缓冲区缓存的组件，每个显示设备维护一个 `DeviceCache` 实例，每个图层维护一个 `LayerCache`。由 `DisplayComposerService::cacheMgr_` 持有（`composer/hdi_service/include/display_composer_service.h:147`）。`CreateLayer`/`DestroyLayer` 时同步增删 `LayerCache`，`SetClientBufferCacheCount` 设置缓存容量。热插拔时 `AddDeviceCache`/移除设备缓存（`display_composer_service.cpp:379`）。

## 显示会话（HdiSession）
Composer VDI 层的核心单例（`composer/vdi_base/include/hdi_session.h:32`），管理所有显示设备（`mHdiDisplays`）和设备接口（`mHdiDevices`），通过 `HdiNetLinkMonitor` 监听热插拔事件，通过模板方法 `CallDisplayFunction`/`CallLayerFunction` 将 VDI 调用分发到具体 `HdiDisplay`/`HdiLayer` 实例。
