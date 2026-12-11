# 术语表

## HDI（Hardware Device Interface / 硬件设备接口）
OpenHarmony 南向接口规范。本仓 `hdi_service/v1_0/` 实现 `ICameraHost`/`ICameraDevice`/`IStreamOperator`/`IOfflineStreamOperator` 标准接口，供上层 Camera Service 通过 IPC 或直通调用。`.idl` 契约在接口仓 `drivers/interface/camera`，本仓不维护。

## VDI（Vendor Driver Interface / 供应商驱动接口）
屏蔽底层芯片与 OS 差异的厂商驱动契约，定义于 `vdi_base/interfaces/v1_0/`。`ICameraHostVdi`(`icamera_host_vdi.h:38`)、`ICameraDeviceVdi`、`IStreamOperatorVdi`、`IOfflineStreamOperatorVdi`。HDI service 通过 `HdfLoadVdi` 动态加载 VDI so，把硬件相关调用委托给 VDI 实现层。

## VdiWrapperCameraHost（VDI 包装结构）
`vdi_base/interfaces/v1_0/icamera_host_vdi.h:98` 定义的结构体，包含 `HdfVdiBase base` 与 `ICameraHostVdi *module`。VDI so 导出此结构，`CameraHostService::GetInstance` 通过 `cameraHostVdiLoader->vdiBase` reinterpret_cast 取得 `module` 指针（`camera_host_service.cpp:118`）。

## CameraHost（相机主机 / CameraHostService）
管理设备枚举、打开/关闭、闪光灯控制的 HDI 服务入口。HDI 实现为 `CameraHostService`(`hdi_service/v1_0/include/camera_host_service.h:45`)，单例（`GetInstance`）。C 门面为 `CameraHost`(`hal_c/hdi_cif/include/camera_host.h:26`)。VDI 契约为 `ICameraHostVdi`，V4L2 实现为 `CameraHostVdiImpl`(`vdi_base/v4l2/include/camera_host/camera_host_vdi_impl.h:28`)。

## CameraIdInfo（相机 ID 映射）
`camera_host_service.h:37` 定义的结构体，建立 HDI 侧 `currentCameraId`（如 `lcam001`）与 VDI 侧 `vendorCameraId`（含 `&name=...&id=...` 前缀）的映射，并记录 `cameraHostVdi` 指针、`index`、`isDeleted`。由 `UpdateCameraIdMapList`(`camera_host_service.cpp:278`) 遍历所有 VDI 的 `GetCameraIds` 构建。

## CameraDevice（相机设备 / CameraDeviceService）
控制单台相机的 HDI 接口实现，提供 `GetStreamOperator`/`UpdateSettings`/`SetResultMode`/`EnableResult`/`Close`。`CameraDeviceService`(`hdi_service/v1_0/include/camera_device_service.h:33`) 持有 `ICameraDeviceVdi`，把所有调用委托给 VDI 实现（`camera_device_service.cpp`）。

## StreamOperator（流操作符 / StreamOperatorService）
流生命周期管理：`CreateStreams`/`CommitStreams`/`Capture`/`CancelCapture`/`AttachBufferQueue`/`ChangeToOfflineStream`。`StreamOperatorService`(`hdi_service/v1_0/include/stream_operator_service.h:33`) 持有 `IStreamOperatorVdi`，经 `camera_service_type_converter` 转换类型后委托 VDI（`stream_operator_service.cpp`）。

## Pipeline（数据通路 / IPipelineCore）
基于节点的图像处理通路。`IPipelineCore`(`vdi_base/common/pipeline_core/include/ipipeline_core.h:23`) 工厂创建，持有 `HostStreamMgr` 与 `IStreamPipelineCore`。后者负责 `CreatePipeline`/`DestroyPipeline`/`Prepare`/`Start`/`Capture`/`Stop`(`istream_pipeline_core.h:31`)。Pipeline 由 `builder` 构造、`dispatcher` 调度、`parser` 解析 HCS 配置、`strategy` 决策动态切换。

## Node / INode（管线节点）
Pipeline 的最小处理单元，定义于 `vdi_base/common/pipeline_core/nodes/include/inode.h:49`。实现类在 `nodes/src/{source_node,sink_node,transform_node,fork_node,merge_node,sensor_node,stability_node,dummy_node}`。节点通过 `IPort` 连接，经 `DeliverBuffer`/`DeliverBuffers` 传递 buffer（`inode.h:42-45`）。注册用 `REGISTERNODE` 宏 + `NodeFactory`。

