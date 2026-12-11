# display API场景用法

面向SDD需求开发的场景知识：**需求场景 → API组合 → 用法骨架 → 约束检查点**。每节回答"要做X需求，用哪些API、怎么组合、坑在哪"。场景选取标准：SDD需求开发中反复出现的调用模式。

> 源码基线：`8ca7dad7ed653db377ffbdca5582539117534498` | 生成日期：2026-12-09 | 代码路径均相对仓根解析
> 单API契约见 [display-Api.md](display-Api.md)；新增API规范见 [api-conventions.md](api-conventions.md)。

## 场景：图形内存分配与映射全生命周期

| 子维度 | 内容 |
|---|---|
| 需求描述 | 上层图形框架需要一块图形内存用于渲染输出；调用方为图形服务，权限属系统内部，同步边界为 `AllocMem`/`Mmap`/`Unmap`/`FreeMem` 同步返回。SDD 设计先定：调用方身份（系统图形服务）、所需 usage/format、是否需要 CPU 访问。 |
| 涉及API | Buffer HDI 服务. `IAllocator::AllocMem`、`IMapper::Mmap`/`Unmap`/`FlushCache`/`InvalidateCache`/`FreeMem`，见 [display-Api.md](display-Api.md) 的 Buffer HDI 服务 与 Buffer 厂商设备接口 VDI 节；公共类型见 公共数据类型与错误码（`AllocInfo`/`BufferHandle`） |
| 用法骨架 | 最小闭环：Get proxy → AllocMem → Mmap → 写数据 → FlushCache → Unmap → FreeMem |
| 约束检查点 | ① `AllocMem` 返回非 0 或 handle 为空须中止；② `Mmap` 返回 `NULL` 须释放已分配 handle；③ CPU 写后须 `FlushCache` 再交设备；④ 设备写后 CPU 读前须 `InvalidateCache`；⑤ `Unmap` 后虚拟地址不可访问；⑥ `FreeMem` 后 handle 不可再用；⑦ 任一失败路径须按"反序"释放（先 Unmap 再 FreeMem） |
| 常见错误 | ① 只 `AllocMem` 不 `FreeMem` → dma-buf 泄漏；② 写后漏 `FlushCache` → 设备读到旧缓存数据；③ `FreeMem` 后仍用 handle → use-after-free |

```cpp
// 佐证：buffer/test/unittest/hdi_test/display_buffer_hdi_test.cpp FullLifecycleTest
auto displayBuffer = OHOS::HDI::Display::Buffer::V1_0::IDisplayBuffer::Get();
BufferHandle* buffer = nullptr;
int32_t ret = displayBuffer->AllocMem(DEFAULT_ALLOC_INFO, buffer);  // 1. 分配
if (ret != HDF_SUCCESS || buffer == nullptr) { return; }
void* vAddr = displayBuffer->Mmap(*buffer);                          // 2. 映射
if (vAddr == nullptr) { displayBuffer->FreeMem(*buffer); return; }
displayBuffer->InvalidateCache(*buffer);                              // 3. 读前失效缓存
memset_s(vAddr, buffer->size, 0x55, buffer->size);
displayBuffer->FlushCache(*buffer);                                   // 4. 写后刷缓存
displayBuffer->InvalidateCache(*buffer);
displayBuffer->Unmap(*buffer);                                        // 5. 解映射
displayBuffer->FreeMem(*buffer);                                       // 6. 释放
```

## 场景：显示设备图层合成提交主流程

