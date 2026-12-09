# display API实体知识

按API组组织，每组一张五维表：**接口定义、语义与场景、规格与约束、知识关联、代码与符号**。路径相对仓根；涉及的运行机制细节见兄弟目录 docs/knowledge/（本仓暂无，机制/术语以本目录与 `AGENTS.md` 为准），本页聚焦"对外契约"。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09 | 代码路径均相对仓根解析
> API分组与总览见 [api-inventory.md](api-inventory.md)；只摘录本模块**对外承诺**的方法，内部辅助函数不入本页。

## 公共数据类型与错误码（display_type.h）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/include/display_type.h`（`hdi_gralloc_client`，暴露于 `gralloc_client_public_config`） |
| 关键方法 | 无函数，为纯类型头；定义全部 display 头文件共享的枚举与结构体 |
| 数据类型 | 错误码 `DispErrCode`（`DISPLAY_SUCCESS=0`、`DISPLAY_FAILURE=-1`、`DISPLAY_FD_ERR=-2`、`DISPLAY_PARAM_ERR=-3`、`DISPLAY_NULL_PTR=-4`、`DISPLAY_NOT_SUPPORT=-5`、`DISPLAY_NOMEM=-6`、`DISPLAY_SYS_BUSY=-7`、`DISPLAY_NOT_PERM=-8`）；`PixelFormat`（`PIXEL_FMT_RGB_565` 起，含 YUV/CLUT 系列，`PIXEL_FMT_BUTT`）；`LayerType`、`DisplayBufferUsage`（`HBM_USE_*` 位掩码，含 `HBM_USE_VENDOR_PRI0~19`）、`BlendType`、`RopType`、`TransformType`、`CompositionType`、`DispPowerStatus`、`ColorGamut`、`ColorDataSpace`、`HDRFormat`、`HDRMetadataKey`；结构体 `DisplayInfo`、`LayerInfo`、`LayerAlpha`、`LayerBuffer`、`IRect`、`ISurface`、`GfxOpt`、`AllocInfo`、`VerifyAllocInfo`、`DisplayCapability`、`DisplayModeInfo`、`HDRCapability`、`HDRMetaData`、`PresentTimestamp`、`ExtDataHandle`、`YUVDescInfo` |
| 获取方式 | `#include "display_type.h"`；该头又 `#include "buffer_handle.h"`（`BufferHandle` 由 `graphic_surface:buffer_handle` 提供，本仓亦镜像于 `buffer/vdi_base/include/buffer_handle.h`） |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 为所有 display HAL/VDI/HDI 头文件提供共享数据契约；错误码统一以负值表示失败，0 表示成功 |
| 典型调用流程 | 不直接调用，被其余 display 头文件间接依赖 |
| 前置条件 | 无 |
| 后置状态 | 无 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无 |
| 错误码 | `DispErrCode` 是本模块全部 C API 的返回值域；注意 `DISPLAY_NOT_SUPPORT=-5` 用于能力不支持，与 `DISPLAY_FAILURE=-1`（通用失败）区分 |
| 线程与并发 | 无（纯类型定义） |
| 容量与配额 | 无 |
| 稳定性等级 | 自由演进；详见 [api-conventions.md](api-conventions.md) |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `buffer_handle.h`（`graphic_surface:buffer_handle`） |
| 下游影响 | 所有 display C/VDI/HDI 接口的类型基础 |
| 平级关联 | `composer/hdi_service/include/` 与 `buffer/hdi_service/include/` 中的 VDI 类型多由跨仓 IDL（`drivers/interface/display/`）生成，本头为 lite HAL 路径的类型源 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/include/display_type.h` |
| 实现入口 | 无（声明型） |
| IPC接口码/协议 | 无 |
| 测试参考 | `test/unittest/lite/display_test.c`、`test/unittest/lite/hdi_display_test.cpp`（lite 路径使用） |

## Gralloc 内存管理（display_gralloc.h）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/include/display_gralloc.h`（`hdi_gralloc_client`） |
| 关键方法 | `int32_t GrallocInitialize(GrallocFuncs **funcs)` — 初始化内存模块并取得函数表；`int32_t GrallocUninitialize(GrallocFuncs *funcs)` — 反初始化释放函数表；函数指针表 `GrallocFuncs` 含 `AllocMem(const AllocInfo* info, BufferHandle** handle)`、`FreeMem(BufferHandle *handle)`、`Mmap(BufferHandle*)->void*`、`MmapCache(BufferHandle*)->void*`、`Unmap(BufferHandle*)->int32_t`、`FlushCache(BufferHandle*)->int32_t`、`FlushMCache(BufferHandle*)->int32_t`、`InvalidateCache(BufferHandle*)->int32_t`、`IsSupportedAlloc(uint32_t num, const VerifyAllocInfo*, bool*)->int32_t`、`MmapYUV(BufferHandle*, YUVDescInfo*)->void*`（since 3.2） |
| 数据类型 | `GrallocFuncs`（函数指针结构体）、`AllocInfo`、`VerifyAllocInfo`、`BufferHandle`、`YUVDescInfo`（均定义于 `display_type.h` / `buffer_handle.h`） |
| 获取方式 | 调用 `GrallocInitialize` 取得 `GrallocFuncs*`，通过函数指针调用；用毕调用 `GrallocUninitialize` |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 提供 GUI 用的图形内存分配/释放/映射/缓存维护；`AllocMem` 返回 0 表示成功并写出 `handle`，`Mmap` 返回有效地址或 `NULL`，`FreeMem` 无返回值 |
| 典型调用流程 | `GrallocInitialize` → `AllocMem` → `Mmap`/`MmapCache` → 写数据 → `FlushCache` → 设备消费 → `InvalidateCache` → `Unmap` → `FreeMem` → `GrallocUninitialize` |
| 前置条件 | 显示驱动已加载；`GrallocInitialize` 成功 |
| 后置状态 | `FreeMem` 后 handle 不可再用；`Unmap` 后虚拟地址不可访问 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无显式权限声明；属系统内部 HAL |
| 错误码 | `DispErrCode`；`Mmap` 失败返回 `NULL`（非错误码） |
| 线程与并发 | 待核实（函数表本身无线程安全承诺，调用方需自行串行化） |
| 容量与配额 | 待核实（分配上限取决于底层 allocator） |
| 稳定性等级 | 自由演进；签名变更需同步下游 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `graphic_surface:buffer_handle`；标准系统实现经 `buffer/hdi_service/` 的 AllocatorService/MapperService 转发至 `IDisplayBufferVdi` |
| 下游影响 | 图层 `LayerBuffer`、GFX `ISurface` 的物理地址来源 |
| 平级关联 | 与 `buffer/hdi_service/include/idisplay_buffer_vdi.h` 功能对应：C HAL 版（lite）与 HDI/VDI 版（标准系统） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/include/display_gralloc.h` |
| 实现入口 | Lite 实现 `hal/default/display_gralloc.c`；标准系统转由 `buffer/hdi_service/src/allocator_service.cpp`、`buffer/hdi_service/src/mapper_service.cpp` |
| IPC接口码/协议 | Lite 为进程内直调；标准系统经 HDI IPC（stub 库 `libdisplay_buffer_stub_*`） |
| 测试参考 | `buffer/test/unittest/hdi_test/display_buffer_hdi_test.cpp`（`FullLifecycleTest`） |

## 图层管理（display_layer.h）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/include/display_layer.h`（`hdi_gralloc_client`） |
| 关键方法 | `int32_t LayerInitialize(LayerFuncs **funcs)` / `LayerUninitialize(LayerFuncs*)`；`LayerFuncs` 含 `InitDisplay(uint32_t devId)`、`DeinitDisplay(uint32_t devId)`、`GetDisplayInfo(uint32_t devId, DisplayInfo*)`、`CreateLayer(uint32_t devId, const LayerInfo*, uint32_t* layerId)`、`CloseLayer(uint32_t devId, uint32_t layerId)`、`SetLayerVisible`、`SetLayerSize`、`SetLayerCrop`、`SetLayerZorder`（0~255）、`SetLayerAlpha`、`SetLayerColorKey`、`SetTransformMode`、`SetLayerCompression`、`SetLayerDirtyRegion`、`GetLayerBuffer`、`Flush(uint32_t devId, uint32_t layerId, LayerBuffer*)`、`WaitForVBlank(uint32_t devId, uint32_t layerId, int32_t timeOut)`、`SnapShot(uint32_t devId, LayerBuffer*)`、`SetLayerVisibleRegion`、`SetLayerBuffer(const BufferHandle*, int32_t fence)`、`SetLayerCompositionType`、`SetLayerBlendType`、`SetLayerColorTransform`、`SetLayerColorDataSpace`、`SetLayerMetaData`、`SetLayerMetaDataSet`、`GetSupportedPresentTimestamp`、`GetHwPresentTimestamp`、`SetLayerTunnelHandle`、`GetLayerReleaseFence`、`SetLayerPriority(uint32_t priority)`（0~100） |
| 数据类型 | `LayerFuncs`、`LayerInfo`、`LayerAlpha`、`LayerBuffer`、`IRect`、`CompositionType`、`BlendType`、`ColorDataSpace`、`HDRMetaData`、`HDRMetadataKey`、`PresentTimestamp`、`ExtDataHandle` |
| 获取方式 | `LayerInitialize` 取得 `LayerFuncs*`；`devId` 范围 0~4 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 图层全生命周期管理；`CreateLayer` 成功返回 0 并写出 `layerId`；`Flush` 将缓冲区数据刷到屏幕；`SnapShot` 保存截图到 buffer |
| 典型调用流程 | `LayerInitialize` → `InitDisplay` → `CreateLayer` → 设置属性（可见/尺寸/zorder/buffer） → `Flush` → `CloseLayer` → `DeinitDisplay` → `LayerUninitialize` |
| 前置条件 | `LayerInitialize` 成功；`InitDisplay(devId)` 已调用 |
| 后置状态 | `CloseLayer` 后 layerId 失效；`DeinitDisplay` 后设备资源释放 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无显式权限声明 |
| 错误码 | `DispErrCode`；`DISPLAY_PARAM_ERR` 用于 devId 越界或参数非法 |
| 线程与并发 | 待核实（建议单线程串行调用） |
| 容量与配额 | `devId` 0~4；`SetLayerZorder` 0~255；`SetLayerPriority` 0~100 |
| 稳定性等级 | 自由演进 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `display_type.h`、`buffer_handle.h`；标准系统对应 Composer HDI 的 layer 方法（`IDisplayComposerVdi::CreateLayer` 等） |
| 下游影响 | 改变屏幕图层合成结果 |
| 平级关联 | `display_device.h` 的 `PrepareDisplayLayers`/`Commit` 是设备级合成流程，本组是单图层操作 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/include/display_layer.h` |
| 实现入口 | Lite 实现 `hal/default/display_layer.c`；标准系统转由 `composer/hdi_service/src/display_composer_service.cpp` |
| IPC接口码/协议 | Lite 进程内直调；标准系统经 HDI IPC |
| 测试参考 | `composer/test/common/hdi_test_layer.cpp` |

## 2D 图形加速 GFX（display_gfx.h）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/include/display_gfx.h`（`hdi_gralloc_client`） |
| 关键方法 | `int32_t GfxInitialize(GfxFuncs **funcs)` / `GfxUninitialize(GfxFuncs*)`；`GfxFuncs` 含 `InitGfx(void)`、`DeinitGfx(void)`、`FillRect(ISurface*, IRect*, uint32_t color, GfxOpt*)`、`DrawRectangle(ISurface*, Rectangle*, uint32_t color, GfxOpt*)`、`DrawLine(ISurface*, ILine*, GfxOpt*)`、`DrawCircle(ISurface*, ICircle*, GfxOpt*)`、`Blit(ISurface* src, IRect* srcRect, ISurface* dst, IRect* dstRect, GfxOpt*)`、`Sync(int32_t timeOut)` |
| 数据类型 | `GfxFuncs`、`ISurface`、`IRect`、`Rectangle`、`ILine`、`ICircle`、`GfxOpt`（混合/ROP/缩放/旋转/镜像选项） |
| 获取方式 | `GfxInitialize` 取得 `GfxFuncs*` |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 2D 硬件加速绘制与 Blit；`Blit` 可执行 CSC/缩放/旋转；`Sync` 阻塞至硬件完成（0 表示无限等待） |
| 典型调用流程 | `GfxInitialize` → `InitGfx` → `FillRect`/`Blit` → `Sync` → `DeinitGfx` → `GfxUninitialize` |
| 前置条件 | `GfxInitialize` 与 `InitGfx` 成功 |
| 后置状态 | `Sync` 后绘制结果落盘到 `ISurface` 物理地址 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无 |
| 错误码 | `DispErrCode` |
| 线程与并发 | `Sync` 阻塞调用线程；并发绘制待核实 |
| 容量与配额 | `Sync(timeOut=0)` 无限等待 |
| 稳定性等级 | 自由演进 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `display_type.h`；标准系统 GFX 实现见 `composer/vdi_base/include/display_gfx.h`、`hal/default_standard/src/display_device/display_gfx.h` |
| 下游影响 | 写入目标 `ISurface` 物理内存 |
| 平级关联 | `display_vgu.h` 是更高层的矢量图形加速（路径/渐变），本组是基础图元加速 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/include/display_gfx.h` |
| 实现入口 | Lite 实现 `hal/default/display_gfx.c`；标准系统 `composer/vdi_base/src/hdi_gfx_composition.cpp`、`hal/default_standard/src/display_device/composer/hdi_gfx_composition.cpp` |
| IPC接口码/协议 | 进程内直调 |
| 测试参考 | `composer/test/common/hdi_test_render_utils.cpp` |

## 矢量图形加速 VGU（display_vgu.h）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/include/display_vgu.h`（`hdi_gralloc_client`），since 3.0 |
| 关键方法 | `VGUResult VGUInitialize(VGUFuncs**)` / `VGUUninitialize(VGUFuncs*)`；`VGUFuncs` 含 `InitVgu`、`DeinitVgu`、`QueryCapability(uint32_t cap)`、`RenderFill(VGUSurface*, const VGUPath*, const VGUMatrix3*, const VGUFillAttr*, const VGUPaintStyle*)`、`RenderStroke(VGUSurface*, const VGUPath*, const VGUMatrix3*, const VGUStrokeAttr*, const VGUPaintStyle*)`、`RenderBlur(VGUSurface*, uint16_t blur)`、`RenderBlit(VGUSurface*, const VGUImage*, uint32_t color)`、`RenderBlitN(VGUSurface*, const VGUImage*, uint16_t count, uint32_t color)`、`RenderClearRect(VGUSurface*, const VGURect*, uint32_t color, uint8_t opacity)`、`RenderCancel()`、`RenderSync(int32_t timeOut)`；另有路径/矩阵/渐变辅助函数 `VGUPathInit`、`VGUPathAppend`、`VGUPathClear`、`VGUMatrixIdentity`、`VGUMatrixScale`、`VGUMatrixRotate`、`VGUMatrixTranslate`、`VGUGradientColorStop`、`VGUGradientLinear`/`Radial`/`Conic` 等 |
| 数据类型 | `VGUScalar`（默认 `float`，由 `HDI_VGU_SCALAR_IS_FLOAT` 控制）、`VGUResult`（`VGU_SUCCESS=0`、`VGU_NO_SUPPORT=-1`、`VGU_OPERATION_FAILED=-2` 等）、`VGUCapability`、`VGUPath`、`VGUMatrix3`、`VGUBuffer`、`VGUSurface`、`VGUGradient`、`VGUPaintStyle`、`VGUImage`、`VGUFilter`、`VGUFillRule` |
| 获取方式 | `VGUInitialize` 取得 `VGUFuncs*`；能力查询先 `QueryCapability` |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 2D 矢量硬件加速：路径填充/描边、模糊、Blit（含多图合成）、矩形清除；`RenderBlitN` 的最大源图数由 `QueryCapability(VGU_CAP_BLIT_NUM)` 查询 |
| 典型调用流程 | `VGUInitialize` → `InitVgu` → `QueryCapability` → 构造 `VGUPath`/`VGUPaintStyle` → `RenderFill`/`RenderStroke` → `RenderSync` → `DeinitVgu` → `VGUUninitialize` |
| 前置条件 | `VGUInitialize` 与 `InitVgu` 成功 |
| 后置状态 | `RenderSync` 后渲染落盘到 `VGUSurface.buffer` |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无 |
| 错误码 | `VGUResult`（独立于 `DispErrCode`）；`VGU_NO_SUPPORT=-1` 区别于 `VGU_OPERATION_FAILED=-2` |
| 线程与并发 | `RenderSync` 阻塞；`RenderCancel` 禁用硬件加速渲染 |
| 容量与配额 | `RenderBlitN` 源图上限由 `VGU_CAP_BLIT_NUM` 决定；`Sync(timeOut=0)` 无限等待 |
| 稳定性等级 | 自由演进 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `display_type.h`（复用 `PixelFormat`、`BlendType`） |
| 下游影响 | 写入 `VGUBuffer` 虚拟/物理地址 |
| 平级关联 | `display_gfx.h` 是基础图元加速，本组是矢量/渐变/路径加速 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/include/display_vgu.h` |
| 实现入口 | 待核实（VGU 实现入口未在标准系统目录显式落地，可能由厂商 VDI 提供） |
| IPC接口码/协议 | 进程内直调 |
| 测试参考 | 待核实（本仓未见独立 VGU 单测目录） |

## 显示设备控制（display_device.h）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/include/display_device.h`（`hdi_gralloc_client`） |
| 关键方法 | `int32_t DeviceInitialize(DeviceFuncs**)` / `DeviceUninitialize(DeviceFuncs*)`；`int32_t RegComposerDeathCallback(ComposerDeathCallback, void*)`；`DeviceFuncs` 含回调注册 `RegHotPlugCallback(HotPlugCallback, void*)`、`RegDisplayVBlankCallback(uint32_t devId, VBlankCallback, void*)`、`RegDisplayRefreshCallback(uint32_t devId, RefreshCallback, void*)`；能力/模式 `GetDisplayCapability`、`GetDisplaySupportedModes`、`GetDisplayMode`/`SetDisplayMode`；电源/背光 `GetDisplayPowerStatus`/`SetDisplayPowerStatus`、`GetDisplayBacklight`/`SetDisplayBacklight`；属性 `GetDisplayProperty`/`SetDisplayProperty`；合成流程 `PrepareDisplayLayers(uint32_t devId, bool* needFlushFb)`、`GetDisplayCompChange`、`SetDisplayClientCrop`/`SetDisplayClientDestRect`/`SetDisplayClientBuffer(const BufferHandle*, int32_t fence)`/`SetDisplayClientDamage`、`SetDisplayVsyncEnabled`、`GetDisplayReleaseFence`、`Commit(uint32_t devId, int32_t* fence)`；色彩/HDR `GetDisplaySupportedColorGamuts`/`GetDisplayColorGamut`/`SetDisplayColorGamut`/`GetDisplayGamutMap`/`SetDisplayGamutMap`/`SetDisplayColorTransform`/`GetHDRCapabilityInfos`/`GetSupportedMetadataKey`；虚拟显示 `CreateVirtualDisplay`/`DestroyVirtualDisplay`/`SetVirtualDisplayBuffer`；回写 `GetWriteBackFrame`/`CreateWriteBack`/`DestroyWriteBack`；扩展 `InvokeDisplayCmd(uint32_t devId, ...)` |
| 数据类型 | `DeviceFuncs`、`HotPlugCallback`、`VBlankCallback`、`RefreshCallback`、`ComposerDeathCallback`、`DisplayCapability`、`DisplayModeInfo`、`DispPowerStatus`、`ColorGamut`、`GamutMap`、`HDRCapability`、`HDRMetadataKey`、`IRect`、`BufferHandle` |
| 获取方式 | `DeviceInitialize` 取得 `DeviceFuncs*`；`devId` 0~4 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 设备级显示控制；`PrepareDisplayLayers` 返回是否需要重设 framebuffer（`needFlushFb`）；`Commit` 提交合成并返回 fence，返回 0 表示提交成功（合成完成以 fence 信号为准） |
| 典型调用流程 | `DeviceInitialize` → `RegHotPlugCallback` → 设备连接后 `GetDisplayCapability` → `PrepareDisplayLayers` → `SetDisplayClientBuffer` → `Commit` → `GetDisplayReleaseFence` |
| 前置条件 | `DeviceInitialize` 成功；目标 devId 已连接 |
| 后置状态 | `Commit` 后硬件执行合成；`DestroyVirtualDisplay`/`DestroyWriteBack` 释放对应资源 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无显式权限声明；系统内部 HAL |
| 错误码 | `DispErrCode` |
| 线程与并发 | 回调（`HotPlugCallback`/`VBlankCallback`）由实现层线程触发，调用方回调内须避免阻塞 |
| 容量与配额 | `devId` 0~4；虚拟显示/回写端点数量上限取决于硬件，超限 `CreateWriteBack` 返回失败 |
| 稳定性等级 | 自由演进 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `display_type.h`、`buffer_handle.h`；标准系统对应 Composer HDI 的 device 方法 |
| 下游影响 | 改变显示输出、电源状态、背光；触发热插拔/VBlank 回调 |
| 平级关联 | `display_layer.h` 是单图层操作，本组是设备级合成提交 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/include/display_device.h` |
| 实现入口 | Lite 实现 `hal/default/display_layer.c`（含 device 路径）；标准系统 `composer/hdi_service/src/display_composer_service.cpp` |
| IPC接口码/协议 | Lite 进程内直调；标准系统经 HDI IPC |
| 测试参考 | `composer/test/common/hdi_test_display.cpp`、`composer/test/moduletest/hdi_device_test.cpp` |

## Composer 厂商设备接口 VDI（idisplay_composer_vdi.h）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `composer/hdi_service/include/idisplay_composer_vdi.h`（库 `libdisplay_composer_vdi_impl.z.so`；`COMPOSER_VDI_DEFAULT_LIBRARY_ENABLE` 时为 `libdisplay_composer_vdi_impl_default.z.so`）；V1_1 扩展 `composer/hdi_service/include/idisplay_composer_vdi_v1_1.h` |
| 关键方法 | C 入口 `IDisplayComposerVdi* CreateComposerVdi()` / `void DestroyComposerVdi(IDisplayComposerVdi*)`；V1_0 纯虚接口 `IDisplayComposerVdi` 含 device 方法（`RegHotPlugCallback`、`GetDisplayCapability`、`GetDisplaySupportedModes`、`SetDisplayPowerStatus`、`SetDisplayBacklight`、`SetDisplayVsyncEnabled`、`Commit(uint32_t devId, int32_t& fence)`、`CreateVirtualDisplay`、`SetVirtualDisplayBuffer` 等）与 layer 方法（`CreateLayer`、`DestroyLayer`、`PrepareDisplayLayers`、`SetLayerAlpha`、`SetLayerRegion`、`SetLayerCrop`、`SetLayerZorder`、`SetLayerBuffer`、`SetLayerCompositionType`、`SetLayerBlendType`、`SetLayerMaskInfo`、`SetLayerColor` 等）；V1_1 扩展 `IDisplayComposerVdiV1_1`（继承 V1_0）新增 `RegSeamlessChangeCallback`、`GetDisplaySupportedModesExt`、`SetDisplayModeAsync`、`GetDisplayVBlankPeriod`、`SetLayerPerFrameParameter`、`GetSupportedLayerPerFrameParameterKey`、`SetDisplayOverlayResolution`、`RegRefreshCallback`、`GetDisplaySupportedColorGamuts`、`GetHDRCapabilityInfos`、`RegDisplayVBlankIdleCallback`、`SetDisplayConstraint`、`UpdateHardwareCursor`、`EnableHardwareCursorStats`/`GetHardwareCursorStats`、`SetDisplayActiveRegion`、`FastPresent` |
| 数据类型 | 类型来自跨仓 IDL `drivers/interface/display/composer/`（v1_0-v1_6 生成的 `DisplayCapability`、`DisplayModeInfo`、`LayerInfo`、`IRect`、`CompositionType`、`BlendType`、`MaskInfo`、`LayerColor`、`PresentParam`、`DisplayModeInfoExt` 等） |
| 获取方式 | 服务桩 `DisplayComposerService::LoadVdiSo` dlopen VDI .so 并调用 `CreateComposerVdi`（V1_1 经 `CreateComposerVdiV1_1`） |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 厂商实现 Composer 设备/图层行为；服务桩将 HDI 调用转发至 VDI；`Commit` 返回 0 表示提交受理，合成完成以返回 fence 信号为准 |
| 典型调用流程 | 服务桩加载 VDI → `RegHotPlugCallback` → 上层 `PrepareDisplayLayers`/`SetLayerBuffer`/`Commit` 经桩转发到 VDI |
| 前置条件 | VDI .so 已构建并部署；`drivers_peripheral_display_vdi_default` 决定使用默认库还是厂商库 |
| 后置状态 | `DestroyComposerVdi` 释放 VDI 实例 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | VDI 在 host 进程内运行，无独立权限声明 |
| 错误码 | `int32_t`，沿用 HDI 通用返回（0 成功，负值失败） |
| 线程与并发 | 回调由 VDI 实现线程触发；并发由服务桩 mutex 保护 |
| 容量与配额 | 待核实（取决于厂商实现） |
| 稳定性等级 | HDI版本化；V1_1 继承 V1_0，扩展方法仅 V1_1+ 可用 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | 跨仓 IDL `drivers/interface/display/composer/`（v1_0-v1_6）；`buffer_handle.h` |
| 下游影响 | 驱动硬件图层合成、热插拔/VBlank/刷新事件上报 |
| 平级关联 | `IDisplayBufferVdi` 是 Buffer 侧 VDI；本组是 Composer 侧 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `composer/hdi_service/include/idisplay_composer_vdi.h`、`composer/hdi_service/include/idisplay_composer_vdi_v1_1.h` |
| 实现入口 | 默认实现 `composer/vdi_base/include/display_composer_vdi_impl.h`（`composer/vdi_base/src/display_composer_vdi_impl.cpp`）；标准系统 HAL 侧 `hal/default_standard/src/display_device/display_composer_vdi_impl.cpp` |
| IPC接口码/协议 | 无独立 IPC 码；经服务桩 HDI IPC 暴露 |
| 测试参考 | `composer/test/unittest/hdi_composer_ut.cpp`、`composer/test/fuzztest/device_fuzzer/device_fuzzer.cpp` |

## Composer HDI 服务（display_composer_service.h）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `composer/hdi_service/include/display_composer_service.h`（服务库 `libdisplay_composer_service_1.6`、驱动库 `libdisplay_composer_driver_1.0`） |
| 关键方法 | `class DisplayComposerService : public V1_6::IDisplayComposer`；实现全部 V1_6 接口方法：`RegHotPlugCallback`、`SetClientBufferCacheCount`、`GetDisplayCapability`、`GetDisplaySupportedModes`、`GetDisplayMode`/`SetDisplayMode`、`GetDisplayPowerStatus`/`SetDisplayPowerStatus`、`GetPanelPowerStatus`（V1_4）、`GetDisplayBacklight`/`SetDisplayBacklight`、`GetDisplayVCPFeature`/`SetDisplayVCPFeature`、`CreateLayer`/`DestroyLayer`、`InitCmdRequest`/`CmdRequest`/`GetCmdReply`（SMQ 命令通道）、`InitSMQInfo`/`DoCmdRequest`、`RegSeamlessChangeCallback`、`SetDisplayModeAsync`、`SetLayerPerFrameParameter`、`FastPresent`、`GetDisplayIdentificationData`、`SetTunnelLayerId`/`SetTunnelLayerProperty`/`SetTunnelLayerBuffer`/`CommitTunnelLayer`、`RegHwcEventCallback`、`GetDisplayConnectionType`、`GetDisplayClientTargetPropertyInfo`、`SetDisplayColorGamut` 等；私有 `LoadVdiSo`/`LoadVdiAdapter`/`LoadVdiFuncPart1~3` 加载 VDI |
| 数据类型 | 类型来自跨仓 IDL v1_0-v1_6（`DisplayCapability`、`DisplayModeInfo`、`DisplayModeInfoExt`、`LayerInfo`、`LayerColor`、`MaskInfo`、`PresentParam`、`ClientTargetPropertyInfo`、`PanelPowerStatus`、`DisplayConnectionType` 等）；`sptr<NativeBuffer>`、`sptr<HdifdParcelable>`、`SharedMemQueue<int32_t>` |
| 获取方式 | 由 `libdisplay_composer_driver_1.0`（`composer/hdi_service/src/display_composer_driver.cpp`）注册为 HDI 服务；上层经 `IDisplayComposerInterface::Get()` 取 proxy |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | Composer HDI 服务桩：实现跨仓 IDL V1_6，将上层 proxy 调用转发至 VDI 实现；同时维护回调、SMQ 命令通道与 VDI .so 生命周期 |
| 典型调用流程 | 驱动加载服务 → `LoadVdiSo`/`LoadVdiAdapter` → 注册 `OnHotPlug`/`OnVBlank` 回调 → 上层 `GetDisplayCapability` → `CreateLayer` → `SetLayerBuffer` → `Commit` → `GetDisplayReleaseFence` |
| 前置条件 | VDI .so 可加载；host 进程已启动 |
| 后置状态 | `ExitService` 释放 VDI 与 responser 资源 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | DAC 参数见 `composer/hdi_service/src/composer_host.para.dac` |
| 错误码 | HDI 通用返回（`HDF_SUCCESS=0`，负值失败） |
| 线程与并发 | `std::mutex exitMutex_`、`std::mutex cbMutex_` 保护退出与回调；命令 responser 按 devId 维护（`cmdResponserMap_`） |
| 容量与配额 | `isSupportParallelPresenting_` 控制并行 present 能力；SMQ 命令通道容量待核实 |
| 稳定性等级 | HDI版本化（stub 库版本冻结） |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | 跨仓 stub `drivers_interface_display:libdisplay_composer_stub_1.0~1.6`、`libdisplay_composer_hdi_impl_1.6`、`libhdifd_parcelable`、`libcomposer_buffer_cache`；`hdf_core`、`ipc` |
| 下游影响 | 调用 `IDisplayComposerVdi` 驱动硬件；上报 HwcEvent/VBlank/HotPlug/Refresh |
| 平级关联 | `buffer/hdi_service/` 的 Allocator/Mapper/Metadata 服务是 Buffer 侧 HDI 桩 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `composer/hdi_service/include/display_composer_service.h` |
| 实现入口 | `composer/hdi_service/src/display_composer_service.cpp`；驱动入口 `composer/hdi_service/src/display_composer_driver.cpp` |
| IPC接口码/协议 | HDI IPC（stub 由 `drivers/interface/display/composer/` IDL 生成）；SMQ 共享内存命令通道 |
| 测试参考 | `composer/test/unittest/hdi_composer_ut.cpp`、`composer/test/unittest/hdi_death_test.cpp`、`composer/test/benchmark/display_benchmark_test.cpp` |

## Buffer 厂商设备接口 VDI（idisplay_buffer_vdi.h）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `buffer/hdi_service/include/idisplay_buffer_vdi.h`（库 `libdisplay_buffer_vdi_impl.z.so`；`BUFFER_VDI_DEFAULT_LIBRARY_ENABLE` 时为 `libdisplay_buffer_vdi_impl_default.z.so`） |
| 关键方法 | C 入口 `IDisplayBufferVdi* CreateDisplayBufferVdi()` / `void DestroyDisplayBufferVdi(IDisplayBufferVdi*)`；纯虚接口 `IDisplayBufferVdi` 含 `AllocMem(const AllocInfo&, BufferHandle*&)`、`FreeMem(const BufferHandle&)`、`Mmap(const BufferHandle&)->void*`、`Unmap`、`FlushCache`、`InvalidateCache`、`IsSupportedAlloc(const std::vector<VerifyAllocInfo>&, std::vector<bool>&)`、`RegisterBuffer`（默认返回0）、`SetMetadata`/`GetMetadata`/`ListMetadataKeys`/`EraseMetadataKey`（默认返回0）、`GetImageLayout(const BufferHandle&, V1_2::ImageLayout&)`、`IsSupportAllocPassthrough(const AllocInfo&)`（默认 `NOT_SUPPORT=-2`）、`ReAllocMem`、`CloneDmaBufferHandle`（默认 `NOT_SUPPORT`） |
| 数据类型 | `AllocInfo`、`VerifyAllocInfo`、`BufferHandle`、`V1_2::ImageLayout`（来自跨仓 IDL `drivers/interface/display/buffer/`）；常量 `NOT_SUPPORT=-2` |
| 获取方式 | 服务桩 `AllocatorService::LoadVdi`/`MapperService::LoadVdi` dlopen VDI .so 并调用 `CreateDisplayBufferVdi` |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 厂商实现图形内存分配/映射/元数据；`AllocMem` 返回 0 并写出 `handle`；`Mmap` 返回有效地址或 `NULL`；`IsSupportAllocPassthrough` 默认 `NOT_SUPPORT` 表示不支持透传分配 |
| 典型调用流程 | 桩加载 VDI → `AllocMem` → `Mmap` → `FlushCache` → `Unmap` → `FreeMem` |
| 前置条件 | VDI .so 已构建部署 |
| 后置状态 | `FreeMem` 后 handle 失效 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | VDI 在 host 进程内运行 |
| 错误码 | `int32_t`，0 成功；`NOT_SUPPORT=-2` 标记未实现的可选方法 |
| 线程与并发 | 服务桩以 `std::mutex` 保护 VDI 调用 |
| 容量与配额 | 待核实（取决于厂商 allocator） |
| 稳定性等级 | HDI版本化 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | 跨仓 IDL `drivers/interface/display/buffer/`（v1_0-v1_4）；`buffer_handle.h` |
| 下游影响 | 提供图层/GFX 所需图形内存 |
| 平级关联 | `IDisplayComposerVdi` 是 Composer 侧 VDI |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `buffer/hdi_service/include/idisplay_buffer_vdi.h` |
| 实现入口 | 默认实现 `buffer/vdi_base/include/display_buffer_vdi_impl.h`（`buffer/vdi_base/src/display_buffer_vdi_impl.cpp`）；标准系统 HAL 侧 `hal/default_standard/src/display_gralloc/display_buffer_vdi_impl.cpp` |
| IPC接口码/协议 | 无独立 IPC 码；经 Buffer HDI 服务桩暴露 |
| 测试参考 | `buffer/test/unittest/hdi_test/display_buffer_hdi_test.cpp`、`buffer/test/fuzztest/allocator_fuzzer/allocator_fuzzer.cpp`、`buffer/test/fuzztest/mapper_fuzzer/mapper_fuzzer.cpp` |

## Buffer HDI 服务（allocator_service.h / mapper_service.h / metadata_service.h）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `buffer/hdi_service/include/allocator_service.h`（`liballocator_service_1.0`、`liballocator_service_1.4`、`liballocator_driver_1.0`）；`buffer/hdi_service/include/mapper_service.h`（`libmapper_service_1.3`、`libmapper_driver_1.0`，`innerapi_tags=["passthrough"]`）；`buffer/hdi_service/include/metadata_service.h`（`libmetadata_service_1.1`、`libmetadata_driver_1.1`，`innerapi_tags=["passthrough"]`） |
| 关键方法 | `AllocatorService : public V1_4::IAllocator`：`AllocMem(const AllocInfo&, sptr<NativeBuffer>&)`、`CloneDmaBufferHandle(const sptr<NativeBuffer>&, sptr<NativeBuffer>&)`；`MapperService : public V1_3::IMapper`：`FreeMem`、`Mmap`、`Unmap`、`FlushCache`、`InvalidateCache`、`GetImageLayout(const sptr<NativeBuffer>&, V1_2::ImageLayout&)`、`AllocMem`、`IsSupportAllocPassthrough`、`ReAllocMem`；`MetadataService : public V1_1::IMetadata`：`RegisterBuffer`、`SetMetadata`、`GetMetadata`、`ListMetadataKeys`、`EraseMetadataKey` |
| 数据类型 | `AllocInfo`、`NativeBuffer`、`ImageLayout`、`BufferHandle`（来自跨仓 `v1_0`/`v1_1`/`v1_2`/`v1_3`/`v1_4` 类型） |
| 获取方式 | 由 driver 库注册为 HDI 服务；上层经 `IAllocator::Get()`/`IMapper::Get()`/`IMetadata::Get()` 取 proxy |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | Buffer HDI 三服务桩：Allocator 负责分配、Mapper 负责映射/缓存、Metadata 负责元数据；均转发至 `IDisplayBufferVdi`；`AllocatorService::WriteAllocPidToDma` 将分配方 pid 写入 dma-buf |
| 典型调用流程 | `IAllocator::Get()->AllocMem` → `IMapper::Get()->Mmap` → 读写 → `FlushCache` → `Unmap` → `FreeMem`；可选 `IMetadata` 读写元数据 |
| 前置条件 | VDI .so 可加载；host 进程已启动 |
| 后置状态 | `FreeMem` 释放 buffer |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 系统内部 HDI 服务 |
| 错误码 | HDI 通用返回 |
| 线程与并发 | 各服务以 `std::mutex` 串行化 VDI 调用 |
| 容量与配额 | 待核实 |
| 稳定性等级 | HDI版本化（mapper/metadata 标记 passthrough innerapi） |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | 跨仓 stub `drivers_interface_display:libdisplay_buffer_stub_1.0~1.4`；`IDisplayBufferVdi` |
| 下游影响 | 为上层图形框架提供图形内存 |
| 平级关联 | Composer HDI 服务（`display_composer_service.h`） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `buffer/hdi_service/include/allocator_service.h`、`buffer/hdi_service/include/mapper_service.h`、`buffer/hdi_service/include/metadata_service.h` |
| 实现入口 | `buffer/hdi_service/src/allocator_service.cpp`、`buffer/hdi_service/src/allocator_service_1_4.cpp`、`buffer/hdi_service/src/mapper_service.cpp`、`buffer/hdi_service/src/mapper_service_1_2.cpp`、`buffer/hdi_service/src/mapper_service_1_3.cpp`、`buffer/hdi_service/src/metadata_service.cpp`；driver 入口 `buffer/hdi_service/src/allocator_driver.cpp`、`mapper_driver.cpp`、`metadata_driver.cpp` |
| IPC接口码/协议 | HDI IPC（mapper/metadata 标记 passthrough 可直通） |
| 测试参考 | `buffer/test/unittest/hdi_test/allocator_interface_test.cpp`、`buffer/test/unittest/hdi_test/display_buffer_hdi_test.cpp`、`buffer/test/moduletest/display_buffer_mt.cpp` |

## HAL 适配层接口（disp_hal.h / display_adapter_interface.h）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `hal/disp_hal.h`（lite 库 `hal:hdi_display`）；`hal/default_standard/include/display_adapter_interface.h`（标准系统 HAL 适配） |
| 关键方法 | Lite：`HalFuncs *GetHalFuncs(void)`；`HalFuncs` 含 `SetPowerStatus(uint32_t devId, DispPowerStatus)`、`GetPowerStatus`、`SetBacklight(uint32_t devId, uint32_t level)`、`GetBacklight`、`GetInfo(uint32_t devId, struct DispInfo*)`；定义 `DispCmd`（`DISP_CMD_GET_PANELINFO` 等）与 `DispPara`、服务名 `DISP_SERVICE_NAME="hdf_disp"`。标准系统：`int32_t DisplayAdapaterInitialize(DisplayAdapterFuncs**)` / `DisplayAdapaterUninitialize(DisplayAdapterFuncs*)`；`DisplayAdapterFuncs` 含 `OpenDevice(const char*, int, mode_t)`、`CloseDevice(int32_t)`、`Ioctl(int32_t, uint32_t, void*)`、`FbGetDmaBuffer(int32_t)`、`FbFresh(int32_t, DisplayFrameInfo*)`；`DisplayFrameInfo`（rect/stride/bufaddr/format/inFence/outFence） |
| 数据类型 | `HalFuncs`、`DispInfo`（`hal/disp_common.h`）、`DispCmd`、`DispPara`；`DisplayAdapterFuncs`、`DisplayFrameInfo` |
| 获取方式 | Lite 调用 `GetHalFuncs`；标准系统调用 `DisplayAdapaterInitialize` |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | HAL 层只做硬件抽象：Lite 经 `hdf_disp` 服务 ioctl 设置电源/背光/面板；标准系统经 fbdev 适配刷新帧 |
| 典型调用流程 | Lite：`GetHalFuncs` → `SetPowerStatus`/`SetBacklight`/`GetInfo`；标准系统：`DisplayAdapaterInitialize` → `OpenDevice` → `FbFresh` → `CloseDevice` → `DisplayAdapaterUninitialize` |
| 前置条件 | 显示硬件已就绪 |
| 后置状态 | 改变硬件电源/背光或刷新帧缓冲 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | HAL 进程内调用 |
| 错误码 | Lite `DispErrCode`；标准系统 `int32_t` |
| 线程与并发 | HAL 不承载框架业务逻辑，并发由调用方控制 |
| 容量与配额 | 无 |
| 稳定性等级 | 自由演进（厂商适配层） |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `hal/disp_common.h`、`display_type.h` |
| 下游影响 | 对接 DRM/厂商显示驱动 |
| 平级关联 | `interfaces/include/` 的 C API 是对 HAL 的上层封装 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `hal/disp_hal.h`、`hal/default_standard/include/display_adapter_interface.h` |
| 实现入口 | Lite `hal/disp_hal.c`、`hal/default/display_layer.c`；标准系统 `hal/default_standard/src/utils/display_adapter.cpp`、`hal/default_standard/src/display_gralloc/display_gralloc.cpp` |
| IPC接口码/协议 | Lite 经 `hdf_disp` 服务 ioctl；标准系统进程内直调 |
| 测试参考 | `test/unittest/lite/hdi_display_test.cpp` |

## 特性开关与部件配置（display_config.gni / bundle.json）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `display_config.gni`（gni 配置，无库）；`bundle.json`（部件配置） |
| 关键方法 | `display_config.gni` 的 `declare_args()` 定义 5 开关：`drivers_peripheral_display_community`、`drivers_peripheral_display_hicollie_enable`、`drivers_peripheral_display_vdi_default`、`drivers_peripheral_display_bootstrap_hotplug`、`drivers_peripheral_display_feature_p7885`；派生 `display_defines` 列表：`community`→`DISPLAY_COMMUNITY`；`vdi_default`→`COMPOSER_VDI_DEFAULT_LIBRARY_ENABLE`+`BUFFER_VDI_DEFAULT_LIBRARY_ENABLE`；非 community→强制 `drivers_peripheral_display_hicollie_enable=true` 并加 `DISPLAY_HICOLLIE_ENABLE`；`p7885`→`DISPLAY_P7885`。`bundle.json` 声明部件 `drivers_peripheral_display`（subsystem `hdf`，`adapted_system_type` standard/small），features 列 5 开关，inner_kits 含 `hdi_gralloc_client`（header `display_type.h` @ `interfaces/include`）、`display_composer_vdi_config`、`display_buffer_vdi_config` |
| 数据类型 | gni 布尔开关与 `display_defines` 字符串列表 |
| 获取方式 | 构建系统 import `display_config.gni`；产品通过 `--gn-args` 覆盖开关 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 控制构建裁剪与 VDI/HiCollie 行为；`community` 裁剪部分功能；`vdi_default` 切换默认 VDI 库；HiCollie 在非 community 构建自动启用 |
| 典型调用流程 | 产品配置设开关 → 构建系统读 `display_config.gni` 生成 `display_defines` → 源码按宏条件编译 |
| 前置条件 | 无 |
| 后置状态 | 改变构建产物与运行时 HiCollie 行为 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无 |
| 错误码 | 无 |
| 线程与并发 | 无（构建期） |
| 容量与配额 | 无 |
| 稳定性等级 | 自由演进（开关默认值翻转需同步 `bundle.json` features 与 `display_defines`） |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | 无 |
| 下游影响 | `vdi_default` 影响 Composer/Buffer VDI .so 选择；`hicollie_enable` 影响构建依赖 `hicollie:libhicollie` |
| 平级关联 | 各 BUILD.gn 通过 `display_defines` 接收宏定义 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `display_config.gni`、`bundle.json` |
| 实现入口 | `display_config.gni`；各 `BUILD.gn` 经 `defines += display_defines` 消费 |
| IPC接口码/协议 | 无 |
| 测试参考 | 无（构建配置） |
