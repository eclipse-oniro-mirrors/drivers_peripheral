# 术语表

## HDI（Hardware Driver Interface）
硬件驱动接口，OpenHarmony 驱动框架中上层服务访问硬件能力的标准化接口层。本仓是 HDI 的实现方（service stub），接口定义在 `drivers/interface/audio`。与 VDI 的区别：HDI 面向上层 IPC 调用，VDI 面向厂商库加载。

## VDI（Vendor Device Interface）
厂商设备接口，HDI 的下层抽象，供厂商实现音频适配库。本仓定义在 `interfaces/sound/v1_0/`（`iaudio_manager_vdi.h`、`iaudio_adapter_vdi.h`、`iaudio_render_vdi.h`、`iaudio_capture_vdi.h`）和 `interfaces/effect/v1_0/`。`AUDIO_VDI_ADAPTER_NUM_MAX = 20`（`iaudio_manager_vdi.h:30`）。与 HDI 的区别：VDI 是进程内函数指针表调用，HDI 是跨进程 IPC。

## Render（音频渲染 / `AudioRender`）
音频播放通道，对应下行数据通路。`AudioRender` 结构体（`interfaces/include/audio_render.h:56`）包含 `AudioControl`/`AudioAttribute`/`AudioScene`/`AudioVolume` 四个子接口及 `RenderFrame`/`GetRenderPosition`/`RegCallback`/`DrainBuffer` 等渲染专用方法。内部实现为 `AudioHwRender`（`audio_internal.h:267`），持有 `devDataHandle`（数据句柄）和 `devCtlHandle`（控制句柄）。

## Capture（音频录音 / `AudioCapture`）
音频录音通道，对应上行数据通路。`AudioCapture` 结构体（`interfaces/include/audio_capture.h:56`）包含与 Render 相同的四个子接口及 `CaptureFrame`/`GetCapturePosition` 方法。内部实现为 `AudioHwCapture`（`audio_internal.h:307`）。

## Adapter（音频适配器 / `AudioAdapter`）
声卡适配器，管理一组 Render/Capture 流及端口。`AudioAdapter`（`interfaces/include/audio_adapter.h:52`）提供 `InitAllPorts`/`CreateRender`/`DestroyRender`/`CreateCapture`/`DestroyCapture`/`GetPortCapability`/`SetPassthroughMode`/`UpdateAudioRoute`/`SetVoiceVolume`/`SetMicMute` 等方法。内部实现为 `AudioHwAdapter`（`audio_internal.h:324`），持有 `adapterDescriptor`、`portCapabilitys` 和 `AudioRenderAndCaptureInfo infos`（流列表）。按类型分 PRIMARY/PRIMARY_EXT/HDMI/USB/A2DP（`audio_adapter_info_common.h:38` `AudioAdapterType`）。

## Port（音频端口 / `AudioPort`）
声卡的端口抽象，区分输入/输出方向。`AudioPort`（`interfaces/include/audio_types.h:60`）含 `dir`（`AudioPortDirection`：PORT_OUT=0x1/PORT_IN=0x2/PORT_OUT_IN=0x3）、`portId`、`portName`。端口 ID 范围定义适配器类型：PRIMARY（0-10）、PRIMARY_EXT/HDMI（11-20）、USB（21-30）、A2DP（31-40）（`audio_adapter_info_common.h:23-36`）。

## Pin（音频引脚 / `AudioPortPin`）
端口对应的物理设备引脚，区分输出/输入。`AudioPortPin`（`audio_types.h:82`）：输出侧有 `PIN_OUT_SPEAKER`(0x1)/`PIN_OUT_HEADSET`(0x2)/`PIN_OUT_LINEOUT`(0x4)/`PIN_OUT_HDMI`(0x8)/`PIN_OUT_USB`(0x10) 等；输入侧有 `PIN_IN_MIC`(0x8000001)/`PIN_IN_HS_MIC`(0x8000002)/`PIN_IN_LINEIN`(0x8000004) 等。`CheckParaDesc`（`audio_adapter.c:86`）按 Render/Capture 类型校验 pins 合法性。

