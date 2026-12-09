# motion API实体知识

按API组组织，每组一张五维表：**接口定义、语义与场景、规格与约束、知识关联、代码与符号**。路径相对仓根；涉及的运行机制细节见 [../knowledge/](../knowledge/)（本仓暂无knowledge目录），本页聚焦"对外契约"。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498`。API分组与总览见 [api-inventory.md](api-inventory.md)；只摘录本模块**对外承诺**的方法，内部辅助函数不入本页。

## HDI Motion服务实现（MotionIfService）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `hdi_service/motion_if_service.h`（`libmotion_interface_service_1.1`，`hdi_service/BUILD.gn`）；驱动注册 `hdi_service/motion_if_driver.cpp`（`libmotion_driver`） |
| 关键方法 | `int32_t EnableMotion(int32_t motionType)` 使能指定动作类型检测；`int32_t DisableMotion(int32_t motionType)` 去使能；`int32_t Register(const sptr<IMotionCallback> &callbackObj)` 注册数据回调；`int32_t Unregister(const sptr<IMotionCallback> &callbackObj)` 注销回调；`int32_t SetMotionConfig(int32_t motionType, const std::vector<uint8_t>& data)` 设置动作配置（v1_1新增，data承载 `WaveParam` 等参数）；`int32_t Init()` 初始化（委托VDI `InitMotion`）；C入口 `MotionInterfaceImplGetInstance`（`hdi_service/motion_if_service.cpp`）创建并初始化实例 |
| 数据类型 | 动作类型枚举 `HdfMotionTypeTag`（跨仓 `drivers/interface/motion/v1_0/MotionTypes.idl` 与 `drivers/interface/motion/v1_1/MotionTypes.idl`）；事件结构 `HdfMotionEvent`（motion/result/status/datalen/data[]）；波形参数 `WaveParam`（v1_1，waveFrequency/waveAmplitude/isUseGyroscope）；`HDF_MOTION_TYPE_SECTION = 1000`（`hdi_service/motion_if_service.cpp`）划分标准类型与扩展类型边界 |
| 获取方式 | HDF驱动框架经 `HdfMotionInterfaceDriverBind`（`hdi_service/motion_if_driver.cpp`）调用 `IMotionInterface::Get(true)` 取得 `MotionIfService` 实例，再由 `ObjectCollector` 注册stub对象；上层消费方经 proxy 调用 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 本服务是HDI stub侧实现：接收proxy的IPC请求，校验后委托VDI实现执行实际动作检测。`EnableMotion`/`DisableMotion`/`SetMotionConfig` 返回值是VDI执行结果（同步），`Register`/`Unregister` 返回VDI受理结果；动作数据经回调异步上报，返回成功≠已产生检测数据 |
| 典型调用流程 | 上层proxy → IPC到stub（`MotionInterfaceDriverDispatch`）→ `MotionIfService` 方法 → 校验callingPid与motionType → `StartTrace` → 委托 `motionVdiImpl_` 调用 → `FinishTrace` → 返回VDI结果 |
| 前置条件 | `MotionIfService` 构造时已成功 `HdfLoadVdi("libhdi_motion_impl.z.so")` 并取得 `motionVdiImpl_`（VDI版本须为1）；`Init()` 已执行成功；调用方进程pid > 0（`HdfRemoteGetCallingPid` 校验） |
| 后置状态 | `EnableMotion` 成功后VDI开始检测指定动作；`Register` 成功后回调对象被VDI持有，后续 `OnDataEventVdi` 会触发回调；`Unregister` 成功后回调不再被触发；构造函数中VDI加载失败仅记日志不抛异常，后续方法调用返回 `HDF_FAILURE` |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无 `ohos.permission.*` 声明；IPC入口校验 `HdfRemoteGetCallingPid() > 0`（`hdi_service/motion_if_service.cpp` 各方法入口），pid非法返回 `HDF_FAILURE` |
| 错误码 | 使用HDF公共错误码（`hdf_base.h`）：`HDF_SUCCESS`（0）成功；`HDF_FAILURE`（-1）VDI未加载或执行失败；`HDF_ERR_INVALID_PARAM` motionType校验失败。motionType校验规则（`CheckMotionType`）：`motionType > 1000`（扩展区）直接通过；`HDF_MOTION_TYPE_PICKUP <= motionType < HDF_MOTION_TYPE_MAX` 通过；其余返回 `HDF_ERR_INVALID_PARAM` |
| 线程与并发 | 方法在HDF驱动线程（IPC分发线程）执行；`StartTrace`/`FinishTrace`（`HITRACE_TAG_HDF`）包裹VDI调用；VDI实现的线程安全性由厂商库保证（本仓不约束） |
| 容量与配额 | 本仓无数量上限与频率限制；VDI侧配额由厂商库决定 |
| 稳定性等级 | HDI版本化（v1_0 @since 3.2、v1_1 @since 4.0），IDL方法签名禁删改，新方法追加；详见 [api-conventions.md](api-conventions.md) |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | HDF驱动框架（`HdfDriverEntry` 注册、`HdfLoadVdi` 加载机制）；跨仓 `drivers/interface/motion` IDL（生成proxy/stub/headers）；`hdf_core`、`ipc`、`hilog`、`hitrace` |
| 下游影响 | 调用委托至VDI实现（`libhdi_motion_impl.z.so`）；动作数据经 `IMotionCallback::OnDataEvent` 异步上报至上层MSDP服务 |
| 平级关联 | VDI Motion接口（本仓 `interfaces/v1_0/imotion_interface_vdi.h`）是本服务的委托目标；VDI Motion回调（本仓 `interfaces/v1_0/imotion_callback_vdi.h`）是回调适配的反向通道 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `hdi_service/motion_if_service.h`；IDL契约 `drivers/interface/motion/v1_0/IMotionInterface.idl`、`drivers/interface/motion/v1_1/IMotionInterface.idl` |
| 实现入口 | `hdi_service/motion_if_service.cpp`（`MotionIfService` 类、`MotionInterfaceImplGetInstance` C入口）；驱动注册 `hdi_service/motion_if_driver.cpp`（`HdfMotionInterfaceDriverBind`、`g_motioninterfaceDriverEntry`） |
| IPC接口码/协议 | IPC码由hdi-gen从IDL生成（proxy/stub），本仓无手写接口码枚举；stub分发经 `MotionInterfaceDriverDispatch` → `stub->SendRequest` |
| 测试参考 | `test/unittest/hdi/hdf_motion_hdi_test.cpp`（主用例集，`HdfMotionTest`）；`test/unittest/hdi/hdi_motion_test.cpp`（补充用例集，`HdfMotionTestAdditional`）；`test/fuzztest/motion_fuzzer/motion_fuzzer.cpp`（fuzz，经 `MotionInterfaceStub` 直接分发）；`test/benchmark/motion_benchmark_test.cpp`（benchmark） |

## VDI Motion接口（IMotionInterfaceVdi）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/v1_0/imotion_interface_vdi.h`（`libmotion_vdi_config` 仅导出include路径 `interfaces/v1_0`，`hdi_service/BUILD.gn`）；命名空间 `OHOS::HDI::Motion::V1_1` |
| 关键方法 | `virtual int32_t InitMotion()` 初始化动作检测；`virtual int32_t EnableMotion(int32_t motionType) = 0` 使能；`virtual int32_t DisableMotion(int32_t motionType) = 0` 去使能；`virtual int32_t RegisterMotionCallback(const sptr<IMotionCallbackVdi> cb) = 0` 注册回调；`virtual int32_t UnregisterMotionCallback(const sptr<IMotionCallbackVdi> cb) = 0` 注销回调；`virtual int32_t SetMotionConfig(int32_t motionType, const std::vector<uint8_t>& data) = 0` 设置配置 |
| 数据类型 | `WrapperMotionVdi`（`struct HdfVdiBase base` + `IMotionInterfaceVdi *motionModule`）——VDI加载入口结构；宏 `HDI_MOTION_VDI_LIBNAME` = `"libhdi_motion_impl.z.so"`（VDI实现库文件名） |
| 获取方式 | `MotionIfService::GetMotionVdiImpl`（`hdi_service/motion_if_service.cpp`）调用 `HdfLoadVdi(HDI_MOTION_VDI_LIBNAME)` → `HdfGetVdiVersion` 校验版本==1 → `reinterpret_cast<WrapperMotionVdi*>` 取得 `motionModule` 指针 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | 这是厂商实现契约：厂商在 `libhdi_motion_impl.z.so` 中实现 `IMotionInterfaceVdi`，通过 `WrapperMotionVdi` 暴露给HDI服务层。本仓HDI服务是VDI的调用方，不实现此接口 |
| 典型调用流程 | `MotionIfService` 构造 → `HdfLoadVdi` → 校验版本 → 取 `motionModule` → 后续每个HDI方法委托 `motionModule->XxxMotion()` |
| 前置条件 | VDI实现库 `libhdi_motion_impl.z.so` 已存在并被部署；VDI版本号为1（`HdfGetVdiVersion` 返回1） |
| 后置状态 | VDI实现持有回调引用并在动作发生时回调 `OnDataEventVdi`；`InitMotion` 后VDI进入可工作状态 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | VDI实现库由产品集成方提供，加载由HDF框架的 `HdfLoadVdi` 机制完成，无额外权限声明 |
| 错误码 | VDI实现返回HDF公共错误码（`HDF_SUCCESS`/`HDF_FAILURE`/`HDF_ERR_INVALID_PARAM`）；本仓不定义VDI专属错误码 |
| 线程与并发 | VDI实现的线程模型由厂商决定；本仓HDI服务在IPC分发线程同步调用VDI方法 |
| 容量与配额 | 无本仓级配额；VDI实现的回调数量上限由厂商库决定 |
| 稳定性等级 | 需跨仓同步（VDI契约）：头文件位于 `interfaces/v1_0/`，变更需厂商实现库同步；`WrapperMotionVdi` 结构体布局是二进制契约，禁止改字段顺序 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | HDF VDI加载机制（`HdfLoadVdi`/`HdfGetVdiVersion`/`HdfCloseVdi`，来自 `hdf_load_vdi.h`）；`HdiBase` 基类 |
| 下游影响 | VDI实现完成实际传感器数据采集与动作识别，检测结果经 `IMotionCallbackVdi::OnDataEventVdi` 上报 |
| 平级关联 | HDI Motion服务实现（本仓 `hdi_service/`）是此VDI接口的唯一调用方；VDI Motion回调（`imotion_callback_vdi.h`）是VDI上报数据的回调契约 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/v1_0/imotion_interface_vdi.h`（类 `IMotionInterfaceVdi`、结构体 `WrapperMotionVdi`、宏 `HDI_MOTION_VDI_LIBNAME`） |
| 实现入口 | 厂商实现库 `libhdi_motion_impl.z.so`（不在本仓）；本仓调用方 `hdi_service/motion_if_service.cpp` 的 `GetMotionVdiImpl` |
| IPC接口码/协议 | 无（VDI是进程内C++虚函数调用，非IPC） |
| 测试参考 | `test/unittest/hdi/hdf_motion_hdi_test.cpp`（间接覆盖VDI路径：经HDI服务调用VDI实现） |

## VDI Motion回调（IMotionCallbackVdi）

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `interfaces/v1_0/imotion_callback_vdi.h`（`libmotion_vdi_config`，同VDI接口）；命名空间 `OHOS::HDI::Motion::V1_1` |
| 关键方法 | `virtual int32_t OnDataEventVdi(const HdfMotionEventVdi& eventVdi) = 0` 接收动作检测事件；`virtual sptr<IRemoteObject> HandleCallbackDeath() = 0` 处理回调死亡 |
| 数据类型 | `HdfMotionEventVdi`（int32_t motion/result/status/datalen + `std::vector<int32_t> data`）——VDI侧事件结构；`IMotionCallbackVdi` 继承 `HdiBase` |
| 获取方式 | 由HDI服务层创建适配对象 `MotionCallbackVdi`（`hdi_service/motion_callback_vdi.h`），包装上层 `IMotionCallback` 后传给VDI实现 |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | VDI实现通过此回调将检测到的动作事件上报给HDI服务层；`OnDataEventVdi` 是数据通道，`HandleCallbackDeath` 用于VDI感知回调对象存活状态 |
| 典型调用流程 | VDI检测到动作 → 调用 `OnDataEventVdi(eventVdi)` → `MotionCallbackVdi::OnDataEventVdi` 将 `HdfMotionEventVdi` 字段拷贝到IDL生成的 `HdfMotionEvent` → 调用上层 `IMotionCallback::OnDataEvent(event)` |
| 前置条件 | 上层已通过 `Register` 注册回调，HDI服务已将适配后的 `MotionCallbackVdi` 传给VDI实现 |
| 后置状态 | 事件数据透传至上层消费者；返回值非 `HDF_SUCCESS` 仅记日志不影响后续上报 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无 |
| 错误码 | `OnDataEventVdi` 返回HDF公共错误码；`motionCallback_` 为空时返回 `HDF_FAILURE`；上层回调返回非 `HDF_SUCCESS` 时仅记日志 |
| 线程与并发 | 由VDI实现在其检测线程回调；`MotionCallbackVdi` 持有 `sptr<IMotionCallback>` 引用计数管理生命周期 |
| 容量与配额 | 无本仓级配额 |
| 稳定性等级 | 需跨仓同步（VDI契约）：`HdfMotionEventVdi` 结构体字段顺序是二进制契约，禁止中间插入字段 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `HdiBase` 基类；`refbase.h`（`sptr` 引用计数） |
| 下游影响 | 事件经适配后透传至IDL生成的 `IMotionCallback::OnDataEvent`，最终到达上层MSDP服务 |
| 平级关联 | VDI Motion接口（`imotion_interface_vdi.h`）的 `RegisterMotionCallback`/`UnregisterMotionCallback` 接收此回调对象；IDL侧 `IMotionCallback`（跨仓 `drivers/interface/motion/v1_0/IMotionCallback.idl`）是上层对应的回调契约 |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `interfaces/v1_0/imotion_callback_vdi.h`（类 `IMotionCallbackVdi`、结构体 `HdfMotionEventVdi`） |
| 实现入口 | 适配实现 `hdi_service/motion_callback_vdi.cpp`（类 `MotionCallbackVdi`，`OnDataEventVdi`/`HandleCallbackDeath`） |
| IPC接口码/协议 | 无（进程内C++虚函数调用） |
| 测试参考 | `test/unittest/hdi/motion_callback_impl.h`（测试侧 `MotionCallbackImpl` 实现IDL的 `IMotionCallback`，验证回调链路） |

## 配置声明与特性开关

### 接口定义

| 子维度 | 内容 |
|---|---|
| 头文件与目标库 | `motion.gni`（GN配置，被 `BUILD.gn` 与 `hdi_service/BUILD.gn` import）；`bundle.json`（部件清单） |
| 关键方法 | declare_args 段定义3个变量：`drivers_peripheral_motion_feature_community`（默认true，社区版构建标记）、`drivers_peripheral_motion_feature_model`（默认false，控制测试目标构建——为true时 `test/BUILD.gn` 才加入benchmark/fuzz/unittest）、`motion_c_utils_enable`（默认true，依赖 `global_parts_info.commonlibrary_c_utils` 是否存在） |
| 数据类型 | `bundle.json` 声明2个features（`drivers_peripheral_motion_feature_model`、`drivers_peripheral_motion_feature_community`）；`adapted_system_type` = `["standard", "small"]`；`inner_kits` 导出 `//drivers/peripheral/motion/hdi_service:libmotion_vdi_config` |
| 获取方式 | 构建系统解析 `motion.gni`（经 `import("motion.gni")`）与 `bundle.json` |

