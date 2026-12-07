# 技术术语知识

audio 模块核心技术框架和机制的知识定义，涵盖价值认知、原理、使用方式和代码关联。

## 动态库加载与 Passthrough 适配机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 不同芯片厂商的音频硬件适配库（render/capture/pathselect）和音效库各不相同，框架代码需在编译期适配所有厂商变体，导致代码膨胀和厂商耦合 |
| 技术目标 | 框架与厂商适配库运行期解耦，厂商可按需替换 .so 库而无需重新编译框架代码 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | 框架定义函数指针类型（`BindServiceRenderPassthrough`/`InterfaceLibModeRenderPassthrough`/`CloseServiceRenderPassthrough`，`audio_internal.h:423-425`），运行时通过 `dlopen` 加载厂商 .so 库，`dlsym` 获取符号地址赋值给全局函数指针变量（`g_bindServiceRender`/`g_interfaceLibModeRender`/`g_closeServiceRender`，`audio_manager.c:32-34`），核心实现通过间接调用这些函数指针访问厂商适配能力。加载后路径用 `realpath` 校验，符号获取后逐个非空校验，失败时回滚已加载句柄 |
| 关键流程 | `AudioInitDynamicLib`（`audio_manager.c:269`）→ `InitCapturePassthroughHandle`（`audio_manager.c:103`）realpath+dlopen+dlsym 三个符号 → `InitRenderPassthroughHandle`（`audio_manager.c:134`）同样加载三个符号 → `InitPathSelectPassthroughHandle`（`audio_manager.c:166`）加载两个符号 + 调用 `g_pathSelGetConfToJsonObj()` 初始化路径配置 |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | 无独立公开 API。内部触发：`AudioManagerGetAllAdapters`（`audio_manager.c:309`）初次调用时触发 `AudioInitDynamicLib`；`AudioPassthroughGetBindServiceRender`（`audio_manager.c:61`）等 getter 返回函数指针二级指针供核心实现间接调用。资源收尾：`AudioDlClose`（`audio_common.c:31`）关闭句柄 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | 全局函数指针变量定义在 `hdi_service/primary_impl/src/audio_manager.c:32-44`；函数指针类型定义在 `hdi_service/primary_impl/include/audio_internal.h:423-434` |
| 核心成员 | `g_ptrCaptureHandle`/`g_ptrRenderHandle`/`g_ptrPathSelHandle`（`audio_manager.c:54-59`）持有 dlopen 句柄；库路径常量 `CAPTURE_PASSTHTOUGH_PATH`/`RENDER_PASSTHTOUGH_PATH`/`PATH_SELECT_PASSTHROUGH_PATH`（`audio_manager.c:47-51`）使用 `HDF_LIBRARY_FULL_PATH` 宏构造 |
| 核心方法 | `InitCapturePassthroughHandle`（`audio_manager.c:103`）；`InitRenderPassthroughHandle`（`audio_manager.c:134`）；`InitPathSelectPassthroughHandle`（`audio_manager.c:166`）；`AudioInitDynamicLib`（`audio_manager.c:269`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | 库路径必须通过 `realpath` 解析成功，路径不存在时返回 `HDF_FAILURE`；`HDF_LIBRARY_FULL_PATH` 宏依赖构建系统配置的库目录 |
| 并发约束 | 全局函数指针变量无锁保护，`AudioInitDynamicLib` 可能被并发调用导致重复 dlopen；推断由上层串行调用 `GetAllAdapters` 保证。句柄 `g_ptrCaptureHandle` 等为静态全局，初次加载后后续调用跳过（`if (g_ptrCaptureHandle == NULL)` 守卫） |
| 安全约束 | 库路径来自编译期常量（不可外部注入），但 `realpath` 校验防止符号链接逃逸；音效库 `LoadLibraryByName`（`effect_model.c:63`）额外校验 `realpath` 结果前缀为 `HDF_LIBRARY_DIR`，防止路径注入 |

