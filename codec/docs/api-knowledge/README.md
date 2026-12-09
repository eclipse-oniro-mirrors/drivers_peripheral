# codec API知识库

面向SDD需求开发的API知识导航，回答四类问题：本模块**提供哪些API**、每个API的**契约与约束**、典型需求场景**如何组合API**、新增/修改API要遵守**什么规范**。模块内部实现机制见兄弟目录 [knowledge/](../knowledge/)（如存在）——两者互补：knowledge解释"内部怎么实现"，本目录解释"API怎么用、怎么改"。本仓当前无 docs/knowledge/，相关知识关联在各文档内标注。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09
> 代码路径均相对仓根解析；文档与源码冲突时以源码为准，并应同步更新本目录文档。

## 按问题路由

| 问题 | 先读 |
|---|---|
| 本模块对外有哪些API面？各面的消费者与稳定性？ | [API清单](api-inventory.md) |
| 某个API的签名、语义、错误码、线程与权限约束？ | [API实体知识](codec-Api.md) |
| 一类需求场景应组合哪些API？用法骨架是什么？ | [API场景用法](codec-Api-Usage.md) |
| 新增/修改API的命名、错误码、兼容性与评审要求？ | [API设计与变更约束](api-conventions.md) |

## 与其他知识的关系

| 依赖 | 说明 |
|---|---|
| docs/knowledge/（如存在） | 术语表、架构、业务实体与技术机制；本目录涉及其术语时直接链接，不重复定义。本仓当前无 docs/knowledge/ |
| AGENTS.md | 代码修改的路由入口；本目录可作为其中"API知识路由"的补充章节（AGENTS.md 已含"知识路由"表，可在其追加 api-knowledge 一行，须用户确认后修改） |
| bundle.json / codec.gni | API面的事实来源之一；清单以 `interfaces/include` 实际目录与 `hal/idl_service`/`image`/`zcodec` 实际服务实现为准，声明与目录不一致时注明差异（本仓 `inner_kits` 仅声明 `codec_common_type.h`/`codec_interface.h`/`codec_type.h` 三个头，VDI 插件契约头与 HDI 服务实现未在 inner_kits 声明，已在清单中如实记录） |
| drivers/interface/codec（跨仓） | HDI IDL 定义所在；本仓为实现方，IDL 变更走 HDI 接口评审，禁止反向修改 IDL，禁止手改 hdi-gen 生成产物 |

## 文档清单

- [api-inventory.md](api-inventory.md) — API面总清单（3类8组）
- [codec-Api.md](codec-Api.md) — API实体知识（8组五维表）
- [codec-Api-Usage.md](codec-Api-Usage.md) — API场景用法（5个场景）
- [api-conventions.md](api-conventions.md) — API设计与变更约束

## 维护规则

- **变更同步**：新增/修改/删除API（头文件、IDL、VDI 插件符号、IPC接口码、配置格式）的代码合入时，同步更新对应条目；[API清单](api-inventory.md)每个大版本后复查一次。
- **基线更新**：整目录重新生成时刷新 commit 基线与生成日期；单条目维护不动基线，但在条目内注明核实日期。
- **禁止编造**：所有条目必须落到真实代码路径；无法定位来源的写"待核实"并说明原因，不得臆测。
