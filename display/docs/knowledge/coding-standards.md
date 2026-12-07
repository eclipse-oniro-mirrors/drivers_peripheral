# 编码铁律

## VDI 动态加载与库选择
- **禁止**在 HDI service 层硬编码硬件操作逻辑或直接调用 DRM/GBM API，**采用**通过 `dlopen`/`dlsym` 加载 VDI 库并将调用转发到 `vdiAdapter_`（Composer）或 `vdiImpl_`（Buffer）。`DisplayComposerService::LoadVdiSo`（`composer/hdi_service/src/display_composer_service.cpp:312`）优先加载 `COMPOSER_VDI_DEFAULT_LIBRARY_ENABLE` 宏控制的默认库，失败后回退到厂商库 `DISPLAY_COMPOSER_VDI_LIBRARY`（`libdisplay_composer_vdi_impl.z.so`）。Buffer 侧同样逻辑见 `AllocatorService::LoadVdi`（`buffer/hdi_service/src/allocator_service.cpp:75`）。加载后必须逐项校验 `dlsym` 返回非空（`LoadVdiAdapter` 中 30+ 项 `CHECK_NULLPOINTER_RETURN_VALUE`），缺失任何关键函数指针即返回 `HDF_FAILURE`。

## 错误处理与空指针检查
- **禁止**在未校验 `vdiAdapter_`/`vdiImpl_`/`cacheMgr_` 为非空的情况下调用其方法，**采用** `CHECK_NULLPOINTER_RETURN_VALUE` 宏（`hal/disp_common.h:26`）在每次调用前检查并返回 `HDF_FAILURE`。**禁止**忽略 VDI 调用返回值，**采用** `DISPLAY_CHK_RETURN` 宏（`hal/disp_common.h:40`）检查返回值并在失败时记录日志后返回错误码。对于部分可选 VDI 接口（如 `GetPanelPowerStatus`、`RegSeamlessChangeCallback`），当 `vdiAdapter_` 对应函数指针为空时返回 `HDF_ERR_NOT_SUPPORT` 而非 `HDF_FAILURE`，允许上层优雅降级（`display_composer_service.cpp:529`）。

## 并发模型
- **禁止**在未持锁的情况下读写跨线程共享的可变状态。具体规则：
  - `DisplayComposerDriverDispatch` 必须在 `pthread_rwlock_rdlock(&g_rwLock)` 保护下访问 `hdfDisplayComposerHost`，release 时通过 `pthread_rwlock_wrlock` 置 `g_stop = true`（`composer/hdi_service/src/display_composer_driver.cpp:67`）。
  - `cmdResponserMap_` 的所有读写必须在 `g_respMapMutex`（`std::shared_mutex`）保护下进行，读操作用 `shared_lock`，写操作用 `unique_lock`（`composer/hdi_service/src/display_composer_service.cpp:44`）。热插拔线程（`PrepareParallelResponser`）与 IPC 线程（`InitSMQInfo`/`GetResponser`）并发访问此 map。
  - `HdiSession::mHotPlugCallBacks` 必须在 `mHotPlugCbMutex` 保护下访问，因为注册线程的 `emplace` 可能触发 `unordered_map` rehash，导致 netlink 线程迭代器失效（UAF）（`composer/vdi_base/include/hdi_session.h:76`）。
  - `GetHalFuncs` 的惰性初始化必须通过 `g_halFuncsMutex`（`pthread_mutex_t`）序列化，不得使用无锁 DCL（`hal/disp_hal.c:194`）。
  - `cbMutex_`（`std::mutex`）保护所有回调指针（`hotPlugCb_`、`vBlankCb_`、`modeCb_` 等）的注册与读取（`composer/hdi_service/include/display_composer_service.h:148`）。

## 资源生命周期
- **禁止**在 `NativeBuffer` 引用计数未归零时释放底层 `BufferHandle`，**采用** `NativeBuffer::SetBufferHandle` 注册 lambda 析构回调，在引用计数归零时自动调用 `FreeMemVdi`（`buffer/hdi_service/src/allocator_service.cpp:168`）。**禁止**在 `AllocatorService`/`MapperService` 析构时先 `dlclose` 再 `destroyVdi_`，**采用**先调用 `destroyVdi_(vdiImpl_)` 释放 VDI 实例（可能需访问 SO 符号），再 `dlclose(libHandle_)`（`buffer/hdi_service/src/allocator_service.cpp:62`）。`DisplayComposerService::ExitService` 必须先 `delete vdiAdapter_` 再 `dlclose`（`composer/hdi_service/src/display_composer_service.cpp:94`）。

