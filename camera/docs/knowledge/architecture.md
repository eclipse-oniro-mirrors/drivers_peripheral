# 架构设计及约束

## 架构设计

### 设计原则

| 原则 | 描述 | 理由 |
|---|---|---|
| HDI/VDI 分层解耦 | HDI service 层只做协议适配与类型转换，硬件实现下沉到 VDI 层 | 同一套 HDI 实现可托管多平台 VDI（V4L2/USB/板载），VDI 变更不影响上层 ABI |
| VDI 动态加载 | `CameraHostService` 运行时按 HCS 的 `vdiLibList` 通过 `HdfLoadVdi` 加载 VDI so | 板级配置决定加载哪套 VDI，无需重编译 HDI service |
| 公共能力 inner_kits 化 | Buffer/Device/Metadata/Pipeline/V4L2 适配以独立 `.so` + `versionscript` 暴露 | 板载 VDI 与通用 VDI 共用同一套公共库，避免重复实现 |
| Pipeline 节点隔离 | 节点只通过 `INode`/`IPort` 接口与 `DeliverBuffer` 交互，不持有对方实现 | 节点可独立替换、注册（`REGISTERNODE` 宏 + `NodeFactory`） |
| 资源 RAII 与单一入口 | buffer 生命周期归 `BufferManager`，元数据归 `MetadataController`，进程稳定性归 `CameraHalHicollie` | 避免资源泄漏与多重管理 |

### 逻辑架构

仓内实际分为四层（注意：本仓不存在 `hal/` 目录，AGENTS.md §0.3 已校正）：

```plantuml
@startuml
rectangle "HDI 服务层\nhdi_service/v1_0" as Layer1 {
  component "CameraHostService\n(hdi_service/v1_0/include/camera_host_service.h)" as CHS
  component "CameraDeviceService" as CDS
  component "StreamOperatorService" as SOS
  component "camera_service_type_converter\n(HDI<->VDI 类型转换)" as CONV
}
rectangle "HDI IPC/直通兼容层\ninterfaces/" as Layer2 {
  component "camera_host_driver.cpp\nHdfDriverEntry" as DRV
  component "hdi_passthrough/*_stub.h\n(手写兼容层)" as STUB
  component "hdi_ipc/utils/utils_data_stub" as USTUB
}
rectangle "VDI 契约层\nvdi_base/interfaces/v1_0" as Layer3 {
  component "ICameraHostVdi" as IHV
  component "ICameraDeviceVdi" as IDV
  component "IStreamOperatorVdi" as ISV
  component "VdiWrapperCameraHost" as WRAP
}
rectangle "公共能力层\nvdi_base/common" as Layer4 {
  component "BufferManager/BufferPool" as BM
  component "DeviceManager(IManager/IController/ISensor)" as DM
  component "IPipelineCore/IStreamPipelineCore" as PC
  component "MetadataController" as MD
  component "utils(event/watchdog/selfkiller/hicollie/exif)" as UT
  component "adapter/platform/{v4l2,hdf_driver,mpp}" as AD
}
rectangle "VDI 实现层（二选一）" as L5 {
  component "vdi_base/v4l2\nCameraHostVdiImpl + StreamOperatorVdiImpl + IStream 子类" as V4
  component "vdi_base/usb_camera\nusb_camera_vdi_impl + MJPEG/FFmpeg 节点" as US
}

DRV --> CHS : CameraHostServiceGetInstance
CHS --> IHV : HdfLoadVdi\ndelegate
CDS --> IDV
SOS --> ISV
CONV --> L3
L3 <|.. L5
L5 --> L4 : inner_kits 复用
@enduml
```

各层核心类与源码位置：

