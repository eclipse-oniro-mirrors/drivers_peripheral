# 技术术语知识

传感器驱动模块核心技术框架和机制的知识定义，涵盖价值认知、原理、使用方式和代码关联。

## VDI 动态加载与模式切换机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 同一 HDI Service 二进制需同时支持标准实现（`libhdi_sensor_impl.z.so`，sensorType 单维标识）与 product 实现（`libhdi_product_sensor_impl.z.so`，四元组 SensorHandle 标识多设备/多实例），编译期硬编码会导致必须维护两份 Service 代码 |
| 技术目标 | 运行期按可用的 VDI 库动态选择实现，并将 `SensorHandle` 的等价/哈希语义与所选实现同步切换，避免 map key 冲突 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `SensorIfService` 构造时调用 `GetSensorVdiImpl`（`sensor_if_service.cpp:78`）：先 `HdfLoadVdi("libhdi_product_sensor_impl.z.so")`，成功则 `GetSensorProductMode()=true`；失败回退 `HdfLoadVdi("libhdi_sensor_impl.z.so")` 并 `GetSensorProductMode()=false`。加载后 `HdfGetVdiVersion` 校验必须为 1，再 `reinterpret_cast<WrapperSensorVdi*>` 取 `sensorModule` 即 `ISensorInterfaceVdi*`。`GetSensorProductMode()`（`isensor_interface_vdi.h:24`）是返回静态 `bool&` 的 inline 函数，全局生效。`SensorHandle::operator==`/`std::hash<SensorHandle>` 据此分支比较四元组或仅 sensorType |
| 关键流程 | 构造 → HdfLoadVdi(product) → 失败则 HdfLoadVdi(标准) → HdfGetVdiVersion 校验 → 取 sensorModule → Init → GetAllSensorInfo 缓存。所有 HDI 方法中调用 VDI 时据 `GetSensorProductMode()` 选择 `Enable(sensorHandle)` 或 `Enable(sensorHandle.sensorType)` 重载 |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | 无独立公开 API；HDI Service 内部通过 `sensorVdiImplV1_1_->` 调用 VDI 接口，调用前据 `GetSensorProductMode()` 选择重载。`SensorImpl` 通过 `HDF_VDI_INIT(g_sensorVdi)`（`sensor_impl.cpp:454`）导出 `WrapperSensorVdi`，其 `CreateVdiInstance`/`DestoryVdiInstance`（`sensor_impl.cpp:410`/`427`）由 VDI 框架调用 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `SensorIfService`（`hdi_service_3.0/sensor_if_service.h:37`）；`SensorImpl`（`hdi_impl/sensor_impl.h:29`）；`WrapperSensorVdi`（`interfaces/v1_0/isensor_interface_vdi.h:226`） |
| 核心成员 | `sensorVdiImplV1_1_`（`sensor_if_service.h:107`）；`vdi_`（`HdfVdiObject*`，`sensor_if_service.h:108`）；`g_sensorVdi`（`sensor_impl.cpp:444`） |
| 核心方法 | `GetSensorVdiImpl`（`sensor_if_service.cpp:78`）；`GetSensorProductMode`（`isensor_interface_vdi.h:24`）；`CreateSensorVdiInstance`（`sensor_impl.cpp:410`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | VDI 版本必须为 1，否则 `GetSensorVdiImpl` 返回 `HDF_FAILURE`（`sensor_if_service.cpp:99`）；product 库缺失时自动回退标准库，但 `SensorHandle` 退化为单维比较，多设备场景需 product 库存在 |
| 并发约束 | `GetSensorProductMode()` 在 Service 构造期设定后只读，无需锁；但 VDI 接口指针 `sensorVdiImplV1_1_` 在 `~SensorIfService` 析构时 `HdfCloseVdi(vdi_)`（`sensor_if_service.cpp:63`），需保证无在途调用 |
| 安全约束 | 无独立权限；VDI 库路径硬编码为 `libhdi_product_sensor_impl.z.so`/`libhdi_sensor_impl.z.so`（`isensor_interface_vdi.h:87`），由系统镜像安装位置决定 |

