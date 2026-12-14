# 「开始」页与八插件第四批预览

本批更新 UI、Session 和 Compaction。LLM 仍使用第三批的模型网关。自动压缩默认关闭，直接问答仍然只需 LLM、UI 和 Session。

## 安装与更新

1. 使用独立的 Windows x64 测试环境，安装 [Loom 1.1.0 Preview 2](https://github.com/03PIE-Eve/Loom/releases/tag/v1.1.0-preview.2)。安装器沿用已有安装身份，可能覆盖旧版。原生包需要工作台契约 7，旧版 AI 的历史和配置不迁移。[中文语言包](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.3-preview.1)启用后需要重启。
2. 将下表前四个包的 `.pluginpkg` 放在同一目录并保留原名。在扩展管理中导入 LLM，核对必选的 UI、Session 以及默认勾选的 Compaction。可以取消安装压缩插件。
3. **从之前的预览版升级时，逐个更新 UI、Session 和 Compaction。** 安装器可复用版本范围内的配套包，单独导入 LLM 不会强制升级它们。工作台提示重启时，请重启后核对实际版本。
4. 进入「开始」页，打开会话抽屉。在模型设置中填写本机 vLLM 的模型 ID 和回环聊天地址。普通问答无需指定工作区文件夹。使用图片前确认模型实际支持图片输入。
5. 如需增强模式，另行安装 Agent 和 Harness。Files 和 Materials 按需安装。预览版通过各仓库的预发布页下载，稳定通道不会提示升级到预览版。

| 插件 | 版本 | 本批用途 |
| --- | --- | --- |
| LLM | [1.2.0 Preview 3](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v1.2.0-preview.3) | 本机模型网关、模型设置和计量 |
| UI | [0.7.0 Preview 4](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.7.0-preview.4) | 重试确认、自动压缩设置、附件发送范围 |
| Session | [0.7.0 Preview 4](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.7.0-preview.4) | 原任务新运行、按历史库授权、组装计量输入 |
| Compaction | [0.3.0 Preview 4](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.3.0-preview.4) | 上下文预算、摘要生成和复测 |
| Agent | [0.22.0 Preview 1](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.22.0-preview.1) | 任务编排 |
| Harness | [0.13.0 Preview 1](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.13.0-preview.1) | 执行与授权 |
| Files | [0.7.0 Preview 1](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.7.0-preview.1) | 工作区只读工具 |
| Materials | [0.2.0 Preview 1](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.2.0-preview.1) | 已选资料快照 |

[Contracts 2.6.0 Preview 4](https://github.com/03PIE-Eve/Loom-AI-Contracts/releases/tag/v2.6.0-preview.4) 仅用于开发和构建，包含重试、自动压缩设置和完整输入计量的可选接口。

## 如何使用

**重试原任务**　打开失败的对话，在可重试的记录上点击重试，确认原问题、资料和模型。新运行归属同一个任务，原失败记录保留。当前草稿、后来的问答和磁盘上已修改的文件不参与重试。需要新授权的工具工作流不能通过此入口重放。

**自动压缩**　展开会话侧栏，在会话设置中勾选「自动压缩长对话」，核对模型与端点再开启。授权绑定历史库、模型和端点。重新启动可沿用授权，同一次运行中重新保存模型设置会撤销授权。可从原处关闭，停用压缩插件后仍能撤销。配置文件持续无法写入时，请在恢复写权限后重新确认开关状态。

**发送范围**　启用后，本机模型的 `/tokenize` 会计量获准的问答文字、本轮问题与本轮批准的附件。接近上限时，额外调用同一模型压缩较早的问答，并保留最近一轮完整问答。旧附件原件不会随历史重发。选择「仅发送本轮」时仅计量和发送当前输入。超长首问会保留草稿，缩短后可再发。手动 `/compact` 仍可预览、应用和还原摘要。

## 验收范围

[安装测试源码](https://github.com/03PIE-Eve/Loom-AI-LLM/tree/4d5bfc5e72423b47700b912f75860e30e34ecfd3/tests/integration/start)使用临时工作台与合成资料。本批使用本机 qwen35-4b 文本服务。图片输入沿用第二批的真实模型验收记录。本批图片计量只使用模拟网关验证。

从固定提交构建的 UI 13 组、Session 23 项、Compaction 2 项测试均通过。下列 8 项安装联调全部通过。

| 用例 | 实际验证内容 |
| --- | --- |
| `start.package_upgrade` | 三次启动核对升级、禁用状态和配套包复用。卸载 Session 后重装，分别验证保留设置和移除工作区引用。不操作全局凭据 |
| `start.measured_attachments` | 三次启动验证默认关闭、授权重开与换模型撤销。两次计量与对应推理的消息完全一致，旧附件没有重发 |
| `start.retry` | 第二轮模拟失败，删除测试原件，拒绝后再次确认。新运行只发送原问题和原快照，保留当前草稿和上次失败记录 |
| `start.installed_vllm` | 超长首问被拒并保留草稿。长对话在 3584 / 4096 token 时生成摘要，还原后原始问答一致。停用 UI 后后台完成，停用压缩后仍可撤销授权。验证基础与增强问答、历史授权、原文留存和 4 KiB 节录边界 |
| `start.installed` | 缺少任一基础服务时隐藏抽屉入口，恢复后重新可用 |
| `start.file_panel` | 复核 PNG、PDF、Markdown、查找和文件版本变更 |
| `start.plan_review` | 三次启动验证计划审批与勾选进度，审批不触发自动执行 |
| `start.local_catalog` | 临时密钥和匿名刷新、全文搜索、定位和归档只读 |

后续检索技能、目录引用、差异审阅、周期任务、在线联装和完全卸载见[专项回归清单](ai-plugin-split.md)。本批未切换稳定通道。
