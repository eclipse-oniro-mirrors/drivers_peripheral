# vibrator API场景用法

面向SDD需求开发的场景知识：**需求场景 → API组合 → 用法骨架 → 约束检查点**。每节回答"要做X需求，用哪些API、怎么组合、坑在哪"。场景选取标准：SDD需求开发中反复出现的调用模式（消费方接入、能力扩展、状态订阅、配置变更等）。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09
>
> 单API契约见 [API实体知识](vibrator-Api.md)；新增API规范见 [api-conventions.md](api-conventions.md)。

## 场景：上层服务通过 HDI proxy 调用振动控制

| 子维度 | 内容 |
|---|---|
| 需求描述 | 上层 miscservices 振动服务或音频框架需控制设备振动（单次/周期/复合/HD 触觉/会话同步）。SDD 设计三件事：①调用方身份（miscservices vs 音频框架，后者用 Session 方法）；②权限（IPC 入口由上层校验，本仓不校验）；③同步/异步边界（所有方法同步返回"受理/执行状态"，振动完成由内核定时器维持，不回调通知） |
| 涉及API | [HDI Service v2.0](vibrator-Api.md#hdi-service-v20vibratorifservice) 全部方法：`IVibratorInterface::Get()` 取 proxy → `StartOnce`/`Start`/`Stop`/`EnableVibratorModulation`/`EnableCompositeEffect`/`GetEffectInfo`/`IsVibratorRunning`/`GetVibratorInfo`/`GetHapticCapacity`/`GetHapticStartUpTime`/`PlayHapticPattern`/`StartByIntensity`/`GetAllWaveInfo`；音频框架额外用 `PlayPatternBySessionId`/`PlayPackageBySession`/`StopVibrateBySessionId`；热插拔用 `RegVibratorPlugCallback`/`UnRegVibratorPlugCallback` |
| 用法骨架 | 见下方代码块（基于 `test/unittest/hdi/hdi_unittest_vibrator_test.cpp` 用法范例） |
| 约束检查点 | ①`DeviceVibratorInfo` 默认值：非 product 模式下服务侧硬编码 `deviceId=-1`/`vibratorId=1`/`position=0`/`isLocal=1`，调用方传 `{0,0}` 或 `{-1,1}` 均被覆盖；②`Stop` 模式必须为 `HDF_VIBRATOR_MODE_ONCE`/`PRESET`，传 `HDHAPTIC` 在 HAL 层返回 `HDF_ERR_NOT_SUPPORT`；③`EnableVibratorModulation` 需先 `GetVibratorInfo` 确认 `isSupportIntensity`/`isSupportFrequency`，否则 HAL 返回 `VIBRATOR_NOT_INTENSITY`(-2)/`VIBRATOR_NOT_FREQUENCY`(-3)；④Session 方法仅在 product 模式（产品 VDI 加载成功）下真实生效，非 product 模式静默返回 `HDF_SUCCESS`；⑤`PlayPatternBySessionId`/`PlayPackageBySession` 遇未知 `EVENT_TYPE` 跳过该事件不中断整包；⑥所有方法有 `HITRACE_TAG_HDF` 打点，可据 trace 排查时序 |
| 常见错误 | 表现：`StartOnce` 返回成功但设备不振 → 根因：非 product 模式下默认 VDI 的 `EnableCompositeEffect`/`PlayHapticPattern`/`GetHapticCapacity`/`GetHapticStartUpTime` 是 no-op 返回成功 → 正确做法：确认 `libhdi_product_vibrator_impl.z.so` 是否存在并由产品厂商实现。表现：`EnableVibratorModulation` 返回 -2 → 根因：硬件不支持强度设置或超 min/max → 正确做法：先 `GetVibratorInfo` 查 `isSupportIntensity` 与 `intensityMinValue`/`intensityMaxValue`。表现：`Stop(HDHAPTIC)` 返回 `HDF_ERR_NOT_SUPPORT` → 根因：HAL `vibrator_controller.c` 显式拒绝 HDHAPTIC 模式 → 正确做法：HD 触觉停止走 `PlayHapticPattern` 自然结束或 product VDI 自行实现 |

```cpp
// 取 HDI proxy（test/unittest/hdi/hdi_unittest_vibrator_test.cpp:62 用法范例）
sptr<V2_0::IVibratorInterface> vib = V2_0::IVibratorInterface::Get();
ASSERT_NE(nullptr, vib);

// 单次振动 1000ms
int32_t ret = vib->StartOnce({0, 0}, 1000);   // DeviceVibratorInfo{0,0}
EXPECT_EQ(HDF_SUCCESS, ret);
OsalMSleep(2000);                              // 同步返回后振动由内核定时器维持

// 查能力 → 带调制振动
std::vector<V2_0::HdfVibratorInfo> infos;
vib->GetVibratorInfo(infos);
if (!infos.empty() && infos[0].isSupportIntensity) {
    vib->EnableVibratorModulation({0, 0}, 500, infos[0].intensityMinValue, 0);
}

// 停止（仅 ONCE/PRESET，HDHAPTIC 被拒绝）
vib->Stop({0, 0}, V2_0::HDF_VIBRATOR_MODE_ONCE);

// 会话振动（音频框架触觉同步，仅 product 模式生效，参照 test/unittest/hdi/hdi_unittest_vibrator_test.cpp 用法）
V2_0::HapticPaket pkg;
pkg.time = 434;
pkg.eventNum = 1;
V2_0::HapticEvent ev;
ev.type = V2_0::TRANSIENT;
ev.time = 0;
ev.duration = 149;
ev.intensity = 100;
ev.frequency = 50;
ev.index = 0;
ev.pointNum = 4;
V2_0::CurvePoint p0; p0.time = 0;   p0.intensity = 0;   p0.frequency = 0;
V2_0::CurvePoint p1; p1.time = 1;   p1.intensity = 1;   p1.frequency = 0;
V2_0::CurvePoint p2; p2.time = 32;  p2.intensity = 1;   p2.frequency = -39;
V2_0::CurvePoint p3; p3.time = 149; p3.intensity = 0;   p3.frequency = -39;
ev.points.push_back(p0); ev.points.push_back(p1);
ev.points.push_back(p2); ev.points.push_back(p3);
pkg.events.push_back(ev);
vib->PlayPatternBySessionId({0, 0}, 12345u, pkg);
// ... 音频播放 ...
vib->StopVibrateBySessionId({0, 0}, 12345u);
```

## 场景：产品厂商提供自定义 VDI 实现

| 子维度 | 内容 |
|---|---|
| 需求描述 | 默认 VDI（`libhdi_vibrator_impl.z.so`）部分方法为 no-op，产品厂商需提供真实硬件行为（HD 触觉、Session、热插拔等 v2.0 专属能力）。SDD 设计三件事：①调用方身份（厂商 VDI 实现者）；②权限（无，进程内）；③同步/异步边界（VDI 方法同步返回，厂商可在内部起线程但返回值须表达受理/完成状态） |
| 涉及API | [VDI Interface](vibrator-Api.md#vdi-interfaceivibratorinterfacevdi) `IVibratorInterfaceVdi` 抽象类全部 virtual 方法；`VdiWrapperVibrator` 结构；`HDF_VDI_INIT` 注册宏；`HDI_VIBRATOR_PRODUCT_VDI_LIBNAME` 宏 |
| 用法骨架 | 见下方代码块（参照 `hdi_impl/vibrator_interface_impl.cpp` 默认实现范式） |
| 约束检查点 | ①so 文件名必须精确为 `libhdi_product_vibrator_impl.z.so`（`HDI_VIBRATOR_PRODUCT_VDI_LIBNAME` 宏定义）；②`HdfGetVdiVersion` 必须返回 1（`moduleVersion = 1`），否则服务 `GetVibratorVdiImpl` 返回 `HDF_FAILURE` 导致整个 HDI 服务初始化失败；③`VdiWrapperVibrator` 必须是 `HdfVdiBase` 在前、`vibratorModule` 在后的内存布局（`reinterpret_cast` 强转依赖此布局）；④`Init()` 必须成功，否则 `VibratorInterfaceImplGetInstance` 删除实例返回 NULL，proxy 取不到服务；⑤V2_0 重载方法（带 `DeviceVibratorInfo` 首参）仅在 product 模式被调，基础重载在非 product 模式被调——两组重载都需实现；⑥默认 no-op 实现返回 `HDF_SUCCESS`，意味着"未 override 即静默成功"，厂商必须显式 override 需真实行为的方法，否则调用静默无效且难以排查 |
| 常见错误 | 表现：替换产品 VDI 后振动仍无反应 → 根因：`so` 名不匹配或 `moduleVersion != 1`，服务回退到默认 VDI → 正确做法：检查 so 名与 `HdfGetVdiVersion` 返回值，看日志 `loaded product vibrator vdi` vs `load product vibrator vdi failed, try HdfLoadVdi(...)`。表现：`PlayPatternBySessionId` 调用无效 → 根因：非 product 模式下服务对 Session 方法的默认分支返回 `HDF_SUCCESS` 但不转发 → 正确做法：确认产品 VDI 已 override `PlayPatternBySessionId` V2_0 重载 |

```cpp
// 产品 VDI 实现骨架（参照 hdi_impl/vibrator_interface_impl.cpp 默认实现）
class ProductVibratorImpl : public OHOS::HDI::Vibrator::V1_1::IVibratorInterfaceVdi {
public:
    int32_t Init() override { /* 真实硬件初始化 */ return HDF_SUCCESS; }
    // 基础重载（非 product 模式调）
    int32_t StartOnce(uint32_t duration) override { /* 真实硬件调用 */ return HDF_SUCCESS; }
    // V2_0 重载（product 模式调，需 override 全部带 DeviceVibratorInfo 的方法）
    int32_t StartOnce(const OHOS::HDI::Vibrator::V2_0::DeviceVibratorInfo& info,
                      uint32_t duration) override { /* 真实多设备调用 */ return HDF_SUCCESS; }
    int32_t PlayPatternBySessionId(
        const OHOS::HDI::Vibrator::V2_0::DeviceVibratorInfo& info,
        uint32_t sessionId,
        const OHOS::HDI::Vibrator::V1_1::HapticPaketVdi& pkg) override { /* 音频同步真实实现 */ return HDF_SUCCESS; }
    // ... 其余方法按需 override ...
};

// 注册入口（hdi_impl/vibrator_interface_impl.cpp:245-289 范式）
static int32_t CreateProductVdiInstance(struct HdfVdiBase *vdiBase) {
    auto *w = reinterpret_cast<struct VdiWrapperVibrator*>(vdiBase);
    w->vibratorModule = new ProductVibratorImpl();
    return HDF_SUCCESS;
}
static int32_t DestoryProductVdiInstance(struct HdfVdiBase *vdiBase) {
    auto *w = reinterpret_cast<struct VdiWrapperVibrator*>(vdiBase);
    delete w->vibratorModule; w->vibratorModule = nullptr;
    return HDF_SUCCESS;
}
static struct VdiWrapperVibrator g_productVdi = {
    .base = { .moduleVersion = 1, .moduleName = "vibrator_service",
              .CreateVdiInstance = CreateProductVdiInstance,
              .DestoryVdiInstance = DestoryProductVdiInstance },
    .vibratorModule = nullptr,
};
extern "C" HDF_VDI_INIT(g_productVdi);
```

## 场景：新增芯片振动器适配

| 子维度 | 内容 |
|---|---|
| 需求描述 | 新增一款振动器芯片（如新 I2C LRA 或 GPIO 蜂鸣器），需实现 HDF 驱动注册到振动框架。SDD 设计三件事：①调用方身份（芯片驱动开发者）；②权限（无，内核态）；③同步/异步边界（`VibratorOps` 同步回调，I2C/GPIO 传输阻塞直至完成） |
| 涉及API | [Chipset Drivers](vibrator-Api.md#chipset-drivershdf-振动器驱动适配) `HdfDriverEntry`（`Bind`/`Init`/`Release`）+ `VibratorOps`（`SetParameter`/`Start`/`Stop`/`StartEffect`）+ `RegisterVibratorOps`/`RegisterVibratorInfo`/`GetVibratorBaseConfigData` |
| 用法骨架 | 见下方代码块（参照 `chipset/drv2605l/vibrator_drv2605l_driver.c` 与 `chipset/linear/vibrator_linear_driver.c` 两种范式） |
| 约束检查点 | ①`moduleName` 必须与 hcs 配置一致（DRV2605L 用 `"HDF_DRV2605L_VIBRATOR"`，Linear 用 `"HDF_LINEAR_VIBRATOR"`），HDF 框架按此匹配加载；②锁顺序：全局 reg mutex → `drvData->i2cMutex`（DRV2605L 范式），`Release` 必须持 reg mutex 跨 NULL-out + free（`g_drv2605lDrvData = NULL` 在锁内），否则在途 ops 回调 use-after-free；③`Init` 中 `RegisterVibratorOps` 与 `RegisterVibratorInfo` 任一失败需返回失败（HDF 框架会卸载驱动）；④`VibratorOps` 字段按芯片能力填：支持强度/频率调制填 `SetParameter`（DRV2605L），仅启停填 `Start`/`Stop` 且 `SetParameter=NULL`（Linear）；⑤`StartEffect` 为内置效果名回调，Linear 实现中直接返回成功打 "no support"（不支持内置效果），DRV2605L 置 `NULL`；⑥`GetVibratorBaseConfigData` 解析 hcs 的 `busType`/`busNum`/`devAddr`/`regWidth`/`chipIdReg`/`chipIdValue`/`defaultIntensity`/`defaultFrequency`，hcs 字段名必须与解析器一致 |
| 常见错误 | 表现：驱动加载但 `Start` 无反应 → 根因：`RegisterVibratorOps` 未调或 ops 字段填错位置 → 正确做法：参照 `InitDrv2605lDriver`/`InitLinearVibratorDriver`，`ops.Start`/`ops.Stop`/`ops.SetParameter` 必须在 `RegisterVibratorOps` 前赋值。表现：并发 `Stop` 导致 I2C 传输错乱 → 根因：未在 ops 回调内取 `g_drv2605lRegMutex` → 正确做法：参照 `SetModulationParameter`，先 `OsalMutexLock(&g_drv2605lRegMutex)` 读全局指针 + 取 `i2cMutex`，再 `OsalMutexUnlock(&g_drv2605lRegMutex)` 后做 I2C。表现：`Release` 后内核崩溃 → 根因：`Release` 未持 reg mutex 或顺序错（先 NULL-out 再取 i2cMutex 会 race）→ 正确做法：参照 `ReleaseDrv2605lDriver`，`OsalMutexLock(&g_drv2605lRegMutex)` → `g_drv2605lDrvData = NULL` → `OsalMutexLock(&drvData->i2cMutex)` drain → 释放 → `OsalMutexUnlock(&g_drv2605lRegMutex)` |

```cpp
// 新增芯片驱动骨架（参照 chipset/drv2605l/vibrator_drv2605l_driver.c I2C 范式）
struct MyChipDriverData {
    struct IDeviceIoService ioService;
    struct HdfDeviceObject *device;
    struct OsalMutex busMutex;   // I2C/SPI 总线锁
};
static struct OsalMutex g_myChipRegMutex;  // 保护全局指针 vs Release
static struct MyChipDriverData *g_myChipData = NULL;

static int32_t MyChipStart(void) {
    OsalMutexLock(&g_myChipRegMutex);
    auto *d = g_myChipData;
    if (d == NULL) { OsalMutexUnlock(&g_myChipRegMutex); return HDF_FAILURE; }
    OsalMutexLock(&d->busMutex);
    OsalMutexUnlock(&g_myChipRegMutex);
    // ... 写寄存器启动振动 ...
    OsalMutexUnlock(&d->busMutex);
    return HDF_SUCCESS;
}

static int32_t BindMyChip(struct HdfDeviceObject *device) {
    auto *d = (struct MyChipDriverData*)OsalMemCalloc(sizeof(*d));
    d->ioService.Dispatch = [](auto*, auto, auto, auto){ return HDF_SUCCESS; };
    d->device = device; device->service = &d->ioService;
    OsalMutexInit(&g_myChipRegMutex);
    g_myChipData = d;
    return HDF_SUCCESS;
}
static int32_t InitMyChip(struct HdfDeviceObject *device) {
    static struct VibratorOps ops;
    ops.Start = MyChipStart; ops.Stop = MyChipStop; ops.SetParameter = MyChipSetParam; ops.StartEffect = NULL;
    OsalMutexInit(&g_myChipData->busMutex);
    // GetVibratorBaseConfigData + 探测芯片 + RegisterVibratorOps + RegisterVibratorInfo
    return HDF_SUCCESS;
}
static void ReleaseMyChip(struct HdfDeviceObject *device) {
    auto *d = (struct MyChipDriverData*)device->service;
    device->service = NULL;
    OsalMutexLock(&g_myChipRegMutex);          // 持 reg mutex 跨整个释放
    g_myChipData = NULL;
    OsalMutexLock(&d->busMutex); OsalMutexUnlock(&d->busMutex);  // drain 在途回调
    OsalMutexDestroy(&d->busMutex);
    OsalMemFree(d);
    OsalMutexUnlock(&g_myChipRegMutex);
}
struct HdfDriverEntry g_myChipEntry = {
    .moduleVersion = 1, .moduleName = "HDF_MYCHIP_VIBRATOR",
    .Bind = BindMyChip, .Init = InitMyChip, .Release = ReleaseMyChip,
};
HDF_INIT(g_myChipEntry);
```
