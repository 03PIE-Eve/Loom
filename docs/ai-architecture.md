# Loom AI 的八个插件

**适用范围**　Loom 2.1.0、工作台契约 8。八个插件构成可独立安装的 AI 套件。另有第九个[可选能力桥](ai-platform-bridge.md)。工作台安装器只附带桌面、扩展管理器和日志。[版本矩阵](ai-implementation.md) · [组合验收](ai-p2-acceptance.md)

## 一条消息经过哪里

1. Ela 绘制「开始」页和动画。UI 绑定当前工作区的会话服务、模型设置、命令与开始页服务，发布受管视图。缺少必要能力时只显示插件列表和动画，入口没有箭头或可点击区域。
2. 用户提交后，Session 校验会话、资料、目标模型与许可，创建任务和运行记录。直接问答经 LLM 调用已选模型。短问答只需 UI、Session 和 LLM，无需 Agent、Harness、压缩或工作区文件夹。
3. 需要压缩时，Session 准备经授权的内容，Compaction 通过模型网关测量和生成候选摘要。Session 决定是否提交摘要，保留原始消息。停用压缩后可继续短问答，超出预算时需缩短输入或开启新会话。
4. 用户选择增强模式时，Agent 使用 Wuwe 编排步骤。涉及工具的动作由 Harness 复核授权后派发，工具按实际授权范围执行。审批在 UI 中呈现，原运行核对回执后继续。
5. Session 提交公开消息、任务终态和用量。UI 可以解除订阅和重新绑定。重建视图只恢复显示，不重新发送消息、重放工具调用或批准原请求。

## 各仓维护什么

| 运行时插件 | 负责 | 交接边界 |
| --- | --- | --- |
| [UI](https://github.com/03PIE-Eve/Loom-AI-UI) | 抽屉、输入、消息、附件引用、审批和报告呈现 | 向桌面贡献视图，任务由 Session 持有 |
| [LLM](https://github.com/03PIE-Eve/Loom-AI-LLM) | 模型发现、设置、凭据、计量、请求、流式输出和取消 | 向调用方返回结果与用量，不创建页面或保存会话 |
| [Session](https://github.com/03PIE-Eve/Loom-AI-Session) | 工作区与会话关联、历史、任务、授权上下文、摘要和重开恢复 | 独占历史库写入，界面只通过服务读写 |
| [Compaction](https://github.com/03PIE-Eve/Loom-AI-Compaction) | 计量、压缩策略和候选摘要 | 单独停用时不删除原文或已提交摘要 |
| [Agent](https://github.com/03PIE-Eve/Loom-AI-Agent) | Wuwe 回合、技能、团队任务、计划及工作流 | 通过业务端口请求推理与动作，不直接取得模型凭据 |
| [Harness](https://github.com/03PIE-Eve/Loom-AI-Harness) | 动作授权、执行预算、取消、工具派发、回执与调度 | 核对本次运行及工具代次，持有执行事实 |
| [Materials](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials) | 读取本次已授权的文本或 Markdown 快照 | 只消费指定快照，无目录遍历能力 |
| [Files](https://github.com/03PIE-Eve/Loom-AI-Tool-Files) | 工作区浏览、查找、只读比较以及文本、Markdown、图片和 PDF 预览 | 文件面板由 Files 提供，用户选取后仍需核对摘要及发送授权 |

[AI Contracts](https://github.com/03PIE-Eve/Loom-AI-Contracts) 只提供构建接口。[Desktop Ela](https://github.com/03PIE-Eve/Loom-Desktop-Ela) 管理开始页、动画和控件寿命。二者均不计入八个 AI 插件。业务仓从已安装的 SDK 和接口包构建，不依赖相邻仓库的私有文件。

### 第九个插件何时参与

[Capability Bridge](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge) 同时消费 AI 与平台公开契约。用户选择「调用平台能力」后，Session 固定本轮可用的工具，Agent 通过 Wuwe 发起动作，Harness 登记并防止重复执行。桥用本工作区的真实身份向 P1 申请批准。执行完成后，用户再决定是否把允许分享的结果字段发送给模型。撤下桥只撤销这条路径。材料、文件、会话和模型仍由各自的插件管理。

## 安装、停用与更新

- LLM 的配套清单列出必需的 UI 和 Session，默认勾选可取消的 Compaction。Agent 配套 Harness。Materials 和 Files 独立选择。[配套安装规则](ai-plugin-installation.md)
- 运行时以服务就绪和视图发布为准。缺少任一基础插件时收回会话入口。缺少增强能力时保留直接问答。[开始页场景](ai07-start-page-ui.md)
- 关闭页面、停用实例、卸载安装包和删除数据有不同的结果。普通卸载保留业务数据。用户明确选择完全卸载时，各插件只清理可证明归属的数据。[数据清理边界](adr/0002-native-data-removal.md)
- 本批九个原生包均为 `restartOnly`，重启后按新的安装版本运行。只有满足[宿主换版条件](independent-host.md)且完成业务验证的插件才能按已验证范围声明在线更新。

[与 dsh 的能力对照](ai-dsh-capabilities.md) · [后续独立扩展](ai05-extension-backlog.md) · [平台专项](mk-implementation.md)
