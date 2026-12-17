# P2 · AI 调用平台能力的桥接方案

**设计提案，尚未交付。** 对应 [P2-3 至 P2-5](ai-implementation.md#b-线工作项)。目标是让同一普通业务端点供桌面、脚本和 AI 使用。卸下桥时，文档与[原有八插件](ai-architecture.md)仍可独立工作。

## 依赖方向

首选在 AI 侧独立发布 `Loom-AI-Capability-Bridge`。只有桥需要同时链接 `LoomAi::Contracts` 和 `Loom::Contracts`。若将目录与授权直接接入会话根实例，撤下平台服务可能连带结束会话。若把模型协议放进平台服务，通用平台就要跟随 AI 工具协议发版。

~~~text
UI → Session → LLM
     Session → Compaction → LLM
     Session → Agent → Harness → Bridge → Capability → 业务 Endpoint
                                 Bridge → Consent
                                          Capability → Permission
                                          Capability → Task（仅 Tracked）
~~~

普通业务持有 Endpoint，独立发布者按需连接目录。Harness 用可撤销子实例绑定桥，Session 和 Agent 只在可选子实例中绑定运行工具端口。新能力等下一轮再公开，旧绑定退役立即停止接单。异步调用通过 `ServiceRef::invoke` 持有租约直至真实结算。

## 五项 P1 服务

使用 [Platform Contracts 1.1.0](https://github.com/03PIE-Eve/Loom-Platform-Contracts/blob/v1.1.0/include/loom_platform/contracts.hpp) 和 [Platform 0.1.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.1.0)。按需导入已核对摘要的服务包。直接能力只需 Permission、Capability 及业务发布者。

| 服务 | 责任边界 | 退出时 |
| --- | --- | --- |
| Capability | `list` 发现，`prepare` 生成审阅内容，`call` 执行。用发布修订区分同名同版本的新一代 | 旧工具不可调用，保留直接问答与专用材料工具 |
| Permission | 桥向 `Consent` 申请一次批准，目录通过 `Permission` 核销。Harness 负责运行范围、预算与防重 | 平台动作停止接单，不能复用 AI 历史答复 |
| Task | `Tracked` 发布者依赖任务服务。目录建立任务，桥经可选绑定查询进度和请求取消 | 受管发布等待。`Direct` 仍可异步执行，模型流与会话任务归原所有者 |
| Storage | 仅验证工具显示偏好等短事务。模块与插件共用的命名空间内再以工作区区分键，偏好不授予执行权 | 停用偏好功能。Session 历史、Harness 日志与 LLM 凭据不迁移、不双写 |
| Observability | 用操作编号关联阶段与 AI 动作。只查询脱敏记录，最近 512 条内存事件不足以持久回放 | 停止提供追踪，不能改变执行结果 |

## 复用与删除

[现有 C++ 原型](https://github.com/03PIE-Eve/Loom-Platform/blob/v0.1.0/src/ai_bridge.cpp)通过 `LOOM_BUILD_AI_BRIDGE` 可选编译。五个原生发行包中不含此桥。复用工具命名、字段到 JSON Schema 的映射和 `platform.bridge` 行为测试。当前模型视图只有名称、描述和参数，筛选应读取结构化 `Registration`，不要解析描述文本。

桥仓从已安装的公开契约构建，替换对平台私有 `internal.hpp` 的引用。新仓验证通过后，移除平台旧目标、重复入口，以及验证工作流和 `tests/native/verify.ps1` 中的旧选项。保留七项无桥回归和无 AI 原生业务场景。

## AI 端口草案

| 拟新增的 v1 端口 | 提供方 → 消费方 | 最小职责 |
| --- | --- | --- |
| `PlatformToolsPort` | Bridge → Harness | `offers()` 投影获准的工具。`invoke(call, beforeDispatch, progress, result)` 管理本次确认、派发前检查、进度与结果。批准编号留在桥内 |
| `RunToolsPort` | Harness → Session、Agent | `open` 冻结本轮选择，`tools` 只读，`admit` 登记模型返回的调用，`execute` 执行一次，`receipt` 查回执，`close` 停止接单 |

保持既有 `RunInput`、`ToolAction`、`GatewayPort` 和 `SessionPort` 的布局。若必须调整跨 DLL 的结构或方法，先提升对应服务主版本，同批迁移第一方消费者，移除旧路径。避免把新路由继续堆入单个入口文件。

1. **Bridge** 从 `Registration` 读取能力 ID、业务版本、修订、效果、执行模式、权限和输入输出字段。保留 `loom_<revision>` 工具名，另绑定桥代次及目录绑定。修订号不能跨进程复用。
2. **Session** 在 `agent_execution.cpp` 冻结本轮集合，`agent_context.cpp` 复核计量和生成，`agent_scope.cpp` 核对模型调用与续写。平台结果按回执摘要验证，不伪造材料引用。同步检查重试入口。
3. **Agent** 复用 `AgentPresetPort`，为平台模式声明 `acceptsMaterials=false`。在 `orchestration.cpp` 中保留 `wuwe_engine.cpp` 已传出的 `wireCallId` 与框架 `actionId`。无需附件即可选工具，未展示的工具不可执行。
4. **Harness** 分离材料、工作区和平台路由。`action_journal.cpp`、回执查询和完全卸载共用同一格式判定。材料仍核对不可变快照，文件仍区分选取、读取与发送。
5. **LLM、UI 与 Compaction** 分别负责通用工具传输、展示状态和生成获准内容的候选摘要。平台确认交给 Permission 的原生对话框，UI 重挂只恢复订阅。

## 一次动作怎样结算

以真实安装的 Bridge 根实例作为 P1 调用者。准备、审批、执行、撤回、任务查询和取消使用同一上下文及代次。平台显示桥的身份。不同 Agent 的运行隔离由 Harness 核对，当前没有独立的 P1 成员身份。

| 阶段 | 应保存的事实和失败处理 |
| --- | --- |
| 登记 | 按 `runId + actionId` 查重，关联 `wireCallId`、能力 ID、版本、修订、绑定代次与有类型的输入摘要，写入 `Awaiting`。重复动作只查原结果 |
| 确认 | 桥复核本代声明与完整参数，申请 `Consent::request`。拒绝、关闭或失效均不得派发。等待中取消后拦截迟到答复，`withdraw` 只能撤回已签发且未核销的批准 |
| 派发 | 确认后再次检查存活和取消。`beforeDispatch` 由 Harness 先持久化 `Dispatching`。失败则撤回未使用的批准。成功才调用目录 |
| 进度 | 记录可用的 `operationId`。[目录](https://github.com/03PIE-Eve/Loom-Platform/blob/v0.1.0/src/capability.cpp)可能在核销前分配编号，编号不能证明已执行。取消发出后等业务完成，晚于成功提交的取消不得改写结果 |
| 结果 | 目录验证输出和代次，Harness 记录终态、效果是否确定、结果投影摘要及错误码。Session 核对后决定是否继续。效果不明时保留原派发事实，冷启动待核实，无业务幂等键或对账依据时禁止自动重试 |

模型输入按 P1 [字段语义](https://github.com/03PIE-Eve/Loom-Platform-Contracts/blob/v1.1.0/include/loom_platform/descriptor.hpp)验证。保留原始参数用于检查重复键、额外字段、类型和数值精度。摘要不能代替完整参数。执行与发送分别授权。导出夹具提供受限测试目录中的最终路径供用户核对。模型只收到获准的结果投影，通用追踪不保存批准编号、凭据、私有正文或路径。

## 留给 P3 的实验边界

实验侧可以把工具快照、动作回执与 `experimentId / memberId / runId / actionId` 关联。用同一合成业务提供能力退出、重挂、拒绝、慢任务和换代等信号。研究插件决定感知、分工与重规划策略。回放使用已有结果，不重复真实写入。Swarm 的信箱、事务状态和算法保持独立，不进入微内核。
