# codec API场景用法

面向SDD需求开发的场景知识：**需求场景 → API组合 → 用法骨架 → 约束检查点**。每节回答"要做X需求，用哪些API、怎么组合、坑在哪"。场景选取标准：SDD需求开发中反复出现的调用模式（消费方接入、能力扩展、状态订阅、配置变更等）。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09
> 单API契约见 [API实体知识](codec-Api.md)；新增API规范见 [api-conventions.md](api-conventions.md)。

## 场景：作为多媒体框架接入 OMX 编解码组件

| 子维度 | 内容 |
|---|---|
| 需求描述 | 上层多媒体框架经 HDI 创建视频/音频编解码组件，完成状态机推进、buffer 分配与数据收发闭环。SDD 设计时需先确定：调用方身份（多媒体框架，经 proxy）、是否 passthrough、目标编解码类型（VIDEO_ENCODER/VIDEO_DECODER 等） |
| 涉及API | [Codec Component Manager HDI（V4_1）](codec-Api.md)：`GetComponentNum`/`GetComponentCapabilityList`/`CreateComponent`/`DestroyComponent`；[Codec Component HDI（V4_0）](codec-Api.md)：`SetCallbacks`/`SendCommand`/`UseBuffer`/`AllocateBuffer`/`EmptyThisBuffer`/`FillThisBuffer`/`FreeBuffer`/`ComponentDeInit` |
| 用法骨架 | 见下方代码块，对照 `test/unittest/idl_omx/codec_hdi_omx_enc_test.cpp` 的 `SetUp`/`TearDown` 闭环 |
| 约束检查点 | ①空 `compName` 或空 `callbacks` 创建返回失败；②状态机须严格推进 LOADED→IDLE→EXECUTING，`AllocateBuffer` 需 IDLE 态；③`EmptyThisBuffer`/`FillThisBuffer` 返回受理成功，完成经 `ICodecCallback` 异步通知，回调内禁止阻塞；④释放顺序 `FreeBuffer`→状态回 LOADED→`ComponentDeInit`/`DestroyComponent`；⑤`OmxCodecBuffer` 转换经 `codec_buffer_wrapper.h` 的 `Convert`，fence fd 同步等待超时 `TIME_WAIT_MS` |
| 常见错误 | 组件状态错位调 buffer 接口 → OMX 返回错误 → 应先 `GetState` 确认态位；回调内同步调组件接口死锁 → 回调内只置标志位、出回调处理 |

```cpp
// 对照 test/unittest/idl_omx/codec_hdi_omx_enc_test.cpp
auto manager = OHOS::HDI::Codec::V4_0::ICodecComponentManager::Get();
int32_t count = 0;
manager->GetComponentNum(count);
std::vector<CodecCompCapability> capList;
manager->GetComponentCapabilityList(capList, count);
// 按 type/role 选 compName
sptr<ICodecComponent> component;
uint32_t componentId = 0;
sptr<ICodecCallback> callback = new CodecCallbackService();
manager->CreateComponent(component, componentId, compName, APP_DATA, callback);
component->SetCallbacks(callback, APP_DATA);
std::vector<int8_t> cmdData;
component->SendCommand(CODEC_COMMAND_STATE_SET, CODEC_STATE_IDLE, cmdData);
// AllocateBuffer port 0(输入)/1(输出)
OmxCodecBuffer inBuf{}, outBuf{};
component->AllocateBuffer(0, inBuf, outBuf);
component->SendCommand(CODEC_COMMAND_STATE_SET, CODEC_STATE_EXECUTING, cmdData);
component->EmptyThisBuffer(buf);   // 数据入
component->FillThisBuffer(buf);    // 输出 buffer 重填
// ... 回调 OnEmptyBufferDone/OnFillBufferDone 异步通知
component->SendCommand(CODEC_COMMAND_STATE_SET, CODEC_STATE_IDLE, cmdData);
component->FreeBuffer(0, buf);
component->SendCommand(CODEC_COMMAND_STATE_SET, CODEC_STATE_LOADED, cmdData);
manager->DestroyComponent(componentId);
```

## 场景：作为图像框架接入 JPEG 硬件解码

| 子维度 | 内容 |
|---|---|
| 需求描述 | 图像/相册框架经 HDI 调用硬件 JPEG 解码。SDD 设计时需先确定：调用方身份（图像框架，经 proxy）、`CodecImageRole`（JPEG）、输入 buffer 大小限额 |
| 涉及API | [Codec Image HDI（V2_1）](codec-Api.md)：`Init`/`GetImageCapability`/`AllocateInBuffer`/`DoJpegDecode`/`FreeInBuffer`/`DeInit` |
| 用法骨架 | 见下方代码块，对照 `test/unittest/hdi_image/codec_hdi_jpeg_test.cpp` 的 `SetUp`/`TearDown` 闭环 |
| 约束检查点 | ①`Init(CODEC_IMAGE_JPEG)` 须先成功；②`AllocateInBuffer` 的 `size` 须在 `(0, CODEC_IMAGE_MAX_BUFFER_SIZE]`（`50*1024*1024`），0 或超限返回失败；③`FreeInBuffer` 未分配的 id 仍返回成功；④`DeInit` 须配对调用释放资源；⑤输出 buffer 由调用方经 `IDisplayBuffer::AllocMem` 分配 |
| 常见错误 | 跳过 `Init` 直接 `DoJpegDecode` → 返回失败 → 应先 `Init`；buffer 大小越界 → 校验失败 → 控制在限额内 |