## 适配器引用计数机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 同一声卡（如 primary）可能被多个上层调用方（如多媒体播放、通话、铃声）同时加载，简单加载/卸载会导致一个调用方卸载后其它调用方无法使用 |
| 技术目标 | 多调用方共享同一适配器实例，仅当所有调用方卸载后才真正释放硬件资源 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `AudioHwManager.adapterInfos[pos]` 持有 `refCnt`（`audio_internal.h:337`）。`AudioManagerLoadAdapter`（`audio_manager.c:525`）首先 `AudioManagerServiceFindAdapterPos` 查找已加载的适配器，若找到则 `AudioManagerIncreaseAdapterRef`（`audio_manager.c:444`）递增 refCnt 并返回已有指针，不重新创建；若未找到则分配新槽位并设置 `refCnt=1`。`AudioManagerUnloadAdapter`（`audio_manager.c:570`）调用 `AudioManagerServiceRemvAdapter`（`audio_manager.c:483`），当 `refCnt != 0` 时仅 `AudioManagerDecreaseAdapterRef` 递减，refCnt 归零后才真正释放 portCapabilitys、infosLock 和适配器内存 |
| 关键流程 | LoadAdapter → FindAdapterPos（已存在？） → 是：IncreaseAdapterRef（refCnt++，返回已有指针） → 否：GetFreeAdapterPos → SelectAppropriateAdapter → LoadAdapterImpl → AddAdapter（refCnt=1）→ ... → UnloadAdapter → RemvAdapter → refCnt!=0 ? DecreaseAdapterRef : 释放内存 |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `AudioManagerLoadAdapter`（`audio_manager.c:525`）和 `AudioManagerUnloadAdapter`（`audio_manager.c:570`）为公开入口。内部方法：`AudioManagerIncreaseAdapterRef`（`audio_manager.c:444`）、`AudioManagerDecreaseAdapterRef`（`audio_manager.c:462`）、`AudioManagerEnforceClearRef`（`audio_manager.c:477`，添加失败时强制清零） |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct AudioAdapterInfo`（`hdi_service/primary_impl/include/audio_internal.h:334`，含 `adapterName[32]`/`adapterServicePtr`/`refCnt`） |
| 核心成员 | `AudioHwManager.adapterInfos[SUPPORT_ADAPTER_NUM_MAX]`（`audio_internal.h:344`），`SUPPORT_ADAPTER_NUM_MAX=8`（`audio_internal.h:127`） |
| 核心方法 | `AudioManagerServiceGetFreeAdapterPos`（`audio_manager.c:194`）；`AudioManagerServiceFindAdapterPos`（`audio_manager.c:253`）；`AudioManagerServiceAddAdapter`（`audio_manager.c:221`）；`AudioManagerServiceRemvAdapter`（`audio_manager.c:483`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | 适配器槽位上限 8 个（`SUPPORT_ADAPTER_NUM_MAX`），超过则 `GetFreeAdapterPos` 返回 `SUPPORT_ADAPTER_NUM_MAX` 导致加载失败 |
| 并发约束 | `FindAdapterPos` 和 `GetFreeAdapterPos` 无锁保护适配器列表，推断依赖上层串行调用。推断：在多线程并发 LoadAdapter 场景下可能存在竞态，需上层 audio_service 保证串行 |
| 安全约束 | 适配器名长度受 `ADAPTER_NAME_LEN=32`（`audio_internal.h:110`）限制，`strncpy_s` 防止溢出 |

## 路径选择 JSON 配置机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 不同硬件平台的 mixer 控件名（如 "Speaker1 Switch"/"Headphone1 Switch"）各不相同，硬编码开关名导致每新增硬件平台需改代码 |
| 技术目标 | 路径选择配置化，厂商通过 JSON 文件描述声卡设备→mixer 开关映射，框架代码不变 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `AudioPathSelGetConfToJsonObj`（`hal/pathselect/src/audio_pathselect.c:61`）读取 `CJSONFILE_CONFIG_PATH`（`audio_paths.json`），用 `cJSON_Parse` 解析为全局 `cJSON *g_cJsonObj`（`audio_pathselect.c:59`）。`AudioPathSelAnalysisJson`（`audio_pathselect.c`）接收 `AudioHwRenderParam*`/`AudioHwCaptureParam*` 和 `AudioAdaptType`（RENDER_PATH_SELECT/CAPTURE_PATH_SELECT），按声卡服务名（如 `hdf_audio_codec_primary_dev0`）+ 设备名（Speaker/Headphones/MIC/micHs）从 JSON 树中查找开关列表，填充 `PathSelect.pathPlan[]` 和 `PathDeviceInfo.deviceSwitchs[]`（`audio_internal.h:203-228`） |
| 关键流程 | `AudioInitDynamicLib` 调用 `g_pathSelGetConfToJsonObj()` 加载 JSON → `AudioAdapterCreateRenderPre`（`audio_adapter.c:440`）调用 `g_pathSelAnalysisJson(&hwRender->renderParam, RENDER_PATH_SELECT)` 填充路径 → `AudioAdapterBindServiceRender`（`audio_adapter.c:543`）调用 `g_interfaceLibModeRender(devCtlHandle, ..., AUDIODRV_CTL_IOCTL_SCENESELECT_WRITE)` 将开关写入内核 mixer |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | 无独立公开 API。内部触发：`AudioPathSelGetConfToJsonObj`（初次 `AudioInitDynamicLib` 时调用，`g_cJsonObj != NULL` 时跳过）；`AudioPathSelAnalysisJson`（CreateRenderPre/CreateCapturePre 时调用）。特性开关 `drivers_peripheral_audio_feature_hal_notsupport_pathselect`（默认 false）禁用时跳过路径选择 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct PathSelect`（`hdi_service/primary_impl/include/audio_internal.h:223`，含 `useCase[64]`/`PathDeviceInfo deviceInfo`/`useCaseDeviceNum`/`PathPlan pathPlan[32]`）；`struct PathDeviceSwitch`（`audio_internal.h:208`，含 `deviceSwitch[64]`/`value`） |
| 核心成员 | `g_cJsonObj`（`hal/pathselect/src/audio_pathselect.c:59`）；`CJSONFILE_CONFIG_PATH` 指向 `audio_paths.json` |
| 核心方法 | `AudioPathSelGetConfToJsonObj`（`audio_pathselect.c:61`）；`AudioPathSelGetDeviceType`（`audio_pathselect.c:111`）按 pin 映射设备名；`AudioPathSelAnalysisJson`（`audio_pathselect.c`）查表填充路径 |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | `g_cJsonObj` 为全局单例，初次加载后缓存，配置文件变更需重启进程生效；JSON 文件大小无上限校验（`fseek SEEK_END` 获取大小后 `OsalMemCalloc`） |
| 并发约束 | `g_cJsonObj` 无锁保护，`AudioPathSelGetConfToJsonObj` 初次调用与后续 `AudioPathSelAnalysisJson` 读写存在推断竞态；推断由 `AudioInitDynamicLib` 在初次 `GetAllAdapters` 时串行初始化保证 |
| 安全约束 | 特性开关 `drivers_peripheral_audio_feature_hal_notsupport_pathselect` 为 true 时，`AUDIO_HAL_NOTSUPPORT_PATHSELECT` 宏禁用所有路径选择代码，`AudioAdapterCreateRenderPre`/`BindServiceRender` 中 `#ifndef AUDIO_HAL_NOTSUPPORT_PATHSELECT` 跳过 |

