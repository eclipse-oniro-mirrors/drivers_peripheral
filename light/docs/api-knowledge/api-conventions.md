# light API设计与变更约束

新增或修改本模块API前必读。本页是**API层面的模块铁律**；通用编码约束见 [../knowledge/coding-standards.md](../knowledge/coding-standards.md)（如存在），不重复。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498`。本页规则必须从当前代码/构建配置中核实得出；社区通用规范仅在与本仓实际一致时引用。

## 命名与风格

- **HDI接口**：跨仓IDL定义于 `drivers/interface/light/v1_0/ILightInterface.idl`，方法命名用驼峰（`GetLightInfo`/`TurnOnLight`/`TurnOnMultiLights`/`TurnOffLight`），本仓不可反向修改IDL——新增方法需走HDI接口评审后在跨仓IDL追加。
- **VDI接口**：本仓 `interfaces/v1_0/ilight_interface_vdi.h` 中 `ILightInterfaceVdi` 抽象类，方法命名与HDI一致；VDI类型加 `Vdi` 后缀（`HdfLightInfoVdi`/`HdfLightEffectVdi`/`HdfLightColorVdi`等），定义于 `interfaces/v1_0/ilight_type_vdi.h`。
- **HAL C接口**：`interfaces/include/light_if.h` 中 `LightInterface` 结构体用函数指针表风格（`int32_t (*Method)(...)`）；类型定义于 `interfaces/include/light_type.h`，枚举用全大写+下划线（`LIGHT_ID_BATTERY`/`LIGHT_FLASH_BLINK`），struct用驼峰（`LightInfo`/`LightEffect`）。
- **头文件放置规则**：对外暴露的C接口必须放 `interfaces/include/`；VDI契约放 `interfaces/v1_0/`；HDI实现放 `hdi_service/`；VDI实现放 `hdi_impl/`；HAL实现放 `hal/`。内部辅助函数不入 `interfaces/`。
- **命名空间**：HDI/VDI层C++命名空间为 `OHOS::HDI::Light::V1_0`；HAL层为C `extern "C"` 无命名空间。

## 错误码

- **本模块错误码定义头文件**：`interfaces/include/light_type.h` 的 `LightStatus` 枚举——`LIGHT_SUCCESS`(0)、`LIGHT_NOT_SUPPORT`(-1)、`LIGHT_NOT_FLASH`(-2)、`LIGHT_NOT_BRIGHTNESS`(-3)。
- **HDF通用错误码**：`HDF_SUCCESS`(0)、`HDF_FAILURE`(-1)、`HDF_ERR_INVALID_PARAM`(-2)、`HDF_ERR_NOT_SUPPORT`(-3)、`HDF_DEV_ERR_NO_MEMORY`(-12)——来自跨仓 `hdf_core` 的 `hdf_base.h`，本仓不定义。
- **新增错误码规则**：灯光业务码追加在 `LightStatus` 枚举末尾（`LIGHT_NOT_BRIGHTNESS` 之后），不复用已有码值；HDF通用码直接使用跨仓定义，不在本仓新增。
- **易混码区分**：`LIGHT_NOT_SUPPORT`(-1)与 `HDF_FAILURE`(-1)值相同但语义不同——前者为灯光业务层"灯ID不支持"，后者为通用失败；`LightStatus` 码仅由HAL层 `OnLightValidityJudgment` 返回，VDI/HDI层透传。

## 权限与安全

- **新增API的权限声明**：本模块无 `ohos.permission.*` 声明；HDI IPC入口由HDF框架管控，消费方需在设备进程空间内调用。
- **系统API边界**：本模块为驱动外设层，仅系统服务（battery_manager等）可通过HDI proxy调用；无三方应用直接访问路径。
- **敏感信息约束**：`lightName` 最长16字节（`NAME_MAX_LEN`/`LIGHT_NAME_MAX_LEN`），`strcpy_s` 防溢出；dump输出（`hal/src/light_dump.c`）包含灯光ID、状态、亮度值、闪烁参数，不含敏感用户数据。

## 兼容性与版本

- **HDI版本化**：当前仅v1_0单版本（`drivers/interface/light/v1_0/`）。IDL方法签名和 `LightTypes.idl` struct字段顺序为ABI契约，禁删改重排；新增方法追加在IDL末尾，新增struct字段追加在末尾。新增主版本需新建对应版本目录（如 v2_0）并同步 `bundle.json` 的 `sub_component` + 外围仓 `sa_profile` 的 `min_hdi_proxy_version`。
- **VDI版本**：`moduleVersion`=1（`hdi_impl/light_interface_impl.cpp` 的 `g_lightVdi.base.moduleVersion`），hdi_service通过 `HdfGetVdiVersion` 校验必须为1。VDI为本仓内契约，版本号变更需同步hdi_service的校验逻辑。
- **inner_kits头文件**：`bundle.json` 声明2个inner_kits——`//drivers/peripheral/light/hal:hdi_light`（头文件 `light_if.h`/`light_type.h`）和 `//drivers/peripheral/light/hdi_service:liblight_vdi_config`。头文件签名变更需评估下游编译（battery_manager等）。
- **IPC与序列化**：HDI层IPC经HDF框架（`LightInterfaceDriverDispatch` 转MessageParcel），接口token为 `u"ohos.hdi.light.v1_0.ILightInterface"`；HAL层IO协议sbuf格式为(lightId:int32 + opsCmd:int32 + payload:buffer/int32)，命令码定义于 `hal/include/light_controller.h` 的 `LightIoCmd`/`LightOpsCmd` 枚举——禁改已有码值。
- **枚举与ID**：`LightId`/`HdfLightIdVdi`（BATTERY=1, NOTIFICATIONS=2, ATTENTION=3, BUTT=4）为灯光ID契约，跨HAL/VDI/HDI三层一致，新增ID需三层同步。

