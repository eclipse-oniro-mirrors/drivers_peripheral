# 架构设计及约束

## 架构设计

### 设计原则

| 原则 | 描述 | 理由 |
|---|---|---|
| IDL 实现方与定义方分离 | 本仓实现 HDI service stub，IDL 定义在 `drivers/interface/audio` | 接口变更需走 HDI 接口评审，避免实现方反向破坏接口契约（AGENTS.md 架构不变量） |
| 厂商适配与框架逻辑分层 | `hal/` 只做硬件抽象，框架业务逻辑在 `hdi_service/primary_impl/` | HAL 层由芯片厂商维护，框架逻辑变更不应污染厂商适配代码 |
| 动态库加载解耦 | Manager 通过 `dlopen` 加载 `libaudio_render_adapter`/`libaudio_capture_adapter`/`libaudio_path_select`；Service 加载 `libaudio_primary_impl_vendor.so`；Effect 加载厂商音效 `.so` | 允许厂商按需替换适配库而无需重新编译框架代码（`audio_manager.c:103` `InitCapturePassthroughHandle`） |
| 特性开关编译期裁剪 | `audio.gni` 中 21 个 `declare_args()` 开关控制功能编译 | 适配 standard/small 系统及 community/rich_device 互斥场景（`audio.gni:9`） |
| 引用计数管理适配器生命周期 | `adapterInfos[pos].refCnt` 控制适配器加载/卸载 | 同一声卡可被多个上层调用方共享，引用计数归零才真正释放（`audio_manager.c:444` `AudioManagerIncreaseAdapterRef`） |
| 版本化 VDI 接口 | `interfaces/sound/v1_0/`、`interfaces/effect/v1_0/` 为版本化接口目录 | 新增字段追加不破坏现有版本，支持多版本共存（AGENTS.md 约束） |
| DFX 必须覆盖关键路径 | HiTrace/HiCollie/HiSysEvent 开关默认开启（非 community） | 音频卡死和错误需可观测可恢复（`audio.gni:24-26`） |

### 逻辑架构

```plantuml
@startuml
skinparam componentStyle rectangle

package "上层 (audio_service / multimedia)" {
}

package "drivers/interface/audio (IDL 定义, 非本仓)" {
    component "proxy\n(hdi-gen 生成)" as Proxy
}

package "本仓: drivers/peripheral/audio" {

    package "HDF 驱动入口层\n(hdi_service/primary/)" {
        component "AudioManagerDriver\n(audio_manager_driver.c)" as DriverEntry
        component "AudioManagerService\n(audio_manager_service.c)" as SvcLoader
    }

    package "核心实现层\n(hdi_service/primary_impl/)" {
        component "AudioHwManager\n(audio_manager.c)" as HwManager
        component "AudioHwAdapter\n(audio_adapter.c)" as HwAdapter
        component "AudioHwRender\n(audio_render.c)" as HwRender
        component "AudioHwCapture\n(audio_capture.c)" as HwCapture
        component "AdapterInfoCommon\n(audio_adapter_info_common.c)" as AdapterInfo
    }

    package "音效层\n(effect/)" {
        component "EffectModel\n(effect_model.c)" as EffectModel
        component "EffectControl\n(effect_control.c)" as EffectControl
        component "EffectDriver\n(audio_effect_driver.c)" as EffectDriver
    }

    package "HAL 层\n(hal/)" {
        component "PathSelect\n(audio_pathselect.c)" as PathSelect
        component "HdiPassthrough\n(hdi_passthrough/)" as Passthrough
        component "HdiBinderServer\n(hdi_binder/server/)" as BinderServer
    }

    package "支持库层\n(supportlibs/)" {
        component "ADM Adapter\n(adm_adapter/)" as AdmAdapter
        component "ALSA Adapter\n(alsa_adapter/)" as AlsaAdapter
    }

    package "DFX 层\n(audio_dfx/)" {
        component "AudioDfx\n(audio_dfx.cpp)" as Dfx
    }
}

package "内核" {
    component "ALSA / 厂商声卡驱动" as Kernel
}

上层 --> Proxy
Proxy --> DriverEntry : IPC (HdfSBuf)
DriverEntry --> SvcLoader : StubCollector dispatch
SvcLoader --> HwManager : dlopen\nlibaudio_primary_impl_vendor.so

HwManager --> HwAdapter : LoadAdapter
HwAdapter --> HwRender : CreateRender
HwAdapter --> HwCapture : CreateCapture
HwManager --> AdapterInfo : 读取 audio_adapter.json
HwAdapter --> PathSelect : 路径选择

HwRender --> AdmAdapter : dlopen\nlibaudio_render_adapter
HwCapture --> AdmAdapter : dlopen\nlibaudio_capture_adapter
AdmAdapter --> Kernel : AudioServiceDispatch\n(AUDIO_DRV_PCM_IOCTL_WRITE/READ)

AlsaAdapter --> Kernel : ALSA libsnd

EffectDriver --> EffectModel : IEffectModelGet
EffectModel --> EffectControl : CreateEffectController
EffectModel --> Kernel : dlopen 厂商音效 .so

HwRender --> Dfx : HiTrace/HiCollie
HwManager --> Dfx : HiSysEvent
@enduml
```

