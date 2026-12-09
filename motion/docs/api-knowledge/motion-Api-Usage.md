# motion API场景用法

面向SDD需求开发的场景知识：**需求场景 → API组合 → 用法骨架 → 约束检查点**。每节回答"要做X需求，用哪些API、怎么组合、坑在哪"。场景选取标准：SDD需求开发中反复出现的调用模式（消费方接入、能力扩展、状态订阅、配置变更等）。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498`。单API契约见 [API实体知识](motion-Api.md)；新增API规范见 [api-conventions.md](api-conventions.md)。

## 场景：作为上层服务订阅动作检测数据

| 子维度 | 内容 |
|---|---|
| 需求描述 | 上层MSDP服务需订阅某动作类型（如拾起PICKUP）的检测数据并响应。SDD设计时需先确定：调用方身份（经proxy的IPC客户端）、动作类型枚举值、同步/异步边界（Enable/Register同步返回，数据经回调异步上报） |
| 涉及API | HDI Motion服务实现.Register / .Unregister / .EnableMotion / .DisableMotion（见 [motion-Api.md](motion-Api.md) 的"HDI Motion服务实现"节） |
| 用法骨架 | 见下方代码块（取服务→注册回调→使能动作→接收数据→去使能→注销回调） |
| 约束检查点 | 1. 调用前确认 `IMotionInterface::Get()` 返回非空（设备不支持时为空）；2. Register成功后同一回调对象重复Register返回 `HDF_FAILURE`；3. motionType须通过 `CheckMotionType`（`HDF_MOTION_TYPE_PICKUP` 起、`HDF_MOTION_TYPE_MAX` 前，或 >1000扩展区），否则返回 `HDF_ERR_INVALID_PARAM`；4. callingPid须>0；5. 须按"Register→Enable→Disable→Unregister"时序，否则回调可能漏数据或残留 |
| 常见错误 | 表现：EnableMotion返回 `HDF_ERR_INVALID_PARAM` → 根因：motionType传了 `HDF_MOTION_TYPE_MAX` 或负数 → 正确做法：使用 `HdfMotionTypeTag` 枚举值且小于MAX；表现：Register返回 `HDF_FAILURE` → 根因：回调对象已注册过且未注销 → 正确做法：先Unregister再Register或使用新对象 |

```cpp
#include "v1_1/imotion_interface.h"
using namespace OHOS::HDI::Motion::V1_1;

sptr<IMotionInterface> g_motionInterface = IMotionInterface::Get();
if (g_motionInterface == nullptr) { return; }

sptr<IMotionCallback> g_motionCallback = new MotionCallbackImpl();
int32_t ret = g_motionInterface->Register(g_motionCallback);
if (ret != HDF_SUCCESS) { return; }

ret = g_motionInterface->EnableMotion(HDF_MOTION_TYPE_PICKUP);
if (ret != HDF_SUCCESS) { g_motionInterface->Unregister(g_motionCallback); return; }

ret = g_motionInterface->DisableMotion(HDF_MOTION_TYPE_PICKUP);
ret = g_motionInterface->Unregister(g_motionCallback);
```

## 场景：作为厂商实现接入VDI动作检测

| 子维度 | 内容 |
|---|---|
| 需求描述 | 厂商需提供 `libhdi_motion_impl.z.so` 实现动作检测，对接本仓HDI服务。SDD设计时需先确定：VDI版本号（须为1）、`WrapperMotionVdi` 结构体导出方式、回调上报线程模型 |
| 涉及API | VDI Motion接口.InitMotion/EnableMotion/DisableMotion/RegisterMotionCallback/UnregisterMotionCallback/SetMotionConfig（见 [motion-Api.md](motion-Api.md) 的"VDI Motion接口"节）；VDI Motion回调.OnDataEventVdi（见"VDI Motion回调"节） |
| 用法骨架 | 见下方代码块（厂商实现IMotionInterfaceVdi + 导出WrapperMotionVdi + 上报事件） |
| 约束检查点 | 1. `HdfGetVdiVersion` 须返回1，否则HDI服务拒绝加载；2. `WrapperMotionVdi` 的 `base` 须为 `HdfVdiBase`，`motionModule` 须指向实现对象；3. `OnDataEventVdi` 的 `HdfMotionEventVdi.datalen` 须与 `data` 数组实际长度一致；4. 回调对象由HDI服务层的 `MotionCallbackVdi` 传入，厂商实现需持有引用直至 `UnregisterMotionCallback` |
| 常见错误 | 表现：HDI服务构造时日志"get motion vdi version failed" → 根因：VDI版本号非1 → 正确做法：`HdfGetVdiVersion` 返回1；表现：动作事件丢失 → 根因：`datalen` 与 `data.size()` 不一致导致序列化异常 → 正确做法：`event.datalen = event.data.size()` |

```cpp
#include "imotion_interface_vdi.h"
#include "imotion_callback_vdi.h"
using namespace OHOS::HDI::Motion::V1_1;

