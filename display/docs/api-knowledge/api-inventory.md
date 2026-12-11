# display API清单

本模块全部对外API面的盘点。display（drivers/peripheral/display）是 OpenHarmony 显示 HDI 外设驱动，对外提供三类API面：公共 C HAL API（A1）、HDI/VDI 接口与服务桩（A3）、特性开关与部件配置（A8），共 13 个 API 组。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09 | 代码路径均相对仓根解析
> 每组的契约详情见 [display-Api.md](display-Api.md)；本页只回答"有什么、给谁用、多稳定"。

## API分类总览

| API类别 | 覆盖内容（目录/头文件） | 主要消费者 | 稳定性 | 详细条目 |
|---|---|---|---|---|
| Inner API（C public HAL） | `interfaces/include/` 6 个头文件 | Lite 系统 HAL 调用方、HAL 适配者 | 自由演进（仓内可变，签名变更需同步下游） | 见下文明细 |
| HDI接口（VDI + 服务桩） | `composer/hdi_service/include/`、`buffer/hdi_service/include/` | 上层 RenderService/图形框架（经 proxy）、厂商 VDI 实现者 | HDI版本化（IDL 在跨仓 `drivers/interface/display/`，本仓实现服务端） | 见下文明细 |
| 配置声明格式 | `display_config.gni`、`bundle.json`、`composer/hdi_service/src/composer_host.para.dac` | 构建系统、产品配置者 | 自由演进（开关默认值翻转需同步 bundle.json） | 见下文明细 |

## 各API面明细

### 1. Inner API（C public HAL）

公共 C API 头文件位于 `interfaces/include/`，由 `BUILD.gn` 的 `gralloc_client_public_config` 暴露 include 目录；`bundle.json` 将 `display_type.h` 声明为 `hdi_gralloc_client` inner_kits 头文件。Lite 构建路径（`ohos_lite`）下经 `hal:hdi_display` 提供实现；标准系统下这些 C API 主要由 HAL 适配层实现，HDI 走 composer/buffer 服务。

| 头文件 | 库（BUILD.gn目标） | 接口组/类 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `interfaces/include/display_type.h` | `hdi_gralloc_client` | DispErrCode、PixelFormat、DisplayInfo、LayerInfo、GfxOpt 等公共类型 | 全部 display 头文件共享的数据类型与错误码 | 公共数据类型与错误码 |
| `interfaces/include/display_gralloc.h` | `hdi_gralloc_client` | GrallocFuncs | 图形内存分配/释放/映射/缓存维护 | Gralloc 内存管理 |
| `interfaces/include/display_layer.h` | `hdi_gralloc_client` | LayerFuncs | 图层创建/属性设置/刷帧/快照 | 图层管理 |
| `interfaces/include/display_gfx.h` | `hdi_gralloc_client` | GfxFuncs | 2D 硬件加速（填矩形、画线、Blit） | 2D 图形加速 GFX |
| `interfaces/include/display_vgu.h` | `hdi_gralloc_client` | VGUFuncs | 矢量图形单元（路径填充/描边、模糊、Blit，since 3.0） | 矢量图形加速 VGU |
| `interfaces/include/display_device.h` | `hdi_gralloc_client` | DeviceFuncs | 显示设备控制（能力/模式/电源/背光/合成提交/虚拟显示/回写） | 显示设备控制 |

### 2. HDI接口（VDI + 服务桩）

HDI IDL 定义在跨仓 `drivers/interface/display/`（composer v1_0-v1_6、buffer v1_0-v1_4、graphic/common v1_0-v2_3），本仓实现服务端桩（stub）与厂商设备接口（VDI）。VDI 以 `.z.so` 动态库形式由服务桩 dlopen 加载，`drivers_peripheral_display_vdi_default` 为 true 时使用默认库。

| 头文件 | 实现目标库 | 接口组/类 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `composer/hdi_service/include/idisplay_composer_vdi.h` | `libdisplay_composer_vdi_impl.z.so`（default: `libdisplay_composer_vdi_impl_default.z.so`） | IDisplayComposerVdi | Composer 厂商设备接口 V1_0（device+layer 方法） | Composer 厂商设备接口 VDI |
| `composer/hdi_service/include/idisplay_composer_vdi_v1_1.h` | 同上（V1_1 扩展） | IDisplayComposerVdiV1_1 | Composer VDI V1_1 扩展（无缝切换、硬件光标、FastPresent 等） | Composer 厂商设备接口 VDI |
| `composer/hdi_service/include/display_composer_service.h` | `libdisplay_composer_service_1.6`、`libdisplay_composer_driver_1.0` | DisplayComposerService | Composer HDI 服务桩（实现 V1_6::IDisplayComposer） | Composer HDI 服务 |
| `buffer/hdi_service/include/idisplay_buffer_vdi.h` | `libdisplay_buffer_vdi_impl.z.so`（default: `libdisplay_buffer_vdi_impl_default.z.so`） | IDisplayBufferVdi | Buffer 厂商设备接口（分配/映射/元数据/ImageLayout） | Buffer 厂商设备接口 VDI |
| `buffer/hdi_service/include/allocator_service.h` | `liballocator_service_1.0`、`liballocator_service_1.4`、`liballocator_driver_1.0` | AllocatorService | Buffer HDI 分配器服务（IAllocator V1_4） | Buffer HDI 服务 |
| `buffer/hdi_service/include/mapper_service.h` | `libmapper_service_1.3`、`libmapper_driver_1.0` | MapperService | Buffer HDI 映射器服务（IMapper V1_3） | Buffer HDI 服务 |
| `buffer/hdi_service/include/metadata_service.h` | `libmetadata_service_1.1`、`libmetadata_driver_1.1` | MetadataService | Buffer HDI 元数据服务（IMetadata V1_1） | Buffer HDI 服务 |