## DFX 可观测性机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 音频数据通路的卡死（如 RenderFrame 阻塞）、超时（如 ALSA ioctl 慢）和错误（如硬件异常）在生产环境中难以定位 |
| 技术目标 | 关键音频路径全链路可观测，支持耗时分析、卡死检测和错误事件上报 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | 三层 DFX 能力：(1) HiTrace：`HdfAudioStartTrace`（`audio_dfx.cpp:44`）调用 `StartTrace(HITRACE_TAG_HDF, value)` 标记关键路径开始，`HdfAudioFinishTrace`（`audio_dfx.cpp:54`）调用 `FinishTrace` 标记结束，用于耗时分析；(2) HiCollie：`SetTimer`（`audio_dfx.cpp:61`）调用 `XCollie::SetTimer` 设置 8 秒超时（`HICOLLIE_TIMEOUT=8`），触发 `XCOLLIE_FLAG_LOG | XCOLLIE_FLAG_RECOVERY`，`CancelTimer` 取消；(3) HiSysEvent：`AudioDfxSysEventError`（`audio_dfx.cpp:91`）在 `err != HDF_SUCCESS` 时写 FAULT 事件 `HDF_AUDIO_ERROR_EVENT`，超时 30ms 阈值时记录 `OVER_TIME`，超 300ms（30*10）时上报 HiSysEvent |
| 关键流程 | 关键操作前 `AudioDfxSysEventGetTimeStamp` 获取开始时间 → `HdfAudioStartTrace` 打点 → 执行操作 → `HdfAudioFinishTrace` 结束打点 → `AudioDfxSysEventError(desc, startTime, timeThreshold, err)` 检查耗时和错误，超阈值上报 → `SetTimer`/`CancelTimer` 包裹可能卡死的操作 |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `HdfAudioStartTrace(const char* value, int valueLen)` / `HdfAudioFinishTrace()` / `SetTimer(const char* name)` / `CancelTimer(int32_t id)` / `AudioDfxSysEventGetTimeStamp()` / `AudioDfxSysEventError(const char* desc, struct timeval startTime, int timeThreshold, int err)`（`audio_dfx/include/audio_dfx.h:37-42`）。调用前提：对应编译宏 `AUDIO_HITRACE_ENABLE`/`AUDIO_HICOLLIE_ENABLE`/`AUDIO_HISYSEVENT_ENABLE` 已定义。无资源收尾需求 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | 无核心类，DFX 为函数式 API。`Counter` 类（`audio_dfx.cpp:116`）在 `AUDIO_RECLAIM_MEMORY_ENABLE` 下管理内存回收引用计数 |
| 核心成员 | `HICOLLIE_TIMEOUT=8`（`audio_dfx.cpp:34`）；`TIME_THRESHOLD=30`（`audio_dfx.h:29`）；`MANAGE_TIMETHRESHOLD=200`（`audio_dfx.h:31`） |
| 核心方法 | `HdfAudioStartTrace`（`audio_dfx/src/audio_dfx.cpp:44`）；`SetTimer`（`audio_dfx.cpp:61`）；`CancelTimer`（`audio_dfx.cpp:73`）；`AudioDfxSysEventError`（`audio_dfx.cpp:91`）；`AudioDfxSysEventGetTimeStamp`（`audio_dfx.cpp:84`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | HiTrace/HiCollie/HiSysEvent 三能力各自独立编译开关，community 构建中可能被裁剪。HiCollie 超时固定 8 秒不可配置。HiSysEvent 上报仅在 `err != HDF_SUCCESS` 且耗时超 300ms 时触发 |
| 并发约束 | `AUDIO_RECLAIM_MEMORY_ENABLE` 下的 `Counter` 和 `g_timerId` 用 `std::mutex g_mtx`（`audio_dfx.cpp:148`）保护；`SetTimer`/`CancelTimer` 内部由 `XCollie` 线程安全保证 |
| 安全约束 | `AudioDfxSysEventError` 的 `desc` 参数写入 HiSysEvent，不应包含敏感信息（如密钥）；HiTrace 的 `value` 参数标记打点名称，应为操作描述而非数据内容 |

