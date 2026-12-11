# light API场景用法

面向SDD需求开发的场景知识：**需求场景 → API组合 → 用法骨架 → 约束检查点**。每节回答"要做X需求，用哪些API、怎么组合、坑在哪"。场景选取标准：SDD需求开发中反复出现的调用模式（消费方接入、能力扩展、状态订阅、配置变更等）。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498`。单API契约见 [API实体知识](light-Api.md)；新增API规范见 [api-conventions.md](api-conventions.md)。

## 场景：作为上层服务通过HDI代理控制灯光

| 子维度 | 内容 |
|---|---|
| 需求描述 | 上层服务（如battery_manager电池指示灯、notification通知灯）需通过HDI代理开关灯光、设置闪烁效果。SDD设计时需先确定：调用方身份（系统服务）、权限（HDF IPC访问权限）、同步/异步边界（同步调用+硬件时序） |
| 涉及API | [HDI-Service](light-Api.md#hdi-serviceilightinterface-实现)：`ILightInterface::Get` → `GetLightInfo` / `TurnOnLight` / `TurnOffLight` / `TurnOnMultiLights` |
| 用法骨架 | 见下方代码块 |
| 约束检查点 | 1. `lightId` 必须为 `HDF_LIGHT_ID_BATTERY`(1)/`HDF_LIGHT_ID_NOTIFICATIONS`(2)/`HDF_LIGHT_ID_ATTENTION`(3)之一，`>=HDF_LIGHT_ID_BUTT`(4)返回 `LIGHT_NOT_SUPPORT`；2. `flashMode` 仅支持 `HDF_LIGHT_FLASH_NONE`(0)和 `HDF_LIGHT_FLASH_BLINK`(1)，`HDF_LIGHT_FLASH_GRADIENT`(2)返回 `LIGHT_NOT_FLASH`；3. BLINK模式下 `onTime`/`offTime` 不能为0，否则返回 `LIGHT_NOT_FLASH`；4. RGB分量范围0-255；5. 开灯后需配对关灯释放；6. `ILightInterface::Get` 返回proxy为nullptr时服务未就绪，需重试或报错 |
| 常见错误 | 返回 `LIGHT_NOT_SUPPORT` → 根因：lightId超范围或该灯ID硬件不支持 → 正确做法：先调 `GetLightInfo` 确认可用灯ID；返回 `LIGHT_NOT_FLASH` → 根因：GRADIENT模式不支持或BLINK模式onTime/offTime为0 → 正确做法：改用 `HDF_LIGHT_FLASH_NONE` 或 `HDF_LIGHT_FLASH_BLINK` 并设非零时长 |

```cpp
#include "v1_0/ilight_interface.h"
using namespace OHOS::HDI::Light::V1_0;

// 1. 获取HDI代理
sptr<ILightInterface> lightInterface = ILightInterface::Get();
if (lightInterface == nullptr) {
    // 服务未就绪，需重试或报错
    return;
}

// 2. 查询可用灯光信息
std::vector<HdfLightInfo> info;
int32_t ret = lightInterface->GetLightInfo(info);
if (ret != HDF_SUCCESS) {
    // 处理错误
    return;
}

// 3. 开灯（常亮红色）
HdfLightEffect effect;
effect.lightColor.colorValue.rgbColor.r = 255;
effect.lightColor.colorValue.rgbColor.g = 0;
effect.lightColor.colorValue.rgbColor.b = 0;
effect.flashEffect.flashMode = HDF_LIGHT_FLASH_NONE;
ret = lightInterface->TurnOnLight(HDF_LIGHT_ID_BATTERY, effect);
if (ret != HDF_SUCCESS) {
    // 处理错误（区分 LIGHT_NOT_SUPPORT / LIGHT_NOT_FLASH）
    return;
}

// 4. 关灯
ret = lightInterface->TurnOffLight(HDF_LIGHT_ID_BATTERY);
```

## 场景：作为HDI服务实现方接入VDI框架

| 子维度 | 内容 |
|---|---|
| 需求描述 | HDI服务侧（hdi_service）需加载VDI实现层（hdi_impl）完成灯光操作的实际执行。SDD设计时需先确定：VDI库文件名（`libhdi_light_impl.z.so`）、版本号（1）、社区版构建开关（`drivers_peripheral_light_feature_community`） |
| 涉及API | [HDI-Service](light-Api.md#hdi-serviceilightinterface-实现)：`LightIfService` 构造→`GetLightVdiImpl`→`HdfLoadVdi`/`HdfGetVdiVersion`；[VDI-Interface](light-Api.md#vdi-interfaceilightinterfacevdi)：`ILightInterfaceVdi::Init` / `GetLightInfo` / `TurnOnLight` / `TurnOffLight` |
| 用法骨架 | 见下方代码块 |
| 约束检查点 | 1. VDI版本必须为1（`HdfGetVdiVersion` 返回1），否则 `GetLightVdiImpl` 返回失败；2. `HDI_LIGHT_VDI_LIBNAME` 为 `"libhdi_light_impl.z.so"`，库文件需在chipset镜像安装路径；3. `LightIfService` 析构时必须调 `HdfCloseVdi(vdi_)` 释放VDI；4. `LightInterfaceImpl::Init` 会注册dump回调 `GetLightDump`，需确保 `hal/src/light_dump.c` 已编译入hdi_light库；5. `drivers_peripheral_light_feature_community=false` 时 `hdi_impl` 不编译，HDI服务无法加载VDI |
| 常见错误 | `GetLightVdiImpl` 返回 `HDF_FAILURE` → 根因：VDI库未找到或版本不匹配 → 正确做法：确认 `libhdi_light_impl.z.so` 已构建（community开关=true）且安装到chipset目录；`lightVdiImpl_ is nullptr` → 根因：VDI库已加载但 `VdiWrapperLight.lightModule` 为null → 正确做法：确认 `CreateLightVdiInstance` 已被调用（`HDF_VDI_INIT` 注册） |

```cpp
// hdi_service/light_if_service.cpp 中的VDI加载流程（框架已实现，此处说明机制）
// 1. 构造时加载VDI
LightIfService::LightIfService() {
    int32_t ret = GetLightVdiImpl();
    // ret != HDF_SUCCESS 时仅记录日志，后续调用会检查 lightVdiImpl_ == nullptr
}

