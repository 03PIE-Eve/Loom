# 「开始」页与八插件第五批预览

本批更新 UI、Session、LLM 和 Harness。开始页支持目录文字引用、资料快照回看和单轮文件差异审阅。短问答只需 LLM、UI 和 Session。安装前请阅读下方的卸载说明。

## 安装与更新

1. 使用独立的 Windows x64 测试环境，安装 [Loom 1.1.0 Preview 2](https://github.com/03PIE-Eve/Loom/releases/tag/v1.1.0-preview.2)。安装器沿用已有安装身份，可能覆盖旧版。原生包需要工作台契约 7，旧版 AI 的历史和配置不迁移。[中文语言包](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.3-preview.1)启用后需要重启。
2. 将下表前四个包的 `.pluginpkg` 放在同一目录并保留原名。在扩展管理中导入 LLM，核对必选的 UI、Session 以及默认勾选的 Compaction。可以取消安装压缩插件。
3. **从之前的预览版升级时，逐个更新 UI、Session、LLM 和已安装的 Harness。压缩插件使用下表的版本。** 安装器可复用版本范围内的配套包，单独导入 LLM 不会强制升级它们。工作台提示重启时，请重启后核对实际版本。
4. 进入「开始」页，打开会话抽屉。在模型设置中填写本机 vLLM 的模型 ID 和回环聊天地址。普通问答无需指定工作区文件夹。使用图片前确认模型实际支持图片输入。
5. 如需增强模式，另行安装 Agent 和 Harness。Files 和 Materials 按需安装。预览版通过各仓库的预发布页下载，稳定通道不会提示升级到预览版。

| 插件 | 版本 | 本批用途 |
| --- | --- | --- |
| LLM | [1.3.0 Preview 5](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v1.3.0-preview.5) | 本机模型网关、模型设置和计量 |
| UI | [0.10.0 Preview 5](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.10.0-preview.5) | 资料预览、单轮审阅、检索审批 |
| Session | [0.10.0 Preview 5](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.10.0-preview.5) | 快照校验、本地差异清单、按回执授权 |
| Compaction | [0.3.0 Preview 4](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.3.0-preview.4) | 上下文预算、摘要生成和复测 |
| Agent | [0.22.0 Preview 1](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.22.0-preview.1) | 任务编排 |
| Harness | [0.14.0 Preview 5](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.14.0-preview.5) | 执行、审批与扩展命中留存 |
| Files | [0.7.0 Preview 1](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.7.0-preview.1) | 工作区只读工具 |
| Materials | [0.2.0 Preview 1](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.2.0-preview.1) | 已选资料快照 |

[Contracts 2.9.0 Preview 5](https://github.com/03PIE-Eve/Loom-AI-Contracts/releases/tag/v2.9.0-preview.5) 仅用于开发和构建，包含目录引用、材料回看、本地文件审阅和检索留存的可选接口。

## 如何使用

- 选择工作区目录后，使用输入框中的引用菜单添加相对目录。模型收到输入框中的文字。目录引用不会授权读取或检索目录内容。资料快照可从会话回看，预览不会重发资料。
- 需要查看一次问答期间的工作区变化时，启用「记录本轮文件变更（仅本地）」。请先确认显示的根目录。扫描包括隐藏和忽略的文本文件，跳过 `.git`。本机比较前后快照，只读展示新增、修改、删除。差异在缓存释放或重启后只留清单。其他程序在同期造成的改动也会出现。
- 普通字面检索确认后，模型只接收受限片段。若扩展结果通过核验，可在本机打开其余位置。技能和目标检索不另存超出投影的命中。历史上旧版本已经写入的副本不会自动移除。
- **卸载说明**　当前 Harness 和 Agent 仍可能保留提醒、获准保存的文件副本、执行记录和检查点。仅移除工作区配置不能清除这些数据。请使用独立测试环境和合成资料。稳定版仍需验收完全卸载和正式在线联装。

## 验收记录

用四个基础包实际的 GitHub 仓库和预发布响应复核了仓库数字 ID、固定标签、描述文件及包摘要。正式在线入口拒绝预发布标签。将已核对的四包交给本地安装流程，默认四包一次提交、先装三个后补压缩、篡改拦截、回滚与复用均通过。正式在线安装还需要稳定标签和不可变的配套发布。

本批发布五个预发布标签和九个附件，分别校验标签对应的源提交、字节数和 SHA-256。LLM 包使用 [#56](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/56) 的固定构建。[#57](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/57) 仅补充安装测试。UI 17 项、Session 26 项、Harness 5 项组件测试全部通过。另对 LLM 做了三项定向验证，凭据删除仅用内存替身。

安装回归使用临时工作区。真实模型仅连接本机 WSL 的 `qwen35-4b`。请求内容及异常分支另用回环模拟服务检查。14 项中首轮通过 13 项。真实模型在提问步骤有一次应答未通过模式校验，保持原包、原断言和校验逻辑，单独复测完整 `start.installed_vllm` 通过。其余测试没有重跑。图片能力沿用第二批验收记录。

| 场景 | 已核对的行为 |
| --- | --- |
| `start.workspace_review` | 五包环境，三次启动。未授权时不采集，变更正文不进请求，重开只显示清单 |
| `start.references` | 八次启动。目录与普通文字区分，源文件移除后仍能回看已保存资料 |
| `start.search_retention` | 24 条命中仅前 20 条进入模型。重启后定位第 24 条，副本被篡改后退回已核验的 20 条 |
| `start.search_skill`、`start.goal_search` | 审批、撤销、工作区变化与冷启动。技能 21 条仅发送前 20 条，技能和目标都没有额外工件 |
| `start.periodic` | 四次启动跨两个到期点，各执行一次，重启不重播 |
| `start.installed_vllm` | 基础与增强问答、授权、取消、摘要、提问恢复、计划、团队、委派、工作流、预约、提醒与目标 |
| `start.installed`、`start.package_upgrade` | 服务缺失隐藏入口，安装升级、禁用状态、配套复用和普通卸载 |
| `start.measured_attachments`、`start.file_panel`、`start.plan_review`、`start.local_catalog`、`start.retry` | 附件范围、媒体预览、草案审批、模型发现、会话检索及重试 |

[专项进度与分仓 PR](ai-plugin-split.md) · [安装测试源码](https://github.com/03PIE-Eve/Loom-AI-LLM/tree/af4a87004098009633d5c301cfa72d36bd3399a1/tests/integration/start)
