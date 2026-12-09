# codec API清单

本模块全部对外API面的盘点。本模块对外提供3类API面共8组：A1 内部VDI头/VDI插件契约（4组）、A3 HDI服务实现（3组）、A8 配置声明格式（1组）。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09
> 每组的契约详情见 [API实体知识](codec-Api.md)；本页只回答"有什么、给谁用、多稳定"。

## API分类总览

| API类别 | 覆盖内容（目录/头文件） | 主要消费者 | 稳定性 | 详细条目 |
|---|---|---|---|---|
| Inner API（VDI头与VDI插件契约） | `interfaces/include/codec_interface.h`、`image/vdi/`、`zcodec/vdi/` | 多媒体框架（legacy C API）、厂商VDI .so实现方 | 自由演进（VDI .so符号名与函数指针表结构变更需同步厂商实现） | Codec VDI C API（codec_interface.h）、JPEG VDI 插件契约（codec_jpeg_vdi.h）、HEIF VDI 插件契约（codec_heif_vdi.h / codec_heif_decode_vdi.h）、Z-Codec VDI 插件契约（zcodec_vdi.h） |
| HDI接口 | `hal/idl_service/`、`image/hdi_service/`、`zcodec/` | 多媒体框架（经 `drivers/interface/codec` IDL 生成的 proxy 调用） | HDI版本化（IDL 跨仓，本仓为实现方） | Codec Component Manager HDI（V4_1）、Codec Component HDI（V4_0）、Codec Image HDI（V2_1）、Z-Codec HDI（V1_0） |
| 配置声明格式 | `codec.gni`、`bundle.json`、HDF HCS 设备资源节点 | 配置编写者、构建系统、HDF设备资源解析方 | 视格式定（特性开关默认值翻转需同步 `bundle.json` features 列表） | 配置声明格式（codec.gni / bundle.json / HCS） |

## 各API面明细

### 1. Inner API（VDI头与VDI插件契约）

| 头文件 | 库（BUILD.gn目标） | 接口组/类 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `interfaces/include/codec_interface.h` | `libcodec_vdi_headers` | `CodecInit`/`CodecCreate`/`CodecQueueInput` 等C函数 | legacy/lite 编解码VDI C API头，经 `MEDIA_INTERFACE_V1_0` 切换 lite 类型集 | Codec VDI C API（codec_interface.h） |
| `image/vdi/codec_jpeg_vdi.h` | 厂商 `libjpeg_vdi_impl.z.so` | `ICodecJpegHwi` | JPEG 硬件解码VDI插件函数指针表契约 | JPEG VDI 插件契约（codec_jpeg_vdi.h） |
| `image/vdi/codec_heif_vdi.h` | 厂商 `libheif_vdi_impl.z.so` | `ICodecHeifHwi` | HEIF 硬件编码VDI插件函数指针表契约 | HEIF VDI 插件契约（codec_heif_vdi.h / codec_heif_decode_vdi.h） |
| `image/vdi/codec_heif_decode_vdi.h` | 厂商 `libheifdecode_vdi_impl.z.so` | `ICodecHeifDecodeHwi` | HEIF 硬件解码VDI插件函数指针表契约 | HEIF VDI 插件契约（codec_heif_vdi.h / codec_heif_decode_vdi.h） |
| `zcodec/vdi/zcodec_vdi.h` | 厂商 `libzcodec_vdi_impl.z.so` | `GetZCapability`/`CreateZComponentByStandardVdi`/`CreateZComponentByNameVdi` 符号 | Z-Codec VDI插件导出符号与函数指针类型契约 | Z-Codec VDI 插件契约（zcodec_vdi.h） |

### 2. HDI接口

