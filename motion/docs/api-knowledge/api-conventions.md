# motion API设计与变更约束

新增或修改本模块API前必读。本页是**API层面的模块铁律**；通用编码约束见 [../knowledge/coding-standards.md]（本仓暂无knowledge目录，待建立后链接），不重复。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498`。本页规则必须从当前代码/构建配置中核实得出；社区通用规范仅在与本仓实际一致时引用。

## 命名与风格

- HDI接口方法采用大驼峰命名（`EnableMotion`/`DisableMotion`/`Register`/`Unregister`/`SetMotionConfig`），与跨仓 `drivers/interface/motion` IDL定义一致；本仓实现类 `MotionIfService` 继承IDL生成的 `IMotionInterface`，override方法签名不得偏离IDL声明。
- VDI接口方法采用大驼峰+`Motion`后缀（`InitMotion`/`EnableMotion`/`RegisterMotionCallback`/`UnregisterMotionCallback`/`SetMotionConfig`），命名空间统一 `OHOS::HDI::Motion::V1_1`；VDI头文件统一置于 `interfaces/v1_0/`（路径名v1_0但命名空间与宏声明为V1_1，沿用既有约定勿改）。
- C入口导出符号固定为 `MotionInterfaceImplGetInstance`（`hdi_service/motion_if_service.cpp`），由 `libmotion_interface_service_1.1.versionscript` 限定导出；驱动描述导出符号固定为 `driverDesc`（`hdi_service/libmotion_driver.versionscript`）。
- 特性开关命名前缀 `drivers_peripheral_motion_feature_`（`motion.gni`），与 `bundle.json` features列表条目一一对应。
- 头文件放置规则：VDI契约头文件置于 `interfaces/v1_0/`；实现头文件置于 `hdi_service/`；日志宏置于 `utils/include/`。

## 错误码

- 本模块不定义专属错误码头文件，统一使用HDF公共错误码（`hdf_base.h`）：`HDF_SUCCESS`（0）、`HDF_FAILURE`（-1）、`HDF_ERR_INVALID_PARAM`。
- motionType校验规则（`CheckMotionType`，`hdi_service/motion_if_service.cpp`）：`motionType > 1000`（`HDF_MOTION_TYPE_SECTION`）视为扩展区直接通过；`HDF_MOTION_TYPE_PICKUP <= motionType < HDF_MOTION_TYPE_MAX` 通过；其余返回 `HDF_ERR_INVALID_PARAM`。
- 新增错误返回路径时复用HDF公共码，禁止引入模块私有错误码枚举；如需细化错误需先评估是否应作为VDI实现侧日志而非HDI返回码。

## 权限与安全

- 本模块HDI入口无 `ohos.permission.*` 声明，IPC入口校验 `HdfRemoteGetCallingPid() > 0`（`hdi_service/motion_if_service.cpp` 各方法入口），pid非法返回 `HDF_FAILURE`。
- 无系统应用限制声明；实际访问控制由上层MSDP服务与HDF驱动框架策略决定，本仓不做额外token校验。
- 敏感信息约束：`EnableMotion`/`DisableMotion` 对 `motionType <= HDF_MOTION_TYPE_SECTION`（1000）记INFO日志，超出范围的扩展类型不记motionType值（避免扩展类型枚举值泄露）；`SetMotionConfig` 无条件记motionType INFO日志但**不记data内容**（可能含波形参数）。

## 兼容性与版本

- **IPC与序列化**：HDI接口码由hdi-gen从IDL自动生成，本仓无手写接口码枚举；IDL方法签名禁删改重排，新方法只能追加。`HdfMotionEvent`（跨仓 `MotionTypes.idl`）字段顺序是ABI契约，新增字段必须追加在末尾，禁止中间插入。
- **枚举与ID**：`HdfMotionTypeTag` 枚举值顺序是ABI契约，已有值位置禁改；新增动作类型必须在 `HDF_MOTION_TYPE_MAX` **之前**追加。注意v1_0与v1_1的 `HDF_MOTION_TYPE_MAX` 值不同（v1_1在 `STEP_COUNTER` 后新增了 `TOUCH_LINK`/`HOVER`/`PUT_IN_POCKET`/`RESERVED`），跨版本传递枚举值时须核对目标版本的枚举定义。
- **双版本构建**：v1_0（@since 3.2）与v1_1（@since 4.0）同时活跃构建，v1_1通过 `proxy_deps`/`stub_deps` 指向v1_0复用回调接口（`IMotionCallback.idl` 仅v1_0定义）。`Register`/`Unregister` 在v1_0与v1_1语义一致，`SetMotionConfig` 仅v1_1有。
- **VDI二进制契约**：`WrapperMotionVdi`（`interfaces/v1_0/imotion_interface_vdi.h`）的 `struct HdfVdiBase base` + `IMotionInterfaceVdi *motionModule` 字段顺序是二进制契约，禁止改顺序或插入字段；`HdfMotionEventVdi`（`interfaces/v1_0/imotion_callback_vdi.h`）同理。VDI版本号当前固定为1（`GetMotionVdiImpl` 校验 `HdfGetVdiVersion` 返回1）。
- **HDI版本化**：IDL变更走 `drivers/interface/motion` 的HDI接口评审，本仓是stub实现方不得反向修改IDL；IDL变更后须同步本仓实现。

## syscap与产品适配

- `bundle.json` 声明 `syscap` 为空数组（motion无对外syscap声明，动作检测能力不直接对三方应用暴露）。
- `adapted_system_type` = `["standard", "small"]`，不适配 `mini` 系统；新增能力须评估在small系统（liteOS）的可用性。
- 特性开关（`motion.gni`）：`drivers_peripheral_motion_feature_community`（默认true，社区版构建标记）、`drivers_peripheral_motion_feature_model`（默认false，门控测试目标构建）、`motion_c_utils_enable`（默认true，依赖 `global_parts_info.commonlibrary_c_utils` 是否存在）。翻转任一开关默认值须同步 `bundle.json` features列表。

## DFX要求

- HiTrace：`EnableMotion`/`DisableMotion`/`Register`/`Unregister`/`SetMotionConfig` 均用 `StartTrace(HITRACE_TAG_HDF, ...)`/`FinishTrace(HITRACE_TAG_HDF)` 包裹VDI调用（`hdi_service/motion_if_service.cpp`），新增方法须同样打点。
- HiLog：日志标签 `HDF_LOG_TAG = "uhdf_motion_service"`（`hdi_service/motion_if_service.cpp`），日志域 `LOG_DOMAIN = 0xD002516`（`utils/include/motion_uhdf_log.h`）；错误路径用 `HDF_LOGE`，正常路径用 `HDF_LOGI`。
- 无HiSysEvent声明文件（无 `hisysevent.yaml`）；新增需评估是否补充。
- 无dump支持声明；如需调试可经HDF框架的设备节点。

## 变更检查清单

### 新增API

- [ ] 声明位置符合"命名与风格"规则；VDI接口新增方法加到 `interfaces/v1_0/imotion_interface_vdi.h` 并在 `MotionIfService` 添加委托调用
- [ ] IDL层面的新增方法走跨仓 `drivers/interface/motion` 接口评审，不在本仓直接改IDL
- [ ] 权限/syscap/适配范围已评估并声明（motion当前无权限声明，新增需评估）
- [ ] motionType新增枚举值在 `HDF_MOTION_TYPE_MAX` 之前追加，且同步跨仓 `drivers/interface/motion/v1_0/MotionTypes.idl` 与 `drivers/interface/motion/v1_1/MotionTypes.idl`
- [ ] 新增HDI方法用 `StartTrace`/`FinishTrace` 包裹；错误路径用 `HDF_LOGE` 记日志
- [ ] 单测/fuzz已新增（测试目标名在 `test/unittest/hdi/` 或 `test/fuzztest/`），且 `drivers_peripheral_motion_feature_model` 为true时纳入构建
- [ ] [api-inventory.md] 与 [motion-Api.md] 已同步新条目

### 修改API

- [ ] 签名/语义/返回值变化的影响域已核对（消费方：上层MSDP服务经proxy；VDI实现方：厂商库）
- [ ] 兼容性评估完成：v1_0/v1_1双版本影响已评估，`IMotionCallback.idl` 变更须双版本验证
- [ ] VDI头文件（`interfaces/v1_0/`）变更已同步厂商实现库 `libhdi_motion_impl.z.so`
- [ ] `WrapperMotionVdi`/`HdfMotionEventVdi` 结构体字段顺序未改动
- [ ] 相关知识条目已更新到新语义

### 删除/废弃API

- [ ] 消费方已确认（上层MSDP服务无消费或已迁移）；deprecated标注与替代说明已给出
- [ ] [api-inventory.md] 稳定性边界声明未违反（HDI版本化接口禁直接删除，须经版本废弃流程）
- [ ] VDI接口删除须同步厂商实现库，且确认无在用的 `libhdi_motion_impl.z.so`
