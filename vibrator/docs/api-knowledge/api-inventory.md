# vibrator API清单

本模块全部对外API面的盘点。共 4 类 API 面、4 组：公共 C API（inner_kits，A1）、HDI 服务 v2.0（活跃，A3）、VDI 厂商驱动接口（A1）、芯片驱动适配（HDF driver entry，A1/A8）。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09
>
> 每组的契约详情见 [API实体知识](vibrator-Api.md)；本页只回答"有什么、给谁用、多稳定"。

## API分类总览

| API类别 | 覆盖内容（目录/头文件） | 主要消费者 | 稳定性 | 详细条目 |
|---|---|---|---|---|
| Inner API（C++ innerkits） | `interfaces/include/vibrator_if.h`、`interfaces/include/vibrator_type.h`、`interfaces/v1_1/ivibrator_interface_vdi.h` | 本仓 HDI 服务层、默认 VDI 实现、产品厂商 VDI | 自由演进（VDI 默认实现可随版本变更；VDI 抽象类方法集追加需评估产品 VDI 兼容） | Public C API（VibratorInterface）、VDI Interface（IVibratorInterfaceVdi） |
| HDI接口 | `hdi_service_2.0/vibrator_if_service.h`（实现 `drivers/interface/vibrator/v2_0/IVibratorInterface.idl`） | 上层 miscservices 振动服务、音频框架（触觉同步） | HDI版本化（IDL 在跨仓 `drivers/interface/vibrator`，方法签名/类型顺序为 ABI 契约） | HDI Service v2.0（VibratorIfService） |
| 芯片驱动适配（HDF driver entry） | `chipset/drv2605l/vibrator_drv2605l_driver.h`、`chipset/linear/vibrator_linear_driver.h` | HDF 框架（按 `moduleName` 加载）、内核侧振动驱动 | 自由演进（芯片厂商维护；`moduleName` 与 hcs 配置为契约，变更需同步 hcs） | Chipset Drivers（HDF 振动器驱动适配） |
| 配置声明格式 | `vibrator.gni`、`bundle.json`、`hal/hdi_vibrator.versionscript`、`hdi_service_2.0/libvibrator_driver.versionscript`、`hdi_service_2.0/libvibrator_interface_service_2.0.versionscript`、`hal/include/vibrator_controller.h` 中 `g_effectmap` | 构建系统、ABI 校验工具、内核侧振动驱动（ioctl 命令契约） | 自由演进（特性开关可翻转但需同步 bundle.json；versionscript 导出符号冻结；ioctl 命令枚举追加不重排） | 配置声明格式 |

## 各API面明细

### 1. Inner API（C++ innerkits）

| 头文件 | 库（BUILD.gn目标） | 接口组/类 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `interfaces/include/vibrator_if.h` + `interfaces/include/vibrator_type.h` | `hal:hdi_vibrator`（`libhdi_vibrator.z.so`） | `struct VibratorInterface`（函数指针表）+ `NewVibratorInterfaceInstance`/`FreeVibratorInterfaceInstance` | 面向本仓内部 C 消费者的振动控制 C API（单次/周期/复合效果/HD 触觉/能力查询） | Public C API（VibratorInterface） |
| `interfaces/v1_1/ivibrator_interface_vdi.h` | `hdi_impl:libhdi_vibrator_impl`（默认实现 `libhdi_vibrator_impl.z.so`）；产品实现 `libhdi_product_vibrator_impl.z.so`（不在本仓） | `class IVibratorInterfaceVdi`（抽象类，含默认 no-op 实现）+ `struct VdiWrapperVibrator` | 振动 VDI（Vendor Driver Interface）抽象，供产品厂商提供自定义振动实现，由 HDI 服务通过 `HdfLoadVdi` 动态加载 | VDI Interface（IVibratorInterfaceVdi） |

### 2. HDI接口

