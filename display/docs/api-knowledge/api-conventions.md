# display API设计与变更约束

新增或修改本模块API前必读。本页是**API层面的模块铁律**；通用编码约束见兄弟目录 docs/knowledge/（本仓暂无，通用约束以 `AGENTS.md` 与 `drivers/peripheral/AGENTS.md` 为准），不重复。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09 | 代码路径均相对仓根解析
> 本页规则必须从当前代码/构建配置中核实得出；社区通用规范仅在与本仓实际一致时引用。

## 命名与风格

- 公共 C API 头文件统一置于 `interfaces/include/`，文件名前缀 `display_`（`display_type.h`、`display_gralloc.h`、`display_layer.h`、`display_gfx.h`、`display_vgu.h`、`display_device.h`）；每个头文件一个函数指针表（`GrallocFuncs`/`LayerFuncs`/`GfxFuncs`/`VGUFuncs`/`DeviceFuncs`）配 `XxxInitialize`/`XxxUninitialize` 入口。
- 函数指针表内方法以 `动词+对象` 命名（`AllocMem`、`SetLayerBuffer`、`GetDisplayCapability`），返回 `int32_t`（0 成功，`DispErrCode` 负值失败）；`void` 返回的释放类方法（如 `FreeMem`）例外。
- VDI 抽象类置于 `composer/hdi_service/include/` 与 `buffer/hdi_service/include/`，命名 `IDisplayComposerVdi`/`IDisplayBufferVdi`，C 工厂符号命名 `CreateXxxVdi`/`DestroyXxxVdi`；V1_1 扩展类名加版本后缀 `IDisplayComposerVdiV1_1`、工厂 `CreateComposerVdiV1_1`。
- HDI 服务桩类置于同名 include 目录（如 `composer/hdi_service/include/`），命名 `XxxService`，继承跨仓 IDL 生成的 `IXxx`（如 `DisplayComposerService : public V1_6::IDisplayComposer`）。
- HAL 适配接口置于 `hal/default_standard/include/`（标准系统）或 `hal/`（lite），命名 `XxxFuncs` 配 `XxxInitialize`/`XxxUninitialize`。

## 错误码

- 公共 C API 错误码统一定义于 `interfaces/include/display_type.h` 的 `DispErrCode`（`DISPLAY_SUCCESS=0`、`DISPLAY_FAILURE=-1`、`DISPLAY_FD_ERR=-2`、`DISPLAY_PARAM_ERR=-3`、`DISPLAY_NULL_PTR=-4`、`DISPLAY_NOT_SUPPORT=-5`、`DISPLAY_NOMEM=-6`、`DISPLAY_SYS_BUSY=-7`、`DISPLAY_NOT_PERM=-8`）；新增错误码追加于该枚举，不复用既有值。
- VGU 独立错误码域 `VGUResult`（`VGU_SUCCESS=0`、`VGU_NO_SUPPORT=-1`、`VGU_OPERATION_FAILED=-2` 等），定义于 `interfaces/include/display_vgu.h`。
- HDI 服务桩返回 HDI 通用码（`HDF_SUCCESS=0`，负值失败），由跨仓 `hdf_core` 定义。
- VDI 可选方法未实现时返回 `NOT_SUPPORT=-2`（见 `buffer/hdi_service/include/idisplay_buffer_vdi.h` 的 `IsSupportAllocPassthrough` 默认实现），新增可选 VDI 方法沿用此约定。
- 新增错误码规则：追加不复用，值域不与既有码冲突；公共码（HDF/HDF_ERR_*）与本仓码（DispErrCode）按调用层级区分，不在同一接口混用。

## 权限与安全

- 公共 C HAL API 与 VDI 无显式 `ohos.permission.*` 声明；属系统内部 HAL/驱动，在 host 进程内运行。
- Composer host 进程 DAC 参数声明于 `composer/hdi_service/src/composer_host.para.dac`，新增 host 权限参数须同步该文件。
- HDI 服务 IPC 入口的 AccessToken/token 校验由 HDF 框架与跨仓 IDL 约定，本仓不自行实现；新增服务方法如需权限校验须在 IDL 侧声明。
- 敏感信息约束：日志使用 `utils/include/display_log.h` 宏（`DISPLAY_LOGI`、`DISPLAY_LOGW`、`DISPLAY_LOGE`，LOG_DOMAIN `0xD002515`），不得输出 buffer 物理地址、handle 私有数据等敏感内容；`HDF_BUFFER_MAX_ERROR_COUNT=30` 限制错误日志刷屏。

## 兼容性与版本