## 多客户端投票与最优配置聚合机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 多个 SA 客户端（不同 pid）可能同时订阅同一传感器并请求不同采样间隔；若直接下发每次请求会导致硬件频繁重配置，且某客户端 Disable 后误关传感器影响其它客户端 |
| 技术目标 | 对同一 `SensorHandle` 聚合所有活跃客户端的采样间隔取最小值（最高频率）作为硬件实际配置；使能/去使能按引用计数，仅当无任何客户端使用时才真正关闭硬件 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `SensorClientsManager` 单例（`sensor_clients_manager.h:73`，`GetInstance`）维护四张 map：`clients_`（groupId→serviceId→SensorClientInfo）、`sensorUsed_`（SensorHandle→serviceId 集合）、`sensorConfig_`（SensorHandle→BestSensorConfig，SA 通道聚合）、`sdcSensorConfig_`（SDC 通道聚合）。`SetClientSenSorConfig` 写入单客户端配置；`GetClientSenSorBestConfig` 聚合取最小采样间隔；`IsUpadateSensorState` 判定是否需要真正 open/close 硬件；`OpenSensor`/`UpdateSensorConfig` 更新聚合配置 |
| 关键流程 | `SetBatchSenior(SA)`（`sensor_if_service.cpp:150`）：`SetClientSenSorConfig` 写单 client → `AdjustSensorConfig` 取 min(SA, SDC) → `SetBatchConfig` 下发 VDI → `UpdateSensorModeConfig` 更新聚合 → `EnableSensorInternal` 据引用计数决定是否 Enable。`DisableSensor`（`sensor_if_service.cpp:596`）：`IsUpadateSensorState` 判定是否最后使用者；若非最后则 `DeleteClientSenSorConfig` + `SetNewBatch` 重算并下发更宽松配置；若最后则 Disable 硬件 |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `SensorClientsManager::GetInstance()->` 系列方法。HDI Service 内部调用，不暴露给 SA。`ReportEachClient`（`sensor_clients_manager.h:56`）在数据上报时按各 client 的 `periodCountMap_`/`curCountMap_` 节流分发 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `SensorClientsManager`（`hdi_service_3.0/sensor_clients_manager.h:41`）；`SensorClientInfo`（`hdi_service_3.0/sensor_client_info.h:27`）；`BestSensorConfig`（`sensor_clients_manager.h:113`） |
| 核心成员 | `clients_`/`sensorUsed_`/`sensorConfig_`/`sdcSensorConfig_`（`sensor_clients_manager.h:103`-`106`）；6 个分治 mutex（`sensor_clients_manager.h:74`-`79`） |
| 核心方法 | `SetBatchSenior`（`sensor_if_service.cpp:150`）；`EnableSensorInternal`（`sensor_if_service.cpp:193`）；`DisableSensor`（`sensor_if_service.cpp:596`）；`AdjustSensorConfig`（`sensor_if_service.cpp:219`）；`IsUpadateSensorState`（`sensor_clients_manager.h:53`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | `SetDelay`（`sensor_if_service.cpp:282`）将请求采样间隔 clamp 到 `[SensorInformation.minDelay, maxDelay]`（maxDelay=0 时不设上限）；`CalculateSamplingInterval`（`sensor_if_service.cpp:1011`）对 rateLevel=0 返回 0，否则 `1e9/rateLevel` |
| 并发约束 | 各 map 由独立 mutex 保护，但 `SetBatchSenior` 中跨 map 操作需调用方持 `sensorServiceMutex_` 串行化；`ReportEachClient` 在数据路径调用，由 `clientsMutex_` 保护 `clients_` 读取 |
| 安全约束 | serviceId 取自 `HdfRemoteGetCallingPid()`（`sensor_if_service.cpp:721` 等），依赖 IPC 框架的调用方身份；死亡回收由 `OnRemoteDied` 触发 `DisableUnusedSensors` 兜底 |