- **HDI 服务层** `hdi_service/v1_0/`：`CameraHostService`(`include/camera_host_service.h:45`)、`CameraDeviceService`(`include/camera_device_service.h:33`)、`StreamOperatorService`(`include/stream_operator_service.h:33`)、`OfflineStreamOperatorService`、各 `*ServiceCallback` 包装类、`camera_service_type_converter`(`src/camera_service_type_converter.cpp`)。
- **HDI IPC/直通兼容层** `interfaces/`：`camera_host_driver.cpp` 提供 `HdfDriverEntry`（`moduleName="camera_service"`，`HDF_INIT`）；`hdi_passthrough/*_stub.h` 与 `hdi_ipc/utils/utils_data_stub.*` 为**手写兼容层**（非 `hdi-gen` 产物，可维护）。
- **VDI 契约层** `vdi_base/interfaces/v1_0/`：`ICameraHostVdi`(`icamera_host_vdi.h:38`)、`ICameraDeviceVdi`、`IStreamOperatorVdi`、`IOfflineStreamOperatorVdi`、各 `*VdiCallback`、`vdi_types.h`（`VdiCamRetCode`、`VdiStreamInfo` 等）、`VdiWrapperCameraHost`（`HdfVdiBase base` + `module` 指针）。
- **公共能力层** `vdi_base/common/`：
  - `buffer_manager/`：`BufferManager`(`include/buffer_manager.h` 单例)、`BufferPool`(`include/buffer_pool.h`)、`IBufferAllocator` + `gralloc_buffer_allocator`/`heap_buffer_allocator`、`buffer_adapter/{lite,standard}`。
  - `device_manager/`：`IManager`/`IController`/`ISensor` 抽象 + `create_*_factory.h`。
  - `pipeline_core/`：`IPipelineCore`(`include/ipipeline_core.h`)、`IStreamPipelineCore`(`pipeline_impl/include/istream_pipeline_core.h`)、`INode`/`IPort`(`nodes/include/inode.h`)、节点实现（`source_node/sink_node/transform_node/fork_node/merge_node/sensor_node/stability_node/dummy_node`）、`pipeline_impl/{builder,dispatcher,parser,strategy}`、`host_stream/`、`ipp/`（algo plugin）。
  - `metadata_manager/`：`MetadataController`、`CameraVendorTagService`、`camera_example_vendor_tags`。
  - `adapter/platform/`：`v4l2/`（`driver_adapter` 提供 `V4l2Dev/V4l2Stream/V4l2Buffer/V4l2Uvc`，`device_manager`、`pipeline_core/nodes/{uvc_node,v4l2_source_node}`）、`hdf_driver/`、`mpp/`（海思 MPI 节点）。
  - `utils/`：`event/`、`watchdog/`、`selfkiller/`、`hicollie/`、`exif/`；`dump/`（`DUMP_CONFIG_PATH=/data/local/tmp/dump.config`）。
- **VDI 实现层**：
  - `vdi_base/v4l2/`：`CameraHostVdiImpl`(`include/camera_host/camera_host_vdi_impl.h:28`)、`CameraDeviceVdiImpl`、`StreamOperatorVdiImpl`(`include/stream_operator/stream_operator_vdi_impl.h:30`)、`IStream` 子类（`stream_preview/stream_video/stream_still_capture/stream_post_view/stream_statistics`，`include/stream_operator/istream.h` 定义工厂 `StreamFactory`）、`stream_tunnel/{lite,standard}`、`offline_stream_operator/`、`hcs_deal.cpp`（HCS 解析）。
  - `vdi_base/usb_camera/`：`camera_host_usb_vdi_impl`(`vdi_impl/src/camera_host/`)、`pipeline_core/src/mjpeg_decoder` + `node/{codec,exif,face,fork,scale}_node`、`camera_config/*.hcs`。

调用关系（依赖方向单向，HDService → VDI 契约 → 公共/适配）：
1. HDF 加载 → `HdfCameraHostDriverBind`(`camera_host_driver.cpp:67`) → `CameraHostServiceGetInstance()`(`camera_host_service.cpp:30`)。
2. `CameraHostService::GetInstance()`(`camera_host_service.cpp:93`) 读 HCS `vdiLibList` → `HdfLoadVdi` → 取 `VdiWrapperCameraHost.module` 得 `ICameraHostVdi*`。
3. HDI 方法（如 `OpenCamera`）经 `CameraService*Callback` 包装回调 → 委托 `ICameraHostVdi::OpenCamera` → VDI 实现创建 `CameraDeviceVdiImpl` → `GetStreamOperator` 得 `StreamOperatorVdiImpl`。
4. `StreamOperatorService::Capture`(`stream_operator_service.cpp:116`) 经 `ConvertCaptureInfoHdiToVdi` 转换后委托 `IStreamOperatorVdi::Capture` → `StreamOperatorVdiImpl` 调度 `CaptureRequest`/`CaptureMessageOperator` → `IPipelineCore` → 节点链 → V4L2 `V4l2Stream`。

