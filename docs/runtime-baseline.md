# PluginRuntime 1.0 的兼容范围与复测基线

[M0-01、M0-02 验收要求](plugin-runtime-1.0.md#part-3) · [实施记录](runtime-progress.md) · [当前 SDK 用法](sdk-consumer.md)

本文固定迁移前的输入。合并 #131 后的契约 9 实测见[本次证据索引](#契约-9-复验证据)。每次复测单独记录实际提交、二进制和结果。1.0 的公开面尚待签核。

## 锁定输入

- **源码复测** 从 [03PIE-Eve/Loom](https://github.com/03PIE-Eve/Loom/commit/6b358006657c3b2bd4e83dcd7eb8c89ec8b7919c72d01373ea26c41ce22d4bed) 的 `6b358006657c3b2bd4e83dcd7eb8c89ec8b7919c72d01373ea26c41ce22d4bed` 开始。工作台 2.1.0、PluginRuntime SDK 0.5.0、工作台契约 8 分别由 [根构建配置](../CMakeLists.txt) 声明。
- **已发行对照** [工作台 v2.1.0](https://github.com/03PIE-Eve/Loom/releases/tag/v2.1.0) 与 [SDK sdk-v2.1.0](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.1.0) 对应 `c04b8bd48b89961a93b49b3ca866d5e623b6510f15b1edc3b0dc49eef0d90509`。安装器 SHA-256 为 `977172e211ee524b9f85d41772bcc337fd65d2e4d05dfa397353ad4371be73b8`，SDK ZIP 为 `eae4a4604e666391920e9bf6ae231f621b4308fa87b24f6ddfebdba2e8b1d433`。
- **试点** Platform 的 [追踪和导出样例](https://github.com/03PIE-Eve/Loom-Platform/tree/a154c67f475339f32eedc9227fafd196c71c4780) 取 `a154c67f475339f32eedc9227fafd196c71c4780`，该仓五个正式包另取下表的发行提交。AI 使用 [P2 的 B 批](ai-p2-acceptance.md#b-批推荐制品)。A 批仅用作跨版本升级对照。

下表仓名均带 `03PIE-Eve/Loom-` 前缀。摘要取自对应 GitHub Release 的资产元数据。下载后复算文件摘要，源码重建的 DLL 和归档按实测另记，禁止沿用发行摘要。

| 仓库与版本 | Git 提交 | 发行包 SHA-256 |
| --- | --- | --- |
| [Runtime-Logs v2.1.0](https://github.com/03PIE-Eve/Loom-Runtime-Logs/releases/tag/v2.1.0) | `516b1f9e9a8b95e70cf488837186f71a4f797869` | `f8590ceb36ee108fd78a6ac9add3a5b7c3ed0ec6e85c2c97b215a09bb9204064` |
| [Workspace-Extensions v2.1.0](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/releases/tag/v2.1.0) | `57a6d800c52a89eb81a3fa49186c9a576f8af68a` | `19b82347a21bf15046ede98523414ecf86bba730fb4d9713c93deac50e638206` |
| [Desktop-Ela v2.1.0](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/tag/v2.1.0) | `ff341d8e57a29a711d5043009d9ec8aec15caf6c` | `7d8a6acc2956f9bf7f9d971afc008a615b0b88a7c527a1d6ad8b2fee8714e76b` |
| [Platform-Contracts v1.1.0](https://github.com/03PIE-Eve/Loom-Platform-Contracts/releases/tag/v1.1.0) | `2d8088672a0e1dda287b695ecc8cc5ed0acadb93` | `28cb84261b972e64106a7f124b9eede1a78ce03bc250823832cc3383d045780b` |
| [Platform v0.1.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.1.0) | `9fdf91aa438af4426d4bc21eada8a86d0f11ba13` | 见下表 |
| [AI-Contracts v3.1.0](https://github.com/03PIE-Eve/Loom-AI-Contracts/releases/tag/v3.1.0) | `425920f8c3c9eb9b55adf7610f0941bcb71d2a97` | 源码契约，无运行包 |
| [AI-UI v0.13.0](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.13.0) | `e33de03b0e4e0b7e87e275afd595bf8f519eefa5` | `9dd193758c07c3056f80a190103f243842cda1b3d61f1abe43195c4ba069f7fc` |
| [AI-Session v0.13.0](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.13.0) | `46f40f9d38c4917cc32702bdba16a66f17675fb3` | `bc567e41f2085e720fe6909ac65a6bbe67d4e30441295e4f72a1f30b50f40ca2` |
| [AI-Compaction v0.5.0](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.5.0) | `8a57b3568ea883d64f7d7f5be787df9432ad33d0` | `3ecf9e13f9c499a5ed28cd417657ce189418a5c07bbe500eb262e3715c178815` |
| [AI-Harness v0.17.0](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.17.0) | `65f103ed44e29f1f6dd2d9cdb028b8c96f8fff8a` | `3f986407c9337face3dbd0f312b38a37d55932e729e62e10f07ebcaf19328751` |
| [AI-Tool-Materials v0.4.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.4.0) | `8bd4c1f67d5a3f2bed55784acec4dc2be6c7c4ba` | `12d387103a0600432ed7765017750e8c9d6f291bedecf59e8857c2165b8c6e09` |
| [AI-Tool-Files v0.9.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.9.0) | `12a4ce7b52c3c8ae54c5e7cc78f5bc65a381e2ca` | `b76039c0482b61e951a59a07d766414abd04b04f46160ac6c266b1938928bfc3` |
| [AI-LLM v1.5.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v1.5.0) | `56bd7b2f03abeb39e65058423ea76fe72b3a92e0` | `a0c9d594a2685bb31edc9ca75f0d521181abbfd621df52fd6a8b34e0933aa8f7` |
| [AI-Agent v0.25.0](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.25.0) | `bfd817f0ef9b8be5dbca1df16298c6684fce5c1c` | `a1b79c545bde2aa1bb557eedcbd3fe243eb1efef9770b8d7f948142f930a6ce1` |
| [AI-Capability-Bridge v0.1.0](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/releases/tag/v0.1.0) | `da0144c5acdd36bacdcdfac5179b83804007c18f` | `0f8ad9a01bbd7aedc0febe5ddb3ff1871cde517ae6e9b93e74882f34e99ee00c` |
| [Language-zh-CN v1.0.3](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.3) | `f7c93cfe53d723208cf7c790b836068ed9416996` | `3e17ae0c4ac76a31b51d92eab9a65345603accdef8683e3383d4176d801b6958` |

| Platform v0.1.0 归档 | SHA-256 |
| --- | --- |
| `loom_platform_capability.pluginpkg` | `5467969127fc7bb856f6c9645e9f646e70193eab7c2456f9b0852871cbe34c5b` |
| `loom_platform_observability.pluginpkg` | `10eff98e51ae3ee31bb68852962aace32d1d5baae0dd3ad0b829e903f96a94db` |
| `loom_platform_permission.pluginpkg` | `04bb25186ee449ef7887bf66ac85162bd173b70ace96381a6200cafd98b092d5` |
| `loom_platform_storage.pluginpkg` | `ee3855d0386601cfdd2532ce165285b2b3d5bdb260a39cd6a9d651977726101f` |
| `loom_platform_task.pluginpkg` | `bec0be989e9a6a292ee2965647041f3d3701fbfe12d4db42f406755c43697256` |

## 接口与消费者

以下按[头文件](../sdk/include/)归组。从声明所在头定位目标，按表中调用仓和测试复核具体符号。C++ 目标省略 `PluginRuntime::`，文件省略 `plugin_runtime/` 与 `.hpp`。`detail`、私有成员和调试用内部结构不承诺兼容。导出由 [PluginRuntimeSdk.cmake](../cmake/PluginRuntimeSdk.cmake) 和 [安装包配置](../cmake/PluginRuntimeConfig.cmake.in) 决定。宿主声明即使随头目录安装，也不能单凭可见性向业务插件开放。

| 分类 | 目标与主要声明 | 消费者与验收入口 |
| --- | --- | --- |
| 支持 | `Core` 的 `build_info, identity, state, error, result, cancellation, task, scheduler, clock, observation` | 独立 C++17 消费者、三角色、Platform、AI，`foundation.sdk_contract`、`w2`、`host.continuity_cycles` |
| 支持 | `Core` 的 `instance, kernel, effect, service, event`，插件从本代 Context 取得能力 | AI Session、Compaction、Harness、Agent、Files、Materials、LLM、能力桥与 Platform，`w3`、`w4.contract_*`、`w5.children_*`、`w6.events_*` 和 A01–B06 |
| 支持 | `Qt` 的 `qt/*`，`QtPluginSdk` 的 `module/qt_plugin, module/qt_state_plugin, module/qt_local_data_files, module/origin` 和状态传输值 `migration_state` | Platform 与 Qt 业务工厂、AI 工具、三角色，`p4.qt_preflight_*`、`p4.qt_runtime_data_uninstall`、`host.live_update` |
| 支持 | `Ui`、`QtUiPluginSdk` 的 `ui/*` 贡献接口，`DesktopSdk` 的 `desktop/*` 布局接口 | Desktop-Ela、AI UI、LLM、Workspace-Extensions，`sdk.installed_qt_consumer`、`platform.desktop_lifecycle` |
| 支持 | [Native C11 接口](abi-v1.md) `plugin_runtime_abi/{module_query,plugin,state}.h`，独立入口和表协议 | Native 业务模块与 [C、C++ 夹具](../tests/abi/)，`p4.query_layout`、`p4.business_layout`、`p4.business_negotiation`、`p5.native_state_*` |
| 宿主私有 | `loader/*`、模块目录及加载器、`publication`、`replacement*`、`WorkbenchHost::*` 和 [工作台装配](../contracts/workbench/) | 预装角色及集成宿主，`p3.kernel_driver_*`、`p5.*`、`platform.*`。禁止将宿主目录或工作区实现链接进业务 DLL |
| 试验 | `Core` 的 `config_cell`、`Context::bindConfig`、`Context::runningConfig`、`Instance::supportsInPlace` 与 `Instance::updateInPlace` | [原位配置](runtime-configuration.md)、`core.in_place`、`sdk.trace_config_demo` 及 `p3.configuration_in_place_*`。字段许可与配置会话留在宿主 |
| 试验 | `Core` 的 `lifecycle`、`Kernel::observeLifecycle`、`Kernel::lifecycleSnapshot`、`Instance::dynamicDependencies`，由持有相应对象的宿主或开发者查询 | [M2 协议](runtime-diagnostics.md)、[依赖](runtime-dependencies.md)、`core.lifecycle_observation`、`core.dependency_diagnostics`。宿主私有日志接收端见 `host.diagnostics` |
| 试验 | `testing/*` 仅供测试。M1 在 `Core` 上增加 `composition`、`registration`（`registerOwned`）与 `scoped_timer`。独立 `Testing` 目标提供 `testing/fixture`，接口由 [ADR-0011](adr/0011-sdk-composition.md) 跟踪 | 内核单测、独立安装工程、Session 和 UI 迁移验证。正式纳入前单列测试依赖 |

Platform Contracts 和 AI Contracts 单独安装，能力桥同时消费两套接口。简体中文包只有资源，沿用格式 1。原生扩展包用格式 2。模板的 `find_package(PluginRuntime … EXACT CONFIG REQUIRED)` 使用 SDK 版本，`package.json` 的 `workbench` 记录产品版本与契约。1.x 计划保证经签核的源接口与行为。预编译 C++ 插件仍按配套工具链重建。

### 构建和拒绝条件

M2-05 起，Qt 模块按值传入的 Context 多一个捕获修订，候选 CMake 助手和宿主共同使用 `toolchain.contextAbi = 2`。旧 DLL 即使 SDK 版本相同也会在加载前被拒绝。用同一候选重新构建宿主、SDK 和 Qt 插件，回退时整套恢复。[负例](../tests/qt/qt_preflight.cmake)单独移除该字段。版本、工作台契约和 Native C ABI 沿用上表。

- 可移植 Core 用 CMake 3.21 以上、Ninja、C++17 和 GCC 或 MSVC。Windows 安装 SDK 要求 MSVC x64、共享 Core、同一编译器完整版本、单配置和动态 CRT，Release 为 `/MD`，Debug 为 `/MDd`。2.1.0 发行工具集为 14.44.35207。Qt 组件依赖 Qt 5.15.2，校验迭代器调试级别、指针宽度、SDK 及运行库身份。Linux 源码测试只覆盖相应的可移植路径。
- Native 业务、模块发现、状态表当前分别为 1.0。显式卸载另有模块发现 minor 1 条件，仍须独立核准。校验 major、已知前缀长度、保留字段为零、能力位和必需函数指针。`SERVICES` 要求 `EFFECTS`。新 minor 仅允许可识别的兼容扩展。升级 SDK 不自动改变 ABI、产品版本或工作台契约。
- 在 Windows 先运行 `ctest --preset ela-msvc-release -R '^p4[.]qt_preflight_(sdk|legacy_context)$' --no-tests=error`。已有[反例](../tests/qt/qt_preflight.cmake)在真实 DLL 元数据写入 SDK 9.0.0，应报 `AbiMismatch`、`module.qt.preflight`，无 DLL 映射或新增模块记录。`sdk.workbench_prefix` 检查混合安装前缀，`sdk.installed_qt_consumer` 另检错误桌面及恢复。
- 工作台契约冲突另由 [host.live_update](../tests/host/live/live_update.cpp) 验证。在隔离工作区让提供者 A 运行，把同一份预编译 B 分别打成正常包和工作台契约加一的包。核对 DLL 摘要、模块与版本一致，错误包在管理器 preview 阶段收到 `ConfigConflict`。检查 A 身份与激活轨迹、会话对象、期望和持久化修订以及工作区文件内容均未改变，再继续安装正常包。该用例和 SDK 元数据预检分别覆盖两层拒绝。

### 迁移和恢复

1. 发布工程保留本表宿主、三个角色、依赖契约、运行包和工作区备份。SDK 负责人在新前缀安装，先编译无 Qt 消费者和 UI 模板，验证自带模板与导出版本一致。
2. 工作台负责人使用同一份 SDK 重新构建三个角色并装配。再按 Platform Contracts、Platform 和 AI Contracts、各自的消费者、最后能力桥的顺序验证。业务组合按 [A01–B06](ai-acceptance.md) 重跑。
3. Session 维护者核对 [22 处 bindOptional](https://github.com/03PIE-Eve/Loom-AI-Session/blob/46f40f9d38c4917cc32702bdba16a66f17675fb3/src/activation.cpp)，UI 维护者核对 [17 处 observe](https://github.com/03PIE-Eve/Loom-AI-UI/blob/e33de03b0e4e0b7e87e275afd595bf8f519eefa5/src/connections.hpp)。迁移后移除重复观察 Runtime 及清理，保留视图寿命适配。底层 `inject` 和租约协议保留。本阶段没有计划删除的公共 ABI 入口。
4. 恢复时先停止新写入，排空消费者再退役提供者。恢复配套旧宿主、角色和服务包，再恢复消费者、桥和原选择。若持久化格式不支持降级，先恢复备份，复核重开、草稿、导出唯一性与审批状态。禁止仅替换单个共享库。

## 每组生成一份 baseline.json

[采集工具](../tools/runtime_baseline.py)从测试所用的干净工作树及构建目录导入原始 CTest JUnit，使用缓存记录的 CTest 和相同筛选条件重新发现用例。脚本可放在新工作树中，通过 `--source` 指向锁定的旧工作树。先保留本次构建日志和测试命令，测试结束后立即执行采集。不要在两步之间更换源码、工具链或二进制。

```sh
# 在被测的 Loom 工作树执行。每次运行使用新的证据目录。
cmake --preset core-gcc-debug
cmake --build --preset core-gcc-debug
mkdir -p build/evidence/core-gcc-debug
ctest --preset core-gcc-debug --no-tests=error --output-junit "$PWD/build/evidence/core-gcc-debug/ctest.xml"
python3 tools/runtime_baseline.py --preset core-gcc-debug \
  --junit build/evidence/core-gcc-debug/ctest.xml \
  --require foundation.sdk_contract --require host.continuity_cycles \
  --output build/evidence/core-gcc-debug/baseline.json
python3 -m unittest discover -s tests/memory
```

- 默认核对整个预设。单组测试给 CTest 和采集工具传完全相同的 `-R` 和 `-L`。用 `--require` 重复点名关键测试。发现为空、必测项未注册、XML 与发现集不符、重复、跳过、禁用、错误、失败或制品缺失均导致非零退出。原始失败报告和跳过原因保留在 XML 中。输出用新路径，采集失败不能引用旧报告。
- 成功输出含 `taskId`、实际提交和工作树状态、机器、C/C++ 编译器和测试程序摘要、CMake 配置、筛选参数、运行时间、清单及计数、原始 XML 的 SHA-256。`--artifact` 可重复登记本次实际使用的宿主、共享库、安装包或采样原表。报告摘要是采集时刻的文件指纹。JUnit 自身无法证明文件从运行开始到采集时从未变化。`dirty=true` 只用于开发排查。复核人将命令行、错误关联、审批意见及补测结果与原始证据一起归档。`review=pending` 表示待复核。
- Linux 内存测试另按[逐项保留核查](p1-memory.md#复验与限制)执行 `CTEST_PARALLEL_LEVEL=3 python3 tools/check_core_memory.py`。保留 `Testing/Memory` 中的 XML 和日志，不能把预期非零的故障组作为普通通过组导入。Release 性能采样见[测量说明](../tests/benchmarks/README.md)。单轮调度量和耗时分别留存，另记配额及并发负载。
- Windows 依次复跑 `core-msvc-debug`、无 Qt 的 `core-msvc-release` 安装测试和 `ela-msvc-release`。无 Qt 安装用 `sdk.installed_core_consumer` 编译并运行[独立工程](runtime-fixture.md)，须显式启用 `PLUGIN_RUNTIME_SHARED_CORE` 和 `PLUGIN_RUNTIME_INSTALL_SDK`。Qt 完整容量测试另开 `PLUGIN_RUNTIME_MK_CAPACITY`，安装树消费者要求 `PLUGIN_RUNTIME_TEST_PLUGIN_ASSETS` 指向已装配目录。分别使用 `-R '^mk_a[.]qt_capacity$'` 与 `-R '^sdk[.]installed_qt_consumer$'` 独立核查，普通 PR 冒烟无法覆盖。
- 在 [三角色联调](independent-host.md#验收入口)前，将上表 Runtime-Logs、Workspace-Extensions、Desktop-Ela 三个 SHA 分别写入 `runtime-logs`、`workspace-extensions` 和 `desktop`。用 `tools/test-platform-sources.ps1` 生成证据，保留原 `sources.json`、`packages/` 和 `platform.xml`。下列命令在同机适用，`$run` 指向本次证据目录。

```powershell
. ./tools/platform-release-verification.ps1
$required = @($platformReleaseRequiredTests) + 'sdk.installed_qt_consumer'
$pattern = '^(' + (($required | ForEach-Object { [regex]::Escape($_) }) -join '|') + ')$'
python tools/runtime_baseline.py --preset ela-msvc-release -R $pattern `
  --require host.live_update --require platform.desktop_lifecycle --require sdk.installed_qt_consumer `
  --sources "$run/sources.json" --junit "$run/platform.xml" --output "$run/baseline.json"
```

采集工具复算三个归档摘要，核对角色集合、工作台契约、提交格式和平台提交。复核人再将各仓提交与本次选定输入比对。四仓联调、发行验收和[同一进程连续运行 24 小时](mk-implementation.md#210-发布后补验)须分别留证。2.1.0 的补验与新候选也必须分开。

## 契约 9 复验证据

将[合并 #131 后的回归](runtime-progress.md#合并-131-后的回归)与[早期实测](runtime-progress.md#可复核的构建)分开核对。首轮使用 Loom `e4106625`。指南修正后整轮复验另存。同名测试和重复轮次不得相加。所有常规组都要有实际用例、通过状态和原始清单，不能用空组、跳过或仅有汇总的记录补齐本轮验收。

| 作业 | 归档与复核方法 |
| --- | --- |
| [Core、独立安装及内存](https://github.com/03PIE-Eve/Loom/actions/runs/50258902885) | `core-gcc` 和 `core-msvc` 逐组核对 JSON 中提交、机器、编译器、用例名和同组 XML 摘要。`lifecycle-replay` 对照 MSVC 的 `lifecycle/`。`core-memory-reports` 按同批 511 项名单、`retained.json` 和 JUnit 重算 46 例故障保留与 303 行资源读数。 |
| [安装 SDK](https://github.com/03PIE-Eve/Loom/actions/runs/50258902936) | 取 `sdk-checks.xml`，逐名比对工作流要求的 72 项。推送批次 SDK ZIP 摘要为 `7665a84fe82e9dab5810a0cdd9befb700b12588efd2caa2313256e875e617d5e`。 |
| [首次完整联装](https://github.com/03PIE-Eve/Loom/actions/runs/50259081572) | 单独构建的 SDK ZIP 摘要为 `0ba2196a95d6aebcaea94f9d0516dcf87ff41ca1ad536bfe3ddb1f27240ec317`。保留平台 26/27 的原始 XML 和制品。外部 Qt 消费者在处理指南链接时失败，后续步骤未执行。 |
| [指南修正后重新构建](https://github.com/03PIE-Eve/Loom/actions/runs/50264979004) | `e48a16f7` 的 SDK ZIP 摘要为 `2b9581e3d72ba2aec08e87aef28434c362ca241a91ad077f25f443b34e3469c6`。取同批 `sdk-checks`、`source-integration-evidence` 和 SDK，核对恢复明细、容量、三个归档与五份 [JUnit](runtime-integration.md#从同一工作流复核)。与首次完整联装的 SDK 比对，除 DLL 和静态或导入库外，仅指南内容有变化。 |
| [性能](https://github.com/03PIE-Eve/Loom/actions/runs/50259045052) | `release-measurements` 保存原始 CSV、机器和程序身份。[契约 9 主线比较](runtime-performance.md#契约-9-主线比较)列出复算结果、开关增量和采样局限。 |

Core 的两个运行器各有 4 个逻辑 CPU，GCC 使用 Linux x86-64、GCC 13.3.0，MSVC 使用 Windows Server 2022 x64。SDK 另用 Windows Server 2022 x64、Qt 5.15.2 和 MSVC 19.44.35222.0。使用每个作业自己的镜像和工具链记录，SDK 作业未单独采集 CPU 型号和内存容量。

历史 `6b358006` 的两端各 483 项在本次各 511 项清单中全部保留，新增 28 项。旧内存组的 46 个预期非零用例名称相同，保留量按各自版本的预算判断。旧普通 Core、SDK 和容量只保留逐项日志与汇总，旧角色摘要来自当时的 `sources.json`。不把新构建的 XML、归档或机器信息填入历史批次。
