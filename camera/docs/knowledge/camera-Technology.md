# 技术术语知识

camera 模块核心技术框架和机制的知识定义，涵盖价值认知、原理、使用方式和代码关联。

## VDI 动态加载机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 同一套 HDI service 实现需托管多平台厂商驱动（V4L2 板载、通用 USB、海思 MPI），但不同平台 VDI 库不能在编译期静态链接进同一进程。 |
| 技术目标 | 运行期按板级 HCS 配置决定加载哪套 VDI so，HDI 实现与 VDI 实现编译解耦、可独立替换。 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `CameraHostService::GetInstance` 读 HCS `vdiLibList` 字符串数组 → 对每个库名 `HdfLoadVdi(lib)` 拿 `HdfVdiObject*` → 校验 `HdfGetVdiVersion==1` → `reinterpret_cast<VdiWrapperCameraHost*>(vdiBase)` → 取 `module` 得 `ICameraHostVdi*`。所有 loader 句柄存 `cameraHostVdiLoaderList_`，析构时统一 `HdfCloseVdi`。 |
| 关键流程 | HDF Bind → `CameraHostServiceGetInstance` → `GetVdiLibList`(HCS) → `HdfLoadVdi`(循环) → 版本校验 → new `CameraHostService(vdiList, loaderList)`。失败任一步 `HdfCloseVdiLoaderList` 回滚。 |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | 无独立公开 API；`CameraHostService::GetInstance()`(`camera_host_service.cpp:93`) 内部触发。HCS 配置由 `DeviceResourceGetIfaceInstance(HDF_CONFIG_SOURCE)` 读取，配置路径 `CONFIG_PATH_NAME`(`camera_host_service.h:31`)。板级调试可临时改 `GetVdiLibList` 强加载，但禁止提交主干（AGENTS.md §2.2）。 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `CameraHostService`(`hdi_service/v1_0/include/camera_host_service.h:45`)；`VdiWrapperCameraHost`(`vdi_base/interfaces/v1_0/icamera_host_vdi.h:98`)。 |
| 核心成员 | `cameraHostVdiList_`、`cameraHostVdiLoaderList_`、`cameraIdInfoList_`(`camera_host_service.h:71-73`)。 |
| 核心方法 | `GetVdiLibList`(`camera_host_service.cpp:41`)、`GetInstance`(`:93`)、`HdfCloseVdiLoaderList`(`:81`)。 |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | VDI so 必须导出 `VdiWrapperCameraHost` 且 `HdfGetVdiVersion` 返回 1；`module` 非 nullptr。x86_64 非模拟器 `camera_hal` deps 为空（`BUILD.gn`）。 |
| 并发约束 | `GetInstance` 单例初始化依赖 HDF Bind 单线程；运行期 VDI 列表只读。 |
| 安全约束 | VDI so 路径由 HCS 决定，不得在 HDI service 硬编码库名绕过配置发现。 |

## 相机 ID 映射机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 多 VDI 共存时各 VDI 上报的 `vendorCameraId` 命名不统一（含 `&name=...&id=...` 前缀），上层需要稳定、唯一、统一的 `currentCameraId`。 |
| 技术目标 | 在 HDI 层建立 `currentCameraId`↔`vendorCameraId` 双向映射，使上层用统一 ID，VDI 用各自原生 ID。 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `UpdateCameraIdMapList` 遍历 `cameraHostVdiList_`，对每个 VDI 调 `GetCameraIds` 取 `vendorCameraId` 列表；`vdiCameraIdToPrefix` 解析 `&name=...&id=...` 取前缀 + `/`；`currentCameraIndex` 跨 VDI 递增；组装 `currentCameraId = prefix + index` 存入 `CameraIdInfo`。 |
| 关键流程 | 首次 `GetCameraIds` 触发 `UpdateCameraIdMapList` → 构建 `cameraIdInfoList_` → 后续 `GetCameraHostVdi`/`GetVendorCameraId` 反查映射委托对应 VDI。 |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `GetCameraIds` 返回 `currentCameraId` 列表给上层；`OpenCamera`/`GetCameraAbility`/`SetFlashlight` 接收 `currentCameraId` 内部转 `vendorCameraId`。 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `CameraIdInfo`(`camera_host_service.h:37`)。 |
| 核心成员 | `currentCameraId`、`vendorCameraId`、`cameraHostVdi`、`index`、`isDeleted`。 |
| 核心方法 | `UpdateCameraIdMapList`(`camera_host_service.cpp:278`)、`vdiCameraIdToPrefix`(`:264`)、`GetCameraHostVdi`(`:309`)、`GetVendorCameraId`(`:325`)。 |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | `currentCameraIndex` 从 1 起，跨 VDI 单调递增；`isDeleted` 支持逻辑删除（热插拔）。 |
| 并发约束 | `cameraIdInfoList_` 读写在 `GetCameraIdInfoListMutex()`(`recursive_mutex`) 下；`GetCameraIds` 用局部 `snapshot` 缩小临界区。 |