## syscap与产品适配

- **syscap声明**：`bundle.json` 中 `syscap` 为空数组——本模块未声明SystemCapability，非三方应用可见API。
- **adapted_system_type**：`["standard", "small"]`——标准系统和小型系统均适配。lite系统（`ohos_lite`）下 `BUILD.gn` 仅构建 `hal:hdi_light`，不构建hdi_service/hdi_impl层。
- **特性开关**：`light.gni` 定义3个开关：
  - `drivers_peripheral_light_feature_community`=true（默认开启，控制 `hdi_impl:libhdi_light_impl` 是否编译；false时HDI服务无法加载VDI）
  - `drivers_peripheral_light_feature_model`=false
  - `drivers_peripheral_light_feature_lite_support_test`=false
- **c_utils条件依赖**：`light.gni` 检查 `global_parts_info.commonlibrary_c_utils` 是否存在，存在时 `c_utils_enable=true`，各BUILD.gn按此条件追加 `c_utils:utils` 依赖。
- **特性开关与API行为关系**：`community` 开关仅影响构建产物（是否编译hdi_impl层），不影响API签名；但关闭后HDI服务的 `GetLightVdiImpl` 会失败，所有灯光操作返回 `HDF_FAILURE`。

## DFX要求

- **HiLog**：日志domain为 `0xD002516`（`utils/include/light_uhdf_log.h` 的 `LOG_DOMAIN`），日志tag为 `uhdf_light_service`（各源文件 `HDF_LOG_TAG` 宏）。
- **HiTrace**：hdi_service层 `StartTrace`/`FinishTrace`（`HITRACE_TAG_HDF`）标注 `GetLightInfo`/`TurnOnLight`/`TurnOnMultiLights`/`TurnOffLight` 四个方法（`hdi_service/light_if_service.cpp`）。
- **dump支持**：`hal/src/light_dump.c` 的 `GetLightDump` 注册到devhost dump框架（`DevHostRegisterDumpHost`），支持 `-h`（帮助）和 `-c`（通道信息：灯光ID、状态、亮度、闪烁参数）两个子命令。
- **HiSysEvent**：本模块无hisysevent.yaml定义，新增API暂无HiSysEvent要求。

## 变更检查清单

### 新增API

- [ ] 声明位置符合"命名与风格"规则；HDI方法新增在跨仓IDL（走评审），VDI方法新增在 `interfaces/v1_0/`，HAL方法新增在 `interfaces/include/light_if.h`
- [ ] 错误码已在 `interfaces/include/light_type.h` 的 `LightStatus` 枚举末尾追加（业务码）或使用跨仓HDF通用码
- [ ] 权限/syscap/适配范围已评估并声明（本模块syscap为空，adapted_system_type为standard+small）
- [ ] HDI方法新增：跨仓 `drivers/interface/light/v1_0/ILightInterface.idl` 追加方法 + hdi_service实现 + hdi_impl实现 + hal实现（四层同步）
- [ ] VDI方法新增：`interfaces/v1_0/ilight_interface_vdi.h` 追加纯虚函数 + hdi_impl实现 + hdi_service调用（三层同步）
- [ ] HAL方法新增：`interfaces/include/light_if.h` 追加函数指针 + `interfaces/include/light_type.h` 追加类型 + hal实现 + `bundle.json` inner_kits头文件列表同步
- [ ] 特性开关新增：`light.gni` 的 `declare_args` 追加 + `bundle.json` features列表同步
- [ ] 单测/接口测试已新增（标注测试目标名，参考 `test/unittest/hdi/` 或 `test/unittest/common/`）
- [ ] [api-inventory.md](api-inventory.md) 与 [light-Api.md](light-Api.md) 已同步新条目

### 修改API

- [ ] 签名/语义/返回值变化的影响域已核对（HDI变更影响battery_manager等消费方；HAL C接口变更影响inner_kits下游）
- [ ] 兼容性评估完成（HDI方法签名/struct字段顺序为ABI契约，不兼容变更需新增版本）
- [ ] 序列化/协议变更的两侧（HAL层sbuf格式、HDI层IPC）已同步
- [ ] 相关知识条目已更新到新语义
- [ ] 特性开关默认值翻转已同步 `light.gni` + `bundle.json` features列表

### 删除/废弃API

- [ ] HDI方法禁删改（ABI契约），仅可标注废弃并新增替代方法
- [ ] HAL C接口/VDI接口为仓内契约，删除需确认无inner_kits下游引用
- [ ] [api-inventory.md](api-inventory.md) 稳定性边界声明未违反
