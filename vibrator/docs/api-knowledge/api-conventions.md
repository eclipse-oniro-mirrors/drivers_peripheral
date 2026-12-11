# vibrator API设计与变更约束

新增或修改本模块API前必读。本页是**API层面的模块铁律**；通用编码约束见兄弟目录 knowledge/ 的 coding-standards.md（本仓暂无 knowledge 体系，待建立后改为链接引用），不重复。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09
>
> 本页规则必须从当前代码/构建配置中核实得出；社区通用规范仅在与本仓实际一致时引用。

## 命名与风格

- **C API**：`vibrator_if.h`/`vibrator_type.h` 函数指针表风格（`struct VibratorInterface` + 函数指针成员，非面向对象）；外部入口函数 `NewVibratorInterfaceInstance`/`FreeVibratorInterfaceInstance` 命名（`New`/`Free` 配对，非 `Create`/`Destroy`）。类型与枚举前缀 `Vibrator`/`VIBRATOR_`（如 `VibratorMode`/`VIBRATOR_MODE_ONCE`、`VibratorInfo`、`HapticPaket`）。`HapticPaket` 为已知拼写（非 `Packet`），沿用不改正。
- **VDI C++ 类**：`IVibratorInterfaceVdi`（`I` 前缀抽象类）+ `VibratorInterfaceImpl`（`Impl` 后缀实现类）；VDI 数据类型加 `Vdi` 后缀（`HdfVibratorInfoVdi`/`HapticPaketVdi`）以区别 HDI 类型。`VdiWrapperVibrator` 为 `HdfVdiBase` 包装结构。
- **HDI 服务**：`VibratorIfService`（`If` 缩写，非 `Interface`）；HDF driver entry 全局变量 `g_vibratorInterfaceDriverEntry`（`g_` 前缀 + `Entry` 后缀）；`moduleName = "vibrator_service"`（HDI 服务名，禁改）；chipset driver entry 全局变量 `g_drv2605lDriverEntry`/`g_linearVibratorDriverEntry`，`moduleName = "HDF_DRV2605L_VIBRATOR"`/`"HDF_LINEAR_VIBRATOR"`（大写下划线）。
- **头文件放置**：对外 C API 必须放 `interfaces/include/`（`vibrator_if.h`/`vibrator_type.h`）；VDI 抽象放 `interfaces/v1_1/`（`ivibrator_interface_vdi.h`）；HAL 内部头放 `hal/include/`（`vibrator_controller.h`，含 ioctl 命令与内置效果表）；工具放 `utils/include/`（`vibrator_uhdf_log.h`）；chipset 各芯片独立子目录。

## 错误码

- **业务错误码**：定义在 `interfaces/include/vibrator_type.h` 的 `enum VibratorStatus`：`VIBRATOR_SUCCESS=0`、`VIBRATOR_NOT_PERIOD=-1`、`VIBRATOR_NOT_INTENSITY=-2`、`VIBRATOR_NOT_FREQUENCY=-3`。仅用于 `EnableVibratorModulation` 的能力校验失败路径（`hal/src/vibrator_controller.c` `ValidityJudgment`），与通用 HDF 码取值区间不重叠但均为负值。
- **通用 HDF 码**：`HDF_SUCCESS=0`、`HDF_FAILURE`、`HDF_ERR_INVALID_PARAM`、`HDF_ERR_NOT_SUPPORT`、`HDF_ERR_MALLOC_FAIL`（来自 `hdf_base.h`）。`Stop` 对 `VIBRATOR_MODE_HDHAPTIC` 返回 `HDF_ERR_NOT_SUPPORT`；`Start` effect==NULL 返回 `HDF_ERR_INVALID_PARAM`。
- **新增错误码规则**：业务码追加在 `enum VibratorStatus` 末尾（`BUTT` 之前），值域不复用既有负值；通用 HDF 码不得新增自定义值。VDI 抽象类默认 no-op 实现统一返回 `HDF_SUCCESS`，新增方法默认实现沿用此约定。