| 子维度 | 内容 |
|---|---|
| 需求描述 | 将一个或多个图层合成到屏幕：取得设备能力 → 创建图层 → 绑定 buffer → 准备 → 提交。调用方为 RenderService，同步边界为各 HDI 方法同步返回，`Commit` 返回 fence 表示提交受理。SDD 设计先定：目标 devId、图层格式与合成类型、是否硬件合成。 |
| 涉及API | Composer HDI 服务. `IDisplayComposerInterface::Get` → `GetDisplayCapability` → `CreateLayer` → `SetLayerBuffer`/`SetLayerCompositionType`/`SetLayerBlendType` → `PrepareDisplayLayers` → `SetDisplayClientBuffer` → `Commit` → `GetDisplayReleaseFence`，见 [display-Api.md](display-Api.md) 的 Composer HDI 服务 与 Composer 厂商设备接口 VDI 节 |
| 用法骨架 | 最小闭环：Get interface → 注册热插拔回调 → 设备就绪 → GetDisplayCapability → CreateLayer → SetLayerBuffer → PrepareDisplayLayers → Commit → 处理 release fence |
| 约束检查点 | ① 须先 `RegHotPlugCallback` 并等待 connected 设备；② `CreateLayer` 的 `LayerInfo` 须与设备能力匹配；③ `SetLayerBuffer` 的 fence 须在 signaled 后设备方可访问；④ `PrepareDisplayLayers` 返回 `needFlushFb=true` 时须先 `SetDisplayClientBuffer` 再 `Commit`；⑤ `Commit` 返回的 fence 须等信号后才能释放源 buffer；⑥ `GetDisplayReleaseFence` 取各图层释放 fence |
| 常见错误 | ① 未等热插拔 connected 直接操作 devId → `DISPLAY_PARAM_ERR`；② `needFlushFb=true` 漏 `SetDisplayClientBuffer` → 合成异常；③ 源 buffer 在 release fence 信号前释放 → 画面撕裂/损坏 |

```cpp
// 佐证：composer/test/common/hdi_test_device.cpp / hdi_test_display.cpp
auto& dev = HdiTestDevice::GetInstance();
dev.InitDevice();                                                    // 1. 注册热插拔、发现设备
auto iface = dev.GetDeviceInterface();                              // 2. 取 composer interface
auto display = dev.GetFirstDisplay();
DisplayCapability cap; iface->GetDisplayCapability(display->GetId(), cap); // 3. 能力
uint32_t layerId = 0;
iface->CreateLayer(display->GetId(), layerInfo, cacheCount, layerId); // 4. 创建图层
iface->SetLayerBuffer(display->GetId(), layerId, nativeBuffer, acquireFence); // 5. 绑定 buffer
bool needFlushFb = false;
iface->PrepareDisplayLayers(display->GetId(), needFlushFb);          // 6. 准备
if (needFlushFb) { iface->SetDisplayClientBuffer(display->GetId(), clientBuf, fence); }
int32_t outFence = -1;
iface->Commit(display->GetId(), outFence);                           // 7. 提交（受理返回0）
// 8. 等 outFence 信号后释放源 buffer
```

## 场景：厂商通过 VDI 默认库接入 Composer

| 子维度 | 内容 |
|---|---|
| 需求描述 | 厂商或默认实现需提供 Composer 硬件行为：实现 `IDisplayComposerVdi`（或 V1_1 扩展），编译为 `.z.so`，由服务桩 dlopen 加载。SDD 设计先定：是否使用默认库（`vdi_default` 开关）、目标 IDL 版本范围、需要实现哪些回调。 |
| 涉及API | Composer 厂商设备接口 VDI. `CreateComposerVdi`/`DestroyComposerVdi`（V1_1 用 `CreateComposerVdiV1_1`）+ 实现 `IDisplayComposerVdi`/`IDisplayComposerVdiV1_1` 全部纯虚方法，见 [display-Api.md](display-Api.md) 的 Composer 厂商设备接口 VDI 节；构建开关见 特性开关与部件配置 |
| 用法骨架 | 最小闭环：继承 VDI 抽象类 → 实现关键方法 → 导出 C 工厂符号 → 构建为 `.z.so`（默认库带 `_default` 后缀） |
| 约束检查点 | ① `COMPOSER_VDI_DEFAULT_LIBRARY_ENABLE` 定义时库名须为 `libdisplay_composer_vdi_impl_default.z.so`，否则 `libdisplay_composer_vdi_impl.z.so`；② 须导出 `CreateComposerVdi` 与 `DestroyComposerVdi` 符号；③ V1_1 扩展方法仅在 V1_1 接口实现；④ 所有纯虚方法必须实现（否则链接失败）；⑤ 回调（`HotPlugCallback`/`VBlankCallback`）由 VDI 在自身线程触发，调用方回调内不可阻塞 |
| 常见错误 | ① 默认库文件名漏 `_default` 后缀 → 桩 dlopen 失败；② 仅实现 V1_0 而桩按 V1_1 加载 → 缺方法；③ 回调内做长耗时操作 → 阻塞 VBlank/热插拔上报 |

