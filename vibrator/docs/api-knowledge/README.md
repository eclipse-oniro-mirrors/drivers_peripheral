# vibrator API知识库

面向SDD需求开发的API知识导航，回答四类问题：本模块**提供哪些API**、每个API的**契约与约束**、典型需求场景**如何组合API**、新增/修改API要遵守**什么规范**。模块内部实现机制见兄弟目录 knowledge/（本仓暂无 knowledge 体系）——两者互补：knowledge解释"内部怎么实现"，本目录解释"API怎么用、怎么改"。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09
>
> 代码路径均相对仓根解析
> 文档与源码冲突时以源码为准，并应同步更新本目录文档。

## 按问题路由

| 问题 | 先读 |
|---|---|
| 本模块对外有哪些API面？各面的消费者与稳定性？ | [API清单](api-inventory.md) |
| 某个API的签名、语义、错误码、线程与权限约束？ | [API实体知识](vibrator-Api.md) |
| 一类需求场景应组合哪些API？用法骨架是什么？ | [API场景用法](vibrator-Api-Usage.md) |
| 新增/修改API的命名、错误码、兼容性与评审要求？ | [API设计与变更约束](api-conventions.md) |

## 模块概览

本仓（`drivers/peripheral/vibrator`）是 OpenHarmony 振动 HDI 外设驱动，提供振动控制（单次/周期/复合效果）、HD 触觉反馈（Haptic）、基于会话的振动控制（Session）及热插拔振动器支持。架构分层：

```
上层 miscservices 振动服务 / 音频框架（触觉同步）
  └─ proxy（跨仓 drivers/interface/vibrator/v2_0 IDL 由 hdi-gen 生成）
      ↓ HDI IPC
HDI Service（hdi_service_2.0/，当前活跃 v2.0）
  └─ VibratorIfService : V2_0::IVibratorInterface
      ↓ HdfLoadVdi 动态加载
VDI（interfaces/v1_1/ivibrator_interface_vdi.h 抽象）
  ├─ 默认实现 hdi_impl/libhdi_vibrator_impl.z.so（VibratorInterfaceImpl）
  └─ 产品实现 libhdi_product_vibrator_impl.z.so（不在本仓，厂商提供）
      ↓ NewVibratorInterfaceInstance
HAL C API（interfaces/include/vibrator_if.h + hal/src/vibrator_controller.c）
  └─ HdfIoServiceBind("hdf_misc_vibrator") → ioctl
      ↓
内核侧 hdf_misc_vibrator 驱动（不在本仓）
  └─ VibratorOps 回调（外部 vibrator_driver.h 框架）
      ↓
Chipset（chipset/drv2605l/ I2C | chipset/linear/ GPIO）
```

API面共 4 组：Public C API（inner_kits）、HDI Service v2.0（活跃）、VDI Interface（厂商抽象）、Chipset Drivers（芯片适配）。详见 [API清单](api-inventory.md)。

## 与其他知识的关系

| 依赖 | 说明 |
|---|---|
| docs/knowledge/（本仓暂无） | 术语表、架构、业务实体与技术机制；本仓暂无 knowledge 体系，术语与机制在本目录就地说明，待 knowledge 建立后改为链接引用 |
| [AGENTS.md](../../AGENTS.md) | 代码修改的路由入口（任务分类、约束边界、验证闭环）；本目录是其"API知识路由"的补充章节 |
| bundle.json / vibrator.gni | API面的事实来源之一；清单以 `interfaces/` 实际目录为准，声明与目录不一致时注明差异 |
| 跨仓 `drivers/interface/vibrator/` | HDI IDL 接口定义（v2_0 活跃，v1_0-v1_3 legacy）；本仓是 IDL 的实现方，不直接改 IDL（走 HDI 接口评审） |

## 维护规则

- **变更同步**：新增/修改/删除API（头文件、IDL、VDI 抽象、ioctl 命令、versionscript 导出符号、特性开关）的代码合入时，同步更新对应条目；[API清单](api-inventory.md) 每个大版本后复查一次。
- **基线更新**：整目录重新生成时刷新基线 commit 与生成日期。
- **禁止编造**：所有条目必须落到真实代码路径；无法定位来源的写"待核实"并说明原因，不得臆测。
- **跨仓不展开**：HDI IDL（`drivers/interface/vibrator/v2_0/*.idl`）与 NAPI d.ts（`interface/sdk_c`）只登记归属与路径，不复制跨仓内容。
