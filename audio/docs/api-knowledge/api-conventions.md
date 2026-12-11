# audio API设计与变更约束

新增或修改本模块API前必读。本页是**API层面的模块铁律**；通用编码约束见 `AGENTS.md`（本仓无 `docs/knowledge/`，通用编码约束在 AGENTS.md 的"约束边界"段），不重复。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498`。本页规则必须从当前代码/构建配置中核实得出；社区通用规范仅在与本仓实际一致时引用。

## 命名与风格

- **HDI IDL**：接口定义在跨仓 `drivers/interface/audio`（v6_2），本仓不反向修改；接口名 `IAudio*`（`IAudioManager`/`IAudioAdapter`/`IAudioRender`/`IAudioCapture`/`IAudioCallback`），方法名 PascalCase。
- **VDI 头**：`interfaces/sound/v1_0/` 与 `interfaces/effect/v1_0/` 下的 C 结构体以 `Vdi` 后缀命名（`IAudioManagerVdi`/`AudioSampleAttributesVdi`/`AudioPortPinVdi`），枚举值以 `AUDIO_VDI_` 前缀；版本宏 `*_MAJOR_VERSION`/`*_MINOR_VERSION` 每头必带。新增字段/方法**追加**到结构体末尾，不插队、不删除、不改顺序。
- **遗留 HAL C API**：`interfaces/include/audio_*.h`，C 结构体无后缀（`AudioManager`/`AudioRender`），函数指针表风格；`GetAudioManagerFuncs` 等工厂函数小驼峰；`audio_internal.h` 的宏用 `UPPER_SNAKE`（`MAX_AUDIO_STREAM_NUM`/`SUPPORT_ADAPTER_NUM_MAX`）。
- **错误码**：`AUDIO_UHDF_ERR_CODE`（`hdi_service/primary_impl/include/audio_internal.h`）前缀 `AUDIO_ERR_`；HDF 通用错误码前缀 `HDF_`。
- **头文件放置**：对外 VDI 头放 `interfaces/sound/v1_0/`、`interfaces/effect/v1_0/`（`bundle.json` 的 `inner_kits` 已声明）；遗留 C API 放 `interfaces/include/`；内部实现头放 `hdi_service/primary_impl/include/`、`hdi_service/primary_impl/vdi_src/`、`effect/model/include/`。

## 错误码

- 本模块错误码定义于 `hdi_service/primary_impl/include/audio_internal.h` 的 `AUDIO_UHDF_ERR_CODE`：`AUDIO_SUCCESS=0`、`AUDIO_ERR_INTERNAL=-1`、`AUDIO_ERR_NOT_SUPPORT=-2`、`AUDIO_ERR_INVALID_PARAM=-3`、`AUDIO_ERR_INVALID_OBJECT=-4`、`AUDIO_ERR_MALLOC_FAIL=-6`、`AUDIO_ERR_NOTREADY=-7001`、`AUDIO_ERR_AI_BUSY=-7002`、`AUDIO_ERR_AO_BUSY=-7003`。
- 新增错误码规则：值域负值，追加不复用，命名 `AUDIO_ERR_<语义>`；与公共 HDF 错误码（`hdf_base.h` 的 `HDF_ERR_INVALID_PARAM` 等）区分使用——对上层 HDF 接口边界用 HDF 码，内部实现用 `AUDIO_ERR_*`。
- 关键区分：`AUDIO_ERR_AO_BUSY=-7003`（渲染忙）与 `AUDIO_ERR_AI_BUSY=-7002`（录音忙）不可混用；`AUDIO_ERR_NOTREADY=-7001`（适配器未就绪）与 `AUDIO_ERR_INVALID_OBJECT=-4`（对象无效）按是否已初始化区分。

## 权限与安全

- 本仓 HDI/VDI 接口无 `ohos.permission.*` 声明；权限控制在调用方（audio_service/multimedia 系统服务侧），本仓服务端经 HDF 设备类 `DEVICE_CLASS_AUDIO`（`HdfDeviceSetClass`）与 IPC 框架鉴权。
- 系统 API 边界：本仓面向系统服务与厂商，无三方应用直连入口；原生套件/NAPI 音频 API 在 multimedia 仓。
- 敏感信息约束：`AudioDevDump` 的 dump 内容按 `range`（brief/full）控制；日志不得输出 PCM 原始数据；`HDF_LOG_TAG` 统一为 `HDF_AUDIO_PRIMARY_DRV`/`HDF_AUDIO_PRIMARY_IMPL`/`HDF_AUDIO_EFFECT`（见各源文件头）。
- 厂商 .so 加载路径固定 `/vendor/lib64/`（64 位）/`/vendor/lib/`（32 位），文件名 `<name>.z.so`（见 `effect/model/src/effect_model.c` 的 `LoadLibraryByName`）；厂商 .so 须自行做边界校验（`bounds_checking_function:libsec_shared`）。

## 兼容性与版本

- **HDI 版本化**：当前活跃 v6_2（`drivers_interface_audio:libaudio_stub_6.2`/`libaudio_proxy_6.2`）；IDL 变更走跨仓 `drivers/interface/audio` HDI 接口评审，本仓不手改 IDL，亦不手改 `hdi-gen` 生成物；新版本（v6_3 等）需新增版本目录并保留旧版本库。
- **VDI 版本化**：`interfaces/sound/v1_0/`、`interfaces/effect/v1_0/` 按 `*_MAJOR_VERSION`/`*_MINOR_VERSION` 管理；minor 升级追加字段/方法、不破坏二进制兼容；major 升级新建版本目录（如 v1_1/ 等，当前不存在）；旧版本头与 `hdi_service/primary_impl/vdi_src/` 桥接实现须同步。
- **序列化与序列化结构**：HDI sbuf 编解码由 `drivers_interface_audio:libaudio_stub_6.2` 生成；`AudioSampleAttributesVdi` 等 VDI 结构含 `__attribute__((aligned(8)))` 对齐约束（`audio_types_vdi.h`），变更字段顺序/类型破坏厂商 .so 兼容，禁止重排。
- **枚举与 ID**：`AudioPortPin`/`AudioPortPinVdi` 的 pin 值是厂商契约（如 `PIN_OUT_SPEAKER=0x1`、`PIN_IN_MIC=0x8000001u`），新增值追加不重排；`AudioExtParamKey`/`AudioExtParamKeyVdi` 的 key 值（如 `AUDIO_EXT_PARAM_KEY_LOWPOWER=1000`）跨服务同步，变更须评估 audio_service/multimedia 影响。
- **遗留 HAL C API**：自由演进，无兼容承诺；新需求应走 HDI/VDI，不在 `interfaces/include/` 扩展。

## syscap与产品适配

- syscap：本仓不直接声明 syscap（原生套件/NAPI 音频 API 在 multimedia 仓）；`bundle.json` 的 `adapted_system_type` 为 `["standard", "small"]`。
- 特性开关与 API 行为：`audio.gni` 的 21 个 `declare_args()` 决定编译路径——`drivers_peripheral_audio_feature_community=true` 走 `hdi_service/primary_impl/src/`（遗留 HAL），`false` 走 `hdi_service/primary_impl/vdi_src/`（VDI）；`drivers_peripheral_audio_feature_effect` 控制音效模型构建；`drivers_peripheral_audio_feature_alsa_lib` 控制 ALSA 路径；`drivers_peripheral_audio_feature_offload`/`_multichannel`/`_frame_ec` 控制对应能力。
- 适配范围：`community`（社区裁剪）与 `rich_device` 互斥，同时 true 行为未定义（`AGENTS.md` 项目特定陷阱）；`p7885` 为特定芯片开关，定义 `AUDIO_HAL_P7885` 改变 `PATHPLAN_COUNT`。
- 开关双写铁律：`audio.gni` 的 `declare_args()` 默认值与 `bundle.json` 的 `component.features` 列表必须双向同步；`audio.gni` 内对应 `if` 块的 `defines` 也要同步（如 `ALSA_LIB_MODE`/`AUDIO_HAL_NOTSUPPORT_PATHSELECT`）。

## DFX要求

- DFX 开关：`audio.gni` 的 `drivers_peripheral_audio_feature_hicollie_enable`/`_hitrace_enable`/`_hisysevent_enable` 默认 true（非 community）；DFX 实现库 `libaudio_dfx_static`（`audio_dfx/BUILD.gn`），头 `audio_dfx/include/audio_dfx.h`。
- HiTrace：`HdfAudioStartTrace`/`HdfAudioFinishTrace`（`audio_dfx.h`）包裹关键路径（如 `effect/model/src/effect_control.c` 的 `EffectProcess`）；新增耗时/关键路径须加 trace。
- HiSysEvent：`AudioDfxSysEventError`（`audio_dfx.h`）上报错误事件，`SetTimer`/`CancelTimer` 提供超时检测（`MANAGE_TIMETHRESHOLD=200`、`TIME_THRESHOLD=30`）；新增 API 错误路径须评估是否触发 HiSysEvent。
- HiLog：`HDF_LOG_TAG` 统一前缀 `HDF_AUDIO_*`；`enable_audio_hal_hdf_log=true`（`audio.gni`）控制 HDF 日志版本编译。
- 内存回收：`drivers_peripheral_audio_feature_reclaim_memory=true` 定义 `AUDIO_RECLAIM_MEMORY_ENABLE`，启用 `IncreaseCounter`/`DecreaseCounter`/`TrigerMemoryReclaim`（`audio_dfx.h`）。

## 变更检查清单

### 新增API

- [ ] 声明位置符合"命名与风格"规则：HDI 走跨仓 `drivers/interface/audio` IDL 评审；VDI 追加到 `interfaces/sound/v1_0/` 或 `interfaces/effect/v1_0/` 对应版本目录；遗留 C API 追加到 `interfaces/include/`（不推荐）
- [ ] 错误码已在 `hdi_service/primary_impl/include/audio_internal.h` 的 `AUDIO_UHDF_ERR_CODE` 追加（不复用现有值）
- [ ] 权限/syscap/适配范围已评估：本仓无权限声明，确认调用方侧权限；特性开关翻转已同步 `audio.gni` 与 `bundle.json`
- [ ] VDI 新增字段追加到结构体末尾，版本宏 `*_MINOR_VERSION` 评估是否递增；`hdi_service/primary_impl/vdi_src/` 桥接实现已同步
- [ ] DFX 埋点已新增（HiTrace/HiSysEvent/HiLog），开关已在 `audio.gni` 评估
- [ ] 单测/接口测试已新增：`test/unittest/common/` 或 `effect/test/unittest/` 下加用例，标注测试目标名
- [ ] [api-inventory.md](api-inventory.md) 与 [audio-Api.md](audio-Api.md) 已同步新条目

### 修改API

- [ ] 签名/语义/返回值变化的影响域已核对：HDI 变更影响上层 audio_service/multimedia（跨仓 proxy）；VDI 变更影响厂商 .so；遗留 C API 变更影响 community 构建 HAL
- [ ] 兼容性评估完成：VDI 结构体字段顺序/类型不可变（破坏厂商 .so 二进制兼容）；HDI 走版本化评审
- [ ] 序列化/协议变更的两侧（Proxy/Stub）已同步：`drivers_interface_audio:libaudio_stub_6.2`/`libaudio_proxy_6.2` 重新生成
- [ ] 相关知识条目已更新到新语义

### 删除/废弃API

- [ ] 消费方已确认（无消费或已迁移）：VDI 删除须确认所有厂商 .so 已迁移；HDI 废弃须确认上层 audio_service 已切换
- [ ] deprecated 标注与替代说明已给出（头文件注释 `@deprecated`）
- [ ] [api-inventory.md](api-inventory.md) 稳定性边界声明未违反：VDI 版本化接口不删字段只追加；HDI 走版本废弃流程
- [ ] 遗留 HAL C API（`interfaces/include/`）删除须确认 community 构建无引用