## 传感器数据单位换算机制（ConvertSensorData）

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | chipset 驱动上报的原始数据为寄存器整型值（如加速度计 LSB），不同传感器类型量纲不同（加速度 m/s²、陀螺仪 rad/s、气压 hPa），上层需统一 float 物理单位 |
| 技术目标 | 在 HAL 事件回调入口对每帧数据按传感器类型查表换算，保证上报 VDI 的数据已是标准物理单位 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | 静态表 `g_sensorCovertCoff`（`sensor_channel.c:40`）按 `sensorTypeId` 索引，每项含 `SensorCovertCoff{sensorTypeId, sensorId, dim, coff[dim]}`。`ConvertSensorData`（`sensor_channel.c:112`）遍历表找到匹配 `sensorId` 的项，将 `event->data` 同时视为 `int32_t*`/`float*`，按 `dim`（轴数）对每个轴用 `coff[axis]` 乘法原地转换。`SetSensorIdBySensorType`（`sensor_channel.c:67`）在 `SetSensorIdClassification`（`sensor_controller.c:78`）中回填表项的 `sensorId`，使运行期 `g_sensorCovertCoff[i].sensorId` 与实际 sensorId 关联 |
| 关键流程 | HAL `OnSensorEventReceived` → 读 sbuf 得 SensorEvents → `ConvertSensorData` 按 sensorId 查表换算 → `CopyEventData` 缓存 → `recordDataCb` 回调 VDI |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | 无独立 API；`ConvertSensorData(event)` 由 HAL 内部 `GetSensorEvent`（`sensor_controller.c:402`，ReadData 路径）与 `OnSensorEventReceived`（`sensor_channel.c:169`，事件路径）调用。新增传感器类型必须更新 `g_sensorCovertCoff` 表项 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `SensorCovertCoff`（`hal/include/sensor_channel.h:50`）；`SensorDataDimension` 枚举（DATA_X=1...DATA_POSTURE=8，`sensor_channel.h:33`） |
| 核心成员 | `g_sensorCovertCoff[]`（`hal/src/sensor_channel.c:40`）；换算常数如 `ACCEL_ACCURACY=g/1000/1000`、`GYRO_ACCURACY=(1/1000)*(π/180)`（`sensor_channel.c:27`-`38`）；`HDI_SENSOR_GRAVITY=9.80665f` 等（`sensor_channel.h:22`-`29`） |
| 核心方法 | `ConvertSensorData`（`hal/src/sensor_channel.c:112`）；`SetSensorIdBySensorType`（`sensor_channel.c:67`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | 原地转换要求 `dataLen` 是 `sizeof(int32_t)` 的整数倍；`dim` 决定每周期轴数，超出 `dim` 的轴按 `j % dim` 取模复用系数（`sensor_channel.c:126`）。表项未覆盖的传感器类型数据不换算 |
| 并发约束 | `ConvertSensorData` 在 `OnSensorEventReceived` 持 `eventMutex` 期间调用，`g_sensorCovertCoff` 在初始化后只读，无需额外锁 |
| 安全约束 | `event->data` 同时作 `int32_t*`/`float*` 解引用依赖对齐与大小一致（均为 4 字节），需保证 chipset 上报 `dataLen` 对齐 4 字节；否则触发严格别名 UB（cflags `-fno-strict-aliasing` 缓解但不消除风险）

