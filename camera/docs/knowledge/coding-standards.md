# 编码铁律

## 错误处理与返回码
- **禁止**混用两套返回码。HDI 层使用 `OHOS::HDI::Camera::V1_0::CameraHalErrorCode`（`NO_ERROR=0`、`INVALID_ARGUMENT`、`INSUFFICIENT_RESOURCES` 等，负值）；VDI 层使用 `VdiCamRetCode`（`vdi_types.h:37`，`NO_ERROR=0`、`CAMERA_BUSY=-1`、`INVALID_ARGUMENT=-3` 等）；公共 VDI 实现内部使用 `RetCode`/`Ret`（`camera.h:86`，`RC_OK=0`）。HDI↔VDI 边界必须经 `camera_service_type_converter` 显式转换，不得直接 static_cast 整套错误码语义。
- **禁止**吞掉非零返回。`CHECK_IF_PTR_NULL_RETURN_VALUE(ptr, ret)`（`camera.h:207`）等宏在每个 HDI 方法入口校验依赖指针；委托 VDI 后必须判断 `ret != NO_ERROR` 并 `CAMERA_LOGE` 上报后 `return ret`，参考 `CameraHostService::OpenCamera`(`camera_host_service.cpp:213`)。
- **必须**对资源分配失败返回 `INSUFFICIENT_RESOURCES`：`new` 回调对象、`new CameraDeviceService`、`new StreamOperatorService` 为 nullptr 时均返回 `INSUFFICIENT_RESOURCES`（`camera_host_service.cpp:161,229,242`）。

## 并发模型
- **禁止**在无锁下读写跨调用状态。`CameraHostService::cameraIdInfoList_` 必须持 `GetCameraIdInfoListMutex()`（`recursive_mutex`）访问，`GetCameraIds`/`UpdateCameraIdMapList`/`GetCameraHostVdi`/`GetVendorCameraId` 均加锁（`camera_host_service.cpp:179,303,311,327`）。
- **必须**为 Buffer 池使用条件变量等待。`BufferPool::AcquireBuffer` 用 `std::mutex lock_` + `std::condition_variable cv_` + `std::atomic_bool stop_`（`buffer_pool.h:56-58`），空闲链空时阻塞等待，`NotifyStop` 唤醒。
- **必须**区分流锁与请求锁。`StreamOperatorVdiImpl` 用 `streamLock_` 保护 `streamMap_`、`requestLock_` 保护 `requestMap_`（`stream_operator_vdi_impl.h:81,84`），避免一把大锁导致帧回调阻塞 capture 控制。
- **禁止**跨进程持有裸指针：VDI 回调对象一律用 `OHOS::sptr<>` 持有；`CameraHostVdiImpl::deviceBackup_` 用 `std::map<string, sptr<ICameraDeviceVdi>>` 保活远端对象（`camera_host_vdi_impl.h:67`）。

## 资源与生命周期管理
- **必须**在 `~CameraHostService` 调用 `HdfCloseVdiLoaderList` 释放所有 `HdfVdiObject`（`camera_host_service.cpp:147`），每个 loader 调 `HdfCloseVdi` 后置 nullptr。
- **必须**为 VDI 回调注册死亡监听：`ICameraHostVdi::SetCallback` 默认实现创建 `CameraHostCallBackDeathRecipient`，远端死亡触发 `CloseAllCameras`（`icamera_host_vdi.h:47`），防止句柄泄漏。
- **禁止**在 VDI/HAL 层持有 Buffer 跨流生命周期：buffer 经 `IPort::DeliverBuffer` 在节点链中传递，下游 `ReturnBuffer` 归还池（`buffer_pool.h:43`）；`BufferManager::bufferPoolMap_` 用 `weak_ptr<IBufferPool>` 避免池泄漏（`buffer_manager.h:48`）。
- **必须**用 RAII 包裹稳定性检测：每个 HDI 方法栈首构造 `CameraHalHicollie cameraHalHicollie("<name>")`（如 `camera_host_service.cpp:43,175`），作用域结束自动上报耗时与卡顿。

## 接口与 ABI 契约
- **禁止**修改 HDI/VDI 方法签名、参数顺序、枚举取值、`sequenceable`（`buffer_handle`/`buffer_producer`/`map_data`）字段顺序；结构体字段只允许末尾追加，否则跨进程反序列化错位（AGENTS.md §2.2）。
- **禁止**手改 `hdi-gen` 生成物（`*_proxy.*`、生成 headers、构建目录 stub）；本仓 `interfaces/hdi_passthrough/*_stub.h`、`interfaces/hdi_ipc/utils/*_stub.*` 为手写兼容层，可维护（AGENTS.md §2.2）。
- **禁止**变更 `hisysevent.yaml` 的 domain（`CAMERA_HAL`）与事件名（`CAMERA_HAL_ERR`/`CAMERA_HAL_PERFORMANCE`/`CAMERA_HAL_STATISTIC`）；日志 domain 固定 `0xD002513`（`camera.h:57`），变更需 DFX 评审（AGENTS.md §2.5）。

## 构建与特性开关
- **禁止**在 `camera.gni` 同时启用板载 VDI 与通用 USB VDI；`drivers_peripheral_camera_feature_usb` 默认 `false`（`camera.gni:44`），改默认值属 Ask-before（AGENTS.md §2.3）。
- **必须**保持 `bundle.json` 的 `features`/`deps`/`inner_kits` 与 `camera.gni`、各 `BUILD.gn` 一致；新增 `declare_args` 必须同步加入 `bundle.json component.features`（AGENTS.md §2.3）。
- **必须**改动公共库后同时构建两个开关分支（默认 + `feature_usb=true`），否则 USB 分支未编译问题漏到目标产品（AGENTS.md §2.8）。

## 日志与隐私
- **必须**使用 `CAMERA_LOGE/W/I/V/D` 宏（`camera.h:73-77`），自动附带 `__FUNCTION__` 与 `HDF_LOG_TAG=camera_hdi_service`、`LOG_DOMAIN=0xD002513`。
- **禁止**在日志、dump、测试输出中包含图像内容或可识别用户信息；相机采集数据属敏感数据（AGENTS.md §2.4）。dump 产物（`.yuv`/`.jpeg`/`.meta`）验证后必须清理，不得入库。
