# Audio Lite HDI 适配层接口说明

> 模块：`drivers/peripheral/audio/lite`
> 上游 IDL：`drivers/interface/audio/v6_2/lite/v1_0`
> 更新日期：2026-12-24

---

## 一、本模块接口分层

```
上层服务（audio_service / audio_capturer_server / 引擎）
    │
    ▼ ① 对外接口（IDL 生成 C 结构，上层调用的入口）
IAudioManager / IAudioAdapter / IAudioRender / IAudioCapture / IAudioCallback
    │
    ▼ ② 对内接口（适配层内部函数，跨 .c 文件共享）
AudioHdiGetState / AudioHdiMapFormatToHal / AudioHdiGet* / AudioHdi*Reply
    │
    ▼ ③ HAL 契约接口（SoC 团队实现的接口）
AUDIO_Play* / AUDIO_Notify* / AUDIO_CommonRecord* / AUDIO_Assist* / AUDIO_ModemPhone* / AUDIO_Voip* / AUDIO_Transcode*
    │
    ▼ ④ SoC 实现（芯片适配层，当前为 NOT_SUPPORT 桩）
device/soc/hisilicon/common/hal/media/audio/lite/（6 文件）
```

---

> **消费面（2026-12-24）**：audio_lite v2 起，PCM 采集（COMMON / ASSIST 通路）、MP3 透传、AAC 采集（含 AAC 家族硬件编码，创建前经 `GetEncodeCapability` 位图校验）、播放引擎、转码服务均经本适配层接入；非 pure 形态（板级 media_interface_upgrade）的 v1 采集链路仍走老 C HAL（libaudio_hw）；pure 形态（`AUDIO_LITE_V2_PURE_HDI`）下 legacy 链路不编译不链接，G711/G726 等无 HDI 格式值的请求被上层拒绝。

## 二、① 对外接口（IDL 生成，给上层服务使用）

上层通过 `AudioManagerImplGetInstance()` / `AudioAdapterImplGetInstance()` 等入口获取单例后，调用函数指针表上的方法。

### IAudioManager（适配器管理入口）

| 方法 | 功能 |
|---|---|
| `GetAllAdapters` | 枚举可用适配器，固定返回一条 "primary" 记录 |
| `LoadAdapter` | 加载 "primary" 适配器，初始化全局状态；已加载返回 HDI_ERR_BUSY |
| `UnloadAdapter` | 卸载适配器，反注册全部 HAL 回调并清空上下文 |

### IAudioAdapter（渲染/采集实例管理）

| 方法 | 功能 |
|---|---|
| `InitAllPorts` | 初始化所有端口，端口固定（speaker/mic），幂等空操作 |
| `GetEncodeCapability` | 查询编码格式位图（PCM/WAV/AAC/MP3/OPUS） |
| `GetDecodeCapability` | 查询解码格式位图（PCM/MP3/AAC/OPUS/SBC/FLAC/WAV/ALAC） |
| `CreateRender` | 创建渲染实例，按 streamUsage + mode 选通路：MUSIC(音乐) / NOTIFY(提示音，仅 PCM/WAV/SBC) / MODEM(VOICE_CALL+IN_CALL) / VOIP(VOICE_COMMUNICATION+IN_COMMUNICATION)；MUSIC/MODEM/VOIP 互斥，NOTIFY 可并发 |
| `DestroyRender` | 销毁渲染实例，反注册回调并清空上下文 |
| `CreateCapture` | 创建采集实例，按 source + mode 选通路：COMMON(普通) / ASSIST(语音识别) / MODEM / VOIP；四类互斥 |
| `DestroyCapture` | 销毁采集实例 |
| `SetMicMute` | 设置麦克风静音，仅记录状态不调 HAL |
| `GetMicMute` | 查询麦克风静音状态 |
| `SetMode` | 设置音频模式（NORMAL/RINGTONE/IN_CALL/IN_COMMUNICATION），供通话选路判定 |
| `UpdateAudioRoute` | 更新音频路由，当前为占位，不改变路由 |

### IAudioRender（渲染数据流控制）

