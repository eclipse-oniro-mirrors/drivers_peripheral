# 业务背景

## 应用定位

### 核心职责

本组件（`@ohos/drivers_peripheral_display`）是 OpenHarmony 显示 HDI 外设驱动，面向图形子系统的硬件显示能力问题，核心职责包括：

1. **硬件图层合成（Composer）**：管理显示设备的硬件图层，提供图层创建/销毁、图层属性设置（裁剪、Z 序、Alpha、混合类型、变换模式、合成类型等）、显示设备能力/模式查询、电源状态与背光控制、Vsync 回调、热插拔通知，以及将多图层合成为最终显示画面并提交（Commit）到硬件。入口由 `composer/hdi_service/src/display_composer_driver.cpp` 中的 `HDF_INIT(g_displaycomposerDriverEntry)` 注册，服务实现为 `DisplayComposerService`（`composer/hdi_service/include/display_composer_service.h:47`）。

2. **缓冲区管理（Buffer/Gralloc）**：管理显示图形内存的分配、释放、映射（Mmap/Unmap）、缓存刷新（FlushCache/InvalidateCache）、元数据读写、图像布局查询及 DMA-buf 句柄克隆。提供三个独立 HDI 服务：分配器 `AllocatorService`（`buffer/hdi_service/include/allocator_service.h:29`，实现 `V1_4::IAllocator`）、映射器 `MapperService`（`buffer/hdi_service/include/mapper_service.h:32`，实现 `V1_3::IMapper`）、元数据 `MetadataService`（`buffer/hdi_service/include/metadata_service.h`）。

3. **图形操作（GFX/VGU）**：`interfaces/include/display_gfx.h` 声明 2D 硬件加速（InitGfx/FillRect/Blit/Sync 等），`interfaces/include/display_vgu.h` 声明矢量图形单元（路径填充/描边、模糊滤镜等）；默认实现在 `hal/default/display_gfx.c`。

4. **显示 HAL 抽象**：`hal/disp_hal.c` 提供 `HalFuncs`（电源状态、背光、面板信息），通过 `HdfIoServiceBind("hdf_disp")` 向内核 HDF 显示驱动发送 ioctl 命令；`hal/default/` 与 `hal/default_standard/` 提供厂商参考实现。

处理对象：`BufferHandle`、`LayerInfo`、`DisplayCapability`、`DisplayModeInfo`、`IRect`、`GfxOpt` 等定义在 `interfaces/include/display_type.h` 中的数据结构。

### 职责边界（本组件不负责）

- **HDI IDL 接口定义**：由 `drivers/interface/display/` 维护（composer v1_0–v1_5、buffer v1_0–v1_4、graphic/common v1_0–v2_3），本仓仅是 IDL 的实现方，不修改 IDL 源文件。
- **proxy/stub 生成代码**：由 `hdi-gen` 工具从 IDL 自动生成，不在本仓源码树中，不手改。
- **厂商显示硬件驱动**：`hal/` 下的厂商特定显示驱动（如 DRM 适配、GBM 适配）由芯片厂商维护；本仓的 `composer/vdi_base/` 和 `buffer/vdi_base/` 提供默认 VDI 实现供参考，实际产品由厂商 VDI 库替换。
- **上层图形框架逻辑**：RenderService、Window Manager Service 等上层图形框架的业务逻辑（窗口管理、动画、应用渲染）不属于本组件。
- **GPU 驱动**：GPU 渲染由 GPU 驱动组件负责，本组件仅处理显示输出与硬件合成。
- **显示面板硬件初始化时序**：由 bootloader 和内核显示驱动负责，本组件在内核驱动初始化完成后通过 HDF 框架与之交互。

## 系统上下文

```plantuml
@startuml
skinparam componentStyle rectangle

actor "RenderService /\nGraphic Framework" as Upper
component "drivers/interface/display\n(IDL 接口定义)" as IDL
component "hdi-gen 生成\nproxy / stub" as Proxy

package "drivers/peripheral/display (本组件)" {
    component "Composer HDI Service\n(DisplayComposerService)" as CompSvc
    component "Buffer HDI Service\n(AllocatorService /\nMapperService /\nMetadataService)" as BufSvc
    component "VDI Base\n(DisplayComposerVdiImpl /\nDisplayBufferVdiImpl)" as VdiBase
    component "HAL\n(disp_hal.c HalFuncs)" as HAL
}

component "DeviceCacheManager\n(客户端缓冲区缓存)" as CacheMgr
component "HiCollie\n(超时看门狗)" as XCollie
component "DRM / GBM\n(Linux 显示驱动框架)" as DRM
component "内核 HDF 显示驱动\n(hdf_disp)" as Kernel

Upper --> IDL : IDL 定义调用接口
Upper --> Proxy : 通过 IPC 调用
Proxy --> CompSvc : IPC 分发
Proxy --> BufSvc : IPC 分发
CompSvc --> VdiBase : dlopen 加载 VDI SO
BufSvc --> VdiBase : dlopen 加载 VDI SO
CompSvc --> CacheMgr : 管理客户端缓冲区缓存
CompSvc --> XCollie : 注册超时定时器
VdiBase --> DRM : DRM ioctl / GBM 分配
HAL --> Kernel : HdfIoServiceBind("hdf_disp")
HAL --> Kernel : ioctl 命令(电源/背光/面板信息)

@enduml
```

