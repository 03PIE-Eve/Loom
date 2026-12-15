# 「开始」页与八插件首批预览

首批预览可在独立的 Windows x64 环境试用。**安装器与旧版 Loom 使用同一安装身份，直接安装可能覆盖原有程序。** 本次不导入旧版会话或模型配置。请保留原有资料。稳定更新通道仍提供之前的正式版。

## 安装

1. 安装下表的 Loom 工作台。桌面、工作区扩展、运行日志已经随包提供。若需中文，安装下表语言包并重启。无需安装 SDK 或 Contracts。
2. 下载 LLM、UI、Session 和 Compaction 的 `.pluginpkg`，保持文件名不变并放在同一目录。在扩展管理中选择 LLM 包，核对配套列表后安装。短问答允许取消选装或停用 Compaction。
3. 从「开始」页的箭头进入会话，填写回环地址和本机模型名称。无需先指定文件夹。测试使用 `http://127.0.0.1:8000/v1/chat/completions` 上的 `qwen35-4b`。
4. 增强模式需要 Agent 和 Harness。在同一目录准备这两个包，选择 Agent。Files、Materials 另行选装。所有包均需来自同一预览批次。
5. 缺少 UI、LLM 或 Session 时，不显示箭头。停用 Harness 后可继续直接问答。会话默认打开新输入，从侧栏重开历史。

## 发布核验

2026-12-14 逐仓核对 GitHub 标签、提交、预览状态、文件大小与 SHA-256。共 14 个仓库，30 个附件。每个插件的发行清单为 `plugin-release.json`。工作台安装器 SHA-256 为 `ba80c60225b924520e8c200593916e16f7c1f086542ad32d1129c42f2f2af8cd`。

| 仓库与发布链接 | 标签 | 提交 | 附件数 |
| --- | --- | --- | ---: |
| [Loom](https://github.com/03PIE-Eve/Loom/releases/tag/v1.1.0-preview.1) | `v1.1.0-preview.1` | `2aae76f6b` | 5 |
| [Loom-AI-Agent](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.22.0-preview.1) | `v0.22.0-preview.1` | `0d120554d` | 2 |
| [Loom-AI-Compaction](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.1.0-preview.1) | `v0.1.0-preview.1` | `a8edbc56a` | 2 |
| [Loom-AI-Contracts](https://github.com/03PIE-Eve/Loom-AI-Contracts/releases/tag/v2.0.0-preview.1) | `v2.0.0-preview.1` | `b1695d04d` | 1 |
| [Loom-AI-Harness](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.13.0-preview.1) | `v0.13.0-preview.1` | `f4087f31f` | 2 |
| [Loom-AI-LLM](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v1.0.0-preview.1) | `v1.0.0-preview.1` | `39416f516` | 2 |
| [Loom-AI-Session](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.1.0-preview.1) | `v0.1.0-preview.1` | `b98aeab04` | 2 |
| [Loom-AI-Tool-Files](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.7.0-preview.1) | `v0.7.0-preview.1` | `6293604ba` | 2 |
| [Loom-AI-Tool-Materials](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.2.0-preview.1) | `v0.2.0-preview.1` | `c87b04ca7` | 2 |
| [Loom-AI-UI](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.1.0-preview.1) | `v0.1.0-preview.1` | `74ee7d002` | 2 |
| [Loom-Desktop-Ela](https://github.com/03PIE-Eve/Loom-Desktop-Ela/releases/tag/v1.1.0-preview.1) | `v1.1.0-preview.1` | `9ef571ad0` | 2 |
| [Loom-Language-zh-CN](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.3-preview.1) | `v1.0.3-preview.1` | `2c0b4ea3b` | 2 |
| [Loom-Runtime-Logs](https://github.com/03PIE-Eve/Loom-Runtime-Logs/releases/tag/v1.1.0-preview.1) | `v1.1.0-preview.1` | `b95876a11` | 2 |
| [Loom-Workspace-Extensions](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/releases/tag/v1.1.0-preview.1) | `v1.1.0-preview.1` | `a86cf63d1` | 2 |

## 已验证范围

在隔离工作台内安装上述插件，执行两轮直接问答和一轮 Wuwe Agent 问答，关闭并重启进程后从会话列表回看三轮结果。中文语言包通过安装、启用和重启验证。平台手动卸载选择清理配置的逻辑在隔离目录测试，保留历史库、文档与系统凭据。未在真实用户安装上执行卸载。

此预览仅覆盖第一批功能。[后续开发分支的增强回归](ai-plugin-split.md) 单独记录，不能据此推断预览版已含全部旧功能。
