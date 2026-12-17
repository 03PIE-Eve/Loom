# AI-07 至 AI-16 · 八插件拆分记录（Loom 1.1.0）

2026-12-15 已完成八个 AI 插件的独立发布和基础组合联装。本页保留当时的工作台验收与各仓 PR，用于定位变更及选择回归用例。当前职责见[八插件架构](ai-architecture.md)，新工作台适配见[契约 8 计划](ai-implementation.md)。

[1.1.0 正式包及摘要](ai-1.1.0.md#各仓库的正式包) · [原拆分顺序和八批预览记录](https://github.com/03PIE-Eve/Loom/blob/v2.0.0/docs/ai-plugin-split.md) · [专项 PR 索引](#专项-pr-索引)

## 1.1.0 工作台验收

在独立配置目录使用工作台实际桌面与扩展管理 DLL 导入本地安装包，使用本机 WSL 模型。先安装 LLM 和三个配套包，禁用压缩后连续问答两轮。随后安装 Files、Materials 和配套 Harness 的 Agent，验证第三轮由 Agent 返回。停用 Harness 后保留基础入口。依次停用和重新启用 UI、Session、LLM，确认箭头消失并恢复。关闭宿主后启动另一进程，从侧栏重开会话，三轮均可回看。

该记录仅对应上述场景。执行脚本、测试参数与前置条件见 [安装测试](https://github.com/03PIE-Eve/Loom-AI-LLM/tree/8cf3ebf064f4e1986c7d31759be38db44cdb2558/tests/integration/start)。

## 专项 PR 索引

第三至第八批由 `03pie` 提交，`03PIE-Eve` 记录自动审查结论并保留合并提交。Contracts、Session、UI 与 Compaction 分别合入各自的 `main`。LLM、Agent 和 Harness 增量先合入工作台契约 7 专项分支，随 [Agent #15](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/15)、[LLM #50](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/50) 和 [Harness #7](https://github.com/03PIE-Eve/Loom-AI-Harness/pull/7) 统一切换。

| 能力 | Contracts | Session | UI | LLM 专项分支 |
| --- | --- | --- | --- | --- |
| 只读原文留存和单次节录 | [#1](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/1) | [#1](https://github.com/03PIE-Eve/Loom-AI-Session/pull/1) | [#1](https://github.com/03PIE-Eve/Loom-AI-UI/pull/1) | [联调提交](https://github.com/03PIE-Eve/Loom-AI-LLM/commit/3dffdcaa1afe9f4f9019c95489f96f81e47e53b0) |
| 计划审核与只读预览验收 | [#2](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/2) | [#2](https://github.com/03PIE-Eve/Loom-AI-Session/pull/2) | [#2](https://github.com/03PIE-Eve/Loom-AI-UI/pull/2) | [#51](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/51) |
| 会话检索和模型发现 | [#3](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/3) | [#3](https://github.com/03PIE-Eve/Loom-AI-Session/pull/3) | [#3](https://github.com/03PIE-Eve/Loom-AI-UI/pull/3) | [#52](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/52) |
| 原任务重试和配套升级验收 | [#4](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/4) | [#4](https://github.com/03PIE-Eve/Loom-AI-Session/pull/4) | [#4](https://github.com/03PIE-Eve/Loom-AI-UI/pull/4) | [#53](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/53) |
| 自动压缩授权和[压缩计量 #1](https://github.com/03PIE-Eve/Loom-AI-Compaction/pull/1) | [#5](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/5) | [#5](https://github.com/03PIE-Eve/Loom-AI-Session/pull/5) | [#5](https://github.com/03PIE-Eve/Loom-AI-UI/pull/5) | [#54](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/54) |
| 检索技能、目标审批和周期执行 | [#6](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/6) | [#6](https://github.com/03PIE-Eve/Loom-AI-Session/pull/6) | [#6](https://github.com/03PIE-Eve/Loom-AI-UI/pull/6) | [#55](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/55) |
| 目录引用、资料快照和网关清理隔离测试 | [#7](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/7) | [#7](https://github.com/03PIE-Eve/Loom-AI-Session/pull/7) | [#7](https://github.com/03PIE-Eve/Loom-AI-UI/pull/7) | [#56](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/56) |
| 文件审阅与[检索留存授权 #8](https://github.com/03PIE-Eve/Loom-AI-Harness/pull/8) | [#8](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/8) | [#8](https://github.com/03PIE-Eve/Loom-AI-Session/pull/8) | [#8](https://github.com/03PIE-Eve/Loom-AI-UI/pull/8) | [#57](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/57) |

第六批包含 [Loom SDK #94](https://github.com/03PIE-Eve/Loom/pull/94)、[Session #9](https://github.com/03PIE-Eve/Loom-AI-Session/pull/9)、[Agent #16](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/16)、[Harness #9](https://github.com/03PIE-Eve/Loom-AI-Harness/pull/9) 和 [LLM 安装验收 #58](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/58)。

第七批包含 [Session #10](https://github.com/03PIE-Eve/Loom-AI-Session/pull/10)、[UI #9](https://github.com/03PIE-Eve/Loom-AI-UI/pull/9) 和 [LLM 安装验收 #59](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/59)。额外验收发现并在第八批修复了两处行为，分别是 Agent 退役显示为用户取消、自动压缩准备期无法点击停止。详情见[验收记录](https://github.com/03PIE-Eve/Loom/blob/v1.1.0/docs/ai-preview-7.md)。

第八批包含 [Contracts #9](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/9)、[Session #11](https://github.com/03PIE-Eve/Loom-AI-Session/pull/11)、[UI #10](https://github.com/03PIE-Eve/Loom-AI-UI/pull/10)、[LLM 安装验收 #60](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/60) 及平台配置清理 [Loom #97](https://github.com/03PIE-Eve/Loom/pull/97)。[复测记录](https://github.com/03PIE-Eve/Loom/blob/v1.1.0/docs/ai-preview-8.md)区分真实推理、合成回环、隔离卸载和未核验项目。

### 工作台契约切换

下列插件保留原草稿提交，由 `03pie` 发起合入 `main` 的 PR，`03PIE-Eve` 记录自动审查并保留合并提交。旧草稿和正式 PR 包含相同改动，不能重复计算。[Loom #98](https://github.com/03PIE-Eve/Loom/pull/98) 承接 [#84](https://github.com/03PIE-Eve/Loom/pull/84)，合入时保留官网同期更新。[Runtime Logs #3](https://github.com/03PIE-Eve/Loom-Runtime-Logs/pull/3) 补齐正式包发行说明。

| 仓库 | 初始草稿 | 主分支 PR | 范围 |
| --- | --- | --- | --- |
| Loom-Desktop-Ela | [#5](https://github.com/03PIE-Eve/Loom-Desktop-Ela/pull/5) | [#6](https://github.com/03PIE-Eve/Loom-Desktop-Ela/pull/6) | 将概述改为开始页并接入可选会话视图 |
| Loom-Workspace-Extensions | [#3](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/pull/3) | [#4](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/pull/4) | 在安装预览中解析、复核和提交配套包 |
| Loom-Language-zh-CN | [#3](https://github.com/03PIE-Eve/Loom-Language-zh-CN/pull/3) | [#4](https://github.com/03PIE-Eve/Loom-Language-zh-CN/pull/4) | 更新开始页、配套安装与错误提示翻译 |
| Loom-Runtime-Logs | [#1](https://github.com/03PIE-Eve/Loom-Runtime-Logs/pull/1) | [#2](https://github.com/03PIE-Eve/Loom-Runtime-Logs/pull/2) | 按工作台契约 7 重建运行日志服务 |
| Loom-AI-Agent | [#15](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/15) | [#17](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/17) | 以独立契约构建 Wuwe Agent，配套安装 Harness |
| Loom-AI-Harness | [#7](https://github.com/03PIE-Eve/Loom-AI-Harness/pull/7) | [#10](https://github.com/03PIE-Eve/Loom-AI-Harness/pull/10) | 按工作台契约 7 独立构建和发布 Harness |
| Loom-AI-Tool-Files | [#1](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/pull/1) | [#2](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/pull/2) | 将只读 Files 接入独立业务契约与发行清单 |
| Loom-AI-Tool-Materials | [#1](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/pull/1) | [#2](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/pull/2) | 按工作台契约 7 构建不可变资料工具 |
| Loom-AI-LLM | [#50](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/50) | [#61](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/61) | 将 LLM 拆分为模型网关并迁移真实宿主验收 |

新建的 [UI](https://github.com/03PIE-Eve/Loom-AI-UI)、[Session](https://github.com/03PIE-Eve/Loom-AI-Session)、[Compaction](https://github.com/03PIE-Eve/Loom-AI-Compaction) 和 [Contracts](https://github.com/03PIE-Eve/Loom-AI-Contracts) 通过 `main` 初始化，按上述增量 PR 独立审查和发布。