| IDL文件（interface） | 版本 | 服务端实现 | 客户端形态 | 条目 |
|---|---|---|---|---|
| `drivers/interface/vibrator/v2_0/IVibratorInterface.idl`（跨仓，本仓不维护）+ `VibratorTypes.idl` + `IVibratorPlugCallback.idl` | 2.0（`@since 5.1`，整合 v1_0-v1_3 + 新增 HD Haptic/Session/热插拔） | 本仓 `hdi_service_2.0/vibrator_if_service.cpp`（`VibratorIfService`）+ `hdi_service_2.0/vibrator_if_driver.cpp`（HDF driver entry） | 跨仓 `hdi-gen` 生成 `libvibrator_proxy_2.0`（上层 miscservices/音频框架用） | HDI Service v2.0（VibratorIfService） |
| `drivers/interface/vibrator/v1_0`~`v1_3`（跨仓 legacy，不在活跃构建） | 1.0-1.3（legacy） | 本仓 `hdi_service/vibrator_if_service.cpp`（`V1_3::VibratorIfService`，非活跃） | legacy proxy（不构建） | HDI Service v2.0（VibratorIfService）（说明：legacy 不在活跃构建，仅历史兼容参考） |

### 3. 配置声明格式

| 格式 | 典型文件位置 | 声明对象 | 解析方 | 条目 |
|---|---|---|---|---|
| GN `declare_args` | `vibrator.gni` | 4 个特性开关：`drivers_peripheral_vibrator_feature_community`（默认 true）、`_feature_lite_support_test`（false）、`_feature_model`（false）、`_feature_tv_flag`（false） | 构建系统（GN） | 配置声明格式 |
| JSON（部件清单） | `bundle.json` | 组件 `drivers_peripheral_vibrator`、`syscap: []`、`adapted_system_type: ["standard","small"]`、`features` 列表、`inner_kits`（`hal:hdi_vibrator` 导出 `vibrator_if.h`+`vibrator_type.h`；`hdi_service_2.0:libvibrator_vdi_config`） | 构建系统、依赖评审 | 配置声明格式 |
| versionscript（ABI 导出符号） | `hal/hdi_vibrator.versionscript`（导出 `NewVibratorInterfaceInstance`、`FreeVibratorInterfaceInstance`）、`hdi_service_2.0/libvibrator_driver.versionscript`（导出 `driverDesc`）、`hdi_service_2.0/libvibrator_interface_service_2.0.versionscript`（导出 `VibratorInterfaceImplGetInstance`） | 动态库导出符号边界 | 链接器（version script） | 配置声明格式 |
| C 静态数据表 + ioctl 命令枚举 | `hal/include/vibrator_controller.h`（`enum VibratorIoCmd`、`struct Map g_effectmap[EFFECT_TYPE_MAX]`） | 内核侧振动驱动 ioctl 命令契约（`VIBRATOR_IO_START_ONCE`~`VIBRATOR_IO_IS_VIBRATOR_RUNNING`）+ 9 个内置效果名→时长映射 | 本仓 HAL 层（dispatch 方）、内核侧 `hdf_misc_vibrator` 驱动（接收方） | 配置声明格式 |
| HDF driver entry（`moduleName` 声明） | `hdi_service_2.0/vibrator_if_driver.cpp`（`moduleName = "vibrator_service"`）、`chipset/drv2605l/vibrator_drv2605l_driver.c`（`moduleName = "HDF_DRV2605L_VIBRATOR"`）、`chipset/linear/vibrator_linear_driver.c`（`moduleName = "HDF_LINEAR_VIBRATOR"`） | HDF 框架按 `moduleName` 加载驱动 | HDF 框架（`HDF_INIT` 注册表） | 配置声明格式 |

### 4. Chipset 驱动适配（HDF driver entry）

