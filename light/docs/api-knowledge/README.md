# light API知识库

面向SDD需求开发的API知识导航，回答四类问题：本模块**提供哪些API**、每个API的**契约与约束**、典型需求场景**如何组合API**、新增/修改API要遵守**什么规范**。模块内部实现机制见兄弟目录 [knowledge/](../knowledge/)（如存在）——两者互补：knowledge解释"内部怎么实现"，本目录解释"API怎么用、怎么改"。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09 | 代码路径均相对仓根解析
> 文档与源码冲突时以源码为准，并应同步更新本目录文档。

## 按问题路由

| 问题 | 先读 |
|---|---|
| 本模块对外有哪些API面？各面的消费者与稳定性？ | [API清单](api-inventory.md) |
| 某个API的签名、语义、错误码、线程与权限约束？ | [API实体知识](light-Api.md) |
| 一类需求场景应组合哪些API？用法骨架是什么？ | [API场景用法](light-Api-Usage.md) |
| 新增/修改API的命名、错误码、兼容性与评审要求？ | [API设计与变更约束](api-conventions.md) |

## 与其他知识的关系

| 依赖 | 说明 |
|---|---|
| docs/knowledge/（如存在） | 术语表、架构、业务实体与技术机制；本目录涉及其术语时直接链接，不重复定义。当前本模块无 docs/knowledge/ 目录 |
| AGENTS.md | 代码修改的路由入口；本目录可作为其中"API知识路由"的补充章节 |
| bundle.json / light.gni | API面的事实来源之一；清单以 interfaces 实际目录为准，声明与目录不一致时注明差异 |

## 模块API面概览

本模块（light）实现OpenHarmony灯光HDI外设驱动，提供LED灯控制（亮度、颜色、闪烁、呼吸效果），用于通知和状态指示。API分3类4组：

- **A1 Inner API**：HAL C接口（`interfaces/include/light_if.h`），C结构体函数指针表，控制灯光信息查询、开关灯、闪烁设置
- **A3 HDI接口**：HDI Service（`hdi_service/`，实现跨仓IDL `drivers/interface/light/v1_0/ILightInterface.idl`）+ VDI Interface（`interfaces/v1_0/`，hdi_service↔hdi_impl动态加载契约）
- **A8 配置声明格式**：`light.gni` 3个特性开关（community/model/lite_support_test）

调用链：`消费方(battery_manager) → HDI proxy → [HDF IPC] → LightIfService(hdi_service) → [VDI动态加载] → LightInterfaceImpl(hdi_impl) → [C API] → LightInterface(hal) → [HdfIoService] → 内核驱动`

## 维护规则

- **变更同步**：新增/修改/删除API（头文件、IDL、VDI接口、配置格式）的代码合入时，同步更新对应条目；[API清单](api-inventory.md)每个大版本后复查一次。
- **基线更新**：整目录重新生成时刷新源码基线与生成日期。
- **禁止编造**：所有条目必须落到真实代码路径；无法定位来源的写"待核实"并说明原因，不得臆测。
