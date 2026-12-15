# 「开始」页与八插件第八批预览

本批更新 UI 和 Session 到 0.11.1，提供询问历史、自动压缩中止、团队任务中断修复和取消导出后的路径撤销。其他六个安装包保持原版本。

## 安装与更新

1. 使用独立的 Windows x64 测试环境，安装 [Loom 1.1.0 Preview 2](https://github.com/03PIE-Eve/Loom/releases/tag/v1.1.0-preview.2)。安装器沿用已有安装身份，可能覆盖旧版。原生包需要工作台契约 7，旧版 AI 的历史和配置不迁移。[中文语言包](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.3-preview.1)启用后需要重启。
2. 将下表前四个包的 `.pluginpkg` 放在同一目录并保留原名。在扩展管理中导入 LLM，核对必选的 UI、Session 以及默认勾选的 Compaction。可以取消安装压缩插件。
3. **从第七批升级时，请同时更新 UI 和 Session 到 0.11.1。** 安装器可复用版本范围内的配套包，单独导入 LLM 不会强制升级它们。工作台提示重启时，请重启后核对实际版本。
4. 进入「开始」页，打开会话抽屉。在模型设置中填写本机 vLLM 的模型 ID 和回环聊天地址。普通问答无需指定工作区文件夹。使用图片前确认模型实际支持图片输入。
5. 如需增强模式，另行安装 Agent 和 Harness。Files 和 Materials 按需安装。预览版通过各仓库的预发布页下载，稳定通道不会提示升级到预览版。

| 插件 | 版本 | 本批用途 |
| --- | --- | --- |
| LLM | [1.3.0 Preview 5](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v1.3.0-preview.5) | 本机模型网关、模型设置和计量 |
| UI | [0.11.1 Preview 8](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.11.1-preview.8) | 交付物、子角色和技能范围 |
| Session | [0.11.1 Preview 8](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.11.1-preview.8) | 恢复核准资料的工作流、团队状态和诊断 |
| Compaction | [0.3.0 Preview 4](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.3.0-preview.4) | 上下文预算、摘要生成和复测 |
| Agent | [0.23.0 Preview 6](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.23.0-preview.6) | 任务编排和检查点清理 |
| Harness | [0.15.0 Preview 6](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.15.0-preview.6) | 执行、审批、工件和日程清理 |
| Files | [0.7.0 Preview 1](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.7.0-preview.1) | 工作区只读工具 |
| Materials | [0.2.0 Preview 1](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.2.0-preview.1) | 已选资料快照 |

构建本批源码需使用[第六批 Windows SDK](https://github.com/03PIE-Eve/Loom/releases/tag/v1.1.0-preview.6) 和 [Contracts 2.10](https://github.com/03PIE-Eve/Loom-AI-Contracts/releases/tag/v2.10.0-preview.8)。运行时仍为工作台契约 7。本批发布两份插件包和各自的发行清单，另提供 Contracts 接口源码。手动卸载的范围和局限沿用[第六批说明](ai-preview-6.md)。

## 本批验收

UI 19 项和 Session 27 项组件测试通过。29 项安装验收首轮通过 26 项。目录折叠在首轮发生一次超时，另两项在 Windows 临时路径别名核验时提前退出。短路径复测三项均通过。规范化临时目录后，这三项在默认目录连续通过三轮，随后完整复跑 29 项全部通过。目录超时未能再次复现。

| 场景 | 结果与证据范围 |
| --- | --- |
| 普通问答与历史 | 两个默认工作区和一个指定目录各有独立数据库。三次冷启动不重发。真实问答用本机 WSL 的 `qwen35-4b` |
| 会话目录与报告 | 平铺、按工作区和目录树视图，移动、手动排序和重开通过。取消文件选择后即使收到旧路径也不会写入 PDF 或 Markdown。中文报告实测三页 95 项，检查了可见内容和页边距。部分提取器不裁剪不可见文字，可能重复读取页边界的一行 |
| 压缩与上下文 | 回环模拟覆盖五次启动、增量摘要、复用及生成时停止，取消后草稿和已保存原文保持不变。另由测试 Agent 校验上下文预算、最早一轮裁剪、伪造及重复凭据拒绝 |
| 提问、团队与模板 | 多批询问沿用原任务，历史批次只读。主动停止、停用 Agent、局部失败分别验证。模板中断后仅补未完成阶段，撤销预约和改模型后不自动运行。26 个隔离子进程使用合成回复 |
| 文件及目标 | 本机模型选择检索工具，核对实际调用编号、授权、路径和回执。通配符和正则各 24 个命中只向模型呈现 20 个。真实目标会话申请暂停，提交报告后由用户恢复 |
| 卸载 | 扩展管理在临时目录运行六包卸载回归。平台 21 项测试通过，另三次验证被占用或重定向的配置目录会阻止删除。此平台修复见 [Loom #97](https://github.com/03PIE-Eve/Loom/pull/97)，未包含在 Preview 2 安装器内 |

## 使用边界

本批不更新安装器。预览版与同版本正式版之间不会自动提示更新。以最终发行记录中的 SHA-256 判断是否需要手动更新。图像输入及历史重用沿用第二批的真实验收，当前本机模型为文本配置。没有删除真实用户的历史、工作区或系统凭据。真实安装器升级、交互卸载及 GitHub 正式联装需要独立核验。

[专项进度及 PR](ai-plugin-split.md) · [安装验收源码](https://github.com/03PIE-Eve/Loom-AI-LLM/tree/3a289c4e29dac0b39ea6e36d01e512f39419162a/tests/integration/start)
