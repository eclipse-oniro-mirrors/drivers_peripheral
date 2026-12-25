# Codec Lite HDI 适配层接口说明

> 模块：`drivers/peripheral/codec/lite`
> 上游 IDL：`drivers/interface/codec/v4_1/lite/v1_0`
> 更新日期：2026-12-22

---

## 一、本模块接口分层

```
上层服务（media_server 编解码管线 / 应用）
    │
    ▼ ① 对外接口（IDL 生成 C 结构，上层调用的入口）
IVenc / IVdec / ICodecHalCallback
    │
    ▼ ② 对内接口（适配层内部函数，跨 .c 文件共享）
CodecHdi* 通道管理 / 帧转换 / 事件桥
    │
    ▼ ③ HAL 契约接口（SoC 团队实现的接口）
HAL_Venc* / HAL_Vdec*（编解码通道 + 缓冲轮转）
    │
    ▼ ④ SoC 实现（芯片适配层，当前为 NOT_SUPPORT 桩）
device/soc/hisilicon/common/hal/media/codec/lite/（4 文件）
```

---

## 二、① 对外接口（IDL 生成，给上层服务使用）

上层通过 `VencImplGetInstance()` / `VdecImplGetInstance()` 获取单例后，调用函数指针表上的方法。

### IVenc（视频编码器，19 方法）

| 方法 | 功能 |
|---|---|
| `Init` | 初始化编码子系统（全局一次性） |
| `DeInit` | 去初始化，释放全部通道 |
| `Create` | 创建编码通道（返回 handle） |
| `Destroy` | 销毁编码通道 |
| `Configure` | 一次性配置：标准(H264/JPEG/MJPEG/H265)、分辨率、像素格式、帧率、GOP、码控模式(CBR/VBR/AVBR)、目标码率 |
| `Prepare` | 准备启动（预分配缓冲等） |
| `Start` | 启动编码（开始接收输入帧） |
| `Stop` | 停止编码 |
| `Flush` | 冲刷缓冲（丢弃未编码数据） |
| `Reset` | 重置通道（回到配置后状态） |
| `SetAttr` | 运行期修改单参数（与 Configure 的区别：仅改指定字段） |
| `GetAttr` | 查询当前编码属性 |
| `GetStatus` | 查询通道状态（IDLE/CONFIGURED/PREARED/RUNNING/FLUSHING/ERROR） |
| `QueryCapability` | 查询芯片编码能力（标准支持/分辨率范围/帧率范围/码率范围） |
| `RegisterCallback` | 注册编码回调（OnEvent + OnEncodedPacket） |
| `RequestIdr` | 请求立即输出一个关键帧 |
| `PushBuffer` | 推送一帧待编码数据（含 chunks 数组） |
| `AcquireBuffer` | 获取编码输出数据（含编码后码流） |
| `ReleaseBuffer` | 释放已消费的输出缓冲（归还给 HAL） |

### IVdec（视频解码器，20 方法）

| 方法 | 功能 |
|---|---|
| `Init` | 初始化解码子系统 |
| `DeInit` | 去初始化 |
| `Create` | 创建解码通道（返回 handle） |
| `Destroy` | 销毁解码通道 |
| `Configure` | 一次性配置：标准、输入分辨率、输出像素格式 |
| `Prepare` | 准备启动 |
| `Start` | 启动解码（开始接收输入码流） |
| `Stop` | 停止解码 |
| `Pause` | 暂停解码（仅解码有此接口，编码无） |
| `Resume` | 恢复解码 |
| `Flush` | 冲刷缓冲 |
| `Reset` | 重置通道 |
| `GetParam` | 读取解码参数（按 VdecParamType 选择：STANDARD/PIC_SIZE/PIXEL_FORMAT/FRAME_RATE/STREAM_SINGLE） |
| `SetParam` | 设置解码参数（按 VdecParamType 选择，仅拷贝对应字段） |
| `QueryCapability` | 查询芯片解码能力 |
| `RegisterCallback` | 注册解码回调（OnEvent + OnDecodedFrame + OnStreamInfo） |
| `RequestBuffer` | 请求一帧输出缓冲（含超时等待） |
| `PushBuffer` | 推送一段待解码码流 |
| `AcquireBuffer` | 获取解码输出帧 |
| `ReleaseBuffer` | 释放已消费的帧缓冲 |

### ICodecHalCallback（异步事件回调，适配层→上层）

| 方法 | 功能 |
|---|---|
| `OnEvent(event)` | 状态变化/错误通知（事件类型：STATE_CHANGED + 错误码数据） |
| `OnEncodedPacket(pkt)` | 编码输出可提取通知（含码流数据描述） |
| `OnDecodedFrame(frame)` | 解码帧可提取通知（含帧元数据） |
| `OnStreamInfo(info)` | 解码流信息变化通知（分辨率/像素格式变化时触发） |

---

## 三、② 对内接口（适配层内部函数，`include/` 目录）

### 通道管理（`codec_hal_internal.h`）

| 函数 | 功能 | 使用者 |
|---|---|---|
| `CodecHdiAllocChannel` | 分配编码/解码通道（静态表 CODEC_HAL_CHANNEL_MAX 槽） | venc/vdec_service.c |
| `CodecHdiFreeChannel` | 释放通道（清空回调指针） | 同上 |
| `CodecHdiFreeAllChannels` | 释放全部通道（DeInit 时） | 同上 |
| `CodecHdiFindChannel` | 按 handle 查找通道 | 同上 |