```cpp
// 对照 test/unittest/hdi_image/codec_hdi_jpeg_test.cpp
auto hdiJpeg = OHOS::HDI::Codec::Image::V2_1::ICodecImage::Get();
auto hdiBuffer = OHOS::HDI::Display::Buffer::V1_0::IDisplayBuffer::Get();
hdiJpeg->Init(CODEC_IMAGE_JPEG);
std::vector<CodecImageCapability> capList;
hdiJpeg->GetImageCapability(capList);
struct CodecImageBuffer inBuffer;
hdiJpeg->AllocateInBuffer(inBuffer, NORMAL_BUFFER_SIZE, CODEC_IMAGE_JPEG);
// 输出 buffer
CodecImageBuffer outBuffer;
AllocInfo alloc = {.width = WIDTH, .height = HEIGHT,
    .usage = HBM_USE_CPU_READ | HBM_USE_CPU_WRITE | HBM_USE_MEM_DMA,
    .format = PIXEL_FMT_YCBCR_420_SP};
BufferHandle *bh = nullptr;
hdiBuffer->AllocMem(alloc, bh);
outBuffer.buffer = new NativeBuffer(bh);
hdiJpeg->DoJpegDecode(inBuffer, outBuffer, decInfo);
hdiJpeg->FreeInBuffer(inBuffer);
hdiJpeg->DeInit(CODEC_IMAGE_JPEG);
```

## 场景：接入下一代 Z-Codec 编解码

| 子维度 | 内容 |
|---|---|
| 需求描述 | 消费下一代编解码能力，按标准或按名创建 Z-Codec 组件。SDD 设计时需先确定：调用方身份、是否 passthrough、目标 `standard`+`isEncoder`、平台是否支持 |
| 涉及API | [Z-Codec HDI（V1_0）](codec-Api.md)：`HdiZFactory::Get`/`GetCapabilities`/`CreateByStandard`/`CreateByName`；回调 `HdiZCallback`（`OnEvent`/`OnBuffersBinded`/`OnBuffersUnbinded`/`OnInputBuffersDone`/`OnOutputBuffersDone`） |
| 用法骨架 | 见下方代码块，对照 `test/unittest/zcodec_unittest/zcodec_enc_idl_test.cpp` 的 `SetUp` 双模式参数化 |
| 约束检查点 | ①`HdiZFactory::Get(isPassthrough)` 取 proxy 失败须 `GTEST_SKIP`/优雅降级；②`GetCapabilities` 返回空表示平台不支持 Z-Codec，须跳过；③按 `cap.standard`+`cap.componentType` 匹配能力，`cap.name` 作为 `CreateByName` 的名；④命名前缀 `HdiZ` 与主 codec `I` 严格区分，禁止混淆；⑤厂商 VDI .so `libzcodec_vdi_impl.z.so` 需存在 |
| 常见错误 | 平台不支持时未跳过直接 `CreateByStandard` → 失败 → 应先 `GetCapabilities` 判空；passthrough/IPC 模式误判 → 行为不一致 → 须按 `Get(isPassthrough)` 取 proxy |

```cpp
// 对照 test/unittest/zcodec_unittest/zcodec_enc_idl_test.cpp
bool isPassthrough = GetParam();
auto fac = OHOS::HDI::Codec::Zcodec::V1_0::HdiZFactory::Get(isPassthrough);
if (fac == nullptr) { GTEST_SKIP() << "Failed to get HdiZFactory"; }
std::vector<HdiCapability> caps;
int32_t ret = fac->GetCapabilities(caps);
if (ret != HDF_SUCCESS || caps.empty()) { GTEST_SKIP() << "Platform does not support ZCodec"; }
// 按 standard + componentType 选 name
sptr<HdiZCallback> zcb = sptr<MyCallback>::MakeSptr();
sptr<HdiZComponent> instance;
fac->CreateByStandard(standard, isEncoder, zcb, param, instance);
// 或 fac->CreateByName(name, zcb, param, instance);
// ... 组件操作，回调 OnInputBuffersDone/OnOutputBuffersDone
instance = nullptr;
```

## 场景：厂商接入 VDI 插件实现