## 音效库动态加载机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 不同厂商提供不同音效算法库（如均衡器、环绕声），框架需在运行期按需加载/卸载多个音效库，且同一库可能被多个音效控制器共享 |
| 技术目标 | 音效库按需动态加载，支持引用计数共享，配置驱动的库发现 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `ModelInit`（`effect/model/src/effect_model.c:502`）优先从 `HDF_CHIP_PROD_CONFIG_DIR/audio_effect.json`（产品配置），回退 `HDF_CONFIG_DIR/audio_effect.json`（平台配置）解析音效配置到全局 `g_cfgDescs`（`ConfigDescriptor`，含 effectNum 和 effectCfgDescs[]）。`LoadEffectLibrary`（`effect_model.c:140`）遍历 `g_libInfos[10]` 查找已加载同名库，找到则 `effectCnt++` 共享返回；未找到则 `LoadLibraryByName`（`effect_model.c:63`）dlopen 加载 + dlsym 获取 `GetEffectoyFactoryLib` 符号 + 调用获取 `EffectFactory` 指针。`EffectModelCreateEffectController`（`effect_model.c:393`）先 `IsSupplyEffect` 校验库名在配置中存在，再 `LoadEffectLibrary` 加载，最后 `lib->CreateController(lib, infoVdi, &ctrlOps)` 创建控制器。`DeleteEffectLibrary`（`effect_model.c:186`）当 `effectCnt > 1` 时仅递减，为 1 时 `dlclose` + 释放 |
| 关键流程 | ModelInit 解析 JSON → CreateEffectController → IsSupplyEffect 校验 → LoadEffectLibrary（查缓存/dlopen）→ EffectFactory.CreateController → CreateEffectController 包装为 ControllerManager → ... → DestroyEffectController → lib.DestroyController → DeleteEffectLibrary（effectCnt--/dlclose） |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `EffectModelImplGetInstance`（`effect_model.c:529`）创建实例；`EffectModelCreateEffectController(self, info, controller, controllerId)`（`effect_model.c:393`）创建控制器；`EffectModelDestroyEffectController(self, controllerId)`（`effect_model.c:451`）销毁；`EffectModelGetAllEffectDescriptors`（`effect_model.c:249`）查询描述符。调用前提：`drivers_peripheral_audio_feature_effect` 为 true。资源收尾：`EffectModelImplRelease`（`effect_model.c:547`）释放 g_cfgDescs 和服务实例 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct AudioEffectLibInfo`（`effect/model/src/effect_model.c:33`，含 `libName`/`libHandle`/`libEffect`/`ctrlMgr`/`effectCnt`）；`struct EffectFactory`（`interfaces/effect/v1_0/effect_factory.h:43`，含 `version`/`effectLibName`/`supplier`/`CreateController`/`DestroyController`/`GetDescriptor`）；`struct ControllerManager`（`effect/model/include/effect_host_common.h:54`） |
| 核心成员 | `g_libInfos[AUDIO_EFFECT_NUM_MAX]`（`effect_model.c:40`），`AUDIO_EFFECT_NUM_MAX=10`（`effect_model.c:30`）；`g_cfgDescs`（`effect_model.c:32`）；`g_rwEffectLock`（`effect_model.c:31`） |
| 核心方法 | `LoadLibraryByName`（`effect_model.c:63`）；`LoadEffectLibrary`（`effect_model.c:140`）；`DeleteEffectLibrary`（`effect_model.c:186`）；`AddEffectLibInfo`（`effect_model.c:113`）；`GetEffectLibInfoByName`（`effect_model.c:42`）；`CreateEffectController`（`effect_model.c:351`，内部包装方法） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | 音效库上限 10 个（`AUDIO_EFFECT_NUM_MAX`）；库路径必须为 `/vendor/lib64/<libName>.z.so`（64 位）或 `/vendor/lib/<libName>.z.so`（32 位），`realpath` 后必须以 `HDF_LIBRARY_DIR` 开头（`effect_model.c:86`）；库必须导出 `GetEffectoyFactoryLib` 符号返回 `EffectFactory*` |
| 并发约束 | 所有 `g_libInfos`/`g_cfgDescs` 读写必须在 `pthread_rwlock_wrlock(&g_rwEffectLock)` 写锁内（如 `effect_model.c:263`/`404`/`457`），写锁互斥所有读写操作；`EffectControlEffectProcess` 等控制器方法在锁外执行 |
| 安全约束 | 库路径前缀校验（`HDF_LIBRARY_DIR`）防止路径注入；`IsSupplyEffect`（`effect_model.c:216`）校验请求的库名在配置文件中注册，防止加载未授权库 |

## 内核声卡通信机制（ADM Dispatch）

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 核心实现层需向内核音频驱动发送 PCM 数据和控制命令（如设置音量、切换场景、启停流），但内核接口为 ioctl，直接在框架代码中构造参数会导致耦合 |
| 技术目标 | 通过 ADM 适配层封装内核 ioctl 通信，框架通过函数指针间接调用，实现参数序列化与通信解耦 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `supportlibs/adm_adapter/` 提供 ADM 适配。`AudioBindService`（`audio_interface_lib_render.c`）通过 `HdfIoServiceBind` 绑定内核声卡服务（如 `hdf_audio_codec_primary_dev0`），返回 `DevHandle`。核心实现通过 `g_interfaceLibModeRender`（`InterfaceLibModeRenderPassthrough`，`audio_internal.h:424`）调用 `AudioInterfaceLibModeRender`（`audio_interface_lib_render.c`），该函数按 cmdId（`AudioInterfaceLibParaCmdList` 枚举，`audio_internal.h:393`）分派：构造 `HdfSBuf` 序列化参数（如 `SetHwParams` 填充 `AudioPcmHwParams`，`AudioCtlRenderSetVolumeSBuf` 填充 `AudioCtlElemValue`），调用 `AudioServiceDispatch(handle->object, cmdId, sBuf, reply)` 发送到内核，解析 reply 获取返回值 |
| 关键流程 | CreateRender → AudioRenderBindService → BindServiceRender（`audio_adapter.c:616`）调用 `g_bindServiceRender(RENDER_CMD)` 绑定数据句柄 + `g_bindServiceRender(CTRL_CMD)` 绑定控制句柄 → AudioAdapterBindServiceRender（`audio_adapter.c:543`）依次 dispatch：RENDER_OPEN → SCENESELECT_WRITE → HW_PARAMS → VOL_THRESHOLD_READ → PREPARE → ... → RenderFrame 调用 AUDIO_DRV_PCM_IOCTL_WRITE → Stop 调用 AUDIO_DRV_PCM_IOCTRL_STOP → Destroy 调用 RENDER_CLOSE |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | 无独立公开 API。内部触发：核心实现通过 `AudioPassthroughGetInterfaceLibModeRender()`（`audio_manager.c:66`）获取函数指针二级指针，间接调用 `(*pInterfaceLibModeRender)(devDataHandle, renderParam, cmdId)`。cmdId 取值见 `AudioInterfaceLibParaCmdList`（`audio_internal.h:393`），如 `AUDIO_DRV_PCM_IOCTL_HW_PARAMS`/`AUDIO_DRV_PCM_IOCTL_WRITE`/`AUDIO_DRV_PCM_IOCTRL_RENDER_OPEN`/`AUDIO_DRV_PCM_IOCTRL_RENDER_CLOSE` |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `struct AudioPcmHwParams`（`supportlibs/adm_adapter/include/audio_interface_lib_common.h`，PCM 硬件参数）；`struct AudioCtlElemValue`（同文件，控制元素值）；`struct DevHandle`（`audio_internal.h:137`，含 `void *object`） |
| 核心成员 | `g_hwParams`（`audio_interface_lib_render.c:32`，全局 PCM 参数缓存）；`g_hwParamsLock`（`audio_interface_lib_render.c:33`，保护 g_hwParams） |
| 核心方法 | `SetHwParams`（`supportlibs/adm_adapter/src/audio_interface_lib_render.c:35`）序列化 PCM 参数；`AudioCtlRenderSetVolume`（`audio_interface_lib_render.c:89`）设置音量；`AudioCtlRenderGetVolume`（`audio_interface_lib_render.c:121`）获取音量；`AudioServiceDispatch`（HDF 框架 API）发送 ioctl |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | 内核声卡服务名由 `AudioMakeCardServiceName`（`audio_adapter.c:256`）按适配器名+portId 构造（如 `hdf_audio_codec_primary_dev0`），必须与内核注册的 HCS 设备名一致；`HdfSBuf` 有默认大小限制，大数据需 `AudioAllocHdfSBuf` 分配 |
| 并发约束 | `g_hwParams` 为全局变量，`g_hwParamsLock` 互斥锁保护（`audio_interface_lib_render.c:33`），多流并发时可能成为瓶颈；每个流的 `devDataHandle`/`devCtlHandle` 为独立句柄，无共享冲突 |
| 安全约束 | `AudioServiceDispatch` 的 cmdId 来自框架内部枚举，不接受外部输入；`AudioCtlElemValue.id.itemName`（如 "Main Playback Volume"）为硬编码控件名，与内核 mixer 契约绑定 |
