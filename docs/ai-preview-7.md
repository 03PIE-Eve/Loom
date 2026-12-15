# 「开始」页与八插件第七批预览

本批同时更新 UI、Session。开始页会话可以查看交付物、切换只读子角色并定位原回答。执行文字技能前可查版本和资料范围。资料摘要中断后可由用户重试原任务。

## 安装与更新

1. 使用独立的 Windows x64 测试环境，安装 [Loom 1.1.0 Preview 2](https://github.com/03PIE-Eve/Loom/releases/tag/v1.1.0-preview.2)。安装器沿用已有安装身份，可能覆盖旧版。原生包需要工作台契约 7，旧版 AI 的历史和配置不迁移。[中文语言包](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.3-preview.1)启用后需要重启。
2. 将下表前四个包的 `.pluginpkg` 放在同一目录并保留原名。在扩展管理中导入 LLM，核对必选的 UI、Session 以及默认勾选的 Compaction。可以取消安装压缩插件。
3. **从第六批升级时，请同时更新 UI 和 Session 到 0.11.0。** 安装器可复用版本范围内的配套包，单独导入 LLM 不会强制升级它们。工作台提示重启时，请重启后核对实际版本。
4. 进入「开始」页，打开会话抽屉。在模型设置中填写本机 vLLM 的模型 ID 和回环聊天地址。普通问答无需指定工作区文件夹。使用图片前确认模型实际支持图片输入。
5. 如需增强模式，另行安装 Agent 和 Harness。Files 和 Materials 按需安装。预览版通过各仓库的预发布页下载，稳定通道不会提示升级到预览版。

| 插件 | 版本 | 本批用途 |
| --- | --- | --- |
| LLM | [1.3.0 Preview 5](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v1.3.0-preview.5) | 本机模型网关、模型设置和计量 |
| UI | [0.11.0 Preview 7](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.11.0-preview.7) | 交付物、子角色和技能范围 |
| Session | [0.11.0 Preview 7](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.11.0-preview.7) | 恢复核准资料的工作流、团队状态和诊断 |
| Compaction | [0.3.0 Preview 4](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.3.0-preview.4) | 上下文预算、摘要生成和复测 |
| Agent | [0.23.0 Preview 6](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.23.0-preview.6) | 任务编排和检查点清理 |
| Harness | [0.15.0 Preview 6](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.15.0-preview.6) | 执行、审批、工件和日程清理 |
| Files | [0.7.0 Preview 1](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.7.0-preview.1) | 工作区只读工具 |
| Materials | [0.2.0 Preview 1](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.2.0-preview.1) | 已选资料快照 |

构建本批源码需使用[第六批 Windows SDK](https://github.com/03PIE-Eve/Loom/releases/tag/v1.1.0-preview.6) 和 [Contracts 2.9](https://github.com/03PIE-Eve/Loom-AI-Contracts/releases/tag/v2.9.0-preview.5)。运行时仍为工作台契约 7。本批发布两份插件包和各自的发行清单。手动卸载的范围和局限沿用[第六批说明](ai-preview-6.md)。

## 操作与验收

- 在会话中打开交付物列表，筛选计划、报告或资料摘要，查看和导出结果。选择委派或团队角色可回到对应父回答。回看不启动第二次任务。
- 文字技能列出所选版本及传给模型的范围。未发送的附件留在草稿中。安装测试用同名的两个合成技能版本跨三次启动核对七条请求，覆盖手动选择、自动选技、直接回答、错误的多次选择、移除技能和停用增强服务。
- 已批准读取的资料摘要中断后，在原会话确认重试。服务会核对任务、批准记录、快照与原工具回执。测试先删除合成原件，损坏回执时确认没有新请求，还原回执后才完成摘要。同一任务累计三次运行、一次读取，冷启动不自动重放。
- 有运行日志插件时，通过关联码核对开始和结束状态，不记录对话原文。没有输出服务时基本问答仍然可用。

UI 19 项、Session 27 项组件测试通过。18 项安装测试一次通过。实际问答、交付物查看及导出等使用本机 WSL 的 `qwen35-4b`。受控中断、技能选择和诊断使用回环模拟服务。卸载只在临时工作台测试六个插件和内存模型，未操作用户凭据和正式安装。

## 已知限制

1. 团队运行中停用 Agent，已结算的角色仍可查看，进行中的角色可能显示为已取消。任务停止原因记录为中断。
2. 自动压缩准备期间还不能通过停止按钮取消。当轮模型开始生成后可正常停止。
3. 图片输入与复用沿用第二批实测记录。本批未再切换本机模型。正式在线配套安装、其余旧行为复核和稳定版切换仍在进行。

[专项进度及 PR](ai-plugin-split.md) · [安装验收源码](https://github.com/03PIE-Eve/Loom-AI-LLM/tree/43398aa4ea43ed44d8c5866081cbd14d572925b5/tests/integration/start)