### 帧数据转换（`codec_hal_internal.h`）

| 函数 | 功能 | 使用者 |
|---|---|---|
| `CodecHdiFrameToHal` | IDL 帧结构 → HAL 帧结构（含 chunks 数组拷贝，上限 CODEC_HAL_FRAME_MAX_CHUNK_NUM=5） | venc_service.c PushBuffer |
| `CodecHdiFrameToIdl` | HAL 帧结构 → IDL（含 chunks 分配，上限同上） | venc_service.c AcquireBuffer |
| `CodecHdiHalToEvent` | HAL 事件 → IDL 事件（含 payload 拷贝，HAL 回调线程内调用） | codec_common.c 桥函数 |

### HAL 事件桥（`src/venc_service.c` / `src/vdec_service.c` 内部）

| 函数 | 功能 | 注册位置 |
|---|---|---|
| `VencHalOnEvent` | HAL 编码事件 → `channel->callback->OnEvent`（含事件结构转换+payload 拷贝释放） | HAL_VencRegisterCallback |
| `VencHalOnEncodedPacket` | HAL 编码输出 → `channel->callback->OnEncodedPacket` | 同上 |
| `VencHalOnDecodedFrame` | HAL 解码帧到达 → `channel->callback->OnDecodedFrame` | 同上 |
| `VdecHalOnEvent` / `VdecHalOnDecodedFrame` / `VdecHalOnEncodedPacket` | 同上（解码侧） | HAL_VdecRegisterCallback |

### VdecParamInfo 逐字段转换（`src/vdec_service.c` 内部）

| 函数 | 功能 |
|---|---|
| `VdecParamFieldToHal` | 按 VdecParamType 选择对应字段：STREAM_SINGLE→boolValue，STANDARD/PIC_SIZE/PIXEL_FORMAT/FRAME_RATE→uintValue，非法→-2 |
| `VdecParamFieldFromHal` | 同上（反方向） |

---

## 四、③ HAL 契约接口（SoC 团队实现，`hal/include/` 目录）

**统一回调类型**：`CodecHalCallback`（结构体：onEvent/onEncodedPacket/onDecodedFrame 三函数指针，运行在 HAL 内部线程）
**共享帧结构**：`GraphicFrame`（定长 chunks[5] 内联，HAL 与上层共用同一结构，零拷贝）

### 编码通道生命周期（`venc_api.h`，14 函数）

| 函数 | 功能 |
|---|---|
| `HAL_VencInit` / `DeInit` | 编码子系统初始化/去初始化 |
| `HAL_VencCreate` / `Destroy` | 创建/销毁编码通道 |
| `HAL_VencConfigure` | 一次性配置（标准/分辨率/像素格式/帧率/GOP/码控） |
| `HAL_VencPrepare` / `Start` / `Stop` / `Flush` / `Reset` | 状态控制 |
| `HAL_VencSetAttr` / `GetAttr` / `GetStatus` | 属性/状态查询 |
| `HAL_VencQueryCapability` | 能力查询 |
| `HAL_VencRegisterCallback` | 注册回调 |
| `HAL_VencRequestIdr` | 请求关键帧 |

### 编码缓冲轮转（`venc_buffer_api.h`，3 函数）

| 函数 | 功能 |
|---|---|
| `HAL_VencPushBuffer` | 推送待编码帧数据 |
| `HAL_VencAcquireBuffer` | 获取编码输出 |
| `HAL_VencReleaseBuffer` | 释放输出缓冲 |

### 解码通道生命周期（`video_api.h`，18 函数）

| 函数 | 功能 |
|---|---|
| `HAL_VdecInit` / `DeInit` | 子系统初始化/去初始化 |
| `HAL_VdecCreate` / `Destroy` | 创建/销毁解码通道 |
| `HAL_VdecConfigure` | 一次性配置 |
| `HAL_VdecPrepare` / `Start` / `Stop` / `Pause` / `Resume` / `Flush` / `Reset` | 状态控制 |
| `HAL_VdecGetParam` / `SetParam` | 参数读写（按 VdecParamType） |
| `HAL_VdecQueryCapability` | 能力查询 |
| `HAL_VdecRegisterCallback` | 注册回调 |

### 解码缓冲轮转（`video_buffer_api.h`，4 函数）

| 函数 | 功能 |
|---|---|
| `HAL_VdecRequestBuffer` | 请求输出帧缓冲 |
| `HAL_VdecPushBuffer` | 推送待解码码流 |
| `HAL_VdecAcquireBuffer` | 获取解码输出帧 |
| `HAL_VdecReleaseBuffer` | 释放帧缓冲 |

---

## 五、SoC 实现指引

桩文件位置：`device/soc/hisilicon/common/hal/media/codec/lite/`（4 文件 39 函数）
适配指导：`device/soc/.../hal/media/codec/lite/ADAPTATION_GUIDE.md`

关键约定：GetParam/SetParam 的有效字段按 VdecParamType 对应（STREAM_SINGLE→boolValue，其余→uintValue）。

当前全部返回错误码，芯片团队替换函数体即可。

---

> 本文档维护于 `drivers/peripheral/codec/lite/`，接口变更时同步更新。