## HDI↔VDI 类型转换机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | HDI 层类型（`StreamInfo`/`CaptureInfo`/`StreamAttribute`/`OperationMode`/`ResultCallbackMode`）与 VDI 层类型（`VdiStreamInfo`/`VdiCaptureInfo`/`VdiStreamAttribute`/`VdiOperationMode`/`VdiResultCallbackMode`）字段相似但独立定义，不能直接传递。 |
| 技术目标 | 在 HDI service 边界做显式逐字段转换，隔离两套 ABI 演进。 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `camera_service_type_converter.cpp` 提供 `ConvertStreamInfoHdiToVdi`/`ConvertCaptureInfoHdiToVdi`/`ConvertStreamAttributeHdiToVdi`/`ConvertStreamAttributeVdiToHdi` 等；枚举用 `static_cast<VdiXxx>(hdiXxx)` 转换；`GetStreamAttributes` 双向转换（先 HDI→VDI 占位，调用后 VDI→HDI 回填）。 |
| 关键流程 | HDI 方法 → `CHECK_IF_PTR_NULL_RETURN_VALUE` → 逐元素 `Convert*HdiToVdi` → 委托 VDI →（双向）回填 → 返回。 |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | 转换函数无独立入口，由 `StreamOperatorService`/`CameraDeviceService` 各方法内联调用。 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `StreamOperatorService`(`stream_operator_service.h:33`)、`CameraDeviceService`(`camera_device_service.h:33`)。 |
| 核心方法 | `ConvertStreamInfoHdiToVdi`、`ConvertCaptureInfoHdiToVdi`、`ConvertStreamAttributeVdiToHdi`（`hdi_service/v1_0/src/camera_service_type_converter.cpp`）；调用点 `stream_operator_service.cpp:44,61,88,122`。 |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | 枚举值两侧必须语义对齐，否则 `static_cast` 错位；结构字段顺序变更需同步两侧转换函数。 |
| 并发约束 | 转换函数无状态、可重入。 |
| 安全约束 | `sequenceable`（`BufferProducerSequenceable`）字段顺序不可改，跨进程反序列化依赖。 |

