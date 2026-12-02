# drivers_peripheral_thermal API知识库

面向SDD需求开发的API知识导航，回答四类问题：本部件**提供哪些API**、每个API的**契约与约束**、典型需求场景**如何组合API**、新增/修改API要遵守**什么规范**。本部件为HDI接口实现侧仓，HDI接口定义在跨仓 `drivers/interface/thermal/`，本仓负责实现 `IThermalInterface` V1_1。

> 源码基线：`1fb34ef1367a321d7344b1ca8f1fbeb380964adc` | 生成日期：2026-12-01 | 代码路径均相对仓根解析（即 `thermal/` 子目录）
> 文档与源码冲突时以源码为准，并应同步更新本目录文档。

## 按问题路由

| 问题 | 先读 |
|---|---|
| 本部件对外有哪些API面？各面的消费者与稳定性？ | [API清单](api-inventory.md) |
| 某个API的签名、语义、错误码、线程与权限约束？ | [API实体知识](drivers_peripheral_thermal-Api.md) |
| 一类需求场景应组合哪些API？用法骨架是什么？ | [API场景用法](drivers_peripheral_thermal-Api-Usage.md) |
| 新增/修改API的命名、错误码、兼容性与评审要求？ | [API设计与变更约束](api-conventions.md) |

## 与其他知识的关系

| 依赖 | 说明 |
|---|---|
| docs/knowledge/ | 存在（6篇） |
| AGENTS.md | 存在（含知识路由） |
| bundle.json | API面的事实来源之一；清单以 `interfaces/` 实际目录为准，声明与目录不一致时注明差异 |
| 跨仓 drivers/interface/thermal/ | HDI接口定义（IDL）与stub/proxy生成物的来源；本仓仅实现 |

## 维护规则

- **变更同步**：新增/修改/删除HDI方法（跨仓IDL、实现头文件、stub库）或配置格式（`thermal_hdi_config.xml`、`thermal.para`、`thermal.gni`）的代码合入时，同步更新对应条目；[API清单](api-inventory.md)每个大版本后复查一次。
- **基线更新**：整目录重新生成时刷新源码基线与生成日期。
- **禁止编造**：所有条目必须落到真实代码路径；无法定位来源的写"待核实"并说明原因，不得臆测。
