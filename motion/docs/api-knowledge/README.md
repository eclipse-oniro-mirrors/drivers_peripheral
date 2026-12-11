# motion API知识库

面向SDD需求开发的API知识导航，回答四类问题：本模块**提供哪些API**、每个API的**契约与约束**、典型需求场景**如何组合API**、新增/修改API要遵守**什么规范**。模块内部实现机制见兄弟目录 [knowledge/](../knowledge/)（本仓暂无knowledge目录）——两者互补：knowledge解释"内部怎么实现"，本目录解释"API怎么用、怎么改"。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09 | 代码路径均相对仓根解析
> 文档与源码冲突时以源码为准，并应同步更新本目录文档。

## 按问题路由

| 问题 | 先读 |
|---|---|
| 本模块对外有哪些API面？各面的消费者与稳定性？ | [API清单](api-inventory.md) |
| 某个API的签名、语义、错误码、线程与权限约束？ | [API实体知识](motion-Api.md) |
| 一类需求场景应组合哪些API？用法骨架是什么？ | [API场景用法](motion-Api-Usage.md) |
| 新增/修改API的命名、错误码、兼容性与评审要求？ | [API设计与变更约束](api-conventions.md) |

## 与其他知识的关系

| 依赖 | 说明 |
|---|---|
| docs/knowledge/（暂无） | 本仓暂无knowledge目录；术语、架构、业务实体待建立后链接 |
| AGENTS.md | 代码修改的路由入口；本目录可作为其中"API知识路由"的补充章节 |
| bundle.json / motion.gni | API面的事实来源之一；清单以 interfaces 与 hdi_service 实际目录为准，声明与目录不一致时注明差异 |
| drivers/interface/motion | 跨仓HDI IDL定义；本仓是stub实现方，IDL变更须走接口评审并同步本仓 |

## 模块API面概览

本仓（drivers/peripheral/motion）是动作手势检测HDI的服务端实现仓，覆盖两类API面+配置面：

1. **HDI服务实现**（`hdi_service/`）：实现跨仓 `drivers/interface/motion` IDL（v1_0/v1_1）的stub侧，经HDF驱动框架注册为 `motion_service`，供上层MSDP服务经proxy调用。
2. **VDI厂商驱动接口**（`interfaces/v1_0/`）：暴露给厂商Motion检测实现库（`libhdi_motion_impl.z.so`）的C++契约，HDI服务通过 `HdfLoadVdi` 加载并委托。
3. **配置声明**（`motion.gni` + `bundle.json`）：2个特性开关与部件元数据。

无传统HAL层（动作检测基于传感器数据，不直接对接硬件）。

## 维护规则

- **变更同步**：新增/修改/删除API（VDI头文件、IDL代理、versionscript、配置格式）的代码合入时，同步更新对应条目；[API清单](api-inventory.md)每个大版本后复查一次。
- **基线更新**：整目录重新生成时刷新源码基线与生成日期。
- **禁止编造**：所有条目必须落到真实代码路径；无法定位来源的写"待核实"并说明原因，不得臆测。