## 回调桥接机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | HDI 与 VDI 各自定义回调接口（`ICameraHostCallback` vs `ICameraHostVdiCallback` 等），HDI service 委托 VDI 时需把上层回调适配成 VDI 回调，并保证远端死亡时清理。 |
| 技术目标 | 透明桥接两侧回调，统一在远端死亡时 `CloseAllCameras` 防句柄泄漏。 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | HDI 层定义 `CameraHostServiceCallback`/`CameraDeviceServiceCallback`/`StreamOperatorServiceCallback` 包装类：构造时持有 HDI 回调，实现 VDI 回调接口，把 VDI 回调转调 HDI 回调。`ICameraHostVdi::SetCallback` 默认实现创建 `CameraHostCallBackDeathRecipient`(`IRemoteObject::DeathRecipient`)，`remote->AddDeathRecipient`，死亡时 `CloseAllCameras`。 |
| 关键流程 | HDI `SetCallback` → new `CameraHostServiceCallback(hdiCallback, vdi, idList)` → `vdi->SetCallback(vdiCallback)` → VDI 内部 `AddDeathRecipient`。 |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | 由 `CameraHostService::SetCallback`(`camera_host_service.cpp:153`)、`CameraDeviceService::GetStreamOperator`(`camera_device_service.cpp:27`)、`StreamOperatorService::ChangeToOfflineStream`(`stream_operator_service.cpp:133`) 内部构造。 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `CameraHostServiceCallback`(`hdi_service/v1_0/include/camera_host_service_callback.h`)、`CameraDeviceServiceCallback`、`StreamOperatorServiceCallback`、`CameraHostCallBackDeathRecipient`(`icamera_host_vdi.h:40`)。 |
| 核心方法 | `OnRemoteDied`→`CloseAllCameras`(`icamera_host_vdi.h:47`)；`SetCallback` 默认实现(`:67`)。 |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | 回调对象必须 `sptr` 持有；`deviceBackup_`(`camera_host_vdi_impl.h:67`) 保活 `ICameraDeviceVdi` 远端对象。 |
| 并发约束 | 回调可能从 V4L2 出队线程触发，实现需线程安全。 |

## 管线节点编排机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 不同流 intent（预览/拍照/录像/分析）需不同节点链（source→transform→sink、fork 分流、merge 合流），且需支持板载 ISP/IPP 算法插件与 USB 的 MJPEG 解码节点。 |
| 技术目标 | 用统一节点抽象与工厂注册构建可配置、可扩展的数据通路，节点间解耦仅经 buffer 传递。 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `INode`/`IPort`(`inode.h:30,49`) 定义节点与端口契约；`REGISTERNODE` 宏 + `NodeFactory`(`RegisterFactoty`) 按名称注册节点；`pipeline_impl/builder` 按 HCS/`config.c` 构造节点链，`dispatcher` 调度 `DeliverBuffer`，`strategy` 决策动态切换；`ipp/` 加载 algo plugin。节点实现：`source_node/sink_node/transform_node/fork_node/merge_node/sensor_node/stability_node`，USB 侧 `uvc_node/codec_node/exif_node/face_node/scale_node`。 |
| 关键流程 | `IStreamPipelineCore::CreatePipeline(mode)` → builder 解析配置构造节点 → `IPort::Connect` 串连 → `Prepare` 调 `BufferPool` 分配 → `Start` 启 V4L2 → V4L2 出队 `DeliverBuffer` 沿链传递 → sink 经 `StreamTunnel` flush 到 Surface。 |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `IPipelineCore::Create()`(`ipipeline_core.h:25`)、`IStreamPipelineCore::Create/Init/CreatePipeline/Capture/Stop`(`istream_pipeline_core.h:33-42`)；节点扩展用 `REGISTERNODE`。 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `INode`/`IPort`(`vdi_base/common/pipeline_core/nodes/include/inode.h`)、`StreamPipelineCore`(`pipeline_impl/src/stream_pipeline_core.h`)、`StreamPipelineBuilder`/`Dispatcher`/`ConfigParser`/`StreamPipelineStrategy`。 |
| 核心成员 | `INode::wide_/high_`、`IPort::format_`、`idleList_`/`busyList_`(BufferPool)。 |
| 核心方法 | `INode::Capture`/`DeliverBuffer`/`Start`/`Stop`(`inode.h:57,69,57,60`)、`IPort::DeliverBuffer`(`:42`)。 |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | 节点只通过 `INode`/`IPort` 交互，禁止节点间直接持有对方实现（AGENTS.md §2.1）。 |
| 并发约束 | `DeliverBuffer` 在 V4L2 出队线程触发，节点实现需自保证线程安全；`BufferPool` 用 `mutex`+`cv_` 阻塞取 buffer。 |
| 安全约束 | buffer 不得跨流泄漏；`BufferLoopTracking` 追踪 buffer 循环防丢。 |