class VendorMotionImpl : public IMotionInterfaceVdi {
public:
    int32_t InitMotion() override { return HDF_SUCCESS; }
    int32_t EnableMotion(int32_t motionType) override { return HDF_SUCCESS; }
    int32_t DisableMotion(int32_t motionType) override { return HDF_SUCCESS; }
    int32_t RegisterMotionCallback(const sptr<IMotionCallbackVdi> cb) override {
        cb_ = cb; return HDF_SUCCESS;
    }
    int32_t UnregisterMotionCallback(const sptr<IMotionCallbackVdi> cb) override {
        cb_ = nullptr; return HDF_SUCCESS;
    }
    int32_t SetMotionConfig(int32_t motionType, const std::vector<uint8_t>& data) override {
        return HDF_SUCCESS;
    }
    void ReportEvent() {
        HdfMotionEventVdi event;
        event.motion = HDF_MOTION_TYPE_PICKUP;
        event.result = 0;
        event.status = 1;
        event.datalen = 0;
        if (cb_ != nullptr) { cb_->OnDataEventVdi(event); }
    }
private:
    sptr<IMotionCallbackVdi> cb_;
};

extern "C" WrapperMotionVdi MotionVdiImplEntry(void) {
    WrapperMotionVdi wrapper;
    return wrapper;
}
```

## 场景：设置动作波形配置参数

| 子维度 | 内容 |
|---|---|
| 需求描述 | 上层需为某动作类型（如WAVE）配置波形参数（频率、振幅、是否使用陀螺仪）。SDD设计时需先确定：目标motionType、`WaveParam` 序列化为 `std::vector<uint8_t>` 的方式、配置生效时机 |
| 涉及API | HDI Motion服务实现.SetMotionConfig（见 [motion-Api.md](motion-Api.md) 的"HDI Motion服务实现"节）；`WaveParam` 定义于跨仓 `drivers/interface/motion/v1_1/MotionTypes.idl` |
| 用法骨架 | 见下方代码块（构造配置数据→SetMotionConfig→校验返回值） |
| 约束检查点 | 1. `SetMotionConfig` 是v1_1新增方法，消费方须使用 `v1_1` 的proxy；2. motionType须通过 `CheckMotionType`；3. `data` 是 `std::vector<uint8_t>`，承载 `WaveParam` 的序列化字节流，序列化方式由调用方与VDI实现约定；4. callingPid须>0；5. 配置生效依赖VDI实现，HDI服务仅透传 |
| 常见错误 | 表现：SetMotionConfig返回 `HDF_FAILURE` → 根因：VDI未加载或VDI实现返回失败 → 正确做法：检查VDI库 `libhdi_motion_impl.z.so` 是否存在且 `Init` 成功；表现：配置未生效 → 根因：`data` 序列化格式与VDI实现不匹配 → 正确做法：与VDI实现方确认 `WaveParam` 序列化协议 |

```cpp
#include "v1_1/imotion_interface.h"
using namespace OHOS::HDI::Motion::V1_1;

sptr<IMotionInterface> g_motionInterface = IMotionInterface::Get();
if (g_motionInterface == nullptr) { return; }

std::vector<uint8_t> configData(12, 6);
int32_t motionType = HDF_MOTION_TYPE_WAVE;
int32_t ret = g_motionInterface->SetMotionConfig(motionType, configData);
if (ret != HDF_SUCCESS) { return; }
```
