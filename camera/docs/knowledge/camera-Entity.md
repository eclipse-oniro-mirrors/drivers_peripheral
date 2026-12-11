# 业务实体知识

camera 模块核心业务实体的完整知识定义，涵盖静态概念、动态运行、规则约束与代码映射。

## 相机主机服务（CameraHostService）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | CameraHostService（HDI 主机服务） |
| 实体定义 | HDI 层相机主机服务的单例实现，负责按 HCS 配置加载 VDI、维护 cameraId 映射、对外暴露 `ICameraHost` 方法。不直接操作硬件。 |
| 核心特征 | 单例（`cameraHostService_` 静态指针）；持有 `cameraHostVdiList_`（多 VDI 实例）、`cameraIdInfoList_`（ID 映射）、`cameraHostVdiLoaderList_`（dlopen 句柄）。位置 `hdi_service/v1_0/include/camera_host_service.h:45`。 |
| 类型/分类 | HDI service 实体，派生自 `ICameraHost`。 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | HDF 加载 → `CameraHostServiceGetInstance`(`camera_host_service.cpp:30`) → `GetInstance` 读 HCS `vdiLibList` → `HdfLoadVdi` 每个 so → 取 `VdiWrapperCameraHost.module` → new `CameraHostService`。上层调 `SetCallback`/`GetCameraIds`/`OpenCamera`/`SetFlashlight` 委托对应 VDI。 |
| 状态流转 | 初次 `GetCameraIds` 触发 `UpdateCameraIdMapList` 构建 `cameraIdInfoList_`；`isDeleted` 标记逻辑删除；`~CameraHostService` 调 `HdfCloseVdiLoaderList` 释放所有 loader。 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | 多 VDI 共存时 `currentCameraIndex` 跨 VDI 递增生成 `currentCameraId`（前缀 `lcam00` + index）；`vendorCameraId` 经 `vdiCameraIdToPrefix` 解析 `&name=...&id=...` 前缀。 |
| 并发约束 | `cameraIdInfoList_` 访问必须持 `GetCameraIdInfoListMutex()`（`recursive_mutex`）；`GetInstance` 单例初始化无锁（依赖 HDF Bind 单线程）。 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | HDF `ObjectCollector` 持有 `CameraHostService` 作为 `ICameraHost` stub 实现。 |
| 下游影响 | 持有多个 `ICameraHostVdi`，每个 VDI 持有各自的 `CameraDeviceVdiImpl`。 |
| 平级关联 | `CameraHostServiceCallback` 包装 HDI `ICameraHostCallback` 为 VDI `ICameraHostVdiCallback`。 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `CameraHostService`(`hdi_service/v1_0/include/camera_host_service.h:45`)；`CameraIdInfo`(`camera_host_service.h:37`)。 |
| 核心方法 | `GetInstance`(`camera_host_service.cpp:93`)、`GetVdiLibList`(`:41`)、`OpenCamera`(`:213`)、`UpdateCameraIdMapList`(`:278`)、`GetCameraHostVdi`(`:309`)、`HdfCloseVdiLoaderList`(`:81`)。 |

## 相机设备服务（CameraDeviceService）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | CameraDeviceService |
| 实体定义 | 单台相机设备的 HDI 实现包装，把 `ICameraDevice` 调用委托给 VDI 侧 `ICameraDeviceVdi`，并包装回调对象。 |
| 核心特征 | 持有 `OHOS::sptr<ICameraDeviceVdi> cameraDeviceServiceVdi_`；继承 `std::enable_shared_from_this`。位置 `hdi_service/v1_0/include/camera_device_service.h:33`。 |
| 类型/分类 | HDI service 实体，派生自 `ICameraDevice`。 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `CameraHostService::OpenCamera` 成功后 `new CameraDeviceService(deviceVdi)`(`camera_host_service.cpp:241`)；上层调 `GetStreamOperator` → new `StreamOperatorServiceCallback` 包装 → `cameraDeviceServiceVdi_->GetStreamOperator` 取 `IStreamOperatorVdi` → `new StreamOperatorService`。 |
| 状态流转 | 随相机打开创建，`Close()` 委托 VDI 关闭后由上层 sptr 释放。 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `GetStreamOperator`/`UpdateSettings`/`SetResultMode` 等每个方法栈首构造 `CameraHalHicollie`；回调包装失败返回 `INSUFFICIENT_RESOURCES`。 |
| 并发约束 | 单设备实例可被多线程调用（如配流与 UpdateSettings 并发），并发安全由 VDI 实现承担。 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `CameraHostService` 创建并经 `ICameraDevice` 返回上层。 |
| 下游影响 | 持有 `ICameraDeviceVdi`（V4L2 实现 `CameraDeviceVdiImpl` 或 USB 实现）。 |
| 平级关联 | 每设备一个 `StreamOperatorService` 与 `StreamOperatorServiceCallback`。 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `CameraDeviceService`(`hdi_service/v1_0/include/camera_device_service.h:33`)。 |
| 核心方法 | `GetStreamOperator`(`camera_device_service.cpp:27`)、`UpdateSettings`(`:56`)、`Close`(`:91`)。 |

