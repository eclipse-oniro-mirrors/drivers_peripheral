# display API知识库

面向SDD需求开发的API知识导航，回答四类问题：本模块**提供哪些API**、每个API的**契约与约束**、典型需求场景**如何组合API**、新增/修改API要遵守**什么规范**。模块内部实现机制见兄弟目录 docs/knowledge/（本仓暂无，机制/术语以本目录与 `AGENTS.md` 为准）——两者互补：knowledge 解释"内部怎么实现"，本目录解释"API怎么用、怎么改"。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09 | 代码路径均相对仓根解析
> 文档与源码冲突时以源码为准，并应同步更新本目录文档。

## 按问题路由

| 问题 | 先读 |
|---|---|
| 本模块对外有哪些API面？各面的消费者与稳定性？ | [api-inventory.md](api-inventory.md) |
| 某个API的签名、语义、错误码、线程与权限约束？ | [display-Api.md](display-Api.md) |
| 一类需求场景应组合哪些API？用法骨架是什么？ | [display-Api-Usage.md](display-Api-Usage.md) |
| 新增/修改API的命名、错误码、兼容性与评审要求？ | [api-conventions.md](api-conventions.md) |

## API面速览

本模块（drivers/peripheral/display，显示 HDI 外设驱动）提供三类 API 面、共 13 组：

- **A1 公共 C HAL API**（`interfaces/include/` 6 个头文件）：Gralloc 内存管理、图层管理、2D GFX 加速、矢量 VGU 加速、显示设备控制、公共数据类型。
- **A3 HDI/VDI 接口与服务桩**（`composer/hdi_service/include/`、`buffer/hdi_service/include/`）：Composer/Buffer 厂商设备接口 VDI 与 HDI 服务桩；IDL 定义在跨仓 `drivers/interface/display/`。
- **A8 特性开关与部件配置**（`display_config.gni`、`bundle.json`）：5 个构建开关与部件声明。

## 与其他知识的关系

| 依赖 | 说明 |
|---|---|
| docs/knowledge/ | 本仓暂无；机制/术语/架构以本目录与 `AGENTS.md` 为准 |
| AGENTS.md | 代码修改的路由入口；本目录可作为其中"API知识路由"的补充章节 |
| bundle.json / display_config.gni | API面的事实来源之一；清单以 `interfaces/include/` 等实际目录为准，声明与目录不一致时注明差异 |
| drivers/interface/display/ | 跨仓 HDI IDL 定义；本仓是实现方，IDL 变更须走 HDI 接口评审 |

## 维护规则

- **变更同步**：新增/修改/删除API（头文件、IDL、VDI 接口、IPC 序列化、配置格式）的代码合入时，同步更新对应条目；[api-inventory.md](api-inventory.md) 每个大版本后复查一次。
- **基线更新**：整目录重新生成时刷新基线与生成日期。
- **禁止编造**：所有条目必须落到真实代码路径；无法定位来源的写"待核实"并说明原因，不得臆测。