| 子维度 | 内容 |
|---|---|
| 需求描述 | 厂商实现硬件编解码 VDI .so，被本仓 dlopen 加载。SDD 设计时需先确定：目标子能力（JPEG/HEIF 编码/HEIF 解码/Z-Codec）、`.so` 名与导出符号、函数指针表/导出符号签名 |
| 涉及API | [JPEG VDI 插件契约](codec-Api.md)：`GetCodecJpegHwi`/`ICodecJpegHwi`；[HEIF VDI 插件契约](codec-Api.md)：`GetCodecHeifHwi`/`GetCodecHeifDecodeHwi`；[Z-Codec VDI 插件契约](codec-Api.md)：`GetZCapability`/`CreateZComponentByStandardVdi`/`CreateZComponentByNameVdi` |
| 用法骨架 | 见下方代码块（以 JPEG 为例）；本仓加载方分别为 `image/jpeg/src/codec_jpeg_core.cpp`、`image/heif/src/codec_heif_encode_service.cpp`、`image/heif/src/codec_heif_decode_service.cpp`、`zcodec/hdi_z_factory_service.cpp` |
| 约束检查点 | ①`.so` 名必须严格匹配宏（`CODEC_JPEG_VDI_LIB_NAME` 等）；②导出符号 `extern "C"` 且名严格匹配；③函数指针表字段顺序与头定义一致（结构体布局是二进制契约）；④`ImageItem` 等 `Convert*` 适配函数随 IDL 类型变更需同步；⑤Z-Codec 用导出符号而非函数指针表，三个符号缺一不可 |
| 常见错误 | `.so` 名拼错 → dlopen 失败 → 严格用头中宏；导出符号未 `extern "C"` → C++ name mangling 导致 dlsym 失败 → 符号声明须 `extern "C"`；函数指针表加字段未同步本仓头 → 布局错位 → 结构变更须双方同步 |

```cpp
// 厂商 .so 侧（对照 image/vdi/codec_jpeg_vdi.h）
extern "C" struct ICodecJpegHwi *GetCodecJpegHwi(void) {
    static struct ICodecJpegHwi hwi = {
        .JpegInit = MyJpegInit,
        .JpegDeInit = MyJpegDeInit,
        .AllocateInBuffer = MyAllocateInBuffer,
        .FreeInBuffer = MyFreeInBuffer,
        .DoJpegDecode = MyDoJpegDecode,
        .NotifyPowerOn = MyNotifyPowerOn,
    };
    return &hwi;
}
// 本仓加载方（image/jpeg/src/codec_jpeg_core.cpp）：dlopen CODEC_JPEG_VDI_LIB_NAME
// → dlsym "GetCodecJpegHwi" → 调 hwi->DoJpegDecode(...)
```

## 场景：翻转特性开关适配新平台

| 子维度 | 内容 |
|---|---|
| 需求描述 | 新平台需启用/禁用 OMX role 设置、DMA buffer、HDI v1 兼容等特性。SDD 设计时需先确定：目标开关、默认值翻转影响域、是否需同步 `bundle.json` |
| 涉及API | [配置声明格式](api-inventory.md)：`codec.gni` 的 `declare_args()`、`bundle.json` 的 `features` 列表 |
| 用法骨架 | 见下方代码块 |
| 约束检查点 | ①`codec.gni` 的 6 个开关默认值翻转必须同步 `bundle.json` 的 `component.features` 列表（两者须一致）；②`drivers_peripheral_codec_feature_set_omx_role=true` 时编译宏 `SUPPORT_ROLE`，影响 `CodecComponentService::SetComponentRole`；③`drivers_peripheral_codec_feature_support_dma_buffer` 影响 buffer 分配路径（`hal/idl_service/src/codec_dma_buffer.cpp`）；④`drivers_peripheral_codec_feature_support_hdi_v1=true` 影响 `codec_interface.h` 的 lite/标准类型集切换（`MEDIA_INTERFACE_V1_0`）；⑤`support_high_work_frequency` 影响编解码性能与功耗 |
| 常见错误 | 只改 `codec.gni` 未同步 `bundle.json` → 构建配置不一致 → 两者必须同步；翻转 `support_hdi_v1` 未评估 `codec_interface.h` 签名变化 → 下游 multimedia 编译失败 → 须同步评估 |

```bash
# codec.gni 中 6 个开关（默认值见 codec.gni declare_args()）：
#   drivers_peripheral_codec_feature_support_heif_test = false
#   drivers_peripheral_codec_feature_support_omx_extend_test = false
#   drivers_peripheral_codec_feature_set_omx_role = false
#   drivers_peripheral_codec_feature_support_dma_buffer = false
#   drivers_peripheral_codec_feature_support_high_work_frequency = false
#   drivers_peripheral_codec_feature_support_hdi_v1 = false
# 翻转后须同步 bundle.json 的 component.features 列表
./build.sh --product-name rk3568 --build-target drivers_peripheral_codec
```
