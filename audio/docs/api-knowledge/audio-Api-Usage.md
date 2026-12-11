# audio API场景用法

面向SDD需求开发的场景知识：**需求场景 → API组合 → 用法骨架 → 约束检查点**。每节回答"要做X需求，用哪些API、怎么组合、坑在哪"。场景选取标准：SDD需求开发中反复出现的调用模式（上层接入、厂商VDI接入、音效扩展、配置适配）。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498`。单API契约见 [API实体知识](audio-Api.md)；新增API规范见 [api-conventions.md](api-conventions.md)。

## 场景：作为上层服务通过HDI播放音频

| 子维度 | 内容 |
|---|---|
| 需求描述 | 上层 audio_service/multimedia 需经 HDI 播放一段 PCM。设计时先确定：调用方为系统服务（HDF 设备类 `DEVICE_CLASS_AUDIO`）、无额外 `ohos.permission.*`、`RenderFrame` 同步返回本帧字节数、回调经 `IAudioCallback` 异步上送 |
| 涉及API | 音频HDI服务（IAudioManager v6.2）：`GetAllAdapters`→`LoadAdapter`→`IAudioAdapter::InitAllPorts`→`GetPortCapability`→`CreateRender`→`attr.SetSampleAttributes`→`control.Start`→`RenderFrame`→`control.Stop`→`DestroyRender`→`UnloadAdapter`，见 [audio-Api.md](audio-Api.md) 的 音频HDI服务 章节 |
| 用法骨架 | 见下方代码块（参考 `test/sample/idl_render.c` 标准用法） |
| 约束检查点 | ①`LoadAdapter` 后必须 `InitAllPorts` 再 `GetPortCapability`；②`CreateRender` 的 `desc.pins` 须匹配 `AudioPortPin`（如 `PIN_OUT_SPEAKER`）；③`AudioSampleAttributes` 的 `format`/`sampleRate`/`channelCount` 须在 `AudioPortCapability` 范围内；④`RenderFrame` 的 `replyBytes` 返回实际写入，不足时需重发；⑤`Stop` 前不要 `DestroyRender`；⑥`DrainBuffer` 前用 `IsSupportsDrain` 探测厂商支持 |
| 常见错误 | 表现：`CreateRender` 返回 `AUDIO_ERR_AO_BUSY=-7003` → 根因：同适配器 render 流已达 `MAX_AUDIO_STREAM_NUM=10` → 正确做法：先 `DestroyRender` 释放旧流。表现：`RenderFrame` 返回 `AUDIO_ERR_NOTREADY=-7001` → 根因：未 `Start` 或适配器未就绪 → 正确做法：检查 `control.Start` 返回值后再循环写 |

```cpp
// 参考 test/sample/idl_render.c（v6_1 示例，产品代码用 v6_2 同构）
struct IAudioManager *manager = IAudioManagerGet(false);          // 取 manager
struct AudioAdapterDescriptor *descs = NULL; int32_t num = 0;
manager->GetAllAdapters(manager, &descs, &num);                   // 枚举适配器
struct IAudioAdapter *adapter = NULL;
manager->LoadAdapter(manager, &descs[0], &adapter);               // 选 primary
adapter->InitAllPorts(adapter);                                    // 初始化端口
struct AudioPortCapability cap;
adapter->GetPortCapability(adapter, &descs[0].ports[0], &cap);    // 查能力
struct AudioDeviceDescriptor devDesc = { .portId = descs[0].ports[0].portId,
                                         .pins = PIN_OUT_SPEAKER };
struct AudioSampleAttributes attrs = { .format = AUDIO_FORMAT_TYPE_PCM_16_BIT,
                                       .sampleRate = 48000, .channelCount = 2 };