## 权限与安全

- **本仓无 `ohos.permission.*` 声明**：C API（进程内）与 VDI（进程内动态库）均无权限校验；HDI 服务侧也不显式校验 AccessToken——IPC 入口的权限校验由 HDF 框架/上层 miscservices 在调用链上游完成。新增 HDI 方法无需在本仓声明权限，但需在 IDL（跨仓 `drivers/interface/vibrator`）评审时由接口团队评估权限要求。
- **系统 API 边界**：本仓所有 API 均为系统内部（inner_kits / HDI / VDI / 内核驱动），不直接暴露给三方应用——三方应用经 `@ohos.vibrator` NAPI（跨仓 `interface/sdk_c` 与 miscservices）消费，本仓是 NAPI 之下的 HDI 实现方。
- **敏感信息约束**：`HDF_LOGE`/`HDF_LOGI` 日志不输出振动数据包内容（仅输出 `time`/`eventNum`/`duration`/`intensity`/`frequency` 等元数据，不输出 `CurvePoint` 数组与 `effectType` 原文超出必要范围）；`vibrator_uhdf_log.h` 定义 `LOG_DOMAIN 0xD002516`。日志宏统一用 `%{public}s`/`%{public}d`/`%{public}u` 格式说明符（本仓统一风格）。

## 兼容性与版本

- **IPC 与序列化**：HDI IPC 接口码由 `hdi-gen` 从跨仓 `drivers/interface/vibrator/v2_0/IVibratorInterface.idl` 生成（在 `libvibrator_stub_2.0` 中），本仓无 `*_ipc_interface_code.h`——接口码禁删改重排，新码追加走 HDI 评审。`VibratorTypes.idl` 中类型/字段顺序为 ABI 契约，新增必须追加，不得调整已有顺序。
- **枚举与 ID**：`VibratorMode`（`ONCE=0`/`PRESET=1`/`HDHAPTIC=2`/`BUTT`）、`EffectType`、`EVENT_TYPE` 等枚举值已发布即固定，新增值在 `BUTT`/末尾前追加。`DeviceVibratorInfo` 默认值 `deviceId=-1`/`vibratorId=1` 为跨层约定（`vibrator_if_service.cpp` 顶部宏），变更需同步产品 VDI 与消费端。
- **HDI 版本化**：`v2_0` 是当前唯一活跃版本（`@since 5.1`，整合 v1_0-v1_3 全部能力 + HD Haptic/Session/热插拔），legacy `hdi_service/`（v1.3）不在活跃构建——新功能必须在 `hdi_service_2.0/` 开发，禁止降级到 `hdi_service/`。新增 HDI 版本（如 v2_1）需在跨仓 `bundle.json` 注册 `sub_component` + `inner_kits`，并决定是否复用 v2_0 回调。本仓 `BUILD.gn` 顶层 `vibrator_entry` group 仅依赖 `hdi_service_2.0:hdf_vibrator_service_2.0`（+ community 开关下 `hdi_impl:libhdi_vibrator_impl`）。
- **VDI 抽象类方法集**：`IVibratorInterfaceVdi` 的基础重载（v1.1）与 V2_0 重载（带 `DeviceVibratorInfo`）两组方法均为对外契约——基础重载由非 product 模式调用，V2_0 重载由 product 模式调用。新增方法需同时加默认 no-op 实现（返回 `HDF_SUCCESS`），并同步产品厂商 VDI 实现。
- **versionscript 导出符号冻结**：`hal/hdi_vibrator.versionscript` 导出 `NewVibratorInterfaceInstance`/`FreeVibratorInterfaceInstance`；`hdi_service_2.0/libvibrator_interface_service_2.0.versionscript` 导出 `VibratorInterfaceImplGetInstance`；`hdi_service_2.0/libvibrator_driver.versionscript` 导出 `driverDesc`。这些符号为 ABI 边界，不得删除/重命名。
- **原生套件/公共 API**：本仓不直接提供 NAPI/原生开发套件（d.ts 在跨仓 `interface/sdk_c` 与 miscservices），本仓变更不触发 原生开发套件 评审，但 HDI IDL 变更会经 miscservices 影响 NAPI。

