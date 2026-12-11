# 业务实体知识

audio 模块核心业务实体的完整知识定义，涵盖静态概念、动态运行、规则约束与代码映射。

## 音频管理器（AudioHwManager）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 音频管理器（AudioHwManager） |
| 实体定义 | 音频驱动的顶层管理实体，负责声卡适配器的发现、加载、卸载与引用计数管理，是上层访问音频能力的入口 |
| 核心特征 | 持有 `IAudioManager interface`（对外函数指针表）、`OnRemoteRequest` 回调、`AudioAdapterInfo adapterInfos[8]`（适配器槽位数组）；单例实体，进程内唯一 |
| 类型/分类 | 无子类型，但通过 `AudioManagerCreateIfInstance` 创建 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `HdfAudioManagerDriverBind`（`audio_manager_driver.c:84`）创建 → `AudioManagerImplGetInstance`（`audio_manager_service.c:88`）dlopen `libaudio_primary_impl_vendor.so` → `AudioManagerCreateIfInstance`（`audio_manager.c:606`）分配 `AudioHwManager` → `AudioManagerLoadAdapter` 加载适配器 → `AudioManagerUnloadAdapter` 卸载 → `ReleaseAudioManagerObject` 释放 |
| 状态流转 | 创建（adapterInfos 全空）→ 加载适配器（填充槽位，refCnt=1）→ 增加引用（refCnt++）→ 减少引用（refCnt--）→ refCnt=0 释放适配器 → `ReleaseAudioManagerObject` 释放管理器 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | 适配器槽位上限 `SUPPORT_ADAPTER_NUM_MAX=8`（`audio_internal.h:127`）；同名适配器不可重复加载（`AudioManagerServiceGetFreeAdapterPos` 检查 `adapterName` 已存在则返回 `SUPPORT_ADAPTER_NUM_MAX`）；加载前必须 `AudioAdapterExist` 校验适配器名在配置描述符列表中 |
| 并发约束 | 适配器列表访问无管理器级锁，依赖 `g_adapterInfoLock`（`audio_adapter_info_common.c:44`）保护配置描述符读取；槽位查找 `AudioManagerServiceFindAdapterPos`/`AudioManagerServiceGetFreeAdapterPos` 无锁，推断需上层串行调用 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `HdfAudioManagerHost`（`audio_manager_driver.c:28`）持有 `IAudioManager *service` 和 `HdfRemoteService **stubObject`；`StubCollectorGetOrNewObject` 注册 stub |
| 下游影响 | 管理 `AudioHwAdapter` 实体的生命周期；`AudioAdapterGetConfigDescs` 提供配置描述符供 `LoadAdapter` 匹配 |
| 平级关联 | 通过 dlopen 加载的三个适配库（render/capture/pathselect）共享 `g_bindServiceRender`/`g_bindServiceCapture`/`g_pathSelGetConfToJsonObj` 全局函数指针 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct AudioHwManager`（`hdi_service/primary_impl/include/audio_internal.h:340`）；`struct AudioAdapterInfo`（`audio_internal.h:334`，含 `adapterName`/`adapterServicePtr`/`refCnt`） |
| 核心方法 | `AudioManagerCreateIfInstance`（`hdi_service/primary_impl/src/audio_manager.c:606`）创建；`AudioManagerLoadAdapter`（`audio_manager.c:525`）加载适配器；`AudioManagerUnloadAdapter`（`audio_manager.c:570`）卸载适配器；`AudioManagerGetAllAdapters`（`audio_manager.c:309`）查询适配器列表；`AudioManagerIncreaseAdapterRef`（`audio_manager.c:444`）/`AudioManagerDecreaseAdapterRef`（`audio_manager.c:462`）引用计数 |

## 音频适配器（AudioHwAdapter）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 音频适配器（AudioHwAdapter） |
| 实体定义 | 一张声卡的驱动抽象实体，管理该声卡的端口能力集和所有 Render/Capture 流实例 |
| 核心特征 | 持有 `IAudioAdapter common`（对外函数指针表）、`AudioAdapterDescriptor adapterDescriptor`（名称/端口列表）、`AudioPortAndCapability *portCapabilitys`（端口能力集）、`pthread_mutex_t infosLock`（流列表锁）、`AudioRenderAndCaptureInfo infos`（流实例数组） |
| 类型/分类 | `AUDIO_ADAPTER_PRIMARY`(0)/`AUDIO_ADAPTER_PRIMARY_EXT`(1)/`AUDIO_ADAPTER_HDMI`(2)/`AUDIO_ADAPTER_USB`(3)/`AUDIO_ADAPTER_A2DP`(4)（`audio_adapter_info_common.h:38`）；由 `MatchAdapterType`（`audio_adapter_info_common.c:129`）按名称前缀和 portId 范围匹配 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `AudioManagerLoadAdapter` → `SelectAppropriateAdapter`（`audio_manager.c:404`）按类型分派 → `LoadAdapterImpl`（`audio_manager.c:332`）分配 `AudioHwAdapter` 并初始化函数指针表 → `AudioAdapterInitAllPorts`（`audio_adapter.c:377`）初始化端口能力 → `AudioAdapterCreateRender`/`CreateCapture` 创建流 → `AudioAdapterDestroyRender`/`DestroyCapture` 销毁流 → `AudioManagerServiceRemvAdapter` 销毁适配器 |
| 状态流转 | 创建（portCapabilitys=NULL）→ InitAllPorts（portCapabilitys 填充）→ 创建流（infos.renderServicePtr[id] 填充）→ 销毁流（置 NULL）→ refCnt=0 释放（销毁 portCapabilitys、infosLock、适配器内存） |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | 每个适配器最多 `MAX_AUDIO_STREAM_NUM=10` 个 Render 和 10 个 Capture（`audio_internal.h:62`）；`GetAvailableRenderID`（`audio_adapter.c:643`）优先使用 `renderCnt` 递增 ID，满后扫描空槽位；端口能力集初始化仅执行一次（`portCapabilitys != NULL` 时直接返回 `AUDIO_SUCCESS`） |
| 并发约束 | 流列表 `infos` 的增删（CreateRender/DestroyRender/CreateCapture/DestroyCapture）必须在 `pthread_mutex_lock(&hwAdapter->infosLock)` 内操作（`audio_adapter.c:702`/`730`/`1265`/`1290`） |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | 被 `AudioHwManager.adapterInfos[pos].adapterServicePtr` 持有；refCnt 归零后由 `AudioManagerServiceRemvAdapter` 释放 |
| 下游影响 | 管理 `AudioHwRender`/`AudioHwCapture` 流实例；通过 `portCapabilitys` 提供端口能力查询 |
| 平级关联 | `AudioAdapterUpdateAudioRoute`（`audio_adapter.c:791`）和 `AudioAdapterSetVoiceVolume`（`audio_adapter.c:854`）通过 `renderId_` 全局变量关联当前活动 Render 流 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct AudioHwAdapter`（`hdi_service/primary_impl/include/audio_internal.h:324`）；`struct AudioRenderAndCaptureInfo`（`audio_internal.h:317`，含 `renderServicePtr[10]`/`renderCnt`/`captureServicePtr[10]`/`captureCnt`）；`struct AudioPortAndCapability`（`audio_internal.h:141`） |
| 核心方法 | `AudioAdapterInitAllPorts`（`hdi_service/primary_impl/src/audio_adapter.c:377`）；`AudioAdapterCreateRender`（`audio_adapter.c:667`）；`AudioAdapterDestroyRender`（`audio_adapter.c:720`）；`AudioAdapterCreateCapture`（`audio_adapter.c:1232`）；`AudioAdapterDestroyCapture`（`audio_adapter.c:1281`）；`AudioAdapterGetPortCapability`（`audio_internal.h:474` 声明） |

