# Loom 1.1.0 与八个 AI 插件

> 本文记录 Loom 1.x 的 AI 套件。Loom 2.0 独立发布，旧原生包需按工作台契约 8 重建。参见[当前安装指南](windows-installer.md)。

## 从「开始」页发出第一条消息

1. 安装 [Loom 1.1.0 Windows x64](https://github.com/03PIE-Eve/Loom/releases/tag/v1.1.0)。桌面、工作区扩展和运行日志已随平台安装。按需安装[简体中文语言包 1.0.3](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.3)并重启。
2. 在扩展管理中从 GitHub 添加 `https://github.com/03PIE-Eve/Loom-AI-LLM/releases/latest`。核对安装列表中的 UI、Session 和默认勾选的 Compaction。短问答可以取消勾选压缩。
3. 离线安装时，将前四个 `.pluginpkg` 放在同一目录，保留文件名，先导入 `loom_ai_llm.pluginpkg`。使用合包时先完整解压。已安装的配套包如在兼容范围内会被复用，需在扩展管理里分别检查版本。
4. 启用 LLM、UI 和 Session 后，点击「开始」页的箭头展开会话。任一必需插件缺失、停用或初始化失败时，入口隐藏，品牌动画仍可用。旧的 AI 页签已移除。
5. 在模型设置中选择本机 vLLM 的模型 ID 并核对回环聊天端点。发送一条简短消息即可验证，无需先选文件夹。使用图片前需确认服务端支持图片输入。
6. 按需添加 Agent，确认配套的 Harness。使用离线包时两者放在一起。Files 和 Materials 可分别安装、启停和卸载。

| 插件与版本 | 安装包 | 职责 |
| --- | --- | --- |
| [LLM 1.3.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v1.3.0) | [loom_ai_llm.pluginpkg](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/download/v1.3.0/loom_ai_llm.pluginpkg) | 模型连接、流式输出和用量 |
| [UI 0.11.1](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.11.1) | [loom_ai_ui.pluginpkg](https://github.com/03PIE-Eve/Loom-AI-UI/releases/download/v0.11.1/loom_ai_ui.pluginpkg) | 会话抽屉、输入、审批与报告 |
| [Session 0.11.1](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.11.1) | [loom_ai_session.pluginpkg](https://github.com/03PIE-Eve/Loom-AI-Session/releases/download/v0.11.1/loom_ai_session.pluginpkg) | 历史、任务、重试和回看 |
| [Compaction 0.3.0](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.3.0) | [loom_ai_compaction.pluginpkg](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/download/v0.3.0/loom_ai_compaction.pluginpkg) | 上下文摘要，可单独停用 |
| [Agent 0.23.0](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.23.0) | [loom_ai_agent.pluginpkg](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/download/v0.23.0/loom_ai_agent.pluginpkg) | 任务编排、技能与计划 |
| [Harness 0.15.0](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.15.0) | [loom_ai_harness.pluginpkg](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/download/v0.15.0/loom_ai_harness.pluginpkg) | 执行、权限、预算与取消 |
| [Files 0.7.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.7.0) | [loom_ai_tool_files.pluginpkg](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/download/v0.7.0/loom_ai_tool_files.pluginpkg) | 工作区只读浏览与检索 |
| [Materials 0.2.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.2.0) | [loom_ai_tool_materials.pluginpkg](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/download/v0.2.0/loom_ai_tool_materials.pluginpkg) | 读取获准的资料快照 |

## 升级与卸载

- 本版使用工作台契约 7 和原生包格式 2。旧原生插件需重建，不迁移旧版 AI 的历史或模型设置。正式安装器沿用旧版的安装身份，升级前请备份需要保留的配置和会话。
- **预览版与正式版的版本号可能相同。** 同版本不会收到更新提示。请按文末 SHA-256 核对安装包，尤其是 1.1.0 预览安装器。正式安装器包含后续修复，建议使用正式包重新安装。第八批预览的八个 AI 包与本批逐字节一致。
- 平台手动卸载时可以取消、保留配置或删除配置。选择删除配置会清除受管理的扩展实例、启用状态和模型偏好等配置，保留会话历史与用户文档。若还要清除某个插件的业务数据，先在平台内对该插件选择完全卸载。

## 发布与验收记录

[平台 #98](https://github.com/03PIE-Eve/Loom/pull/98) 合入工作台契约 7 和「开始」页接入点。[日志 #3](https://github.com/03PIE-Eve/Loom-Runtime-Logs/pull/3) 补齐预装包发行说明。开发者使用 Workbench SDK 1.1.0 和 Contracts 2.10.0。Contracts 只提供编译期接口，不计入八个插件。

| 范围 | 验证结果 |
| --- | --- |
| Windows 安装器 | [托管运行 49442699237](https://github.com/03PIE-Eve/Loom/actions/runs/49442699237) 在 Windows Server 2022 交互桌面的临时普通账号执行，7 项平台测试通过。验证全新安装和从官方 1.0.1 受管升级。复核候选产物、三个预装包及安装器摘要 |
| 平台卸载 | 在全新安装场景分别选择取消、保留和删除配置。检查已登记工作区的实例、启用状态和模型偏好，核对历史库、用户导出及外部文件没有被清除。升级路径与删除配置分开验收 |
| 业务回归 | 八个 AI 安装包与[第八批验收](https://github.com/03PIE-Eve/Loom/blob/v1.1.0/docs/ai-preview-8.md)一致。该批通过 29 项安装场景、46 项 UI 和 Session 组件测试以及 21 项平台测试。覆盖本机 WSL 的 qwen35-4b 真实问答及独立模拟场景。图像输入和重用沿用[第二批](https://github.com/03PIE-Eve/Loom/blob/v1.1.0/docs/ai-preview-2.md)的实测，本机已恢复文本配置 |
| 配套安装 | 匿名使用正式 WinHTTP 实现访问 GitHub，下载 LLM、UI、Session 和 Compaction，核对 16 次请求、包身份及摘要，临时工作区一次提交四包。用真实响应回放验证取消压缩、补装压缩、损坏拒绝、回滚、Agent 配套 Harness 和预发布拒绝。两项安装检查均使用空激活回调，实际加载与模型交互见上行 |

用户数据清理使用临时测试目录。模型凭据清理使用替身验证，未删除用户真实系统凭据。CSV 和 TSV 表格视图、HTML 和 Office 专用预览、写入编辑与切换桌面仍在本次范围外。

## 各仓库的正式包

表中列出平台安装器、SDK 压缩包、Contracts 源码压缩包及十二个安装包各自的 SHA-256。安装器与三个默认插件的摘要可同[工作流产物](https://github.com/03PIE-Eve/Loom/actions/runs/49442699237)中的发行锁和验证报告交叉核对。UI、Session、Compaction 与 Harness 四个仓库已开启不可变发布，工作台从 GitHub 补齐配套包时会验证该状态。

| 发布 | 对应提交 | SHA-256 |
| --- | --- | --- |
| [Loom 安装器 1.1.0](https://github.com/03PIE-Eve/Loom/releases/tag/v1.1.0) | [`2d41af2b`](https://github.com/03PIE-Eve/Loom/commit/2d41af2bb7d04725a3a013c557b91bb9a9234070fd0ac8f64661aefbea962e1b) | `194f92bdb1bf37dc2608e302e245122e465896e9b68598b978f05912c728b854` |
| [Workbench SDK 1.1.0](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v1.1.0) | [`2d41af2b`](https://github.com/03PIE-Eve/Loom/commit/2d41af2bb7d04725a3a013c557b91bb9a9234070fd0ac8f64661aefbea962e1b) | `d7fdfceef3bf6e5de1929df18cf86846f99c7d04f82b5dddce30d4efae1d4424` |
| [Runtime-Logs 1.1.0](https://github.com/03PIE-Eve/Loom-Runtime-Logs/releases/tag/v1.1.0) | [`6da4136a`](https://github.com/03PIE-Eve/Loom-Runtime-Logs/commit/6da4136a46dc31a186183b5ad6433b03f0bf7e20) | `33f06358494f4f5b388ecc95a76d3c04169d650afb31af2b785b31f146b30d2c` |
| [Desktop-Ela 1.1.0](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/tag/v1.1.0) | [`5bcc42b3`](https://github.com/03PIE-Eve/Loom-Desktop-Ela/commit/5bcc42b38112a39828b78cf6a02bfab726f97bd3) | `4db1a76a6e9ee5f67f33cdf57b82ac5248eaa908a487418e1f3218efba8cc1e9` |
| [Workspace-Extensions 1.1.0](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/releases/tag/v1.1.0) | [`28b2cf5e`](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/commit/28b2cf5ee4511706d24f662f286d1de22701945a) | `eca5da0de72915fa9bc451ce94ac1919c49e96bced12159b901522bd54ad55cc` |
| [Language-zh-CN 1.0.3](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.3) | [`f7c93cfe`](https://github.com/03PIE-Eve/Loom-Language-zh-CN/commit/f7c93cfe53d723208cf7c790b836068ed9416996) | `3e17ae0c4ac76a31b51d92eab9a65345603accdef8683e3383d4176d801b6958` |
| [AI-Contracts 2.10.0](https://github.com/03PIE-Eve/Loom-AI-Contracts/releases/tag/v2.10.0) | [`506ef099`](https://github.com/03PIE-Eve/Loom-AI-Contracts/commit/506ef099b8fb95d9befa060b39f2391b5f93857a) | `7233c8def226fe3bb5e6175a5919304483108ccf2859b01e97ccb216ead6d4b9` |
| [AI-LLM 1.3.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v1.3.0) | [`8cf3ebf0`](https://github.com/03PIE-Eve/Loom-AI-LLM/commit/8cf3ebf064f4e1986c7d31759be38db44cdb2558) | `a73b878f0b1ab27a22a72dc7788602480494792cadc9514f881a3ce213ef5a69` |
| [AI-UI 0.11.1](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.11.1) | [`db2de7f1`](https://github.com/03PIE-Eve/Loom-AI-UI/commit/db2de7f10aafbe0ef4485a1a9db40fc478450bd5) | `7013abd9fc522d8129f68d57daa0f7e09d9f31872d4b92448e94ae7a961d2dff` |
| [AI-Session 0.11.1](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.11.1) | [`2ce70e21`](https://github.com/03PIE-Eve/Loom-AI-Session/commit/2ce70e2172d33a8d60ccd4aff8da7f5a67f0e0b2) | `2939b98417e0c60371b40e1ddf7b2724da1cbdffffe7db07d5d7eb1155287b25` |
| [AI-Compaction 0.3.0](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.3.0) | [`8e60af55`](https://github.com/03PIE-Eve/Loom-AI-Compaction/commit/8e60af55515a2ef05e91143868a8b2f98989baf3) | `af71fb44648d98e7e568a7d8b5f8b061cb3cda036003da17bd61fb225f35ff01` |
| [AI-Agent 0.23.0](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.23.0) | [`eb3b031c`](https://github.com/03PIE-Eve/Loom-AI-Agent/commit/eb3b031c5236e120ec00a73e6ab967c8bb951b6c) | `a88644dbba63f3b12e47664eb6136b3a618639a9a14cfdb9c42af7f6387faa4d` |
| [AI-Harness 0.15.0](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.15.0) | [`40c694b0`](https://github.com/03PIE-Eve/Loom-AI-Harness/commit/40c694b0fb31ed30071dd5834955a1ffb806b9fd) | `e6a60ee002d34939802a17932f1827ca8a5d4d6bd97bc5aedc0a0396a8e676cd` |
| [AI-Tool-Files 0.7.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.7.0) | [`7aba468d`](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/commit/7aba468dfa6ed3ec089cbaca9bccb7efb88dd869) | `60fc79d76b194914f8a826cd9574babf3cd6b3d21fcb99f309f604c64373c903` |
| [AI-Tool-Materials 0.2.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.2.0) | [`9ca6b6d2`](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/commit/9ca6b6d27c8ae9e359ac8dd4754ecd5f75e77d50) | `ed6d7d4a00b8780ae892cd314a037f03bf994addf2119eb8923e9ec631569e28` |

[专项进度与各仓 PR](ai-plugin-split.md) · [配套安装协议](ai-plugin-installation.md) · [安装器验证流程](windows-installer.md)