## 核心输入

| 输入类型 | 来源 | 主要参数 / 触发时机 | 代码位置 |
|---|---|---|---|
| IPC 请求（Composer） | 上层 RenderService 通过 proxy 发送 | `devId`、`layerId`、`LayerInfo`、`BufferHandle`、`fence fd`、`IRect`、`DispPowerStatus` 等；由 `DisplayComposerDriverDispatch` 接收 | `composer/hdi_service/src/display_composer_driver.cpp:46` |
| IPC 请求（Buffer） | 上层图形框架通过 proxy 发送 | `AllocInfo`（width/height/usage/format）、`BufferHandle`、`VerifyAllocInfo` | `buffer/hdi_service/src/allocator_service.cpp:134`、`buffer/hdi_service/src/mapper_service.cpp:125` |
| 共享内存队列命令（SMQ） | 上层通过 `InitCmdRequest`/`CmdRequest` 发送批量图层操作 | `SharedMemQueue<int32_t>` 请求队列、`HdifdInfo` fd 列表、`inEleCnt` | `composer/hdi_service/src/display_composer_service.cpp:863` |
| 热插拔事件 | 内核 DRM netlink 通知 | `outputId`（显示输出 ID）、`connected`（bool） | `composer/vdi_base/src/hdi_netlink_monitor.cpp` → `HdiSession::DoHotPlugCallback` |
| VBlank 回调 | 内核 DRM VBlank 事件 | `sequence`（Vsync 序号）、`ns`（时间戳） | `composer/hdi_service/src/display_composer_service.cpp:424` (`OnVBlank`) |
| 配置开关 | `display_config.gni` 的 `declare_args()` | `drivers_peripheral_display_community`、`_vdi_default`、`_hicollie_enable`、`_bootstrap_hotplug`、`_feature_p7885` | `display_config.gni:14` |
| 系统参数 | `OHOS::system::SetParameter` | `bootevent.composer_host.ready`（服务就绪通知） | `composer/hdi_service/src/display_composer_service.cpp:85` |

## 核心输出

| 输出类型 | 接收方 | 业务作用 | 代码位置 |
|---|---|---|---|
| 合成提交结果（Commit） | 硬件显示控制器 | 将图层缓冲区合成并输出到显示屏，返回 release fence fd | `composer/hdi_service/src/display_composer_service.cpp`（`Commit` 经 `vdiAdapter_->Commit` 转发） |
| 热插拔回调通知 | 上层 RenderService | 通知显示设备连接/断开，触发上层重新枚举显示设备 | `composer/hdi_service/src/display_composer_service.cpp:363`（`OnHotPlug` → `hotPlugCb_->OnHotPlug`） |
| VBlank 回调通知 | 上层 RenderService | 通知 Vsync 到来，驱动上层渲染帧节奏 | `composer/hdi_service/src/display_composer_service.cpp:424`（`OnVBlank` → `remoteCb->OnVBlank`） |
| 缓冲区分配结果 | 上层图形框架 | 返回 `NativeBuffer`（封装 `BufferHandle`），供 GPU/CPU 写入像素数据 | `buffer/hdi_service/src/allocator_service.cpp:161` |
| 显示能力/模式信息 | 上层 RenderService | 返回 `DisplayCapability`、`DisplayModeInfo`、`HDRCapability` 等 | `composer/hdi_service/src/display_composer_service.cpp:467` |
| 电源/背光控制 | 内核 HDF 显示驱动 | 通过 `hal/disp_hal.c` 的 `DispCmdSend` 向内核发送 `DISP_CMD_SET_POWERSTATUS`/`DISP_CMD_SET_BACKLIGHT` | `hal/disp_hal.c:172` |
| Release Fence | 上层 RenderService | 返回每层的 release fence fd，用于同步硬件释放缓冲区 | `composer/hdi_service/src/display_composer_service.cpp:656` |
| 系统参数设置 | init 进程 / 其它服务 | `bootevent.composer_host.ready` = "true"，通知 composer host 启动完成 | `composer/hdi_service/src/display_composer_service.cpp:85` |
