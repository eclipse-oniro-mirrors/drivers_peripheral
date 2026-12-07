# 编码铁律

## 动态库加载安全
- **禁止**直接 `dlopen` 未经验证的路径，采用 `realpath` 校验后再加载。`InitCapturePassthroughHandle`（`hdi_service/primary_impl/src/audio_manager.c:103`）和 `InitRenderPassthroughHandle`（`audio_manager.c:134`）均先 `realpath(path, pathBuf)` 后 `dlopen`；`LoadLibraryByName`（`effect/model/src/effect_model.c:63`）额外校验 `strncmp(HDF_LIBRARY_DIR, pathBuf, strlen(HDF_LIBRARY_DIR))` 确认路径前缀合法。技术原因：防止路径注入攻击导致加载恶意库。

## 动态库符号检查
- **禁止** `dlsym` 后不检查返回值即调用，采用获取后逐符号非空校验，失败时回滚已加载句柄。`InitCapturePassthroughHandle`（`audio_manager.c:119-129`）校验 `g_bindServiceCapture`/`g_interfaceLibModeCapture`/`g_closeServiceCapture` 三个符号，任一为 NULL 则 `AudioDlClose(&g_ptrCaptureHandle)` 回滚。技术原因：部分加载的库调用空指针会导致进程崩溃。

## 并发模型
- **禁止**在无锁状态下访问共享的适配器列表和流列表，采用 `pthread_mutex_t` 保护。`AudioAdapterInfo` 列表用 `g_adapterInfoLock`（`audio_adapter_info_common.c:44`）保护；`AudioHwAdapter.infos` 流列表用 `infosLock`（`audio_internal.h:330`）保护，`AudioAdapterCreateRender`（`audio_adapter.c:702`）在 `pthread_mutex_lock(&hwAdapter->infosLock)` 内分配 `renderId`；音效库列表 `g_libInfos` 用 `pthread_rwlock_t g_rwEffectLock`（`effect_model.c:31`）读写锁保护。技术原因：上层可多线程并发调用 LoadAdapter/CreateRender，无锁会导致数组越界或重复分配。

## 错误处理与资源释放
- **禁止**在创建失败路径上泄漏已分配资源，采用逐级回滚释放。`AudioAdapterCreateRender`（`audio_adapter.c:667`）在 `AudioAdapterCreateRenderPre` 失败时释放 `hwRender`，在 `AudioRenderBindService` 失败时调用 `AudioReleaseRenderHandle` 再释放；`AudioAdapterDestroyRender`（`audio_adapter.c:720`）在销毁时先 `Stop` 再 `RENDER_CLOSE`，再释放 `buffer`/`mutex`/`errorLog`。技术原因：音频流对象持有内核设备句柄和多个互斥锁，泄漏会导致声卡占用和文件描述符耗尽。

## 参数校验
- **禁止**跳过 `AudioDeviceDescriptor` 和 `AudioSampleAttributes` 的校验直接创建流，采用 `CheckParaDesc` + `CheckParaAttr` + `AttrFormatToBit` 三步校验。`InitHwRenderParam`（`audio_adapter.c:291`）依次校验 pins 合法性（`CheckParaDesc`，区分 Render/Capture 允许的 pin 集合）、采样属性（`CheckParaAttr` 校验 audioCategory 范围和 format 枚举）、格式位宽转换。技术原因：非法 pins 会导致 ALSA 数据通路静默回退默认路由泄漏流（`audio_adapter.c:113` 注释），非法采样率会导致内核驱动不可预期的行为。

## 采样率白名单
- **禁止**接受白名单外的采样率，采用 `CheckAttrSamplingRate`（`hdi_service/primary_impl/src/audio_common.c:66`）枚举校验。允许值：8000、11025、12000、16000、22050、24000、32000、44100、48000、64000、96000（`audio_internal.h:91` `AUDIO_SAMPLE_RATE` 枚举）。技术原因：内核声卡驱动仅支持标准采样率，非标值会导致 `AUDIO_DRV_PCM_IOCTL_HW_PARAMS` 失败。

## DFX 覆盖
- **禁止**在新增音频路径时不添加 DFX 埋点，采用 HiTrace 打点 + HiCollie 定时器 + HiSysEvent 错误上报。`HdfAudioStartTrace`/`HdfAudioFinishTrace`（`audio_dfx/src/audio_dfx.cpp:44`）标记关键路径；`SetTimer`（`audio_dfx.cpp:61`）设置 8 秒超时看门狗；`AudioDfxSysEventError`（`audio_dfx.cpp:91`）超 30ms 阈值上报 FAULT 事件。技术原因：音频卡死和超时问题需要 DFX 链路定位，无埋点会导致问题不可观测（AGENTS.md 禁止事项）。

## 特性开关同步
- **禁止**修改 `audio.gni` 中 `declare_args()` 默认值而不同步 `bundle.json` 的 `features` 列表，采用两处同步更新。`audio.gni:9` 定义 21 个开关，`bundle.json:15` 的 `features` 数组需一一对应。技术原因：`bundle.json` features 是构建系统组件元数据来源，不同步会导致构建宏与组件声明不一致（AGENTS.md 项目特定陷阱）。

## 路径选择配置
- **禁止**在 `hal/` 中硬编码设备开关值，采用 JSON 配置文件驱动路径选择。`AudioPathSelGetConfToJsonObj`（`hal/pathselect/src/audio_pathselect.c:61`）读取 `CJSONFILE_CONFIG_PATH`（`audio_paths.json`），`AudioPathSelAnalysisJson` 按设备名查表获取开关列表。技术原因：不同硬件的 mixer 控件名不同，配置化允许厂商不改代码适配。

## VDI 接口版本化
- **禁止**在 `interfaces/sound/v1_0/` 或 `interfaces/effect/v1_0/` 中破坏现有字段顺序，采用追加方式扩展。`audio_types_vdi.h` 中枚举均以 `_BUTT` 结尾标记边界。技术原因：VDI 接口版本化，已有字段顺序是 ABI 契约，破坏会导致已编译的厂商库不兼容（AGENTS.md 架构不变量）。
