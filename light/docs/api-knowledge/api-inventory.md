# light API清单

本模块全部对外API面的盘点。3类API面（A1 Inner API / A3 HDI接口 / A8 配置声明格式），共4组。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498`。每组的契约详情见 [API实体知识](light-Api.md)；本页只回答"有什么、给谁用、多稳定"。

## API分类总览

| API类别 | 覆盖内容（目录/头文件） | 主要消费者 | 稳定性 | 详细条目 |
|---|---|---|---|---|
| Inner API（C++ innerkits） | `interfaces/include/light_if.h`、`interfaces/include/light_type.h` | hdi_impl层、系统服务（lite系统直连HAL） | 自由演进 | HAL-C-API |
| HDI接口 | `hdi_service/`（实现跨仓IDL）；`interfaces/v1_0/`（VDI契约） | 上层服务（battery_manager等）↔驱动；hdi_service↔hdi_impl | HDI版本化；VDI自由演进 | HDI-Service；VDI-Interface |
| 配置声明格式 | `light.gni` | 构建系统、芯片适配 | 自由演进 | Feature-Switches |

## 各API面明细

### 1. Inner API（C++ innerkits）

| 头文件 | 库（BUILD.gn目标） | 接口组/类 | 用途一句话 | 条目 |
|---|---|---|---|---|
| `interfaces/include/light_if.h` | `hdi_light`（`hal/BUILD.gn`） | `LightInterface`（C结构体函数指针） | 灯光控制C接口：查询灯信息、开关灯、设闪烁 | HAL-C-API |

### 2. HDI接口

| IDL文件（interface） | 版本 | 服务端实现 | 客户端形态 | 条目 |
|---|---|---|---|---|
| `drivers/interface/light/v1_0/ILightInterface.idl`（跨仓） | 1.0 | `hdi_service/light_if_service.cpp`（`LightIfService`） | 生成proxy（`liblight_proxy_1.0`，跨仓） | HDI-Service |
| `interfaces/v1_0/ilight_interface_vdi.h`（本仓VDI抽象类） | 1（moduleVersion） | `hdi_impl/light_interface_impl.cpp`（`LightInterfaceImpl`） | hdi_service通过`HdfLoadVdi`动态加载 | VDI-Interface |

### 3. 配置声明格式

| 格式 | 典型文件位置 | 声明对象 | 解析方 | 条目 |
|---|---|---|---|---|
| GN `declare_args` | `light.gni` | 3个特性开关（`drivers_peripheral_light_feature_community`、`drivers_peripheral_light_feature_model`、`drivers_peripheral_light_feature_lite_support_test`） | 构建系统 | Feature-Switches |

## 消费者视图

| API面 | 已知主要消费方 | 跨仓同步点（如有） |
|---|---|---|
| HDI Service（ILightInterface） | battery_manager（电池指示灯）、notification子系统 | IDL变更需同步跨仓 `drivers/interface/light/v1_0/ILightInterface.idl` + 消费方proxy |
| VDI Interface（ILightInterfaceVdi） | hdi_service层（本仓内） | 无跨仓；VDI版本号需与hdi_service的`HdfGetVdiVersion`校验一致 |
| HAL C Interface（LightInterface） | hdi_impl层（本仓内）、lite系统直连 | 无跨仓；inner_kits头文件`light_if.h`/`light_type.h`变更需评估下游 |
| Feature Switches（light.gni） | 构建系统、芯片适配 | 特性开关变更需同步 `bundle.json` features列表 |

## 稳定性与变更边界

- **自由演进**：HAL C接口（`light_if.h`/`light_type.h`）和VDI接口（`interfaces/v1_0/`）为仓内契约，无跨仓兼容承诺，可随版本变更，但inner_kits暴露的头文件变更需评估下游编译。
- **需跨仓同步**：HDI Service实现跨仓IDL `drivers/interface/light/v1_0/ILightInterface.idl`——IDL方法签名、`LightTypes.idl`中struct字段顺序为ABI契约，变更需走HDI接口评审并同步消费方（battery_manager）。
- **HDI版本化**：当前仅v1_0单版本；新增主版本需新建版本目录并同步 `bundle.json` 的 `sub_component` 与外围仓 `sa_profile`。