各层职责与核心类/源码位置：

| 层次 | 职责 | 核心类/文件 | 上下游调用 |
|---|---|---|---|
| HDF 驱动入口层 | 注册 HDF 设备驱动，接收 IPC 请求并 dispatch | `HdfAudioManagerHost`（`hdi_service/primary/audio_manager_driver.c:28`），`AudioManagerPriv`（`audio_manager_service.c:29`） | 上接 proxy IPC，下接核心实现 |
| 核心实现层 | 适配器管理、流创建/销毁、参数校验、引用计数 | `AudioHwManager`（`audio_internal.h:340`），`AudioHwAdapter`（`audio_internal.h:324`），`AudioHwRender`（`audio_internal.h:267`），`AudioHwCapture`（`audio_internal.h:307`） | 上接入口层，下接 HAL/支持库 |
| 音效层 | 音效库动态加载、音效控制器创建/销毁 | `EffectModelService`（`effect_host_common.h:50`），`ControllerManager`（`effect_host_common.h:54`），`AudioEffectLibInfo`（`effect_model.c:33`） | 上接 effect driver，下接厂商音效库 |
| HAL 层 | 路径选择 JSON 解析、passthrough 适配 | `audio_pathselect.c`，`hal/hdi_passthrough/src/audio_common.c` | 上接核心实现，下接内核声卡 |
| 支持库层 | ADM 适配（内核 dispatch 通信）、ALSA 适配 | `audio_interface_lib_render.c`，`alsa_soundcard.c` | 上接核心实现 dlopen，下接内核 ALSA |
| DFX 层 | HiTrace 打点、HiCollie 看门狗、HiSysEvent 事件 | `audio_dfx.cpp` | 被核心实现层调用 |

### 非功能设计

