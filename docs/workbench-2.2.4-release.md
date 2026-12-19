# Loom 2.2.4 Windows 发行验收

2026-12-19 发布 [Loom 2.2.4](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.4)。[v83 概览与会话](start-page-v83-conversation.md)由 [Ela 桌面 #18](https://github.com/03PIE-Eve/Loom-Desktop-Ela/pull/18)、[#19](https://github.com/03PIE-Eve/Loom-Desktop-Ela/pull/19) 和 [AI UI #16](https://github.com/03PIE-Eve/Loom-AI-UI/pull/16) 配合实现。2.2.4 同时修复了 Windows 重启后的扩展加载、失效引用移除和首次打开会话时的配色问题。Qt 在支持的设备上使用离屏 OpenGL 绘制点阵，图形上下文不可用时切回 CPU。工作台契约保持 9，PluginRuntime SDK 保持 1.0.0。

[Windows x64 安装器](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.4/Loom-2.2.4-windows-x64-setup.exe) · [SHA-256](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.4/Loom-2.2.4-windows-x64-setup.exe.sha256) · [发行清单](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.4/platform-release.json) · [升级与回退](windows-installer.md#从-222-升级)

安装器没有 Authenticode 签名，请在安装前核对摘要。仍依赖契约 8 原生插件的用户请保留 [Loom 2.1.0](https://github.com/03PIE-Eve/Loom/releases/tag/v2.1.0)。

## 安装后手验

1. **先核对版本。** 保存工作，从托盘退出 Loom，备份工作区、用户配置、插件数据和旧安装包。安装后确认工作台与 Ela 桌面均为 2.2.4。开启 Windows 动画效果和透明效果，若手动设置过 `LOOM_START_RENDERER`，先恢复默认设置。
2. **核对会话入口。** 工作台安装器只包含三个默认角色。已有 AI 套件时，先检查当前版本。若 UI 版本较旧，另行导入 [AI UI 0.14.3 插件包](https://github.com/03PIE-Eve/Loom-AI-UI/releases/download/v0.14.3/loom_ai_ui.pluginpkg) 并重启。首次安装请按[配套表](ai-plugin-installation.md#22-系列安装依赖)核对依赖。没有会话视图时保留扩展管理，不应出现无效的会话手柄。
3. **对照[概览原型](https://loom-overview-motion.lemonyjade6.chatgpt.site/)。** 无需让两个窗口尺寸相同。观察空闲绳结的两股流动轨迹、整体比例和点阵清晰度。点击、拖动手柄或在概览按 Esc，检查收放过程中绳结连续、输入框由模糊渐显到清晰。用 Shift+Enter 输入多行草稿，反向收放后检查文字和焦点。
4. **缩放与切换材质。** 展开会话侧栏和文件区，调整宽度，检查窄窗让出阅读空间且控件不重叠。切换深浅主题、壁纸与系统透明效果，检查圆角边缘和磨砂层。禁用透明效果后应使用实色，关闭动画后应显示静帧。模型面板里的强度只调节背景色散。
5. **检查显示设备。** 最小化再恢复，在可用的 100%、150%、200% 缩放屏幕间移动窗口，记录显卡、驱动、分辨率、缩放和异常现象。[硬件帧率与显存](start-page-v83-rendering.md#流畅度与剩余验收)单独记录。
6. **关注两处状态标记。** 对照[生长](https://loom-knot-growth.lemonyjade6.chatgpt.site/)和[安装](https://loom-knot-growth.lemonyjade6.chatgpt.site/install.html)原型。处理时查看会话底栏右侧，工作台有更新下载时查看标题栏左上角。没有相应事件时可用[离线复验](start-page-v83-conversation.md#双绳标记与重绘间隔)检查。无需专门降级或启动新任务。
7. **重启并复核扩展。** 原工作区若已有 AI UI 和 Session，先验证两者均可加载。仅在需要清理且已备份的工作区，按[失效引用处理](extensions.md#移除失效引用)操作，重启检查结果。

手验可使用已有的本地会话记录，无需发送新请求。工作时展开、等待确认时保持展开并减速、结束后收拢的状态切换已用离线替身检查。真实模型与审批联调继续暂缓。[完整交互清单](start-page-v83-conversation.md#联装和交互复核)

## 发行输入

[工作台与开发包提交 `548036c1`](https://github.com/03PIE-Eve/Loom/commit/548036c14a61614e2fa945d5b69d4751f7e848d6dcc9ae9c10e6f349e8118197)包含 [#142](https://github.com/03PIE-Eve/Loom/pull/142) 和 [#143](https://github.com/03PIE-Eve/Loom/pull/143)。Workbench SDK 与 Ela 桌面曾单独发布 2.2.3。该版工作台安装器止于候选，升级基线仍为 2.2.2。[主线回归](https://github.com/03PIE-Eve/Loom/actions/runs/50525528000)中，Linux GCC、Windows MSVC 各通过 511/511，MSVC 安装树通过 1/1，20 个种子的跨平台轨迹一致。[Workbench SDK 2.2.4](runtime-release-review.md#正式-sdk-制品)通过 72/72 项检查。

三个预装角色均使用 Workbench SDK 2.2.0 构建。候选中的版本和摘要与公开发行包一致。

| 预装角色 | 正式版本 | 复核结果 |
| --- | --- | --- |
| Ela 桌面 | [2.2.4](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/tag/v2.2.4) | [独立构建](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50527249056)通过 221/221 |
| 运行日志 | [2.2.0](https://github.com/03PIE-Eve/Loom-Runtime-Logs/releases/tag/v2.2.0) | 沿用上一版正式包 |
| 工作区扩展管理器 | [2.2.0](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/releases/tag/v2.2.0) | 沿用上一版正式包 |

**会话插件单独分发。** 建议使用 [Loom AI UI 0.14.3](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.3)。本次仅更新可选 UI 插件，[主线离线测试](https://github.com/03PIE-Eve/Loom-AI-UI/actions/runs/50536529210)通过 20/20。包的 SHA-256 为 `752d68b3a23aa6b492ec0d3919cd89f8bb5459c414713b4e3a9ac009eac1bbb1`。[首次打开与升级对照](start-page-v83-conversation.md#首次打开会话和审批)

**工作台发布时的对照版本。** [Loom AI UI 0.14.2](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.2) 的[离线测试](https://github.com/03PIE-Eve/Loom-AI-UI/actions/runs/50518138886)通过 20/20。`loom_ai_ui.pluginpkg` 的 SHA-256 为 `4c832af9e1d107742c953659659f07ad727f4a3aa89288955bb036604b931e36`。已有 LLM 1.6.0、Session 0.14.0 可继续使用。详见[安装与重启](ai-plugin-installation.md)。

对五项通用服务、八个 AI 插件和可选能力桥做静态核验，14 个正式包和 4 条配套声明均通过。复核范围包括摘要、Qt 元数据、契约和版本区间。另在[独立的 Windows 测试](development.md#工作区扩展的冷启动复验)中装载了四个 AI 包，未调用模型。

## 主线 Qt 联装

Linux Qt 5.15.2 从合并后的源码重建，100% 与 150% 缩放各通过 20/20。用本地会话替身检查 9 组组合，共完成 27 次挂卸、81 次窗口宽度设置。每轮都复核抽屉、草稿、工作、等待确认和收拢，未发出实际请求或审批决定。

| 配套 | 渲染和缩放 | 结果 |
| --- | --- | --- |
| Ela 2.2.4 与 UI 0.14.2 | 100% CPU、150% 软件 OpenGL，各测开关动画两种设置，另测 200% 软件 OpenGL 静帧 | 5 组通过，含宿主窗口的透明度切换、磨砂撤销与恢复 |
| 只更新桌面，UI 保留 0.14.1 | 100% CPU、150% 软件 OpenGL，减少动效 | 2 组通过 |
| 只更新 UI，桌面保留 2.2.2 | 100% CPU、150% 软件 OpenGL，减少动效 | 2 组通过 |

## Windows 普通账户验收

[正式候选作业 50528292329](https://github.com/03PIE-Eve/Loom/actions/runs/50528292329)通过 26/26 项必测。生命周期模型使用 100 个种子，每个种子重放两轮，每轮执行 1,000 步。Windows 两轮轨迹一致，模型结束时的保留数均为零。Linux GCC 使用同一提交复跑了相同的 100 组输入，统一换行后全部轨迹与 Windows 相同。

| 场景 | 结果 | 核验内容 |
| --- | --- | --- |
| 全新安装 | 通过 | 核对三个角色的加载情况，保留配置卸载后可重装并重开工作区 |
| 托管升级 | 通过 | 从[正式 2.2.2](workbench-2.2.2-release.md)升级，核对备份、配置和草稿 |
| 损坏修复 | 通过 | 新装和升级两组均拒绝损坏的桌面包，使用同一安装器修复 |
| 回退 | 通过 | 阻止直接降级，恢复 2.2.2 宿主、原角色和数据备份后重开工作区，核对加载模块 |

新装 6 步，升级 9 步。复核了 JUnit、生命周期轨迹、角色锁、两组恢复记录和进程模块。通过[发布器离线校验](windows-installer.md#正式候选验收)后，由[草稿上传作业](https://github.com/03PIE-Eve/Loom/actions/runs/50529172676)传递原候选附件。

## 制品与复核

安装器共 14,683,929 字节。公开下载的安装器、校验文件与发行清单的摘要均与受测候选一致。下表另列三个预装角色包，供核对安装器的构建输入。

| 文件 | SHA-256 |
| --- | --- |
| `Loom-2.2.4-windows-x64-setup.exe` | `7036b988f30f29f00376c3ef4b37d53c0e0077d3ba0f81a875dfb4e581fc9d0b` |
| `Loom-2.2.4-windows-x64-setup.exe.sha256` | `e50763ee0e981609918474f126fe34fbff134f197ba8941d9224973d0a78ee79` |
| `platform-release.json` | `5f62c9c976ba64bb28e4ff55538f05c708543fe6f681a6f6c95ab514fd60254d` |
| `plugin_runtime_desktop_logs.pluginpkg` | `4783c63317841f644ed06dd151b8ee5920f58e65f539cadda0a5b456791d13bb` |
| `plugin_runtime_workspace_extensions.pluginpkg` | `087b49abf169deb353d5299f435b93ad8e8bfde7dc63fb3501b840d9b24a1098` |
| `plugin_runtime_desktop.pluginpkg` | `3c309ed656bdf873a94a232f90141675f1ad7330f22d5a3d3d2d147ce3b10ea4` |

## 验收边界

- Linux 画面对照、软件渲染和 Windows 离屏回归均有[独立记录](start-page-v83-conversation.md#复验记录)。Windows 实机画面、硬件重绘频率、跨屏和显存释放待手动验收。
- [通用服务](platform-0.2-release.md)、[AI 插件及能力桥](ai-2.2-release.md)按需另装。上述安装器测试仅覆盖三个预装角色。长稳和真实 LLM 测试继续暂缓，PluginRuntime 必做断言保持 47/54，M3-09 仍为 `hold`。[后续补测](runtime-release-review.md#发布后补测与复核)
