# P2 · AI 调用平台能力的桥接方案

[契约 9 组合](ai-2.2-release.md)为 Loom 2.2.0、Platform 0.2.0 与 Capability Bridge 0.2.0。[桥 0.1.0](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/releases/tag/v0.1.0) 仅用于 [Loom 2.1.0 和 Platform 0.1.0 的契约 8 组合](ai-p2-acceptance.md)。同一普通业务端点可供桌面、脚本和 AI 使用。卸下桥时，文档与[原有八插件](ai-architecture.md)仍可独立工作。

## 依赖方向

AI 侧独立发布 `Loom-AI-Capability-Bridge`。只有桥需要同时链接 `LoomAi::Contracts` 和 `Loom::Contracts`。若将目录与授权直接接入会话根实例，撤下平台服务可能连带结束会话。若把模型协议放进平台服务，通用平台就要跟随 AI 工具协议发版。

~~~text
UI → Session → LLM
     Session → Compaction → LLM
     Session → Agent → Harness → Bridge → Capability → 业务 Endpoint
                                 Bridge → Consent
                                          Capability → Permission
                                          Capability → Task（仅 Tracked）
~~~

普通业务持有 Endpoint，独立发布者按需连接目录。Harness 用可撤销子实例绑定桥，Session 和 Agent 只在可选子实例中绑定运行工具端口。新能力等下一轮再公开，旧绑定退役立即停止接单。异步调用通过 `ServiceRef::invoke` 持有租约直至真实结算。

## 如何使用