## syscap与产品适配

- **syscap 声明**：`bundle.json` 中 `syscap: []`（本仓不直接声明 syscap，振动 syscap 由 miscservices / NAPI 层声明）。新增本仓 API 无需评估 syscap，但需评估对 miscservices NAPI 的影响。
- **adapted_system_type**：`["standard", "small"]`（不适配 `mini`）。`hal/BUILD.gn` 与 `hdi_service_*/BUILD.gn` 均有 `if (defined(ohos_lite))` 分支——lite 系统下 `hdi_service_2.0` 与 `hdi_impl` 的 group 为空（`deps = []`），仅 `hal:hdi_vibrator` 构建（lite 系统走 HAL C API 直连内核驱动，不经 HDI 服务）。新增 API 需评估 lite 系统路径：HAL C API 必须在 lite 下可用（依赖 `hilog_lite:hilog_shared`），HDI 服务层 API 在 lite 下不构建。
- **特性开关**（`vibrator.gni` `declare_args()`）：`drivers_peripheral_vibrator_feature_community`（默认 true，控制 `hdi_impl:libhdi_vibrator_impl` 是否构建）、`_feature_lite_support_test`（默认 false，控制 lite 下单测）、`_feature_model`（默认 false，控制 `test/BUILD.gn` 中 `unittest/hdi:hdi_unittest_vibrator` 是否跳过）、`_feature_tv_flag`（默认 false，TV 平台标志）。翻转任何开关必须同步 `bundle.json` 的 `features` 列表。`BUILD.gn` 顶层 `vibrator_entry` 在 `ohos_lite` 下仅依赖 `hal:hdi_vibrator`，非 lite 下依赖 `hdi_service_2.0:hdf_vibrator_service_2.0`（+ community 开关下 `hdi_impl`）。
- **hilog_lite 依赖**：`bundle.json` 依赖含 `hilog_lite`（除 `hilog` 外额外依赖）——本仓是少数依赖 `hilog_lite` 的 peripheral 仓（适配 lite 系统日志），不得移除。`hal/BUILD.gn` lite 分支用 `hilog_lite:hilog_shared`，非 lite 分支用 `hilog:libhilog`。

## DFX要求

- **HiTrace**：HDI 服务层所有方法必须用 `StartTrace(HITRACE_TAG_HDF, "MethodName")`/`FinishTrace(HITRACE_TAG_HDF)` 包裹（`hdi_service_2.0/vibrator_if_service.cpp` 全部方法已遵循）。新增 HDI 方法必须加 trace，方法名字符串与 override 方法名一致。
- **HiLog**：统一用 `HDF_LOG_TAG "uhdf_vibrator_service"`（`hdi_service_2.0`/`hdi_impl`/`hal`）或 `khdf_vibrator_driver`（chipset）；`LOG_DOMAIN 0xD002516`（`utils/include/vibrator_uhdf_log.h`）。错误路径必须 `HDF_LOGE` 记录 ret 码（`failed, error code is %{public}d`），成功路径可选 `HDF_LOGD`。
- **HiSysEvent**：本仓无 `hisysevent.yaml` 事件定义（振动事件由 miscservices 上层打点）。新增本仓 API 暂无 HiSysEvent 要求；如新增故障型 API（如热插拔异常），需评估是否在 miscservices 层补 HiSysEvent。
- **dump 支持**：本仓无 dump 实现（HDF 服务的 dump 由 HDF 框架默认 stub 提供）。

## 变更检查清单

### 新增API