| 方法 | 功能 |
|---|---|
| `Start` | 启动播放。MUSIC→`AUDIO_PlayStart`，NOTIFY→`AUDIO_NotifyStart`，MODEM→`AUDIO_ModemPhoneStart`，VOIP→`AUDIO_VoipStart`；STARTED 状态通过回复回调上报 |
| `Stop` | 停止播放。MUSIC/NOTIFY/MODEM/VOIP 各走对应 Stop；STOPPED 通过回复回调上报 |
| `Pause` | 暂停。实现与 Stop 完全一致（HAL 无 pause 命令，数据位置由引擎侧保持） |
| `Resume` | 恢复。实现与 Start 完全一致（从位置 0 重新开始） |
| `Flush` | 清空 HDI 侧 pendingBitmap/serialNum 窗口状态，不调 HAL |
| `RenderFrame` | 推送一帧数据。帧按 2940B 拆包，每包调 `AUDIO_PlayWriteData`/`AUDIO_NotifyWriteData`（携带 serialNum），累计 32bit 位图后 `SubmitBitmap` 提交 |
| `GetRenderPosition` | 触发进度查询。MUSIC/NOTIFY 通过 `AUDIO_PlayStatusQuery`/`AUDIO_NotifyStatusQuery` 发起，结果经 PROGRESS 回复回调上报；MODEM/VOIP 返回 HDI_ERR_NOT_SUPPORTED |
| `GetLatency` | 查询渲染延迟，底层不提供，固定返回 0 |
| `DrainBuffer` | 排空通知，当前无需额外动作，恒返回成功 |
| `SetVolume` | 设置音量。float 0.0~1.0 映射为档位 0~15；仅在 STARTING/STARTED 状态下下发 HAL（MUSIC→PlaySetVolume，NOTIFY→NotifySetVolume，MODEM→ModemPhoneSetVolume，VOIP 仅保存） |
| `GetVolume` | 查询当前音量（float，与静音状态无关） |
| `SetMute` | 设置静音。true 时下发档位 0，false 时恢复保存的档位；MODEM 的静音由 Capture 侧 SetMute 处理 |
| `GetMute` | 查询静音状态 |
| `GetSampleAttributes` | 查询 CreateRender 时保存的采样属性 |
| `GetFrameSize` | 单包大小上限。MUSIC/NOTIFY=2940，MODEM/VOIP=20480 |
| `GetFrameBufferSize` | 底层缓冲区大小。MUSIC=20480，NOTIFY=5120，MODEM/VOIP=20480 |
| `RegCallback` | 注册回复回调。每实例只允许一次（重复返回 HDI_ERR_BUSY）；MUSIC/NOTIFY 注册 HAL 回复回调，MODEM/VOIP 仅保存上层回调指针 |

### IAudioCapture（采集数据流控制）

| 方法 | 功能 |
|---|---|
| `Start` | 启动采集。COMMON→`AUDIO_CommonRecordStart`，ASSIST→`AUDIO_AssistStart`；MODEM/VOIP 由 Render 侧触发，此处仅校验实例可用 |
| `Stop` | 停止采集。COMMON/ASSIST 走对应 HAL Stop；MODEM/VOIP 同上 |
| `GetCapturePosition` | 查询采集时间戳。暂未实现，返回零值；上层 v2 采集当前按已读字节推算时间戳绕过（SoC 实装后可切回） |
| `SetMute` | 设置采集静音。MODEM→`AUDIO_ModemPhoneSetMute`，VOIP 空实现；所有实例均记录状态供 GetMute 查询 |
| `GetMute` | 查询采集静音状态 |
| `GetSampleAttributes` | 查询 CreateCapture 时保存的采样属性 |
| `RegCallback` | 注册回复回调。COMMON 注册 CommonRecord 回复回调，ASSIST 注册 Assist 回复回调；MODEM 不保存回调，VOIP 仅保存上层回调供 Render 侧 wrapper 转发 DATA |

### IAudioTranscoder（转码加速会话，本地声明）

| 方法 | 功能 |
|---|---|
| `QuerySupport` | 查询格式对是否支持 → `AUDIO_TranscodeQuerySupport` |
| `Open` | 打开转码会话（单实例）→ `AUDIO_TranscodeOpen` |
| `Close` | 关闭会话 → `AUDIO_TranscodeClose` |
| `Start` | 启动转码 → `AUDIO_TranscodeStart` |
| `Stop` | 停止转码 → `AUDIO_TranscodeStop` |
| `WriteDownstream` | 写入下行待转码数据 → `AUDIO_TranscodeWriteDownstream` |
| `RegCallback` | 注册回复回调（转码结果经 OnEventNotify 的 24/25 命令推送） |
| `GetVersion` | 返回 1.0 |