## IPC 客户端死亡回收机制（CallBackDeathRecipient）

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | SA 客户端进程异常退出后，其注册的 `ISensorCallback` 远程对象失效但 `callbackMap` 仍持有引用，导致已使能的传感器无人消费、硬件无法关闭、death recipient 与回调对象泄漏 |
| 技术目标 | 自动感知客户端死亡并回收：移除回调映射、去使能该 client 独占的传感器、回退 VDI 层 Unregister，保证资源不泄漏 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `AddSensorDeathRecipient`（`sensor_if_service.cpp:443`）为每个新注册的 `IRemoteObject` 创建 `CallBackDeathRecipient`（`callback_death_recipient.h:27`，持有 `wptr<SensorIfService>`），调 `iRemoteObject->AddDeathRecipient`，并记入 `g_callBackDeathRecipientMap[remote]=recipient`。客户端死亡时 IPC 框架回调 `CallBackDeathRecipient::OnRemoteDied` → `SensorIfService::OnRemoteDied`（`sensor_if_service.cpp:485`）：持 `sensorServiceMutex_`，遍历 `callbackMap` 各 groupId 找到匹配 remote，调 `RemoveCallbackMap`（移除 death recipient + erase）+ `DisableUnusedSensors`（按 serviceId 回收该 client 使能的传感器），最后若该 groupId 无客户端且无传感器在用则 VDI `Unregister` |
| 关键流程 | OnRemoteDied → 遍历 callbackMap → RemoveCallbackMap → RemoveSensorDeathRecipient → ReportDataCbUnRegister → DisableUnusedSensors → IsClientsEmpty && IsNoSensorUsed → sensorVdiImplV1_1_->Unregister |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | 无独立 API；由 `AddCallbackMap`（`sensor_if_service.cpp:312`）内部调用 `AddSensorDeathRecipient`，由 `RemoveCallbackFromMap`（`sensor_if_service.cpp:383`）调用 `RemoveSensorDeathRecipient`。析构时 `RemoveDeathNotice`（`sensor_if_service.cpp:531`）批量清理 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `CallBackDeathRecipient`（`hdi_service_3.0/callback_death_recipient.h:27`） |
| 核心成员 | `g_callBackDeathRecipientMap`（`sensor_if_service.cpp:49`，`unordered_map<IRemoteObject*, sptr<CallBackDeathRecipient>>`）；`callbackMap`（`sensor_if_service.h:109`） |
| 核心方法 | `AddSensorDeathRecipient`/`RemoveSensorDeathRecipient`（`sensor_if_service.cpp:443`/`466`）；`OnRemoteDied`（`sensor_if_service.cpp:485`）；`RemoveDeathNotice`（`sensor_if_service.cpp:531`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | `OnRemoteDied` 持 `sensorServiceMutex_` 串行化，与正常 HDI 方法互斥；`wptr<SensorIfService>` promote 失败时（Service 已销毁）直接返回 |
| 并发约束 | `g_callBackDeathRecipientMap` 为文件作用域静态，由 `sensorServiceMutex_` 隐式保护（所有访问点均在持锁方法内） |
| 安全约束 | 死亡回收是兜底机制，正常 `Unregister` 路径仍需主动调用；若 death recipient 注册失败（`AddDeathRecipient` 返回 false）则 `AddSensorDeathRecipient` 返回 `HDF_FAILURE`，`AddCallbackMap` 不加入 map 防止泄漏（`sensor_if_service.cpp:458`） |

## SA/SDC 双通道配置分离机制

### 解决的问题（Problem）
| 子维度 | 内容 |
|---|---|
| 业务痛点 | 普通传感器订阅（SA 通道，经 IPC 回调）与低时延直通（SDC 通道，共享内存）可能同时作用于同一传感器，两者采样间隔需求不同，直接合并会相互干扰 |
| 技术目标 | SA 与 SDC 配置独立维护与投票，下发硬件时取两者最严格（最小采样间隔）合并，关闭任一通道时另一通道配置不受影响 |