## 流操作服务（StreamOperatorService）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | StreamOperatorService |
| 实体定义 | 流生命周期的 HDI 实现，对 `IStreamOperator` 方法做 HDI→VDI 类型转换后委托 `IStreamOperatorVdi`，不直接持有流状态。 |
| 核心特征 | 持有 `OHOS::sptr<IStreamOperatorVdi> streamOperatorVdi_`；无成员锁（状态全在 VDI 侧）。位置 `hdi_service/v1_0/include/stream_operator_service.h:33`。 |
| 类型/分类 | HDI service 实体，派生自 `IStreamOperator`。 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `CreateStreams` → `ConvertStreamInfoHdiToVdi` 转 `VdiStreamInfo` → 委托 VDI；`Capture` → `ConvertCaptureInfoHdiToVdi` → 委托；`ChangeToOfflineStream` 包装回调为 `StreamOperatorServiceCallback` 后委托，返回 `OfflineStreamOperatorService`。 |
| 状态流转 | 无状态实体，随设备 Close 释放。 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | 每个方法首句 `CHECK_IF_PTR_NULL_RETURN_VALUE(streamOperatorVdi_, INVALID_ARGUMENT)`；`Capture` 上报 `CAMERAHALPERFSYSEVENT(TIME_FOR_CAPTURE)`；`GetStreamAttributes` 双向转换（HDI→VDI 调用，VDI→HDI 回填）。 |
| 并发约束 | 转发型无状态，并发安全由 VDI `StreamOperatorVdiImpl` 承担。 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `CameraDeviceService::GetStreamOperator` 创建并返回。 |
| 下游影响 | 委托 `IStreamOperatorVdi` → `StreamOperatorVdiImpl` → `IPipelineCore`。 |
| 平级关联 | `StreamOperatorServiceCallback` 桥接 HDI 回调到 VDI 回调。 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `StreamOperatorService`(`hdi_service/v1_0/include/stream_operator_service.h:33`)。 |
| 核心方法 | `CreateStreams`(`stream_operator_service.cpp:54`)、`CommitStreams`(`:74`)、`Capture`(`:116`)、`ChangeToOfflineStream`(`:133`)。 |

## 流操作 VDI 实现（StreamOperatorVdiImpl）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | StreamOperatorVdiImpl |
| 实体定义 | V4L2 平台流操作 VDI 实现，持有 `streamMap_`（streamId→IStream）与 `requestMap_`（captureId→CaptureRequest），调度 Pipeline 与捕获消息。 |
| 核心特征 | 持有 `callback_`、`device_`(weak)、`pipelineCore_`、`streamPipeline_`、`messenger_`、`streamMap_`、`requestMap_`、`oflstor_`。位置 `vdi_base/v4l2/include/stream_operator/stream_operator_vdi_impl.h:30`。 |
| 类型/分类 | VDI 实现实体，派生自 `IStreamOperatorVdi`。 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `CreateStreams` 创建 `IStream` 子类入 `streamMap_`；`CommitStreams` 调 `streamPipeline_->CreatePipeline`；`Capture` 创建 `CaptureRequest` 入 `requestMap_`，调 `stream->Capture`；帧到达经 `OnFrame`→`messenger_` 聚合后回调 `OnCaptureStarted/Ended/Error/FrameShutter`。 |
| 状态流转 | 流与请求随 `ReleaseStreams`/`CancelCapture` 移除；`ChangeToOfflineStream` 迁移到 `OfflineStreamOperatorVdiImpl`。 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `CheckStreamsSupported` 计算 `DynamicStreamSwitchMode` 决定动态切换策略；`FillCaptureErrorInfo`/`FillCaptureEndedInfo` 聚合多流结果。 |
| 并发约束 | `streamLock_` 保护 `streamMap_`、`requestLock_` 保护 `requestMap_`（`stream_operator_vdi_impl.h:81,84`），两锁分离避免帧回调阻塞控制流。 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `CameraDeviceVdiImpl` 创建，被 `StreamOperatorService` 委托。 |
| 下游影响 | 调度 `IPipelineCore`/`IStreamPipelineCore`、`IStream` 子类、`CaptureMessageOperator`。 |
| 平级关联 | `OfflineStreamOperatorVdiImpl`（离线流迁移目标）。 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `StreamOperatorVdiImpl`(`vdi_base/v4l2/include/stream_operator/stream_operator_vdi_impl.h:30`)；`IStream`(`vdi_base/v4l2/include/stream_operator/istream.h:37`)。 |
| 核心方法 | `CreateStreams`、`CommitStreams`、`Capture`、`CancelCapture`、`HandleCallbackMessage`(`stream_operator_vdi_impl.h:61`)。 |