struct IAudioRender *render = NULL;
adapter->CreateRender(adapter, &devDesc, &attrs, &render);        // 创建渲染
render->attr.SetSampleAttributes(render, &attrs);
render->control.Start(render);                                    // 启动
uint64_t reply = 0;
while (HasPcmData()) {
    render->RenderFrame(render, frame, frameLen, &reply);          // 同步写帧
}
render->control.Stop(render);
adapter->DestroyRender(adapter, render);
manager->UnloadAdapter(manager, adapter);
```

## 场景：作为厂商通过VDI接入音频驱动（rich构建）

| 子维度 | 内容 |
|---|---|
| 需求描述 | 芯片厂商需为本仓 HDI 服务提供硬件实现。设计时先确定：调用方为本仓桥接层（`audio_primary_impl_vendor` 的 `hdi_service/primary_impl/vdi_src/`）、rich 构建（`drivers_peripheral_audio_feature_community=false`）、厂商 .so 部署到 `/vendor/lib64/`、VDI 接口首参为 `self` 指针、`RenderFrame` 同步返回 |
| 涉及API | 音频VDI接口（IAudioManagerVdi/IAudioAdapterVdi/IAudioRenderVdi/IAudioCaptureVdi），见 [audio-Api.md](audio-Api.md) 的 音频VDI接口 章节；厂商实现 `IAudioManagerVdi` 全部函数指针并导出构造符号 |
| 用法骨架 | 见下方代码块（厂商 .so 实现骨架） |
| 约束检查点 | ①.so 必须导出 `AudioManagerCreateIfInstanceVdi`（`hdi_service/primary_impl/vdi_src/audio_manager_vdi.c` 经 dlsym 取此符号）；②VDI 版本宏 `IAUDIO_VDI_MANAGER_MAJOR_VERSION=1` 须与本仓一致；③`GetAllAdapters` 写入 `AudioAdapterDescriptorVdi.descs` 数量不超过 `AUDIO_VDI_ADAPTER_NUM_MAX=20`；④`CreateRender`/`CreateCapture` 返回的 `IAudioRenderVdi*`/`IAudioCaptureVdi*` 须在 `DestroyRender`/`DestroyCapture` 前有效；⑤回调经 `IAudioCallbackVdi`/`IAudioCaptureCallbackVdi` 上送，回调线程由厂商 .so 决定，需线程安全 |
| 常见错误 | 表现：桥接层 dlopen 失败 → 根因：.so 未部署或路径不对（64 位应在 `/vendor/lib64/<name>.z.so`） → 正确做法：检查部署路径与 `LoadLibraryByName` 约定。表现：`GetAllAdapters` 返回成功但 `descsLen=0` → 根因：厂商未填 descs 或 `vdiDescsCount` 未更新 → 正确做法：按实际适配器数填充 |

```cpp
// 厂商 .so 实现骨架（实现 interfaces/sound/v1_0/iaudio_manager_vdi.h）
static int32_t VendorGetAllAdapters(struct IAudioManagerVdi *self,
    struct AudioAdapterDescriptorVdi *descs, uint32_t *descsLen) {
    // 填充 descs，*descsLen <= AUDIO_VDI_ADAPTER_NUM_MAX(20)
    return HDF_SUCCESS;
}
static int32_t VendorLoadAdapter(struct IAudioManagerVdi *self,
    const struct AudioAdapterDescriptorVdi *desc, struct IAudioAdapterVdi **adapter) {
    // 构造 IAudioAdapterVdi 并填充全部函数指针
    return HDF_SUCCESS;
}
// ... 实现 IAudioAdapterVdi / IAudioRenderVdi / IAudioCaptureVdi 全部方法
struct IAudioManagerVdi *AudioManagerCreateIfInstanceVdi(void) {
    static struct IAudioManagerVdi inst = {
        .GetAllAdapters = VendorGetAllAdapters,
        .LoadAdapter = VendorLoadAdapter,
        .UnloadAdapter = VendorUnloadAdapter,
        .ReleaseAudioManagerObject = VendorRelease,
    };
    return &inst;
}
```

## 场景：作为厂商通过VDI接入音效处理

| 子维度 | 内容 |
|---|---|
| 需求描述 | 厂商需提供音效算法（EQ/空间音频等）挂到音频链路。设计时先确定：调用方为本仓音效模型服务（`effect_model_service_1.0`）、特性开关 `drivers_peripheral_audio_feature_effect=true`（默认 false）、音效 .so 导出 `GetEffectoyFactoryLib`、`EffectProcess` 同步处理单帧 |
| 涉及API | 音效VDI接口（IEffectControlVdi/EffectFactory），见 [audio-Api.md](audio-Api.md) 的 音效VDI接口 章节；HDI 入口 `IEffectModel`（v1_0 生成，`effect/host/audio_effect_driver.c`） |
| 用法骨架 | 见下方代码块（厂商音效 .so 实现骨架，参考 `effect/model/src/mock_effect/mock_effect_lib.c`） |
| 约束检查点 | ①.so 必须导出 `GetEffectoyFactoryLib` 返回 `EffectFactory*`（`effect/model/src/effect_model.c` 的 `LoadLibraryByName` 经 dlsym 取此符号）；②`EffectFactory.version` 须匹配 `IEFFECT_VDI_MODEL_MAJOR_VERSION=1`；③音效配置 JSON（`audio_effect.json`）须声明该库与 effectId；④`EffectProcess` 的 input/output `AudioEffectBufferVdi.rawData` 由本仓分配/释放（`effect/model/src/effect_control.c`），厂商不应释放；⑤`g_rwEffectLock`（读写锁）保护 `g_libInfos`，库表上限 `AUDIO_EFFECT_NUM_MAX=10` |
| 常见错误 | 表现：`CreateController` 返回 `HDF_FAILURE` → 根因：`EffectInfoVdi.libName` 在 `g_libInfos` 找不到（未加载或配置 JSON 未声明） → 正确做法：核对 `audio_effect.json` 与 .so 部署。表现：`EffectProcess` 后 output 数据为空 → 根因：厂商未写 output 或 `rawDataLen` 不对 → 正确做法：按 input 的 `frameCount`/`rawDataLen` 填 output |

```cpp
// 厂商音效 .so 实现骨架（实现 interfaces/effect/v1_0/effect_factory.h）
static int32_t VendorEffectProcess(struct IEffectControlVdi *self,
    const struct AudioEffectBufferVdi *input, struct AudioEffectBufferVdi *output) {
    // 处理 input->rawData 写入 output->rawData，output->frameCount = input->frameCount
    return HDF_SUCCESS;
}
static int32_t VendorCreateController(struct EffectFactory *self,
    const struct EffectInfoVdi *info, struct IEffectControlVdi **handle) {
    static struct IEffectControlVdi ctrl = {
        .EffectProcess = VendorEffectProcess,
        .SendCommand = VendorSendCommand,
        .GetEffectDescriptor = VendorGetDesc,
        .EffectReverse = VendorReverse,
    };
    *handle = &ctrl;
    return HDF_SUCCESS;
}
static struct EffectFactory g_factory = {
    .version = IEFFECT_VDI_MODEL_MAJOR_VERSION,
    .effectLibName = "libvendor_effect_lib",
    .supplier = "Vendor",
    .CreateController = VendorCreateController,
    .DestroyController = VendorDestroyController,
    .GetDescriptor = VendorGetDescriptor,
};
struct EffectFactory *GetEffectoyFactoryLib(void) { return &g_factory; }
```

## 场景：新增/调整音频适配器与通路配置

| 子维度 | 内容 |
|---|---|
| 需求描述 | 产品需新增一个音频适配器（如蓝牙 A2DP）或调整通路计划。设计时先确定：调用方为产品/构建配置编写者、配置为 JSON（`config/`）、解析方为 `audio_adapter_info_common.c`/`pathselect`、特性开关变更须同步 `audio.gni` 与 `bundle.json` |
| 涉及API | 配置声明格式（适配器与通路JSON + 特性开关），见 [audio-Api.md](audio-Api.md) 的 配置声明格式 章节；`config/audio_adapter.json`、`config/audio_paths.json`、`audio.gni`、`bundle.json` |
| 用法骨架 | 见下方代码块（新增适配器 + 翻转特性开关） |
| 约束检查点 | ①`config/audio_adapter.json` 的 `adapters[].name` 须与 `audio_internal.h` 的 `PRIMARY`/`USB`/`A2DP`/`HDMI` 等常量对应；②`port[].dir` 取值限于 `PORT_OUT`/`PORT_IN`/`PORT_OUT_IN`（`AudioPortDirection`，`audio_types.h`）；③适配器总数不超过 `SUPPORT_ADAPTER_NUM_MAX=8`；④翻转 `drivers_peripheral_audio_feature_*` 须同时改 `audio.gni` 的 `declare_args()` 默认值与 `bundle.json` 的 `features` 列表；⑤`community` 与 `rich_device` 互斥，不可同时 true；⑥`drivers_peripheral_audio_feature_hdf_proxy_stub=false` 将无法 IPC |
| 常见错误 | 表现：翻转开关后构建失败 → 根因：`audio.gni` 改了但 `bundle.json` 的 `features` 未同步 → 正确做法：两处同步。表现：新增适配器运行时找不到 → 根因：`adapterNum` 未更新或 `port[].id` 与 `GetPortCapability` 期望不一致 → 正确做法：核对 `config/audio_adapter.json` 的 `adapterNum` 与端口 id |

```json
// config/audio_adapter.json 新增 a2dp 适配器示例（已存在 a2dp，此处为格式范例）
{
    "adapterNum": 5,
    "adapters": [
        { "name": "primary", "portnum": 2,
          "port": [ {"dir": "PORT_OUT", "id": 0, "name": "AOP"},
                    {"dir": "PORT_IN",  "id": 0, "name": "AIP"} ] }
    ]
}
```

```python
# audio.gni：翻转特性开关须同步 declare_args() 默认值
declare_args() {
    drivers_peripheral_audio_feature_effect = true   # 原 false，启用音效
}
# 同时须在 bundle.json 的 component.features 列表追加/同步该项
```