### IAudioCallback（异步事件上报，HAL→适配层→上层）

| 方法 | 功能 |
|---|---|
| `OnEventNotify` | 接收回复事件。cmdId 取值 AudioCallbackCmd：MUSIC_START/BITMAP/PROGRESS/PLAY_DONE/PLAY_ABNORMAL、NOTIFY_START/BITMAP/PLAY_DONE、COMMON_RECORD_START/STOP/DATA、ASSIST_START/STOP/DATA、MODEM_START/STOP、VOIP_START/STOP/DATA |

---

## 三、② 对内接口（适配层内部函数，`include/audio_service.h`）

### 全局状态与映射

| 函数 | 功能 | 使用者 |
|---|---|---|
| `AudioHdiGetState` | 返回全局 AudioHdiState 单例（含 4 个渲染实例 + 4 个采集实例上下文） | 全部 |
| `AudioHdiMapFormatToHal` | HDI AudioFormat 枚举 → HAL 音频格式值（audio_hal_api.h AudioHalFormat） | adapter / render / capture |
| `AudioHdiGetManager` | 返回 IAudioManager 接口单例（**仅内部**，不导出） | audio_service_entry.c |
| `AudioHdiGetAdapter` | 返回 IAudioAdapter 接口单例（**仅内部**，不导出） | 同上 |
| `AudioHdiGetRender` | 返回 IAudioRender 接口单例（**仅内部**，不导出） | 同上 |
| `AudioHdiGetCapture` | 返回 IAudioCapture 接口单例（**仅内部**，不导出） | 同上 |
| `AudioHdiGetTranscoder` | 返回 IAudioTranscoder 接口单例（**仅内部**，不导出） | 同上 |

### HAL 回复桥（HAL 内部线程 → 客户端回调转发）

| 函数 | 功能 | 注册位置 |
|---|---|---|
| `AudioHdiMusicReply` | MUSIC 通路回复→AudioCallbackCmd 事件（START/STOP/DATA_REQUEST/BITMAP/PROGRESS/PLAY_DONE/PLAY_ABNORMAL） | audio_render.c RegCallback |
| `AudioHdiNotifyReply` | NOTIFY 通路回复→事件（START/STOP/DATA_REQUEST/BITMAP/PLAY_DONE） | audio_render.c RegCallback |
| `AudioHdiCommonRecordReply` | COMMON 采集回复→事件（START/STOP/DATA） | audio_capture.c RegCallback |
| `AudioHdiAssistReply` | ASSIST 采集回复→事件（START/STOP/DATA） | audio_capture.c RegCallback |
| `AudioHdiCleanupAll` | 清空全部上下文并反注册全部 HAL 回复回调 | audio_manager.c UnloadAdapter |

### 直通入口（passthrough，上层进程内直连）

| 函数 | 功能 |
|---|---|
| `AudioManagerImplGetInstance` | 获取 IAudioManager 单例（audio_lite v2 采集 / 播放引擎直连入口） |
| `AudioAdapterImplGetInstance` | 获取 IAudioAdapter 单例 |
| `AudioRenderImplGetInstance` | 获取 IAudioRender 单例 |
| `AudioCaptureImplGetInstance` | 获取 IAudioCapture 单例 |
| `AudioTranscoderImplGetInstance` | 获取 IAudioTranscoder 单例（audio_transcoder_server 直连入口） |

---

## 四、③ HAL 契约接口（SoC 团队实现，`hal/include/audio_hal_api.h`）

**统一回调类型**：`AudioHalReplyCallback`（运行在 HAL 内部线程，payload 仅回调期间有效）
**统一回复消息**：`AudioHalReplyMsgId`（START/STOP/DATA_REQUEST/BITMAP/PROGRESS/PLAY_DONE/PLAY_ABNORMAL/RECORD_DATA/TRANSCODE_DATA/TRANSCODE_ERROR）

### 渲染-MUSIC 通路（音乐播放，9 函数）