```cpp
// 佐证：composer/vdi_base/include/display_composer_vdi_impl.h
//       hal/default_standard/src/display_device/display_composer_vdi_impl.cpp
class MyComposerVdi : public OHOS::HDI::Display::Composer::V1_0::IDisplayComposerVdi {
public:
    int32_t RegHotPlugCallback(HotPlugCallback cb, void* data) override { /* 注册 */ return 0; }
    int32_t GetDisplayCapability(uint32_t devId, DisplayCapability& info) override { /* 查硬件 */ return 0; }
    int32_t Commit(uint32_t devId, int32_t& fence) override { /* 提交合成 */ return 0; }
    int32_t CreateLayer(uint32_t devId, const LayerInfo& info, uint32_t& layerId) override { return 0; }
    // ... 实现其余纯虚方法
};
extern "C" OHOS::HDI::Display::Composer::V1_0::IDisplayComposerVdi* CreateComposerVdi() {
    return new MyComposerVdi();
}
extern "C" void DestroyComposerVdi(OHOS::HDI::Display::Composer::V1_0::IDisplayComposerVdi* vdi) {
    delete vdi;
}
// BUILD.gn: ohos_shared_library("libdisplay_composer_vdi_impl_default") { ... }
// 部署后由 DisplayComposerService::LoadVdiSo dlopen 加载
```

## 场景：特性开关翻转与跨层同步

| 子维度 | 内容 |
|---|---|
| 需求描述 | 产品需切换构建行为：启用 community 裁剪、启用默认 VDI 库、或调整 HiCollie。SDD 设计先定：翻转哪个开关、影响哪些 `display_defines` 宏、是否影响 `bundle.json` features 与构建依赖。 |
| 涉及API | 特性开关与部件配置. `display_config.gni` 的 `declare_args()` 与 `display_defines` 派生逻辑；`bundle.json` 的 features 列表与 inner_kits 声明，见 [display-Api.md](display-Api.md) 的 特性开关与部件配置 节 |
| 用法骨架 | 评估影响 → 翻转 `display_config.gni` 开关 → 同步 `bundle.json` features → 重新全量构建 → 验证 `display_defines` 一致 |
| 约束检查点 | ① 翻转 `vdi_default` 须确保默认 VDI 库存在，否则厂商须提供；② 非 community 构建下 `hicollie_enable` 会被强制设 true 并加 `DISPLAY_HICOLLIE_ENABLE`，构建须带 `hicollie:libhicollie` 依赖；③ community 构建中不得启用 HiCollie；④ `display_defines` 宏须与各 BUILD.gn 的 `defines += display_defines` 消费一致；⑤ `bundle.json` features 须与 `display_config.gni` 开关一致 |
| 常见错误 | ① 翻转开关未同步 `bundle.json` features → 构建配置不一致；② community 构建启用 HiCollie → 违反架构不变量；③ `vdi_default` 为 false 但未提供厂商 VDI 库 → 桩加载失败 |

```bash
# 1. 翻转开关（产品配置或命令行）
#    --gn-args="drivers_peripheral_display_vdi_default=true"
# 2. display_config.gni 自动派生：
#    display_defines += ["COMPOSER_VDI_DEFAULT_LIBRARY_ENABLE","BUFFER_VDI_DEFAULT_LIBRARY_ENABLE"]
# 3. 同步核对 bundle.json features 列表与开关一致
# 4. 全量重新构建
./build.sh --product-name rk3568 --build-target drivers_peripheral_display
# 5. HiCollie 场景验证（非 community 自动启用）
./build.sh --product-name rk3568 --build-target drivers_peripheral_display --lint
```
