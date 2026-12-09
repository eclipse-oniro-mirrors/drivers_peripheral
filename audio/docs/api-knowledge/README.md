# audio API知识库

面向SDD需求开发的API知识导航，回答四类问题：本模块**提供哪些API**、每个API的**契约与约束**、典型需求场景**如何组合API**、新增/修改API要遵守**什么规范**。模块内部实现机制见 `AGENTS.md`（本仓无 `docs/knowledge/`，通用编码约束与架构在 `AGENTS.md`）——两者互补：AGENTS.md 解释"内部怎么实现/怎么改代码"，本目录解释"API怎么用、怎么改"。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09 | 代码路径均相对仓根解析
> 文档与源码冲突时以源码为准，并应同步更新本目录文档。

## 按问题路由

| 问题 | 先读 |
|---|---|
| 本模块对外有哪些API面？各面的消费者与稳定性？ | [API清单](api-inventory.md) |
| 某个API的签名、语义、错误码、线程与权限约束？ | [API实体知识](audio-Api.md) |
| 一类需求场景应组合哪些API？用法骨架是什么？ | [API场景用法](audio-Api-Usage.md) |
| 新增/修改API的命名、错误码、兼容性与评审要求？ | [API设计与变更约束](api-conventions.md) |

## 模块API面概览

本仓是 OpenHarmony 音频 HDI 外设驱动，提供音频渲染/录音/适配器管理/音效处理的 HDI 服务端实现与厂商 VDI 接口。共4类API面、5个API组：

| API面 | 消费者 | 稳定性 | 详细 |
|---|---|---|---|
| HDI接口（IAudioManager v6.2） | 上层 audio_service/multimedia（经跨仓 `drivers/interface/audio` v6_2 生成的 proxy） | HDI版本化 | [清单](api-inventory.md) / [实体](audio-Api.md) |
| VDI接口（sound v1_0 / effect v1_0） | 芯片/器件厂商（按 VDI 实现 .so 由本仓 dlopen 加载） | VDI版本化（v1_0，追加不破坏） | [清单](api-inventory.md) / [实体](audio-Api.md) |
| 遗留HAL C API（interfaces/include/） | community/passthrough 构建（`drivers_peripheral_audio_feature_community=true`） | 自由演进 | [清单](api-inventory.md) / [实体](audio-Api.md) |
| 配置声明格式（config/*.json + audio.gni + bundle.json） | 配置编写者/构建系统/解析方 | 自由演进（开关翻转需同步 `bundle.json`） | [清单](api-inventory.md) / [实体](audio-Api.md) |

## 与其他知识的关系

| 依赖 | 说明 |
|---|---|
| AGENTS.md | 代码修改的路由入口与通用编码约束（架构不变量、禁止事项、Ask-before 规则、验证闭环）；本目录是其"API知识路由"的补充 |
| bundle.json / audio.gni | API面的事实来源之一；清单以 `interfaces/` 实际目录为准，声明与目录不一致时注明差异（如 `inner_kits` 声明 `interfaces/sound`+`interfaces/effect`） |
| 跨仓 `drivers/interface/audio` | HDI IDL（v6_2）定义仓，本仓是服务端实现方；IDL 变更走 HDI 接口评审，本仓不反向修改 |
| docs/knowledge/ | 本仓无此目录；术语/架构/机制以 AGENTS.md 与源码注释为准 |

## 维护规则

- **变更同步**：新增/修改/删除API（HDI IDL、VDI 头、遗留 C 头、IPC 接口码、配置格式、特性开关）的代码合入时，同步更新对应条目；[API清单](api-inventory.md)每个大版本后复查一次。
- **基线更新**：整目录重新生成时刷新源码基线与生成日期；单条目维护不动基线，但在条目内注明核实日期。
- **禁止编造**：所有条目必须落到真实代码路径；无法定位来源的写"待核实"并说明原因，不得臆测。
- **特性开关双写**：`audio.gni` 的 `declare_args()` 与 `bundle.json` 的 `component.features` 列表必须双向同步（本仓铁律，见 [api-conventions.md](api-conventions.md)）。
