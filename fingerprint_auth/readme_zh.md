# fingerprint_auth

- [简介](#简介)
- [目录](#目录)
- [架构说明](#架构说明)
- [接口说明](#接口说明)
- [编译构建](#编译构建)
- [配置说明](#配置说明)
- [传感器适配](#传感器适配)
- [独立安全模块适配](#独立安全模块适配)
- [REE 侧算法适配](#ree-侧算法适配)
- [测试说明](#测试说明)
- [相关仓](#相关仓)

## 简介

fingerprint_auth 是 OpenHarmony 驱动子系统中的指纹认证 HDI 实现模块，向上为用户认证框架提供统一的指纹认证驱动接口，向下适配指纹传感器、算法执行环境、TEE/REE 通道及独立安全模块等实现。

本模块主要能力包括：

- 提供 FingerprintAuth HDI 服务与驱动入口。
- 提供 AllInOne 指纹执行器，支持录入、认证、识别、删除、取消、属性查询、命令下发等能力。
- 支持 REE、TEE、独立安全模块等不同采集和算法执行部署形态（F1~F5）。
- 支持指纹传感器适配，通过插件机制接入电容型、光学型、独立模组型等多种传感器，并提供 mock 实现用于测试。
- 支持独立安全模块适配，模块内部可自主完成采集、特征提取、比对和模板存储。
- 提供 TEE 可信通道、算法执行框架、公共数据结构、状态机、信号量、序列化等基础能力。
- 提供指纹认证相关 fuzz 测试和多类型 mock 探测集成测试入口。

## 目录

```text
fingerprint_auth/
├── adapter/                         # 适配层
│   ├── fingerprint_algo/            # REE 侧算法适配接口与 mock 实现
│   ├── fingerprint_sensor/          # 指纹传感器适配基座
│   │   ├── include/                 # 适配接口、插件 ABI、能力定义
│   │   ├── src/                     # 工厂、PluginManager、PluginAdapter、mock
│   │   └── plugins/                 # 传感器厂商插件（含硬件通信实现）
├── algorithm/                       # 指纹算法执行框架与执行器（F1~F5）
├── common/                          # 公共定义、日志和配置
├── framework/                       # Framework CA 层封装
├── hdi_service/                     # HDI 服务和驱动实现
├── ta_proxy/                        # TEE 可信通道与 TA 代理
├── test/fuzztest/fingerprint_auth/  # fuzz 测试用例
├── utils/                           # 通用工具组件（数据序列化、信号量、状态机）
├── BUILD.gn                         # 模块编译入口
├── bundle.json                      # 部件元信息
└── fingerprint_auth.gni             # 模块编译配置
```

## 架构说明

本模块按照"HDI 服务入口 → 执行器 → Framework CA → 算法/传感器/TEE 通道"的方式组织：

```text
HDI Service (AllInOneExecutorImpl)
    ↓
Framework CA (FrameworkCa) — 动态加载算法 CA (.so)
    ↓
Algorithm CA (AlgoCa) — 状态机驱动，委托 IExecutor
    ↓
IExecutor (F1~F5 五种实现)
    ↓
IFingerprintSensorAdapter / IModuleProxy / IFingerprintAlgoAdapter
    ↓
PluginManager (REE dlopen) / 静态链接 (TA)
    ↓
Mock/厂商插件 (plugins/<type-or-vendor>/)
```

1. `hdi_service` 提供 `IFingerprintAuthInterface` 服务实现和 HDI 驱动入口。
2. 上层服务通过 `GetExecutorList` 获取 `IAllInOneExecutor` 指纹执行器。
3. `IAllInOneExecutor` 将录入、认证、识别、删除、取消、命令和属性查询等请求转交给 `framework` 与 `algorithm`。
4. `algorithm` 中的 `AlgoCa` 通过状态机驱动采集和算法调度流程，根据 `fingerprint_capture_site` 和 `fingerprint_algo_site` 选择 F1~F5 中对应的 `IExecutor` 实现执行具体逻辑。
5. `adapter/fingerprint_sensor` 负责指纹传感器适配，提供抽象接口 `IFingerprintSensorAdapter` 和插件加载机制，与厂商实现完全解耦。
6. `ta_proxy` 负责 REE 与 TEE/TA 之间的可信通信。

### 执行架构（F1~F5）

采集和算法执行位置支持以下典型组合：

| 场景 | `fingerprint_capture_site` | `fingerprint_algo_site` | 说明 | 执行器类 |
| --- | --- | --- | --- | --- |
| F1 | `ree` | `tee` | 默认生产形态，REE 采集、TEE 算法。 | `ReeCaptureTeeAlgoExecutor` |
| F2 | `tee` | `tee` | TEE 采集、TEE 算法，指纹图像不离开 TEE。 | `TeeExecutor` |
| F3 | `ree` | `ree` | REE 采集、REE 算法，主要用于无 TEE 算法依赖的测试场景。 | `ReeExecutor` |
| F4 | `module` | `module` | 独立安全模块完成采集和算法。 | `ModuleExecutor` |
| F5 | `tee` | `module` | TEE 采集、独立安全模块算法。 | `TeeCaptureModuleAlgoExecutor` |

## 接口说明

模块依赖 `drivers_interface_fingerprint_auth` 中的 FingerprintAuth HDI V2.0 接口定义，主要接口如下：

### IFingerprintAuthInterface

| 接口 | 说明 |
| --- | --- |
| `GetExecutorList` | 获取驱动侧指纹执行器列表。 |

### IAllInOneExecutor

| 接口 | 说明 |
| --- | --- |
| `GetExecutorInfo` | 获取执行器信息，包括传感器 ID、认证类型、执行器角色、安全等级、公钥等。 |
| `OnRegisterFinish` | 执行器注册完成后，接收框架公钥、已注册模板列表和扩展信息。 |
| `Enroll` | 发起指纹录入。 |
| `Authenticate` | 发起指纹认证。 |
| `Identify` | 发起指纹识别。 |
| `Delete` | 删除指纹模板。 |
| `Cancel` | 取消录入、认证或识别流程。 |
| `SendCommand` | 向驱动下发命令。 |
| `GetProperty` | 查询属性信息，如认证子类型、剩余尝试次数、锁定时间、录入进度、传感器信息等。 |
| `SetCachedTemplates` | 设置缓存模板列表。 |
| `RegisterSaCommandCallback` | 注册 SA 命令回调。 |
| `SendMessage` | 发送执行器间消息。 |

### IExecutorCallback

| 接口 | 说明 |
| --- | --- |
| `OnResult` | 上报异步操作结果。 |
| `OnTip` | 上报录入、认证过程中的提示信息。 |
| `OnMessage` | 上报目标角色消息。 |

## 编译构建

模块部件名为 `drivers_peripheral_fingerprint_auth`，归属 `hdf` 子系统。

构建入口：

```text
//drivers/peripheral/fingerprint_auth:fingerprint_auth_entry
```

`fingerprint_auth_entry` 在标准系统中默认依赖以下目标：

- `hdi_service:hdf_fingerprint_auth_service`
- `framework:fingerprint_auth_framework`
- `algorithm:fingerprint_auth_algorithm`
- `adapter/fingerprint_sensor:fingerprint_sensor_all`

在轻量系统场景下，该入口目标不引入具体依赖。

可通过产品配置开启或关闭该部件特性：

```text
drivers_peripheral_fingerprint_auth_enabled = true
```

### 公共基座与厂商插件解耦

`adapter/fingerprint_sensor` 作为适配层接口基座，与 `plugins/` 目录下的厂商插件完全解耦：

- 公共基座 (`fingerprint_sensor_adapter`) 编译时不引用任何 `plugins/` 路径，移除 `plugins/` 目录不影响基座编译。
- REE 侧通过 `PluginManager` 运行时 dlopen 加载插件，编译期无需感知插件存在。
- TA 侧通过 `fingerprint_sensor_vendor_target` 变量间接引用厂商 source_set，变量为空时使用 mock 兜底。
- 厂商插件可独立构建为 `.so`，仅需实现 `sensor_plugin.h` 中定义的 C-ABI 接口契约。

### 安全编译选项

全模块统一开启以下安全编译选项：

- `integer_overflow`、`ubsan`、`boundary_sanitize`、`cfi`、`cfi_cross_dso`
- `branch_protector_ret = "pac_ret"`（PAC 返回地址保护）

## 配置说明

主要配置项集中在 `fingerprint_auth.gni`。

| 配置项 | 默认值 | 说明 |
| --- | --- | --- |
| `drivers_peripheral_fingerprint_auth_enable_dynamic_load` | `false` | 是否启用动态加载相关能力。 |
| `fingerprint_auth_tee_enable` | 自动检测 | 设备使能 `tee_tee_os_kernel` 时为 `true`，启用 TEE 实现方案；否则为 `false`，使用纯 REE mock 方案。产品可覆盖。 |
| `fingerprint_algo` | `mock` | 指纹算法适配选择。REE 侧默认使用 mock；产品可通过 `fingerprint_algo_vendor_target` 配置厂商算法。 |
| `fingerprint_auth_host_data_dir` | `/data/service/el1/public/fingerprintauth` | 指纹认证数据目录。 |
| `fp_enable_debug` | `false` | 是否开启调试能力。 |
| `fingerprint_auth_host_debug_dir` | `/data/test/fingerprintauth_debug` | 调试数据目录。 |
| `fp_enable_template_data_encrypt` | `true` | 是否开启模板数据加密。 |
| `fingerprint_sensor_vendor` | `mock` | 传感器厂商元数据（用于日志/配置上报）。实际构建选择通过下方 target 变量配置。 |
| `fingerprint_sensor_type` | `capacitive` | 传感器类型，可选 `capacitive`、`optical`、`module`，默认使用电容型 mock。 |
| `fingerprint_sensor_bus` | `uart` | 传感器总线，可选 `uart`、`usb`、`spi`、`i2c`。 |
| `fingerprint_sensor_vendor_target` | 电容型 mock source_set | TA 侧传感器适配 source_set target 路径；默认使用电容型 mock，产品可覆盖为厂商实现。 |
| `fingerprint_sensor_plugin_target` | 电容型 mock 插件 | REE 侧传感器插件 shared_library target 路径；默认使用电容型 mock，产品可覆盖为厂商实现。 |
| `fingerprint_algo_vendor_target` | 空字符串 | REE 侧厂商算法适配 source_set target 路径；为空时使用 mock。 |
| `fingerprint_capture_site` | `tee` | 图像采集执行位置，可选 `ree`、`tee`、`module`。 |
| `fingerprint_algo_site` | `tee` | 算法执行位置，可选 `ree`、`tee`、`module`。 |
| `fingerprint_module_vendor` | 空字符串 | 独立安全模块厂商；为空时使用 mock。 |
| `fingerprint_module_auth_required` | `true` | 独立安全模块结果是否需要签名校验。 |

### 厂商接入配置示例

产品在配置 overlay 中设置 target 变量即可接入厂商插件，无需修改公共代码：

```gn
# 示例：接入厂商传感器插件
fingerprint_sensor_vendor = "vendor_name"
fingerprint_sensor_vendor_target = "//drivers/peripheral/fingerprint_auth/adapter/fingerprint_sensor/plugins/<type-or-vendor>:<target>"
fingerprint_sensor_plugin_target = "//drivers/peripheral/fingerprint_auth/adapter/fingerprint_sensor/plugins/<type-or-vendor>:<target>"

# 示例：接入厂商算法适配
fingerprint_algo_vendor_target = "//drivers/peripheral/fingerprint_auth/adapter/fingerprint_algo/src:<vendor>_algo_source_set"
```

## 传感器适配

指纹传感器适配位于 `adapter/fingerprint_sensor`，核心接口为 `IFingerprintSensorAdapter`。该接口继承 `ISensorCapture`，负责提供传感器初始化、连通性测试、手指检测、图像采集、脏污检测、补光控制、厂商信息和型号信息等能力。

### 插件 ABI 接口

`sensor_plugin.h` 定义了 TEE 侧传感器插件的 C-ABI 接口契约，厂商插件需实现以下内容：

- **入口符号**：`FpSensorPluginEntry`
- **ABI 版本**：需与 `FP_SENSOR_PLUGIN_VERSION` 保持精确匹配
- **必选函数**：`create`、`destroy`、`init`、`release`、`testConnect`、`detectFinger`、`captureImage`、`freeImage`、`getInfo`
- **可选函数**：`setIllumination`、`detectDirty`、`enterLowPower`、`exitLowPower`、`calibrate`（为 NULL 时框架返回不支持）

插件通过 `FpSensorInfo` 结构体声明传感器能力、图像格式和导航参数。框架在加载时校验插件像素格式与算法期望格式是否匹配，不匹配则拒绝加载。

### TEE 静态链接模式

当 `fingerprint_auth_tee_enable` 为 `true` 时，传感器适配在编译期通过 `fingerprint_sensor_vendor_target` 静态链接厂商 source_set。该 source_set 包含厂商适配器实现、硬件通信层和 `IFingerprintSensorAdapter::Create()` 工厂。未设置时默认使用 mock 适配器。

厂商 source_set 需提供自己的 `IFingerprintSensorAdapter::Create()` 实现，覆盖公共基座中的 mock 工厂。

### 插件生命周期

框架强制以下调用顺序：

```text
create() → init() → [detectFinger() → captureImage() → freeImage()]* → release() → destroy()
```

- `init()` 幂等：已初始化时返回成功而不重复初始化硬件。
- `captureImage()` 成功后必须配对调用 `freeImage()` 释放图像缓冲。
- `release()` 后需重新 `init()` 才能继续使用传感器。

## TEE 侧算法适配

当 `fingerprint_algo_site == "ree"`（F3 场景）时，指纹算法在 TEE 侧执行。`IFingerprintAlgoAdapter` 是算法适配的抽象接口，提供以下能力：

- `Init()` / `Destroy()`：算法引擎初始化和释放
- `ExtractFeature()`：从图像提取指纹特征
- `CompareFeature()`：比对两个特征并返回相似度得分
- `MergeFeatures()`：合并多个特征样本为模板
- `GetFeatureSize()` / `GetMatchThreshold()` / `GetEnrollStepCount()`：算法元数据

默认提供 `MockFingerprintAlgoAdapter` 实现，产品可通过 `fingerprint_algo_vendor_target` 接入厂商算法。

## 测试说明

### Fuzz 测试

fuzz 测试入口：

```text
//drivers/peripheral/fingerprint_auth/test/fuzztest/fingerprint_auth:hdf_fingerprint_auth_fuzztest
```

当前包含以下 fuzz 测试目标：

- `FingerprintAuthAllInOneExecutorFuzzTest`
- `FingerprintAuthAllInOneExecutorStubFuzzTest`
- `FingerprintAuthInterfaceServiceFuzzTest`
- `FingerprintAuthInterfaceStubFuzzTest`

### 多类型 mock 探测

多类型 mock 探测集成测试位于 `adapter/fingerprint_sensor/plugins/test/`，用于验证电容型、光学型和独立模组型 mock 适配器能力。

## 相关仓

- [drivers_peripheral](https://gitee.com/openharmony/drivers_peripheral)
- [drivers_interface](https://gitee.com/openharmony/drivers_interface)
- [useriam_user_auth_framework](https://gitee.com/openharmony/useriam_user_auth_framework)
