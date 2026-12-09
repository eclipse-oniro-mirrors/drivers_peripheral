# codec API实体知识

按API组组织，每组一张五维表：**接口定义、语义与场景、规格与约束、知识关联、代码与符号**。路径相对仓根；涉及的运行机制细节见 [../knowledge/](../knowledge/)（如存在），本页聚焦"对外契约"。本仓无 docs/knowledge/，相关知识关联写"无"。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09
> API分组与总览见 [api-inventory.md](api-inventory.md)；只摘录本模块**对外承诺**的方法，内部辅助函数不入本页。

## Codec VDI C API（codec_interface.h）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/include/codec_interface.h`（`libcodec_vdi_headers`，见 `hal/BUILD.gn`）；类型来自 `interfaces/include/codec_type.h`、`interfaces/include/codec_common_type.h`，lite 路径另含 `interfaces/include/codec_lite_type.h`、`interfaces/include/codec_common_lite_type.h` |
| 关键方法 | `int32_t CodecInit(void)` — 进程级初始化编解码子模块；`int32_t CodecDeinit(void)` — 反初始化；`int32_t CodecEnumerateCapability(uint32_t index, CodecCapability *cap)` — 按索引枚举能力；`int32_t CodecGetCapability(AvCodecMime mime, CodecType type, uint32_t flags, CodecCapability *cap)` — 按类型取能力；`int32_t CodecCreate(const char* name, CODEC_HANDLETYPE *handle)` — 按名创建组件（`MEDIA_INTERFACE_V1_0` 下签名为 `CodecCreate(name, attr, len, handle)`）；`int32_t CodecCreateByType(CodecType type, AvCodecMime mime, CODEC_HANDLETYPE *handle)` — 按类型创建；`int32_t CodecDestroy(CODEC_HANDLETYPE handle)`；`int32_t CodecSetPortMode(CODEC_HANDLETYPE handle, DirectionType type, BufferMode mode)`；`int32_t CodecSetParameter/CodecGetParameter(CODEC_HANDLETYPE handle, Param*, int)`；`int32_t CodecStart/CodecStop/CodecReset/CodecFlush`；`int32_t CodecQueueInput`、`int32_t CodecDequeueInput`、`int32_t CodecQueueOutput`、`int32_t CodecDequeueOutput`；`int32_t CodecSetCallback(CODEC_HANDLETYPE handle, const CodecCallback *cb, UINTPTR instance)` |
| 数据类型 | `CODEC_HANDLETYPE`（`void*` 组件上下文）；`ParamKey`（参数索引枚举，`KEY_MIMETYPE`/`KEY_VIDEO_WIDTH`/`KEY_BITRATE` 等）；`Param`（`{key,val,size}`）；`CodecCapability`（能力结构，含 mime/type/profiles/分辨率范围/码率范围/buffer 分配掩码）；`InputInfo`/`OutputInfo`（带 `CodecBufferInfo buffers[0]` 柔性数组）；`CodecCallback`（`OnEvent`/`InputBufferAvailable`/`OutputBufferAvailable` 三个函数指针）；`CodecResult`（错误码枚举，`CODEC_SUCCESS=0`、`CODEC_ERR_*` 系列 `0x8000100x`） |
| 获取方式 | 调用方直接链接 VDI 实现 .so 取得 C 函数符号；本仓仅以 `libcodec_vdi_headers` 导出头，不提供函数实现（实现由厂商 VDI .so 提供） |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | legacy/lite 编解码 VDI C API：覆盖组件生命周期（Init/Create/Start/Stop/Reset/Flush/Destroy）、参数读写、输入输出 buffer 队列、异步回调注册。`CodecQueueInput`/`CodecQueueOutput` 返回值为"受理成功"而非"处理完成"，处理完成经 `CodecCallback` 异步通知 |
| 典型调用流程 | `CodecInit` → `CodecGetCapability`/`CodecEnumerateCapability` 选型 → `CodecCreate` 取 handle → `CodecSetPortMode`+`CodecSetParameter` → `CodecSetCallback` → `CodecStart` → 循环 `CodecQueueInput`/`CodecDequeueOutput` → `CodecStop` → `CodecDestroy` → `CodecDeinit` |
| 前置条件 | `CodecInit` 进程内只需调一次；`CodecCreate` 前需先获取能力确认 mime/type 支持；`CodecSetParameter` 须在 `CodecCreate` 后、`CodecStart` 前；回调须在 `CodecStart` 前注册 |
| 后置状态 | `CodecDestroy` 后 handle 失效不可再用；`CodecFlush` 清缓存用于 seek 场景；`CodecReset` 回到非执行态但保留组件，失败路径不保留半初始化组件 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无（进程内 VDI C API，非 IPC 入口，无 ohos.permission 声明） |
| 错误码 | 定义于 `interfaces/include/codec_type.h` 的 `CodecResult`：`CODEC_SUCCESS=0`、`CODEC_ERR_UNKOWN=0x80001000`、`CODEC_ERR_INVALID_NAME=0x80001001`、`CODEC_ERR_INVALID_MIME=0x80001002`、`CODEC_ERR_INVALID_PARAM=0x80001003`、`CODEC_ERR_INVALID_CODEC=0x80001004`、`CODEC_ERR_INVALID_OP=0x80001005`、`CODEC_ERR_UNSUPPORT_PARAM=0x80001006`、`CODEC_ERR_NOT_INIT=0x80001007`、`CODEC_ERR_NOT_READY=0x80001008`、`CODEC_ERR_NOT_FOUND=0x80001009`、`CODEC_ERR_NO_MEMORY=0x8000100A`、`CODEC_ERR_TIMEOUT=0x8000100B`、`CODEC_ERR_INVALID_BUFFER=0x8000100C`；lite 路径（`codec_lite_type.h`）错误码集合不同，用 `ErrorCodeType`（`CODEC_SUCCESS=0`、`CODEC_ERR_STREAM_BUF_FULL=100` 等） |
| 线程与并发 | `CodecInit` 进程级只需一次；buffer 队列接口可跨线程调用但同一 handle 的队列操作需调用方自行串行化；回调在 VDI 实现线程触发，回调内禁止阻塞或反向同步调用组件接口 |
| 容量与配额 | `CodecDequeueInput`、`CodecDequeueOutput` 的 `timeoutMs` 注释建议一般不大于 3 秒；具体 buffer 数量上限由 `CodecCapability` 的 inputBufferNum、outputBufferNum 范围决定 |
| 稳定性等级 | 自由演进（inner_kits 头，当前无 syscap 冻结）；`MEDIA_INTERFACE_V1_0` 宏切换 lite/标准两套类型集，签名随之变化（如 `CodecCreate`、`CodecQueueInput`、`CodecDequeueInput` 参数个数不同） |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | OMX 编解码核心（`hal/idl_service/include/codec_omx_core.h` 的 `CodecOMXCore` 动态加载 OMX .so） |
| 下游影响 | 组件创建后驱动硬件编解码器动作；回调通知上层 buffer 可用与事件 |
| 平级关联 | 与 HDI 路径（`CodecComponentManagerService`）功能重叠但形态不同：本组为进程内 C VDI，HDI 组为跨进程 IPC；`MEDIA_INTERFACE_V1_0` 决定走 lite 还是标准类型集 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/include/codec_interface.h` |
| 实现入口 | 本仓不提供实现；头导出库 `hal/BUILD.gn` 的 `libcodec_vdi_headers`（仅 `public_configs`，无源文件） |
| IPC接口码/协议 | 无（进程内 C API） |
| 测试参考 | `test/fuzztest/hdi_fuzzer/codec*_fuzzer/`（多个 fuzzer 覆盖 CreateComponent/SetParameter/QueueBuffer 等同名语义）；`test/unittest/idl_omx/codec_hdi_omx_enc_test.cpp`、`test/unittest/idl_omx/codec_hdi_omx_dec_test.cpp` 为 HDI 等价路径用法佐证 |

## Codec Component Manager HDI（V4_1）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | 实现头 `hal/idl_service/include/codec_component_manager_service.h`（类 `CodecComponentManagerService`，命名空间 `OHOS::HDI::Codec::V4_1`）；IDL 接口跨仓 `drivers/interface/codec/v4_1/ICodecComponentManager.idl`；服务库 `libcodec_component_manager_service_4.1`、驱动库 `libcodec_driver`（见 `hal/idl_service/BUILD.gn`） |
| 关键方法 | `int32_t GetComponentNum(int32_t &count)` — 取组件能力总数；`int32_t GetComponentCapabilityList(std::vector<CodecCompCapability> &capList, int32_t count)` — 取能力列表；`int32_t QueryIfDecoderSupportThisXPS(const std::string& mime, const sptr<ParcelableBuffer>& xps, bool& isSupport)` — 查询解码器是否支持某 XPS（SPS/PPS）；`int32_t CreateComponent(sptr<ICodecComponent> &component, uint32_t &componentId, const std::string &compName, int64_t appData, const sptr<ICodecCallback> &callbacks)` — 创建组件并返回 `ICodecComponent` 代理；`int32_t DestroyComponent(uint32_t componentId)` — 销毁组件 |
| 数据类型 | `CodecCompCapability`（IDL 定义，含 compName/type/role/profiles/分辨率/码率范围）；`ICodecComponent`、`ICodecCallback`（IDL 接口对象）；`ParcelableBuffer`（XPS 查询入参） |
| 获取方式 | 消费方经 `ICodecComponentManager::Get()` 取 proxy；本仓 `CodecComponentManagerService::GetInstance()` 单例提供服务端实现，由 `libcodec_driver` 的 `HdfCodecComponentManagerDriverBind` 经 `ObjectCollector` 注册 stub |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 编解码组件管理器：枚举平台编解码能力、按名创建/销毁组件、查询解码器对特定码流配置（XPS）的支持。`CreateComponent` 返回成功表示组件已创建并分配 componentId，但组件此时处于 `CODEC_STATE_LOADED`，需后续 `SendCommand(CODEC_COMMAND_STATE_SET, CODEC_STATE_IDLE)` 推进状态机 |
| 典型调用流程 | `GetComponentNum` → `GetComponentCapabilityList` 选型 → `CreateComponent` 取 `ICodecComponent` + componentId → （进入 `CodecComponent HDI` 组操作）→ `DestroyComponent` |
| 前置条件 | HDI 服务已由 `codec_component_manager_service` 驱动模块加载；`CreateComponent` 须传有效 `compName`（空名返回失败，见测试 `HdfCodecHdiCreateComponentTest_001`）与有效 `callbacks`（nullptr 返回失败，见测试 `HdfCodecHdiCreateComponentTest_002`） |
| 后置状态 | `DestroyComponent` 后 componentId 失效；`DestroyComponentByDtor` 为析构路径内部清理，不对外承诺 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | HDI IPC 入口由 HDF 鉴权，无 ohos.permission 声明；passthrough 模式（`innerapi_tags = ["passthrough"]`）下同进程直连 |
| 错误码 | 返回 `HDF_SUCCESS`/`HDF_ERR_*`（HDF 公共错误码）；空名/空 callback 创建返回失败（测试佐证） |
| 线程与并发 | `GetInstance()` 单例；`componentMap_` 由内部锁保护；`CreateComponent`/`DestroyComponent` 线程安全 |
| 容量与配额 | 组件并发数由平台 OMX 实现能力决定；`componentId` 由 `GetNextComponentId` 单调分配 |
| 稳定性等级 | HDI版本化（IDL 在 `drivers/interface/codec`，V4_0/V4_1 双 stub 库依赖）；本仓为实现方，IDL 变更需走 HDI 评审 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `ComponentMgr`（`hal/idl_service/include/component_mgr.h`）加载 OMX .so 创建底层组件；`CodecComponentConfig` 从 HCS 设备资源节点加载能力表 |
| 下游影响 | 创建的 `CodecComponentService` 持有 `ComponentNode`，驱动 OMX 硬件编解码器；回调经 `ICodecCallback` 回上层 |
| 平级关联 | 与 `CodecComponent HDI（V4_0）` 是 manager/component 关系：manager 创建 component，component 执行编解码；与 `Codec VDI C API` 功能重叠但跨进程形态 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `hal/idl_service/include/codec_component_manager_service.h` |
| 实现入口 | `hal/idl_service/src/codec_component_manager_service.cpp`（`CodecComponentManagerService::GetInstance`/`CreateComponent`/`DestroyComponent`）；驱动入口 `hal/idl_service/src/codec_component_manager_driver.cpp`（moduleName `codec_component_manager_service`） |
| IPC接口码/协议 | IDL stub（跨仓 `drivers/interface/codec/v4_1/ICodecComponentManager.idl` 经 hdi-gen 生成），本仓依赖 `libcodec_stub_4.0`、`libcodec_stub_4.1` |
| 测试参考 | `test/unittest/idl_omx/codec_hdi_manager_test.cpp`（`HdfCodecHdiGetComponentNumTest_001`、`HdfCodecHdiGetCapabilityListTest_001`、`HdfCodecHdiCreateComponentTest_003` 为标准用法范例） |

## Codec Component HDI（V4_0）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | 实现头 `hal/idl_service/include/codec_component_service.h`（类 `CodecComponentService`，命名空间 `OHOS::HDI::Codec::V4_0`）；IDL 接口跨仓 `drivers/interface/codec/v4_0/ICodecComponent.idl`；随 `libcodec_component_manager_service_4.1` 产出 |
| 关键方法 | `int32_t GetComponentVersion(CompVerInfo &verInfo)`；`int32_t SendCommand(CodecCommandType cmd, uint32_t param, const std::vector<int8_t> &cmdData)` — 状态机控制；`int32_t GetParameter/SetParameter(uint32_t index, ...)`；`int32_t GetConfig/SetConfig(uint32_t index, ...)`；`int32_t GetExtensionIndex(const std::string &paramName, uint32_t &indexType)`；`int32_t GetState(CodecStateType &state)`；`int32_t UseBuffer/AllocateBuffer/FreeBuffer(uint32_t portIndex, OmxCodecBuffer...)`；`int32_t EmptyThisBuffer(const OmxCodecBuffer &buffer)` — 送入待解码/编码数据；`int32_t FillThisBuffer(const OmxCodecBuffer &buffer)` — 送出已用输出 buffer 重填；`int32_t SetCallbacks(const sptr<ICodecCallback> &callbacks, int64_t appData)`；`int32_t ComponentDeInit()`；`int32_t UseEglImage(...)`；`int32_t ComponentRoleEnum(std::vector<uint8_t> &role, uint32_t index)`；`int32_t SetParameterWithBuffer(uint32_t index, ...)` |
| 数据类型 | `OmxCodecBuffer`（本仓包装结构 `hal/idl_service/include/codec_buffer_wrapper.h`：bufferId/bufferType/bufferhandle/fd/fenceFd/pts/flag 等）；`CodecCommandType`、`CodecStateType`（`CODEC_STATE_LOADED`/`CODEC_STATE_IDLE`/`CODEC_STATE_EXECUTING` 等）；`CompVerInfo` |
| 获取方式 | 由 `CodecComponentManagerService::CreateComponent` 返回，不独立获取 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 单个编解码组件实例操作：状态机推进（`SendCommand`）、参数读写、buffer 分配/使用/释放、数据收发（`EmptyThisBuffer` 入、`FillThisBuffer` 出）。`EmptyThisBuffer`/`FillThisBuffer` 返回受理成功，处理完成经 `ICodecCallback` 异步通知 |
| 典型调用流程 | `CreateComponent` → `SetCallbacks` → `SendCommand(STATE_SET, IDLE)` → `UseBuffer`/`AllocateBuffer`（port 0 输入、port 1 输出）→ `SendCommand(STATE_SET, EXECUTING)` → 循环 `EmptyThisBuffer`/`FillThisBuffer` → `SendCommand(STATE_SET, IDLE)` → `FreeBuffer` → `SendCommand(STATE_SET, LOADED)` → `ComponentDeInit`（或 manager `DestroyComponent`） |
| 前置条件 | 组件须处于正确状态机档位（如 `AllocateBuffer` 需 IDLE 态）；`SUPPORT_ROLE` 宏（`drivers_peripheral_codec_feature_set_omx_role`）开启时 `SetComponentRole` 设置 OMX role |
| 后置状态 | `ComponentDeInit` 释放 `ComponentNode` 与 OMX 资源；状态机异常由 `GetState` 查询 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | HDI IPC 入口由 HDF 鉴权，无 ohos.permission 声明 |
| 错误码 | 返回 `HDF_SUCCESS`/`HDF_ERR_*`；OMX 层错误经 `OMX_ERRORTYPE` 映射 |
| 线程与并发 | `nodeMutex_` 保护 `ComponentNode`；`ComponentNode` 内 `poolMutex_`（shared_mutex）保护 buffer 池；状态等待 `WaitStateChange` 最大 `maxStateWaitTime=10000`×`maxStateWaitCount=100` |
| 容量与配额 | buffer 数量受 OMX port 定义限制；fence fd 同步等待超时 `TIME_WAIT_MS=10`（`icodec_buffer.h`） |
| 稳定性等级 | HDI版本化（V4_0 IDL）；`OmxCodecBuffer` 为本仓与 IDL 序列化结构的转换包装，结构变更须同步 IDL parcel |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `ComponentNode`（`hal/idl_service/include/component_node.h`）封装 OMX 句柄与 buffer 池；`ICodecBuffer`（`hal/idl_service/include/icodec_buffer.h`）抽象 buffer 策略（share/dma/dyna/handle） |
| 下游影响 | OMX `EmptyThisBuffer`/`FillThisBuffer` 触发硬件编解码；回调 `OnEmptyBufferDone`/`OnFillBufferDone`/`OnEvent` 回上层 |
| 平级关联 | 与 `Codec VDI C API` 的 `CodecQueueInput`/`CodecDequeueOutput` 是不同形态的等价数据通路 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `hal/idl_service/include/codec_component_service.h` |
| 实现入口 | `hal/idl_service/src/codec_component_service.cpp`（`CodecComponentService::SendCommand`/`EmptyThisBuffer`/`FillThisBuffer` 等）；底层 `hal/idl_service/src/component_node.cpp`、`hal/idl_service/src/codec_omx_core.cpp` |
| IPC接口码/协议 | IDL stub `libcodec_stub_4.0`/`libcodec_stub_4.1`（跨仓生成）；`OmxCodecBuffer` 序列化转换见 `hal/idl_service/include/codec_buffer_wrapper.h` 的 `Convert` |
| 测试参考 | `test/unittest/idl_omx/codec_hdi_omx_enc_test.cpp`、`test/unittest/idl_omx/codec_hdi_omx_dec_test.cpp`（状态机推进+buffer 收发完整闭环）；fuzz: `test/fuzztest/hdi_fuzzer/codechdi_fuzzer` 等同目录多个 |

## Codec Image HDI（V2_1）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | 实现头 `image/hdi_service/include/codec_image_service.h`（类 `CodecImageService`，命名空间 `OHOS::HDI::Codec::Image::V2_1`）；IDL 接口跨仓 `drivers/interface/codec/image/v2_1/ICodecImage.idl`；服务库 `libcodec_image_service_2.1`、驱动库 `libcodec_image_driver`（见 `image/BUILD.gn`） |
| 关键方法 | `int32_t NotifyPowerOn(enum CodecImageRole role)` — 上电通知；`int32_t GetImageCapability(std::vector<CodecImageCapability>& capList)` — 取图像编解码能力；`int32_t Init(enum CodecImageRole role)` / `int32_t DeInit(enum CodecImageRole role)` — 按角色初始化/反初始化；`int32_t DoJpegDecode(const CodecImageBuffer& inBuffer, const CodecImageBuffer& outBuffer, const CodecJpegDecInfo& decInfo)` — JPEG 硬件解码；`int32_t AllocateInBuffer(CodecImageBuffer& inBuffer, uint32_t size, CodecImageRole role)` / `int32_t FreeInBuffer(const CodecImageBuffer& buffer)` — 输入 buffer 管理；`int32_t DoHeifEncode(const std::vector<ImageItem>&, const std::vector<MetaItem>&, const std::vector<ItemRef>&, const SharedBuffer& output, uint32_t& filledLen)` — HEIF 编码；`int32_t DoHeifDecode(const std::vector<sptr<Ashmem>>& inputs, const sptr<NativeBuffer>& output, const CodecHeifDecInfo& decInfo)` — HEIF 解码 |
| 数据类型 | `CodecImageRole`（如 `CODEC_IMAGE_JPEG`）、`CodecImageBuffer`、`CodecImageCapability`、`CodecJpegDecInfo`、`ImageItem`/`MetaItem`/`ItemRef`/`SharedBuffer`、`CodecHeifDecInfo`（IDL 定义） |
| 获取方式 | 消费方经 `ICodecImage::Get()` 取 proxy；本仓 `CodecImageService` 实例提供服务端，由 `libcodec_image_driver`（moduleName `libcodec_image_service`）注册 stub |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 图像编解码服务：JPEG 硬件解码、HEIF 编码/解码，按 `CodecImageRole` 区分子能力。`Init`/`DeInit` 按 role 管理子能力生命周期；`DoJpegDecode`/`DoHeifEncode`/`DoHeifDecode` 为同步执行接口 |
| 典型调用流程 | JPEG 解码：`Init(CODEC_IMAGE_JPEG)` → `GetImageCapability` → `AllocateInBuffer` → `DoJpegDecode` → `FreeInBuffer` → `DeInit(CODEC_IMAGE_JPEG)` |
| 前置条件 | `Init` 成功后方可调用对应 role 的操作；输入 buffer 大小须在 `(0, CODEC_IMAGE_MAX_BUFFER_SIZE]`（`50*1024*1024`，见 `image/hdi_service/include/codec_image_service.h`），0 或超限返回失败（见测试 `HdfCodecHdiAllocateInBufferTest_001`/`_002`） |
| 后置状态 | `DeInit` 释放对应 role 资源；`FreeInBuffer` 释放输入 buffer，未分配的 id 调用 `FreeInBuffer` 返回成功（见测试 `HdfCodecHdiFreeInBufferTest_001`） |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | HDI IPC 入口由 HDF 鉴权，无 ohos.permission 声明 |
| 错误码 | 返回 `HDF_SUCCESS`/`HDF_ERR_*`；buffer 大小越界返回失败 |
| 线程与并发 | `CodecJpegService` 内 `mutex_`/`initMutex_` 保护；`CodecHeifDecodeService` 内 `mutex_` 保护厂商库加载 |
| 容量与配额 | 单 buffer 上限 `CODEC_IMAGE_MAX_BUFFER_SIZE = 50*1024*1024` |
| 稳定性等级 | HDI版本化（IDL 在 `drivers/interface/codec/image`，V2_1，版本独立于主 codec V4_0） |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `CodecJpegCore`（`image/jpeg/include/codec_jpeg_core.h`）动态加载 `libjpeg_vdi_impl.z.so`；`CodecHeifEncodeService`/`CodecHeifDecodeService` 分别加载 `libheif_vdi_impl.z.so`/`libheifdecode_vdi_impl.z.so`；`CodecImageConfig` 从 HCS 加载图像能力 |
| 下游影响 | 驱动 JPEG/HEIF 硬件编解码器；`NotifyPowerOn` 触发硬件上电 |
| 平级关联 | 与主 codec HDI 独立版本管理（image V2_1 vs 主 codec V4_0/V4_1，版本号不对应） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `image/hdi_service/include/codec_image_service.h` |
| 实现入口 | `image/hdi_service/src/codec_image_service.cpp`（`CodecImageService::DoJpegDecode`/`DoHeifEncode`/`DoHeifDecode` 等转发到子服务）；驱动入口 `image/hdi_service/src/codec_image_driver.cpp`（moduleName `libcodec_image_service`）；子服务 `image/jpeg/src/codec_jpeg_service.cpp`、`image/heif/src/codec_heif_encode_service.cpp`、`image/heif/src/codec_heif_decode_service.cpp` |
| IPC接口码/协议 | IDL stub `libimage_stub_2.1`（跨仓 `drivers/interface/codec/image` 生成）；`libcodec_image_driver.versionscript` 控制驱动导出符号（`image/BUILD.gn`） |
| 测试参考 | `test/unittest/hdi_image/codec_hdi_jpeg_test.cpp`（JPEG 全流程）、`test/unittest/hdi_image/codec_hdi_heif_encode_test.cpp`、`test/unittest/hdi_image/codec_hdi_heif_decode_test.cpp` |

## JPEG VDI 插件契约（codec_jpeg_vdi.h）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `image/vdi/codec_jpeg_vdi.h`；厂商实现库 `libjpeg_vdi_impl.z.so`（宏 `CODEC_JPEG_VDI_LIB_NAME`） |
| 关键方法 | 函数指针表 `ICodecJpegHwi`：`JpegInit`/`JpegDeInit`/`AllocateInBuffer(BufferHandle **, uint32_t)`/`FreeInBuffer(BufferHandle *)`/`DoJpegDecode(BufferHandle *, BufferHandle *, const CodecJpegDecInfo *)`/`NotifyPowerOn`；导出符号 `struct ICodecJpegHwi *GetCodecJpegHwi(void)` |
| 数据类型 | `CodecJpegDecInfo`（解码参数：宽高/精度/分量/量化表/哈夫曼表/region/sampleSize 等，定义于本头）、`CodecImageRegion`、`CodecJpegQuantTable`、`CodecJpegHuffTable`、`CodecJpegCompInfo` |
| 获取方式 | `CodecJpegCore::AddVendorLib`（`image/jpeg/include/codec_jpeg_core.h`）dlopen `libjpeg_vdi_impl.z.so` 取 `GetCodecJpegHwi` 符号，返回 `ICodecJpegHwi*` 函数指针表 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 厂商 JPEG 硬件解码 VDI 插件二进制契约：本仓 `CodecJpegCore` 通过 dlopen 加载厂商 .so，调用函数指针表完成硬件 JPEG 解码 |
| 典型调用流程 | dlopen → `GetCodecJpegHwi` 取指针表 → `JpegInit` → `AllocateInBuffer` → `DoJpegDecode` → `FreeInBuffer` → `JpegDeInit` |
| 前置条件 | 厂商 .so 存在且导出 `GetCodecJpegHwi`；`BufferHandle` 由调用方分配 |
| 后置状态 | `JpegDeInit` 释放硬件会话 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无（进程内 dlopen 插件契约） |
| 错误码 | 返回 `int32_t`，`HDF_SUCCESS`/`HDF_ERR_*` |
| 线程与并发 | 由 `CodecJpegService` 的 `mutex_`/`initMutex_` 串行化 |
| 容量与配额 | 无（由厂商实现决定） |
| 稳定性等级 | 自由演进（VDI .so 符号名 `GetCodecJpegHwi`、函数指针表结构为本仓与厂商二进制契约，结构变更需双方同步） |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | 无 |
| 下游影响 | 驱动厂商 JPEG 硬件解码器 |
| 平级关联 | 与 HEIF VDI 插件契约形态一致（函数指针表 + 导出符号），但 `.so` 名与结构不同 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `image/vdi/codec_jpeg_vdi.h` |
| 实现入口 | 厂商实现（不在本仓）；本仓加载方 `image/jpeg/src/codec_jpeg_core.cpp`（`CodecJpegCore::AddVendorLib`） |
| IPC接口码/协议 | 无 |
| 测试参考 | `test/unittest/hdi_image/codec_hdi_jpeg_test.cpp`（经 HDI 层间接验证 VDI 契约） |

## HEIF VDI 插件契约（codec_heif_vdi.h / codec_heif_decode_vdi.h）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `image/vdi/codec_heif_vdi.h`（编码）、`image/vdi/codec_heif_decode_vdi.h`（解码）；厂商库 `libheif_vdi_impl.z.so`（`CODEC_HEIF_VDI_LIB_NAME`）、`libheifdecode_vdi_impl.z.so`（`CODEC_HEIF_DECODE_VDI_LIB_NAME`） |
| 关键方法 | 编码函数指针表 `ICodecHeifHwi`：`DoHeifEncode(const std::vector<ImageItem>&, const std::vector<MetaItem>&, const std::vector<ItemRef>&, SharedBuffer&)`，导出符号 `GetCodecHeifHwi`；解码函数指针表 `ICodecHeifDecodeHwi`：`DoHeifDecode(const std::vector<sptr<Ashmem>>&, const sptr<SurfaceBuffer>&, const CodecHeifDecInfo&)`，导出符号 `GetCodecHeifDecodeHwi` |
| 数据类型 | `ImageItem`/`MetaItem`/`SharedBuffer`/`ItemRef`（IDL 定义，本头提供 `Convert*` 适配函数，见 `image/vdi/codec_heif_vdi.h`）；`CodecHeifDecInfo`（IDL 定义） |
| 获取方式 | `CodecHeifEncodeService`（`image/heif/include/codec_heif_encode_service.h`）、`CodecHeifDecodeService::LoadVendorLib`（`image/heif/include/codec_heif_decode_service.h`）dlopen 厂商 .so 取导出符号 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 厂商 HEIF 硬件编/解码 VDI 插件二进制契约：本仓通过 dlopen 加载厂商 .so，调用函数指针表完成 HEIF 编解码 |
| 典型调用流程 | 编码：dlopen `libheif_vdi_impl.z.so` → `GetCodecHeifHwi` → `DoHeifEncode`；解码：dlopen `libheifdecode_vdi_impl.z.so` → `GetCodecHeifDecodeHwi` → `DoHeifDecode` |
| 前置条件 | 厂商 .so 存在且导出对应符号；`CodecHeifDecodeService::LoadVendorLib` 失败时 `DoHeifDecode` 返回错误 |
| 后置状态 | 无显式 DeInit（按调用粒度执行） |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无（进程内 dlopen 插件契约） |
| 错误码 | 返回 `int32_t`，`HDF_SUCCESS`/`HDF_ERR_*` |
| 线程与并发 | `CodecHeifDecodeService` 内 `mutex_` 保护厂商库加载 |
| 容量与配额 | 无（由厂商实现决定） |
| 稳定性等级 | 自由演进（VDI .so 符号名与函数指针表结构为二进制契约，结构变更需双方同步；`ImageItem` 等 `Convert*` 适配函数随 IDL 类型变更需同步） |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | IDL 类型跨仓 `drivers/interface/codec/image/v2_1/CodecImageType.idl` |
| 下游影响 | 驱动厂商 HEIF 硬件编解码器 |
| 平级关联 | 与 JPEG VDI 插件契约形态一致；编码与解码为两个独立 .so 与函数指针表 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `image/vdi/codec_heif_vdi.h`、`image/vdi/codec_heif_decode_vdi.h` |
| 实现入口 | 厂商实现（不在本仓）；本仓加载方 `image/heif/src/codec_heif_encode_service.cpp`、`image/heif/src/codec_heif_decode_service.cpp` |
| IPC接口码/协议 | 无 |
| 测试参考 | `test/unittest/hdi_image/codec_hdi_heif_encode_test.cpp`、`test/unittest/hdi_image/codec_hdi_heif_decode_test.cpp`（经 HDI 层间接验证） |

## Z-Codec HDI（V1_0）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | 实现头 `zcodec/hdi_z_factory_service.h`（类 `HdiZFactoryService`，命名空间 `OHOS::HDI::Codec::Zcodec::V1_0`）；IDL 接口跨仓 `drivers/interface/codec/zcodec/v1_0/HdiZFactory.idl`；服务库 `libhdi_z_factory_service_1.0`、驱动库 `libzcodec_driver`（见 `zcodec/BUILD.gn`） |
| 关键方法 | `int32_t GetCapabilities(std::vector<HdiCapability>& caps)` — 取 Z-Codec 能力；`int32_t CreateByStandard(int32_t standard, bool isEncoder, const sptr<HdiZCallback>& cb, const sptr<ParcelableParam>& param, sptr<HdiZComponent>& instance)` — 按标准创建组件；`int32_t CreateByName(const std::string& name, const sptr<HdiZCallback>& cb, const sptr<ParcelableParam>& param, sptr<HdiZComponent>& instance)` — 按名创建组件 |
| 数据类型 | `HdiCapability`（含 `standard`/`componentType`/`name`）、`HdiZComponent`（组件接口对象）、`HdiZCallback`（回调：`OnEvent`/`OnBuffersBinded`/`OnBuffersUnbinded`/`OnInputBuffersDone`/`OnOutputBuffersDone`）、`ParcelableParam`、`HdiZBufferInfo`、`HdiBufferWithId` |
| 获取方式 | 消费方经 `HdiZFactory::Get(isPassthrough)` 取 proxy（支持 passthrough/IPC 双模式，见测试 `ZCodecHdiEncTest::SetUp`）；本仓 `HdiZFactoryService` 实例提供服务端，由 `libzcodec_driver`（`HdfHdiZFactoryDriverBind`）注册 stub |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 下一代 Z-Codec 工厂：枚举能力、按标准或按名创建 `HdiZComponent`。`CreateByStandard`/`CreateByName` 返回组件代理，后续经 `HdiZComponent` 接口操作（组件接口定义跨仓） |
| 典型调用流程 | `HdiZFactory::Get` → `GetCapabilities` 选型（按 `standard`+`componentType` 匹配）→ `CreateByStandard`/`CreateByName` 取 `HdiZComponent` → （组件操作）→ 释放 |
| 前置条件 | 平台支持 Z-Codec（`GetCapabilities` 返回非空，否则测试 `GTEST_SKIP`）；`HdiZCallback` 须有效 |
| 后置状态 | 组件释放后 `HdiZComponent` 失效 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | HDI IPC 入口由 HDF 鉴权，无 ohos.permission 声明；支持 passthrough 模式 |
| 错误码 | 返回 `HDF_SUCCESS`/`HDF_ERR_*`；平台不支持时 `GetCapabilities` 返回空能力，消费方应跳过 |
| 线程与并发 | `HdiZFactoryService` 内 `mtx_` 保护；`vdiHandle_` 厂商库句柄单例 |
| 容量与配额 | 无（由厂商 VDI 实现决定） |
| 稳定性等级 | HDI版本化（IDL 在 `drivers/interface/codec/zcodec`，V1_0）；命名前缀 `HdiZ`，与主 codec `I` 前缀严格区分 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | 厂商 VDI .so `libzcodec_vdi_impl.z.so`（`zcodec/vdi/zcodec_vdi.h` 的 `SONAME`），dlopen 取 `GetZCapability`/`CreateZComponentByStandardVdi`/`CreateZComponentByNameVdi` 符号 |
| 下游影响 | 创建的 `HdiZComponent` 驱动下一代编解码硬件；回调经 `HdiZCallback` 通知 buffer 绑定/解绑/完成事件 |
| 平级关联 | 与主 codec HDI（`ICodecComponentManager`）功能域相近但架构代际不同；命名前缀 `HdiZ` vs `I` 是关键区分，禁止混淆 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `zcodec/hdi_z_factory_service.h` |
| 实现入口 | `zcodec/hdi_z_factory_service.cpp`（`HdiZFactoryService::GetCapabilities`/`CreateByStandard`/`CreateByName`）；驱动入口 `zcodec/hdi_z_factory_driver.cpp`（`HdfHdiZFactoryDriverBind`） |
| IPC接口码/协议 | IDL stub `libzcodec_stub_1.0`（跨仓 `drivers/interface/codec/zcodec` 生成）；依赖 `video_parcel_headers` |
| 测试参考 | `test/unittest/zcodec_unittest/zcodec_enc_idl_test.cpp`、`test/unittest/zcodec_unittest/zcodec_dec_idl_test.cpp`（passthrough/IPC 双模式参数化）、`test/unittest/zcodec_unittest/zcodec_enc_idl_edge_test.cpp`、`test/unittest/zcodec_unittest/zcodec_dec_idl_edge_test.cpp`；fuzz: `test/fuzztest/zcodec_fuzzer/zcodec_endecode_fuzzer.cpp` |

## Z-Codec VDI 插件契约（zcodec_vdi.h）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `zcodec/vdi/zcodec_vdi.h`；厂商实现库 `libzcodec_vdi_impl.z.so`（`SONAME`） |
| 关键方法 | 导出符号契约：`GetZCapability`（`GetZCapabilityFunc = int32_t(*)(std::vector<HdiCapability>&)`）、`CreateZComponentByStandardVdi`（`CreateZCodecByStdFunc`，按 `Standard`+`isEncoder` 创建）、`CreateZComponentByNameVdi`（`CreateZCodecByNameFunc`，按名创建） |
| 数据类型 | `HdiCapability`、`HdiZComponent`、`HdiZCallback`、`ParcelableParam`、`Standard`（IDL 定义，跨仓 `drivers/interface/codec/zcodec/v1_0/HdiZFactory.idl`） |
| 获取方式 | `HdiZFactoryService` dlopen `libzcodec_vdi_impl.z.so`，dlsym 取上述三个符号 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 厂商 Z-Codec VDI 插件二进制契约：本仓 `HdiZFactoryService` 通过 dlopen 加载厂商 .so，调用导出符号创建 `HdiZComponent` |
| 典型调用流程 | dlopen → dlsym `GetZCapability`/`CreateZComponentByStandardVdi`/`CreateZComponentByNameVdi` → 调用取能力/创建组件 |
| 前置条件 | 厂商 .so 存在且导出三个符号 |
| 后置状态 | 组件生命周期由 `HdiZComponent` 接口管理 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无（进程内 dlopen 插件契约） |
| 错误码 | 返回 `int32_t`，`HDF_SUCCESS`/`HDF_ERR_*` |
| 线程与并发 | `HdiZFactoryService::mtx_` 保护 `vdiHandle_` 加载 |
| 容量与配额 | 无 |
| 稳定性等级 | 自由演进（VDI .so 符号名为二进制契约，变更需同步厂商实现） |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | IDL 类型跨仓 `drivers/interface/codec/zcodec/v1_0/HdiZFactory.idl` |
| 下游影响 | 驱动厂商下一代编解码硬件 |
| 平级关联 | 与 JPEG/HEIF VDI 插件契约形态一致；区别在于 Z-Codec 用导出符号（非函数指针表） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `zcodec/vdi/zcodec_vdi.h` |
| 实现入口 | 厂商实现（不在本仓）；本仓加载方 `zcodec/hdi_z_factory_service.cpp`（`HdiZFactoryService` 构造/`CreateByStandard`/`CreateByName` 内 dlopen） |
| IPC接口码/协议 | 无 |
| 测试参考 | `test/unittest/zcodec_unittest/zcodec_enc_idl_test.cpp`、`test/unittest/zcodec_unittest/zcodec_dec_idl_test.cpp`（经 HDI 层间接验证 VDI 契约） |