## 缓冲池阻塞获取机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | Pipeline 节点取 buffer 时若池空需等待上游归还，但不能无限阻塞导致进程卡死；同时需支持超时与停止唤醒。 |
| 技术目标 | 提供线程安全、可超时、可中断的 buffer 获取，配合 RAII 与追踪防泄漏。 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `BufferPool::AcquireBuffer(timeout)` 持 `lock_` 检查 `idleList_`，空则 `cv_.wait_for(timeout)`；`ReturnBuffer` 把 buffer 从 `busyList_` 移回 `idleList_` 并 `notify_one`；`NotifyStop` 置 `stop_=true` 并 `notify_all` 唤醒所有等待者。分配由 `IBufferAllocator`（gralloc/heap）实际执行。 |
| 关键流程 | `Init` 设规格 → `PrepareBuffer` 分配 → 节点 `AcquireBuffer`（空则等待）→ 处理 → `ReturnBuffer`（归还唤醒）→ `NotifyStop`→`ClearBuffers`。 |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `BufferPool::Init/AcquireBuffer/ReturnBuffer/NotifyStop/ClearBuffers`(`buffer_pool.h:35-48`)；`BufferManager::GetInstance()->GetBufferPool(id)`(`buffer_manager.h:28`)。 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `BufferPool`(`buffer_pool.h:30`)、`BufferManager`(`buffer_manager.h:24`)、`IBufferAllocator`、`gralloc_buffer_allocator`/`heap_buffer_allocator`、`BufferLoopTracking`。 |
| 核心成员 | `idleList_`/`busyList_`、`cv_`、`stop_`、`trackingId_`、`bufferAllocator_`(`buffer_pool.h:56-69`)。 |
| 核心方法 | `AcquireBuffer`(`:42`)、`ReturnBuffer`(`:43`)、`PrepareBuffer`(`:52`)、`DestroyBuffer`(`:53`)。 |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | `Init` 后规格不可变；池按 `poolId` 在 `BufferManager` 用 `weak_ptr` 持有，池可被回收。 |
| 并发约束 | `lock_` 保护两链表，`cv_` 配合 `stop_` atomic 安全唤醒；`AcquireBuffer` 必须配对 `ReturnBuffer`。 |

## 特性开关构建分支机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 板载平台与通用 USB 平台共用 HDI service，但 VDI 实现与部分公共库产物不同，需编译期互斥选择避免符号冲突。 |
| 技术目标 | 用 GN `declare_args` + `BUILD.gn` 分支在编译期决定产物集合，HDI service 与公共库源码不变。 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `camera.gni` 声明 `drivers_peripheral_camera_feature_usb`（默认 false）等开关；根 `BUILD.gn` 的 `camera_hal` group 在 `feature_usb==false` 分支依赖公共库（v4l2_adapter/buffer_manager/device_manager/metadata_manager/pipeline_core），`==true` 分支只依赖 `vdi_base/usb_camera:usb_camera_vdi_impl`；`camera_hal_unittest` 同理分支选择 UT 目标。 |
| 关键流程 | `./build.sh --product-name rk3568 --build-target drivers_peripheral_camera`（默认板载）或加 `--gn-args="drivers_peripheral_camera_feature_usb=true"`（通用 USB）。 |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | GN 构建参数；开关须与 `bundle.json component.features` 同步（AGENTS.md §2.3）。 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `BUILD.gn`(`camera` 根)、`camera.gni`(`:35-51`)、`vdi_base/usb_camera/camera_usb.gni`、`hal_c/camera.gni`。 |
| 核心方法 | `declare_args` 块、`if (drivers_peripheral_camera_feature_usb == false/true)` 分支。 |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | 不得同时启用板载 VDI 与通用 USB VDI；x86_64 非模拟器 `deps=[]`。 |
| 并发约束 | 不适用（构建期）。 |
| 安全约束 | 改默认值属 Ask-before；新增 `declare_args` 必须同步 `bundle.json features`（AGENTS.md §2.3）。 |
