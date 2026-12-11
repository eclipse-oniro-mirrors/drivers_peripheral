# codec API设计与变更约束

新增或修改本模块API前必读。本页是**API层面的模块铁律**；通用编码约束见 [../knowledge/coding-standards.md](../knowledge/coding-standards.md)（如存在），不重复。本仓当前无 docs/knowledge/，相关链接标注"无"。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09
> 本页规则必须从当前代码/构建配置中核实得出；社区通用规范仅在与本仓实际一致时引用。

## 命名与风格

- HDI 服务类命名 `CodecXxxService`（主 codec，如 `CodecComponentManagerService`、`CodecComponentService`）；image 子域 `CodecImageService` + 子服务 `CodecJpegService`/`CodecHeifEncodeService`/`CodecHeifDecodeService`；Z-Codec 子域用 `HdiZ` 前缀（`HdiZFactoryService`），**禁止**与主 codec 的 `I`/`Codec` 前缀混淆。
- 命名空间分层：主 codec `OHOS::HDI::Codec::V4_0`/`V4_1`；image `OHOS::HDI::Codec::Image::V2_1`；zcodec `OHOS::HDI::Codec::Zcodec::V1_0`。版本号写入命名空间，新增版本须新建命名空间。
- VDI 插件导出符号 `extern "C"`，命名：JPEG/HEIF 用 `GetCodecJpegHwi`/`GetCodecHeifHwi`/`GetCodecHeifDecodeHwi`；Z-Codec 用 `GetZCapability`/`CreateZComponentByStandardVdi`/`CreateZComponentByNameVdi`（符号名见 `zcodec/vdi/zcodec_vdi.h`）。新增导出符号须同步厂商实现。
- HDI 驱动 moduleName：主 codec `codec_component_manager_service`（见 `hal/idl_service/src/codec_component_manager_driver.cpp`）；image `libcodec_image_service`（见 `image/hdi_service/src/codec_image_driver.cpp`）；zcodec 驱动 moduleName 当前为空字符串（见 `zcodec/hdi_z_factory_driver.cpp`），由板级 HCS 绑定。
- 头文件放置：对外 C VDI API 放 `interfaces/include/`；HDI 服务内部头放 `hal/idl_service/include/`、`image/hdi_service/include/`、`image/heif/include/`、`image/jpeg/include/`、`zcodec/`；VDI 插件契约头放 `image/vdi/`、`zcodec/vdi/`。IDL 接口定义在跨仓 `drivers/interface/codec`，**禁止**在本仓反向修改 IDL。

## 错误码

- C VDI API 错误码定义于 `interfaces/include/codec_type.h` 的 `CodecResult`：标准路径 `CODEC_SUCCESS=0`、`CODEC_ERR_*` 系列 `0x80001000`~`0x8000100E`；lite 路径（`MEDIA_INTERFACE_V1_0`）用 `codec_lite_type.h` 的 `ErrorCodeType`（`CODEC_SUCCESS=0`、`CODEC_ERR_STREAM_BUF_FULL=100` 等），**两套错误码不通用**，新增须放对应头。
- HDI 接口返回 `HDF_SUCCESS`/`HDF_ERR_*`（HDF 公共错误码），不使用 `CodecResult`。
- 新增错误码规则：C VDI 追加到 `CodecResult`/`ErrorCodeType` 枚举末尾不复用值域；HDI 层优先用 HDF 公共错误码，避免自定义。

## 权限与安全

- HDI IPC 入口由 HDF 鉴权，本仓无 `ohos.permission.*` 声明；passthrough 模式（主 codec `innerapi_tags = ["passthrough"]`，见 `hal/idl_service/BUILD.gn`）下同进程直连。
- `bundle.json` 的 `syscap` 为空，当前无 原生套件/d.ts 公共 API 评审冻结面，无系统应用 API 边界声明。
- 敏感信息约束：日志经 `utils/include/codec_log_wrapper.h` 的 CODEC_LOGI、CODEC_LOGE、CODEC_LOGW 宏，image 子域加 `LOG_TAG_IMAGE` 宏；dump 由 `CodecDfxService::DevCodecHostDump` 经 `DevHostRegisterDumpHost` 注册，避免输出码流明文与敏感参数。

## 兼容性与版本

