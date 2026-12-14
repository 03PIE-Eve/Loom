# 「开始」页与八插件第六批预览

本批更新 Session、Agent、Harness 和开发 SDK。用户手动卸载时可以选择删除对应插件的本机数据。停用、更新和普通卸载保留数据。短问答仍只需 UI、Session 和 LLM。

## 安装与更新

1. 使用独立的 Windows x64 测试环境，安装 [Loom 1.1.0 Preview 2](https://github.com/03PIE-Eve/Loom/releases/tag/v1.1.0-preview.2)。安装器沿用已有安装身份，可能覆盖旧版。原生包需要工作台契约 7，旧版 AI 的历史和配置不迁移。[中文语言包](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.3-preview.1)启用后需要重启。
2. 将下表前四个包的 `.pluginpkg` 放在同一目录并保留原名。在扩展管理中导入 LLM，核对必选的 UI、Session 以及默认勾选的 Compaction。可以取消安装压缩插件。
3. **从之前的预览版升级时，从第五批逐个更新 Session 和已安装的 Agent、Harness。其他插件保持下表的版本。** 安装器可复用版本范围内的配套包，单独导入 LLM 不会强制升级它们。工作台提示重启时，请重启后核对实际版本。
4. 进入「开始」页，打开会话抽屉。在模型设置中填写本机 vLLM 的模型 ID 和回环聊天地址。普通问答无需指定工作区文件夹。使用图片前确认模型实际支持图片输入。
5. 如需增强模式，另行安装 Agent 和 Harness。Files 和 Materials 按需安装。预览版通过各仓库的预发布页下载，稳定通道不会提示升级到预览版。

| 插件 | 版本 | 本批用途 |
| --- | --- | --- |
| LLM | [1.3.0 Preview 5](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v1.3.0-preview.5) | 本机模型网关、模型设置和计量 |
| UI | [0.10.0 Preview 5](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.10.0-preview.5) | 资料预览、单轮审阅、检索审批 |
| Session | [0.10.1 Preview 6](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.10.1-preview.6) | 历史库和本机目录核验 |
| Compaction | [0.3.0 Preview 4](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.3.0-preview.4) | 上下文预算、摘要生成和复测 |
| Agent | [0.23.0 Preview 6](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.23.0-preview.6) | 任务编排和检查点清理 |
| Harness | [0.15.0 Preview 6](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.15.0-preview.6) | 执行、审批、工件和日程清理 |
| Files | [0.7.0 Preview 1](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.7.0-preview.1) | 工作区只读工具 |
| Materials | [0.2.0 Preview 1](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.2.0-preview.1) | 已选资料快照 |

构建本批源码需使用[第六批 Windows SDK](https://github.com/03PIE-Eve/Loom/releases/tag/v1.1.0-preview.6) 和 [Contracts 2.9](https://github.com/03PIE-Eve/Loom-AI-Contracts/releases/tag/v2.9.0-preview.5)。SDK 新增文件句柄工具，插件自行判定数据归属。运行时仍为工作台契约 7。本批平台附件仅有 SDK 和摘要，普通用户沿用上面的 Preview 2 安装器。

## 手动卸载

在扩展管理中选择已安装的插件，点击「卸载」。需要清空时选择删除本机数据的选项，核对影响的工作区再确认。保留数据、移除工作区引用和删除本机数据的作用范围不同。只移除工作区引用时，插件私有数据可能在重装后再次出现。

| 范围 | 本批验收 |
| --- | --- |
| UI | 核对当前和离线工作区实例、索引偏好与重装默认状态。配置锁冲突时，卸载被阻止，原实例得到恢复 |
| Session | 检查默认历史、以前选过和当前配置的历史库标识，并清除已确认归属的数据库、附属文件及位置记录 |
| Agent | 清理资料工作流及模板检查点、委派和团队回执、可确认属于 Loom 的问询记录。保留自定义技能与原始文件 |
| Harness | 核对动作回执、检索与原文副本、提醒、单次及周期预约。删除受控数据，保留来源文件和无关文档 |
| Files、Materials | 作为只读依赖。卸载后的工作区源文件不受影响 |

**范围与风险**　各插件独立卸载。删除会话不会自动删除其他插件的私有数据。Agent 和 Harness 检查默认目录及平台本次提供的实例配置指向的目录，无法发现此前已从所有配置移除的自定义目录。空目录和无关文件保留。文件占用、重定向、硬链接、损坏或无法确认归属的数据可能阻止清理。先关闭占用，再按提示检查和重试。Windows 不能保证多个文件删除整体回滚，发生系统错误时部分已核验文件可能已经移除。

## 验收记录

- 平台及 SDK 6 项定向测试通过。对照安装目录及工具链元数据逐项核验了 SDK 归档的 155 个文件。
- Agent 44 项、Session 26 项、Harness 6 项组件测试通过。15 项安装测试一次通过，其中 `start.installed_vllm` 仅连接本机 WSL 的 `qwen35-4b`。
- `start.installed_purge` 在临时用户目录装入 UI、Session、Agent、Harness、Files、Materials 六包，使用真实扩展管理服务和内存模型。复核工作区引用、完全卸载、重装、文件占用、合成原件保留及子进程退出后的清理。
- 该用例没有安装 LLM，也没有操作真实 Windows 凭据或系统卸载器。网关的删除路径另用内存替身校验。正式在线安装和其余旧功能回归继续进行，稳定通道尚未切换。

[专项进度及 PR](ai-plugin-split.md) · [安装验收源码](https://github.com/03PIE-Eve/Loom-AI-LLM/tree/622666f1294d35113169df29fd6fad8eea008af9/tests/integration/start)