1. 先按[配套说明](ai-plugin-installation.md)安装基础问答与 Agent、Harness。给会话和动作日志设置独立目录。选择支持工具调用的本机模型。
2. 安装平台服务和实际提供业务能力的插件。导入桥，按[实例配置示例](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge#启用)开放具体版本的能力。默认列表为空。测试业务 `document.stats`、`document.export` 只在文档样例中提供。
3. 在开始页选择「调用平台能力」。用户先审批完整参数，再审阅待发给模型的内容。每轮至多一次业务动作，第二次模型调用只能总结结果。拒绝分享时已完成的业务仍然生效。未能确认结果时先核对实际业务，避免重复写入。

## 五项 P1 服务

契约 9 的桥使用 [Platform Contracts 1.2.0](https://github.com/03PIE-Eve/Loom-Platform-Contracts/blob/v1.2.0/include/loom_platform/contracts.hpp) 和 [Platform 0.2.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.0)。按需导入已核对摘要的服务包。直接能力只需 Permission、Capability 及业务发布者。

| 服务 | 责任边界 | 退出时 |
| --- | --- | --- |
| Capability | `list` 发现，`prepare` 生成审阅内容，`call` 执行。用发布修订区分同名同版本的新一代 | 旧工具不可调用，保留直接问答与专用材料工具 |
| Permission | 桥向 `Consent` 申请一次批准，目录通过 `Permission` 核销。Harness 负责运行范围、预算与防重 | 平台动作停止接单，不能复用 AI 历史答复 |
| Task | `Tracked` 发布者依赖任务服务。目录建立任务，桥通过 `whenServices` 子实例查询进度和请求取消 | 受管能力退出候选，桥的根实例保留。`Direct` 仍可异步执行，模型流与会话任务归原所有者 |
| Storage | 仅验证工具显示偏好等短事务。模块与插件共用的命名空间内再以工作区区分键，偏好不授予执行权 | 停用偏好功能。Session 历史、Harness 日志与 LLM 凭据不迁移、不双写 |
| Observability | 用操作编号关联阶段与 AI 动作。只查询脱敏记录，最近 512 条内存事件不足以持久回放 | 停止提供追踪，不能改变执行结果 |

## 复用与删除

[历史 C++ 原型](https://github.com/03PIE-Eve/Loom-Platform/blob/v0.1.0/src/ai_bridge.cpp)通过 `LOOM_BUILD_AI_BRIDGE` 可选编译。五个原生发行包中不含此桥。新仓沿用工具命名、字段到 JSON Schema 的映射和原桥的行为测试。筛选读取结构化 `Registration`，模型仅看到名称、描述和参数。

桥仓从已安装的公开契约构建。新仓验证通过后，[平台 PR #4](https://github.com/03PIE-Eve/Loom-Platform/pull/4)删除了旧目标、私有实现和验证脚本的旧选项。七项无桥服务回归和无 AI 原生业务场景均通过。

## AI 端口

[公开定义](https://github.com/03PIE-Eve/Loom-AI-Contracts/blob/main/include/loom_ai/platform_tools.hpp) · [初版分层决策](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/blob/v0.1.0/docs/decision.md)

| v1 端口 | 提供方 → 消费方 | 最小职责 |
| --- | --- | --- |
| `PlatformToolsPort` | Bridge → Harness | `offers()` 投影可见工具，`fingerprint()` 返回通过校验的输入摘要。`invoke(offer, action, hooks, result)` 管理本次确认、派发前检查、进度与结果。批准编号留在桥内 |
| `RunToolsPort` | Harness → Session、Agent | `available` 控制预设，`open` 冻结本轮选择，`tools` 只读，`admit` 登记模型返回的调用，`execute` 执行一次，`receipt` 查回执，`close` 停止接单 |

保持既有 `RunInput`、`ToolAction`、`GatewayPort` 和 `SessionPort` 的布局。若必须调整跨 DLL 的结构或方法，先提升对应服务主版本，同批迁移第一方消费者，移除旧路径。避免把新路由继续堆入单个入口文件。

1. **Bridge** 从 `Registration` 读取能力 ID、业务版本、修订、效果、执行模式、权限和输入输出字段。保留 `loom_<revision>` 工具名，另绑定桥代次及目录绑定。修订号不能跨进程复用。
2. **Session** 在 `agent_execution.cpp` 冻结本轮集合，`agent_context.cpp` 复核计量和生成，`platform_scope.cpp` 逐项核对模型调用与续写。平台结果按回执摘要验证，无需材料引用。重试入口不重放平台动作。
3. **Agent** 复用 `AgentPresetPort`，为平台模式声明 `acceptsMaterials=false`。在 `orchestration.cpp` 中保留 `wuwe_engine.cpp` 已传出的 `wireCallId` 与框架 `actionId`。无需附件即可选工具，未展示的工具不可执行。
4. **Harness** 分离材料、工作区和平台路由。`action_journal.cpp`、回执查询和完全卸载共用同一格式判定。材料仍核对不可变快照，文件仍区分选取、读取与发送。
5. **LLM、UI 与 Compaction** 分别负责通用工具传输、展示状态和生成获准内容的候选摘要。平台确认交给 Permission 的原生对话框，UI 重挂只恢复订阅。

## 一次动作怎样结算

以真实安装的 Bridge 根实例作为 P1 调用者。准备、审批、执行、撤回、任务查询和取消使用同一上下文及代次。平台显示桥的身份。不同 Agent 的运行隔离由 Harness 核对，当前没有独立的 P1 成员身份。

| 阶段 | 保存的事实和失败处理 |
| --- | --- |
| 登记 | 按 `runId + actionId` 查重，关联 `wireCallId`、能力 ID、版本、修订、绑定代次与有类型的输入摘要，写入 `Awaiting`。重复派发被拒绝，可按运行和模型调用编号查询回执 |
| 确认 | 桥复核本代声明与完整参数，申请 `Consent::request`。拒绝、关闭或失效均不得派发。等待中取消后拦截迟到答复，`withdraw` 只能撤回已签发且未核销的批准 |
| 派发 | 确认后再次检查存活和取消。`beforeDispatch` 由 Harness 先持久化 `Dispatching`。失败则撤回未使用的批准。成功才调用目录 |
| 进度 | 记录可用的 `operationId`。[目录](https://github.com/03PIE-Eve/Loom-Platform/blob/v0.2.0/src/capability.cpp)可能在核销前分配编号，编号不能证明已执行。取消发出后等业务完成，晚于成功提交的取消不得改写结果 |
| 结果 | 目录验证输出和代次，Harness 记录终态、效果是否确定、结果投影摘要及错误码。Session 核对后决定是否继续。效果不明时保留原派发事实，冷启动待核实，无业务幂等键或对账依据时禁止自动重试 |

模型输入按 P1 [字段语义](https://github.com/03PIE-Eve/Loom-Platform-Contracts/blob/v1.2.0/include/loom_platform/descriptor.hpp)验证。保留原始参数用于检查重复键、额外字段、类型和数值精度。摘要不能代替完整参数。执行与发送分别授权。导出夹具提供受限测试目录中的最终路径供用户核对。模型只收到获准的结果投影，通用追踪不保存批准编号、凭据、私有正文或路径。

[动作日志](https://github.com/03PIE-Eve/Loom-AI-Harness/blob/v0.17.0/src/action_journal.cpp)将 `status`、`effect`、`errorCode` 和投影摘要分别保存。`withheld` 表示业务已完成但未分享内容。进程中断时磁盘可仍为 `dispatching`，查询按待核实处理。`operation` 只用于关联，不作为幂等键或成功证明。

## 留给 P3 的实验边界

实验侧可以把工具快照、动作回执与 `experimentId / memberId / runId / actionId` 关联。用同一合成业务提供能力退出、重挂、拒绝、慢任务和换代等信号。研究插件决定感知、分工与重规划策略。回放使用已有结果，不重复真实写入。Swarm 的信箱、事务状态和算法保持独立，不进入微内核。
