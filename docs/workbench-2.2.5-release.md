# Loom 2.2.5 与 Materials 0.6.0 发行验收

2026-12-20 · Windows x64 · 工作台契约 9 · PluginRuntime SDK 1.0.0 · [路线图](roadmap.md)

[安装工作台](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.5/Loom-2.2.5-windows-x64-setup.exe) · [核对 SHA-256](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.5/Loom-2.2.5-windows-x64-setup.exe.sha256) · [下载 Materials](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/download/v0.6.0/loom_ai_tool_materials.pluginpkg) · [开发用 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.5) · [升级与回退](windows-installer.md#从-224-升级)

本版允许已加载的资料工具在空闲时切换到后续兼容版本。安装器包含工作台和三个默认角色，Materials 是可选插件。**已加载 0.5.0 时，第一次升级到 0.6.0 仍要重开工作台。** 目前只有 0.6.0 正式声明此能力，未发布 0.6.1 或 0.6.2。其他插件和组合中的成员按[各自条件](plugin-management.md)判断。

## 安装后手验

1. 备份工作区、用户配置和扩展数据，在托盘退出 Loom。安装器未做 Authenticode 签名。核对散列后在原目录安装，检查 2.2.5、Ela 2.2.7 和两个 2.2.0 角色。
2. 在扩展管理器单独更新资料工具，也可导入 `loom_ai_tool_materials.pluginpkg`。确认来源为 `03PIE-Eve/Loom-AI-Tool-Materials`，模块为 `org.loom.ai.tool.materials`。核对安装和运行版本，管理器 2.2.0 可能在确认后才提示需要重启。
3. 若运行中的 0.5.0 仍驻留，关闭窗口后还要从托盘退出。重开原工作区，确认资料工具实例未重复、运行版本为 0.6.0，原有设置和其他插件仍在。无需启动模型。
4. 后续有兼容新版时，让当前读取完成，单独审阅更新。生效后确认进程未换、已安装和在用版本一致，重新取得工具说明并授权。失败时先看工作台日志及恢复结果，再决定是否重试。不要用同包重装判断热更新是否成功。

## 管理器已知问题

管理器 2.2.0 在直接更新时能正确读回待重启状态。若保留工作区引用卸载，再于同一进程装入另一版本，可能同时提示缺包和待重启。[补充用例](https://github.com/03PIE-Eve/Loom/actions/runs/50629272643)在 UI 0.14.2、0.14.3 上复现，第二阶段失败。这与 2.2.4 的记录一致。

优先使用直接更新。若遇到上述状态，先从托盘退出并重开。[重开诊断](https://github.com/03PIE-Eve/Loom/actions/runs/50630801468)中实际运行版本恢复到 0.14.3，缺包及待重启标记均清除。若仍提示缺包，先查文件和日志。管理器 [#10](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/pull/10) 的[单变量对照](plugin-management-validation.md#225-发行复核)通过 9/9，修复版另行跟踪。

## 主线与交付

[宿主 #147](https://github.com/03PIE-Eve/Loom/pull/147) 先合并，随后合并 [Materials #7](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/pull/7)。首轮主线通过 [Core](https://github.com/03PIE-Eve/Loom/actions/runs/50626299884)、[SDK](https://github.com/03PIE-Eve/Loom/actions/runs/50626299857) 与[插件 Windows 测试](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/actions/runs/50626814308)。后续用 [#148](https://github.com/03PIE-Eve/Loom/pull/148) 准备工作台版本，用 [#8](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/pull/8) 将插件验收固定到发行宿主。正式附件仅取自以下两份主线源码。

| 仓库和发行提交 | 验收内容 |
| --- | --- |
| [Loom `ac8dfd47`](https://github.com/03PIE-Eve/Loom/commit/ac8dfd4738cbf77a93f6891c4bdae167f584cf8d4e9c9821359bce836ba45a74) | [源代码回归](https://github.com/03PIE-Eve/Loom/actions/runs/50628062550)，GCC 和 MSVC 各通过 512/512。Linux 内存检查 466 项正常退出，46 项符合原有故障保留基线。20 组跨平台生命周期轨迹一致 |
| 同一提交 | [主线 SDK](https://github.com/03PIE-Eve/Loom/actions/runs/50628062479) 与 [SDK 发行构建](https://github.com/03PIE-Eve/Loom/actions/runs/50628084039)各通过 72/72。75 个公开头文件与 2.2.0 一致。[SDK 交付记录](runtime-release-review.md#workbench-sdk-225) |
| 同一提交 | [三角色源码联装](https://github.com/03PIE-Eve/Loom/actions/runs/50628100282)中工作台 27 项、桌面 240 项、日志 11 项、管理器 7 项全部通过。另通过 Qt 容量检查、三组各 100 次异常路径验证与短时启动检查。私有安装演练的临时 2.2.6 只用于验证。[正式管理器的补充场景](https://github.com/03PIE-Eve/Loom/actions/runs/50629272643)存在既有误报，见[管理器已知问题](#管理器已知问题) |
| [Materials `6aa7c255`](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/commit/6aa7c2557097416cd2c994c446f765d6aabdffe3) | [发布构建及 Windows 联测](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/actions/runs/50628893437)离线测试 1/1，真实 DLL 两组共 6/6。直接读取和正式 Harness 0.18.0 都覆盖首次迁移、同进程换版、激活失败后恢复及重开 |

[热更新实测与摘要](materials-hot-update.md#正式版验收)记录两组进程和实例编号。以正式包 0.6.0 为起点，隔离的 0.6.1 接管后，旧服务引用和迟到审批失效。故意让 0.6.2 激活失败，工作台恢复 0.6.1 并重新绑定。资料所有者使用临时内存快照。没有运行真实模型或正式长稳，PluginRuntime 1.0 仍为 47/54。

## 安装与恢复

[工作台正式候选](https://github.com/03PIE-Eve/Loom/actions/runs/50629730871) 通过 26/26。Windows 与同提交的 Linux 各对 100 组生命周期输入运行两次，每次 1,000 步。逐组比对轨迹一致，意外保留为零。

| 普通 Windows 账户 | 结果 |
| --- | --- |
| 全新安装 | 6/6。打开工作区、拒绝损坏包、重装修复、卸载保留数据、重新安装后打开原工作区、最终卸载 |
| 从 [2.2.4](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.4) 升级 | 9/9。验证备份、升级保留数据、打开工作区、拒绝损坏包、修复、卸载保留数据、阻止不兼容数据直接降级、配套回退重开、最终卸载 |

核对两个独立归档中的恢复回执，复查会话与草稿摘要、三个预装包的身份和实际加载的 DLL。损坏修复后均回到下表版本。回退后的工作台、系统目录和角色 DLL 与 2.2.4 发行记录一致。

| 安装器内的角色 | 正式归档 SHA-256 |
| --- | --- |
| [运行日志 2.2.0](https://github.com/03PIE-Eve/Loom-Runtime-Logs/releases/tag/v2.2.0) | `4783c63317841f644ed06dd151b8ee5920f58e65f539cadda0a5b456791d13bb` |
| [工作区扩展管理器 2.2.0](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/releases/tag/v2.2.0) | `087b49abf169deb353d5299f435b93ad8e8bfde7dc63fb3501b840d9b24a1098` |
| [Ela 桌面 2.2.7](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/tag/v2.2.7) | `2e771135e2eed40cde9d831eb3be081b7fd358ec7a63bd3b41a894ebdf1aef50` |

## 正式附件

[SDK](https://github.com/03PIE-Eve/Loom/actions/runs/50629024551)、[安装器](https://github.com/03PIE-Eve/Loom/actions/runs/50631359045) 与 [Materials](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/actions/runs/50632076782) 分别由官方工作流上传。逐项检查版本、提交、附件、摘要及正式发行的不可变标志，并通过公开链接回下载六个附件，与验收件逐字节比对一致。

| 下载 | 字节 | SHA-256 |
| --- | ---: | --- |
| [Loom-2.2.5-windows-x64-setup.exe](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.5/Loom-2.2.5-windows-x64-setup.exe) | 14,717,917 | `5c689b0c3dbf815637e727179b644ee3d3d60e37ffbf99cb72388f368cc868fb` |
| [Loom-2.2.5-windows-x64-setup.exe.sha256](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.5/Loom-2.2.5-windows-x64-setup.exe.sha256) | 100 | `1fe37b4a06c8b18f8c7d51461237e71d59477204590a74decaf91d9832743d6a` |
| [platform-release.json](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.5/platform-release.json) | 271 | `0ecb070dc29df9e506b76755655869dc38d3d56b19efda5f6d11b187740570c8` |
| [loom_ai_tool_materials.pluginpkg](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/download/v0.6.0/loom_ai_tool_materials.pluginpkg) | 24,270 | `b41b9ac03fadd9cb77ff1de7a1c1e4c53d54641358144a738ce4093d4ac65053` |
| [plugin-release.json](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/download/v0.6.0/plugin-release.json) | 323 | `6e586051fe4de65963cffa22ed973ddef5cfde81fa364c56f56752e7ad910ade` |
| [Workbench-SDK-2.2.5-windows-x64.zip](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.5/Workbench-SDK-2.2.5-windows-x64.zip) | 8,811,088 | `23d0d3e9e7bbfc6c6344cbe06d4a83890ca17ef896c53dd970a7fe1af281c419` |

用管理器 2.2.0 的发行查询与下载校验代码回放 GitHub 的公开响应。工作台 2.2.4 和 Materials 0.5.0 分别识别到对应新版，同版本不重复提示。该复核覆盖元数据、更新判定和下载内容，Windows 图形界面另按上面的步骤手验。

[14 个可选包的复核](plugin-management-validation.md#225-发行复核) · [2.2.4 历史验收](workbench-2.2.4-release.md) · [暂缓项](runtime-release-review.md#发布后补测与复核)