## 音频渲染流（AudioHwRender）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 音频渲染流（AudioHwRender） |
| 实体定义 | 一条音频播放数据通路的实体，封装渲染参数、内核设备句柄和帧缓冲，承载 PCM 数据下行 |
| 核心特征 | 持有 `IAudioRender common`（对外函数指针表）、`AudioHwRenderParam renderParam`（渲染参数，含 `AudioCtlParam ctlParam`/`HwInfo hwInfo`/`AudioFrameRenderMode frameRenderMode`）、`DevHandle *devDataHandle`（数据设备句柄）、`DevHandle *devCtlHandle`（控制设备句柄）、`ErrorLog errorLog`（错误日志） |
| 类型/分类 | 按 usecase 分 `deep-buffer-render`（`audio_internal.h:112`）和 `low-latency-render`（`audio_internal.h:113`），由 `HwInfo.pathroute`（`audio_internal.h:239`）的 `PathRoute` 枚举区分 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `AudioAdapterCreateRender`（`audio_adapter.c:667`）分配 → `AudioAdapterCreateRenderPre`（`audio_adapter.c:440`）初始化函数指针表+参数+路径选择 → `AudioRenderBindService`（`audio_adapter.c:616`）绑定内核数据/控制句柄 → `AudioAdapterBindServiceRender`（`audio_adapter.c:543`）执行 RENDER_OPEN/SCENESELECT/HW_PARAMS/VOL_THRESHOLD_READ/PREPARE 序列 → `AudioRenderStart`（`audio_render.c:80`）启动 → `AudioRenderRenderFrame` 周期写帧 → `AudioRenderStop` 停止 → `AudioAdapterDestroyRender` 销毁 |
| 状态流转 | 创建（buffer=NULL）→ Start（分配 buffer，`AUDIO_ERR_AO_BUSY` 若已启动）→ 写帧（frames 计数累加）→ Stop（释放 buffer）→ Destroy（RENDER_CLOSE + 释放 buffer/mutex/errorLog） |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | 默认采样率 `DEFAULT_RENDER_SAMPLING_RATE=48000`（`audio_adapter.c:31`）；deep buffer 周期大小 `DEEP_BUFFER_RENDER_PERIOD_SIZE=4096`，周期数 `DEEP_BUFFER_RENDER_PERIOD_COUNT=8`（`audio_adapter.c:32-33`）；增益上限 `GAIN_MAX=50.0`（`audio_adapter.c:30`）；`RenderFrame` 时 `requestBytes` 不能为 0 |
| 并发约束 | 帧操作（Start/Stop/RenderFrame/DrainBuffer）必须在 `pthread_mutex_lock(&hwRender->renderParam.frameRenderMode.mutex)` 内执行；控制参数操作在 `renderParam.renderMode.ctlParam.mutex` 内执行 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | 被 `AudioHwAdapter.infos.renderServicePtr[renderId]` 持有；通过 `StubCollectorGetOrNewObject(IAUDIORENDER_INTERFACE_DESC)` 注册为 stub |
| 下游影响 | 通过 `g_interfaceLibModeRender`（`InterfaceLibModeRenderPassthrough`，`audio_manager.c:33`）函数指针调用 ADM 适配库，经 `AudioServiceDispatch` 向内核发送 ioctl 命令 |
| 平级关联 | `AudioAdapterSetVoiceVolume`/`AudidoAdapterSetMicMute`/`AudioAdapterUpdateAudioRoute` 通过全局 `renderId_`（`audio_adapter.c:40`）查找当前活动 Render 流 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct AudioHwRender`（`hdi_service/primary_impl/include/audio_internal.h:267`）；`struct AudioHwRenderParam`（`audio_internal.h:248`）；`struct AudioFrameRenderMode`（`audio_internal.h:147`） |
| 核心方法 | `AudioHwRenderInit`（`hdi_service/primary_impl/src/audio_adapter.c:42`）初始化函数指针表；`InitHwRenderParam`（`audio_adapter.c:291`）初始化参数；`AudioRenderStart`（`audio_render.c:80`）；`AudioRenderRenderFrame`（`audio_render.c`）；`AudioRenderStop`（`audio_render.c`）；`AudioReleaseRenderHandle`（`audio_adapter.c:419`）释放设备句柄 |

## 音频录音流（AudioHwCapture）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 音频录音流（AudioHwCapture） |
| 实体定义 | 一条音频录音数据通路的实体，封装录音参数、内核设备句柄和帧缓冲，承载 PCM 数据上行 |
| 核心特征 | 持有 `IAudioCapture common`（对外函数指针表）、`AudioHwCaptureParam captureParam`（含 `AudioHwCaptureMode captureMode`/`AudioFrameCaptureMode frameCaptureMode`）、`DevHandle *devDataHandle`/`*devCtlHandle`、`ErrorLog errorLog` |
| 类型/分类 | 无子类型，按 `AudioCategory` 区分媒体/通信/铃声/通话场景 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `AudioAdapterCreateCapture`（`audio_adapter.c:1232`）分配 → `AudioAdapterCreateCapturePre`（`audio_adapter.c:1058`）初始化+路径选择 → `AudioCaptureBindService`（`audio_adapter.c:1183`）绑定句柄 → `AudioAdapterInterfaceLibModeCapture`（`audio_adapter.c:1132`）执行 CAPTURE_OPEN/SCENESELECT_CAPTURE/HW_PARAMS/VOL_THRESHOLD_CAPTURE/PREPARE_CAPTURE 序列 → `AudioCaptureStart` 启动 → `AudioCaptureCaptureFrame` 周期读帧 → `AudioCaptureStop` 停止 → `AudioAdapterDestroyCapture` 销毁 |
| 状态流转 | 创建（buffer=NULL）→ Start（分配 buffer）→ 读帧（frames 计数累加）→ Stop（释放 buffer）→ Destroy（CAPTURE_CLOSE + 释放资源） |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | pins 必须为 `PIN_IN_MIC`/`PIN_IN_HS_MIC`/`PIN_IN_LINEIN`（`audio_adapter.c:106` 非 EMULATOR）；`CheckParaAttr` 校验 `audioCategory` 在 `AUDIO_IN_MEDIA`~`AUDIO_MMAP_NOIRQ` 范围内（`audio_adapter.c:149`） |
| 并发约束 | 帧操作在 `pthread_mutex_lock(&hwCapture->captureParam.frameCaptureMode.mutex)` 内执行 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | 被 `AudioHwAdapter.infos.captureServicePtr[captureId]` 持有；通过 `StubCollectorGetOrNewObject(IAUDIOCAPTURE_INTERFACE_DESC)` 注册 |
| 下游影响 | 通过 `g_interfaceLibModeCapture`（`InterfaceLibModeCapturePassthrough`，`audio_manager.c:37`）调用 ADM 适配库，经 `AudioServiceDispatch` 向内核发送 `AUDIO_DRV_PCM_IOCTL_READ` |
| 平级关联 | 与 Render 流共享同一适配器的 `infosLock` |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct AudioHwCapture`（`hdi_service/primary_impl/include/audio_internal.h:307`）；`struct AudioHwCaptureParam`（`audio_internal.h:302`）；`struct AudioFrameCaptureMode`（`audio_internal.h:283`） |
| 核心方法 | `AudioHwCaptureInit`（`hdi_service/primary_impl/src/audio_adapter.c:954`）；`InitHwCaptureParam`（`audio_adapter.c:990`）；`AudioAdapterCreateCapture`（`audio_adapter.c:1232`）；`AudioAdapterDestroyCapture`（`audio_adapter.c:1281`）；`AudioReleaseCaptureHandle`（`audio_adapter.c:1036`） |

