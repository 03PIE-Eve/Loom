# 测试与本地验收

| 验证范围 | 运行方式 |
| --- | --- |
| 可移植 Core、配置和模块数据契约 | `ctest --preset core-gcc-debug` |
| [Linux 内存报告、实例准入与万轮启停](p1-memory.md) | 配置并构建 `core-gcc-sanitize`，再运行 `python3 tools/check_core_memory.py` |
| [PluginRuntime 1.0 的 M0 至 M2](runtime-progress.md) | [基线采集](runtime-baseline.md)、[独立工程](runtime-fixture.md)、[所有权与监听](runtime-ownership.md)、[计时器](runtime-timers.md)、[事件与日志](runtime-diagnostics.md#复验)、[动态依赖](runtime-dependencies.md)、[原位配置与保存冲突](runtime-configuration.md#复验) |
| [M2-07 至 M2-09](runtime-experiments.md#复验入口) | 用两项 SDK 示例检查就绪和策略。在 Core 核对父子快照，在 Windows 用 `mk_a.dynamic` 复验完整替换和冷重开 |
| [空闲换版与独立订阅](materials-hot-update.md) | `ctest --preset core-gcc-debug -R '^host\.subscription$' --no-tests=error`。用 [独立插件的 Windows 测试](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/pull/7) 核对真实映射、消费者、审批与跨进程结果。平台构建不依赖该插件 |
| [M3-01 与 M3-02](runtime-reliability.md) | `core.lifecycle_model` 运行固定反例。`python3 tools/check_lifecycle_model.py build/core-gcc-debug/tests/plugin_runtime_lifecycle_model_tests --output build/replay-pr` 跑短档。夜间或候选追加 `--profile candidate` 并更换输出目录。另见[故障重复验证](runtime-reliability.md#重复验证)。 |
| [M3-03 性能](runtime-performance.md)和 [M3-04 资源](p1-memory.md#m3-04-资源曲线与逐例复核) | 手动执行 Source verification 并选择 `compare-performance`，固定 CPU 校准后才计时。普通作业跑 `memory.update`、`memory.inject`、`memory.stop` 和故障保留对账。 |
| [M3-05 独立安装](runtime-installation.md)和 [M3-06 联装](runtime-integration.md) | 手动作业 Workbench SDK artifact，传入三个角色的 `plugin-commits`。核对 SDK、Native C、Qt 宿主、工作区回执和完整容量。LLM 项另行安排。 |
| [M3-07 长稳](runtime-soak.md)和 [M3-08 恢复](runtime-recovery.md) | 四仓作业执行三轮短测，可选 `source-upgrade` 另测私有安装器。正式长稳需独立 Windows 设备。恢复验收需保存两份 recovery.json。 |
| [M3-09 支持矩阵与暂缓条件](runtime-release-review.md) | 运行 `python3 -m unittest discover -s tests/release`。下载同轮归档后用 `tools/runtime_release.py` 核对元数据、公开头与待补项。 |
| Windows x64 Core 和 Native 模块 | `ctest --preset core-msvc-debug` |
| Qt 平台集成、模块加载和运行日志接口 | `ctest --preset ela-msvc-release` |
| [MK 插件动态生命周期验证](mk-a-report.md) | `ctest --preset ela-msvc-release -L "^mk_a$"`。完整容量边界另在配置时启用 `PLUGIN_RUNTIME_MK_CAPACITY=ON` |
| 安装树 SDK、插件编译和离线诊断 | 配置桌面预设时启用 `PLUGIN_RUNTIME_INSTALL_SDK=ON`，构建后运行下文的 SDK 工作流用例 |
| 真实桌面装配和跨仓消费者 | 另设 `PLUGIN_RUNTIME_TEST_PLUGIN_ASSETS` 为已装配运行目录，构建后运行 `ctest --preset ela-msvc-release -L 'sdk\|integration'` |

先用同一预设配置并构建，Qt 用例需要匹配的 Qt DLL。源码 CI 验证 Linux GCC 和 Windows MSVC Core。源码工作流另在无 Qt 的共享 Core Release 安装树编译并运行夹具和服务组合示例。[Workbench SDK 工作流](../.github/workflows/sdk-artifact.yml) 逐名核验必测清单。以下命令用于局部复查。 [工具链和命令](development.md)

```powershell
ctest --preset ela-msvc-release -R '^(sdk\.(manifest_identity|workbench_prefix)|platform\.(offline_inspection|update_handoff|release_verification_report))$'
```

`platform.offline_inspection` 检查工作区输入和文件保全，`platform.offline_inspection_staged` 复验安装基线中的三个包。`platform.update_handoff` 检查更新回执。`PLUGIN_RUNTIME_TEST_PLUGIN_ASSETS` 指向完整运行树。先安装 `PluginRuntimeRuntime` 组件，再用 `StageDefaultPlugins.cmake` 在同目录装配插件包。用 `ctest --preset ela-msvc-release -N -L 'sdk|integration'` 确认可选用例已注册，再运行完整装配验证。

- `platform.staged_bundles` 用预编译默认插件和平台运行库启动空工作区。桌面从自己的模块加载控件和资源。配置、输出及通知归档用独立进程验证关闭后的重新读取。
- `platform.workspace_recovery` 用坏工作区验证保留原文件、桌面偏好和待试用包，再用修复后的工作区复验装配及确认。
- `platform.bundled_trial_startup` 验证桌面包从更新覆盖目录装载，确认后在独立进程中重开并核对模块路径与摘要。
- 设置 `PLUGIN_RUNTIME_TEST_PLUGIN_ASSETS` 后，给桌面预设添加 `-DPLUGIN_RUNTIME_TEST_BUNDLED_LOGS_UPDATE=<新版日志.pluginpkg>` 可启用 `platform.bundled_versioned_logs_trial`。使用运行日志仓独立构建的更高版本包，Workbench 版本和装配契约须匹配。测试核对试用和下次启动实际加载的 DLL、版本及摘要。
- `ctest --preset ela-msvc-release -L logging` 验证 Native 日志接口及装配后的归档行为。日志插件的保留与查询测试在它自己的仓库运行。
- `p5.load_policy_unauthorized` 与 `p5.load_policy_wrong_hash` 用实际 Native 夹具验证批准缺失和散列不匹配。
- `sdk.installed_qt_consumer` 从安装树复制并构建插件模板，通过默认桌面和独立桌面验证装载、关闭、重开及安全回退。它需要 `PLUGIN_RUNTIME_TEST_PLUGIN_ASSETS`。
- 成品工作台和 SDK 消费者探针在独立 Windows 登录会话运行，保留本机文件访问权限并检查该会话没有凭据存储。隔离启动失败会报告 Windows 错误。归档用例原有的任务与子进程超时继续生效。 [工作台装配](architecture.md#工作台装配)
- Ela 控件、界面交互和主题的回归由桌面仓库运行。 [Ela 桌面测试](https://github.com/03PIE-Eve/Loom-Desktop-Ela/tree/main/tests)
- GitHub 请求、账号以及扩展安装和更新的回归入口由工作区扩展插件维护。 [工作区扩展仓库](https://github.com/03PIE-Eve/Loom-Workspace-Extensions)

正式候选目录较深，逐个传递运行库和业务包的绝对路径曾使 `host.live_update` 超过 Windows 隔离启动接口的 1,024 字符限制。隔离进程也不能依赖 CTest 的工作目录。CMake 按构建配置生成依赖清单，每行一个绝对路径。在线更新场景把文档、一至三版提供者、契约不匹配的二版提供者和增强包共六份制品加入同一清单。探针将它们复制到隔离安装目录，在同一工作区完成七类生命周期操作，再由第二个进程核对持久化选择。

`platform.desktop_lifecycle` 在同一个子进程中连续运行 100 轮。原有的 45 秒上限曾在第 90 轮后终止仍有进展的进程。仅延长 CTest 的总等待时间无法解决这个问题。现在由测试目标定义整组运行时限，CTest 另留启动和回收时间。每次服务启停仍独立检查 8 秒超时，其他场景保留原时限。

正式 Windows 候选将成品组合的离线诊断、实际装配、工作区恢复、候选试用、已确认覆盖项恢复、覆盖状态和更新交接设为必测，并用同一份安装器分别执行全新安装与托管升级。首发的升级项使用同一发行的独立演练制品，后续版本使用上一正式版。报告绑定实际交付的安装器摘要。`platform.release_verification_report` 在本地测试和 SDK 工作流中校验通过及拒绝条件。 [正式候选验收](windows-installer.md#正式候选验收)

本地体验使用空工作区启动平台，检查概览、设置、输出、问题和通知。正常关闭并用同一工作区重开，在「输出」切换历史运行，或用独立工具读取归档。 [启动方式](development.md) · [运行日志接入](runtime-logging.md)

`host.live_update` 的契约负例复用已编译的二版提供者 DLL，仅将不兼容包的工作台契约号加一。两包都能解包且 DLL 摘要相同。正常包通过管理器预览，错误包须在预览阶段返回 `ConfigConflict`。核对一版实例仍可用、工厂激活序列不变、目标与已保存修订不变，并逐字节比较磁盘上的 `session.yaml`。随后正常安装二版。此项验证工作台包兼容检查，Native C ABI 和 C++ 工具链另行核对。
