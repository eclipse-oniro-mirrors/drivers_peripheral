# audio API清单

本模块全部对外API面的盘点。共4类API面（HDI服务实现、VDI厂商设备接口、遗留HAL C API、配置声明格式），合计5个API组；HDI IDL本体定义在跨仓 `drivers/interface/audio`（v6_2），本仓是其服务端实现方。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498`。每组的契约详情见 [API实体知识](audio-Api.md)；本页只回答"有什么、给谁用、多稳定"。

## API分类总览

| API类别 | 覆盖内容（目录/头文件） | 主要消费者 | 稳定性 | 详细条目 |
|---|---|---|---|---|
| HDI接口 | `hdi_service/primary/`（driver/service stub）、`hdi_service/primary_impl/`（核心实现） | 上层 audio_service / multimedia（经 `drivers/interface/audio` v6_2 生成的 proxy 调用） | HDI版本化（v6_2，IDL跨仓） | 音频HDI服务（IAudioManager v6.2） |
| VDI接口（厂商设备接口） | `interfaces/sound/v1_0/`、`interfaces/effect/v1_0/` | 芯片/器件厂商（按 VDI 实现 .so 由本仓 dlopen 加载） | VDI版本化（v1_0，追加不破坏） | 音频VDI接口（IAudioManagerVdi/IAudioAdapterVdi/IAudioRenderVdi/IAudioCaptureVdi） |
| 配置声明格式 | `config/*.json`、`audio.gni`、`bundle.json` | 配置编写者/构建系统/解析方 | 自由演进（仓内可调，特性开关翻转需同步 `bundle.json`） | 配置声明格式（适配器与通路JSON + 特性开关） |
| 遗留HAL C API | `interfaces/include/audio_manager.h` 等10个头文件 | community/passthrough 构建（`drivers_peripheral_audio_feature_community=true`）路径下的 HAL 适配层与上层 | 自由演进（遗留面，新需求走 HDI/VDI） | 遗留HAL C API（AudioManager/AudioAdapter/AudioRender/AudioCapture） |

> 说明：本仓未定义 A1（C++ innerkits）、A2（SA IPC IDL）、A4/A5（原生套件/NAPI）、A6（DDK）、A7（CLI工具）类API面；上层 JS/原生开发套件 音频 API 与 SA 服务在 multimedia 仓，本仓只到 HDI/VDI 层。`test/sample/` 下有交互式样例（非产品CLI），不单列。

## 各API面明细

### 1. HDI接口

本仓是 HDI 的**服务端实现方**；IDL 定义在跨仓 `drivers/interface/audio`（v6_2），由 `hdi-gen` 生成 proxy/stub，本仓不手改生成物。

| 实现组 | 库（BUILD.gn目标） | 接口族 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `hdi_service/primary/audio_manager_driver.c` | `audio_primary_driver`（`hdi_service/primary/BUILD.gn`） | IAudioManager（v6_2）driver bind/init/dispatch | HDF 设备驱动入口，绑定 `IAUDIOMANAGER_INTERFACE_DESC` 并注册 `HdfAudioManagerHost` | 音频HDI服务（IAudioManager v6.2） |
| `hdi_service/primary/audio_manager_service.c` | `audio_manager_service_6.2`（`hdi_service/primary/BUILD.gn`） | IAudioManager stub | IAudioManager 服务桩实现，依赖 `drivers_interface_audio:libaudio_stub_6.2` | 音频HDI服务（IAudioManager v6.2） |
| `hdi_service/primary_impl/` | `audio_primary_impl_vendor`（`hdi_service/primary_impl/BUILD.gn`） | IAudioManager/IAudioAdapter/IAudioRender/IAudioCapture 核心逻辑 | Manager/Adapter/Render/Capture 的实际业务实现（community 走 `hdi_service/primary_impl/src/`，rich 走 `hdi_service/primary_impl/vdi_src/`） | 音频HDI服务（IAudioManager v6.2） |

### 2. VDI接口

VDI（Vendor Device Interface）是本仓**定义并对外承诺**的版本化 C 结构体接口，厂商按其实现 .so，由本仓 `hdi_service/primary_impl/vdi_src/` 通过 dlopen 加载并桥接 HDI↔VDI。

| 头文件 | 版本宏 | 接口族 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `interfaces/sound/v1_0/iaudio_manager_vdi.h` | `IAUDIO_VDI_MANAGER_MAJOR_VERSION=1` / `_MINOR_VERSION=0` | IAudioManagerVdi | 厂商音频管理器（GetAllAdapters/LoadAdapter/UnloadAdapter/ReleaseAudioManagerObject） | 音频VDI接口（IAudioManagerVdi/IAudioAdapterVdi/IAudioRenderVdi/IAudioCaptureVdi） |
| `interfaces/sound/v1_0/iaudio_adapter_vdi.h` | `IAUDIO_VDI_ADAPTER_MAJOR_VERSION=1` / `_MINOR_VERSION=0` | IAudioAdapterVdi | 厂商适配器（InitAllPorts/CreateRender/CreateCapture/路由/音量/扩展参数/认知流/通话场景） | 音频VDI接口（IAudioManagerVdi/IAudioAdapterVdi/IAudioRenderVdi/IAudioCaptureVdi） |
| `interfaces/sound/v1_0/iaudio_render_vdi.h` | `IAUDIO_VDI_RENDER_MAJOR_VERSION=1` / `_MINOR_VERSION=0` | IAudioRenderVdi | 厂商渲染（RenderFrame/控制/属性/场景/音量/mmap/回调） | 音频VDI接口（IAudioManagerVdi/IAudioAdapterVdi/IAudioRenderVdi/IAudioCaptureVdi） |
| `interfaces/sound/v1_0/iaudio_capture_vdi.h` | `IAUDIO_VDI_CAPTURE_MAJOR_VERSION=1` / `_MINOR_VERSION=0` | IAudioCaptureVdi | 厂商录音（CaptureFrame/CaptureFrameEc/控制/属性/场景/音量/mmap/回调） | 音频VDI接口（IAudioManagerVdi/IAudioAdapterVdi/IAudioRenderVdi/IAudioCaptureVdi） |
| `interfaces/sound/v1_0/iaudio_callback_vdi.h` | `IAUDIO_VDI_CALLBACK_MAJOR_VERSION=1` / `_MINOR_VERSION=0` | IAudioCallbackVdi | Render 回调与扩展参数回调契约 | 音频VDI接口（IAudioManagerVdi/IAudioAdapterVdi/IAudioRenderVdi/IAudioCaptureVdi） |
| `interfaces/sound/v1_0/iaudio_capture_callback_vdi.h` | `IAUDIO_CAPTURE_VDI_CALLBACK_MAJOR_VERSION=1` / `_MINOR_VERSION=0` | IAudioCaptureCallbackVdi | Capture 回调契约（CaptureCallback） | 音频VDI接口（IAudioManagerVdi/IAudioAdapterVdi/IAudioRenderVdi/IAudioCaptureVdi） |
| `interfaces/sound/v1_0/audio_types_vdi.h` | — | AudioSampleAttributesVdi 等类型 | VDI 全部数据类型（端口/格式/通道/路由/事件/回声/Offload/认知） | 音频VDI接口（IAudioManagerVdi/IAudioAdapterVdi/IAudioRenderVdi/IAudioCaptureVdi） |
| `interfaces/effect/v1_0/effect_factory.h` | `IEFFECT_VDI_MODEL_MAJOR_VERSION=1` / `_MINOR_VERSION=0` | EffectFactory | 厂商音效工厂（CreateController/DestroyController/GetDescriptor），导出 `GetEffectoyFactoryLib` | 音效VDI接口（IEffectControlVdi/EffectFactory） |
| `interfaces/effect/v1_0/ieffect_control_vdi.h` | `IEFFECT_VDI_CONTROL_MAJOR_VERSION=1` / `_MINOR_VERSION=0` | IEffectControlVdi | 厂商音效控制器（EffectProcess/SendCommand/GetEffectDescriptor/EffectReverse） | 音效VDI接口（IEffectControlVdi/EffectFactory） |
| `interfaces/effect/v1_0/effect_types_vdi.h` | — | EffectInfoVdi/AudioEffectBufferVdi 等 | 音效 VDI 数据类型与命令枚举 | 音效VDI接口（IEffectControlVdi/EffectFactory） |

### 3. 遗留HAL C API（interfaces/include/）

社区/直通构建路径下使用的 C 结构体 API；rich 构建下由 VDI 取代。10 个头文件构成一组。

| 头文件 | 接口族 | 用途一句话 | 条目 |
|---|---|---|---|
| `interfaces/include/audio_manager.h` | AudioManager | 适配器枚举/加载/卸载（GetAllAdapters/LoadAdapter/UnloadAdapter），`GetAudioManagerFuncs` 取实例 | 遗留HAL C API（AudioManager/AudioAdapter/AudioRender/AudioCapture） |
| `interfaces/include/audio_adapter.h` | AudioAdapter | InitAllPorts/CreateRender/CreateCapture/GetPortCapability/路由/静音/音量/扩展参数/设备状态 | 遗留HAL C API（AudioManager/AudioAdapter/AudioRender/AudioCapture） |
| `interfaces/include/audio_render.h` | AudioRender | 渲染（control/attr/scene/volume 复合 + RenderFrame/GetLatency/DrainBuffer/RegCallback） | 遗留HAL C API（AudioManager/AudioAdapter/AudioRender/AudioCapture） |
| `interfaces/include/audio_capture.h` | AudioCapture | 录音（control/attr/scene/volume 复合 + CaptureFrame/GetCapturePosition） | 遗留HAL C API（AudioManager/AudioAdapter/AudioRender/AudioCapture） |
| `interfaces/include/audio_control.h` | AudioControl | Start/Stop/Pause/Resume/Flush/TurnStandbyMode/AudioDevDump/IsSupportsPauseAndResume | 遗留HAL C API（AudioManager/AudioAdapter/AudioRender/AudioCapture） |
| `interfaces/include/audio_attribute.h` | AudioAttribute | GetFrameSize/GetFrameCount/SetSampleAttributes/ReqMmapBuffer/GetMmapPosition/AddAudioEffect 等 | 遗留HAL C API（AudioManager/AudioAdapter/AudioRender/AudioCapture） |
| `interfaces/include/audio_scene.h` | AudioScene | CheckSceneCapability/SelectScene | 遗留HAL C API（AudioManager/AudioAdapter/AudioRender/AudioCapture） |
| `interfaces/include/audio_volume.h` | AudioVolume | SetMute/GetMute/SetVolume/GetVolume/GetGainThreshold/GetGain/SetGain | 遗留HAL C API（AudioManager/AudioAdapter/AudioRender/AudioCapture） |
| `interfaces/include/audio_types.h` | AudioSampleAttributes 等类型 | 端口/设备/场景/格式/通道/采样属性/时间戳/mmap/路由/扩展参数键/回调类型 | 遗留HAL C API（AudioManager/AudioAdapter/AudioRender/AudioCapture） |
| `interfaces/include/audio_events.h` | AudioEvent/AudioEventType/AudioDeviceType | 媒体服务用的设备事件类型 | 遗留HAL C API（AudioManager/AudioAdapter/AudioRender/AudioCapture） |

### 4. 配置声明格式

| 格式 | 典型文件位置 | 声明对象 | 解析方 | 条目 |
|---|---|---|---|---|
| JSON | `config/audio_adapter.json` | 适配器名/端口方向/端口ID（primary/primary1/hdmi/usb/a2dp） | `hdi_service/primary_impl/src/audio_adapter_info_common.c` | 配置声明格式（适配器与通路JSON + 特性开关） |
| JSON | `config/audio_paths.json` | 通路计划（PathPlan/设备开关） | `hdi_service/pathselect/`（`PathSelAnalysisJson`） | 配置声明格式（适配器与通路JSON + 特性开关） |
| JSON | `config/alsa_adapter.json`、`config/alsa_paths.json` | ALSA 适配器与通路（`drivers_peripheral_audio_feature_alsa_lib=true`） | `supportlibs/alsa_adapter/` | 配置声明格式（适配器与通路JSON + 特性开关） |
| JSON | `audio_effect.json`（路径见 `effect/model/src/effect_model.c` 的 `AUDIO_EFFECT_PLAFORM_CONFIG`/`AUDIO_EFFECT_PRODUCT_CONFIG`） | 音效库与效果配置 | `effect/config/src/parse_effect_config.c` | 配置声明格式（适配器与通路JSON + 特性开关） |
| gni | `audio.gni` | 21 个 `declare_args()` 特性开关 | 构建系统（`BUILD.gn` 各处 import） | 配置声明格式（适配器与通路JSON + 特性开关） |
| JSON | `bundle.json` | 部件 `drivers_peripheral_audio`、`inner_kits`（`libaudio_header_static` 暴露 `interfaces/sound`+`interfaces/effect`）、`features` 列表 | 构建系统/部件管理 | 配置声明格式（适配器与通路JSON + 特性开关） |

## 消费者视图

| API面 | 已知主要消费方 | 跨仓同步点（如有） |
|---|---|---|
| HDI接口（IAudioManager v6_2） | 上层 audio_service / multimedia（经 `drivers/interface/audio` 生成的 proxy） | IDL 变更需走 `drivers/interface/audio` HDI 接口评审；接口码/序列化结构跨仓生成 |
| VDI接口（sound v1_0 / effect v1_0） | 芯片/器件厂商（按 VDI 头实现 .so） | VDI 头变更需同步厂商 .so 与 `hdi_service/primary_impl/vdi_src/` 桥接层；`bundle.json` 的 `inner_kits` 已声明 `interfaces/sound` 与 `interfaces/effect` 为对外头 |
| 遗留HAL C API（interfaces/include/） | community 构建的 `hal/hdi_passthrough/`、`supportlibs/adm_adapter/`、`supportlibs/alsa_adapter/` | 与 `hdi_service/primary_impl/src/` 实现同步；rich 构建不走此面 |
| 配置声明格式 | 配置编写者、`hdi_service/pathselect/`、`supportlibs/alsa_adapter/`、`effect/config/` | 特性开关翻转需 `audio.gni` 与 `bundle.json` 的 `features` 列表双向同步 |

## 稳定性与变更边界

- **自由演进**：遗留HAL C API（`interfaces/include/`）与配置 JSON/`audio.gni`，仓内可调；特性开关翻转必须同步 `bundle.json` 的 `features` 列表与 `audio.gni` 对应 `if` 块的 `defines`。
- **需跨仓同步**：HDI IDL 变更须在跨仓 `drivers/interface/audio`（v6_2）走 HDI 接口评审，本仓不反向修改 IDL，亦不手改 `hdi-gen` 生成物；VDI 头变更须同步厂商 .so 与 `hdi_service/primary_impl/vdi_src/` 桥接实现。
- **版本化/评审冻结**：HDI 走 v6_2 版本化（`libaudio_stub_6.2`/`libaudio_proxy_6.2`）；VDI 走 v1_0 版本化（`*_MAJOR_VERSION`/`*_MINOR_VERSION` 宏，追加字段不破坏旧实现）；音效 VDI 受 `drivers_peripheral_audio_feature_effect` 开关控制，默认关闭。