| 场景类别 | 方案设计 |
|---|---|
| 并发安全 | 适配器列表用 `pthread_mutex_t g_adapterInfoLock`（`audio_adapter_info_common.c:44`）保护；适配器内流列表用 `pthread_mutex_t infosLock`（`AudioHwAdapter`，`audio_internal.h:330`）；Render/Capture 帧模式用 `pthread_mutex_t frameRenderMode.mutex`/`frameCaptureMode.mutex`（`audio_internal.h:162`/`295`）；音效库列表用 `pthread_rwlock_t g_rwEffectLock`（`effect_model.c:31`）读写锁保护 |
| 资源生命周期 | 适配器引用计数 `refCnt`（`audio_manager.c:246`），归零后 `AudioManagerServiceRemvAdapter` 释放端口能力内存；流对象 `renderServicePtr[10]`/`captureServicePtr[10]` 按 ID 索引，`MAX_AUDIO_STREAM_NUM=10`（`audio_internal.h:62`）；音效库 `effectCnt` 引用计数（`effect_model.c:165`） |
| 实时性 | `SetThreadPriority`（`audio_manager_driver.c:75`）设置 `SCHED_FIFO` 调度策略，优先级 1，保障音频数据通路实时性 |
| 可靠性 | HiCollie `SetTimer` 超时 8 秒（`audio_dfx.cpp:34`），触发 LOG + RECOVERY；`AudioDfxSysEventError` 超阈值 30ms 上报 HiSysEvent FAULT（`audio_dfx.h:29`） |
| 内存回收 | `AUDIO_RECLAIM_MEMORY_ENABLE` 特性下，`Counter` + 定时器（120 秒）触发 `/proc/<pid>/reclaim` 回收文件页（`audio_dfx.cpp:170`） |
| 参数校验 | `CheckParaDesc` 校验 pins 合法性（`audio_adapter.c:86`），`CheckParaAttr` 校验采样属性（`audio_adapter.c:131`），`CheckAttrFormat` 校验音频格式（`audio_common.c:86`） |
| 动态库安全 | `dlopen` 前用 `realpath` 校验路径，`LoadLibraryByName`（`effect_model.c:63`）校验路径前缀为 `HDF_LIBRARY_DIR`，防止路径注入 |

## 架构约束

- **HDI service 是 IDL 的实现方**
  - **what**：接口定义在 `drivers/interface/audio`（IDL），本仓 `hdi_service/` 实现服务端 stub，禁止反向修改 IDL 文件。实现位置：`hdi_service/primary_impl/src/`。
  - **why**：直接修改 IDL 会破坏 ABI 契约，导致上层 proxy 与下游 audio_service/multimedia 不兼容，需走 HDI 接口评审流程。

- **HAL 层不承载框架业务逻辑**
  - **what**：`hal/` 目录只做硬件抽象和路径选择，框架业务逻辑（适配器管理、流生命周期、引用计数）必须在 `hdi_service/primary_impl/` 中实现。
  - **why**：HAL 层由芯片厂商维护，框架逻辑写入 HAL 会导致厂商适配与框架耦合，升级时产生冲突。

- **community 与 rich_device 开关互斥**
  - **what**：`drivers_peripheral_audio_feature_community`（默认 true）与 `drivers_peripheral_audio_feature_rich_device`（默认 false）不能同时为 true。实现位置：`audio.gni:18-19`。
  - **why**：两个开关控制不同的功能裁剪集，同时为 true 时行为未定义（AGENTS.md 项目特定陷阱）。

- **特性开关双写约束**
  - **what**：`audio.gni` 中开关变更需同时更新 `declare_args()` 默认值和对应 `if` 块的 `defines`，并同步 `bundle.json` 的 `features` 列表。
  - **why**：`bundle.json` 的 features 列表是构建系统的组件元数据来源，不同步会导致构建配置与实际编译宏不一致（AGENTS.md 项目特定陷阱）。

- **proxy_stub 开关控制 IPC 能力**
  - **what**：`drivers_peripheral_audio_feature_hdf_proxy_stub`（默认 true）控制 proxy/stub 编译，关闭后无法 IPC。
  - **why**：关闭该开关后上层无法通过 IPC 调用本仓 HDI service，仅适用于进程内直连场景。

- **流对象数量上限**
  - **what**：每个适配器最多 10 个 Render 和 10 个 Capture 流（`MAX_AUDIO_STREAM_NUM=10`，`audio_internal.h:62`），适配器最多 8 个（`SUPPORT_ADAPTER_NUM_MAX=8`，`audio_internal.h:127`）。
  - **why**：静态数组分配避免动态内存碎片化，但超出上限时 `GetAvailableRenderID` 返回 `MAX_AUDIO_STREAM_NUM` 导致创建失败。

- **ALSA 路径配置**
  - **what**：`drivers_peripheral_audio_vendor_alsa_path` 为空时使用默认 ALSA 库路径。实现位置：`audio.gni:30`。
  - **why**：厂商自定义 ALSA 库路径时需指定，为空则框架使用系统默认路径加载 ALSA 适配库。