## Stream（流 / IStream）
单条流的 V4L2 实现抽象，定义于 `vdi_base/v4l2/include/stream_operator/istream.h:37`。子类按 `VdiStreamIntent` 分类：`StreamPreview`/`StreamVideo`/`StreamStillCapture`/`StreamPostView`/`StreamStatistics`（`vdi_base/v4l2/include/stream_operator/`）。注册用 `REGISTERSTREAM` 宏 + `StreamFactory`。

## BufferPool（缓冲池）
`vdi_base/common/buffer_manager/include/buffer_pool.h:30`。管理 `idleList_`/`busyList_` 两组 `IBuffer`，`AcquireBuffer(timeout)` 阻塞取空闲 buffer，`ReturnBuffer` 归还。由 `BufferManager` 单例（`buffer_manager.h:24`）按 `poolId` 持有 `weak_ptr<IBufferPool>`。分配器由 `IBufferAllocator` 派生：`gralloc_buffer_allocator`（DMA/图形内存）与 `heap_buffer_allocator`（堆内存）。

## Metadata（元数据 / CameraMetadata）
相机能力与控制参数的统一表示。`camera.h:82` 定义 `CameraAbility = CameraMetadata`、`CameraSetting = CameraMetadata`。`MetadataController`(`vdi_base/common/metadata_manager/`) 管理元数据读写，`CameraVendorTagService` 提供厂商扩展 tag，`camera_example_vendor_tags` 提供示例 tag 注册。

## HCS / HCB（Hardware Configuration Source/Binary）
硬件配置源及其编译产物。`camera_host_config.hcb` 路径由 `CONFIG_PATH_NAME`(`camera_host_service.h:31`) 决定。`CameraHostService::GetVdiLibList` 通过 `DeviceResourceGetIfaceInstance(HDF_CONFIG_SOURCE)` 解析 `vdiLibList`(`camera_host_service.cpp:46-71`)；V4L2 VDI 用 `hcs_deal.cpp` 解析设备能力。

## HiSysEvent（系统事件）
DFX 事件契约，定义于 `hisysevent.yaml`，domain `CAMERA_HAL`。事件：`CAMERA_HAL_ERR`（FAULT/CRITICAL）、`CAMERA_HAL_PERFORMANCE`（STATISTIC/MINOR，含 `TIMECOST`）、`CAMERA_HAL_STATISTIC`（STATISTIC/MINOR）。代码经 `CAMERAHALPERFSYSEVENT` 宏上报。

## Hicollie / Watchdog / Selfkiller（稳定性组件）
`vdi_base/common/utils/{hicollie,watchdog,selfkiller}/`。`CameraHalHicollie` RAII 对象在每个 HDI 方法入口构造，做超时检测与卡顿上报；`watchdog`/`selfkiller` 在严重卡顿时尝试自恢复或杀进程。

## CaptureRequest / CaptureMessage（捕获请求与消息）
`vdi_base/v4l2/include/stream_operator/capture_request.h`/`capture_message.h`。`StreamOperatorVdiImpl::Capture` 创建 `CaptureRequest` 存入 `requestMap_`，`CaptureMessageOperator` 聚合各流回调（`OnCaptureStarted`/`OnCaptureEnded`/`OnCaptureError`/`OnFrameShutter`）后统一上报（`stream_operator_vdi_impl.h:59-65`）。

## StreamTunnel（流通隧道）
`vdi_base/v4l2/src/stream_operator/stream_tunnel/{lite,standard}/`。把 V4L2 buffer 与上层 Surface BufferQueue 桥接，`IStream::AttachStreamTunnel`/`DetachStreamTunnel`(`istream.h:46-47`) 管理隧道，`BeforeFlushSurface` 时把 YUV 数据 flush 到上层。

## Feature 开关（camera.gni declare_args）
`drivers_peripheral_camera_feature_usb`（通用 USB VDI）、`drivers_peripheral_camera_feature_board_config`、`drivers_peripheral_camera_feature_host_codec`、`drivers_peripheral_camera_feature_batch_buffers`、`drivers_peripheral_camera_v4l2_emulator`（默认取 `is_emulator`）、`drivers_peripheral_camera_use_commom_usb_camera_host_config`。定义于 `camera.gni:35-51`，必须与 `bundle.json component.features` 同步。