### 语义与场景

| 子维度 | 内容 |
|---|---|
| 接口语义 | `motion.gni` 控制编译期特性；`bundle.json` 声明部件元数据与依赖。`drivers_peripheral_motion_feature_model` 是测试门控开关——默认false意味着默认构建不含测试目标 |
| 典型调用流程 | GN加载 `motion.gni` → `declare_args` 设默认值 → `BUILD.gn` import后引用变量 → `bundle.json` features与gni声明须一致 |
| 前置条件 | 产品构建配置可覆盖 `declare_args` 默认值 |
| 后置状态 | `motion_c_utils_enable` 为false时 `hdi_service/BUILD.gn` 不加 `c_utils:utils` 依赖；`drivers_peripheral_motion_feature_model` 为true时测试目标纳入构建 |

### 规格与约束

| 子维度 | 内容 |
|---|---|
| 权限与授权 | 无 |
| 错误码 | 无 |
| 线程与并发 | 无（编译期配置） |
| 容量与配额 | `bundle.json` 声明 `rom` = "650KB"、`ram` = "7600KB" |
| 稳定性等级 | 自由演进（仓内可变更），但特性开关翻转需同步 `bundle.json` features列表 |

### 知识关联

| 子维度 | 内容 |
|---|---|
| 上游依赖 | `global_parts_info.commonlibrary_c_utils`（决定 `motion_c_utils_enable`）；OpenHarmony构建系统（`build/ohos.gni`） |
| 下游影响 | `drivers_peripheral_motion_feature_model` 门控 `test/BUILD.gn` 的所有测试目标；`motion_c_utils_enable` 影响是否引入 `c_utils:utils` 依赖 |
| 平级关联 | 与跨仓 `drivers/interface/motion/bundle.json` 对应（接口仓与实现仓的配置应版本对齐） |

### 代码与符号

| 子维度 | 内容 |
|---|---|
| 接口定义 | `motion.gni`；`bundle.json` |
| 实现入口 | `BUILD.gn`（import `motion.gni`）；`hdi_service/BUILD.gn`（import `motion.gni`）；`test/BUILD.gn`（import `motion.gni`） |
| IPC接口码/协议 | 无 |
| 测试参考 | `test/BUILD.gn`（`hdf_test_motion` group 在 `drivers_peripheral_motion_feature_model` 为true时才含测试deps） |
