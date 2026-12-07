# 编码铁律

## 并发模型
- **禁止**在未持有 `LightDevice.mutex` 时调用 `SendLightMsg` 或读写 `lightInfoEntry`。`OnLight`/`OffLight`/`OnMultiLights`/`GetLightInfo` 均须在 `OsalMutexLock`/`OsalMutexUnlock` 保护区内操作 `ioService->dispatcher->Dispatch` 与 sbuf（依据：`hal/src/light_controller.c:145,213,292,352`）。灯光 ioService 是进程内共享单例，并发 dispatch 会导致 sbuf 读写交错与硬件状态不一致。
- **禁止**跨线程持有 `LightDevice.mutex` 等待底层驱动回调。`SendLightMsg` 是同步 dispatch（`light_controller.c:71`），持锁期间底层驱动不应反向回调上层，否则死锁。

## 错误处理
- **禁止**跳过 `OnLightValidityJudgment` / `OnMultiLightsValidityJudgment` 直接下发 IPC。lightId 范围、flashMode 范围、blink 模式下 onTime/offTime 为 0、count 超过 `MULTI_LIGHT_MAX_NUMBER(48)` 均须在校验阶段拦截并返回对应错误码（`LIGHT_NOT_SUPPORT`/`LIGHT_NOT_FLASH`/`HDF_ERR_INVALID_PARAM`）（依据：`hal/src/light_controller.c:176-195,260-278`）。
- **禁止**忽略 sbuf 分配失败。`HdfSbufObtainDefaultSize`/`HdfSbufObtain` 返回 NULL 时须立即释放 mutex 并返回 `HDF_FAILURE`，不得继续写入（依据：`hal/src/light_controller.c:147,216,295`）。
- **禁止**在错误分支遗漏 `HdfSbufRecycle`。每个 sbuf 分配后，所有返回路径（成功与失败）都必须 recycle，否则内核 sbuf 资源泄漏（依据：`hal/src/light_controller.c:156,162,167,224,231,238,247,303,317,330,363,370,379`）。
- **禁止**为通过测试删除 `HDF_LOGE` 诊断日志。错误分支的日志是故障定位依据（AGENTS.md 禁止事项）。

## 内存安全
- **禁止**用 `strcpy` 替代 `strcpy_s` 复制 `lightName`。`lightName` 目标大小 `NAME_MAX_LEN=16`，必须用 `strcpy_s` 并检查返回值 `EOK`（依据：`hal/src/light_controller.c:110`，`hdi_impl/light_interface_impl.cpp:69`）。
- **禁止**在 `ReadLightInfo` 释放 `lightInfoEntry` 后不置 NULL 再重新分配。`OsalMemFree` 后必须 `priv->lightInfoEntry = NULL`，避免悬垂指针（依据：`hal/src/light_controller.c:91-93`）。
- **禁止**在 `GetLightInfo` 缓存返回后继续访问底层 sbuf。初次查询成功后 `lightInfoEntry` 被缓存，后续调用直接返回（`lightNum > 0` 分支），不应再触发 sbuf 读取（依据：`hal/src/light_controller.c:139-143`）。
- **禁止**在 `LightInterfaceImpl::TurnOnMultiLights` 中对变长数组 `LightColor lightColor[num]` 不做大小限制。`num` 来自 `colors.size()`，须确保上游已做 `MULTI_LIGHT_MAX_NUMBER` 校验；该处使用 VLA，过大 num 会导致栈溢出（依据：`hdi_impl/light_interface_impl.cpp:118-119`）。

## VDI 加载
- **禁止**不校验 VDI 版本即调用 `lightVdiImpl_`。`HdfGetVdiVersion` 返回值必须等于 1，否则返回 `HDF_FAILURE` 并阻止后续调用（依据：`hdi_service/light_if_service.cpp:52-56`）。
- **禁止**在 `LightIfService` 方法中不检查 `lightVdiImpl_ == nullptr`。构造函数 `GetLightVdiImpl` 可能失败，每个方法入口必须判空（依据：`hdi_service/light_if_service.cpp:70,85,118,149,179`）。
- **禁止**在 `LightIfService` 析构时遗漏 `HdfCloseVdi(vdi_)`。VDI 库通过 `HdfLoadVdi` 加载，必须配对关闭，否则 .so 引用计数泄漏（依据：`hdi_service/light_if_service.cpp:35-40`）。

## 特性开关与构建
- **禁止**翻转 `light.gni` 中 `drivers_peripheral_light_feature_community` / `drivers_peripheral_light_feature_model` / `drivers_peripheral_light_feature_lite_support_test` 默认值而不同步 `bundle.json` features 列表。gni 与 bundle.json 必须一致（依据：`light.gni:1-5`，`bundle.json:15-19`，AGENTS.md Ask-before 规则）。
- **禁止**在 lite 系统（`defined(ohos_lite)`）中引入 VDI/HDI service 逻辑。lite 系统仅构建 `hal:hdi_light`（`BUILD.gn:15-18`），无 IPC 框架。
- **禁止**在 `community=false` 时依赖 `libhdi_light_impl.z.so`。community 关闭时 `libhdi_light_impl` 不构建（`BUILD.gn:22-24`），`HdfLoadVdi` 会加载失败。
- **禁止**移除 `branch_protector_ret = "pac_ret"` 编译选项。所有共享库（`hdi_light`、`liblight_driver`、`liblight_interface_service_1.0`、`libhdi_light_impl`）均开启 PAC 返回地址保护（依据：各 BUILD.gn）。

## 错误码语义
- **必须**按 `light_type.h` 的 `LightStatus` 枚举返回错误码：`LIGHT_SUCCESS(0)`、`LIGHT_NOT_SUPPORT(-1)`（lightId 不支持）、`LIGHT_NOT_FLASH(-2)`（闪烁设置不支持）、`LIGHT_NOT_BRIGHTNESS(-3)`（亮度不支持）（依据：`interfaces/include/light_type.h:54-63`）。
- **必须**在 `TurnOnLight` 的 doc 注明返回值含义（`light_if.h:77-80`）。上层依赖负值判断失败原因，错误码语义变更需评估下游 battery_manager 兼容性。

## 字段转换
- **禁止**在 `LightIfService` 与 `LightInterfaceImpl` 之间遗漏 `HdfLightEffect` ↔ `HdfLightEffectVdi` 字段复制。两者是镜像结构但属于不同命名空间（IDL 生成 vs VDI 本地定义），必须逐字段复制 rgbColor(w+r+g+b) 与 flashEffect(flashMode+onTime+offTime)（依据：`hdi_service/light_if_service.cpp:123-133`，`hdi_impl/light_interface_impl.cpp:91-100`）。
- **禁止**依赖两个结构体内存布局一致做 `memcpy`。`HdfLightEffect`（IDL 生成，含 std::string 等）与 `HdfLightEffectVdi`（C 兼容 POD）布局可能不同，必须字段级赋值。
