# Loom 2.2.1 Windows 发行验收

2026-12-19 正式发布 [Loom 2.2.1](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.1)。本版修复反复重挂桌面时的重复初始化、字体注册和多处 Qt 资源未释放问题。工作台契约保持 9，PluginRuntime SDK 保持 1.0.0，Native C ABI 保持 1.0。

[Windows x64 安装器](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.1/Loom-2.2.1-windows-x64-setup.exe) · [SHA-256](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.1/Loom-2.2.1-windows-x64-setup.exe.sha256) · [发行清单](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.1/platform-release.json) · [备份、升级与回退](windows-installer.md#从-220-升级)

安装器没有 Authenticode 签名，请在安装前核对摘要。仍依赖契约 8 原生插件的用户请保留 [Loom 2.1.0](https://github.com/03PIE-Eve/Loom/releases/tag/v2.1.0)。

## 发行输入

[工作台与开发包提交 `05c19865`](https://github.com/03PIE-Eve/Loom/commit/05c198659d80c2ad332e4cd9c0b9c6ceb7f29be9e4ce8bb047c08fed40966f68)来自 [#138](https://github.com/03PIE-Eve/Loom/pull/138)。[主线回归](https://github.com/03PIE-Eve/Loom/actions/runs/50480923330)中，Linux GCC 与 Windows MSVC 各通过 511/511，MSVC 安装树通过 1/1，20 个种子的跨平台轨迹一致。[Workbench SDK 2.2.1](runtime-release-review.md#正式-sdk-制品)通过 72/72 项检查。

三个预装角色均使用 Workbench SDK 2.2.0 构建。从公开发行页下载包和清单后复算的发布锁与候选一致。

| 预装角色 | 正式版本 | 本轮处理 |
| --- | --- | --- |
| Ela 桌面 | [2.2.1](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/tag/v2.2.1) | [独立构建](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50479838564)通过 199/199，公开插件包与清单均与受测原件一致 |
| 运行日志 | [2.2.0](https://github.com/03PIE-Eve/Loom-Runtime-Logs/releases/tag/v2.2.0) | 沿用[上一版](workbench-2.2-release.md)不可变发行包 |
| 工作区扩展管理器 | [2.2.0](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/releases/tag/v2.2.0) | 沿用上一版不可变发行包 |

## Windows 普通账户验收

[正式候选作业 50482105037](https://github.com/03PIE-Eve/Loom/actions/runs/50482105037)通过 26/26 项必测，无跳过。生命周期模型的 100 个种子各执行 1,000 步，分别在两个进程重放，逐步比对结果。每组两次的轨迹摘要一致，结束时模型记录的保留数均为零。

| 场景 | 结果 | 核验内容 |
| --- | --- | --- |
| 全新安装 | 通过 | 默认目录安装，核对实际加载的三个角色。保留配置卸载后可重装并重开工作区。另验取消和删除配置，用户导出保留。 |
| 托管升级 | 通过 | 在中文自选目录从正式 2.2.0 升级。核验备份、启停声明、配置和草稿。 |
| 损坏修复 | 通过 | 新装和升级两组均识别并拒绝损坏的桌面包。用同一安装器修复，重新核对实际加载的 DLL。 |
| 回退 | 通过 | 2.2.0 检查器只读拒绝未知格式后，恢复旧宿主、三个原角色、工作区和用户目录备份，重开并核对加载模块，最终卸载。 |

新装 6 步，升级 9 步。下载两份 Actions 归档后，复核 JUnit、生命周期轨迹、两份恢复记录、角色锁和进程模块。完整目录摘要由 Windows 作业现场校验。旧版检查器只读拒绝未知格式，回退时仍需恢复配套备份。

## 制品与复核

升级基线为[正式 2.2.0 安装器](workbench-2.2-release.md#制品与复核)。本版安装器共 14,584,833 字节。通过[发布器离线校验](windows-installer.md#正式候选验收)后，由[草稿上传作业](https://github.com/03PIE-Eve/Loom/actions/runs/50483017581)传递原候选附件。已核实标签、不可变状态及最新正式版本标记，公开下载的三份附件与候选逐字节一致。

| 文件 | SHA-256 |
| --- | --- |
| `Loom-2.2.1-windows-x64-setup.exe` | `7819c70792d0c07942d35484df641bc53106e9710801fd3e86e579f9722f64c9` |
| `Loom-2.2.1-windows-x64-setup.exe.sha256` | `22c098e6c68a2628c6143716f3bf1e7b48f9a2e404ef2722d6478c7b61aafac8` |
| `platform-release.json` | `ec356defad9de91961e8fbd295e89a03a598c8d4ef42abff2f529842f628cce0` |
| `plugin_runtime_desktop_logs.pluginpkg` | `4783c63317841f644ed06dd151b8ee5920f58e65f539cadda0a5b456791d13bb` |
| `plugin_runtime_workspace_extensions.pluginpkg` | `087b49abf169deb353d5299f435b93ad8e8bfde7dc63fb3501b840d9b24a1098` |
| `plugin_runtime_desktop.pluginpkg` | `5632d2f6db78b6c16e401def06adbed21d93edac87750886a8099fdb84aa12de` |

## 验收边界

- [五项通用服务](platform-0.2-release.md)、[八个 AI 插件及能力桥](ai-2.2-release.md)单独分发。14 份原包均通过摘要、契约、ABI 和 Qt 工具链静态核验，另核对四条配套关系。本轮未在 2.2.1 上实际联装这些可选包。
- [合并 #136 后的私有演练](runtime-progress.md#合并-136-后的回归)与本次正式候选分别留证。未启动五小时强化、正式长稳或 LLM 测试。短测不能证明长期内存增长已经消除。必做断言仍为 47/54，M3-09 仍为 `hold`。[后续补测](runtime-release-review.md#发布后补测与复核)