| 函数 | 功能 |
|---|---|
| `AUDIO_PlayStart` | 启动音乐通路播放 |
| `AUDIO_PlayStop` | 停止音乐通路 |
| `AUDIO_PlayStatusQuery` | 查询播放进度 |
| `AUDIO_PlayWriteData` | 写入一个数据包（≤2940B，携带 serialNum） |
| `AUDIO_PlaySubmitBitmap` | 提交当前窗口累计位图（32bit，bit n = serialNum%32 的包） |
| `AUDIO_PlaySetVolume` | 设置通路音量档位（0~15） |
| `AUDIO_PlayGetVolume` | 查询通路音量档位 |
| `AUDIO_RegisterMusicReplyCallback` | 注册 MUSIC 通路回复回调 |
| `AUDIO_UnregisterMusicReplyCallback` | 反注册 |

### 渲染-NOTIFY 通路（提示音播放，9 函数）

| 函数 | 功能 |
|---|---|
| `AUDIO_NotifyStart` | 启动提示音通路（ENFORCED_TONE/DTMF 类） |
| `AUDIO_NotifyStop` | 停止 |
| `AUDIO_NotifyStatusQuery` | 查询进度 |
| `AUDIO_NotifyWriteData` | 写入数据包（仅 PCM/WAV/SBC） |
| `AUDIO_NotifySubmitBitmap` | 提交位图 |
| `AUDIO_NotifySetVolume` | 设置音量 |
| `AUDIO_NotifyGetVolume` | 查询音量 |
| `AUDIO_RegisterNotifyReplyCallback` | 注册回调 |
| `AUDIO_UnregisterNotifyReplyCallback` | 反注册 |

### 采集-COMMON 通路（普通录音，4 函数）

| 函数 | 功能 |
|---|---|
| `AUDIO_CommonRecordStart` | 启动普通录音 |
| `AUDIO_CommonRecordStop` | 停止 |
| `AUDIO_RegisterCommonRecordReplyCallback` | 注册回调（RECORD_DATA 推送采集数据） |
| `AUDIO_UnregisterCommonRecordReplyCallback` | 反注册 |

### 采集-ASSIST 通路（语音识别录音，4 函数）

| 函数 | 功能 |
|---|---|
| `AUDIO_AssistStart` | 启动语音识别录音 |
| `AUDIO_AssistStop` | 停止 |
| `AUDIO_RegisterAssistReplyCallback` | 注册回调 |
| `AUDIO_UnregisterAssistReplyCallback` | 反注册 |

### 通话-MODEM/VOIP 通路（6 函数）

| 函数 | 功能 |
|---|---|
| `AUDIO_ModemPhoneStart` | 启动 modem 通话下行 |
| `AUDIO_ModemPhoneStop` | 停止 modem 通话 |
| `AUDIO_ModemPhoneSetVolume` | 设置 modem 通话音量 |
| `AUDIO_ModemPhoneSetMute` | 设置 modem 通话静音 |
| `AUDIO_VoipStart` | 启动 VOIP 通话下行 |
| `AUDIO_VoipStop` | 停止 VOIP 通话 |

### 转码-MCU/DSP 通路（8 函数）

| 函数 | 功能 |
|---|---|
| `AUDIO_TranscodeQuerySupport` | 查询格式对是否支持（返回 1/0/负值） |
| `AUDIO_TranscodeOpen` | 打开转码会话（单实例） |
| `AUDIO_TranscodeClose` | 关闭转码会话 |
| `AUDIO_TranscodeStart` | 启动转码 |
| `AUDIO_TranscodeStop` | 停止转码 |
| `AUDIO_TranscodeWriteDownstream` | 写入下行待转码数据 |
| `AUDIO_RegisterTranscodeReplyCallback` | 注册回调（TRANSCODE_DATA 推送转码结果） |
| `AUDIO_UnregisterTranscodeReplyCallback` | 反注册 |

---

## 五、SoC 实现指引

桩文件位置：`device/soc/hisilicon/common/hal/media/audio/lite/`（6 文件 40 函数）
适配指导：同目录 `ADAPTATION_GUIDE.md`

当前全部返回 `HDF_ERR_NOT_SUPPORT`，芯片团队替换函数体即可。

---

> 本文档维护于 `drivers/peripheral/audio/lite/`，接口变更时同步更新。