## 音效模型（EffectModelService）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | 音效模型（EffectModelService） |
| 实体定义 | 音效管理实体，负责音效库的动态加载/卸载、音效控制器的创建/销毁、音效描述符查询 |
| 核心特征 | 持有 `IEffectModel interface`（对外函数指针表）；通过全局数组 `g_libInfos[10]`（`effect_model.c:40`）管理音效库信息；通过 `g_cfgDescs`（`effect_model.c:32`）持有 `audio_effect.json` 配置描述符 |
| 类型/分类 | 无子类型，受 `drivers_peripheral_audio_feature_effect` 特性开关控制 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `HdfEffectModelDriverBind`（`effect/host/audio_effect_driver.c:68`）→ `IEffectModelGet` → `EffectModelImplGetInstance`（`effect_model.c:529`）分配 + `ModelInit` 解析配置 → `EffectModelCreateEffectController`（`effect_model.c:393`）加载库 + 创建控制器 → `EffectModelDestroyEffectController`（`effect_model.c:451`）销毁控制器 + 卸载库 → `EffectModelImplRelease` 释放 |
| 状态流转 | 创建（g_libInfos 全空，g_cfgDescs=NULL）→ ModelInit（解析 audio_effect.json 填充 g_cfgDescs）→ 加载库（g_libInfos[i] 填充，effectCnt=1）→ 重复加载（effectCnt++）→ 销毁控制器（effectCnt--）→ effectCnt=1 时 dlclose + 释放 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | 音效库上限 `AUDIO_EFFECT_NUM_MAX=10`（`effect_model.c:30`）；库路径必须为 `/vendor/lib64/<libName>.z.so` 或 `/vendor/lib/<libName>.z.so`（`effect_model.c:74-76`），且 `realpath` 后前缀为 `HDF_LIBRARY_DIR`；加载前 `IsSupplyEffect`（`effect_model.c:216`）校验库名在 `g_cfgDescs` 配置中存在 |
| 并发约束 | 所有 g_libInfos/g_cfgDescs 操作必须在 `pthread_rwlock_wrlock(&g_rwEffectLock)`（`effect_model.c:31`）写锁内执行 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | 被 `HdfEffectModelHost`（`effect/host/audio_effect_driver.c:26`）持有 `IEffectModel *service`；通过 `StubCollectorGetOrNewObject(IEFFECTMODEL_INTERFACE_DESC)` 注册 |
| 下游影响 | 通过 `EffectFactory->CreateController`/`DestroyController`（`effect_factory.h:62`/`76`）调用厂商音效库创建/销毁 `IEffectControlVdi`；管理 `ControllerManager`（`effect_host_common.h:54`）实体 |
| 平级关联 | `g_cfgDescs` 配置来源：优先 `HDF_CHIP_PROD_CONFIG_DIR/audio_effect.json`，回退 `HDF_CONFIG_DIR/audio_effect.json`（`effect_model.c:27-28`） |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct EffectModelService`（`effect/model/include/effect_host_common.h:50`）；`struct AudioEffectLibInfo`（`effect/model/src/effect_model.c:33`，含 `libName`/`libHandle`/`libEffect`/`ctrlMgr`/`effectCnt`）；`struct ControllerManager`（`effect_host_common.h:54`，含 `IEffectControl ctrlImpls`/`IEffectControlVdi *ctrlOps`/`libName`） |
| 核心方法 | `EffectModelImplGetInstance`（`effect/model/src/effect_model.c:529`）；`ModelInit`（`effect_model.c:502`）；`EffectModelCreateEffectController`（`effect_model.c:393`）；`EffectModelDestroyEffectController`（`effect_model.c:451`）；`LoadEffectLibrary`（`effect_model.c:140`）；`DeleteEffectLibrary`（`effect_model.c:186`） |