## 特性开关同步
- **禁止**修改 `display_config.gni` 中的 `declare_args()` 开关默认值而不同步 `display_defines` 宏列表和 `bundle.json` 的 `features` 数组。`display_config.gni:22-41` 中每个开关都对应 `display_defines` 中的条件编译宏（如 `DISPLAY_COMMUNITY`、`COMPOSER_VDI_DEFAULT_LIBRARY_ENABLE`、`BUFFER_VDI_DEFAULT_LIBRARY_ENABLE`、`DISPLAY_HICOLLIE_ENABLE`、`DISPLAY_P7885`）。`bundle.json:18-24` 的 `features` 数组必须与 `declare_args()` 一一对应（当前 5 个开关）。**特别注意**：`drivers_peripheral_display_hicollie_enable` 在非 community 构建中被强制设为 true（`display_config.gni:36`），即使源码默认值为 false；不得在 community 构建中手动启用 HiCollie。

## 版本兼容
- **禁止**仅在单一版本中引入新能力而忽略其他活跃版本。Composer v1_0–v1_5 和 Buffer v1_0–v1_4 全部参与构建（`composer/hdi_service/include/display_composer_service.h:20-36` 引入 v1_1 至 v1_6 的头文件）。跨版本交互必须通过版本化库显式选择。新增接口需同步所有活跃版本的 IDL 定义。

## IPC 与 FD 传递
- **禁止**在 IPC 边界直接传递裸 `int32_t` fd 而不包装为 `HdifdParcelable`/`HdifdInfo`。`GetDisplayReleaseFence` 将 VDI 返回的 `int32_t` fd 列表包装为 `sptr<HdifdParcelable>`（`composer/hdi_service/src/display_composer_service.cpp:664`）；`SetVirtualDisplayBuffer` 从 `HdifdParcelable` 提取 fd 后传递给 VDI（`display_composer_service.cpp:704`）。`BufferHandle*` 通过 `NativeBuffer::GetBufferHandle()` 获取后传递给 VDI 层。

## 日志与追踪
- **禁止**使用未定义的 `LOG_TAG`/`LOG_DOMAIN`，每个源文件在 include 后通过 `#undef LOG_TAG` / `#define LOG_TAG` 和 `#undef LOG_DOMAIN` / `#define LOG_DOMAIN` 设置（如 `composer/hdi_service/src/display_composer_service.cpp:30`，domain `0xD002515`）。关键路径使用 `DISPLAY_TRACE`（`HdfTrace`）标记函数入口（`display_composer_service.cpp:36`）。Buffer 分配使用 `HITRACE_METER_FMT(HITRACE_TAG_HDF, ...)` 标记调用方 PID（`allocator_service.cpp:137`）。分配失败使用静态计数器避免日志洪泛（`allocMemErrorCount % HDF_BUFFER_MAX_ERROR_COUNT`，`allocator_service.cpp:148`）。

## HAL 层职责边界
- **禁止**在 `hal/` 目录中编写框架业务逻辑（如图层合成策略、缓冲区缓存管理、回调分发），**采用**仅封装对内核 HDF 显示驱动的 `HdfIoServiceBind` + `Dispatch` 调用。`disp_hal.c` 中的 `DispCmdSend` 仅负责构造 `HdfSBuf`、发送命令、回收资源（`hal/disp_hal.c:26`）。`hal/default/` 下的 `display_layer.c`/`display_gralloc.c`/`display_gfx.c` 仅实现旧版 C API 函数表。

## 安全与内存安全
- **禁止**使用不安全的字符串操作函数，**采用** `securec.h` 提供的 `memcpy_s`/`memset_s`/`sprintf_s`（`hal/disp_hal.c:83`、`hal/disp_hal.c:208`、`buffer/hdi_service/src/allocator_service.cpp:120`）。`AllocatorService::WriteAllocPidToDma` 中 `sprintf_s` 结果需检查返回值后再 `ioctl`（`allocator_service.cpp:120`）。`ExtDataHandle` 使用 `__attribute__((__packed__))` 防止结构体填充（`interfaces/include/display_type.h:677`）。
