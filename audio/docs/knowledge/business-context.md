# 业务背景

## 应用定位

### 核心职责

本仓 `@ohos/drivers_peripheral_audio` 实现 OpenHarmony 音频 HDI 外设驱动，面向音频播放、录音、声卡管理、音效处理四类业务问题。处理对象为音频 PCM 数据帧、适配器（声卡）描述符、端口能力集、音频采样属性、音效控制器及路径选择配置。核心职责包括：

- **声卡驱动加载与卸载**：通过 `AudioManager` 管理声卡适配器列表，按适配器名加载/卸载声卡驱动（`AudioManagerLoadAdapter` / `AudioManagerUnloadAdapter`，`hdi_service/primary_impl/src/audio_manager.c`）。
- **音频渲染（播放）**：创建 `AudioRender` 对象，下发 PCM 数据帧到硬件（`AudioRenderRenderFrame`），控制启停/暂停/恢复（`AudioRenderStart`/`Stop`/`Pause`/`Resume`，`hdi_service/primary_impl/src/audio_render.c`）。
- **音频录音（Capture）**：创建 `AudioCapture` 对象，从硬件读取 PCM 数据帧（`AudioCaptureCaptureFrame`），控制录音启停（`hdi_service/primary_impl/src/audio_capture.c`）。
- **端口与路径管理**：初始化端口、查询端口能力、按 JSON 配置选择音频通路（`AudioAdapterInitAllPorts`、`AudioPathSelAnalysisJson`，`hal/pathselect/src/audio_pathselect.c`）。
- **音效处理**：动态加载音效库、创建/销毁音效控制器（`EffectModelCreateEffectController` / `EffectModelDestroyEffectController`，`effect/model/src/effect_model.c`）。
- **DFX 可观测性**：通过 HiTrace/HiCollie/HiSysEvent 覆盖关键音频路径（`audio_dfx/src/audio_dfx.cpp`）。

### 职责边界（本组件不负责）

- **接口定义**：HDI IDL 接口定义在 `drivers/interface/audio`，由接口团队维护，本仓仅实现服务端，不反向修改 IDL。
- **proxy 代码**：由 `hdi-gen` 工具从 IDL 生成的 proxy/stub 代码，为构建产物，不在本仓源码树中维护。
- **上层音频服务**：audio_service、multimedia 等上层音频业务逻辑由其他子系统负责。
- **厂商 HAL 硬件驱动**：`hal/` 下厂商特定声卡驱动由芯片厂商维护，本仓提供 HAL 框架和 default 实现，不承载框架业务逻辑。
- **内核 ALSA 驱动**：Linux ALSA 内核驱动由内核团队维护，本仓通过 `supportlibs/alsa_adapter` 对接。
- **音频策略与混音**：音频路由策略、音量策略由上层 audio_policy 服务管理，本仓仅执行硬件层面的通路切换。

## 系统上下文

```plantuml
@startuml
skinparam componentStyle rectangle

actor "audio_service /\nmultimedia" as UpperLayer

component "proxy\n(drivers/interface/audio\nIDL 生成)" as Proxy {
}

component "本仓: drivers/peripheral/audio" as ThisRepo {
    component "HDI Service\n(hdi_service/)" as HDIService
    component "Effect Model\n(effect/)" as EffectModel
    component "DFX\n(audio_dfx/)" as DFX
    component "HAL\n(hal/)" as HAL
    component "Supportlibs\n(supportlibs/)" as Supportlibs
}

component "内核音频驱动\n(ALSA / 厂商声卡)" as KernelDriver

UpperLayer --> Proxy : 调用 IDL 接口
Proxy --> HDIService : IPC (HdfSBuf)
HDIService --> EffectModel : 特性开关\n(drivers_peripheral_audio_feature_effect)
HDIService --> DFX : HiTrace/HiCollie/HiSysEvent
HDIService --> HAL : 硬件抽象
HDIService --> Supportlibs : dlopen 加载适配 .so
Supportlibs --> KernelDriver : HdfSBuf dispatch\n(AudioServiceDispatch)
HAL --> KernelDriver : 路径选择 JSON
EffectModel --> KernelDriver : dlopen 加载音效 .so
@enduml
```

## 核心输入

| 输入来源 | 主要参数 | 触发时机 |
|---|---|---|
| `AudioManagerGetAllAdapters`（`hdi_service/primary_impl/src/audio_manager.c:309`） | `IAudioManager *manager`, `AudioAdapterDescriptor *descs`, `uint32_t *size` | 上层查询可用声卡列表时 |
| `AudioManagerLoadAdapter`（`audio_manager.c:525`） | `AudioAdapterDescriptor *desc`（适配器名、端口列表） | 上层加载指定声卡驱动时 |
| `AudioAdapterCreateRender`（`hdi_service/primary_impl/src/audio_adapter.c:667`） | `AudioDeviceDescriptor *desc`（portId/pins）, `AudioSampleAttributes *attrs`（采样率/格式/通道数） | 上层创建播放流时 |
| `AudioAdapterCreateCapture`（`audio_adapter.c:1232`） | `AudioDeviceDescriptor *desc`, `AudioSampleAttributes *attrs` | 上层创建录音流时 |
| `AudioRenderRenderFrame`（`hdi_service/primary_impl/src/audio_render.c`） | `const int8_t *frame`, `uint32_t frameLen` | 上层周期性下发 PCM 播放数据 |
| `AudioCaptureCaptureFrame`（`hdi_service/primary_impl/src/audio_capture.c`） | `int8_t *frame`, `uint32_t *frameLen` | 上层周期性读取 PCM 录音数据 |
| `audio_adapter.json`（`config/audio_adapter.json`） | adapterNum=5, adapters 列表 | 进程启动 `AudioInitDynamicLib` 阶段解析 |
| `audio_paths.json`（`config/audio_paths.json`） | 声卡设备→开关映射表 | `AudioPathSelGetConfToJsonObj` 首次调用时加载 |
| `audio_effect.json`（`effect/config/`） | 音效库与 effectId 列表 | `ModelInit` 阶段解析 |
| 特性开关（`audio.gni:9` `declare_args()`） | 21 个布尔/字符串开关 | 构建时编译期决定 |

## 核心输出

| 输出类型 | 接收方 | 业务作用 |
|---|---|---|
| 适配器描述符列表 | 上层 audio_service | 知晓系统可用声卡（primary/usb/hdmi/a2dp） |
| `IAudioRender` / `IAudioCapture` 对象指针 | 上层音频流管理 | 通过函数指针表操作播放/录音流 |
| PCM 数据帧写入内核声卡 | 内核 ALSA/厂商驱动 | 经 `AudioServiceDispatch` 下发 `AUDIO_DRV_PCM_IOCTL_WRITE` |
| PCM 数据帧从内核读取 | 上层录音消费方 | 经 `AUDIO_DRV_PCM_IOCTL_READ` 获取上行数据 |
| 音效控制器 `IEffectControl` | 上层音效管理 | 对音频流施加音效处理 |
| 路径选择开关写入 | 内核声卡 mixer | 经 `AUDIODRV_CTL_IOCTL_SCENESELECT_WRITE` 切换物理通路 |
| HiSysEvent FAULT 事件 | HiSysEvent 服务 | `AudioDfxSysEventError` 上报音频错误及超时 |
| HiTrace 打点 | HiTrace 服务 | `HdfAudioStartTrace`/`FinishTrace` 标记关键路径耗时 |
| HiCollie 定时器 | HiCollie 服务 | `SetTimer`（8 秒超时）监控关键操作卡死 |