| 服务实现类 | 版本 | IDL归属（跨仓） | 生成stub库依赖 | 服务库 / 驱动库 | 条目 |
|---|---|---|---|---|---|
| `CodecComponentManagerService` | V4_1 | `drivers/interface/codec` | `libcodec_stub_4.0`、`libcodec_stub_4.1` | `libcodec_component_manager_service_4.1` / `libcodec_driver` | Codec Component Manager HDI（V4_1） |
| `CodecComponentService` | V4_0 | `drivers/interface/codec` | `libcodec_stub_4.0`、`libcodec_stub_4.1` | （随 manager 服务库一起产出） | Codec Component HDI（V4_0） |
| `CodecImageService` | V2_1 | `drivers/interface/codec/image` | `libimage_stub_2.1` | `libcodec_image_service_2.1` / `libcodec_image_driver` | Codec Image HDI（V2_1） |
| `HdiZFactoryService` | V1_0 | `drivers/interface/codec/zcodec` | `libzcodec_stub_1.0` | `libhdi_z_factory_service_1.0` / `libzcodec_driver` | Z-Codec HDI（V1_0） |

### 3. 配置声明格式

| 格式 | 典型文件位置 | 声明对象 | 解析方 | 条目 |
|---|---|---|---|---|
| GN declare_args | `codec.gni` | 6个特性开关（`drivers_peripheral_codec_feature_*`） | 构建系统 | 配置声明格式（codec.gni / bundle.json / HCS） |
| 部件配置JSON | `bundle.json` | 组件名、inner_kits、features列表、依赖 | 构建系统、bundle工具 | 配置声明格式（codec.gni / bundle.json / HCS） |
| HDF HCS 设备资源节点 | 板级 vendor HCS 配置（不在本仓） | 编解码能力列表、image能力列表 | `CodecComponentConfig::Init` / `CodecImageConfig::Init` | 配置声明格式（codec.gni / bundle.json / HCS） |

## 消费者视图

| API面 | 已知主要消费方 | 跨仓同步点（如有） |
|---|---|---|
| Codec VDI C API（`codec_interface.h`） | 多媒体框架 legacy C 编解码路径；本仓仅导出头，实现由厂商 VDI .so 提供 | 头文件类型集变更需同步下游 multimedia；`MEDIA_INTERFACE_V1_0` 切换需同步构建 |
| Codec Component Manager/Component HDI | 多媒体框架（经 `drivers/interface/codec` IDL 生成的 proxy 调用） | IDL 变更在 `drivers/interface/codec`，本仓为实现方，禁止反向改IDL |
| Codec Image HDI | 图像/相册框架（JPEG解码、HEIF编解码） | IDL 在 `drivers/interface/codec/image`，版本独立于主 codec |
| Z-Codec HDI | 下一代编解码消费方 | IDL 在 `drivers/interface/codec/zcodec`，命名前缀 `HdiZ`，与主 codec `I` 前缀区分 |
| VDI 插件契约（JPEG/HEIF/Z-Codec） | 厂商 VDI .so 实现方 | `.so` 名称、导出符号名、函数指针表结构为本仓与厂商实现的二进制契约，变更需双方同步 |

## 稳定性与变更边界

- **自由演进**：`hal/idl_service/`、`image/`、`zcodec/` 内部实现类与 `utils/` 工具无兼容承诺，可随版本变更；`codec_interface.h`/`codec_type.h` 等 VDI 头虽为 inner_kits，但当前无 syscap 冻结，演进时需同步下游 multimedia。
- **需跨仓同步**：HDI 接口签名/序列化结构变更必须同步 `drivers/interface/codec`（及 `image`、`zcodec` 子目录）IDL，IDL 经 hdi-gen 重生成 proxy/stub，禁止手改生成代码；VDI 插件 `.so` 符号名与函数指针表结构变更需同步厂商 VDI 实现方；特性开关默认值翻转需同步 `codec.gni` 与 `bundle.json` features 列表。
- **版本化/评审冻结**：HDI 接口走 HDI 版本管理（主 codec 当前 V4_0/V4_1、image V2_1、zcodec V1_0），IDL 变更需走 HDI 接口评审；当前模块 `bundle.json` 的 `syscap` 为空，无 原生套件/d.ts 公共 API 评审冻结面。
