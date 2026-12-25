# face_auth

- [简介](#简介)
- [目录](#目录)
- [架构说明](#架构说明)
- [接口说明](#接口说明)
- [编译构建](#编译构建)
- [配置说明](#配置说明)
- [算法插件适配](#算法插件适配)
- [测试说明](#测试说明)
- [相关仓](#相关仓)

## 简介

face_auth 是 OpenHarmony 驱动子系统中的人脸认证 HDI 实现模块，向上为用户认证框架提供统一的人脸认证驱动接口，向下适配摄像头采集、人脸算法执行环境、TEE/REE 通道等实现。

本模块主要能力包括：

- 提供 FaceAuth HDI 服务与驱动入口。
- 提供 AllInOne 人脸执行器，支持录入、认证、识别、删除、取消、属性查询、命令下发等能力。
- 支持 REE 和 TEE 两种算法执行部署形态，通过 `face_auth_ta_env` 配置切换。
- 支持人脸算法插件化接入，通过 `dlopen` 运行时加载算法插件 `.so`，实现算法与框架解耦。
- 提供 TEE 可信通道代理、算法执行框架、模板安全存储、公共数据结构等基础能力。
- 提供人脸认证相关 fuzz 测试和单元测试入口。

## 目录

```text
face_auth/
├── common/                              # 公共定义、日志和结果码转换
│   ├── include/                         # common_define.h、face_log.h
│   ├── logs/                            # iam_logger.h
│   ├── utils/                           # iam_para2str.h
│   └── src/                             # common_define.c
├── hdi_service/                         # HDI 服务和驱动入口
│   ├── include/                         # 执行器实现、HDI 接口、服务定义
│   ├── src/                             # 驱动注册、服务实现、执行器实现
│   └── param/                           # host 参数配置
├── tee_executor/                        # TEE 执行器子系统
│   ├── adapter/                         # 适配层
│   │   ├── camera/                      # 摄像头管理适配
│   │   ├── face_algo/                   # REE 侧人脸算法适配与插件加载
│   │   │   ├── include/                 # 插件公共接口头（iface_algo_adapter.h、face_algo_plugin_api.h）
│   │   │   ├── src/                     # 宿主层插件加载器（face_algo_adapter.cpp）
│   │   │   └── mock_algo_plugin/        # 默认 Mock 算法插件（开箱即用）
│   │   │                                # （SeetaFace V6 插件已剥离到 base/useriam/useriam_ta/face_auth/face_algo）
│   │   └── memory/                      # 内存分配适配
│   ├── algorithm/                       # 算法执行 CA 层
│   ├── framework/                       # Framework CA 框架，调度算法与 TEE 通信
│   ├── ta_emulator/                     # TEE TA 模拟层（REE 环境下的 TA 功能模拟）
│   │   ├── adapter/                     # TA 侧适配器（crypto、file_operator）
│   │   ├── algo/                        # TA 侧算法桥接
│   │   ├── framework/                   # TA 框架（参数管理、结果管理、调度信息、执行器结果）
│   │   ├── storage/                     # 模板安全存储（database、cache）
│   │   └── utils/                       # TA 工具（attribute TLV 序列化、双向链表）
│   ├── ta_proxy/                        # TEE TA 代理（TEE 环境下的可信通道代理）
│   │   ├── framework/                   # TA 代理框架
│   │   └── sec_binary/                  # 安全二进制描述
│   ├── utils/                           # 通用工具组件
│   │   ├── c_array/                     # 动态数组（Uint8Array、Uint64Array）
│   │   ├── data_parcel/                 # 数据序列化
│   │   ├── semaphore/                   # 同步信号量
│   │   ├── state_machine/               # 状态机
│   │   └── task_queue/                  # 任务队列
│   └── face_auth_tee_executor.gni       # TEE 执行器编译配置
├── test/
│   ├── fuzztest/face_auth/              # fuzz 测试用例
│   └── unittest/                        # 单元测试
├── BUILD.gn                             # 模块编译入口
├── bundle.json                          # 部件元信息
└── README_zh.md                         # 本文件
```

## 架构说明

本模块按照"HDI 服务入口 → 执行器 → Framework CA → 算法/摄像头/TEE 通道"的方式组织：

```text
HDI Service (FaceAuthInterfaceService / AllInOneExecutorImpl)
    ↓
Framework CA (IFrameworkCa) — 调度算法与 TEE 通信
    ↓
┌──────────────────────────────────────────────────────┐
│  face_auth_ta_env == "REE"                           │
│  ┌─────────────────────────────────────────────────┐ │
│  │ TA Emulator (REE 模拟 TA 功能)                   │ │
│  │   ├── framework_ta        (TA 框架逻辑)          │ │
│  │   ├── crypto_adapter      (Ed25519 签名/验签)    │ │
│  │   ├── file_operator       (文件读写)             │ │
│  │   ├── template_database   (模板安全存储)          │ │
│  │   └── attribute           (TLV 序列化)           │ │
│  └─────────────────────────────────────────────────┘ │
│                                                      │
│  face_auth_ta_env == "TEE"                           │
│  ┌─────────────────────────────────────────────────┐ │
│  │ TA Proxy (通过 tee_client 与 TEE 中 TA 通信)     │ │
│  └─────────────────────────────────────────────────┘ │
└──────────────────────────────────────────────────────┘
    ↓
Algorithm CA (IFaceAlgoAdapter) — 插件化加载
    ↓
Camera Adapter (CameraHostManager) — 摄像头采集
```

1. `hdi_service` 提供 `IFaceAuthInterface` 服务实现和 HDI 驱动入口，包含 `FaceAuthInterfaceService` 和 `AllInOneExecutorImpl`。
2. 上层服务通过 `GetExecutorList` 获取 `IAllInOneExecutor` 人脸执行器。
3. `AllInOneExecutorImpl` 将录入、认证、识别、删除、取消等请求委托给 `IFrameworkCa`。
4. `framework` 中的 `FrameworkCa` 负责调度算法 CA 和管理 TEE 通信。根据 `face_auth_ta_env` 配置选择 TA Emulator（REE）或 TA Proxy（TEE）与 TA 层交互。
5. `adapter/face_algo` 负责算法适配，通过 `IFaceAlgoAdapter` 抽象接口支持插件化加载人脸算法。
6. `adapter/camera` 负责摄像头管理，提供人脸图像采集能力。

### TEE 执行架构

TEE 执行器支持两种运行环境：

| 环境 | `face_auth_ta_env` | 说明 | 实现 |
| --- | --- | --- | --- |
| REE 模拟 | `REE` | TA 功能在 REE 侧模拟实现，无需真实 TEE 环境，用于开发和测试。 | `ta_emulator` |
| TEE 真实环境 | `TEE` | 通过 `tee_client` 与 TEE 中的 TA 进行可信通信，用于生产部署。 | `ta_proxy` |

## 接口说明

模块依赖 `drivers_interface_face_auth` 中的 FaceAuth HDI V3.0 接口定义，主要接口如下：

### IFaceAuthInterface

| 接口 | 说明 |
| --- | --- |
| `GetExecutorList` | 获取驱动侧人脸执行器列表。 |
| `SetBufferProducer` | 设置图像缓冲区生产者。 |
| `SetCameraController` | 设置摄像头控制回调。 |
| `GetCameraSettings` | 获取摄像头配置参数。 |
| `SetCameraSecureSeqId` | 设置摄像头安全序列 ID。 |
| `OnCameraError` | 摄像头错误上报处理。 |

### IAllInOneExecutor

| 接口 | 说明 |
| --- | --- |
| `GetExecutorInfo` | 获取执行器信息，包括传感器 ID、认证类型、执行器角色、安全等级等。 |
| `OnRegisterFinish` | 执行器注册完成后，接收框架公钥、已注册模板列表和扩展信息。 |
| `Enroll` | 发起人脸录入。 |
| `Authenticate` | 发起人脸认证。 |
| `Identify` | 发起人脸识别。 |
| `Delete` | 删除人脸模板。 |
| `Cancel` | 取消录入、认证或识别流程。 |
| `SendCommand` | 向驱动下发命令。 |
| `GetProperty` | 查询属性信息。 |
| `SetCachedTemplates` | 设置缓存模板列表。 |
| `RegisterSaCommandCallback` | 注册 SA 命令回调。 |
| `SendMessage` | 发送执行器间消息。 |

### IFrameworkCa

| 接口 | 说明 |
| --- | --- |
| `Init` / `Destroy` | 框架 CA 初始化和销毁。 |
| `Enroll` / `Authenticate` / `Identify` | 录入、认证、识别流程调度。 |
| `Delete` / `Cancel` | 删除模板和取消操作。 |
| `SendCommand` | 命令下发。 |
| `SetBufferProducer` | 设置图像缓冲区。 |
| `GetProperty` | 属性查询。 |

### IFaceAlgoAdapter

| 接口 | 说明 |
| --- | --- |
| `Init` / `Release` | 算法引擎初始化和释放。 |
| `ComputeFeature` | 从人脸图像计算特征向量。 |
| `GetRotationDirection` | 获取人脸图像旋转方向。 |

## 编译构建

模块部件名为 `drivers_peripheral_face_auth`，归属 `hdf` 子系统。

构建入口：

```text
//drivers/peripheral/face_auth:face_auth_entry
```

`face_auth_entry` 在标准系统中依赖以下目标：

- `hdi_service:hdf_face_auth_service`（包含 `libface_auth_driver` 和 `libface_auth_interface_service_3.0`）

在轻量系统场景下，该入口目标不引入具体依赖。

可通过产品配置开启或关闭该部件特性：

```text
drivers_peripheral_face_auth_enabled = true
```

### 安全编译选项

全模块统一开启以下安全编译选项：

- `integer_overflow`、`ubsan`、`boundary_sanitize`、`cfi`、`cfi_cross_dso`
- `branch_protector_ret = "pac_ret"`（PAC 返回地址保护）

### TEE 环境编译

当系统包含 `tee_tee_os_kernel` 部件时，自动启用 `FACE_AUTH_TEE_ENABLE` 宏定义，编译 TEE 相关代码路径（`all_in_one_executor_impl_tee.cpp`、host 参数配置等）。

## 配置说明

主要配置项集中在 `face_auth_tee_executor.gni`。

| 配置项 | 默认值 | 说明 |
| --- | --- | --- |
| `face_auth_ta_env` | `REE` | TA 运行环境，可选 `REE`（模拟）或 `TEE`（真实可信环境）。 |
| `face_algo` | `mock` | 人脸算法选择。`mock` 为内置 Mock 插件（默认），`seetaFace6` 为 SeetaFace V6 插件，其他值视为第三方预构建插件名。 |
| `face_auth_host_data_dir` | `/data/service/el1/public/faceauth` | 人脸认证数据目录。 |
| `enable_template_data_encrypt` | `true` | 是否开启模板数据加密存储。 |

### 命令掩码定义

模块内部通过命令掩码区分不同层级的命令空间：

| 掩码 | 值 | 说明 |
| --- | --- | --- |
| `FRAMEWORK_CA_CMD_MASK` | `0x10000` | Framework CA 层命令 |
| `ALGO_CA_CMD_MASK` | `0x20000` | Algorithm CA 层命令 |
| `FRAMEWORK_TA_CMD_MASK` | `0x40000` | Framework TA 层命令 |
| `ALGO_TA_CMD_MASK` | `0x80000` | Algorithm TA 层命令 |

## 算法插件适配

人脸算法通过插件化机制接入，框架在运行时通过 `dlopen` 加载算法插件动态库。

### 插件 API

`face_algo_plugin_api.h` 定义了算法插件的 C-ABI 接口契约：

- **入口符号**：`FaceAlgoPluginInit`
- **销毁符号**：`FaceAlgoPluginDestroy`
- **回调注册**：插件初始化时通过回调输出 `CreateFaceAlgoAdapterFunc`（创建 `IFaceAlgoAdapter` 实例）。插件仅负责 CA 侧的特征提取，特征比对由 TA 侧完成。

### 插件加载流程

1. 框架通过 `dlopen` 加载算法插件 `.so`。
2. 查找并调用 `FaceAlgoPluginInit`，获取创建函数指针。
3. 通过创建函数获取 `IFaceAlgoAdapter` 实例（生命周期由插件管理）。
4. 框架销毁时调用 `FaceAlgoPluginDestroy`，随后 `dlclose` 卸载插件。

### 内置插件

| 插件 | `face_algo` 值 | 构建产物 | 说明 |
| --- | --- | --- | --- |
| Mock | `mock`（默认） | `libmock_algo_plugin.so` | 内置 Mock 算法，提供固定特征向量，用于开发调试。 |
| SeetaFace V6 | `seetaFace6` | `libface_auth_seetaface_v6_plugin.z.so` | 基于 SeetaFace6 SDK 的完整算法实现，包含人脸检测、关键点、质量评估、特征提取。实现与预编译库见 `base/useriam/useriam_ta/face_auth/face_algo`（`part_name = useriam_ta`），本仓仅通过 `dlopen` 按 soname 加载。 |

### 第三方预构建插件

设置 `face_algo` 为自定义值（如 `acme_face`），框架将加载 `lib<值>_plugin.so`（如 `libacme_face_plugin.so`）。第三方插件只需实现 `face_algo_plugin_api.h` 中定义的 C-ABI 接口（`FaceAlgoPluginInit` / `FaceAlgoPluginDestroy`），详细适配说明参见 `base/useriam/useriam_ta/face_auth/face_algo/plugin`（插件源码与 `seeta_face_v6_adapter.h`）。

## 测试说明

### Fuzz 测试

fuzz 测试入口：

```text
//drivers/peripheral/face_auth/test/fuzztest/face_auth:hdf_face_auth_fuzztest
```

包含以下 fuzz 测试目标：

- `FaceAuthAllInOneExecutorFuzzTest` — 执行器接口 fuzz
- `FaceAuthAllInOneExecutorStubFuzzTest` — 执行器 Stub 侧 fuzz
- `FaceAuthInterfaceServiceFuzzTest` — 服务接口 fuzz
- `FaceAuthInterfaceStubFuzzTest` — 服务 Stub 侧 fuzz

### 单元测试

单元测试入口：

```text
//drivers/peripheral/face_auth/test/unittest:face_auth_unittest
```

包含以下单元测试模块：

| 测试模块 | 测试目标 | 说明 |
| --- | --- | --- |
| `attribute_test` | `FaceAuthAttributeTest` | TLV 序列化/反序列化 |
| `c_array_test` | `TeeExecutorCArrayTest` | 动态数组操作 |
| `common_define_test` | `FaceAuthCommonDefineTest` | 结果码转换 |
| `data_parcel_test` | `TeeExecutorDataParcelTest` | 数据序列化 |
| `double_linked_list_test` | `FaceAuthDoubleLinkedListTest` | 双向链表操作 |
| `memory_adapter_test` | `TeeExecutorMemoryAdapterTest` | 内存分配适配 |
| `semaphore_test` | `TeeExecutorSemaphoreTest` | 同步信号量 |
| `state_machine_test` | `TeeExecutorStateMachineTest` | 状态机 |
| `task_queue_test` | `TeeExecutorTaskQueueTest` | 任务队列 |

## 相关仓

- [drivers_peripheral](https://gitee.com/openharmony/drivers_peripheral)
- [drivers_interface](https://gitee.com/openharmony/drivers_interface)
- [useriam_user_auth_framework](https://gitee.com/openharmony/useriam_user_auth_framework)
- [useriam_face_auth](https://gitee.com/openharmony/useriam_face_auth)