## 管线核心（IPipelineCore / IStreamPipelineCore）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | IPipelineCore（管线门面）/ IStreamPipelineCore（流管线核心） |
| 实体定义 | `IPipelineCore` 工厂创建并持有 `HostStreamMgr` 与 `IStreamPipelineCore`；后者按流 id 创建/销毁/启停管线节点链并驱动 Capture。 |
| 核心特征 | `IStreamPipelineCore` 接口含 `Init/PreConfig/CreatePipeline/DestroyPipeline/Prepare/Start/Stop/Flush/Capture/Config/CheckStreamsSupported`。位置 `vdi_base/common/pipeline_core/include/ipipeline_core.h:23`、`pipeline_impl/include/istream_pipeline_core.h:31`。 |
| 类型/分类 | 公共能力实体，inner_kits 暴露面（`peripheral_camera_pipeline_core`）。 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `StreamOperatorVdiImpl::Init` 调 `IPipelineCore::Create` → `Init(cameraId)`；`CommitStreams` 调 `streamPipeline_->CreatePipeline(mode)`；`Capture` 调 `streamPipeline_->Capture(ids, captureId)`。 |
| 状态流转 | `CreatePipeline` 构建节点链 → `Prepare` 分配 buffer → `Start` 启 V4L2 → `Capture` 驱动 → `Stop`/`DestroyPipeline` 释放。 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | 节点链由 `parser` 解析 HCS/`config.c` 决定，`strategy` 决策动态切换；节点只通过 `INode`/`IPort` 交互。 |
| 并发约束 | 节点链构造期单线程；运行期 `DeliverBuffer` 在 V4L2 出队线程触发，节点实现需自保证 buffer 传递线程安全。 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `StreamOperatorVdiImpl`/USB `StreamOperatorVdiImpl` 调用。 |
| 下游影响 | 驱动 `INode` 子类（source/sink/transform/fork/merge）、`HostStreamMgr`、`OfflinePipeline`。 |
| 平级关联 | `ipp/`（algo plugin）扩展图像后处理节点。 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `IPipelineCore`(`ipipeline_core.h:23`)、`IStreamPipelineCore`(`istream_pipeline_core.h:31`)、`StreamPipelineCore`(`vdi_base/common/pipeline_core/pipeline_impl/src/stream_pipeline_core.h`)、`INode`/`IPort`(`nodes/include/inode.h:30,49`)。 |
| 核心方法 | `IPipelineCore::Create`、`IStreamPipelineCore::CreatePipeline/Capture/Stop`(`istream_pipeline_core.h:36,46,42`)。 |

