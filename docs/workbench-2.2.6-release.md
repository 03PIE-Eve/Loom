# Loom 2.2.6 更新下载与安装验收

2026-12-20 · Windows x64 · 工作台契约 9 · PluginRuntime SDK 1.0.0 · [路线图](roadmap.md)

[下载完整安装器](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.6/Loom-2.2.6-windows-x64-setup.exe) · [SHA-256](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.6/Loom-2.2.6-windows-x64-setup.exe.sha256) · [发行页](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.6) · [安装与回退](windows-installer.md#从-225-升级)

本版包含[工作区扩展管理器 2.2.1](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/releases/tag/v2.2.1)、[Ela 桌面 2.2.8](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/tag/v2.2.8)和[运行日志 2.2.0](https://github.com/03PIE-Eve/Loom-Runtime-Logs/releases/tag/v2.2.0)。修复 Windows 更新在接近完成时可能遇到的下载超时，统一左上角静态 Logo 和进度动画的大小。无需单独安装 SDK 或三个角色。

## 安装后手验

1. 旧版如反复提示 `Could not connect to GitHub. (12002)`，先在 **帮助 → 关于 Loom** 确认当前版本。保留旧安装器和扩展包，备份工作区、用户配置与插件数据。下载完整安装器。本版没有 Authenticode 签名，请[核对 SHA-256](windows-installer.md)。
2. 从系统托盘退出 Loom，安装到原目录。无需先卸载。重开原工作区，检查版本 2.2.6、三个预装角色、会话、草稿和插件状态。
3. 手动运行安装器不会触发标题栏动画。下次出现工作台更新时，在 **同一缩放和主题** 下比较点击前的 Logo、等待下载的描边和填充中的绳结。三者应同宽、同高且中心不跳动，背景跟随窗口。若在确认对话框选择取消，应保留原 Logo。
4. 如遇下载超时，重试时进度会从零开始。校验通过前，下载进度最多显示 99%。小图标此时可能看起来已经填满。进度达到 100% 时，工作台准备启动安装器。安装完成后请重新打开工作台核对版本。

## 下载末段为什么会报超时

`12002` 是 Windows 的请求超时错误。绳结看起来接近填满时，文件可能还差几个字节，也可能已经收齐但读取操作仍在等待。仅凭截图无法确定用户网络当时处于哪一种情况。

- **Windows 复现。** 使用真实 WinHTTP 连接本机测试服务器，第一次发送 65,537 字节中的 65,536 字节后暂停，确认收到 12002，且目标文件还未写入。第二次传完全部字节，不发 `Content-Length`，保持连接。仅增加重试次数后，[第一次](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/actions/runs/50639302618)和[第二次](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/actions/runs/50640271277)测试都未能在第二次发送完数据后的 5 秒内结束下载。
- **修复。** 发行文件大小已知，最后一次只向 WinHTTP 请求剩余字节。沿用相同测试，[修复后](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/actions/runs/50640737862)在连接仍打开时完成校验并保存，与预期文件逐字节相同。Windows 主线再次通过。元数据请求保留原来的超时和响应大小检查。
- **重试范围。** 安装器和插件包下载的域名解析、连接、发送超时各为 15 秒，单次接收超时为 30 秒。仅文件下载遇到 12002 时最多重试 2 次，合计最多 3 次，共用 10 分钟。每次丢弃临时数据，从原发行地址重新开始，检查重定向、大小和 SHA-256。取消、HTTP 错误、地址不符合要求和校验失败时终止。安装动作不会自动重放。
- **显示。** [桌面改动](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50640111174)去掉固定的 32 × 16 绘制尺寸，使用静态图标实际大小，保留 40 × 30 的点击区域。Windows 测试核对等待与交接时的几何位置。另在 Linux Qt 5.15.2 对浅色、深色各测 100%、125%、150%、175%、200% 五档。静态 Logo 与 0% 到 100% 各整数进度的逻辑矩形一致，共核对 1,010 个进度状态。重试均恢复原始描边。分数缩放下抗锯齿边缘最多相差 1 个物理像素。另在下载时切换菜单字号和主题，50 组检查均与静态图标同尺寸。实际 Windows 显示器仍可按[手验步骤](#安装后手验)复查。

**正式包补充验证。** 在 Linux Qt 上，把正式安装器、桌面包和管理器包按 64 KiB 分块传给管理器 2.2.1 的下载接口。每个文件各测 11 项，共通过 33/33。直接下载能得到完整文件。在最后一个字节前模拟一次或两次超时，重试后也能得到完整文件。连续三次超时、取消、提前断开、摘要错误、超长内容、404、429 和重试后摘要错误均保留原文件。这里模拟传输回执，Windows 原生超时另由上面的本机服务器验证。

**从点击到交接。** 在相同的 Linux Qt 环境将管理器的下载回执接入 Ela 桌面。两种主题、五档缩放分别验证连续三次超时、摘要错误、第二次重试成功后取消关闭、重新点击并重试成功，合计 40/40。失败后 Logo 恢复可点击，安装入口未被调用。成功后每次交接只调用一次测试入口。真实 Windows 安装由[安装与恢复](#安装与恢复)单独验证。

## 主线与交付

| 发行仓库和提交 | 合并后的验收结果 |
| --- | --- |
| [管理器 #11](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/pull/11) · [`c0ce0f14`](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/commit/c0ce0f147c44d3186fdbbe81210e3441278b1339) | [Windows 7/7](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/actions/runs/50641497583)，包括末段超时恢复、取消及失败时保护已有文件 |
| [Ela 桌面 #24](https://github.com/03PIE-Eve/Loom-Desktop-Ela/pull/24) · [`baf8c9c1`](https://github.com/03PIE-Eve/Loom-Desktop-Ela/commit/baf8c9c1a05550043bbaf9796b605cdb7d30d050) | [Windows 240/240](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50640988151)，包括标题栏更新、取消、交接和多尺寸绘制 |
| [工作台 #150](https://github.com/03PIE-Eve/Loom/pull/150) · [`3049ca22`](https://github.com/03PIE-Eve/Loom/commit/3049ca22343d180539fedaf3d01f37bf9a5fd0df2ded1aebb77a337900494ccb) | [GCC、MSVC 各 512/512](https://github.com/03PIE-Eve/Loom/actions/runs/50641532600)。Linux 内存检查 466 项正常退出，46 项匹配既有故障保留基线。两平台 20 组生命周期轨迹一致 |
| 同一工作台提交 | [主线 SDK](https://github.com/03PIE-Eve/Loom/actions/runs/50641532576)和[正式 SDK 构建](https://github.com/03PIE-Eve/Loom/actions/runs/50641540285)各通过 72/72。[公开头文件和导出目标](runtime-release-review.md#workbench-sdk-226)复核通过 |
| 同一工作台与三个角色提交 | [源码联装](https://github.com/03PIE-Eve/Loom/actions/runs/50641562740)通过工作台 27 项、桌面 240 项、日志 11 项、管理器 7 项。另通过 Qt 容量检查、三组卸载恢复测试各 100 次和短时启动检查。隔离演练中的临时版本仅用于验证 |

## 安装与恢复

[正式安装候选](https://github.com/03PIE-Eve/Loom/actions/runs/50643037072)通过 26/26。使用正式角色包，在 Windows 普通用户账户验证下列场景。Linux 和 Windows 在同一提交上分别重复运行 100 组生命周期测试，每组 1,000 步。两轮的跨平台轨迹一致，意外保留为零。

| 场景 | 结果 |
| --- | --- |
| 全新安装 | 6/6。打开工作区、拒绝损坏包、重装修复、卸载保留数据、重装后重开工作区、最终卸载 |
| 从 [2.2.5](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.5) 升级 | 9/9。验证备份、升级保留数据、打开工作区、拒绝损坏包、重装修复、卸载保留数据、阻止直接降级、配套回退重开、最终卸载 |

两份归档的恢复回执一致。已复核会话、草稿、预装包和实际加载的 DLL。升级后仅管理器和桌面换版，运行日志包 SHA-256 仍为 `4783c63317841f644ed06dd151b8ee5920f58e65f539cadda0a5b456791d13bb`。修复后恢复三个正式角色，回退后的宿主、系统目录和角色 DLL 与 2.2.5 基线一致。

## 正式附件

[管理器](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/actions/runs/50641998339)、[桌面](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50642070215)、[开发用 SDK](https://github.com/03PIE-Eve/Loom/actions/runs/50642898186) 和[工作台](https://github.com/03PIE-Eve/Loom/actions/runs/50645355956)由各仓库的发布流程上传，均为不可变正式发行。通过公开链接重新下载八个附件，与验收件逐字节比对一致。

| 下载 | 字节 | SHA-256 |
| --- | ---: | --- |
| [Loom-2.2.6-windows-x64-setup.exe](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.6/Loom-2.2.6-windows-x64-setup.exe) | 14,718,388 | `d5ffb442b1153c1c0452c011f96d92ee3cb9089915b02dbc7faf8c8aa9d75b3b` |
| [Loom-2.2.6-windows-x64-setup.exe.sha256](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.6/Loom-2.2.6-windows-x64-setup.exe.sha256) | 100 | `afab3ea42df4cc394582917053f2649a9f4f9537cc89525b99b66944f4ecdeba` |
| [platform-release.json](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.6/platform-release.json) | 271 | `be8ef5e233e2d63980578c0fc7839a1619d9615656d3f12aa43c3cd0c35eeb1c` |
| [plugin_runtime_workspace_extensions.pluginpkg](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/releases/download/v2.2.1/plugin_runtime_workspace_extensions.pluginpkg) | 284,153 | `e5cfc51b7a58214beeebcbcfae98b2bcc9260d2375f687f7facaca4299009833` |
| [plugin-release.json](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/releases/download/v2.2.1/plugin-release.json) | 348 | `02387756980655d679d21548f5998e31ae50448f2bb44b00fa27344169809e7a` |
| [plugin_runtime_desktop.pluginpkg](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/download/v2.2.8/plugin_runtime_desktop.pluginpkg) | 1,585,381 | `146bc05943a64b00492bddb96e8bf0bf5f63081ed43f769433851bfe5192371a` |
| [plugin-release.json](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/download/v2.2.8/plugin-release.json) | 322 | `15eea60066898b7c120ee154e8635b00a49c8f6e5d7a77547b2a2a1db81ed3b6` |
| [Workbench-SDK-2.2.6-windows-x64.zip](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.6/Workbench-SDK-2.2.6-windows-x64.zip) | 8,811,044 | `f983b6eb5d8d020c9bf3dcf1e322caf49283f0377a6a1ae2cfbe2833c00c903b` |

分别用管理器 2.2.0 和 2.2.1 的查询和校验代码回放正式发行响应，工作台、管理器和桌面均能从上一版本识别到新版，同版不重复提示。该检查覆盖发行信息与文件内容，用户实际网络的连通性仍取决于本机环境。

[组合管理及保留引用后恢复的状态误报](plugin-management.md)另行跟踪。本版未执行长稳及真实 LLM 测试。[发布后补测](runtime-release-review.md#发布后补测与复核) · [2.2.5 记录](workbench-2.2.5-release.md)
