# Loom AI 架构设计

> 本文记录 Loom 1.x 的 AI 套件。Loom 2.0 独立发布，旧原生包需按工作台契约 8 重建。参见[当前安装指南](windows-installer.md)。

**Loom 1.1.0 已发布八个独立 AI 插件。** 参见[正式包、安装与升级](ai-1.1.0.md)和[拆分计划、边界和验收记录](ai-plugin-split.md)。桌面拥有「开始」页，UI 贡献抽屉会话视图，Session 管理历史与任务，Compaction 提供可选摘要，LLM 仅负责模型网关。Agent、Harness、Files 和 Materials 各自发布。

## 契约 6 历史记录

下文用于核对既有功能、设计取舍和历史版本。涉及单装 LLM、独立 AI 页签和五包布局的描述只适用于旧版。

**Loom AI 由 LLM、Agent、Harness、Materials 和 Files 五个独立发布的插件组成。** LLM 拥有 dsh 风格的会话界面，单装即可选择模型、多轮问答、停止生成和回看历史。Agent 与 Harness 同时就绪后，同一界面可进入 Agent 模式。Materials 提供获准资料的读取，Files 提供工作区浏览、搜索和预览。各插件分别建仓、构建、安装、测试和发布。[实施进度与发布版本](ai-implementation.md#公开发布)

Task Provider 协议和多执行器的前期验证方案见 [Task Provider 设计草案](ai-task-provider-design.md)。

源码基线为 Loom `2535054`、dsh `687f282` 和工作区扩展仓 `7c0048d`。从 dsh 源码核实可用的能力逐项列入交付清单，按依赖和验收顺序实施。首版使用 C++17、Qt 5.15.2 和安装树 SDK。AI 业务接口定义于独立契约包，平台仓维护通用运行时、SDK、样例和夹具。[dsh 功能清单](ai-dsh-capabilities.md) · [平台架构](architecture.md) · [SDK 消费指南](sdk-consumer.md)

## 1. 附件中的设计放到当前 Loom，哪些成立

| 初稿提议 | 源码依据与限制 | Loom 的决定 |
| --- | --- | --- |
| 所有执行系统通过 Task Provider 接入 | Core 的 `Task<T>` 表达一次异步操作的完成。一次用户任务可能跨越多次操作、多个 Run 和进程重启。[Core 契约](core-contracts.md) | 采用独立任务协议。持久身份属于业务域，`Task<T>` 用于进程内的异步回执。 |
| 独立插件发布和连接 AI 服务 | 普通 Qt 根实例的输出声明为空，Core 校验实际发布是否匹配声明。已绑定的服务退役会影响消费者的激活代。[工作区装配](../app/plugin_workbench/workbench.cpp) · [服务发布与退役](../src/core/instance.cpp) | 由每包的子 Runtime 声明服务输出和依赖。LLM 用单独的连接子实例消费 Agent 入口，基础问答继续由自己的根实例管理。 |
| 用户提交任务，平台自动选择执行者 | 已有桌面命令是无参动作，页面支持按插件激活代登记和撤销。工具需要参数、结果和执行授权。[命令接口](../sdk/include/plugin_runtime/ui/commands.hpp) · [页面插件样例](../sdk/templates/qt-ui-plugin/plugin.cpp) | 桌面命令打开 LLM 的 AI 页签。会话服务按用户选择的模式受理本轮，直接问答走本包网关，Agent 模式走已就绪的 Agent 入口。受理后固定该路径。 |
| 从工作区获得上下文，持久化任务历史 | `--workspace` 指向保存工作台配置的数据目录。`session.yaml` 描述插件实例与启用目标。插件可读本代配置，运行时实例号仅在进程内有意义。[启动入口](../app/plugin_workbench/main.cpp) · [扩展与工作区](extensions.md) · [Context 接口](../sdk/include/plugin_runtime/instance.hpp) | 明确区分任务资料、AI 任务库、工作台配置三种位置。首版从用户选定的资料获得输入。 |
| 分开部署模型、Agent 与 Harness | dsh 的模型准备、执行循环与 ACP 桥已有不同边界。ACP 桥向客户端投影公开执行事实。[模型调用](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/llm/llm/src/index.ts#L956-L1010) · [ACP 事件映射](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/acp/acp/src/updates.ts#L16-L77) | 从第一个可安装包开始划分仓库。外部执行器可沿用自己的模型和运行环境，通过任务协议接入。 |

## 2. 组件、依赖与资源所有权

箭头表示调用方向。LLM 的会话服务拥有轮次、模式和公开历史。它在本包内调用模型网关，也可以通过单独的连接子实例把一轮任务交给 Agent。图中的模型网关对应同一份实现。

```mermaid
flowchart TD
    subgraph L["LLM 插件"]
        UI["会话 UI"] --> S["会话服务与公开历史"]
        S -->|直接问答| M["模型网关"]
        S -.-> C["可选的 Agent 连接"]
    end
    subgraph A["Agent 插件"]
        R["任务入口与编排"]
    end
    subgraph H["Harness 插件"]
        E["执行、授权与 Run 记录"]
    end
    C --> R
    R -->|模型请求| M
    R -->|工具动作| E
    E -.->|按批准的单次读取取快照| S
    E --> T["Loom-AI-Tool-Materials 等工具包"]
    UI -.->|挂载工作区部件| F["Files 插件"]
```

| 组件 | 数据和资源归属 | 对外提供的行为 |
| --- | --- | --- |
| `Loom-AI-LLM`，Qt UI 业务包 | 会话界面、工作区内的公开历史与报告索引、模型配置、凭据、网络请求和用量 | 本包直接问答，并通过可选连接发起 Agent 任务。网关发布流式模型服务，发送前校验端点和资料许可。 |
| `Loom-AI-Agent`，Qt 后台服务包 | Agent 上下文、规划、动作选择、子 Agent、工作流与结束判据 | 发布 Agent 任务入口。消费模型和执行服务，决定下一步推理、调用工具或交付。 |
| `Loom-AI-Harness`，Qt 后台服务包 | 工具目录及其绑定代次、权限、执行环境、动作检查点及私有执行记录 | 在实际分派点校验授权，调度工具，将结果交还 Agent。取消后关闭准入并等待在途动作收敛。Harness 可以独立加载和测试。 |
| `Loom-AI-Tool-Materials`，Qt 后台服务包 | `read_material` 的参数、结果和快照读取实现 | 按本次调用获准的资料 ID 读取不可变快照，返回内容与引用。工具参数只接受已知引用。目录发现或全文检索需另行接入对应能力。 |
| `Loom-AI-Tool-Files`，可选文件插件 | 工作区文件浏览、只读搜索、预览和导入本轮资料的界面及服务 | 通过版本化接口提供工作区部件，由 LLM 挂载到会话右栏。内容进入模型请求沿用 LLM 的本轮资料授权。 |

LLM 仓维护 `LoomAiContracts` CMake 组件，各插件仓使用已安装的公共类型、服务键及异步调用契约。它是构建依赖。各仓的 CI 用 SDK 和契约发布物解析跨仓依赖，可以只检出本仓源码。业务 DLL、私有头文件、数据库表和 Qt 页面类均由各自仓库持有。实际装配测试使用兼容的 MSVC、Qt、配置、动态 CRT 和契约版本。Qt 包运行于可信工作台进程，工具操作的隔离由 Harness 对实际执行环境实施。[SDK 兼容性](sdk-consumer.md) · [独立包验收](ai-implementation.md#验收用例)

| 跨仓调用 | 由哪个插件定义运行行为 | 双方交换什么 |
| --- | --- | --- |
| Agent → LLM 模型服务 | LLM 网关持有模型适配器、端点凭据和取消源。直接问答调用同一网关。 | 本次运行和尝试标识、已授权的上下文、本次可见的工具描述 → 临时流式片段、模型回复或工具请求、用量及终止原因。模型提出工具请求时，由 Agent 决定下一步。 |
| LLM 的连接子实例 → Agent 任务服务 | Agent 编排任务并汇总执行更新，LLM 会话服务提交公开事件。 | 目标、固定模式、RunId、资料引用与本轮授权 → 受理回执、进展、待审批动作、结果与引用。UI 答复审批时沿原 Run 转交 Harness。 |
| Agent → Harness 执行服务 | Harness 发布就绪工具目录，核验调用、记录检查点并调度。 | 工具描述与绑定代次、RunId、动作 ID、参数及授权范围 → 待审批、结果或拒绝原因。 |
| Harness → LLM 本轮资料服务 | LLM 持有受理时的不可变正文，Harness 管理本次执行和检查点。 | 申请绑定 Run 和动作的单次票据，显示本地核实的范围，用户批准并记录分派后凭票取得快照。取消、拒绝或换代时作废。 |
| Harness 的工具连接 → 资料工具 | 资料工具实现读取，Harness 管理这次调用的授权和生命周期。 | 通过校验的资料 ID 与本次只读快照 → 读取内容、来源标识和摘要。工具取得的是当次获准的资料，历史数据库仍归 LLM。 |

### 可选装配与退役

- LLM 根实例注册页面和命令，持有直接问答所需的模型与历史。一个子 Runtime 发布模型服务。另一个连接子 Runtime 声明 Agent 服务依赖，等待或退役时根实例仍可接收直接问答。
- Harness 的子 Runtime 发布执行服务。Agent 的子 Runtime 声明模型与执行服务依赖，两者都就绪才发布 Agent 入口。工具包声明工具服务输出。Harness 按配置为各工具服务建立连接子实例，单项工具的接入和退役由各自连接收敛。
- 同一工作区 realm 内，每个必需服务键由一个活动提供者发布。跨包异步访问由连接子实例通过 `ServiceRef::invoke` 持有代次调用租约。LLM 根只观察本包连接状态，提交时仍以实际租约为准。补齐依赖时等待中的连接自动就绪。[子实例语义](core-contracts.md) · [依赖与退役测试](../tests/unit/children.cpp) · [异步服务接口](../sdk/include/plugin_runtime/service.hpp)
- Agent 或 Harness 停用时，连接子实例关闭增强任务准入并立即发出取消信号。Agent 将取消传给该 Run 的模型调用和工具调用，各自排空后才完成租约。发出取消不依赖上游提供者的清理回调。LLM 把旧 Run 结算为取消或中断，保留授权和已发生操作的记录。其他会话仍可直接问答，当前会话在旧 Run 结算后可发送下一轮。

## 3. 一次任务如何运行

### 会话界面

**预设与输入范围。** 可用预设和它们接受的资料由 Agent 的版本化服务声明。LLM 编辑器根据声明决定是否附带草稿中的材料，模型网关按受理时的范围校验调用。旧版 Agent 的默认资料策略保留；未知预设缺少资料声明时仅能接收文字。“制定计划”使用单独的模型接口生成结构化步骤，和普通问答、资料读取沿用各自的契约。这样独立增加策略时，编辑器无需硬编码每个预设的名称。

dsh Desktop 加载与 Web 共享的客户端。Loom 沿用这一客户端的会话布局。左侧用于新建会话和查看当前工作区的历史，中央按轮次展示用户消息、可折叠的工具过程及助手回复，底部保留输入、添加文本或 Markdown、发送与停止。Loom 以一个普通页签承载这些区域。[dsh Desktop](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/apps/desktop/README.zh.md#L35) · [消息流](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/client/ui-chat/src/client/chat/ChatFlow.tsx#L12) · [过程折叠](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/client/ui-chat/src/client/chat/TurnProcessNodeView.tsx#L10)

| 当前装配 | 可用交互 |
| --- | --- |
| 只安装 LLM，或 Agent 与 Harness 任一未就绪 | 由模型网关直接流式回复。可连续追问、切换模型、停止、重开历史。用户选定且授权发送的资料可以直接作为模型输入。界面提示执行类能力的缺失条件。 |
| LLM、Agent 和 Harness 全部就绪 | 输入区可选择 Agent 模式。会话显示本轮执行过程、实际发出的审批请求和交付物。尚未装入资料工具时，模型可用工具中没有 `read_material`。 |
| 四包就绪，且本轮有获准的材料 | Agent 模式可按引用读取材料。工具步骤、所读材料、审批结果和最终回答显示在同一轮，普通追问仍可选择直接问答。 |

直接问答也登记公开轮次、Run 和消息草稿，模型调用在 LLM 本包完成。停用增强插件后新的直接问答仍可从同一会话发出，历史 Agent 轮次保持可查。每轮保存实际使用的模式。用户目标要求执行而当前缺少能力时，界面提示依赖状态，由用户决定下一轮。

### 同一份材料的两条路径

| 用户在会话中做什么 | 资料如何进入模型 | 页面能看到什么 |
| --- | --- | --- |
| 在直接问答中附上《设计稿.md》，问“请总结这份稿件” | LLM 固定用户所选内容和端点发送许可，以消息附件交给模型网关。Agent、Harness、工具包均可缺席。 | 一条用户消息、附件、流式回复和可重开的最终回答。该轮工具调用数为零。 |
| 在 Agent 模式给出设计稿和评审纪要的引用，请它“按需核对稿件中的结论，标明依据” | LLM 为选定快照分配任务内 `MaterialId`。Agent 先收到目标和可用引用，模型可提议读取其中一份。Harness 核验读取范围和代次，资料工具返回该快照的内容。Agent 将获准发送的内容交给同一模型网关。 | 本轮实际发生的读取、必要的审批、带引用的回答或报告。用户可核对当时使用的版本，原文件后来的编辑不影响该引用。 |

本轮只能引用已选材料时，“到整个工作区找相关文档”需要另行装配发现工具，或请用户补选材料。LLM 在受理时固定引用、摘要及不可变正文。Agent 收到任务内引用。Harness 在用户批准指定动作并成功写入分派检查点后，才通过本轮资料服务取得快照并交给工具。工具无需打开 LLM 数据库或重新访问原文件。

**分仓审核决定。** 最初的 `RunInput.snapshots` 随任务把正文经过 Agent 转给 Harness，审批只能约束工具分派，无法约束 Agent 提前看到资料。让 Harness 重读原文件又会使审批对象随文件编辑而变化。采用 LLM 提供的可选资料服务，以独立服务键扩展已发布的契约，保留 v1 类型布局。Agent 提交路径移除原始字节，Harness 按 Run、资料引用、摘要和当前服务绑定核验本次读取。缺少兼容绑定或运行已终止时关闭对应读取入口，直接问答仍可用。可信插件共享进程，该契约约束正常调用顺序；进程级隔离属于执行环境设计。

读取许可和向指定模型端点发送的许可分别记录。工具结果带回来源 ID，Agent 在后续模型输入中保留其关联。网关在每次发送前核验本轮资料和端点授权。要求本地处理而当前没有合适端点时，页面提示原因并保留输入。

```mermaid
sequenceDiagram
    actor U as 用户
    participant W as LLM 会话服务
    participant G as LLM 模型网关
    participant A as Agent
    participant H as Harness
    participant T as 资料工具
    U->>W: 选定模式、材料与外发范围
    W->>W: 持久化 Task、Run 和授权
    alt 直接问答
        W->>G: 发送消息与获准附件
        G-->>W: 草稿片段及完整回答
    else Agent 模式（以一次获准读取为例）
        W->>A: 经连接子实例提交目标、引用与本轮授权
        A->>H: 获取当前就绪工具描述与代次
        H-->>A: 可用工具及参数
        A->>G: 发送目标、材料引用和工具描述
        G-->>A: 提议按 ID 读取材料
        A->>H: 提交工具动作
        opt 需要用户批准
            H-->>A: 待审批动作与范围
            A-->>W: 公开审批请求
            W-->>U: 在本轮显示审批
            U->>W: 允许本次读取
            W->>A: 答复指定审批
            A->>H: 转交答复
        end
        H->>W: 核验授权与代次，写入检查点，按引用取得快照
        W-->>H: 本轮获准的不可变快照
        H->>T: 分派本次读取
        T-->>H: 快照内容与引用
        H-->>A: 已完成的读取结果
        A->>G: 用获准外发的内容生成回答
        G-->>A: 草稿片段及完整回答
        A-->>W: 公开运行更新、答案与引用
    end
    W->>W: 事务提交最终回答、引用和终态
    W-->>U: 显示已完成，可重开历史
```

若用户拒绝审批、资料已撤回或同名工具已换代，Harness 向 Agent 返回具体原因，页面显示该次动作的结果。Agent 可以依据已有材料回答，或请用户另行授权。模型凭据按端点在用户凭据存储中保管，任务库只保存引用。已有工作区扩展的凭据实现专用于 GitHub 登录。[现有凭据实现](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/blob/7c0048d0607b2d78e06d0aba5520a9ac4b4d6aa5/github_account.cpp#L57-L102)

**直接问答的图片附件。** LLM 在本机 vLLM 模型设置中记录支持图片的确切模型和端点。用户在直接问答附上一张 PNG 或 JPEG 并确认本轮发送范围。Loom 在选择时记录文件摘要，发送前核对原字节，对尺寸做上限检查并重新编码像素。发送的请求只在当前用户消息中提供内嵌图片，图片源路径和附加元数据留在本机。任务库将图片快照与工具资料分开保存，普通追问与摘要只使用获准的问答文字。显式重试需要原模型、原端点、同一快照和新的确认。Files 保有工作区文件预览。 [vLLM 图片输入格式](https://docs.vllm.ai/en/latest/features/multimodal_inputs/)

### 会话提交、进度与历史

工作台会话组织连续多轮的公开消息。`TaskId` 标识一轮用户委托，`RunId` 标识该任务的一次分派。首版在同一会话追问时创建新 Task，显式重试沿用原 Task 并创建新 Run。每个会话同时只接受一个未结束的 Run。新一轮按本次授权使用先前已提交的公开内容。模型正在生成的草稿和工具私有记录留在对应的执行范围内。[dsh 连续会话测试](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/apps/web/tests/chat-continuous-conversation.e2e.ts#L220)

Task 和 Run 的标识由 LLM 会话服务分配并持久化。Agent 和 Harness 用同一 `RunId` 关联各自执行的步骤。每次模型调用另有尝试 ID，用于结算流式输出。C++17 包内调用可返回 `plugin_runtime::Task<T>` 作为异步回执；跨包异步调用的完成点与服务租约一致。

| 调用方与操作 | 输入与返回 | 接收方承诺 |
| --- | --- | --- |
| UI → LLM 会话服务 · `submit` | 会话标识、请求幂等键、模式、目标、资料引用、约束 → `TaskId` | 同键同内容返回原任务，同键不同内容报告冲突。当前会话的上一 Run 结束后才能接受下一轮。首次任务和会话一起提交成功才确认。显式重试创建新 `RunId`。 |
| LLM 会话服务 → 所选入口 · 受理 | 直接模式在包内分派；Agent 模式通过连接子实例发送 `TaskId`、`RunId` 和本次授权 | 受理回执与运行终态分别记录。若可用性在显示到提交之间发生变化，返回原因，由用户选择下一步；已受理的 Run 固定执行路径。 |
| 模型网关或 Agent → LLM 会话服务 · 更新 | `RunId`、尝试或动作标识、更新标识、公开内容 | 草稿按尝试呈现。已结算的回复、工具结果、审批和终态按更新标识去重，事务提交时取得任务内递增序号。 |
| UI → LLM 会话服务 · `inspect / eventsAfter` | `TaskId` 和已读序号 → 状态、游标和后续事件 | 打开或重新订阅时取得带游标的快照，从该序号补读。即使原执行插件已经卸载，同一套 UI 仍可重放已提交的文字、工具步骤和引用。 |
| UI → LLM 会话服务 · `cancel / answerApproval` | 目标 Run，或对应的审批 ID 和决定 | 停止操作沿本轮路径取消。审批经 Agent 转交 Harness，决定绑定 Run、动作 ID、工具代次、参数及资源范围。过期或重复答复不能再次分派。 |

UI 展示的任务状态取自最近一次 Run，同时保留以前每次运行的记录。Agent 管理编排使用的模型消息和成员会话。LLM 根据公开事件生成工具行、审批控件和引用卡片。其他插件只提交公开数据；无专用视图的工具结果使用工具名、状态和可展示的结果摘要。历史记录中的审批以已决、已撤回或已失效状态呈现，只有仍在当前 Run 等待的审批才能答复。

## 4. 从 dsh 借鉴的运行机制

**直接问答与 Agent 共用模型适配器。** dsh 的 `prepareCall` 取得具体注册项并冻结解析后的配置。Loom 在同一模型网关执行两条路径的端点授权、凭据解析、适配、流式解析、取消和用量计量。一次在途请求保留原适配器、取消源和接收者，模型设置变更在下次准备调用时生效，重试使用新的尝试 ID。首期用同一个重放适配器验证两种调用者，真实适配器通过同一入口连接 WSL 内的本机 vLLM。[dsh 调用准备与分派](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/llm/llm/src/index.ts#L956-L1010)

**工具描述可以冻结，授权可以撤回。** dsh 为模型请求保存工具描述；执行时先处理审批和 guard，再按当前作用域解析实际工具。Loom 额外把工具注册代次纳入调用凭据。若同名工具已被替换，Harness 结束旧调用，下一轮重新向模型提供描述。这样可以同时处理“模型看到了什么”和“此刻允许执行什么”。[dsh 请求工具描述](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/core/agent-loop/src/agent.ts#L626-L650) · [审批与 guard](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/core/tools/src/index.ts#L1512-L1543) · [执行前解析](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/core/tools/src/index.ts#L1584-L1592)

**流式输出、会话提交、磁盘提交有三个不同的时点。** dsh 的一次尝试先产生实时帧，最终事件写入会话后才得到序号，失败的尝试可以被废弃。存储层另外提供 `flush`，检查点策略在模型和顶层工具分派前等待持久化。Loom 用尝试 ID 把草稿和最终回复关联起来。重试时清除失败尝试的草稿，提交报告的事务成功后才对用户发布完成状态。[dsh 流式尝试](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/core/agent-loop/src/assistant-stream.ts#L60-L108) · [存储契约](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/session/session-persistence/src/index.ts#L118-L137) · [检查点](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/session/session-checkpoint-policy/src/index.ts#L62-L81)

**外部协议只承诺它能观察到的事实。** dsh 的 ACP 实现从已提交的消息和工具事件生成更新。其恢复测试验证了旧会话可继续接受新 prompt，客户端此时收到的历史更新数仍为零。Loom 将来做 ACP Bridge 时应保存 `RunId` 与外部会话、请求之间的映射，并在本地留存要展示的历史。连接断开后，仅凭“可恢复会话”无法判断上一项工具操作的结果。[dsh ACP 会话恢复](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/acp/acp/src/index.ts#L243-L287) · [恢复测试](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/acp/acp/tests/bridge.spec.ts#L166-L191)

## 5. 存储、故障恢复与插件退役

建议首版以业务插件私有的 SQLite 任务库实现原子提交。实例配置可通过绝对路径 `historyDir` 指定启动时打开的任务库；省略配置时，页面让用户新建或打开一个目录，再允许提交。下次启动仍可显式打开同一个目录。任务页选择目录只对本次打开生效。这样可以使用现有 SDK，无需让插件写回宿主的 `session.yaml`。任务库有持久身份和单写锁，第二个实例打开同一任务库时提示目录占用。SQLite 由业务项目提供，平台 SDK 无需新增数据库依赖。

LLM 任务库保存会话及轮次、Run 的归属、已批准的输入快照、公开事件、用户的审批决定和可重新导出的报告。报告正文、引用和公开终态在一个事务提交。Harness 管理自己的操作意图、调用结果与恢复检查点。两边以 RunId 和更新标识关联，通过明确的受理与提交回执处理重放和失败。Agent 私有会话按自身需求演进。公开历史只含可展示事实、用量和结果。导出失败后仍可查看并重新导出已交付报告。

桌面线程处理用户意图和页面渲染。单个任务库的状态变更进入同一写入队列，数据库连接由该队列的工作线程持有。网络与工具的结果携带 Run 和尝试标识回到任务服务；提交完成后再向页面投递不可变快照或游标。这样可在一次数据库事务中裁决取消与完成的竞争，磁盘等待也不会阻塞 GUI。

| 状态或故障点 | 持有的事实与允许的后续动作 |
| --- | --- |
| 已受理 → 运行中 | LLM 会话服务先持久化 Task、Run 和选定的执行模式，再开始分派。响应遗失时按幂等键查回原任务。 |
| 运行中 → 待审批 → 运行中 | 先提交待执行动作和审批范围，再向页面提示。允许后重新核对取消、工具代次和资源范围；拒绝则记录拒绝结果，由 Agent 决定能否用剩余资料完成任务。 |
| 运行中或待审批 → 正在取消 | 停止新分派，撤回未决审批，取消在途请求。自然完成和取消并发时，由任务服务串行裁决；完成已提交则返回既有结果，取消先获受理则拒收迟到的成功提交。 |
| 正在取消 → 已取消 | 等本 Run 的在途资源真实收敛，再记终态。已经发生的操作及其证据保留。清理超时仍可查看未释放资源。 |
| 运行中 → 已完成或失败 | 最终回复、本轮生成的产物及引用、终态和最后序号一起提交。模型失败时记录尝试和可读原因。存储写入失败时停止新分派并显示存储故障。 |
| 启动发现未结束的 Run | 取得单写锁并恢复已提交事件。若只有操作意图、缺少结果，则优先核对已有产物或外部回执。首版无法证明可继续的 Run 标为“已中断”。显式重试保留旧 Run 和证据，创建新 Run，重新核对授权。 |

**退役按资源归属收尾。** 用户关页只解除订阅。停用资料工具只撤下该工具并收敛其在途调用。停用 Agent 或 Harness 时按第 2 节处理增强 Run。停用 LLM 才关闭整个页面和会话准入，取消关联任务，并在网络、工作线程和回调排空后通过 `Context::afterCleanup` 关闭任务库、释放写锁。长期操作由所属代次的 effect 管理。清理失败时保留诊断信息，阻止下一代接管。[实例与清理接口](../sdk/include/plugin_runtime/instance.hpp) · [Core 清理屏障](core-contracts.md) · [宿主关闭顺序](../app/plugin_workbench/workbench.cpp)

## 6. 扩展能力与独立演进

| 进入条件 | 下一步的设计决定 | 验收依据 |
| --- | --- | --- |
| AI-05 出现需要不同工具清单的 Agent 会话 | 借鉴 dsh 的会话 preset。Agent 保存预设选择，按预设、Harness 已就绪工具及本轮授权取交集；随 Run 固定所选版本和工具描述。用户在 LLM 页签选择。工具撤回立即生效，切换预设在下一次 Run 生效。 | 同时打开两段会话，分别配置不同工具。对照模型收到的描述、Harness 的实际分派和历史里的预设版本。直接问答始终可选。[dsh 会话预设](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/bundle/web-app/cordis.patch.yml#L460-L467) |
| 接入 dsh 已验证的工具和产品功能 | 按功能清单逐项落到 LLM 会话、Agent 策略、Harness 执行或独立工具包。按操作系统、端点、依赖及权限声明实际可用范围。 | 每项在目标装配中有可复现入口、正常路径和拒绝或缺依赖路径。通过验收后向用户显示为可用。[dsh 功能清单](ai-dsh-capabilities.md) |
| 需要接入 dsh 或其他外部执行器 | 新增独立适配器，把外部进程协议映射到既有任务协议。首个 dsh 实验使用独立安装的可信程序和 ACP stdio，显式协商更新、取消和一次授权能力。进程隔离、目录访问和联网策略按执行环境实际可实施的能力声明。 | 同一任务页能驱动两种 Provider；外部进程退出后能显示既有历史及准确的中断状态。普通扩展包当前校验允许成员，额外可执行体需单独解决分发。[包校验](../src/extensions/package.cpp) · [dsh ACP 协议](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/acp/acp/README.md) |
| 多成员能为具体任务带来可验证收益 | 增加一个群体 Provider。执行树决定谁取消和回收成员；协作关系决定谁向谁交流；任务依赖图决定哪些成果可被验收。工作项归属由持久化的认领代次和租约控制。平台仅接收可选的成员进度与产物引用。 | 模拟成员退出、工作项被接管、旧成员迟到提交。新持有者的成果保留；顶层任务协议与桌面无需理解群体算法。 |
| 一个可复现的能力缺口确实需要生成新插件 | Plugin Factory 在独立受限环境构建与验证候选包。将包身份、摘要、验证报告和启用影响交给用户确认，再走现有扩展管理流程。当前普通业务包首次安装可能在活动工作区同时创建并启用实例，需在安装前完成审批。 | 分别验证候选已通过、包已安装、目标实例已激活，以及新能力已成功登记并可调用。驻留旧映像导致需要重启时，将任务保留为等待激活；能力确认后才可重新分派。[安装及实例协调](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/blob/7c0048d0607b2d78e06d0aba5520a9ac4b4d6aa5/workspace_extensions.cpp#L1187-L1255) |

## 7. 首版实施顺序与验收

1. **先交付单独可用的 LLM 包。** 验证流式问答、同会话追问、停止、开关页签、重启历史和真实模型联调。常规回归用重放适配器。
2. **验证三个独立包的装配。** 交换启用顺序，分别缺少、停用或升级 Agent 和 Harness。基础问答在所有仍有 LLM 的配置可用。验证版本不匹配、在途取消和重新加装。[开发环境](development.md) · [平台测试矩阵](testing.md)
3. **用一个独立工具包验收闭环。** 用户在同一会话选择 Agent 模式，走完授权读取、流式进度、带引用报告、重开与导出。测试资料撤销、检查点失败、工具退役和失败草稿结算。
4. **按 dsh 能力清单逐项扩展。** 模型与会话体验、Agent 编排、Harness 权限与执行能力按各自仓库并行推进。每项记录源码依据、集成入口和可复现回归。[实施专项](ai-implementation.md) · [dsh 功能清单](ai-dsh-capabilities.md)