## Effect（音效处理）
音频效果处理，通过特性开关 `drivers_peripheral_audio_feature_effect`（默认 false）控制。`EffectModel`（`effect/model/src/effect_model.c`）管理音效库的动态加载/卸载，`EffectFactory`（`interfaces/effect/v1_0/effect_factory.h:43`）是厂商音效库需实现的工厂接口，提供 `CreateController`/`DestroyController`/`GetDescriptor` 方法。`IEffectControl` 为音效控制器接口，提供 `EffectProcess`/`SendCommand`/`EffectReverse` 方法。

## ALSA（Advanced Linux Sound Architecture）
Linux 标准音频驱动框架。本仓通过 `supportlibs/alsa_adapter/` 对接 ALSA，`alsa_soundcard.c` 读取 `alsa_adapter.json` 配置声卡信息，`alsa_snd_render.c`/`alsa_snd_capture.c` 封装 ALSA PCM 读写。特性开关 `drivers_peripheral_audio_feature_alsa_lib`（默认 false，`audio.gni:16`）控制 ALSA 适配库编译。

## ADM（Audio Device Manager）
内核音频设备管理适配层。`supportlibs/adm_adapter/` 通过 `HdfSBuf` 序列化参数，经 `AudioServiceDispatch`（`audio_interface_lib_render.c:111`）向内核音频驱动发送 ioctl 命令（如 `AUDIO_DRV_PCM_IOCTL_WRITE`/`AUDIO_DRV_PCM_IOCTL_READ`/`AUDIODRV_CTL_IOCTL_ELEM_WRITE`），实现数据传输和控制操作。

## Passthrough（直通模式）
核心实现层通过 `dlopen` 加载厂商适配库（`libaudio_render_adapter`/`libaudio_capture_adapter`/`libaudio_path_select`）的机制。`BindServiceRenderPassthrough`/`InterfaceLibModeRenderPassthrough`/`CloseServiceRenderPassthrough`（`audio_internal.h:423-425`）为函数指针类型，运行时从 .so 中 `dlsym` 获取，实现框架与厂商适配的解耦。

## PathSelect（路径选择）
根据音频设备和场景选择物理音频通路的机制。`hal/pathselect/src/audio_pathselect.c` 解析 `audio_paths.json`（`CJSONFILE_CONFIG_PATH`），按声卡服务名 + 设备名（Speaker/Headphones/MIC/micHs）查表获取 mixer 开关列表，写入内核声卡实现通路切换。

## StubCollector（桩收集器）
HDF 框架的 stub 对象管理组件，用于将 service 实现注册为可跨进程调用的 stub 对象。`StubCollectorGetOrNewObject`（`audio_manager_driver.c:112`）按接口描述符注册 `IAudioManager`/`IAudioAdapter`/`IAudioRender`/`IAudioCapture`/`IEffectModel`/`IEffectControl` stub 对象；`StubCollectorRemoveObject` 在销毁时注销。

## Community（社区版构建）
`drivers_peripheral_audio_feature_community`（默认 true，`audio.gni:19`）开关控制的社区版功能裁剪。community 构建裁剪 rich_device 专属功能，两个开关互斥。DFX 开关（hicollie/hitrace/hisysevent）在 community 构建中可能被裁剪。

## Offload（音频卸载）
`drivers_peripheral_audio_feature_offload`（默认 false，`audio.gni:22`）开关控制，将音频处理卸载到硬件 DSP 执行，降低 CPU 占用。VDI 类型 `AudioCategoryVdi` 新增 `AUDIO_VDI_OFFLOAD`(5)（`audio_types_vdi.h:70`），`AudioOffloadInfoVdi`（`audio_types_vdi.h:329`）描述卸载流属性。

## DFX（Design for eXcellence）
可观测性设计，包含 HiTrace（耗时打点）、HiCollie（看门狗）、HiSysEvent（事件上报）。`audio_dfx/src/audio_dfx.cpp` 实现三个能力，分别由 `AUDIO_HITRACE_ENABLE`/`AUDIO_HICOLLIE_ENABLE`/`AUDIO_HISYSEVENT_ENABLE` 编译宏控制（对应 `audio.gni:24-26` 开关，默认均 true）。`AUDIO_RECLAIM_MEMORY_ENABLE` 控制内存回收机制。