### 3. HAL 适配层接口

HAL 层为厂商提供两类 C 适配接口：lite 系统的 `disp_hal.h` 与标准系统的 `display_adapter_interface.h`。HAL 不承载框架业务逻辑，仅做硬件抽象。

| 头文件 | 库（BUILD.gn目标） | 接口组/类 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `hal/disp_hal.h` | `hal:hdi_display`（lite） | HalFuncs | Lite 系统显示 HAL（电源/背光/面板信息） | HAL 适配层接口 |
| `hal/default_standard/include/display_adapter_interface.h` | `hal/default_standard` 相关目标 | DisplayAdapterFuncs | 标准系统 fbdev HAL 适配（open/ioctl/帧刷新） | HAL 适配层接口 |

### 4. 配置声明格式

| 格式 | 典型文件位置 | 声明对象 | 解析方 | 条目 |
|---|---|---|---|---|
| gni 特性开关 | `display_config.gni` | 5 个 `drivers_peripheral_display_*` 开关及 `display_defines` 派生宏 | 构建系统（gn） | 特性开关与部件配置 |
| JSON 部件配置 | `bundle.json` | 部件名、子系统 hdf、inner_kits、features、依赖 | 构建系统、部件管理 | 特性开关与部件配置 |
| para.dac | `composer/hdi_service/src/composer_host.para.dac` | Composer host 进程 DAC 权限参数 | init/param | 特性开关与部件配置 |

## 消费者视图

| API面 | 已知主要消费方 | 跨仓同步点 |
|---|---|---|
| 公共 C HAL API（interfaces/include） | Lite 系统图形服务、HAL 适配者、`hdi_gralloc_client` 下游 | 头文件签名变更需同步 composer/buffer 实现与下游 RenderService/Graphic Framework |
| Composer HDI（display_composer_service.h） | 上层 RenderService（经 `drivers/interface/display/composer/` IDL 生成的 proxy） | IDL 在 `drivers/interface/display/composer/`，stub 库在 `drivers_interface_display:libdisplay_composer_stub_*` |
| Buffer HDI（allocator/mapper/metadata_service.h） | 上层图形框架（经 `drivers/interface/display/buffer/` IDL 生成的 proxy） | IDL 在 `drivers/interface/display/buffer/`，stub 库在 `drivers_interface_display:libdisplay_buffer_stub_*` |
| Composer/Buffer VDI（idisplay_composer_vdi.h、idisplay_buffer_vdi.h） | 服务桩（dlopen 加载 VDI .so）、厂商 VDI 实现者 | VDI 接口签名变更需同步服务桩与厂商 VDI 库；vdi_default 开关切换默认库 |
| HAL 适配（disp_hal.h、display_adapter_interface.h） | Lite HAL 实现、标准系统 fbdev 适配实现 | 无跨仓同步；HAL 实现由芯片厂商维护 |
| 特性开关（display_config.gni、bundle.json） | 构建系统、产品配置 | 开关默认值翻转需同步 `bundle.json` features 与 `display_defines` 派生宏 |

## 稳定性与变更边界

- **自由演进**：公共 C HAL API（`interfaces/include/`）与 HAL 适配接口（`hal/`）无跨版本兼容承诺，仓内可变更，但签名变更需同步下游 RenderService/Graphic Framework 与 composer/buffer 实现。
- **需跨仓同步**：HDI IDL 定义在 `drivers/interface/display/`，本仓是服务端实现方——IDL 变更须走 HDI 接口评审并同步本仓 stub 实现；VDI 接口签名变更须同步服务桩 dlopen 调用与厂商 VDI 库；特性开关默认值翻转须同步 `bundle.json` features 与 `display_defines` 派生宏。
- **版本化/评审冻结**：Composer（v1_0-v1_6）与 Buffer（v1_0-v1_4）所有版本全部活跃构建，旧版本修改须保持向后兼容；新增 HDI 版本须与 `drivers/interface/display/` 版本号一致。