| 头文件 | 库/产物 | 接口组/类 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `chipset/drv2605l/vibrator_drv2605l_driver.h` + `chipset/drv2605l/vibrator_drv2605l_driver.c` | 内核侧 `hdf_misc_vibrator` 驱动（由产品厂商集成） | `struct HdfDriverEntry g_drv2605lDriverEntry`（`HDF_DRV2605L_VIBRATOR`）+ `VibratorOps`（`SetParameter`/`Start`/`Stop`） | TI DRV2605L 触觉驱动芯片 I2C 适配（RTP 实时模式，支持强度/频率调制） | Chipset Drivers（HDF 振动器驱动适配） |
| `chipset/linear/vibrator_linear_driver.h` + `chipset/linear/vibrator_linear_driver.c` | 内核侧 `hdf_misc_vibrator` 驱动（由产品厂商集成） | `struct HdfDriverEntry g_linearVibratorDriverEntry`（`HDF_LINEAR_VIBRATOR`）+ `VibratorOps`（`Start`/`StartEffect`/`Stop`） | 通用线性谐振致动器 GPIO 适配（仅启停，不支持强度/频率调制） | Chipset Drivers（HDF 振动器驱动适配） |

## 消费者视图

| API面 | 已知主要消费方 | 跨仓同步点（如有） |
|---|---|---|
| Public C API（VibratorInterface） | 本仓 `hdi_impl/vibrator_interface_impl.cpp`（默认 VDI 实现通过 `NewVibratorInterfaceInstance` 取实例并转发调用） | 无（进程内 C API） |
| HDI Service v2.0 | 上层 miscservices 振动服务（通过 `IVibratorInterface::Get()` proxy 调用）、音频框架（`PlayPatternBySessionId`/`PlayPackageBySession`/`StopVibrateBySessionId` 触觉同步） | IDL 在跨仓 `drivers/interface/vibrator/v2_0/`，方法/类型变更需走 HDI 接口评审并同步实现端（本仓）与消费端（miscservices/音频框架） |
| VDI Interface | 本仓 `hdi_service_2.0/vibrator_if_service.cpp`（通过 `HdfLoadVdi(HDI_VIBRATOR_VDI_LIBNAME)`/`HdfLoadVdi(HDI_VIBRATOR_PRODUCT_VDI_LIBNAME)` 加载） | 产品 VDI 实现（`libhdi_product_vibrator_impl.z.so`）不在本仓；VDI 抽象类方法集变更需同步产品厂商 |
| Chipset Drivers | HDF 框架（按 `moduleName` 加载）；本仓 `hal/src/vibrator_controller.c` 通过 `HdfIoServiceBind("hdf_misc_vibrator")` 间接经内核侧驱动与芯片驱动交互 | 芯片驱动实现外部 `VibratorOps` 接口（`vibrator_driver.h`/`vibrator_parser.h`/`vibrator_driver_type.h`，不在本仓，来自 HDF 振动框架） |

## 稳定性与变更边界

- **自由演进**：`vibrator.gni` 特性开关（翻转需同步 `bundle.json` features 列表）、`bundle.json` 部件配置、默认 VDI 实现 `hdi_impl/vibrator_interface_impl.cpp`（可随版本任意变更）、内置效果映射表 `g_effectmap`（可增删条目）。
- **需跨仓同步**：
  - HDI IDL（`drivers/interface/vibrator/v2_0/*.idl`）方法签名/类型顺序变更 → 同步本仓 `hdi_service_2.0/` 实现 + 跨仓 miscservices/音频框架消费端（走 HDI 接口评审，本仓不直接改 IDL）。
  - VDI 抽象类 `IVibratorInterfaceVdi` 方法集变更 → 同步产品厂商 VDI 实现（`libhdi_product_vibrator_impl.z.so`）。
  - ioctl 命令枚举 `VibratorIoCmd` 变更 → 同步内核侧 `hdf_misc_vibrator` 驱动。
  - `module_name = "vibrator_service"` / `"HDF_DRV2605L_VIBRATOR"` / `"HDF_LINEAR_VIBRATOR"` 变更 → 同步 HDF 配置（hcsl）。
- **版本化/评审冻结**：
  - HDI v2.0 走 HDI 版本管理（v2.0 是整合 v1_0-v1_3 的"超大版本"，方法 `@since` 跨 2.2-6.0）；legacy `hdi_service/`（v1.3）不在活跃构建，新功能不得在此开发。
  - versionscript 导出符号（`NewVibratorInterfaceInstance`/`FreeVibratorInterfaceInstance`/`VibratorInterfaceImplGetInstance`/`driverDesc`）为 ABI 边界，不得删除/重命名。
