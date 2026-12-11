# sensor API知识库

面向SDD需求开发的API知识导航，回答四类问题：本模块**提供哪些API**、每个API的**契约与约束**、典型需求场景**如何组合API**、新增/修改API要遵守**什么规范**。本仓无 docs/knowledge/ 目录——AGENTS.md 是代码修改的路由入口，本目录是其"API知识路由"的补充。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09 | 代码路径均相对仓根解析
> 文档与源码冲突时以源码为准，并应同步更新本目录文档。

## 按问题路由

| 问题 | 先读 |
|---|---|
| 本模块对外有哪些API面？各面的消费者与稳定性？ | [API清单](api-inventory.md) |
| 某个API的签名、语义、错误码、线程与权限约束？ | [API实体知识](sensor-Api.md) |
| 一类需求场景应组合哪些API？用法骨架是什么？ | [API场景用法](sensor-Api-Usage.md) |
| 新增/修改API的命名、错误码、兼容性与评审要求？ | [API设计与变更约束](api-conventions.md) |

## 与其他知识的关系

| 依赖 | 说明 |
|---|---|
| docs/knowledge/ | 本仓当前不存在 docs/knowledge/ 目录；机制/术语/架构暂无独立知识库，本目录涉及其术语时直接给出最小说明，待 docs/knowledge/ 建立后改为相对链接 |
| `AGENTS.md`（仓根） | 代码修改的路由入口，含任务分类、约束边界、验证闭环；本目录是其"API知识路由"的补充章节，不重复 AGENTS.md 的代码修改流程 |
| `bundle.json` / `sensor.gni` | API面的事实来源之一；清单以 `interfaces/` 实际目录与 `bundle.json` `inner_kits` 声明为准，声明与目录不一致时注明差异（当前一致：`inner_kits` 声明 `hdi_sensor` 含 `sensor_if.h`/`sensor_type.h`、`libsensor_vdi_config` 无头文件） |
| 跨仓 `drivers/interface/sensor/` | HDI IDL 定义本体，由接口团队维护；本仓是 stub/VDI 实现方，IDL 变更需走 HDI 接口评审并同步本仓实现 |

## 文档导航

- [api-inventory.md](api-inventory.md)：API面总清单——5 个 API 组（传感器公共C接口、传感器VDI接口、传感器HDI服务、传感器转换适配、配置与构建声明），按分类学 A1/A3/A8 划分
- [sensor-Api.md](sensor-Api.md)：API实体知识——5 个 API 组各一张五维表（接口定义、语义与场景、规格与约束、知识关联、代码与符号）
- [sensor-Api-Usage.md](sensor-Api-Usage.md)：API场景用法——5 个 SDD 需求场景（上层服务接入、芯片驱动适配、HDI 方法新增、多客户端间隔仲裁、特性开关翻转）
- [api-conventions.md](api-conventions.md)：API设计与变更约束——命名、错误码、权限、兼容性、syscap、DFX、变更检查清单

## 维护规则

- **变更同步**：新增/修改/删除API（头文件、IDL、IPC接口码、配置格式）的代码合入时，同步更新对应条目；[API清单](api-inventory.md) 每个大版本后复查一次。
- **基线更新**：整目录重新生成时刷新源码基线与生成日期；单条目维护不动基线，但在条目内注明核实日期。
- **禁止编造**：所有条目必须落到真实代码路径；无法定位来源的写"待核实"并说明原因，不得臆测。
- **跨仓同步**：HDI IDL（`drivers/interface/sensor`）变更必须走 HDI 接口评审，本仓同步实现；`ISensorCallback`/`ISensorPlugCallback` 变更同时影响 v3_0 与 v3_1。
- **特性开关同步**：`sensor.gni` `declare_args` 与 `bundle.json` `features` 必须一致，翻转时两处同步。
