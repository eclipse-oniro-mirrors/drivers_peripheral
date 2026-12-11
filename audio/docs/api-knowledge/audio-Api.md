# audio API实体知识

按API组组织，每组一张五维表：**接口定义、语义与场景、规格与约束、知识关联、代码与符号**。路径相对仓根；本仓无 `docs/knowledge/`，涉及运行机制细节见 `AGENTS.md` 与源码注释，本页聚焦"对外契约"。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498`。API分组与总览见 [api-inventory.md](api-inventory.md)；只摘录本模块**对外承诺**的方法，内部辅助函数不入本页。

## 音频HDI服务（IAudioManager v6.2）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | IDL 头在跨仓 `drivers/interface/audio`（v6_2，生成 `v6_2/iaudio_manager.h`、`v6_2/iaudio_adapter.h`、`v6_2/iaudio_render.h`、`v6_2/iaudio_capture.h`、`v6_2/audio_types.h`）；本仓实现库 `audio_primary_driver`（`hdi_service/primary/BUILD.gn`）、`audio_manager_service_6.2`（同 BUILD.gn）、`audio_primary_impl_vendor`（`hdi_service/primary_impl/BUILD.gn`） |
| 关键方法 | `IAudioManager::GetAllAdapters` 枚举适配器；`IAudioManager::LoadAdapter` 加载适配器得 `IAudioAdapter`；`IAudioAdapter::InitAllPorts` 初始化端口；`IAudioAdapter::CreateRender`/`CreateCapture` 创建流；`IAudioRender::RenderFrame`/`IAudioCapture::CaptureFrame` 帧读写；`IAudioRender::Start`/`Stop`/`Pause`/`Resume` 控制流；`IAudioAdapter::UpdateAudioRoute` 路由 |
| 数据类型 | `IAudioManager`/`IAudioAdapter`/`IAudioRender`/`IAudioCapture`（v6_2 生成结构体，函数指针表）；`AudioAdapterDescriptor`/`AudioPort`/`AudioDeviceDescriptor`/`AudioSampleAttributes`/`AudioRoute`/`AudioMmapBufferDescriptor`（见 `interfaces/include/audio_types.h` 旧定义与 v6_2 生成定义） |
| 获取方式 | 上层经 `drivers/interface/audio` v6_2 生成的 proxy 调用；本仓服务端由 `IAudioManagerGet(true)`（`hdi_service/primary_impl/src/audio_manager.c`）构造 `IAudioManager` 实例，经 `StubCollectorGetOrNewObject` 注册为 stub |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 本仓是 HDI 服务端：接收 proxy IPC 请求，分发到 Manager/Adapter/Render/Capture 实现。`LoadAdapter` 返回的是可用 `IAudioAdapter`；`RenderFrame`/`CaptureFrame` 返回 0 表示本帧读写完成（同步）；`TurnStandbyMode` 返回 0=进入待机、正值=取消待机、负值=失败 |
| 典型调用流程 | 上层 proxy → IPC → `AudioManagerDriverDispatch`（`hdi_service/primary/audio_manager_driver.c`）→ stub 分发 → `IAudioManager` 实现（`audio_primary_impl_vendor`）→ Manager 查 adapterInfos → LoadAdapter → Adapter.CreateRender → Render.Start → RenderFrame 循环 → Stop → DestroyRender → UnloadAdapter |
| 前置条件 | HDF 设备已 bind（`HdfAudioManagerDriverBind` 设置 `IAUDIOMANAGER_INTERFACE_DESC`）；`HdfAudioManagerDriverInit` 已设 `DEVICE_CLASS_AUDIO`；community 构建需 `audio.gni` 中对应特性开关就绪 |
| 后置状态 | LoadAdapter 成功后 `adapterInfos[].refCnt` 自增；CreateRender/Capture 写入 `AudioHwAdapter.infos.renderServicePtr[]`/`captureServicePtr[]`（上限 `MAX_AUDIO_STREAM_NUM` 即 10）；Destroy 后置 NULL，失败路径已释放已分配句柄 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | HDF 设备类 `DEVICE_CLASS_AUDIO`（`HdfDeviceSetClass`）；IPC 入口经 HDF 框架鉴权，无额外 `ohos.permission.*` 声明 |
| 错误码 | `hdi_service/primary_impl/include/audio_internal.h` 的 `AUDIO_UHDF_ERR_CODE`：`AUDIO_SUCCESS=0`、`AUDIO_ERR_INTERNAL=-1`、`AUDIO_ERR_NOT_SUPPORT=-2`、`AUDIO_ERR_INVALID_PARAM=-3`、`AUDIO_ERR_INVALID_OBJECT=-4`、`AUDIO_ERR_MALLOC_FAIL=-6`、`AUDIO_ERR_NOTREADY=-7001`、`AUDIO_ERR_AI_BUSY=-7002`、`AUDIO_ERR_AO_BUSY=-7003`；底层 HDF 错误码见 `hdf_base.h`（如 `HDF_ERR_INVALID_PARAM`、`HDF_ERR_INVALID_OBJECT`、`HDF_ERR_MALLOC_FAIL`） |
| 线程与并发 | `AudioHwAdapter.infosLock`（pthread_mutex）保护 render/capture 列表；`AudioFrameRenderMode.mutex`/`AudioFrameCaptureMode.mutex` 保护帧状态；driver bind 设 SCHED_FIFO 优先级 1（`SetThreadPriority`）；VDI 路径用 `g_managerMutex` 与线程池（`THREAD_POOL_COUNT=32`，`hdi_service/primary_impl/vdi_src/audio_manager_vdi.c`） |
| 容量与配额 | 同适配器最大流数 `MAX_AUDIO_STREAM_NUM=10`；支持适配器数 `SUPPORT_ADAPTER_NUM_MAX=8`；VDI 适配器数 `AUDIO_VDI_ADAPTER_NUM_MAX=20`；错误日志环 `ERROR_LOG_MAX_NUM=8` |
| 稳定性等级 | HDI 版本化（v6_2）；IDL 变更走跨仓 HDI 评审，本仓不反向修改 IDL，详见 [api-conventions.md](api-conventions.md) |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | 跨仓 `drivers/interface/audio`（v6_2 IDL）；`hdf_core`（`libhdf_host`/`libhdf_ipc_adapter`/`libhdi`/`StubCollector`）；`drivers_interface_audio:libaudio_stub_6.2`/`libaudio_proxy_6.2` |
| 下游影响 | 调用改变硬件音频通路、流状态、路由表、音量/静音、mmap 缓冲；Render 回调经 `IAudioCallback` 上送 `AUDIO_NONBLOCK_WRITE_COMPLETED`/`AUDIO_DRAIN_COMPLETED`/`AUDIO_RENDER_FULL`/`AUDIO_ERROR_OCCUR` |
| 平级关联 | VDI 接口组是其厂商实现承载层（rich 构建：HDI→VDI 桥接）；遗留 HAL C API 组是 community 构建的等价承载层；音效 VDI 接口组并行独立挂载 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | 跨仓 `drivers/interface/audio`（v6_2 IDL，本仓不维护）；生成头 `v6_2/iaudio_manager.h` 经 `hdi_service/primary_impl/include/audio_internal.h` 引入 |
| 实现入口 | driver：`hdi_service/primary/audio_manager_driver.c`（`HdfAudioManagerDriverBind`/`HdfAudioManagerDriverInit`/`AudioManagerDriverDispatch`）；service stub：`hdi_service/primary/audio_manager_service.c`；核心逻辑：`hdi_service/primary_impl/src/audio_manager.c`、`hdi_service/primary_impl/src/audio_adapter.c`、`hdi_service/primary_impl/src/audio_render.c`、`hdi_service/primary_impl/src/audio_capture.c` |
| IPC接口码/协议 | 接口描述符 `IAUDIOMANAGER_INTERFACE_DESC`（`HdfDeviceObjectSetInterfaceDesc`，`hdi_service/primary/audio_manager_driver.c`）；序列化由 `drivers_interface_audio:libaudio_stub_6.2` 生成的 sbuf 编解码完成 |
| 测试参考 | `test/unittest/common/manager/audio_manager_common_test.cpp`、`test/unittest/common/adapter/audio_adapter_common_test.cpp`、`test/unittest/common/render/audio_render_common_test.cpp`、`test/sample/idl_render.c`（标准 render 用法范例） |

## 音频VDI接口（IAudioManagerVdi/IAudioAdapterVdi/IAudioRenderVdi/IAudioCaptureVdi）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/sound/v1_0/iaudio_manager_vdi.h`、`iaudio_adapter_vdi.h`、`iaudio_render_vdi.h`、`iaudio_capture_vdi.h`、`iaudio_callback_vdi.h`、`iaudio_capture_callback_vdi.h`、`audio_types_vdi.h`；本仓桥接库 `audio_primary_impl_vendor`（`hdi_service/primary_impl/BUILD.gn`，`hdi_service/primary_impl/vdi_src/` 路径）；厂商实现 .so 由本仓 dlopen 加载 |
| 关键方法 | `IAudioManagerVdi::GetAllAdapters`/`LoadAdapter`/`UnloadAdapter`/`ReleaseAudioManagerObject`；`IAudioAdapterVdi::InitAllPorts`/`CreateRender`/`CreateCapture`/`GetPortCapability`/`UpdateAudioRoute`/`SetMicMute`/`SetVoiceVolume`/`SetExtraParams`/`RegExtraParamObserver`/`CreateCognitionStream`/`SetPhoneCallScene`/`CheckSupport`；`IAudioRenderVdi::RenderFrame`/`Start`/`Stop`/`ReqMmapBuffer`/`SetVolumeWithRamp`/`SetBufferSize`；`IAudioCaptureVdi::CaptureFrame`/`CaptureFrameEc`/`RegCallback` |
| 数据类型 | `AudioAdapterDescriptorVdi`/`AudioPortVdi`/`AudioDeviceDescriptorVdi`/`AudioSampleAttributesVdi`（含 `AudioOffloadInfoVdi`/`EcSampleAttributesVdi`/`RawSampleAttributesVdi`）/`AudioPortCapabilityVdi`/`AudioMmapBufferDescriptorVdi`/`AudioRouteVdi`/`AudioCaptureFrameInfoVdi`；枚举 `AudioPortPinVdi`/`AudioCategoryVdi`（含 `AUDIO_VDI_OFFLOAD`/`AUDIO_VDI_DIRECT`/`AUDIO_VDI_TTS` 等）/`AudioFormatVdi`/`AudioInputTypeVdi`/`SceneTypeVdi`（均见 `audio_types_vdi.h`） |
| 获取方式 | 本仓桥接层 `AudioManagerPrivVdi`（`hdi_service/primary_impl/vdi_src/audio_manager_vdi.c`）经 `dlopen` 厂商 .so，取符号 `AudioManagerCreateIfInstanceVdi` 构造 `IAudioManagerVdi`；VDI 接口首参为 `self` 指针，厂商实现内含状态 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | VDI 是 HDI 的厂商承载层：本仓桥接层把 HDI（v6_2）调用翻译为 VDI（v1_0）调用，再由厂商 .so 落到硬件。`RenderFrame`/`CaptureFrame` 同步返回；`CreateCognitionStream`/`NotifyCognitionData` 为认知流（语音唤醒等）异步通道；`SetPhoneCallScene` 切换通话场景（`AUDIO_VDI_SCENE_TYPE_MODEM`/`_TRANSFER`） |
| 典型调用流程 | HDI proxy → IAudioManager（v6_2）→ `audio_manager_vdi.c` 桥接 → `IAudioManagerVdi::GetAllAdapters` → `LoadAdapter` → `IAudioAdapterVdi::CreateRender` → `IAudioRenderVdi::Start` → `RenderFrame` → `Stop` → `DestroyRender` → `UnloadAdapter` |
| 前置条件 | 厂商 .so 已部署到 `/vendor/lib64/<name>.z.so`（`effect_model.c` 同款加载约定）；特性开关 `drivers_peripheral_audio_feature_community=false`（rich 构建走 vdi_src，`hdi_service/primary_impl/BUILD.gn` 的 `else` 分支）；`drivers_peripheral_audio_feature_add_streams` 控制 `AUDIO_ADD_STREAMS` |
| 后置状态 | LoadAdapter 维护 `descs[]`/`vdiDescs`/`vdiDescsCount`；CreateRender/Capture 写入 `AudioHwAdapter.infos`；`g_managerMutex` 保护管理器状态；失败路径 `AudioManagerReleaseDesc`/`AudioManagerReleaseVdiDesc` 释放端口与名称内存 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无额外 `ohos.permission.*`；VDI .so 加载路径 `/vendor/lib64/`（64 位）或 `/vendor/lib/`（32 位，见 `effect/model/src/effect_model.c` 的 `LoadLibraryByName` 约定） |
| 错误码 | VDI 返回 `int32_t`，0 成功、负值失败；桥接层将 VDI 错误映射为 `AUDIO_UHDF_ERR_CODE`（`audio_internal.h`）与 HDF 错误码；`CHECK_NULL_PTR_RETURN`/`CHECK_TRUE_RETURN_RET_LOG` 为常用校验宏 |
| 线程与并发 | `g_managerMutex`（pthread_mutex）保护管理器；桥接层设 `SetMaxWorkThreadNum(THREAD_POOL_COUNT=32)`；回调经 `IAudioCallbackVdi`/`IAudioCaptureCallbackVdi` 上送，回调线程由厂商 .so 决定 |
| 容量与配额 | `AUDIO_VDI_ADAPTER_NUM_MAX=20`（`iaudio_manager_vdi.h`）；`AUDIO_VDI_PORT_NUM_MAX`（`audio_common_vdi.h`，用于端口释放校验）；`MAX_AUDIO_STREAM_NUM=10` |
| 稳定性等级 | VDI 版本化（v1_0，`*_MAJOR_VERSION`/`*_MINOR_VERSION` 宏）；新增字段/方法追加不破坏旧厂商 .so，详见 [api-conventions.md](api-conventions.md) |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | 音频 HDI 服务组（v6_2）是其调用方；`audio_dfx`（`audio_dfx/include/audio_dfx.h`）提供 HiTrace/HiSysEvent/定时器；`hdf_core` 提供内存/线程池 |
| 下游影响 | 厂商 .so 内驱动硬件音频编解码、ALSA/自定义通路、Offload、回声消除（`CaptureFrameEc`）、认知流 |
| 平级关联 | 音效 VDI 接口组同属 VDI 体系但独立挂载（effect host）；遗留 HAL C API 组是 community 构建的等价面（互斥，由 `drivers_peripheral_audio_feature_community` 选择） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/sound/v1_0/iaudio_manager_vdi.h`、`iaudio_adapter_vdi.h`、`iaudio_render_vdi.h`、`iaudio_capture_vdi.h`、`iaudio_callback_vdi.h`、`iaudio_capture_callback_vdi.h`、`audio_types_vdi.h` |
| 实现入口 | 桥接层：`hdi_service/primary_impl/vdi_src/audio_manager_vdi.c`、`audio_adapter_vdi.c`、`audio_render_vdi.c`、`audio_capture_vdi.c`、`audio_common_vdi.c`；私有头：`hdi_service/primary_impl/vdi_src/audio_manager_vdi.h`、`audio_adapter_vdi.h`、`audio_render_vdi.h`、`audio_capture_vdi.h`、`audio_common_vdi.h` |
| IPC接口码/协议 | VDI 本身为进程内函数指针表（无 IPC）；HDI↔VDI 桥接在 `audio_primary_impl_vendor` 库内完成；`bundle.json` 的 `inner_kits` 声明 `interfaces/sound` 为对外头 |
| 测试参考 | `test/unittest/common/render/audio_render_common_test.cpp`、`test/unittest/common/capture/audio_capture_common_test.cpp`、`test/unittest/common/adapter/audio_adapter_direct_test.cpp`、`test/benchmarktest/render/` |

## 音效VDI接口（IEffectControlVdi/EffectFactory）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/effect/v1_0/effect_factory.h`、`ieffect_control_vdi.h`、`effect_types_vdi.h`；本仓实现库 `effect_model_service_1.0`（`effect/model/BUILD.gn`）、`effect_model_service`（`effect/host/BUILD.gn`）、`mock_effect_lib`（`effect/model/src/mock_effect/BUILD.gn`，示例厂商库） |
| 关键方法 | `EffectFactory::CreateController`（按 `EffectInfoVdi` 创建 `IEffectControlVdi`）、`DestroyController`、`GetDescriptor`；`IEffectControlVdi::EffectProcess`（处理一帧）、`SendCommand`（`EffectCommandTableIndexVdi` 命令）、`GetEffectDescriptor`、`EffectReverse`；厂商 .so 导出 `GetEffectoyFactoryLib` 返回 `EffectFactory*` |
| 数据类型 | `EffectInfoVdi`（libName/effectId/ioDirection）、`EffectControllerDescriptorVdi`、`AudioEffectBufferVdi`（frameCount/datatag/rawData/rawDataLen）、`EffectCommandTable`（cmd+func）、`ControllerIdVdi`；枚举 `EffectCommandTableIndexVdi`（INIT_CONTROLLER/SET_CONFIG/GET_CONFIG/RESET/ENABLE/DISABLE/SET_PARAM/GET_PARAM）、`AudioEffectHDICommandVdi`（EFFECT_INIT/BYPASS/HEAD_MODE/ROOM_MODE/BLUETOOTH_MODE/DESTROY/SPATIAL_DEVICE_TYPE）、`AudioEffectBufferVdiTag` |
| 获取方式 | 本仓 `effect/model/src/effect_model.c` 经 `LoadLibraryByName` dlopen 厂商 .so，调 `GetEffectoyFactoryLib` 取 `EffectFactory`；上层经 HDI `IEffectModel`（v1_0，生成）→ `effect/host/audio_effect_driver.c` → `effect/model/src/effect_control.c` → `IEffectControlVdi` |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | `EffectProcess` 对输入 `AudioEffectBufferVdi` 处理后写 output（同步，单帧）；`SendCommand` 透传厂商命令；`EffectReverse` 反向处理。`EffectFactory` 由厂商导出，本仓按 `EffectInfoVdi.libName` 匹配已加载库 |
| 典型调用流程 | HDI `IEffectModel` → `HdfEffectModelDriverBind`（`effect/host/audio_effect_driver.c`，设 `IEFFECTMODEL_INTERFACE_DESC`）→ `effect_model.c` 加载/匹配 effect 库 → `EffectFactory::CreateController` → `IEffectControlVdi::EffectProcess`（每帧）→ `DestroyController` |
| 前置条件 | `drivers_peripheral_audio_feature_effect=true`（默认 false，`audio.gni`/`effect/BUILD.gn` 的 `if` 守护）；音效配置 JSON 存在（`AUDIO_EFFECT_PLAFORM_CONFIG`=`HDF_CONFIG_DIR/audio_effect.json`、`AUDIO_EFFECT_PRODUCT_CONFIG`=`HDF_CHIP_PROD_CONFIG_DIR/audio_effect.json`）；厂商 .so 已部署 |
| 后置状态 | 加载成功的库写入 `g_libInfos[AUDIO_EFFECT_NUM_MAX=10]`，`pthread_rwlock_t g_rwEffectLock` 保护；`ControllerManager` 管理活跃控制器；失败路径 `OsalMemFree` 释放已分配 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | HDF 设备类 `DEVICE_CLASS_AUDIO`（`effect/host/audio_effect_driver.c` 的 `HdfDeviceSetClass`）；无额外权限声明 |
| 错误码 | 返回 `int32_t`，0 成功、负值失败；`HDF_ERR_INVALID_PARAM`/`HDF_FAILURE`（`effect/model/src/effect_control.c` 的 `CHECK_TRUE_RETURN_RET_LOG`）；`AUDIO_EFFECT_NUM_MAX` 超限返回失败 |
| 线程与并发 | `g_rwEffectLock`（pthread_rwlock）保护 `g_libInfos`；`HdfAudioStartTrace`/`HdfAudioFinishTrace` 包裹 `EffectProcess` 计耗时 |
| 容量与配额 | 已加载音效库上限 `AUDIO_EFFECT_NUM_MAX=10`；`AUDIO_EFFECT_NUM_MAX+1` 查找失败 |
| 稳定性等级 | VDI 版本化（v1_0，`IEFFECT_VDI_*_MAJOR/MINOR_VERSION`）；受 `drivers_peripheral_audio_feature_effect` 开关控制 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | 音频 HDI 服务组（音效流可挂到 Render/Capture 的 `AddAudioEffect`/`RemoveAudioEffect`，`interfaces/include/audio_attribute.h`）；`effect/config/src/parse_effect_config.c` 解析音效配置 |
| 下游影响 | 厂商 .so 内执行音效算法（EQ/回声/空间音频等）；`EffectProcess` 改变 output 缓冲数据 |
| 平级关联 | 音频 VDI 接口组（同为 v1_0 VDI，但服务于不同设备域）；遗留 HAL C API 组的 `AddAudioEffect` 是其挂载入口 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/effect/v1_0/effect_factory.h`、`ieffect_control_vdi.h`、`effect_types_vdi.h` |
| 实现入口 | 模型服务：`effect/model/src/effect_model.c`（`LoadLibraryByName`/`GetEffectLibInfoByName`）、`effect/model/src/effect_control.c`（`EffectControlEffectProcess` 等转调 VDI）、`effect/model/src/effect_core.c`（控制器管理）；HDI 驱动：`effect/host/audio_effect_driver.c`（`HdfEffectModelDriverBind`/`HdfEffectDriverInit`）；私有头：`effect/model/include/effect_host_common.h`、`effect/model/include/effect_core.h` |
| IPC接口码/协议 | 接口描述符 `IEFFECTMODEL_INTERFACE_DESC`（`effect/host/audio_effect_driver.c`）；`EffectCommandTable` 为厂商命令分发表 |
| 测试参考 | `effect/test/unittest/effect_model_test.cpp`、`effect/test/unittest/effect_control_test.cpp`、`effect/test/unittest/effect_common.cpp`、`effect/test/fuzztest/effectcontrol_fuzzer/effectcontrol_fuzzer.cpp`、`effect/test/fuzztest/effectmodel_fuzzer/effectmodel_fuzzer.cpp` |

## 遗留HAL C API（AudioManager/AudioAdapter/AudioRender/AudioCapture）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/include/audio_manager.h`、`audio_adapter.h`、`audio_render.h`、`audio_capture.h`、`audio_control.h`、`audio_attribute.h`、`audio_scene.h`、`audio_volume.h`、`audio_types.h`、`audio_events.h`；community 实现库 `audio_primary_impl_vendor`（`hdi_service/primary_impl/BUILD.gn` 的 `drivers_peripheral_audio_feature_community` 分支，`hdi_service/primary_impl/src/` 路径）；ALSA 支持 `supportlibs/alsa_adapter/` |
| 关键方法 | `GetAudioManagerFuncs`（`audio_manager.h`，取 `AudioManager*`）；`AudioManager::GetAllAdapters`/`LoadAdapter`/`UnloadAdapter`/`ReleaseAudioManagerObject`；`AudioAdapter::InitAllPorts`/`CreateRender`/`CreateCapture`/`GetPortCapability`/`SetPassthroughMode`/`UpdateAudioRoute`/`SetMicMute`/`SetVoiceVolume`/`SetExtraParams`/`RegExtraParamObserver`/`GetDeviceStatus`；`AudioRender::RenderFrame`/`GetLatency`/`DrainBuffer`/`RegCallback`；`AudioCapture::CaptureFrame`/`GetCapturePosition`；`AudioControl::Start`/`Stop`/`Pause`/`Resume`/`Flush`/`TurnStandbyMode`/`AudioDevDump`/`IsSupportsPauseAndResume` |
| 数据类型 | `AudioManager`/`AudioAdapter`/`AudioRender`/`AudioCapture`/`AudioControl`/`AudioAttribute`/`AudioScene`/`AudioVolume`（C 结构体，函数指针表）；`AudioAdapterDescriptor`/`AudioPort`/`AudioPortPin`/`AudioDeviceDescriptor`/`AudioSampleAttributes`/`AudioPortCapability`/`AudioMmapBufferDescriptor`/`AudioRoute`/`AudioSceneDescriptor`/`AudioExtParamKey`（见 `audio_types.h`）；`AudioEvent`/`AudioEventType`/`AudioDeviceType`（见 `audio_events.h`）；回调 `RenderCallback`/`ParamCallback` |
| 获取方式 | `GetAudioManagerFuncs(void)` 返回 `AudioManager*`（`interfaces/include/audio_manager.h`）；`AudioRender`/`AudioCapture` 经 `AudioAdapter::CreateRender`/`CreateCapture` 取得；`AudioRender.control`/`attr`/`scene`/`volume` 为复合子结构 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 旧 C 函数指针表 API；`RenderFrame` 同步返回本帧写入字节数（`replyBytes`）；`DrainBuffer` 阻塞至排空；`TurnStandbyMode` 返回 0=进待机、正=取消、负=失败；`SetExtraParams` 用 `key=value;` 串（如 `attr-route=x;attr-format=xx;`，见 `audio_internal.h` 的 `ROUTE_SAMPLE`/`FORMAT_SAMPLE`） |
| 典型调用流程 | `GetAudioManagerFuncs` → `GetAllAdapters` → `LoadAdapter` → `InitAllPorts` → `GetPortCapability` → `CreateRender`(desc, attrs) → `attr.SetSampleAttributes` → `control.Start` → `RenderFrame` 循环 → `control.Stop` → `DestroyRender` → `UnloadAdapter` |
| 前置条件 | `drivers_peripheral_audio_feature_community=true`（`audio.gni` 默认 true，`hdi_service/primary_impl/BUILD.gn` 选 `hdi_service/primary_impl/src/` 路径）；若 `drivers_peripheral_audio_feature_hal_notsupport_pathselect=true` 则定义 `AUDIO_HAL_NOTSUPPORT_PATHSELECT`，跳过 pathselect；`drivers_peripheral_audio_feature_alsa_lib=true` 则定义 `ALSA_LIB_MODE` |
| 后置状态 | community 实现复用 `AudioHwAdapter`/`AudioHwRender`/`AudioHwCapture`（`audio_internal.h`）；`AudioHwAdapter.infosLock` 保护流列表；`AudioFrameRenderMode.mutex`+`pthread_cond_t functionCond` 实现阻塞/唤醒；`ErrorLog.errorDump[ERROR_LOG_MAX_NUM]` 环记录错误 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无 `ohos.permission.*`；HAL 直通模式下进程内调用，无 IPC 鉴权 |
| 错误码 | `AUDIO_UHDF_ERR_CODE`（`audio_internal.h`）：`AUDIO_SUCCESS=0`、`AUDIO_ERR_INTERNAL=-1`、`AUDIO_ERR_NOT_SUPPORT=-2`、`AUDIO_ERR_INVALID_PARAM=-3`、`AUDIO_ERR_INVALID_OBJECT=-4`、`AUDIO_ERR_MALLOC_FAIL=-6`、`AUDIO_ERR_NOTREADY=-7001`、`AUDIO_ERR_AI_BUSY=-7002`、`AUDIO_ERR_AO_BUSY=-7003`；`ErrorDumpCode.WRITE_FRAME_ERROR_CODE=-5` |
| 线程与并发 | `AudioHwAdapter.infosLock`（pthread_mutex）；`AudioCtlParam.mutex`+`functionCond`（pthread_cond）；`AudioFrameRenderMode.mutex`/`AudioFrameCaptureMode.mutex`；`callbackProcess` 回调处理在独立路径 |
| 容量与配额 | `MAX_AUDIO_STREAM_NUM=10`；`SUPPORT_ADAPTER_NUM_MAX=8`；`PATHPLAN_COUNT=32`（P7885 为 `32*4`）；`KEY_VALUE_LIST_LEN=128`；`EXTPARAM_LEN=32` |
| 稳定性等级 | 自由演进（遗留面，新需求应走 HDI/VDI）；与 `hdi_service/primary_impl/src/` 实现及 `supportlibs/adm_adapter/`、`supportlibs/alsa_adapter/` 同步 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `supportlibs/adm_adapter/`（`audio_interface_lib_render.h`/`_capture.h`/`_mixer.h`/`_common.h`）、`supportlibs/alsa_adapter/`（`alsa_lib_render.h`/`alsa_lib_capture.h`/`alsa_snd_render.h`/`alsa_snd_capture.h`）、`supportlibs/interfaces/include/`（`audio_if_lib_render.h` 等）；`hal/hdi_passthrough/`、`hal/pathselect/` |
| 下游影响 | 改变硬件通路、流状态、路由（`PathSelect`/`PathPlan`/`PathDeviceSwitch`，`audio_internal.h`）、音量/静音、mmap 缓冲；`RenderCallback` 上送 `AudioCallbackType` |
| 平级关联 | 音频 HDI 服务组（rich 构建替代本组）；音频 VDI 接口组（rich 构建的厂商承载层）；本组是 community 构建的等价面 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/include/audio_manager.h`、`audio_adapter.h`、`audio_render.h`、`audio_capture.h`、`audio_control.h`、`audio_attribute.h`、`audio_scene.h`、`audio_volume.h`、`audio_types.h`、`audio_events.h` |
| 实现入口 | community 实现：`hdi_service/primary_impl/src/audio_manager.c`、`audio_adapter.c`、`audio_render.c`、`audio_capture.c`、`audio_common.c`、`audio_adapter_info_common.c`；私有头：`hdi_service/primary_impl/include/audio_internal.h`、`audio_internal_manager.h`、`audio_common.h`、`audio_adapter_info_common.h`；HAL 适配：`hal/hdi_passthrough/include/audio_internal.h`、`hal/pathselect/include/audio_pathselect.h` |
| IPC接口码/协议 | 直通/进程内调用（无独立 IPC 码）；与底层 ALSA/ADM 库经 `AudioInterfaceLibParaCmdList`（`audio_internal.h`，`AUDIO_DRV_PCM_IOCTL_HW_PARAMS` 等 IOCTL 命令枚举）交互 |
| 测试参考 | `test/unittest/common/manager/audio_manager_common_test.cpp`、`test/unittest/common/render/audio_render_common_test.cpp`、`test/unittest/common/render/audio_render_mmap_test.cpp`、`test/unittest/common/capture/audio_capture_common_test.cpp`、`test/unittest/supportlibs/interface_lib_render/src/audio_adm_if_lib_render_test.cpp`、`test/systemtest/adm/` |

## 配置声明格式（适配器与通路JSON + 特性开关）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `config/audio_adapter.json`、`config/audio_paths.json`、`config/alsa_adapter.json`、`config/alsa_paths.json`；`audio.gni`（`declare_args()`）；`bundle.json`（部件 `drivers_peripheral_audio`）；解析库 `audio_primary_impl_vendor`（community 路径，`audio_adapter_info_common.c` 解析 adapter json）、`audio_path_select`（`hdi_service/pathselect/BUILD.gn`） |
| 关键方法（解析入口） | `PathSelGetConfToJsonObj`/`PathSelAnalysisJson`（`audio_internal.h` 声明，`hdi_service/pathselect/` 实现）；`parse_effect_config.c` 的音效配置解析；`audio.gni` 的 21 个 `declare_args()` 开关 |
| 数据类型 | adapter JSON：`adapterNum`、`adapters[].name`/`portnum`/`port[].dir`(`PORT_OUT`/`PORT_IN`/`PORT_OUT_IN`)/`port[].id`/`port[].name`；path JSON：`PathSelect`/`PathPlan`/`PathDeviceInfo`/`PathDeviceSwitch`（`audio_internal.h`）；`audio.gni`：布尔/字符串开关 |
| 获取方式 | 构建期由 gn 读取 `audio.gni`/`bundle.json`；运行期由 `audio_adapter_info_common.c`/`pathselect` 解析 JSON 落到 `AudioHwAdapter.adapterDescriptor`/`HwInfo.pathSelect` |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | adapter JSON 声明系统支持的适配器及其端口；path JSON 声明各用例（`deep-buffer-render`/`low-latency-render`/`RECORD` 等，见 `audio_internal.h` 的 `USECASE_AUDIO_RENDER_DEEP_BUFFER`/`USECASE_AUDIO_RENDER_LOW_LATENCY`）的通路计划；`audio.gni` 编译期裁剪特性 |
| 典型调用流程 | 构建期：gn import `audio.gni` → 按 `declare_args()` 默认值 + 产品覆盖 → `BUILD.gn` 各 `if` 块选源/defines；运行期：`AudioAdapterInitAllPorts` 读 adapter JSON 填 `AudioPortAndCapability`，`PathSelAnalysisJson` 按 `AudioAdaptType`（RENDER/CAPTURE/CHECKSCENE）填 `PathSelect` |
| 前置条件 | JSON 文件位于 `config/`（ALSA 路径受 `drivers_peripheral_audio_feature_alsa_lib` 与 `drivers_peripheral_audio_vendor_alsa_path` 控制，空则用默认）；特性开关翻转须同步 `bundle.json` 的 `features` 列表 |
| 后置状态 | 解析结果填入 `AudioHwManager.adapterInfos[]`、`HwInfo.pathSelect`；开关 defines 进 `audio_primary_impl_vendor`（`AUDIO_HAL_NOTSUPPORT_PATHSELECT`/`ALSA_LIB_MODE`/`EMULATOR_ENABLED`/`AUDIO_HAL_P7885`/`AUDIO_ADD_STREAMS`/`AUDIO_RECLAIM_MEMORY_ENABLE`/`AUDIO_HDF_LOG`） |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无；配置文件由构建/产品方维护 |
| 错误码 | 解析失败返回 `HDF_FAILURE`/`HDF_ERR_INVALID_PARAM`；JSON 字段缺失按默认/报错处理 |
| 线程与并发 | 配置解析在初始化阶段（单线程）；`g_rwEffectLock` 保护音效库表 |
| 容量与配额 | `config/audio_adapter.json` 声明 5 个适配器（primary/primary1/hdmi/usb/a2dp）；`SUPPORT_ADAPTER_NUM_MAX=8`；`PATHPLAN_COUNT=32` |
| 稳定性等级 | 自由演进；特性开关翻转需 `audio.gni`（`declare_args()` + 对应 `if` 块 `defines`）与 `bundle.json` 的 `features` 列表双向同步 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `audio.gni` 依赖 `build/ohos.gni`（标准）或 `build/lite/config/component/lite_component.gni`（lite）；`bundle.json` 依赖部件管理体系 |
| 下游影响 | 开关决定 `audio_primary_impl_vendor` 走 `hdi_service/primary_impl/src/`（community）还是 `hdi_service/primary_impl/vdi_src/`（rich）；`drivers_peripheral_audio_feature_effect` 决定音效模型是否构建；`drivers_peripheral_audio_feature_hdf_proxy_stub` 关闭后无法 IPC；`hicollie`/`hitrace`/`hisysevent` 开关决定 `audio_dfx` 埋点 |
| 平级关联 | 各 API 组均受配置开关调控；`community` 与 `rich_device` 互斥（同时 true 行为未定义，见 AGENTS.md 项目特定陷阱） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `config/audio_adapter.json`、`config/audio_paths.json`、`config/alsa_adapter.json`、`config/alsa_paths.json`、`audio.gni`、`bundle.json` |
| 实现入口 | 解析：`hdi_service/primary_impl/src/audio_adapter_info_common.c`、`hdi_service/pathselect/`（`PathSelGetConfToJsonObj`/`PathSelAnalysisJson`）、`effect/config/src/parse_effect_config.c`；开关：`audio.gni` 的 `declare_args()` 段与 `BUILD.gn` 的 `if` 块 |
| IPC接口码/协议 | 无（构建期/初始化期配置） |
| 测试参考 | `test/unittest/common/types/audio_types_test.cpp`、`test/fuzztest/audio_config_fuzzer/`（配置模糊测试）、`test/autotest/config/` |
