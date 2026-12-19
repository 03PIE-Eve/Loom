# Loom 2.2.2 Windows 发行验收

2026-12-19 发布 [Loom 2.2.2](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.2)。开始页采用 [v83 绳结与流体](start-page-v83-rendering.md)。Qt 在支持的设备上使用离屏 OpenGL 绘制点阵，图形上下文不可用时切回 CPU。工作台契约保持 9，PluginRuntime SDK 保持 1.0.0。

[Windows x64 安装器](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.2/Loom-2.2.2-windows-x64-setup.exe) · [SHA-256](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.2/Loom-2.2.2-windows-x64-setup.exe.sha256) · [发行清单](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.2/platform-release.json) · [升级与回退](windows-installer.md#从-221-升级)

安装器没有 Authenticode 签名，请在安装前核对摘要。仍依赖契约 8 原生插件的用户请保留 [Loom 2.1.0](https://github.com/03PIE-Eve/Loom/releases/tag/v2.1.0)。

## 安装后手验

1. 先开启 Windows 的“动画效果”，清除手动指定的 `LOOM_START_RENDERER` 环境变量，重启工作台并确认 Ela 桌面为 2.2.2。关闭系统动画时，开始页按设计显示静帧。未安装 AI 套件也能观察空闲绳结。展开大窗口，检查点阵边缘、流畅度和主题切换。
2. 已有会话环境的用户请单独更新 [Loom AI UI 0.14.1](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.1)，重启并核对运行版本。输入多行文字，确认绳结随输入框上移。缺少会话状态提示时只显示空闲绳结。
3. 有可用的会话与审批流程时，再观察工作时展开、等待确认时减速、继续执行后恢复、任务结束时收拢。没有相应环境时将这些步骤记为待验。
4. 在可用的 100%、150%、200% 缩放之间移动窗口，检查位置、清晰度和最小化后恢复。记录显卡、驱动、分辨率、缩放与异常现象。硬件帧率和显存释放须按[测量要求](start-page-v83-rendering.md#流畅度与剩余验收)另行验证。

## 发行输入

[工作台与开发包提交 `677683ab`](https://github.com/03PIE-Eve/Loom/commit/677683ab0503688b7b89681aac8d6589b9d89ed8eca70757b7ae263f74e38273)来自 [#140](https://github.com/03PIE-Eve/Loom/pull/140)。[主线回归](https://github.com/03PIE-Eve/Loom/actions/runs/50500126761)中，Linux GCC、Windows MSVC 各通过 511/511，MSVC 安装树通过 1/1，20 个种子的跨平台轨迹一致。[Workbench SDK 2.2.2](runtime-release-review.md#正式-sdk-制品)通过 72/72 项检查。

三个预装角色均使用 Workbench SDK 2.2.0 构建。候选中的版本和摘要与公开发行包一致。

| 预装角色 | 正式版本 | 复核结果 |
| --- | --- | --- |
| Ela 桌面 | [2.2.2](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/tag/v2.2.2) | [独立构建](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50499471300)通过 205/205 |
| 运行日志 | [2.2.0](https://github.com/03PIE-Eve/Loom-Runtime-Logs/releases/tag/v2.2.0) | 沿用上一版正式包 |
| 工作区扩展管理器 | [2.2.0](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/releases/tag/v2.2.0) | 沿用上一版正式包 |

**会话插件单独分发。** [Loom AI UI 0.14.1](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.1) 的[离线测试](https://github.com/03PIE-Eve/Loom-AI-UI/actions/runs/50499865987)通过 19/19。`loom_ai_ui.pluginpkg` 的 SHA-256 为 `87e29268200c3a23854093d77ed71bc06302bb976f9e30d39b1dfbf0aba6474d`。已有 LLM 1.6.0、Session 0.14.0 可继续使用。详见[安装与重启](ai-plugin-installation.md)。

对五项通用服务、八个 AI 插件和可选能力桥做静态核验，14 个正式包和 4 条配套声明均通过。复核范围包括摘要、Qt 元数据、契约和版本区间，未加载这些插件的 DLL 或调用模型。

## Windows 普通账户验收

[正式候选作业 50501330011](https://github.com/03PIE-Eve/Loom/actions/runs/50501330011)通过 26/26 项必测。生命周期模型使用 100 个种子，每个种子重放两轮，每轮执行 1,000 步。两轮轨迹一致，模型结束时的保留数均为零。

| 场景 | 结果 | 核验内容 |
| --- | --- | --- |
| 全新安装 | 通过 | 核对三个角色的加载情况，保留配置卸载后可重装并重开工作区 |
| 托管升级 | 通过 | 从[正式 2.2.1](workbench-2.2.1-release.md)升级，核对备份、配置和草稿 |
| 损坏修复 | 通过 | 新装和升级两组均拒绝损坏的桌面包，使用同一安装器修复 |
| 回退 | 通过 | 阻止直接降级，恢复 2.2.1 宿主、原角色和数据备份后重开工作区，核对加载模块 |

新装 6 步，升级 9 步。复核了 JUnit、生命周期轨迹、角色锁、两组恢复记录和进程模块。通过[发布器离线校验](windows-installer.md#正式候选验收)后，由[草稿上传作业](https://github.com/03PIE-Eve/Loom/actions/runs/50502296544)传递原候选附件。

## 制品与复核

安装器共 14,637,630 字节。公开下载的安装器、校验文件与发行清单的摘要均与受测候选一致。下表另列三个预装角色包，供核对安装器的构建输入。

| 文件 | SHA-256 |
| --- | --- |
| `Loom-2.2.2-windows-x64-setup.exe` | `58e8b7d32a565019632c6b443775bc0c95a98fe74f382ef5f0c57c86b38a3d63` |
| `Loom-2.2.2-windows-x64-setup.exe.sha256` | `fa41e5cc38c8bf5c6baf73c297d296e33e9e6790baeceb556f859fbaadc56be8` |
| `platform-release.json` | `b9e05764d26de878c4442a27b40f684b41f438482b8913ad5fe19ef86c33e4e5` |
| `plugin_runtime_desktop_logs.pluginpkg` | `4783c63317841f644ed06dd151b8ee5920f58e65f539cadda0a5b456791d13bb` |
| `plugin_runtime_workspace_extensions.pluginpkg` | `087b49abf169deb353d5299f435b93ad8e8bfde7dc63fb3501b840d9b24a1098` |
| `plugin_runtime_desktop.pluginpkg` | `84241929b64b9be48e5d8c8a1352535332ed47c0adad53dcdf3c12d7215d258d` |

## 验收边界

- Linux 画面对照、软件渲染和 Windows 离屏回归均有[独立记录](start-page-v83-rendering.md)。Windows 实机画面、硬件重绘频率、跨屏和显存释放待手动验收。
- [通用服务](platform-0.2-release.md)、[AI 插件及能力桥](ai-2.2-release.md)按需另装。上述安装器测试仅覆盖三个预装角色。长稳和真实 LLM 测试继续暂缓，PluginRuntime 必做断言保持 47/54，M3-09 仍为 `hold`。[后续补测](runtime-release-review.md#发布后补测与复核)