// 2. GetLightVdiImpl 内部流程
vdi_ = HdfLoadVdi(HDI_LIGHT_VDI_LIBNAME);  // "libhdi_light_impl.z.so"
version = HdfGetVdiVersion(vdi_);           // 必须返回 1
vdiWrapperLight = reinterpret_cast<VdiWrapperLight*>(vdi_->vdiBase);
lightVdiImpl_ = vdiWrapperLight->lightModule;  // 取 ILightInterfaceVdi* 指针

// 3. 调用VDI方法（以TurnOnLight为例，含类型转换）
HdfLightEffectVdi lightEffectVdi;
lightEffectVdi.lightColor.colorValue.rgbColor.r = effect.lightColor.colorValue.rgbColor.r;
// ... 逐字段拷贝 RGB + WRGB + flashEffect
int32_t ret = lightVdiImpl_->TurnOnLight(lightId, lightEffectVdi);

// 4. 析构时释放
LightIfService::~LightIfService() {
    if (vdi_ != nullptr) {
        HdfCloseVdi(vdi_);
    }
}
```

## 场景：作为HAL适配方对接厂商灯光硬件

| 子维度 | 内容 |
|---|---|
| 需求描述 | 芯片厂商需适配具体灯光硬件，实现HAL层C接口与内核驱动对接。SDD设计时需先确定：HDF设备服务名（`hdf_light`）、IO命令码（`LightIoCmd`/`LightOpsCmd`）、灯光ID映射、支持的闪烁模式范围 |
| 涉及API | [HAL-C-API](light-Api.md#hal-c-interfacelightinterface)：`NewLightInterfaceInstance` / `FreeLightInterfaceInstance` / `GetLightInfo` / `TurnOnLight` / `TurnOnMultiLights` / `TurnOffLight`；`hal/include/light_controller.h` 的 `LightDevice` / `LightIoCmd` / `LightOpsCmd` |
| 用法骨架 | 见下方代码块 |
| 约束检查点 | 1. `HdfIoServiceBind("hdf_light")` 必须成功——内核驱动需先注册名为 `hdf_light` 的HDF设备服务；2. `NewLightInterfaceInstance` 初次调用初始化互斥锁和IO Service绑定，后续调用返回缓存实例（非线程安全的幂等初始化）；3. `GetLightInfo` 初次查询后缓存于 `lightInfoEntry`，后续调用直接返回缓存（不重新查询内核）；4. `OnLightValidityJudgment` 拒绝 `LIGHT_FLASH_GRADIENT` 模式——仅支持 `NONE` 和 `BLINK`；5. `TurnOnMultiLights` 的 `count` 范围1~48（`MULTI_LIGHT_MAX_NUMBER`）；6. 所有IO操作通过 `OsalMutex` 串行化，不可在回调中重入；7. dump支持 `-h`（帮助）和 `-c`（通道信息）两个子命令 |
| 常见错误 | `SendLightMsg` 返回 `HDF_FAILURE` → 根因：`ioService` 或 `dispatcher` 为NULL → 正确做法：确认 `NewLightInterfaceInstance` 成功执行（`HdfIoServiceBind` 成功）；`ReadLightInfo` 中 `HdfSbufReadString` 返回NULL → 根因：内核驱动sbuf格式不匹配 → 正确做法：内核驱动需按(lightNum:uint32 + N*(lightId:uint32 + name:string + lightNumber:uint32 + lightType:int32))格式写入reply |

```c
#include "light_if.h"
#include "light_type.h"

// 1. 获取HAL单例
const struct LightInterface *lightDev = NewLightInterfaceInstance();
if (lightDev == NULL) {
    // HdfIoServiceBind("hdf_light") 失败，内核驱动未就绪
    return;
}

// 2. 查询灯光信息（初次从内核读取，后续返回缓存）
struct LightInfo *lightInfo = NULL;
uint32_t count = 0;
int32_t ret = lightDev->GetLightInfo(&lightInfo, &count);
if (ret != LIGHT_SUCCESS) {
    // 处理错误
    return;
}
// 遍历 lightInfo[0..count-1] 获取每个灯的 lightId/lightName/lightNumber/lightType

// 3. 开灯（闪烁模式，500ms亮500ms灭）
struct LightEffect effect;
effect.lightColor.colorValue.rgbColor.r = 255;
effect.lightColor.colorValue.rgbColor.g = 0;
effect.lightColor.colorValue.rgbColor.b = 0;
effect.flashEffect.flashMode = LIGHT_FLASH_BLINK;
effect.flashEffect.onTime = 500;
effect.flashEffect.offTime = 500;
ret = lightDev->TurnOnLight(LIGHT_ID_BATTERY, &effect);
// ret == LIGHT_NOT_SUPPORT: 灯ID不支持
// ret == LIGHT_NOT_FLASH: 闪烁模式不支持或onTime/offTime为0
// ret == LIGHT_SUCCESS: 成功，g_lightState[LIGHT_ID_BATTERY] 已设为 LIGHT_ON

// 4. 关灯
ret = lightDev->TurnOffLight(LIGHT_ID_BATTERY);

// 5. 释放（仅在进程退出时调用）
FreeLightInterfaceInstance();
```