- **HDI/IDL 版本化**：Composer（v1_0-v1_6）与 Buffer（v1_0-v1_4）所有版本全部活跃构建，修改旧版本须保持向后兼容；新增 HDI 版本须与跨仓 `drivers/interface/display/` 版本号一致。IDL 定义在跨仓 `drivers/interface/display/`，本仓是服务端实现方——**禁止直接修改跨仓 IDL**，IDL 变更须走 HDI 接口评审并同步本仓 stub 实现。
- **IPC 与序列化**：stub 库版本（如 `libdisplay_composer_stub_1.0`~`1.6`）冻结，禁止重排/删除接口方法；`sptr<HdifdParcelable>`/`NativeBuffer`/SMQ 序列化结构变更须两侧（proxy/stub）同步并评估兼容性。
- **VDI 接口**：VDI 抽象类方法可新增（向后兼容），不可删除/重排既有纯虚方法；V1_1 以继承扩展（`IDisplayComposerVdiV1_1 : public IDisplayComposerVdi`），不在原类塞方法。
- **公共 C API**：`interfaces/include/` 头文件签名变更属自由演进，但须同步 composer/buffer 实现与下游 RenderService/Graphic Framework；函数指针表内新增方法追加于末尾，不插入/重排。
- **枚举与 ID**：`devId` 0~4；`SetLayerZorder` 0~255；`SetLayerPriority` 0~100；新增枚举值追加于 `*_BUTT` 之前。

## syscap与产品适配

- 部件 `drivers_peripheral_display`（subsystem `hdf`），`adapted_system_type` 为 `standard` 与 `small`（见 `bundle.json`）；lite 系统走 `ohos_lite` 路径（`hal:hdi_display`）。
- 特性开关置于 `display_config.gni` 的 `declare_args()`，共 5 个：`drivers_peripheral_display_community`、`drivers_peripheral_display_hicollie_enable`、`drivers_peripheral_display_vdi_default`、`drivers_peripheral_display_bootstrap_hotplug`、`drivers_peripheral_display_feature_p7885`；`bundle.json` features 列表须与之一致。
- 派生宏经 `display_defines` 传递：`DISPLAY_COMMUNITY`、`COMPOSER_VDI_DEFAULT_LIBRARY_ENABLE`/`BUFFER_VDI_DEFAULT_LIBRARY_ENABLE`、`DISPLAY_HICOLLIE_ENABLE`、`DISPLAY_P7885`；各 BUILD.gn 须经 `defines += display_defines` 消费。
- HiCollie 自动启用：非 community 构建时 `drivers_peripheral_display_hicollie_enable` 被强制为 true 并加 `DISPLAY_HICOLLIE_ENABLE`，构建须带 `hicollie:libhicollie` 依赖；community 构建须关闭。

## DFX要求

- 日志统一用 `utils/include/display_log.h` 宏，LOG_TAG `DISP`、LOG_DOMAIN `0xD002515`；新增代码沿用此 domain 与 tag。
- HiTrace：构建依赖 `hitrace:hitrace_meter`，新增耗时/跨进程路径须打 trace。
- HiCollie：非 community 构建自动启用（`DISPLAY_HICOLLIE_ENABLE`），新增显示关键路径（Commit/AllocMem/Mmap）须经 `buffer/hdi_service/dfx/display_buffer_dfx.cpp` 等 DFX 模块埋点。
- dump：Composer 服务在非 user 构建下编译 dump 模块（`display_dump_disp.cpp`/`display_dump_service.cpp`/`display_dump_vdi.cpp`，宏 `DISPLAY_COMPOSER_SERVICE_HIDUMPER`/`DISPLAY_COMSPOER_DEBUG_DUMP`），新增 dump 信息须在这些文件追加。

## 变更检查清单

### 新增API

- [ ] 声明位置符合"命名与风格"规则（公共 C 头在 `interfaces/include/`，VDI 在 `composer/hdi_service/include/` 或 `buffer/hdi_service/include/`，桩在对应 include 目录）
- [ ] 错误码已在 `display_type.h`（或 `display_vgu.h`）的对应枚举追加
- [ ] 权限/syscap/适配范围已评估：`display_config.gni` 开关与 `bundle.json` features 同步
- [ ] 跨层同步点已核对：IDL 在 `drivers/interface/display/`（走评审）、stub 库版本、VDI `.so` 名、`display_defines` 宏
- [ ] 单测/fuzz 已新增（Composer 走 `composer/test/`，Buffer 走 `buffer/test/`），标注测试目标名
- [ ] [api-inventory.md](api-inventory.md) 与 [display-Api.md](display-Api.md) 已同步新条目

### 修改API

- [ ] 签名/语义/返回值变化的影响域已核对（消费者视图中的已知消费方：RenderService/Graphic Framework）
- [ ] 兼容性评估完成：公共 C API 函数指针表只追加不插入；VDI 用继承扩展；HDI stub 版本冻结
- [ ] 序列化/协议变更的两侧（proxy/stub）已同步（`sptr<HdifdParcelable>`、SMQ 命令通道）
- [ ] 相关知识条目已更新到新语义

### 删除/废弃API

- [ ] 消费方已确认（无消费或已迁移）；deprecated 标注与替代说明已给出
- [ ] 旧 HDI 版本保留向后兼容（所有版本活跃构建，不删旧版本桩）
- [ ] [api-inventory.md](api-inventory.md) 稳定性边界声明未违反
