# 「开始」页与八插件第二批预览

**仅供独立 Windows x64 环境试用。** 安装器与原版 Loom 共用安装身份，运行后可能覆盖现有程序。旧契约原生包需要重建。本次不迁移旧版 LLM 的数据和设置。稳定版升级仍需等待旧功能回归完成。

## 安装顺序

1. 下载 [Loom 1.1.0 Preview 2](https://github.com/03PIE-Eve/Loom/releases/tag/v1.1.0-preview.2)。桌面、工作区扩展和运行日志包含在安装器中。可选用[首批中文包](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.3-preview.1)，启用后重启工作台。
2. 将下表四个基础包的 `.pluginpkg` 下载到同一目录。保持原文件名，在扩展管理中选择 LLM 包，核对并安装 UI、Session 和默认选中的 Compaction。**请同时更新四个基础包**，首批的同名包不能与这四个新版随意搭配。缺少可用 UI、LLM 或 Session 时不显示抽屉入口。Compaction 可选装，也可单独停用。
3. 打开「开始」页的会话，在模型设置中填入本机 vLLM 回环端点和模型名。无需工作区文件夹即可问答。启用图片前确认模型服务允许图片输入。
4. 按需下载下表的增强包。选择 Agent 时会列出 Harness。Files、Materials 另行选装。普通问答不依赖这四个包。

| 用途 | 插件 | 本批使用的标签 |
| --- | --- | --- |
| 模型网关 | [LLM](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v1.1.0-preview.2) | `v1.1.0-preview.2` |
| 会话视图 | [UI](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.2.0-preview.2) | `v0.2.0-preview.2` |
| 会话与任务 | [Session](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.2.0-preview.2) | `v0.2.0-preview.2` |
| 可选压缩 | [Compaction](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.2.0-preview.2) | `v0.2.0-preview.2` |
| 任务编排 | [Agent](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.22.0-preview.1) | `v0.22.0-preview.1` |
| 执行和授权 | [Harness](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.13.0-preview.1) | `v0.13.0-preview.1` |
| 只读文件 | [Tool-Files](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.7.0-preview.1) | `v0.7.0-preview.1` |
| 已选快照 | [Tool-Materials](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.2.0-preview.1) | `v0.2.0-preview.1` |

开发者另取 [LoomAiContracts 2.1.0](https://github.com/03PIE-Eve/Loom-AI-Contracts/releases/tag/v2.1.0-preview.2) 和工作台 SDK。Contracts 只提供构建接口。工作台契约为 7，模型调用服务主版本为 2，会话服务主版本为 3。

## 已验证的能力

2026-12-14 已在 6 个仓库发布第二批预览。逐项核对了 14 份附件的大小、SHA-256、标签指向及预发布标记。工作台稳定版仍为 1.0.1，LLM 稳定版仍为 0.51.0。

- 使用固定提交重建 UI、Session、Compaction 和 LLM，分别通过 8、18、1 和 7 项测试。真实安装用例另外执行，使用本机模型 `qwen35-4b` 和合成数据，未向外部模型提交资料。
- 在实际工作台安装八个包，验证多轮直接问答、增强模式、停止生成、停用 UI 后继续生成、依赖撤销时隐藏会话入口和第二进程重开。敏感历史可以取消、确认或只发本轮，节录不得带出整段问答。
- 在 4096 个 token 的上下文中实测 3584 个 token 触发自动摘要。手动预览、应用、重开、恢复原文均已核对。
- 验证计划步骤、资料拒绝和批准、工作区检索与后续读取独立审批、用户澄清、摘要技能、委派、团队报告、三阶段工作流、Markdown 导出、自动命名和目标暂停恢复。
- 提醒到期写入收件箱，加入草稿后仍需手动发送。定时摘要保存授权时的资料快照，删除测试原件后仍能按批准的内容执行。模板预约的执行次数和报告已在重开后复核。
- 用四个基础包单独执行图片联调。模型能识别合成图片的颜色与形状。删除测试原件后重开，从历史取回同一份图片，先取消再按本轮授权复用。恢复原文本服务后核对启动参数和文本问答。

[真实宿主测试入口](https://github.com/03PIE-Eve/Loom-AI-LLM/tree/1f56f4290095327abeb06f98dc44c79e3432745b/tests/integration/start) · [完整专项与稳定版验收范围](ai-plugin-split.md) · [第一批预览](ai-preview-1.md)

## 仍在恢复的旧功能

原任务按范围重试、计划草案审核、工作区原文工件留存和节录复用、检索技能与差异审阅、全文定位、分模型压缩设置等尚未全部通过。GitHub 稳定渠道的真实在线联装、平台与插件的完整卸载回归及正式发布另行验收。CSV/TSV 表格、HTML/Office 专用预览、文件写入和桌面切换仍属延期项。

安装器 SHA-256 为 `1e505e835a1e30b4626643f2ac5d6a1ce1c2a7f22428ad4c2fbe0706de092113`。
