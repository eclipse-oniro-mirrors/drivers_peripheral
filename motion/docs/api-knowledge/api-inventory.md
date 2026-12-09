# motion API清单

本模块全部对外API面的盘点。本模块覆盖两类API面（HDI服务实现与VDI厂商驱动接口）+ 配置声明面，共4组。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498`。每组的契约详情见 [API实体知识](motion-Api.md)；本页只回答"有什么、给谁用、多稳定"。

## API分类总览

| API类别 | 覆盖内容（目录/头文件） | 主要消费者 | 稳定性 | 详细条目 |
|---|---|---|---|---|
| HDI接口（服务实现） | `hdi_service/motion_if_service.cpp`（`MotionInterfaceImplGetInstance`）、`hdi_service/motion_if_driver.cpp`（`motion_service` 驱动注册） | 上层MSDP服务经 `drivers/interface/motion` IDL生成的proxy调用 | HDI版本化 | HDI Motion服务实现 |
| Inner API（VDI厂商驱动接口） | `interfaces/v1_0/imotion_interface_vdi.h`、`interfaces/v1_0/imotion_callback_vdi.h` | 厂商Motion检测实现库（`libhdi_motion_impl.z.so`） | 需跨仓同步（VDI契约） | VDI Motion接口 |
| HDI接口（IDL定义，跨仓） | `drivers/interface/motion/v1_0/`、`drivers/interface/motion/v1_1/`（IDL源文件） | proxy/stub由hdi-gen生成；本仓是stub实现方 | HDI版本化 | HDI Motion服务实现 |
| 配置声明格式 | `motion.gni`（2个特性开关）、`bundle.json`（组件清单） | 构建系统、产品配置 | 自由演进（仓内可变更，特性开关翻转需同步bundle.json） | 配置声明与特性开关 |

## 各API面明细

### 1. HDI接口（服务实现）

本仓是 `drivers/interface/motion` IDL 的服务端实现方。proxy/stub由hdi-gen工具从跨仓IDL生成，本仓提供stub侧的服务对象与HDF驱动注册。

| 实现文件 | 库（BUILD.gn目标） | 接口组/类 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `hdi_service/motion_if_service.cpp` | `libmotion_interface_service_1.1`（`hdi_service/BUILD.gn`） | `MotionIfService`（实现 `IMotionInterface` v1_1） | 提供动作检测使能/去使能/回调注册/配置；通过VDI委托实际检测 | HDI Motion服务实现 |
| `hdi_service/motion_if_driver.cpp` | `libmotion_driver`（`hdi_service/BUILD.gn`） | `HdfDriverEntry`（`moduleName` = `motion_service`） | HDF驱动注册入口，Bind时创建stub对象 | HDI Motion服务实现 |

### 2. HDI接口（IDL定义，跨仓）

IDL源文件由接口团队维护，本仓不修改；此处仅登记归属与版本。proxy/stub头文件由hdi-gen生成后供本仓include。

| IDL文件（跨仓 `drivers/interface/motion`） | 版本 | 服务端实现 | 客户端形态 | 条目 |
|---|---|---|---|---|
| `drivers/interface/motion/v1_0/IMotionInterface.idl` | 1.0（@since 3.2） | 本仓 `MotionIfService` | `libmotion_proxy_1.0`（生成库） | HDI Motion服务实现 |
| `drivers/interface/motion/v1_0/IMotionCallback.idl` | 1.0（@since 3.2） | 本仓 `MotionCallbackVdi` 适配 | `IMotionCallback`（生成头） | HDI Motion服务实现 |
| `drivers/interface/motion/v1_0/MotionTypes.idl` | 1.0（@since 3.2） | 本仓引用 `HdfMotionEvent`/`HdfMotionTypeTag` | 生成类型头 | HDI Motion服务实现 |
| `drivers/interface/motion/v1_1/IMotionInterface.idl` | 1.1（@since 4.0） | 本仓 `MotionIfService`（扩展 `SetMotionConfig`） | `libmotion_proxy_1.1`（生成库，`proxy_deps` 指向v1_0） | HDI Motion服务实现 |
| `drivers/interface/motion/v1_1/MotionTypes.idl` | 1.1（@since 4.0） | 本仓引用 `WaveParam`、扩展 `HdfMotionTypeTag` | 生成类型头 | HDI Motion服务实现 |

### 3. Inner API（VDI厂商驱动接口）

VDI（Vendor Driver Interface）是本仓暴露给厂商Motion检测实现库的C++接口契约。`MotionIfService` 在构造时通过 `HdfLoadVdi` 加载 `libhdi_motion_impl.z.so`，取得 `IMotionInterfaceVdi*` 并委托所有动作检测调用。厂商实现此接口并打包为 `.z.so`。

| 头文件 | 库（BUILD.gn目标） | 接口组/类 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `interfaces/v1_0/imotion_interface_vdi.h` | `libmotion_vdi_config`（`hdi_service/BUILD.gn`，仅导出include路径） | `IMotionInterfaceVdi`（命名空间 `V1_1`） | 厂商实现：初始化/使能/去使能/注册回调/设置配置 | VDI Motion接口 |
| `interfaces/v1_0/imotion_callback_vdi.h` | 同上 | `IMotionCallbackVdi` + `HdfMotionEventVdi` | 厂商回调：上报动作检测事件 | VDI Motion回调 |

### 4. 配置声明与特性开关

| 格式 | 典型文件位置 | 声明对象 | 解析方 | 条目 |
|---|---|---|---|---|
| GN declare_args | `motion.gni` | `drivers_peripheral_motion_feature_community`、`drivers_peripheral_motion_feature_model`、`motion_c_utils_enable` | 构建系统（GN） | 配置声明与特性开关 |
| 部件清单 JSON | `bundle.json` | 组件名、subsystem、features、deps、inner_kits、adapted_system_type | 构建系统（bundle.json解析） | 配置声明与特性开关 |
| versionscript | `hdi_service/libmotion_interface_service_1.1.versionscript` | 导出符号 `MotionInterfaceImplGetInstance` | 链接器 | 配置声明与特性开关 |
| versionscript | `hdi_service/libmotion_driver.versionscript` | 导出符号 `driverDesc` | 链接器 | 配置声明与特性开关 |

## 消费者视图

| API面 | 已知主要消费方 | 跨仓同步点（如有） |
|---|---|---|
| HDI服务实现（`MotionInterfaceImplGetInstance`） | HDF驱动框架（经 `HdfDriverEntry` 注册）；上层MSDP服务经proxy调用 | IDL变更需同步 `drivers/interface/motion`；v1_0/v1_1双版本同时构建 |
| VDI厂商驱动接口（`IMotionInterfaceVdi`） | 厂商Motion检测实现库 `libhdi_motion_impl.z.so` | VDI头文件变更需厂商实现库同步；`WrapperMotionVdi` 结构体布局是二进制契约 |
| IDL定义（跨仓） | proxy由上层MSDP服务使用；stub由本仓实现 | `drivers/interface/motion` 的 `IMotionCallback.idl` 仅v1_0定义，v1_1复用，变更影响双版本 |
| 特性开关 | 产品构建配置 | `motion.gni` 与 `bundle.json` features列表必须一致；`motion_c_utils_enable` 依赖 `global_parts_info.commonlibrary_c_utils` |

## 稳定性与变更边界

- **自由演进**：`motion.gni` 特性开关（仓内可变更，但翻转默认值需同步 `bundle.json` features列表）；`hdi_service/` 实现细节（非IDL契约部分）
- **需跨仓同步**：
  - HDI IDL变更（`drivers/interface/motion`）需同步本仓实现与上层消费方miscservices
  - `IMotionCallback.idl` 仅v1_0定义、v1_1通过 `proxy_deps`/`stub_deps` 复用，回调接口变更必须双版本验证
  - VDI头文件（`interfaces/v1_0/`）变更需厂商实现库 `libhdi_motion_impl.z.so` 同步
  - `HdfMotionTypeTag` 枚举值顺序是ABI契约，新增类型必须追加在 `HDF_MOTION_TYPE_MAX` 之前
- **版本化/评审冻结**：
  - HDI接口走版本化管理（v1_0 @since 3.2、v1_1 @since 4.0），IDL方法签名禁删改，新方法追加
  - v1_1 通过 `proxy_deps = ["../v1_0:libmotion_proxy_1.0"]` + `stub_deps = ["../v1_0:libmotion_stub_1.0"]` 复用v1_0回调，移除或修改会破坏兼容
