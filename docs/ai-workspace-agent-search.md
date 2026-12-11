# Agent 工作区检索

现有右栏能在用户选定的工作区内检索文本，Agent 只能读取已经加入本轮的资料快照。新增预设「查找工作区内容」，让模型提出一次字面查询，用户确认搜索及节录发送范围后，Wuwe 将获准结果交给原模型继续回答。dsh Standard 将工作目录、`glob` 和 `grep` 装配在会话预设中，搜索卡片与模型结果来自同一批有界命中。首批复用 Loom 已有的字面查找。 [dsh Standard 预设](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/bundle/web-app/presets/standard.patch.yml#L21-L32) · [dsh 搜索结果投影](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/fs/tool-fs-search/src/presentation.ts#L1-L22)

## 职责与执行顺序

1. **LLM 持有本轮许可。** 发送时用户选择已关联且通过 Files 验证的工作区根或子目录，确认本机模型和端点。会话拥有者在 Run 准入时复核工作区、根身份、相对子目录和接收方，保存范围及取消令牌。模型只获得当前请求及 `search_workspace_text` 的 `query` 参数，格式沿用 Files 的单行字面查询。绝对路径与根文件身份供本地校验。工作区关联、模型端点或服务绑定变化时使尚未交付的许可失效。
2. **Agent 通过 Wuwe 推进回合。** 所选预设按 Harness 已就绪的工具描述向模型公开工具。沿用 `Loom-AI-Agent/src/orchestration.cpp` 的目录、模型和工具回调，并从 `src/wuwe_engine.cpp` 传递原始模型调用标识。Run 身份由 LLM 建立。一次工具动作含 Wuwe 的 `step-n-action-m`、当前模型响应里的原始 `tool_call_id`、工具名、服务代次与校验后的参数。Wuwe 动作身份用于本地审批和检查点，原始调用标识用于核对模型结果归属。
3. **Harness 审批、记账和分派。** 使用现有 action 生命周期。工作区检索在专用授权端口按 Run、动作、原始调用和发布代次预留，首批每个 Run 只受理一次。LLM 根据原始模型响应生成审批详情，显示子目录、查询、接收模型及发送节录的含义。用户决定先写入会话历史。Harness 原子写入 `dispatching` 后才取用已核实的目录权限并调用 `WorkspaceSearchPort`。拒绝、取消或代次撤销时收敛已开始的操作，拒绝释放结果。完成收据记录两种调用标识、供应方代次、范围摘要和结果摘要，收据提交后才能兑现结果。
4. **Files 执行已有查找。** 复用 `Loom-AI-Tool-Files/src/files.cpp` 的句柄式根身份复核、安全目录遍历、有效 UTF-8 解码、摘要和取消。原生查找预算为 5,000 项、32 MiB、32 层和 100 处命中。模型和卡片使用同一批有界结果，首批每次最多 20 条且紧凑 UTF-8 JSON 最多 4 KiB，原结果部分省略时标为截断。发给模型的字段为相对文件、行号和匹配节录。Wuwe 仍须拒绝被其预算再次截断的工具结果。
5. **LLM 核验续调并显示来源。** 共享的确定性编码用于工具正文和完成收据中的结果摘要。模型网关按已发出的助手消息、原始 `tool_call_id`、绑定的本地动作和已批准的完成收据逐项核对正文和代次，成功后才交给 Wuwe 的下一次模型调用。界面卡片保存本轮的工作区关联、查询、相对路径、行号和原文件 SHA-256，通过现有「打开匹配行」核对当前根、内容摘要及匹配行。文件变化时提示重新查询。原工具节录只参与已授权的运行，后续普通问答的上下文沿用现有公开回答。

## 新旧契约与分仓顺序

`RunInput`、`ToolAction` 和 `ToolReply.references` 保持现有 ABI 和资料含义。新增可选检索授权端口和带原始模型调用标识的检索动作入口，沿用 `ToolDescription`、更新和取消类型。Harness 保持原有审批及状态机，通过类型化处理分别准备资料和检索。旧的 `read_material` 继续通过 `MaterialSourcePort` 核对材料快照，仍由原 `ActionReceiptPort` 为资料工作流提供恢复证据。检索使用独立类型的范围和结果收据，复用原子落盘机制，旧收据解析规则保持有效。`ModelDispatch::continuation` 复用消息顺序及调用标识校验，按工具分别验证材料原文或检索结果证明。

由 LLM 仓先发布契约，Files 仓提供已存在的 `WorkspaceSearchPort`。随后分别交付 Harness 的检索动作及收据和 Agent 的工具映射。LLM 在同时检测到可用服务、工作区绑定和用户确认时开放预设。可按独立版本替换任一个包。缺少新能力时，单 LLM 问答、用户右栏查找、四包资料读取和既有工作流均走已有入口。

## 安装验收

- 在两个临时子目录写入相同查询词、不同校验词，用户只选其中一个。使用真实 Windows 安装和 WSL vLLM `qwen35-4b`，检查第一条请求只开放查询工具，实际模型产生调用。确认前 Files 没有收到搜索调用。确认后核对 `dispatching` 与完成收据，以及第二条真实请求中同一原始 `tool_call_id` 和获准子目录的结果。另一个校验词、绝对路径及未授权文档不进入请求。回答应引用正确文件及行号，点击右栏命中后能复核文件，替换文件后旧命中被拒绝。
- 用回放和工具替身核对审批拒绝、写检查点失败、伪造原始调用 ID、相同参数的两个调用、篡改工具结果、替换根及工具退役。核对分派数、模型实际调用数和取消后的终态。真实安装再回归仅装 LLM、旧 Harness 或旧 Agent、移除 Files 和 `read_material` 原路径。

dsh 的路径通配、正则和路径筛选采用下节的可选端口。大结果交付、独立 `read` 与其他文件操作由功能清单继续跟踪。 [dsh Glob](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/fs/tool-fs-search/src/glob.ts) · [dsh Grep](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/fs/tool-fs-search/src/grep.ts)

## 路径通配与正则检索设计

dsh 的 Glob 支持递归路径和文件名通配，包含隐藏项并按修改时间排序，装配时排除指定版本控制目录。Grep 使用 ripgrep 默认正则引擎，支持一个 `include` 通配并遵循 ripgrep 的忽略规则。dsh 锁定的 Windows x64 二进制为 Microsoft `v15.0.1`，使用上游 ripgrep `15.0.0` 源码。新匹配代码的差分验收以这个发布行为为基线。 [dsh Glob 参数](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/fs/tool-fs-search/src/glob.ts) · [dsh Grep 参数](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/fs/tool-fs-search/src/grep.ts) · [Windows 二进制锁](https://github.com/microsoft/vscode-ripgrep/blob/v1.18.0/binaries.lock.json#L42-L45) · [上游版本](https://github.com/microsoft/ripgrep-prebuilt/blob/v15.0.1/config.json#L1-L5)

Files 复用 `selected`、`entries` 和 `Chain::within` 的 Windows 句柄遍历。直接启动 ripgrep 进程会另开一条基于路径的文件读取链，原有身份与重解析点校验无法覆盖该进程。Qt 通配函数提供基础 `*`、`?`、字符集合，`{ts,tsx}` 等语义还需要补实现。采用与 ripgrep 同源的匹配库方案，通过 C ABI 将经过复核的相对路径或 UTF-8 行交给 Files 私有静态库。C++ 继续拥有目录读取、文件句柄、工作区身份和取消。发布包需锁定全量 Cargo 依赖并核对 Windows MSVC 成品的导入表。 [ripgrep 匹配器](https://github.com/BurntSushi/ripgrep/blob/15.2.0/crates/grep-regex/src/matcher.rs) · [通配规则](https://github.com/BurntSushi/ripgrep/blob/15.2.0/crates/ignore/src/overrides.rs) · [Qt 通配](https://doc.qt.io/archives/qt-5.15/qregularexpression.html#wildcardToRegularExpression)

Windows x64 探针已用 Rust 1.94.1 和 MSVC 19.44 `/MD` 静态链接 `grep-regex 0.1.14`、`grep-matcher 0.1.9`、`ignore 0.4.29`，依赖锁固定 `globset 0.4.19`。C++ 测试程序核对了多字节字符后的正则区间、零宽匹配、非法表达式、花括号和递归通配，以及内存忽略规则的重新纳入。导入表仅列 Windows 和 MSVC 运行库。探针及日志位于同级 `.verification/workspace-pattern-probe/`。Files 0.5 的原生差分、旧版升级和右栏安装案例见实施专项。 [ripgrep 15.2.0 依赖锁](https://github.com/BurntSushi/ripgrep/blob/15.2.0/Cargo.lock#L136-L244) · [工作区安装验收](ai-implementation.md)

扩展能力走版本化可选端口。Glob 返回查到的相对文件名和句柄读取的修改时间，以当前预算内确定的顺序呈现，路径结果类型与文本命中独立。Grep 复用原始字节摘要和行扫描，将匹配器返回的 UTF-8 字节区间映射为文本预览用的 UTF-16 列。预览按原文件摘要复核，按原始行的列区间定位，可覆盖锚定和零宽匹配。`.gitignore`、`.ignore` 和 `.rgignore` 由 C++ 在已授权树内逐层安全读取，传入 `GitignoreBuilder`，保持同一目录中的规则优先级。用户选择的目录同时限定可读取的忽略文件范围。 [忽略规则构建器](https://github.com/BurntSushi/ripgrep/blob/15.2.0/crates/ignore/src/gitignore.rs) · [规则优先级](https://github.com/BurntSushi/ripgrep/blob/15.2.0/crates/ignore/src/walk.rs#L423-L453)

Agent 使用现有「查找工作区内容」预设。扩展组合就绪时，首条模型请求可选择字面检索、路径通配或正则检索，同一回合只受理一个动作。旧字面端口的 `query` 是一段精确文本，复用该字段编码其他模式会改变旧调用的参数和收据含义。新增端口传入类型化查询、原始调用 ID 及本地动作 ID，并沿用当前审批、范围摘要、原子检查点和工具续调验证。界面明确显示检索模式、表达式和可选文件过滤。路径结果用于选择原有预览入口，正则结果用原文件摘要与匹配列复核。模型只收到获准发布的有界投影，搜索历史保存可复核的结果元数据。

会话准入后、启动 Agent 前，LLM 记录可选 Files 查询服务的绑定。模型提出的工具及参数须与本轮公布的目录匹配。LLM 核对 Harness 收据后允许发起一次续调，直到续调成功结算才允许保存结果卡；停用相关服务时，在审批取用、接收收据、发起续调和发布回答处复核绑定。

先用 Files 独立测试验证递归与扩展名通配、隐藏项与版本控制目录、忽略规则、行首匹配、零宽匹配、UTF-8 列、根替换和取消。随后沿用已交付的 Wuwe、Harness 审批和收据，分别验证按文件名定位、按正则查找正文、模型工具缺失时的旧版行为及冷启动复核。大量命中的行号和溢出结果交付另行验收。

## 同轮按需读取已发现的文件

在「查找工作区内容」回合中，已通过审批的检索先返回有界命中。模型可以直接给出回答，也可以从该次回执列出的文件中提出一次读取。界面列出相对路径、接收内容的本机模型端点和节录上限，用户单独确认读取与发送。拒绝后可以基于已获准的检索结果结算本轮；未批准的文件正文保持在本地。

| 插件 | 负责事项 |
| --- | --- |
| LLM | 通过可选契约登记本轮检索命中和原始调用 ID，绑定候选文件、目录身份、模型端点与检索结果摘要。核对读取收据与下一次模型请求，保存可复核引用。 |
| Agent | 继续使用 Wuwe 动态工具目录。首个模型请求仅开放可用检索工具。检索回执验证通过后，下一次请求可以提出一次读取，最后一条模型请求结算结果。 |
| Harness | 对该读取单独审批、重新确认绑定代次、写入检查点后派发。读取收据独立记录操作与原始调用 ID，以及文件和节录的摘要。 |
| Files | 使用已有句柄验证和 UTF-8 读取，按已关联工作区的相对路径取得文件内容。字面或正则命中按检索摘要复核。通配命中只证明路径，读取审批明确针对该路径当前经复核的内容。 |

读取端口就绪且选定范围仍有效时才向模型显示读取能力。旧包组合沿用原有检索后回答流程。模型可选择的是同一 Run 已提交的命中，绝对路径、兄弟目录文件、未来轮次和已撤回代次均不能复用本次授权。读取只交付受控长度的文本节录和引用，超量结果交付另行验收。

安装验收用隔离工作区和本机 WSL vLLM，逐次核对检索、获准读取和最终回答的实际请求。拒绝读取、路径未命中、原文摘要变化、检查点失败、取消或停用均覆盖。校验第一轮搜索资料授权、第二次读取授权与发往模型的字节分别对应正确的作用域和收据。

## 大型工作区检索结果交付

Files 每次最多交回 100 条已验证命中。Harness 当前核对原始结果后，只保留最多 20 条、4 KiB 的模型投影。会话卡也来自这份投影，用户重开时看不到被省略的同批命中。dsh 的溢写策略按预算生成紧凑结果，私有存储按会话保存完整文本。Loom 复用已有查询审批、预算和结果卡，在本地另行交付 Files 本次返回的命中。 [dsh 溢写策略](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/spill/spill-policy/src/index.ts#L99-L128) · [dsh 本地保存](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/spill/spill-local/src/store.ts#L72-L114)

| 插件 | 职责 |
| --- | --- |
| Harness | 审批和执行沿用现有流程。对完整结果执行同一套校验，模型投影省略了命中时，在动作收据提交和授权方验收后原子写入有界私有结果。每份结果最多 100 条和 4 MiB，生命周期随实例的动作日志目录。可选只读服务核对不透明标识、Run、动作、工作区范围摘要、投影摘要和完整结果摘要。 |
| LLM | 成功结算时将完整结果引用和紧凑结果卡记录在会话历史。显式打开结果卡时核对原历史、会话、Run 和工作区关联，再通过只读服务读取。窗口显示 Files 实际交回的命中数，并在扫描范围受限时标记部分结果。打开匹配行继续复核根身份、源文件摘要和匹配范围。 |
| Agent | Wuwe 继续使用现有受限工具结果。超过模型预算的命中仅通过本地结果卡交付。同轮文件读取候选仍来自已交付给模型的命中。 |
| Files | 继续提供已授权范围内的字面、通配和正则检索，以及原生预览。 |

兼容方案采用新增可选端口。把完整结果放进 ToolReply 会扩大模型可见内容并改变旧包行为。把完整文本直接写入会话 SQLite 会使会话备份、分支复制和其他历史消费者一并携带工具结果。Harness 私有保存完整命中，LLM 的历史只记录受约束的引用。引用使用审批票据派生的不透明标识。模型请求和会话事件均只使用各自所需的字段。

私有写入失败时本轮仍可使用已核验的投影。旧包、冷启动后产物缺失或损坏、历史被复制到另一目录、会话分支和工作区根变化时，会话仍可查看紧凑结果卡。完整结果仅从提交成功的原会话卡读取，读取过程沿用现有服务生命周期。停用或更换服务时，打开操作应结束并保留紧凑结果。

先安装新契约并独立验收 Harness，再接入 LLM 会话卡。安装验收使用真实本机 WSL vLLM，固定超过 20 条的授权命中和未授权子目录校验词。核对原始模型请求、投影摘要、界面完整结果、冷启动零模型请求和零重新检索。回归覆盖旧 Harness、损坏产物、其他会话与历史副本、取消或停用、文件变化后打开旧匹配，以及完整结果从未进入普通问答或工具续调。

## 大型工作区文件读取产物

C-01 复用前述私有存储的原子写入和摘要校验，增加类型独立的文件读取产物。原有审批和执行检查点通过后，Harness 给可选授权方提交本次已核验的选择及单次票据。授权服务缺席或明确只批准节录时沿用原读文件流程。获准留存的结果按原始 UTF-8 保存，范围为大于 4 KiB 到 4 MiB。已验收的模型工具结果仍包含相对文件名、行号及最多 4 KiB 的节录。

原收据被接受后，Harness 保存快照并用动作完成记录绑定标识、工作区和三个摘要，再向授权方交付本地引用。取消、撤回或发布出错时阻止结果继续释放。冷启动可在原文件已移除、Files 停用的情况下打开已存快照。每次打开均需当前授权方校验范围，并复核完成记录和正文摘要。A-04.3 负责 LLM 对用户的留存选择、原会话查看和当前轮次引用。 [Harness 0.12.0](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.12.0)

A-04.3 在 LLM 0.38.0 提供对应该能力的会话入口。审批单独记录本地留存选择，历史只在原成功结算的 Run 保存产物引用。打开原文时，LLM 先核对本地历史所有权和当前工作区，再为 Harness 发放一次性许可。用户可在直接问答中选择并批准发送最多 4 KiB 的节录，发送前重新核对选区字节和摘要。 [安装验收](ai-implementation.md#读取产物会话引用验收)
