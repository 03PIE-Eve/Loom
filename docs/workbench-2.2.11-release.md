# Loom 2.2.11 发行与验收

2026-12-27 · Windows x64 · 工作台契约 9 · PluginRuntime SDK 1.0.0 · [升级与回退](windows-installer.md#从-2210-升级) · [总计划](roadmap.md)

[完整安装器](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.11/Loom-2.2.11-windows-x64-setup.exe) · [SHA-256](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.11/Loom-2.2.11-windows-x64-setup.exe.sha256) · [简体中文语言包](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/download/v1.0.6/community.pluginruntime.language.zh-cn-1.0.6.pluginpkg) · [开发包](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.11/Workbench-SDK-2.2.11-windows-x64.zip)

## 升级与手动检查

1. 安装器未做 Authenticode 签名。核对下方摘要，备份工作区、设置和插件数据，保留 [2.2.10 安装器](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.10)。另存草稿，从托盘退出后覆盖安装。在 **帮助 → 关于 Loom** 确认版本。
2. 开始页的已安装应用使用图标。拖到边缘让相邻图标平移腾位，拖到中央可组合。打开文件夹时原网格位置保持不变。拖出成员后可直接放回网格。扩展、实例和运行数量显示在右下角。
3. 在 **未安装** 中先打开详情，等待发布信息加载完成后点 **下载**。在同一窗口查看配套插件和安装范围。卸载时用下拉箭头选择范围，核对将要清理的内容。[扩展管理](plugin-management.md#用户入口)
4. 简体中文 1.0.6 和 AI 套件单独安装。语言切换后从托盘退出再打开。GitHub 浏览器授权完成后，回到 Loom 核对账号并点 **确认并登录**。[账号说明](extensions.md#github-登录) · [AI 套件](ai-plugin-installation.md#在工作台-2211-安装)

## 重装后仍见到其他插件

**先区分「已安装」和「未安装」。** 全新安装只预装 Ela 桌面 2.2.11、工作区扩展管理器 2.2.3 和运行日志 2.2.0。「未安装」中的推荐条目来自内置目录。

覆盖升级和保留配置卸载都会保留原扩展。如果旧卸载器留下了额外安装项，希望恢复默认清单，请先备份并安装 2.2.11，再用新版卸载器选择 **卸载并删除配置**，然后重装。直接删除目录不会执行这项清理。清理会重置扩展安装和版本历史、语言选择、偏好及已登记工作区的插件设置。插件自管数据、登录凭据、原始文件和导出保留。[清理边界](adr/0018-reset-installations.md) · [卸载选项](windows-installer.md#卸载-loom)

## 同批验证

| 范围 | 结果 |
| --- | --- |
| [平台主线](https://github.com/03PIE-Eve/Loom/actions/runs/52043013459) | GCC、MSVC 各 513/513，独立 Core 示例 1/1。内存检查 467 项退出时无报告，46 项故障保留与基准相符 |
| [开发包](https://github.com/03PIE-Eve/Loom/actions/runs/52043112780) | 73/73。复核 75 个头文件、27 个导出目标和 3 个 DLL。与 2.2.10 对照，Core、Qt、UI 的导出名称和序号一致。公开 ZIP 中的四个示例均编译运行，两个模板均生成契约 9 的插件包 |
| [三角色源码联装](https://github.com/03PIE-Eve/Loom/actions/runs/52043192739) | 桌面 293、管理器 8、日志 11、平台 28，合计 340/340。Qt 容量 1/1 单列。同一进程完成 100 轮角色重挂，私有升级和回退演练通过 |
| [正式安装候选](https://github.com/03PIE-Eve/Loom/actions/runs/52044765319) | 在临时 Windows 标准用户下通过 27/27 项检查。全新安装恢复检查 6/6，从 2.2.10 升级恢复检查 9/9。覆盖取消卸载、保留或删除配置、损坏包拒绝、修复、阻止直接降级及回退重开。百轮桌面重挂用时 52.89 秒 |
| 登录与多窗口 | 已复现并修复旧窗口迟到的 401 响应误清除新登录的问题。管理器的 8 项测试通过。使用隔离客户端和模拟请求，未使用个人账号完成浏览器授权 |
| 卸载回归 | 另用隔离发行身份执行真实清理命令。清理前 9 个已安装扩展、5 个实例。连续两次冷启动均为 3 个默认扩展、0 个实例。「未安装」的 15 项均来自内置目录 |

桌面和管理器按[角色锁](../tools/extension-sdks.json)使用 SDK 2.2.7，日志使用 2.2.0。三角色源码联装中的 2.2.12 只用于私有升级演练。正式候选锁定三个已发布的角色包。回退时另存新增内容，保留配置卸载，安装 2.2.10 并恢复对应备份。

### 首轮失败与复测

[首次源码联装](https://github.com/03PIE-Eve/Loom/actions/runs/52033259875)在从设置返回扩展页时仍查找旧卡片。使用公开角色包在本机复现。[修订测试](https://github.com/03PIE-Eve/Loom/pull/178)确认先进入设置，再回到首页并找到与默认桌面模块匹配的可见应用图标。工具栏缺少扩展入口也会失败。

本机首次整组回归和单项复测均在记录 90 轮后达到 180 秒限制。改用工作区独立临时目录后，单项 144.26 秒，整组中该项 146.73 秒，均完成 100 轮，后台实例仅激活一次。整组 28/28，保留原时限。该对照未确定性能差异的根因。[长稳、实体跨屏与独立复现](roadmap.md#后续专项)仍按各自计划跟踪。

## 发布记录

平台功能见 [Loom #177](https://github.com/03PIE-Eve/Loom/pull/177)。03pie 提交代码并发布，03PIE-Eve 审核并合并。下表记录实际交付提交。运行日志沿用 [2.2.0](https://github.com/03PIE-Eve/Loom-Runtime-Logs/releases/tag/v2.2.0)。

| 发行 | 提交 | 合并请求 | 制品 |
| --- | --- | --- | --- |
| [Loom 2.2.11](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.11) | [`102ef3ad`](https://github.com/03PIE-Eve/Loom/commit/102ef3ad7004d5498a677543db22193b25804b494520bbf1a878f4e40d343a26) | [#178](https://github.com/03PIE-Eve/Loom/pull/178) | [构建](https://github.com/03PIE-Eve/Loom/actions/runs/52044765319) · [交接](https://github.com/03PIE-Eve/Loom/actions/runs/52046342673) |
| [Workbench SDK 2.2.11](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.11) | [`102ef3ad`](https://github.com/03PIE-Eve/Loom/commit/102ef3ad7004d5498a677543db22193b25804b494520bbf1a878f4e40d343a26) | [#178](https://github.com/03PIE-Eve/Loom/pull/178) | [构建](https://github.com/03PIE-Eve/Loom/actions/runs/52043112780) · [交接](https://github.com/03PIE-Eve/Loom/actions/runs/52044552799) |
| [Ela 桌面 2.2.11](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/tag/v2.2.11) | [`eb1076ae`](https://github.com/03PIE-Eve/Loom-Desktop-Ela/commit/eb1076ae68e125f626e02ac6e6c5d7061bf8f234) | [#27](https://github.com/03PIE-Eve/Loom-Desktop-Ela/pull/27) | [构建](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/52032599226) · [交接](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/52035288083) |
| [工作区扩展管理器 2.2.3](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/releases/tag/v2.2.3) | [`e1b7b8bb`](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/commit/e1b7b8bb2643021e2f33f49bd94605b4b2776895) | [#12](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/pull/12) | [构建](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/actions/runs/52032590306) · [交接](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/actions/runs/52035349601) |
| [简体中文 1.0.6](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.6) | [`3dbc156a`](https://github.com/03PIE-Eve/Loom-Language-zh-CN/commit/3dbc156a4a819255fabf6f9327840a02af95447a) | [#8](https://github.com/03PIE-Eve/Loom-Language-zh-CN/pull/8) | [构建](https://github.com/03PIE-Eve/Loom-Language-zh-CN/actions/runs/52032608615) · [交接](https://github.com/03PIE-Eve/Loom-Language-zh-CN/actions/runs/52035284795) |

## 正式附件

GitHub 已将本次五个版本标为不可变。下列十份附件从公开下载地址重新取得，字节数和 SHA-256 与各自的构建制品一致。工作台与 SDK 采用不同标签，默认下载指向安装器。

| 发行 | 文件 | 字节 | SHA-256 |
| --- | --- | ---: | --- |
| Loom 2.2.11 | [Loom-2.2.11-windows-x64-setup.exe](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.11/Loom-2.2.11-windows-x64-setup.exe) | 14,919,882 | `eaf9663a05c1ec3b2aebca732c7df1d70bc377c5e9e638fd73f80d44692b0ee9` |
| Loom 2.2.11 | [Loom-2.2.11-windows-x64-setup.exe.sha256](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.11/Loom-2.2.11-windows-x64-setup.exe.sha256) | 101 | `8ccafb8c28d11bfc8001a64a4b99fc6f5ead55f025cb2846beebd550ae8d406c` |
| Loom 2.2.11 | [platform-release.json](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.11/platform-release.json) | 272 | `f99e18622effb255b66e15c2fb6b2dfd0e05ec049f020b7f93b4c1b941053e49` |
| Workbench SDK 2.2.11 | [Workbench-SDK-2.2.11-windows-x64.zip](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.11/Workbench-SDK-2.2.11-windows-x64.zip) | 9,334,767 | `6ab5f4b875c843618afcad349ce9c4b11ae397cacf61a8a2d7cc6442cd71b3dd` |
| Ela 桌面 2.2.11 | [plugin_runtime_desktop.pluginpkg](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/download/v2.2.11/plugin_runtime_desktop.pluginpkg) | 1,688,706 | `5a2cbc989510c16ec045ac62bb60fd3a613eaed4b3954f20449ea27110f33129` |
| Ela 桌面 2.2.11 | [plugin-release.json](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/download/v2.2.11/plugin-release.json) | 323 | `f03f75733f993f727f6bac825eb29cd0a567b0ed4f937ef7d31732faa9a952bf` |
| 工作区扩展管理器 2.2.3 | [plugin_runtime_workspace_extensions.pluginpkg](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/releases/download/v2.2.3/plugin_runtime_workspace_extensions.pluginpkg) | 289,528 | `52d88f4a7538c34ed2d08e311b057532501b3daba7336d429d050f6dcb81e267` |
| 工作区扩展管理器 2.2.3 | [plugin-release.json](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/releases/download/v2.2.3/plugin-release.json) | 348 | `71cc266f1f29d66ac7ae69b86c7579592f3097f7823a15b0b1200077d59a45af` |
| 简体中文 1.0.6 | [community.pluginruntime.language.zh-cn-1.0.6.pluginpkg](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/download/v1.0.6/community.pluginruntime.language.zh-cn-1.0.6.pluginpkg) | 37,033 | `c22ae0d803f1449700b4fece5ccb86a4f796309cdb37270799e86347027334fa` |
| 简体中文 1.0.6 | [plugin-release.json](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/download/v1.0.6/plugin-release.json) | 340 | `444cf14b9f26d465766dbedaaaec02ab2b3d7ae8ae30be0f997ceccdccb5b2d0` |