## 缓冲池（BufferPool）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | BufferPool |
| 实体定义 | 固定规格（宽高/格式/usage/数量）的 buffer 池，维护空闲与繁忙两链表，提供阻塞 Acquire/非阻塞 Return，供 Pipeline 节点复用 buffer。 |
| 核心特征 | `idleList_`/`busyList_`(`std::list<shared_ptr<IBuffer>>`)、`bufferAllocator_`、`stop_`(atomic_bool)、`cv_`。位置 `vdi_base/common/buffer_manager/include/buffer_pool.h:30`。 |
| 类型/分类 | 公共能力实体，inner_kits（`peripheral_camera_buffer_manager`）。分配器分 `CAMERA_BUFFER_SOURCE_TYPE_GRALLOC`/`HEAP`/`EXTERNAL`(`camera.h:92`)。 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | `Init` 设规格 → `PrepareBuffer` 经 `IBufferAllocator` 分配 → 节点 `AcquireBuffer(timeout)` 取空闲 → 处理后下游 `ReturnBuffer` 归还；`NotifyStop` 唤醒等待者；`ClearBuffers` 销毁。 |
| 状态流转 | 空→已 Init→运行中（Acquire/Return 循环）→`NotifyStop`→`ClearBuffers` 释放。 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | `AcquireBuffer` 空闲链空时阻塞至 `timeout` 或 `NotifyStop`；`trackingId_` 配合 `BufferLoopTracking` 做 buffer 循环追踪。 |
| 并发约束 | `lock_` 保护 `idleList_`/`busyList_`，`cv_` 配合等待；`stop_` atomic 避免竞态唤醒。 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `BufferManager` 单例按 `poolId` 持 `weak_ptr<IBufferPool>`(`buffer_manager.h:48`)。 |
| 下游影响 | `IBufferAllocator` 派生（`gralloc_buffer_allocator`/`heap_buffer_allocator`）实际分配。 |
| 平级关联 | `buffer_adapter/{lite,standard}` 跨系统形态适配。 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `BufferPool`(`buffer_pool.h:30`)、`BufferManager`(`buffer_manager.h:24`)、`IBufferAllocator`(`vdi_base/common/include/ibuffer_allocator.h`)。 |
| 核心方法 | `Init`(`buffer_pool.h:35`)、`AcquireBuffer`(`:42`)、`ReturnBuffer`(`:43`)、`NotifyStop`(`:46`)、`ClearBuffers`(`:48`)。 |

## VDI 契约（ICameraHostVdi 系列）

### 实体概念
| 子维度 | 内容 |
|---|---|
| 实体名称 | ICameraHostVdi / ICameraDeviceVdi / IStreamOperatorVdi / IOfflineStreamOperatorVdi 及对应 VdiCallback |
| 实体定义 | VDI 层抽象接口契约，HDI service 与 VDI 实现之间的解耦边界。`ICameraHostVdi::SetCallback` 默认实现注册死亡监听并触发 `CloseAllCameras`。 |
| 核心特征 | 派生自 `HdiBase`；`VdiWrapperCameraHost` 结构供 `HdfLoadVdi` 桥接。位置 `vdi_base/interfaces/v1_0/`。 |
| 类型/分类 | 契约实体，变更属高风险（影响 V4L2/USB/板载三方实现）。 |

### 上下文与场景
| 子维度 | 内容 |
|---|---|
| 交互流程 | HDI service 通过 `HdfLoadVdi` 取 `VdiWrapperCameraHost.module` 得 `ICameraHostVdi*`；HDI 方法委托 VDI 接口；VDI 实现经 `*VdiCallback` 上报。 |
| 状态流转 | 契约接口本身无状态；`CameraHostCallBackDeathRecipient` 监听回调远端死亡。 |

### 规格与约束
| 子维度 | 内容 |
|---|---|
| 业务规则 | 方法签名、参数顺序、`VdiCamRetCode` 取值不可改；`vdi_types.h` 结构字段只允许末尾追加。 |
| 并发约束 | 契约层无锁；并发由实现承担。 |

### 知识关联
| 子维度 | 内容 |
|---|---|
| 上层依赖 | `CameraHostService`/`CameraDeviceService`/`StreamOperatorService` 持有并委托。 |
| 下游影响 | `vdi_base/v4l2`、`vdi_base/usb_camera`、板载 VDI 三方实现。 |
| 平级关联 | `camera_service_type_converter` 做 HDI↔VDI 类型映射。 |

### 代码与符号
| 子维度 | 内容 |
|---|---|
| 核心类 | `ICameraHostVdi`(`vdi_base/interfaces/v1_0/icamera_host_vdi.h:38`)、`VdiWrapperCameraHost`(`:98`)、`CameraHostCallBackDeathRecipient`(`:40`)、`vdi_types.h`(`VdiCamRetCode`/`VdiStreamInfo` 等)。 |
| 核心方法 | `ICameraHostVdi::SetCallback`(默认实现 `:67`)、`GetCameraIds`(`:86`)、`OpenCamera`(`:90`)、`CloseAllCameras`(`:95`)。 |