- **IPC与序列化**：HDI IDL 接口码与序列化结构跨仓在 `drivers/interface/codec`，由 hdi-gen 生成 proxy/stub，**禁止重排/删除/改签名**，新增方法追加新接口码；`OmxCodecBuffer`（`hal/idl_service/include/codec_buffer_wrapper.h`）为本仓与 IDL parcel 间的转换包装，其字段变更须同步 IDL parcel 头与 `Convert` 函数两侧。
- **枚举与ID**：`componentId` 由 `CodecComponentManagerService::GetNextComponentId` 单调分配，非跨进程持久 ID；`ParamKey` 枚举值域按 codec 类型分段（`KEY_VIDEO_*`=`0x1000`、`KEY_SAMPLE_RATE`=`0x1500`、`KEY_VENDOR_START_NONE`=`0x60000000`），新增须遵守分段，厂商扩展用 `KEY_VENDOR_START_NONE` 以上区间。
- **HDI版本化**：主 codec 当前 V4_0（`ICodecComponent`）/V4_1（`ICodecComponentManager`）双 stub 依赖（`libcodec_stub_4.0`+`libcodec_stub_4.1`，见 `hal/idl_service/BUILD.gn`）；image V2_1（独立版本，不与主 codec 版本号对应）；zcodec V1_0。IDL 版本升级走 HDI 评审，minor/major 变更须新建版本目录与命名空间。
- **原生套件/公共API**：本仓当前无 原生套件/d.ts 公共 API；`codec_interface.h` 为 inner_kits 但无 syscap 冻结，演进须同步下游 multimedia。

## syscap与产品适配

- `bundle.json` 的 `syscap` 为空；`adapted_system_type` 为 `["standard"]`，仅标准系统适配，无 mini/small 适配。
- 特性开关（`codec.gni` 的 `declare_args()`）与 API 行为关系：`drivers_peripheral_codec_feature_support_hdi_v1` 控制 `MEDIA_INTERFACE_V1_0` 宏，翻转 `codec_interface.h`/`codec_type.h` 的 lite/标准类型集与 C API 签名（如 `CodecCreate`/`CodecQueueInput`/`CodecDequeueInput` 参数个数）；`drivers_peripheral_codec_feature_set_omx_role` 控制 `SUPPORT_ROLE` 宏影响 `CodecComponentService::SetComponentRole`；`drivers_peripheral_codec_feature_support_dma_buffer` 影响 `hal/idl_service/src/codec_dma_buffer.cpp` 的 buffer 分配路径。
- 所有特性开关默认 `false`；翻转默认值必须同步 `bundle.json` 的 `component.features` 列表（两者须一致）。

## DFX要求

- HiLog：日志宏 `utils/include/codec_log_wrapper.h`，image 子域编译宏 `LOG_TAG_IMAGE`（见 `image/BUILD.gn` `defines`）；HDF 侧用 HDF_LOGI、HDF_LOGE（见 `zcodec/hdi_z_factory_driver.cpp`）。
- HiTrace：主 codec 与 image 依赖 `hitrace:hitrace_meter`（见 `hal/idl_service/BUILD.gn`、`image/BUILD.gn`），新增耗时/错误路径须打 trace。
- Dump：`CodecDfxService::DevCodecHostDump`/`GetCodecComponentListInfo`/`GetCodecMemoryInfo`（见 `hal/idl_service/include/codec_dfx_service.h`）经 `DevHostRegisterDumpHost` 注册，提供组件列表与内存信息 dump；新增可观测信息须接入此路径。
- hisysevent.yaml：本仓当前未发现 hisysevent 定义文件，新增 API 的关键错误/耗时事件待核实（本仓未见 hisysevent 配置）。

## 变更检查清单

### 新增API

- [ ] 声明位置符合"命名与风格"规则（对外 C API 放 `interfaces/include/`，HDI 服务实现放对应子域，VDI 插件契约放 `*/vdi/`）
- [ ] 错误码已在 `codec_type.h`/`codec_lite_type.h`（C VDI）或 HDF 公共错误码（HDI）中追加
- [ ] 权限/syscap/适配范围已评估并声明（当前 `syscap` 为空、仅 standard 适配）
- [ ] 模块特有同步点：HDI IDL 跨仓 `drivers/interface/codec`（及 `image`/`zcodec` 子目录）已同步评审；VDI 插件 `.so` 符号/函数指针表已同步厂商实现；特性开关已同步 `codec.gni` 与 `bundle.json` features
- [ ] 单测/接口测试已新增（测试目标 `hdf_test_media_codec`，见 `bundle.json` `build.test`）
- [ ] [api-inventory.md](api-inventory.md) 与 [codec-Api.md](codec-Api.md) 已同步新条目

### 修改API

- [ ] 签名/语义/返回值变化的影响域已核对（消费者视图中的已知消费方：多媒体框架、图像框架、厂商 VDI .so）
- [ ] 兼容性评估完成（HDI IDL 评审结论，或 `OmxCodecBuffer` parcel 两侧已同步）
- [ ] 序列化/协议变更的两侧（proxy/stub）已同步（IDL 改在 `drivers/interface/codec`，禁止手改 hdi-gen 产物）
- [ ] 相关知识条目已更新到新语义

### 删除/废弃API

- [ ] 消费方已确认（无消费或已迁移）；deprecated 标注与替代说明已给出
- [ ] [api-inventory.md](api-inventory.md) 稳定性边界声明未违反（HDI IDL 禁删改重排，VDI 插件符号禁随意删）
