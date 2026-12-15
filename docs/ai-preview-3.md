# 「开始」页与八插件第三批预览

**适用范围为独立的 Windows x64 测试环境。** 本批替换三个插件，工作台和压缩插件沿用第二批预览。Loom 1.1.0 安装器与旧版共用安装身份，可能覆盖原有安装。旧工作台契约的原生包需要重建，旧 LLM 历史和设置不迁移。

## 安装

1. 先安装 [Loom 1.1.0 Preview 2](https://github.com/03PIE-Eve/Loom/releases/tag/v1.1.0-preview.2)。已使用该版可跳过。可选的 [中文包](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.3-preview.1) 在启用后重启工作台。
2. 将下表前四项的 `.pluginpkg` 下载到同一目录，保持原文件名。在扩展管理中导入 LLM，核对配套清单。UI 和 Session 必需，Compaction 默认选中，可取消或单独停用。
3. 已有上一批预览时，请分别核对 LLM、UI 和 Session 的版本。安装器会复用满足依赖范围的现有包，只更新 LLM 可能仍使用旧 UI 或旧 Session。
4. 打开「开始」页抽屉，在模型设置中填写本机 vLLM 地址和模型 ID。未配置工作区文件夹也可问答。启用图片前先确认模型支持图片输入。
5. 增强模式另装 Agent 与 Harness。工作区和资料工具按需安装。试用版在 GitHub 预发布页提供，不通过稳定版检查更新推送。

| 插件 | 使用的版本 | 本批内容 |
| --- | --- | --- |
| LLM | [1.2.0 Preview 3](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v1.2.0-preview.3) | 临时密钥、已存凭据和匿名刷新独立处理 |
| UI | [0.5.0 Preview 3](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.5.0-preview.3) | 搜索历史、计划审核、只读工件和模型列表交互 |
| Session | [0.5.0 Preview 3](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.5.0-preview.3) | 检索与定位、计划决定持久化、留存授权和节录复核 |
| Compaction | [0.2.0 Preview 2](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.2.0-preview.2) | 可选压缩 |
| Agent | [0.22.0 Preview 1](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.22.0-preview.1) | 任务编排 |
| Harness | [0.13.0 Preview 1](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.13.0-preview.1) | 执行与授权 |
| Files | [0.7.0 Preview 1](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.7.0-preview.1) | 工作区只读工具 |
| Materials | [0.2.0 Preview 1](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.2.0-preview.1) | 已选资料快照 |

[Contracts 2.4.0 Preview 3](https://github.com/03PIE-Eve/Loom-AI-Contracts/releases/tag/v2.4.0-preview.3) 仅供开发构建。新增四个可选接口，原有会话和网关服务的布局保持不变。

## 验证记录

从各仓固定提交重新构建，界面 11 组、会话 21 项、网关和模型目录 2 项定向测试通过。安装联调 5 项通过，使用工作台契约 7、临时工作区和本机 qwen35-4b。模型目录测试使用合成密钥和临时回环服务。见[安装测试入口](https://github.com/03PIE-Eve/Loom-AI-LLM/tree/594eacc14b6d8df4d5fa887ac940857781fe10e4/tests/integration/start)。

| 测试 | 实测结果 |
| --- | --- |
| `start.installed` | 缺少任一必需服务时隐藏会话入口，重新启用后恢复 |
| `start.local_catalog` | 两次模型列表刷新，三轮合成问答。索引开关按历史库保留，短词回退，定位第二轮提问，已归档命中只读。检索没有新增模型请求 |
| `start.plan_review` | 三次启动只在生成两份草案时调用模型。拒绝、批准和勾选进度均可重开，批准不自动执行 |
| `start.file_panel` | 复核 PNG、PDF、Markdown、查找与文件变更，预览不写入历史，只有确认后的文件版本发往模型 |
| `start.installed_vllm` | 短会话、增强问答、历史授权、工作区原文单独留存与重开均通过。节录按 UTF-8 限制为 4096 字节，4097 字节被拒绝 |

这些是本批实际验证的场景。原任务重试、按模型设置压缩、检索技能、目录引用与差异审阅、在线联装和完整卸载等仍在[专项回归清单](ai-plugin-split.md)中。稳定通道继续保留原版本。