- [ ] 声明位置符合"命名与风格"规则：C API 放 `interfaces/include/`，VDI 方法加默认 no-op 实现于 `interfaces/v1_1/ivibrator_interface_vdi.h` + `hdi_impl/vibrator_interface_impl.cpp`，HDI 方法经跨仓 IDL 评审后加 override 于 `hdi_service_2.0/vibrator_if_service.{h,cpp}`。
- [ ] 错误码已在定义头文件中追加：业务码加在 `interfaces/include/vibrator_type.h` 的 `enum VibratorStatus` 末尾（`BUTT` 前），通用码复用 `hdf_base.h`。
- [ ] 权限/syscap/适配范围已评估并声明：本仓不声明权限/syscap，但需在跨仓 IDL 评审与 miscservices 同步评估。
- [ ] 模块特有同步点：①HDI IDL 变更同步跨仓 `drivers/interface/vibrator/v2_0/` 评审 + 本仓 `hdi_service_2.0/` override + 下游 miscservices/音频框架；②VDI 抽象方法新增同步产品厂商 VDI 实现；③ioctl 命令新增同步内核侧 `hdf_misc_vibrator` 驱动；④特性开关翻转同步 `bundle.json` features 列表；⑤versionscript 导出符号新增同步 ABI 文档。
- [ ] 单测/fuzz 已新增：HDI 方法加 `test/fuzztest/<method>_fuzzer/` + `test/unittest/hdi/hdi_unittest_vibrator_test.cpp` 用例；C API 加 `test/unittest/common/hdf_vibrator_test.cpp` 用例（标注测试目标名）。
- [ ] [api-inventory.md](api-inventory.md) 与 [vibrator-Api.md](vibrator-Api.md) 已同步新条目。
- [ ] DFX 已加：HDI 方法加 `StartTrace`/`FinishTrace`，错误路径加 `HDF_LOGE`。

### 修改API

- [ ] 签名/语义/返回值变化的影响域已核对：消费者视图（miscservices / 音频框架 / 产品 VDI）中的已知消费方。
- [ ] 兼容性评估完成：HDI IDL 方法签名/类型顺序变更需 HDI 评审（禁删改重排，仅追加）；`DeviceVibratorInfo` 默认值变更需评估多设备多振动器感知；`VibratorMode` 枚举值变更需评估 HAL `Stop` 的模式校验逻辑。
- [ ] 序列化/协议变更的两侧（Proxy/Stub）已同步：IDL 改后由 `hdi-gen` 重生成 proxy/stub（不手改生成产物），本仓 stub override 同步改。
- [ ] 相关知识条目已更新到新语义：[vibrator-Api.md](vibrator-Api.md) 对应五维表 + [vibrator-Api-Usage.md](vibrator-Api-Usage.md) 用法骨架。
- [ ] 锁顺序与并发不变量已核对：HAL `g_instanceMutex`→`priv->mutex`、chipset `g_*RegMutex`→`drvData->i2cMutex`，`Release` 持 reg mutex 跨 NULL-out + free 的不变量不得破坏。

### 删除/废弃API

- [ ] 消费方已确认（无消费或已迁移）：HDI 方法废弃需确认 miscservices/音频框架已迁移；VDI 方法废弃需确认产品厂商 VDI 已迁移。
- [ ] deprecated 标注与替代说明已给出：IDL 方法用 `@deprecated` + 替代方法注释（跨仓 IDL 评审流程）；C API 在 `vibrator_if.h` 注释中标注。
- [ ] [api-inventory.md](api-inventory.md) 稳定性边界声明未违反：versionscript 导出符号不得删除（仅能版本化废弃）；legacy `hdi_service/`（v1.3）整体废弃已声明，新功能不得在此开发。
- [ ] legacy 版本目录（`hdi_service/`）的 IDL 修改无构建验证风险：v1.3 不在活跃构建，修改仅用于历史兼容参考，不得引入新能力。