### 非功能设计

| 场景类别 | 方案设计 |
|---|---|
| 进程稳定性 | 每个 HDI 方法入口构造 `CameraHalHicollie` RAII 对象（如 `camera_host_service.cpp:43`、`camera_device_service.cpp:30`），配合 `vdi_base/common/utils/{watchdog,selfkiller,hicollie}/` 做超时检测与自恢复 |
| 并发安全 | `CameraHostService` 用 `std::recursive_mutex`（`GetCameraIdInfoListMutex()`）保护 `cameraIdInfoList_`；`BufferPool` 用 `std::mutex` + `std::condition_variable`；`CameraHostVdiImpl` 用 `mtx`/`callbackMutex_`；`StreamOperatorVdiImpl` 用 `streamLock_`/`requestLock_` |
| 资源生命周期 | VDI loader 在 `~CameraHostService` 调 `HdfCloseVdiLoaderList` 释放；`ICameraHostVdi::SetCallback` 注册 `CameraHostCallBackDeathRecipient`，远端死亡触发 `CloseAllCameras`(`icamera_host_vdi.h:47`) |
| 性能可观测 | `CAMERAHALPERFSYSEVENT(TIME_FOR_OPEN_CAMERA/TIME_FOR_CAPTURE)` 上报 `CAMERA_HAL_PERFORMANCE` 事件（`hisysevent.yaml`）；`use_hitrace=true`(`camera.gni:29`) 启用 HiTrace 链路追踪 |
| 部署可裁剪 | `BUILD.gn` 依 `drivers_peripheral_camera_feature_usb` 互斥分支：`false` 走公共库 + 板载 VDI，`true` 走 `usb_camera_vdi_impl`；x86_64 非模拟器 `deps=[]` |

## 架构约束

- **依赖方向单向**
  - **what**：`hdi_service/v1_0` → `vdi_base/interfaces/v1_0`（VDI 契约）→ `vdi_base/common/{buffer_manager,device_manager,pipeline_core,adapter}` / `vdi_base/{v4l2,usb_camera}`；反向只能经 `*VdiCallback` 上报。
  - **why**：反向依赖会导致 VDI 实现绑死 HDI ABI，破坏多平台可替换性。

- **VDI 二选一构建**
  - **what**：`BUILD.gn` 中 `drivers_peripheral_camera_feature_usb==false` 编译公共库 + 板载 VDI 路径，`==true` 编译 `vdi_base/usb_camera:usb_camera_vdi_impl`，两者产物不共存。
  - **why**：同时加载会导致 `camera_host` 进程内出现重复符号与重复设备发现。

- **VDI 通过配置加载**
  - **what**：`camera_host` 据 HCS `vdiLibList` 决定 `dlopen` 哪个 VDI so，HDI service 中除调试外不硬编码库名。
  - **why**：硬编码（如 `GetVdiLibList` 中 `#if 1` 强加载 USB so）会使板载/USB 共存场景设备发现异常，AGENTS.md §2.2 明确禁止提交主干。

- **公共库是 inner_kits 暴露面**
  - **what**：`bundle.json` `inner_kits` 暴露 `peripheral_camera_{buffer_manager,device_manager,metadata_manager,pipeline_core,utils,v4l2_adapter}`，公开签名变更等同接口变更。
  - **why**：板载 VDI 跨仓链接这些库，签名变更会破坏三方编译。

- **.idl 是接口唯一真相源**
  - **what**：本仓 `interfaces/hdi_passthrough/*_stub.h`、`interfaces/hdi_ipc/utils/*_stub.*` 为手写兼容层可维护，但 `hdi-gen` 生成物不得手改。
  - **why**：手改生成物下次构建被覆盖，造成生成不一致。