### 原理（Principles）
| 子维度 | 内容 |
|---|---|
| 核心机制 | `SensorClientsManager` 维护 `sensorConfig_`（SA 聚合）与 `sdcSensorConfig_`（SDC 聚合）两套 `unordered_map<SensorHandle, BestSensorConfig>`（`sensor_clients_manager.h:105`/`106`）。`SetBatchSenior(SA)`（`sensor_if_service.cpp:150`，mode=0）只更新 SA 配置；`SetBatchSenior(SDC)`（mode=1）只更新 SDC 配置。`AdjustSensorConfig`（`sensor_if_service.cpp:219`）取 `min(SA.samplingInterval, SDC.samplingInterval)` 与 `min(reportInterval)` 作为硬件最终配置。`SetSdcSensor`（`sensor_if_service.cpp:979`）用 `VoteEnable`/`VoteInterval`（`sensor_if_service.cpp:946`/`961`）按 serviceId 投票，`sdcIntervalMap_`（`sensor_if_service.h:113`）记录各 SDC client 的间隔 |
| 关键流程 | SA Enable：`SetBatchSenior(SA)`→`EnableSensorInternal`。SDC Enable：`SetSdcSensor`→`VoteEnable`+`VoteInterval`→`EnableSdcSensor`→`SetBatchSenior(SDC)`→`Enable`。SDC Disable：`DisableSdcSensor`→`EraseSdcSensorBestConfig`→`DisableSensor`（SA 引用计数）→若 SA 仍用则 `SetSaBatch` 回退到 SA 配置 |

### 使用方式（Usage）
| 子维度 | 内容 |
|---|---|
| 核心 API | `SetSdcSensor`（`sensor_if_service.cpp:979`）面向 SA 的 SDC 接口；`SetBatchSenior` 内部按 mode 分流。`SetNewBatch`（`sensor_if_service.cpp:551`）在 Disable 后重算 SA/SDC 合并配置 |

### 代码关联（Code）
| 子维度 | 内容 |
|---|---|
| 核心类 | `SensorClientsManager`（`hdi_service_3.0/sensor_clients_manager.h:41`）；`BatchSeniorMode{SA=0, SDC=1}`（`sensor_if_service.cpp:34`） |
| 核心成员 | `sensorConfig_`/`sdcSensorConfig_`（`sensor_clients_manager.h:105`/`106`）；`sdcIntervalMap_`（`sensor_if_service.h:113`）；`sensorReportCountMap`（`sensor_clients_manager.h:99`） |
| 核心方法 | `SetSdcSensor`/`EnableSdcSensor`/`DisableSdcSensor`（`sensor_if_service.cpp:979`/`1019`/`1043`）；`VoteEnable`/`VoteInterval`（`sensor_if_service.cpp:946`/`961`）；`AdjustSensorConfig`/`UpdateSensorModeConfig`（`sensor_if_service.cpp:219`/`249`）；`SetNewBatch`（`sensor_if_service.cpp:551`） |

### 约束与限制（Constraints）
| 子维度 | 内容 |
|---|---|
| 系统限制 | `CalculateSamplingInterval`（`sensor_if_service.cpp:1011`）rateLevel=0 返回 0（最高频率），否则 `1e9/rateLevel`；`COMMON_REPORT_FREQUENCY=1000000000`（`sensor_if_service.cpp:31`）。SDC Disable 后若 SA 仍用该传感器，调 `SetSaBatch` 把 SA 聚合配置下发（`sensor_if_service.cpp:1043`） |
| 并发约束 | `sdcIntervalMap_` 与 `callbackMap` 由 `sensorServiceMutex_` 保护；`sensorConfig_`/`sdcSensorConfig_` 由 `sensorConfigMutex_`/`sdcSensorConfigMutex_` 分别保护，但 `AdjustSensorConfig` 跨两 map 读取需调用方持 `sensorServiceMutex_` |
| 安全约束 | SDC 通道涉及共享内存直传（`SdcSensorInfo.memAddr`/`ddrSize`），HAL 层 `GetSdcSensorInfo`（`sensor_controller.c:489`）当前为占位返回成功；实际 SDC 共享内存由 product VDI 实现管理，非 product 模式下 SDC 仅做配置投票不实际建立直通 |
