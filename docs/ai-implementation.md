# Loom AI 分仓实施专项

> 本文记录 Loom 1.x 的 AI 套件。Loom 2.0 独立发布，旧原生包需按工作台契约 8 重建。参见[当前安装指南](windows-installer.md)。

**Loom 1.1.0 已发布八个独立 AI 插件。** 参见[正式包、安装与升级](ai-1.1.0.md)和[拆分计划、边界和验收记录](ai-plugin-split.md)。桌面拥有「开始」页，UI 贡献抽屉会话视图，Session 管理历史与任务，Compaction 提供可选摘要，LLM 仅负责模型网关。Agent、Harness、Files 和 Materials 各自发布。

## 契约 6 历史记录

下文用于核对既有功能、设计取舍和历史版本。涉及单装 LLM、独立 AI 页签和五包布局的描述只适用于旧版。

**目前有五个独立可安装包。** 首批四包是 LLM、Agent、Harness 和资料工具。第五个可选包提供工作区文件浏览和内容查找。LLM 单装已用 WSL 本机 vLLM 完成多轮问答，四包组合使用同一个模型走通资料审批、读取、引用和计划生成。

**Agent 编排框架选用原生 C++ 的 Wuwe v1.0.0。** `llm_agent_runner` 驱动模型调用、工具请求与后续回合，同一个运行器也驱动「自动选择技能」。`plan_runner` 调度可恢复的「读取资料并生成摘要」，`team_runtime` 将本轮文字交给审阅子 Agent。框架只在独立的 Agent 插件内链接。LLM 拥有模型连接和会话界面，单独安装即可多轮问答。Harness 拥有动作授权、审计和工具执行分派。[框架选型与边界](#ai-06-编排框架选型2026-12-08)

首期交付四个独立建仓和发布的 Windows x64 插件，包括 LLM、Agent、Harness 三个基础包和首个资料工具包。LLM 单装即可使用 dsh 风格的会话界面直接问答。Agent 和 Harness 就绪后，同一界面可发起增强任务，显示工具执行、审批、进度和产物。核实可用的 dsh 功能按实际的模型、运行时、系统权限和外部依赖逐项验收。本专项以四个成品包的接口和安装记录为实施基线。[架构提案](ai-architecture.md) · [功能清单](ai-dsh-capabilities.md)

## 项目与交付边界

| 仓库 | 包类型 | 首个版本的插件身份 |
| --- | --- | --- |
| `Loom-AI-LLM` | `business`，使用 `QtUiPluginSdk`，提供 AI 工作台页签 | `loom.ai.llm` |
| `Loom-AI-Agent` | `service`，使用 `QtPluginSdk` | `loom.ai.agent` |
| `Loom-AI-Harness` | `service`，使用 `QtPluginSdk` | `loom.ai.harness` |
| `Loom-AI-Tool-Materials` | 独立发布的首个工具服务包，使用 `QtPluginSdk` | `loom.ai.tool.materials` |
| `Loom-AI-Tool-Files` | AI-05 可选文件服务，使用 `QtPluginSdk`。向 LLM 界面提供目录浏览、内容查找、变更审阅及本地文件预览 | `loom.ai.tool.files` |

各仓库建议位于 Loom 的同级目录。模块 ID 为对应插件 ID 加 `org.` 前缀，初始包版本为 `0.1.0`。跨仓通过安装后的 `LoomAiContracts` 组件与 PluginRuntime SDK 对接，组件独立安装供编译使用，不占用宿主插件名额。各仓拥有自己的构建、发布与夹具，以回归用例确认替换兼容性。[SDK 消费指南](sdk-consumer.md)

### 公开发布

契约 7 的历史安装包见[八插件正式版](ai-1.1.0.md)。以下为契约 6 的历史版本。

五个插件在 GitHub 的 `03PIE-Eve` 名下独立开发和发布。各仓从审核后的 `main` 创建版本标签，安装包由对应的 GitHub Release 提供。下列版本已核对远端提交、发布标签和公开下载包的 SHA-256。

| 插件 | 已发布版本 | 提交 | 安装包 |
| --- | --- | --- | --- |
| LLM | `0.51.0` | `57ac017` | [Release](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.51.0) |
| Agent | `0.21.0` | `007572d` | [Release](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.21.0) |
| Harness | `0.12.0` | `f405cd3` | [Release](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.12.0) |
| Files | `0.6.0` | `d37bbbd` | [Release](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.6.0) |
| Materials | `0.1.0` | `75f836a` | [Release](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.1.0) |

Files 0.6 提供工作区浏览、查找和预览部件，LLM 0.14 将它挂载到会话右栏。历史验收目录 `.verification/ai05-agent-query-installed-92823c53/` 保留了 LLM 0.13 和 Files 0.5 的安装组合，供兼容性回归使用。同一模块 ID 和版本在安装目录中绑定发布指纹，升级时安装递增版本的成品。接口契约与 Wuwe 使用各自的版本号。

LLM 0.14.1 的源码测试 36 项、安装验收 23 项均通过，另行验证了 Files 0.5 和 0.6 在同一份会话历史上的升级及回退。单装验收覆盖首次发送、工作区隔离、冷启动恢复与显式路径优先。公开安装包 SHA-256 为 `E25714B53CC24CBBAC5B7D8BBA890DA5674145D4398B52349FE8F8761FBC4174`。

### 在桌面使用本机 WSL 模型

1. 启动 WSL 中已有的 vLLM 服务。在 Windows 上用 `Invoke-RestMethod http://127.0.0.1:8000/v1/models` 查看服务列出的模型标识；本机验收返回 `qwen35-4b`。
2. 从 LLM 的发布页下载 `loom_ai_llm.pluginpkg`，在 Loom 扩展管理器安装并启用。从 LLM 0.14.1 起，首次打开 **AI** 页签时会自动打开当前工作区的默认历史。已有历史可用 **选择其他任务历史…** 保存路径，重启后加载；显式 `historyDir` 优先。
3. 在页签的模型设置中选择 **本机 vLLM**，填写 `http://127.0.0.1:8000/v1/chat/completions`，点击 **刷新列表** 选择模型并保存。在底部输入问题，后续可直接追问或停止生成。
4. 需要资料审批时，从对应发布页下载并安装 Agent、Harness 和 Materials 包。在同一页签切换到 Agent，选择 **读取所选资料**，添加文件，确认本轮发送范围。模型提出读取动作后，页签显示文件名、资料标识和摘要，批准后才取出正文。
5. 选择 **制定计划** 可以用自然语言生成待办清单。勾选状态保存在该会话；切回直接问答即可继续聊天。
6. 长会话可以打开 **会话摘要** 或输入 `/compact`。界面显示将要发送的问答、接收模型和端点。先生成并预览，再选择是否应用。原始回答仍可查看，随时可以恢复完整历史。
7. 在 Agent 模式选择 **读取资料并生成摘要**，选一份资料并确认本轮端点。批准读取后，时间线依次显示读取和摘要两步。若任务中断，从原任务重试可核对上一次读取的收据。无法核对时，界面提示中断原因。
8. 需要浏览工作目录时，加装 Files 包。在侧栏选一个命名工作区，打开 **浏览工作区文件**，选择目录。在右栏展开文件树、预览文本，点击 **加入本轮资料** 并确认发送后，所选内容才进入模型请求。LLM 加 Files 即可使用此入口。
9. 选择 Agent 预设 **委派文字审阅**，将要审阅的段落粘贴到输入框并发送。原页签显示子任务开始、完成和审阅报告。子任务只收到固定角色说明和本轮输入。移除增强插件后，原会话仍能重开查看报告。
10. 在输入框键入 `/loom.summary` 后按回车，或在 Agent 预设下拉中选择 **结构化摘要 (1.0.0)**。输入文字并发送。页面会显示所选版本和本轮范围，响应历史会记录实际激活的技能。若要装载本地文本技能，通过 Agent 实例的 `skillsDir` 选择可信的本地目录，按 Wuwe 格式为每个直接子目录编写 `skill.json`，声明指令文件的大小与 SHA-256。更新后重新启用该 Agent 实例并重新选择版本。[Wuwe 包格式](https://github.com/lkimuk/Wuwe/blob/v1.0.0/docs/skills.md)
11. 在文件右栏输入 **查找文件内容**。可搜索整个关联目录或文件树中选中的子目录。选择命中并点击 **打开匹配行**，Loom 核对摘要后定位原文。如果文件已经修改，重新查找可获取新摘要。预览和搜索均在本机完成，加入本轮后的发送许可仍由用户确认。
12. 在已有会话中打开 **会话提醒**，填写标题、提示内容和首次本地时间，选择仅一次或每隔若干分钟。提醒到期后可在原会话的收件箱中查看。选择 **加入草稿** 可将提示用于后续问答。
13. 使用新版 Harness 可安排每日、每周多日和五字段 Cron。选择时区后，界面显示规则和下一次发生时间。Cron 的五列依次为分钟、小时、日、月和星期，可填数字、列表、闭区间及步长。Windows 版按照 Qt 可用的 IANA 时区标识显示选项。
14. 为会话所在工作区关联目录，并在发送前勾选 **记录本轮文件变更**。回合完成后，从消息末尾打开 **审阅本轮文件变更**，右栏显示观察到的新增、修改、删除及逐行差异。重新打开工作台时可查阅持久清单和采集时间，差异正文仅在本次打开期间可查看。
15. 在 Agent 预设中选择 **自动选择技能** 后输入本轮任务。模型可从已展示的文本技能中选择一个确切版本，也可直接回答。会话记录实际选中的版本及激活结果。手动技能入口仍见第 10 步。
16. 在工作区文件树选中图片或 PDF 可在右栏预览，支持适应窗口、原始渲染比例和 PDF 翻页。PDF 已修改时，用 **重新读取首页** 打开新版本。在 `.md` 或 `.markdown` 文件中可勾选 **格式化 Markdown**，取消勾选即可回到原文。
17. 安装 LLM 和 Agent 后，在会话中输入 `/goal` 或打开 **目标**。填写文本目标并设置最多工作轮数，核对模型和端点后点击 **保存并开始**。上一轮报告写入会话后才可能启动下一轮。可通过目标窗口暂停和恢复，重开后用 **恢复执行** 继续此前的目标。
    LLM 0.49.0 搭配 Agent 0.19.0 时，授权窗口也会说明模型可读取当前目标并提议暂停。提议获准后先保存本轮报告，再暂停。还剩工作轮数时可手动恢复。
    使用 LLM 0.50.0、Agent 0.20.0、Harness 0.12.0 和 Files 0.6.0，在文件面板选定目录，再在目标窗口启用 **允许申请检索**。模型提出查询后，另行批准实际查询和目录。报告下方的 **本轮工作区匹配** 可回看原轮及定位命中行。
18. 安装 Agent、Harness 和 Files 后，在已关联目录的工作区内选择 Agent 预设 **查找工作区内容**。右栏可选整个目录或子目录。确认范围和本机模型后输入问题，模型提出查询时会话会显示审批。批准后匹配节录才进入后续请求。在回答下打开本轮匹配，可在右栏核对原文和行号。
    安装 LLM 0.51.0 和 Agent 0.21.0 后，可输入 `/loom.workspace-search-review` 选择 **工作区检索审阅**。先确认技能版本、目录和本机模型，再批准模型提出的字面查询。原会话可重开报告，并通过 **本轮工作区匹配** 打开核验后的原文件行。
19. 在工作区右栏的查找方式中选择 **路径通配** 或 **正文正则**。如需限制正则查找的文件，可填写 `*.{cpp,hpp}` 一类的路径筛选。路径通配结果可直接打开文件，正则结果可打开命中行并定位具体范围。

20. 使用 LLM 0.15、Agent 0.8、Harness 0.7 和 Files 0.6，在「查找工作区内容」中批准查询后，模型可再提出读取本轮结果中的一个文件。核对审批卡上的路径、节录上限和接收端点后，再确认是否读取并发送。

21. 使用 LLM 0.16、Harness 0.8、Agent 0.8 和 Files 0.6，点击回答下的 **本轮工作区匹配** 查看同一次检索返回的更多本地命中。可选中匹配查看节录并打开对应文件或原文行。

22. 使用 LLM 0.18、Harness 0.10、Agent 0.8 和 Materials 0.1，在已有会话打开 **定时摘要**。选择 UTF-8 文本并填写指令。可选一次、每日、每周或 Cron。周期预约需核对时区、有效期、执行上限、资料快照及本机模型。可在原会话撤销已有预约。

23. 使用 LLM 0.19 和已启用视觉的本机 vLLM，在模型设置勾选「模型支持图片输入」。选择直接问答并添加一张 PNG 或 JPEG，核对收件模型和端点后发送。历史保留图片文件名，普通追问可使用获准的问答文字。
24. 在原会话打开「会话提醒」。可以手动编辑，也可在三包升级后选择「用文字管理…」，核对本机模型和请求范围后提出查询、新建、修改或取消。新建、修改和取消需要分别确认显示的提案。指定单次时间时可勾选「指定单次触发时间（UTC）」。
25. 纯文本直接问答可在模型设置选择「自动压缩长对话上下文」。仅在使用同一个本机 vLLM 模型和标准回环地址的会话中处理。使用「会话摘要」查看或恢复原有上下文。
26. 在完成「委派文字审阅」后，从回答或页头「子会话」目录打开只读审阅。会话区域显示该次任务、模型与报告，可从子页目录切换同一父会话的审阅、导出 Markdown，或点击父会话名称定位原回答。仅安装 LLM 时也能打开已保存的审阅。
27. 完成「制定计划」或「读取资料并生成摘要」后，从页头打开「交付物」。选中条目可以定位原回答，或预览和导出 Markdown。仅安装 LLM 的工作区也能查看已保存的报告。
28. 打开已有会话后，从页头点击「会话统计」。窗口显示任务、运行、完成运行、模型调用和 Token 用量。模型未报告用量时显示「未报告」。从历史建立分支时，原任务和运行会随分支继承，模型用量按实际发生的会话计数。
29. 从历史消息打开已发送图片的预览。原文件移动或删除后，仍可在原会话查看其快照。切换会话、工作区或归档范围时会关闭预览。
30. 在「会话统计」中选择「查看诊断…」，预览最近 100 次运行的脱敏记录。选择保存路径后可导出同一份 JSON。报告保留运行状态、重试、审批与工具失败标记和已记录用量。
31. 使用同一本机模型和地址发送纯文本追问时，如果原会话有图片或资料，选择「包含历史」可启用对获准问答文字的自动压缩。已有图片和资料仍可在原历史中查看。「仅发送本轮」只提交新问题。
32. 使用 LLM 0.29.0 发送含文本资料或 PNG、JPEG 图片的直接问答时，启用「自动压缩长对话上下文」并确认附件授权。同一本机服务使用同一份获准快照计量和回答。选择「仅发送本轮」时仍核对本轮完整输入的预算。服务无法计量时保留草稿和已选附件，可关闭自动压缩后重新确认发送。
33. 使用 LLM 0.30.0 时，在「模型与凭据」中启用默认关闭的「自动生成首轮会话标题」，然后在新会话发送直接问答。首轮回答成功后，Loom 用同一本机 vLLM 模型和地址，根据首条问题的开头生成标题。生成失败时沿用从问题提取的标题，手动改名优先。仅安装 LLM 即可使用。
34. 使用 LLM 0.31.0 时，从会话侧栏打开「搜索会话内容」，勾选「使用本地全文索引」，即可按相关度查看当前工作区和归档范围内的提问及已完成回答。该选项默认关闭，按历史目录保存。较短的查询或索引不可用时使用字面匹配，点击结果可定位原问答。
35. 使用 LLM 0.32.0 时，在侧栏的「会话视图」中切换平铺、按工作区或按工作区树。视图和折叠状态按历史目录保存。点击内容搜索命中后，目录会展开所属分组并定位原消息。会话菜单可复制会话 ID。
36. 使用 LLM 0.33.0 时，侧栏默认按「最近提问」排序。拖动同组且置顶状态一致的会话，或从会话菜单选择「上移」「下移」，可进入手动排序。平铺和各工作区分别保存手动顺序，切回「最近提问」会重置手动顺序。
37. 使用 LLM 0.35.0 和 Files 0.6.0 时，关联工作区根目录后在输入框键入 `@`，用 Tab 或行尾箭头继续浏览，用 Enter 或点击插入带尾随斜杠的相对目录。含空格时自动加引号。发送前复核已选目录，失效时保留草稿。

本机采样的 Loom 运行目录带 Qt Core、Gui、Widgets 等现有组件。LLM 的公开历史采用静态编入的 SQLite，本机 vLLM 的 OpenAI Chat Completions 接口通过系统 WinHTTP 访问。Harness 独立管理执行检查点和私有记录。同一用例使用重放模型重复运行，真实联调使用 Windows 回环端点访问 WSL 已有模型，资料授权绑定本轮端点。服务启用认证时才需要凭据。候选包在干净的目标 Loom 运行树核对依赖和装载结果。[现有 WinHTTP 实现](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/blob/7c0048d0607b2d78e06d0aba5520a9ac4b4d6aa5/winhttp_exchange.cpp)

## 工作项及完成条件

| 编号 | 工作项 | 依赖 | 交付与完成条件 | 状态 |
| --- | --- | --- | --- | --- |
| AI-01 | LLM 单包问答 | 已验证的 SDK 模板 | 单包提供会话页、公开历史和流式模型网关。用重放及本机 vLLM 适配器验证多轮、停止、模型配置、用户给定材料和重启历史。 | 单包宿主重放、真实模型的会话控制器与传输测试已通过 |
| AI-02 | 契约与基础三包 | AI-01 安装基础 | 由 LLM 仓发布版本化的 `LoomAiContracts`。三个业务仓仅用安装后的契约、SDK 与各自夹具构建，随后用成品在干净安装树验证逆序启用、单边缺失、版本不匹配、退役与重装。 | 独立构建、实际安装、逆序与退役已通过；不兼容的 Agent v2 不能接入 v1 路由，单包问答继续可用 |
| AI-03 | Agent、Harness 与首个工具 | AI-02 的接口基线 | 模型请求经过 LLM 网关，Harness 处理授权、分派、取消及动作检查点，独立工具仓交付 `read_material`。用已有单 Agent 回合实现建立迁移对照。 | 迁移前四包重放和真实 vLLM 审批读取通过，检查点写入失败时读取正文次数为零 |
| AI-04 | 会话内的增强交互 | AI-03 可分派任务 | LLM 页签用公开事件显示可折叠的工具过程、就地审批、引用预览与报告导出。关页重开、丢失通知及停用增强包后，均可从已提交的历史还原同一轮次。 | 安装测试已验证审批、交付、移除增强包后重开历史 |
| AI-05 | dsh 可用能力分专项交付 | 按插件归属逐批验收和关闭 | 当前轮次按 B-07 目标操作、B-06 目标内检索、B-05 依赖型技能逐项交付。反馈、新模型协议、外部产物和外部接入按实际提供方分别立项。 | [实施批次](ai05-delivery-plan.md) · [独立扩展排期](ai05-extension-backlog.md) |
| AI-06 | 用 Wuwe 接管 Agent 编排 | AI-02 契约、AI-03/04 四包回归基线 | 交付一个使用 Wuwe 的 Agent 包，先替换单 Agent 主循环，再验收可恢复的有向无环图（DAG）工作流。其余包可独立发布。 | 四个迁移阶段已验收。已验证回合驱动、工作流恢复、超时和退役。扩展到首个子 Agent 后，含旧版升级的安装测试通过 11/11。 |

AI-01 可独立验收和交付。AI-02 的模型、Agent 和 Harness 接口定型后，各业务仓可独立验证假实现和真实实现。AI-03 与 AI-04 组合过关便可交付增强版本。AI-05 按责任仓逐项记录审核、合并、发布及安装验收，每个交付批次独立关闭。 [当前进度与完成条件](ai05-delivery-plan.md)

**Files 本期与后续扩展。** 本期以已验收的只读能力为交付范围，包括目录浏览、文本读取、检索、图片和 PDF 预览，以及文本变更审阅。CSV、TSV 可按 UTF-8 原文查看。CSV、TSV 表格视图、HTML 和 Office 专用预览、文件写入及编辑列为 Files 后续扩展，本期验收以现有只读能力为准。Files 负责后续专用预览，LLM 会话页提供右栏挂载入口。模型发起的文件写入和编辑由 Harness 负责动作授权和分派。[功能清单](ai-dsh-capabilities.md#loom-阶段实测)

一次性定时资料摘要的许可、调度、会话结算和重启验收见[定时执行用户已授权的资料摘要](ai-scheduled-workflows.md)。

会话目标按独立工作轮准入，工作轮由 Wuwe 执行，LLM 保存同一会话的目标与报告。设计和验收条件见[会话目标与跨轮续跑](ai-goal-rounds.md)。

**AI-05 工作区文件验收。** Files `0f4866a` 使用独立安装的契约 1.5；LLM `44fe304` 按工作区保存根目录身份，按需获取直接子项，预览后再按原始字节的 SHA-256 核对附件。每个目录最多返回 512 项，单份文本最大 4 MiB。服务回归在本地 NTFS 上验证了目录替换、联接点、硬链接、取消、停用和重挂。UNC 路径支持取决于共享能否提供稳定身份和规范路径，实际 SMB 共享尚待验证。

Files 的发布预设测试通过 2/2，LLM 测试通过 25/25。安装测试 `1856222` 在同批候选包上通过 9/9。在单独的 Files 用例中，仅装 LLM 先回答一次，加装 Files 后只发送一次获准的文件。浏览、重新打开和切换目录期间，回环记录中的模型调用为零。隔离目录 `.verification/ai05-files-installed-f3355d1a/` 保存已验收的五个包、`tests/Testing/Temporary/LastTest.log` 及 `tests/artifacts/` 截图。该组合的 Files SHA-256 为 `2F589279DA115CA1A2F49FEDA165D47F2E82ECD293BCD09E18109D2ABBD24071`，LLM 为 `C4AD4852610566CF6559E72E1B73688D6CE71B4781E1100E004850B4429490E9`，其余三个包见下文阶段 4。

**AI-05 工作区内容查找验收。** Files `02c998b` 通过 Contracts 1.8 提供可选服务。最多检查 5,000 个目录项、读取 32 MiB、遍历 32 层并返回 100 条匹配。LLM `ae1c272` 在文件右栏显示文件、行号及节录，打开时复核文件 SHA-256。安装测试 `f3af91d` 通过 13/13，覆盖同名文件、子目录范围、变更后的拒绝、旧包继续浏览，以及 Files 0.1.0 在同一工作区升级到 0.2.0 后重开。请求审计确认只有用户批准的新版文件进入 vLLM。Files 包 SHA-256 为 `5A7FF63DB30E05772F07BC38586F0FB65DC906D436EADA87A5CDF33059E0F74A`，当时的 LLM 包为 `7ADCCB535ACBC67CFE03AAA7478C6A8B0680C9B1880ADE9231B7B6BB673E898A`。该批次记录位于同级 `.verification/ai05-file-search-installed-2cc677f3/tests/`，实测截图含 `artifacts/search-scoped-line.png`。

**AI-05 手动文本技能验收。** Agent `d3107dd` 将 Wuwe 1.0.0 的目录加载、注册、版本及依赖解析、激活编入自身 DLL。LLM `a30b195` 以 Contracts 1.7 的独立模型接口核对当轮选择和实际指令摘要，使用 WSL vLLM 发送所选文本指令与本轮输入。会话历史、附件及工具不进入这一路径。外部目录在 Agent 实例启用时读取。工具或知识依赖、非文本资源与无效的资源摘要均会让对应包不可选。[Wuwe Skills](https://github.com/lkimuk/Wuwe/blob/v1.0.0/docs/skills.md)

Agent 测试通过 5/5，LLM 通过 29/29，固定五包的桌面安装测试 `154528c` 通过 12/12。实际模型调用核对了外部技能和内置技能的指令、普通问答及技能退出。冷启动保留已生成报告，撤掉外部技能目录后原技能不能再次启用。LLM 0.3.0 包的 SHA-256 为 `93E2BEB0A06E660C4B16BBA5E4C6D81808B0BE264ACE242CC9846C272AAEF291`，Agent 0.3.0 为 `D5144191B86BB0FE6A404261AA0F62A22B2C427257ECDF1D55AA94BEFE4B5F77`，其余三个包沿用下文的升级组合。日志位于候选目录的 `tests/Testing/Temporary/LastTest.log`，实测界面见 `tests/artifacts/skills-summary-report.png`。

**AI-05 自动选择技能验收。** Agent `3b9994b` 让 Wuwe 的 `llm_agent_runner` 驱动一次技能选择或直接回答，选定版本由 Wuwe 的注册表、解析器和激活器核实。LLM `e1c293a` 通过独立的 Contracts 1.12 `SkillRoutingPort`（`6c97f8b`）核对本轮端点、版本及指令摘要。选择请求包含本轮文字与技能目录，应用请求包含核实后的指令与本轮文字。此预设的技能只提供文本指令，支持工具及知识依赖的技能仍待单独验收。[dsh 技能调用](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/skill/tool-skill/src/index.ts#L74-L149) · [Wuwe Skills](https://github.com/lkimuk/Wuwe/blob/v1.0.0/docs/skills.md)

Agent 测试通过 6/6，LLM 通过 38/38，LLM 仓安装验收提交 `29b6551` 的五包组合连续两轮通过 **17/17**。本机 WSL vLLM 的 `qwen35-4b` 实际选中 `test.postmark@2.0.0`、应用该版本指令，并在普通问题中直接回答。安装用例还覆盖拒绝单次响应提出两个技能、核对私有资料未进入请求、重启后恢复技能记录。Agent 0.4.0 的包 SHA-256 为 `95B03687D7408674C0F25E25940E25DE206B71D07F4FFA3DDAFAB9B5BF5D6E7B`，LLM 0.8.0 为 `D874BA0424A8434093694B8F167B4BFB859C6365979A035800F043BC6DD9FA32`。该批日志及截图位于同级 `.verification/ai05-skill-routing-installed-4248a4a3/tests/`。

**AI-05 会话提醒。** dsh 将到期提醒和投递历史放在宿主调度服务，模型操作由会话 preset 开放。Loom 首段由 Harness 以契约 1.9 发布独立提醒服务，负责一次或固定间隔的定义、UTC 到期和待确认记录。LLM 按选定历史库的稳定身份收取提醒，将会话收件箱写入 SQLite 后才回传确认，首次接收时使用宿主铃铛通知。用户明确选用提醒正文时可将它加入当前草稿。普通会话历史及模型请求沿用现有入口。[dsh 的调度服务](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/schedule/schedule/src/index.ts)

提醒身份由数据库内的随机种子与规范路径组成。另一路径的副本保留已收到的条目，但使用自己的待收范围。会话关闭和重启使用相同位置，收件箱按提醒 ID 与到期时刻幂等入库。Harness 合并停机期间错过的固定间隔，保留最新待收实例。

Harness 的 `7eb0876` 和 LLM 的 `e2c85db` 分别通过 2/2 和 32/32。LLM 仓的安装测试 `2436b97` 在五个固定包上连续两轮通过 14/14。提醒用例跨进程验证了原库关闭后到期、同种子的异路径副本无法收取、原库只增加一条收件和一条铃铛通知、取消下一条日程、移除 Harness 后仍可打开收件箱并将内容加入草稿。模型 Run 与请求计数均为零。该批 LLM SHA-256 为 `C46D599F00E01C7FA79FCFC3AB661A266E14A5C0F13086F259207130E573E533`，Harness 为 `0DB21976FF60D135B63B0051F336E1237459BA084AC36D5400520391E07129DA`。记录位于同级 `.verification/ai05-reminders-installed-1c95191b/tests/`。

**日历提醒验收。** Harness `0bf08ec` 与 LLM `9d8f3c3` 用可选的 Contracts 1.10 服务发布日历规则，保持原提醒端口的读取、取消与确认。五字段展开采用固定版本的 supertinycron，时区转换采用 Qt。春季缺失时刻跳过，秋季重复时刻选较早的 UTC 时刻，停机错过多次时合并为最近一次。涵盖日月周匹配、30 分钟夏令时重叠及跨世纪闰日。存量提醒仍可读，新增日历规则后存档使用格式 2，降回旧 Harness 需恢复升级前的提醒目录备份。[Cron 解析器](https://github.com/exander77/supertinycron/tree/cd1a408cfbcd539a7696d2985ee1cc9b81b5207e) · [dsh 规则](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/schedule/schedule/src/domain.ts)

LLM 安装验收提交 `9a3d4f7` 的五包组合通过 **15/15**。同一个扩展目录从 Harness 0.3 升级到 0.4 后，真实时钟的 `Asia/Colombo` Cron 提醒在停机后恢复且只通知一次，下一日的同一时刻与周日程取消均跨启动保留。新版 LLM 配旧 Harness 继续使用基础提醒。当前 Windows Qt 数据可能只列出部分时区的有效别名，例如 `Asia/Katmandu`。该批 LLM 包 SHA-256 为 `14F7550FE63CA2EB2AE2A35D6A5CBD67A1CCDDC2ECD64876BFB09B7F17805EB0`，Harness 为 `C2F3915F280BA3D06BC7E044D433BE161B2FA18A445267ED7C5C5EFE3DF4029B`。同级 `.verification/ai05-calendar-installed-50e7f6e7/tests/` 保存验收日志和截图。模型创建日程和到期执行已授权的工作流仍按后续功能跟踪。

**AI-05 轮次文件审阅验收。** LLM 按用户本轮选择，在模型调用前和结束后让 Files 捕获同一关联目录。Files `e643912` 以 Contracts 1.11 发布可选审阅服务，只在本地处理已核验的 UTF-8 文件，按固定提交的 Google Diff Match Patch 算法比较逻辑行。两次捕获之间可能有其他程序改动文件，界面显示观察时间和覆盖状态。每次捕获最多 512 项、8 MiB，每文件最多 256 KiB，展示的每文件逐行差异最多 240 行。路径出现在持久摘要中时为安全的相对路径。完整差异为有界的内存数据，新进程可以回看已保存的清单。[dsh 改动记录](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/deliverables/workspace-changes/README.zh.md) · [差异库源码](https://github.com/google/diff-match-patch/tree/62f2e689f498f9c92dbc588c58750addec9b1654/cpp)

LLM `feebcbb` 与历史提交 `17e4306` 通过 36/36，Files Release 三组测试连续三轮通过，启用 AddressSanitizer 的构建也通过 3/3。LLM 仓验收提交 `4089895` 的五包安装组合连续两轮通过 **16/16**。真实问答期间改变指定合成文件，已核对三种变更、正确行号和增删计数。重开后仍显示本轮清单，未勾选的下一轮不会继续采集。实际 vLLM 请求未含文件正文或路径。该批 LLM 包 SHA-256 为 `7421669A4F499276104575B981BDCCABA16B313421AF18F7E7287E4CEBDF3084`，Files 为 `B93C01A327DC06F6AE456EC28EFA8E5C2929A55F03296286D00B7C1AF5197415`。候选目录的 `tests/Testing/Temporary/LastTest.log` 与 `tests/artifacts/review-local-diff.png` 分别保存验收和实测界面。

**AI-05 工作区文件预览。** Files 0.4 由独立的 Contracts 1.13 `WorkspaceMediaPort` 提供 PNG、JPEG、BMP、GIF、WebP 的首帧和 PDF 单页，LLM 0.9 在已有的工作区右栏显示。图片复用 Qt 解码器，PDF 复用 Windows.Data.Pdf。原档最多 16 MiB，PDF 最多 1,000 页，渲染长边最多 1,600 像素，返回的 PNG 最多 12 MiB。翻页核对原文件 SHA-256，工作区切换和插件退役会使旧预览失效。Markdown 使用 Qt 在本地排版，原文仍可查找及手动加入本轮。格式化视图关闭链接导航，嵌入图片显示空白占位。[dsh 文件预览](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/client/ui-sidebar-documentpreview/README.zh.md) · [Windows PDF 渲染 API](https://learn.microsoft.com/en-us/uwp/api/windows.data.pdf.pdfpage.rendertostreamasync?view=winrt-26100)

LLM `4862080` 的 Release 非 live 测试通过 31/31，Files `2247eef` 的 Release 和 AddressSanitizer 测试均通过 5/5。安装验收提交 `5e43658` 在冻结五包上通过 **18/18**，用原安装目录从 Files 0.3.0 升到 0.4.0。测试读取窗口实际显示的颜色，核对 PNG 原始尺寸、PDF 各页、源文件修改后的失效提示及冷启动重开。实际 WSL vLLM 仅收到明确发出的两条普通问答，SQLite 没有保存任何预览资料。Contracts `d209cd3` 增加一个头文件，原 1.12 公共头文件逐字节相同。该批 LLM SHA-256 为 `69435D81018C5F264B8D8450BFCFC463F9E55044EF0E574D31EC8EB839D454A7`，Files 为 `734885E7989735740725E851D214B239C4763073EDA388A6E7C5471871B0CE37`。同级 `.verification/ai05-media-installed-474e079d/` 保存五包、验收日志和截图。

**AI-05 会话目标验收。** Agent `a1afc24` 使用 Wuwe 执行 Contracts 1.14（`440f3fa`）准入的工作轮。LLM 的 `323176a` 核对模型报告，`7e3f1fe` 原子保存目标、轮号和所属 Run，`969f9fc` 在会话中接入 `/goal`、取消及恢复。首批目标为文本任务，安装 LLM 和 Agent 即可运行。普通问答仍可独立使用，默认上下文和会话压缩仅使用普通会话轮次。模型直接管理目标及调用外部工具按后续能力跟踪。[会话目标设计](ai-goal-rounds.md)

Agent Release 通过 7/7，LLM Release 非 live 通过 34/34。安装验收 `7052096` 通过 **19/19**。本机 WSL `qwen35-4b` 实测同一会话自动推进两轮，审计确认第二轮收到第一轮已提交的原报告，普通追问未带入目标内容。另一用例在第二份真实模型响应交给宿主前强制关闭进程，重启后保留第一轮报告且未自动调用模型，用户恢复后用新的第三轮完成目标。还验证了旧版 Agent 与 LLM 单包的普通问答。该批 LLM SHA-256 为 `21261772BD734A089E700627F0A47EE979F7270DF67C5A267239747D4A9A57E1`，Agent 为 `8DEB9D0B6C2610738669CE2270188EED1A048102833097B6974BC8AD6EAA0852`。同级 `.verification/ai05-goal-installed-fff4a51c/` 保存五包、验收日志和 `tests/artifacts/goal-resume-confirm.png`。

**AI-05 Agent 工作区检索。** Agent `421f3bc` 通过 Wuwe 运行 `search_workspace_text`，把原始模型调用 ID 和本地动作 ID 一起交给 Harness。Harness `2a81ef0` 使用现有审批、取消与落盘流程，按授权范围调用 Files，保存可核对的结果摘要。LLM 的 `cfbdabb` 和 `a3ea03f` 在 Contracts 1.15（`f3a9ee2`）上实现端点授权、一次性查询许可、工具结果复核和会话命中记录。Files 0.4 继续提供同一原生搜索服务。每个检索回合允许一条字面查询，后续模型请求最多收到 20 条、4 KiB 的结果。历史命中记录只保存查询、相对路径、行号和摘要等元数据。 [Agent 工作区检索设计](ai-workspace-agent-search.md)

Agent Release 通过 8/8，Harness 通过 4/4，LLM Release 非 live 通过 35/35。安装验收 `123a52e` 使用冻结五包通过 **20/20**。本机 WSL `qwen35-4b` 返回的原始调用 ID 与 Harness 收据一致，批准后的模型请求只包含选中子目录的匹配，正文 SHA-256 与收据一致。拒绝用例没有目录权限取用或后续模型调用。重启保留命中，打开可定位原文，文件替换后旧摘要会拒绝预览。旧 Harness 仍可提供原有 Agent 预设。该批 LLM SHA-256 为 `93B1DAEE8626276BD77157F08FC07B732F49CF7E6245FBE27EE794BB2CD4C362`，Agent 为 `CDB46CCF1A52358BF9BA6B76D3C240B20A38797C390E5B26308F0031F18AF4B0`，Harness 为 `BAEE2F70B04E11B490EC12175540CFC0DA3A5EE78861A28BC8B5F21DE0D173EF`。同级 `.verification/ai05-agent-search-installed-5ea172c9/` 保存该批包、验收日志及 `tests/artifacts/agent-search-verified-line.png`。

**AI-05 工作区通配与正则检索。** Files 0.5 通过 Contracts 1.16（`507573d`）提供可选查询端口。Files 的 `46a84d4`、`bb64cf6` 和 `dbe08a9` 将 ripgrep 同源匹配库静态编入 Windows DLL，用原生句柄遍历授权目录。路径通配支持递归和花括号分支，按文件修改时间排列。正文正则支持路径筛选和授权目录内的忽略规则，命中可按原文件 SHA-256 和 UTF-16 列范围重开。LLM `a859f6b` 提供右栏入口，旧 Files 继续支持字面查找。Contracts 1.15 的既有公共头文件逐字节相同。 [工作区检索设计](ai-workspace-agent-search.md)

Files Release 7/7 连续通过三轮，LLM Release 35/35。用 dsh 锁定的 Microsoft Windows ripgrep 发行件对照了路径排序、递归与花括号通配、ignore 规则、include 优先级和 Unicode 范围。冻结五包安装用例 `0ab645e` 通过 **21/21**。专项使用同一个工作区从 Files 0.4 升到 0.5，验证右栏范围、零宽匹配、文件替换后拒绝旧命中及冷启动重查。模型回环代理和 SQLite 审计分别确认该用例零模型请求与零会话材料。该批 LLM SHA-256 为 `7985F78B3CAF7B63A15422B03142B964609F13E3FB7CA619AB70B71A3B81C6D3`，Files 为 `CD2FDD4205A6889F8B8319CC4E6DF81C2E3475F35ECED1C3F75F0DDD6FFD9ACB`。候选目录保存五包及验收日志，右栏实测见 `tests/artifacts/workspace-pattern-regex.png`。

**AI-05 Agent 通配与正则验收。** Contracts 1.17（`6021843`）增加类型化查询和授权端口。Agent `79382cb` 由 Wuwe 驱动字面查询、路径通配和正文正则，单个回合最多派发一个。Harness `7ce0713` 与旧字面工具共用审批和原子回执，向模型最多交付 20 条、4 KiB。LLM `3f29766` 用原始模型调用 ID、范围摘要和结果 SHA-256 核对续调，`f628543` 在会话中恢复文件路径或经复核的 UTF-16 匹配范围。旧 Files 组合继续使用字面工具。

Agent Release 8/8、Harness 4/4、LLM 35/35。五包安装验收 `f6735e1` 在 100.39 秒内通过 **22/22**，其中 17 项使用本机 WSL vLLM。新用例核对了真实模型的通配与正则调用、拒绝后零查询和零续调、选中子目录与文件筛选、继续回答时原始调用 ID 和工具正文的 SHA-256、冷启动重新打开结果及原件变更后拒绝旧命中。保留 Files 0.4 的字面路径回归及 Files 0.4 到 0.5 的手动查询升级用例。候选目录保存 `tests/Testing/Temporary/LastTest.log` 和 `tests/artifacts/agent-query-regex-utf16.png`。LLM SHA-256 为 `03C167D89D6C035874AD9F474D26768E0DF5AC7BA62C0EEA3575C74FD9EE0957`，Agent 为 `1C1E785E655E2900B14BB64CE87C5041A3081DF68E63CA204E34F29C7F282430`，Harness 为 `C8126A70E94510A136769F59236AC84E4149717CA12D31B68BD6F58E50354577`。Files 沿用上一批验收包，资料工具 SHA-256 为 `409415659512E3B7DAC02CFD460C968FF8C10805EB8E138378C222DFD1D40981`。

**AI-05 Agent 同轮读取已发现文件。** LLM 0.15.0、Agent 0.8.0、Harness 0.7.0 使用 Contracts 1.19，搭配 Files 0.6.0。模型可在一次已批准的检索后提出读取其中一个文件。Harness 单独审批并保存读取检查点和回执，使用 Files 原生服务完成受限读取。LLM 复核相对路径、文件与节录摘要后，向本轮模型发送最多 4 KiB 的 UTF-8 节录。路径通配的审批针对该路径当前核验的文件。 [检索与读取设计](ai-workspace-agent-search.md#同轮按需读取已发现的文件)

LLM Release 36/36、Harness 5/5、Agent 8/8。使用已发布的四包组合，本机 WSL `qwen35-4b` 安装用例通过 1/1（6.55 秒），实际产生三次模型请求、两次独立审批和两份匹配的 Harness 回执，获准节录仅进入最后一次请求。冷启动重开后可核对会话卡片，无额外模型请求。旧版 Agent 和 Harness 搭配新版 LLM、Files 0.6 的通配与正则冷启动预览用例也通过 1/1（9.52 秒）。同级 `.verification/ai05-workspace-read-stage/` 保存安装验收和截图。

公开下载核对的 SHA-256 如下。

- LLM `C48C45388B116302EA5707364587C529A3BAD13C130737D70DBDE5308538CDCA`。
- Agent `F4C1D3A106DA8D2CD4F2FA37EF58ACFB384AC69A84EAD4A57BD7D9D1208A7C93`。
- Harness `45D707D69C36589505370E3DD2C1ED5D686BD94CFD2FFA295EAE9673BCCCC87A`。

**AI-05 大型工作区检索结果。** Contracts 1.20 新增可选只读服务。Harness 0.8.0 以私有产物保留 Files 返回的最多 100 条命中，模型续调继续使用最多 20 条、4 KiB 的投影。LLM 0.16.0 在原会话里用历史归属、工作区范围及摘要核对产物，再复用结果卡和 Files 预览入口。Agent 0.8.0 和 Files 0.6.0 沿用现有包。 [设计](ai-workspace-agent-search.md#大型工作区检索结果交付)

Harness 原生测试 5/5、LLM 36/36。11 个既有安装场景通过，新场景在真实本机 WSL `qwen35-4b` 上通过 1/1（14.15 秒）。会话卡取回同批 24 条，模型只收到其中 20 条。本轮两次独立审批和三次请求的正文、动作回执与摘要均已核对。重开、切换到 Harness 0.7.0、装回 0.8.0 全程零模型请求。恢复后可打开模型未收到的匹配，源文件改变时旧摘要拒绝预览。证据保存于同级 `.verification/ai05-workspace-search-artifact-stage/`。

公开下载核对的 SHA-256 如下。

- LLM `66301CE1257EFAA91C33898934EB03652531FCB2E9B222A6CD04B9519A8DC1E9`。
- Harness `706EF43E060277A51B7244207C7A390C43C12F6AB3D3F8C56C27D04769EE74DD`。

**AI-05 定时执行资料摘要。** Contracts 1.21 新增可选的一次性定时投递端口。Harness 0.9.0 复用计时、原子快照和到期确认，预约与普通提醒分别保存。LLM 0.17.0 保存原会话的批准、固定模型路线和资料快照，到期取得确认后调用既有 Wuwe 资料摘要工作流。Agent 0.8.0 和 Materials 0.1.0 使用原有成品。 [定时摘要设计](ai-scheduled-workflows.md)

Harness 原生测试 5/5，LLM 干净构建原生测试 36/36。12 个既有安装场景及新增定时安装验收均通过。新增用例使用本机 WSL `qwen35-4b`，在宿主关闭期间到期，重开后在 AI 页尚未打开时发出恰好一次摘要请求。实际请求读取确认时的快照，原文件随后修改也未影响内容。核对了一条 Run、一份匹配读取收据和一次持久投递确认。撤销的预约和再次冷启动产生零模型请求。证据与界面截图保存于同级 `.verification/ai05-scheduled-workflow-stage/`。

公开下载核对的 SHA-256 如下。

- LLM `91D4EAE583EED3AEB3970FE0C01775A267680EEA38308FB6C05AA07F8A1F65A1`。
- Harness `EB4EA1DA24EC25E09DC507F91389CF4F36E3B71A23CC9F068E08D926120E0737`。

**AI-05 周期执行资料摘要。** Contracts 1.22 增加可选的周期工作流日历端口。Harness 0.10.0 支持每日、每周与 Cron 规则，按精确 UTC 时刻维护待确认投递。LLM 0.18.0 在原历史保存冻结快照、接收模型、许可有效期与可用次数。每次到期独立登记，获得 Harness 持久确认后才发起原有 Wuwe 摘要。[周期预约设计](ai-scheduled-workflows.md#周期性预约)

Harness 原生测试 5/5，LLM 原生测试 36/36。12 项既有安装回归、两项预约安装用例和两个新旧包组合均通过。实际本机 WSL `qwen35-4b` 在宿主重启后处理了两个相邻 UTC Cron 时刻，各产生一个独立 Run、读取收据及到期确认。核对了实际请求均使用批准时的快照，第三个时刻未发起模型请求。验收日志保存于同级 `.verification/ai05-recurring-workflow-stage/`。

公开下载核对的 SHA-256 如下。

- LLM `316D8CAC62BC23E7AD3D5B25A485D299333497DFF01E4DB2A2B374F39A2E6796`。
- Harness `9C24B215DE48E31B714F86079E2A3E9AF1E33E582F05B1D4878D695C3DD71E8E`。

**AI-05 直接问答图片附件。** LLM 0.19.0 可单包提供 PNG 和 JPEG 输入。许可绑定选择时的来源摘要和确切模型路线。历史保存重新编码后的独立图片快照，支持显式重试，兼容原来的 v10 历史库。

原生回归 36/36，既有安装回归 12/12，图片安装验收离线和真实模型各通过 1 项。本机 WSL `qwen35-4b` 识别实际安装包发送的合成双色 PNG，追问只使用文本。已核对替换源文件后须重新确认，以及删掉源文件并重启后的历史显示。公开下载 SHA-256 为 `CD9175C4491D87F55FA94B12745C54EC68744C1F8BD5422ED7316A3827BE1925`。

**AI-05 会话提醒管理。** LLM 0.20.0 提供原会话的手动编辑和文字入口，Agent 0.9.0 用 Wuwe 生成一次结构化提案，Harness 0.11.0 核对原始提醒快照后持久提交。Contracts 1.23 增加两个可选服务，原有 25 个公共头文件逐字节一致。旧 Agent 可继续手动编辑，旧 Harness 可继续使用原有提醒入口。[会话提醒设计](ai-scheduled-workflows.md#会话提醒管理)

原生测试 50/50，既有安装回归 12/12，新增安装场景离线和真实模型各通过 1 项。本机 `qwen35-4b` 完成五次提案，验收覆盖查询、批准新建、修改和取消、拒绝提案、保留用户明确指定的 UTC 时间、重启恢复和逐个旧包回退。证据保存在同级 `.verification/ai05-reminder-management-stage/`。公开下载核对的 SHA-256 如下。

- LLM `2A5FDBE1A3D6762B2B7ABA6C12FA110D7CD43C5B107728713A4A06550C3E4BE8`。
- Agent `64285B5E05F489851F6038DFF0953CFD103B776CA2E357046BC03F6534F7023A`。
- Harness `1E7EF56965A3BA6B1EEDA273A3CDF7BC4F8D5E3797CA3D1A2F7EC8AB6593EC72`。

**AI-05 会话提醒精确触发时间。** LLM 0.20.1 使用独立的可选 UTC 日期时间字段，替换 0.20.0 从自由文本提取时间并覆盖模型值的方式。装包回归分别核对用户选择的确切时间和正文带日期时保留的相对触发时间。原生 36/36，既有安装回归 12/12，新增离线及本机 `qwen35-4b` 安装场景各 1/1。证据在同级 `.verification/ai05-reminder-exact-time-stage/`。公开包 SHA-256 为 `6FDBE50F623E6F0D566425CED6683329754BDD0ED2B13F20A46C6B7B03F3E841`。

**LLM 0.20.2 更新来源。** 发布包声明 03PIE-Eve 仓库及数字 ID，GitHub Release 同时提供匹配归档摘要的 `plugin-release.json`。用公开版 0.19.0 和旧宿主验收覆盖安装，重开后保留原会话与工具读取。原生测试 36/36，公开归档 SHA-256 为 `097A1FFDE3636A4DF10BC4588F2A006CE9723D17D1D75023580FB422B1BBC90C`。

**AI-05 按模型预算自动压缩上下文。** LLM 0.21.0 单包可在模型设置启用自动压缩。确认当前标准回环 vLLM 地址与模型后，网关发送同一份待用文本消息到 `/tokenize`，读取实际 Token 数和上下文上限。接近上限时采用与 dsh 相同的完整轮次边界思路，保留最近完整问答和本轮问题，分批压缩较早问答。二次压缩只发送已有摘要与新覆盖的问答。自动摘要的同意范围绑定模型、地址与确切文本，旧摘要和原始前缀均在提交事务内复核。大段历史无法在三次压缩内腾出空间时，原草稿保留。 [dsh 压缩触发与重试](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/compaction/compaction-basic/src/index.ts#L158-L230)

原生测试 36/36，既有安装回归 12/12，新增离线和本机 WSL `qwen35-4b` 的 4,096 Token 实测各通过 1 项。实测覆盖预算内直接问答、首次压缩、重开零请求、重开后复用及第二次增量压缩，离线测试另核对取消后保留草稿与原摘要记录。原始问答在 SQLite 和会话界面均可回看。公开包 SHA-256 为 `AEF7000E4FC549DC5FCB27D039E4D073EBA58EEC62102E782B483E715D0DF53F`，日志在同级 `.verification/ai05-auto-compaction-stage/`。

**AI-05 独立审阅子会话。** LLM 0.23.0 将已完成并归属于当前会话的委派结果投影到只读子会话。分支只展示分叉点及之前复制的审阅，打开和导出使用该分支自己的记录。刷新保持当前报告，切换会话或工作区关闭旧报告。[dsh 子会话](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/client/ui-subagent/README.zh.md#L12-L29)

原生测试 38/38，既有安装回归 12/12，本机 WSL `qwen35-4b` 的子会话安装验收 1/1。实测核对一次父会话问答和一次审阅请求，重开进程前移除 Agent 和 Harness，随后从目录打开报告并导出相同 Markdown 字节。公开包 SHA-256 为 `9428AAE9640517A876F39AC1E3E46CA89945617E0D68C2428975E54857AA60F8`，日志在同级 `.verification/ai05-delegated-review-navigation-stage/`。

**AI-05 会话交付物目录。** LLM 0.24.0 在当前会话列出已提交的计划和资料摘要，包含定时摘要。每项绑定原回答的运行 ID，使用同一 Markdown 预览与导出，保留引用名称和标识。分支从自己的历史展示条目，预览随会话和工作区切换关闭。[dsh 交付物界面](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/client/ui-deliverables/README.zh.md#L28-L39)

原生测试 38/38，安装验收 14/14。本机 WSL `qwen35-4b` 实测覆盖普通问答、仅安装 LLM 后重开计划，以及从定时资料摘要定位、导出和重开。定时场景整段只有一次获准的模型调用。公开包 SHA-256 为 `56EFC91F6048FDADA0485F33C0E12BC9C7C835648F9753671C47782C54A091A7`，日志在同级 `.verification/ai05-session-deliverables-stage/`。

**AI-05 本地会话统计。** LLM 0.25.0 从当前会话的已提交历史读取任务和运行计数，以及实际完成并记录的模型调用。输入、输出和总 Token 采用模型报告的合计。相同会话刷新期间清空读数，成功后展示新快照。切换会话或工作区时关闭统计窗口。[dsh 会话统计入口](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/bundle/web-app/cordis.patch.yml#L100-L108)

原生测试 38/38，安装验收 14/14。用本机 WSL `qwen35-4b` 在仅安装 LLM 的环境核对任务、运行、完成运行、模型调用、用量和冷启动后的结果，另行验收空白草稿及其他工作区的统计范围。公开包 SHA-256 为 `3DEE27F21DEAB6BCF212BF5EB06726F328711826E9829B7F09BD0A7FC8765572`，日志在同级 `.verification/ai05-session-statistics-stage/`。

**AI-05 历史图片预览。** LLM 0.26.0 按会话、轮次、工作区及归档范围读取本地历史中已批准的图片快照。它按已显示的文件名和摘要校验数据，分支使用该分支自己的轮次。预览与当前模型路线、Files 插件和源文件路径无关。

原生测试 38/38，安装验收 15/15。合成图片用例核对了发送时、原文件删除后和冷启动恢复后的像素，审计确认只有原始图片问答和文本追问两次请求。其余安装回归包含本机 WSL `qwen35-4b` 实测。公开包 SHA-256 为 `EE2C76169A919B0F39D09AE443CC0178C3512433F6FD9838A7360734FA1AF555`，日志在同级 `.verification/ai05-history-image-preview-stage/`。[LLM 0.26.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.26.0)

**AI-05 会话脱敏诊断与导出。** LLM 0.27.0 按当前会话、归档状态和工作区选择查询原有历史库。报告记录最近 100 次运行，超过时标明截断。内容由限定状态、模式、相对序号、重试或继承标记、固定审批与工具标记和可选用量组成。界面预览和显式选路径保存使用同一份 JSON。切换或刷新历史会关闭诊断及保存窗口，旧请求随之失效。

原生测试 38/38，安装验收 15/15。历史测试核对字段白名单、重试、取消和重启、分支用量隔离和截断。使用本机 WSL `qwen35-4b` 的安装用例核对实际完成运行的预览、导出和冷启动后相同的快照。公开包 SHA-256 为 `8C110FBA898210322372C3641B09E1BC44B7B0E297B687E6C92BA5A667A587BE`，日志在同级 `.verification/ai05-redacted-run-diagnostics-stage/`。[LLM 0.27.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.27.0)

**AI-05A 含旧附件的授权历史文字压缩。** LLM 0.28.0 支持从同一标准回环端点和模型的旧图片或资料回合中压缩已授权的问答文字。在首次计量前逐条核对准许发送的消息与摘要范围。摘要覆盖全部旧轮时，遇到预算不足只计量已获准的摘要及本轮问题并保留草稿。事务内再次复核历史摘要、投影摘要和终点范围。

原生测试 38/38。安装验收包含离线请求审计、本机 WSL `qwen35-4b` 的实际 4,096 Token 预算与增量压缩，以及其余 15 项安装回归。离线用例核对取消、仅发送本轮、明确包含历史和重开，确保旧附件数据留在原历史库。公开包 SHA-256 为 `26051E340BBBE5B8657330AC7D08FD1C276C2B80B1A5F9CF648B7ACE0D27AC8A`，日志在同级 `.verification/ai05-authorized-history-compaction-stage/`。[LLM 0.28.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.28.0)

**AI-05A 本轮获准附件的预算与压缩。** LLM 0.29.0 将本轮已批准的文本资料或 PNG、JPEG 图片固化为快照。在支持附件计量的本机 vLLM 服务上，首次预算核对、压缩后的复核和最终回答使用同一份快照。摘要请求只包含较早获准的问答文字。服务无法计量完整输入时，发送流程停在入库前，保留草稿和已选附件。

原生测试 38/38。离线安装审计覆盖文本资料和 PNG 的仅发送本轮、明确包含历史、关闭确认、首次计量请求到达时替换源文件，以及服务无法计量后保留草稿。用本机 WSL `qwen35-4b` 核对一份合成文本附件，`/tokenize` 返回的 Token 数与最终回答报告的输入用量均为 52。用同一模型临时启用图片输入后，合成 PNG 的两项计数均为 99。试验结束后，原文本配置恢复并通过问答检查。真实本机文本压缩和其余 15 项安装回归通过。公开包 SHA-256 为 `DD84B1B9C1011014FABE3CE5529DC6BE3225285A9FBF9099E2655B3C9E458B6F`。日志在同级 `.verification/ai05-current-attachment-budget-stage/`。 [LLM 0.29.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.29.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/18)

**AI-05A 首轮自动标题。** LLM 0.30.0 按模型 ID 和回环地址保存启用设置。新会话的首次直接问答成功后，标题请求只使用最多 1,024 个 UTF-16 单元的首条提问和固定标题指令。写入前复核原会话、首轮运行和授权状态，已保存的标题随本地会话历史重开。

原生 38/38、安装 17/17。单包离线验收核对设置默认关闭、首条问题的截取与附件隔离、无效结果回退、手动改名、取消和冷启动恢复。本机 WSL `qwen35-4b` 的安装验收核对一次真实标题请求及持久化。构建和验收使用独立 SDK 目录。公开包 SHA-256 为 `72CB72CDAF04F14316A8EFF1FD5F913E4219CE892D865D98CB1628A4B453D785`，日志位于同级 `.verification/ai05-first-turn-title-stage/`。 [LLM 0.30.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.30.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/19)

**AI-05A 可选会话全文检索。** LLM 0.31.0 使用 SQLite FTS5 在内存中建立派生索引，首次遇到符合条件的查询时构建，关闭选项后释放。索引覆盖已提交的提问和已完成的回答，支持至少三个 Unicode 码点的连续片段，包含中文词内片段和标点。索引查询先按工作区和归档状态筛选，再按单条消息的相关度排序。较短或索引不可用的查询回退至现有字面匹配。搜索在本机完成，Files 文件查询和 Agent 工具检索各有独立的入口与授权。 [SQLite Trigram 分词规则](https://www.sqlite.org/fts5.html#the_trigram_tokenizer) · [DSH 会话全文检索](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/session-query/session-query-sqlite/README.md)

原生 38/38、安装 18/18。单包用例核对默认字面顺序、启用后的相关度顺序、短中文与标点、工作区和归档隔离、命中定位及冷启动的搜索设置。搜索阶段的模型请求数为零。用例还核对了原始历史内容和持久文件清单。其余安装回归包含 12 项本机 WSL vLLM 用例。公开包 SHA-256 为 `BAFBBDB4AA808E474778EAD626CE52CA75F9792A1893C2EE432E0E88C5FBDD6D`。日志位于同级 `.verification/ai05-indexed-history-stage/`。 [LLM 0.31.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.31.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/20)

**AI-05A 会话目录视图。** LLM 0.32.0 可在平铺、工作区分组与工作区树之间切换。工作区树按已登记目录的路径组件选取最近的已登记祖先。视图偏好按历史目录保存。三种呈现都使用原会话 ID、筛选和行操作。点击搜索命中后，按当前工作区及归档范围打开会话，展开相关分组并定位原消息。 [DSH 工作区层级](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/client/ui-workspace/README.zh.md#L34-L45)

原生 39/39、安装 19/19。单包用例覆盖三种视图、父子目录及同前缀目录、置顶、工作区与归档范围、冷启动折叠恢复、搜索定位及会话移动。该用例的模型请求数为零。原生 UI 用例另核对手动展开后的选中样式与切换会话后的滚动定位。公开包 SHA-256 为 `95AED339F38CCF636F613A6C5AC4AC646CEB2FD3AD1E997178142762C91C503B`。验收日志位于同级 `.verification/ai05-session-catalog-stage/`。 [LLM 0.32.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.32.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/21)

### 会话排序验收

LLM 0.33.0 完成 AI-05A 的 A-01。默认顺序取每个会话最后一次提交的真实提问。重新提问更新顺序，重试、定时任务和目标续跑保留提问顺序。仅复制历史的分支使用会话创建顺序。手动移动只改变当前筛选、分组和置顶范围内的可见位置。平铺独立保存，工作区分组与工作区树共用各工作区内的顺序。 [DSH 会话排序](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/client/ui-workspace/README.zh.md#L28-L36)

原生 40/40、安装 20/20，其中 12 项安装回归使用本机 WSL vLLM。排序单包用例从现有 SQLite v10 历史验证排序、筛选、归档、冷启动及恢复默认，模型请求数为零，SQLite 内容和结构一致。原生用例覆盖并发改名和拖动、排序模式的异步切换。公开包 SHA-256 为 `865A1D21FBFB0B753ED176BA598B0B5BEC59ADF214ECE436DA9472F234885060`，证据位于同级 `.verification/ai05-session-order-stage/`。 [LLM 0.33.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.33.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/22)

### 子会话导航验收

LLM 0.34.0 完成 AI-05A 的 A-02。子会话沿用父会话、父 Run、子记录三项归属校验。在原会话区域查看同一父会话的各份只读审阅。返回按原 Run 定位回答，保留父会话草稿与查找文字。切换会话、工作区、归档范围或失去当前记录时关闭子页及其导出预览。 [DSH 子会话目录与面包屑](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/client/ui-subagent/README.zh.md#L22-L35)

原生 40/40、安装 20/20，其中 12 项安装测试使用本机 WSL vLLM。专项安装用例核对现场从审阅回答打开、仅装 LLM 冷启动从目录打开、两次返回命中的 SQLite 原父 Run 与 Markdown 导出的一致性。模型记录只包含原问答与委派审阅两次调用，浏览、返回和导出均在本地完成。公开包 SHA-256 为 `FC2BF7C1F9B8F8D2235754532576CD991BE55B1DDC82746E616170C2EF328584`，日志和验收截图位于同级 `.verification/ai05-child-navigation-stage/`。 [LLM 0.34.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.34.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/23)

### 目录引用验收

LLM 0.35.0 完成 AI-05A 的 A-03。补全通过 Files 公共目录接口按级发现名称，选中后插入带尾随斜杠的相对路径。快速切换候选、会话或工作区时取消旧查找。发送前复核相对目录和登记的根目录身份，已发送的相对引用作为普通文字保存到会话历史。文件内容仍需在原有工具中获得许可后读取。 [DSH 目录引用](https://github.com/deepseek-ai/deepseek-harness/blob/687f282e8625c6b8d11ff58211a90524be2e4317/packages/client/ui-reference/README.zh.md#L26-L45)

原生 40/40、安装 21/21，其中 12 项使用本机 WSL vLLM。独立安装场景核对双工作区、键盘和鼠标逐级浏览、明确发送、冷启动、子目录删除与原路径根目录替换。回环测试只接收单装 LLM 的普通问答与已选目录的明确发送，消息和历史记录中只有相对引用。公开 Files 0.6.0 与验收包的 SHA-256 一致，为 `EF09FE064EB262A40C262FA092B0CBF2AC1EA5C5BE76F487F4DDB88577871015`。LLM 包 SHA-256 为 `1522265F1EA5EDED073916EE2C0BBC45B50E8369799E3D76ECE2183E8E6F9E71`，日志和截图位于同级 `.verification/ai05-directory-reference-stage/`。 [LLM 0.35.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.35.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/24)

### Agent 上下文计量验收

LLM 0.36.0 交付 A-04.1 的计量和冻结生成服务。Contracts 1.24 新增可选 `AgentContextPort`，27 个已有公开头文件的内容在统一行尾后相同。可由 Agent 选择省略较早的完整问答，LLM 保留最近一组、当前问题和审批后的完整工具续轮。模型路由及许可变化后，旧凭据失效。支持路由中的超限结果提供计量值，生成凭据仅在还有输出容量时发放且仅可使用一次。旧 Agent 和直接问答沿用原有入口。 [公共计量接口](https://github.com/03PIE-Eve/Loom-AI-LLM/blob/v0.36.0/contracts/include/loom_ai/agent_context.hpp)

原生 40/40、安装 22/22，其中 12 项安装回归使用本机 WSL vLLM。现有 Agent 源码使用 Contracts 1.24 独立构建和测试 9/9。安装专项使用实际 LLM 插件和测试 Agent，核对所有者批准、计量与冻结生成的消息和工具、超限、错误和重复凭据以及 Replay 回退。本机 `qwen35-4b` 合成请求的 `/tokenize` 和生成输入用量分别一致为首步 288、工具续轮 342，模型上下文窗口为 4096。公开包 SHA-256 为 `40595B6072FB201B0EEC13F4DB0797F0DECD0FC3E5175C0E1B32333E0D7924F9`，日志位于同级 `.verification/ai05-agent-context-stage/`，本机两步计量记录在 `.verification/ai05-agent-context-preflight/`。历史图像和通用工具产物引用分别在 A-04.2 与 A-04.3 验收。 [LLM 0.36.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.36.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/25)

### 历史图片引用验收

LLM 0.37.0 完成 A-04.2。直接问答从同一会话的历史图片预览选择「引用到本轮」，再为当前模型和端点确认发送。仅复用经会话、来源 Run、工作区、归档范围和摘要校验的快照。以前的问答文字可单独选择。撤销旧许可或来源失效时停止尚未发送的请求。新轮次保存已批准图片，冷启动可按原入口查看。归档图片留作只读预览。

Windows x64 原生 40/40、安装回归 23/23。其中工作区读取和检索产物的两个脚本在安装验收中核对了 Agent 0.10.0 的实际计量。独立安装同时验证两份同名不同像素的图片、删除源文件、取消和端点变更、重开、归档只读、错误摘要拒绝。授权后同一份保存快照进入合成端点和真实本机验收各自的计量与生成。仅装 LLM 时，WSL vLLM `qwen35-4b` 对引用图片的实际计量和生成输入均为 101 Token。验收后恢复原 8000 端口的文本配置并验证回答。公开插件包 SHA-256 为 `2464035D768E282D46AC4A32C86EBC5E1D6A1A267F790086B8B011F2428FB781`，证据位于同级 `.verification/ai05-history-image-reference-stage/`。 [LLM 0.37.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.37.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/26)

### Wuwe 上下文裁剪验收

Agent 0.10.0 完成 B-04。分析、资料和工作区检索等 Wuwe 回合在模型步骤使用可选计量口。完整输入超过预留输出后的预算时，尝试省略较早的完整问答，每个模型步骤最多计量七次，并使用最近测得的可用凭据生成。当前问题、最新完整问答和获准的工具续轮保留，原始会话历史仍可查看。计量口缺席或首次明确不支持时沿用原模型入口。计量故障、凭据失效或裁剪后预算仍不足时，本轮显示失败并可重新发起。

Windows x64 原生 10/10、安装回归 22/22，其中 12 项使用本机 WSL vLLM。工作区读取和检索产物的两个安装脚本扩展了审计，以允许计量并核对生成请求一致。独立安装使用真实 Agent 和 LLM 0.36.0。在 `qwen35-4b` 的 4096 Token 窗口，普通分析的完整输入为 4827，省略最早一组问答后计量与实际生成输入均为 98。资料工具场景完整首步为 5142，省略最早一组后首步计量与生成均为 413，真实 Harness 审批后的续轮计量与生成均为 508。冷启动保留原始历史。LLM 0.35.0 已验证旧入口，独立 HTTP 503 计量场景生成请求为零。公开包 SHA-256 为 `DD9CDFA3B0534F3F7B553B9D2E37FA86D0B8FE9016F6D2AF141A035F5F1508C2`，证据位于同级 `.verification/ai05-wuwe-context-stage/`。 [Agent 0.10.0](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.10.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/3)

### 大型文件读取产物验收

Harness 0.12.0 完成 C-01。已批准的 `read_workspace_file` 在原检查点和单次票据校验后，向可选授权服务核对原文留存选择。原始 UTF-8 大于 4 KiB、最多 4 MiB 时可保存在 Harness 私有存储。模型继续接收原有相对文件名、起始行和有界节录。授权方接受原收据后，Harness 保存快照并登记对应的产物标识。查看再次核对当前授权、完成收据和原文摘要。会话中的正式授权、查看及本轮引用由 A-04.3 接入。 [Contracts 1.25](https://github.com/03PIE-Eve/Loom-AI-LLM/blob/c5b271601d93524137ace0d0cfae1696e3b5968b/contracts/include/loom_ai/workspace_read_artifact.hpp) · [读写边界](ai-workspace-agent-search.md#大型工作区文件读取产物)

原生 5/5、已发布的 LLM 0.37.0、Agent 0.10.0 和 Files 0.6.0 组合安装回归 23/23。其中两个工作区脚本核对了 Agent 实际计量，合计 12 项回归使用本机 WSL vLLM。独立安装使用真 Harness、Files 与可控授权方，实测原文 27,067 字节，节录 4,094 字节。原文件移除且 Files 停用后，冷启动凭新许可读回同一份字节，错误范围、重复许可及篡改均拒绝。存储边界核对 4,194,304 字节及超出一字节。公开包 SHA-256 为 `1A020467FE9EF853C7B82EA01A06FCC3F52F8F8B13BFAD4551AB80AE7CCB3590`，证据位于同级 `.verification/ai05-workspace-read-artifact-stage/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.12.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-Harness/pull/6)

### 读取产物会话引用验收

LLM 0.38.0 完成 A-04.3。工作区文件读取审批提供默认关闭的「仅在本地保留文件原文」。核验后的引用随原 Run 的成功结算写入私有历史。查看时重新核对原会话、当前工作区及登记根、原动作和文件摘要。用户从只读原文选择至多 4 KiB 的文字，再单独确认本轮使用的模型。节录经相同选区和摘要复核后沿用直接问答的附件流程。归档原文可在原会话只读查看。

Windows x64 原生 40/40、安装 24/24。独立安装固定 Agent 0.10.0、Harness 0.12.0、Files 0.6.0，并使用本机 WSL vLLM `qwen35-4b`。三次 Agent 模型调用的计量和生成输入各自一致，依次为 607、513 和 863 Token。移除源文件并停用 Files 和 Agent 后，冷启动仍能查看同一快照。跨工作区、取消及超长选区未发出模型请求。批准的一行节录只随本轮问题发送，此次输入为 53 Token。公开插件包 SHA-256 为 `BA352FDCF6295D4C967D0D95489503096D71B38B6FD6B6EA3F50E21111FD3C01`，证据位于同级 `.verification/ai05-read-artifact-reuse-stage/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.38.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/28)

### 报告 PDF 导出验收

LLM 0.39.0 完成 A-05.1。在普通回答、交付物和委派审阅的报告预览中均可导出 Markdown 或 PDF。PDF 由 Qt 在本机生成，采用 A4 分页，支持中文、长代码和表格。宽表格按列分段，跨页表格重复表头。链接保留可见文字，嵌入图像以替代文字表示。选择框绑定原会话、报告及其预览窗口，切换或关闭时失效。写入失败可重试。

Windows x64 原生 40/40、安装 25/25。仅安装 LLM 的专项用例生成五份 PDF，分别核对普通中文三页报告、另一会话、委派审阅、交付物及冷启动重开的同一报告。逐页核对可打印区域，冷启动报告的文本和渲染结果一致，原 Markdown 与历史数据一致，整个导出用例没有模型请求。组合回归另行使用本机 WSL vLLM。公开插件包 SHA-256 为 `5445D25D6A324A8C6BD20FC1C85716CB664A0485B976471B0DFC5993E502A089`，证据位于同级 `.verification/ai05-report-pdf-stage/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.39.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/29)

### 宿主诊断关联契约验收

A-06.1 复用 `ui.output/v1`。插件在有效实例的宿主线程写入纯文本，宿主记录实际来源和实例代次。Ela 已有运行、来源、实例和文本筛选。当前输出和选定历史运行都可以用完整关联码检索。选择一个历史运行后，筛选作用于该次宿主启动。Run Logs 按物理宿主工作区归档，LLM 并行维护会话及 AI 分组的访问范围。 [输出 SDK](../sdk/include/plugin_runtime/ui/output.hpp) · [归档接入](runtime-logging.md)

在 Windows x64 上，用与 Loom 1.0.1 发布提交一致的宿主源码构建原生工作台验收程序，在 Qt 离屏环境装载发布清单固定的 Ela 1.0.4、Workspace Extensions 1.0.2 和 Run Logs 1.0.0。三个包的 SHA-256 均与公开发布收据一致。合成用例验证两个来源实例、当前输出的完整关联码筛选、关闭后再打开同一物理工作区的历史筛选，并确认另一物理工作区看不到原运行和关联码。验收日志与复现脚本在同级 `.verification/ai05-host-diagnostics-stage/custom/`。 [Loom 1.0.1](https://github.com/03PIE-Eve/Loom/releases/tag/v1.0.1)

### 会话运行关联码验收

LLM 0.40.0 完成 A-06.2。新运行在本地历史的准入事务中保存独立随机码。用户在会话诊断显式复制，从 Ela 输出选择当前或历史启动和 Loom AI 的 `ai-diagnostics` 通道后筛选。宿主只收到关联码与固定状态。旧记录和分支复制仍可查看原诊断，已有 JSON 导出格式保持兼容。宿主输出服务缺席时，单包问答、会话诊断和关联码复制均可使用。

Windows x64 原生 40/40、安装 26/26。专项以合成回环模型驱动成功、失败和取消，核对实时输出、真实来源实例、Run Logs 冷启动归档、跨会话切换、归档范围与旧历史。组合回归另用本机 WSL vLLM。公开插件包 SHA-256 为 `3EFA8AFE18FA81CE8DFD87AE780FA9304A09697F00711E0381467A849B5FA7D3`，证据在同级 `.verification/ai05-run-diagnostic-stage/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.40.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/30)

### Agent 计划审核提供方验收

Contracts 1.26 增加 `PlanReviewPort`。审批绑定历史库、会话、实际工作区、Run 和原始有序步骤。29 个既有公开头文件保持兼容，独立 C++17 消费方可安装和编译。Agent 0.11.0 只需现有规划网关即可发布审核服务。草案准备在 Wuwe 审批门返回，等待用户期间释放模型和工作线程。批准同一草案后执行一个本地步骤以确认清单，审核决定不访问模型或工具。 [契约审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/31)

Windows x64 原生 11/11，安装 25/25。以生产组件装载独立 Agent，在两个进程中由测试会话所有者保存并恢复同一草案。批准重试不调用模型，工作区变化和草案变化使旧摘要失效。另用已发布的 LLM 0.40.0、Harness 0.12.0 和本机 WSL vLLM 回归原有普通计划、问答、执行与恢复路径。公开插件包 SHA-256 为 `FC053C04542238602A9352030680B1F5B2B90C9A834FCB9D2A990491FB179076`，验收证据在同级 `.verification/ai05-plan-review-agent-stage/`。 [Agent 发布](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.11.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/4)

### LLM 会话计划审核验收

LLM 0.41.0 在 Agent 0.11.0 审核服务可用时提供「制定计划并审核」。原会话的 SQLite 历史保存冻结草案及明确的批准或拒绝。重开后可恢复同一决定，只有获批的清单进入正式交付物和后续模型上下文。归档、实际工作区变更和新草案使旧的待审操作失效。仅安装 LLM 时仍可直接问答。LLM 与 Agent 双包可审核计划。

Windows x64 原生 40/40，安装 27/27。双包以合成回环模型生成三份草案，核对冷启动、明确批准和拒绝、跨工作区旧操作、Agent 停用及清单只发布一次。审核与重开阶段的模型调用为零。旧的普通计划通过本机 WSL vLLM 回归。公开插件包 SHA-256 为 `2EC8E40768E25F25D360569400BD123338D56D02A9DBBEB25CCFDBED4D0F974E`，证据在同级 `.verification/ai05-plan-review-llm-stage/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.41.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/32)

### 用户询问契约验收

Contracts 1.27 增加可选 `UserQuestionPort` 和 `UserQuestionModelPort`。问题批次和答复绑定原历史库、会话、实际工作区、Run 及模型工具调用。答复覆盖每项问题，支持单选、多选、自由填写和显式跳过。共享回执按原顺序把选项标识投影为模型给出的标签。30 个既有公开头文件的 Git 内容一致。 [契约](https://github.com/03PIE-Eve/Loom-AI-LLM/blob/3e2d1f1942e8e3fc3e6e850a96a83fe086393fa1/contracts/include/loom_ai/user_question.hpp) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/33)

独立安装的 C++17 消费方通过 8 项测试、109 条断言，涵盖摘要、答复和替身的重开与取消。使用固定 Wuwe 1.0.0 的 SQLite 探针在三个进程顺次核对挂起、冷续跑和终态回看。首次挂起及续跑各调用模型一次，终态重开的调用为零。验收另核对 LLM 原生 40/40、Agent 原生 11/11 及已发布四插件安装组合。证据在同级 `.verification/ai05-user-question-contract-stage/`、`.verification/ai05-user-question-contract-probe/` 和 `.verification/ai05-user-question-wuwe-probe/`。Agent 和 LLM 的组合验收见下文。

### Agent 用户询问提供方验收

Agent 0.12.0 以 Contracts 1.27 发布可选询问服务。Wuwe SQLite 持有原模型工具调用和同一 Run 的检查点，Agent 支持按批次提交答复、显式取消及重开后续跑。等待时释放模型任务和线程。续跑采用可排空的独立执行器和计时器。询问日志保存在 Agent 的私有目录。插件彻底卸载时的日志清理仍需接入 Agent 自己的卸载回调。

Windows x64 原生 15/15，安装 26/26。实际安装的四进程专项使用测试网关验证两个待答批次、原工具调用恢复、跨工作区和重复拒绝、取消及终态重开。四个进程均正常退出，模型调用分别为 2、1、0、0。25 项既有安装回归含 LLM 0.41.0 的计划审核和本机 WSL vLLM 的工作区工具。公开包 SHA-256 为 `5C887FA026C818B4E57A1867B99BC5DFC34F3B89DD38F07D936D57E8EEBFD7B9`，证据在同级 `.verification/ai05-user-question-agent-stage/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.12.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/5)

### LLM 会话询问验收

LLM 0.42.0 在 Agent 0.12.0 的询问服务可用时提供「让 Agent 提问」。会话卡片支持单选、多选、自由填写、跳过和取消。关闭后重开可继续回答原问题，已结算批次可只读回看。LLM 先在原会话保存答复，再核对原 Run、模型路线和工具调用后请求续跑。旧会话操作失效。仅安装 LLM 时仍可直接问答。

Windows x64 原生 40/40，安装 28/28。组合安装验证冷启动、待答草稿、取消、答复关联、终态重开和移除 Agent 后的直接问答。真实 WSL vLLM `qwen35-4b` 在第一次请求提出问题，重开测试宿主后沿同一 Run 和原工具调用完成第二次请求。终态重开产生零次模型请求。公开插件包 SHA-256 为 `76970EB6484EF43AE13B587FFE7F5E8A250EA7CE28B969A14E8B4A8E35C3F0E7`，证据在同级 `.verification/ai05-user-question-llm-final/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.42.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/34)

### Agent 工作流模板验收

Contracts 1.28 定义可选模板和阶段模型服务，保持 31 个既有公开头文件内容一致，独立 C++17 消费方三项测试通过。Agent 0.13.0 交付「需求与方案对照审阅」，由 Wuwe 在同一 Run 依次提取带原文依据的验收项、复核方案覆盖情况，再在本地生成 Markdown。会话可消费版本化目录和运行、阶段、成员状态。Agent 保存已核对的阶段结果，冷启动后通过明确操作恢复未结算阶段。 [契约审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/35) · [Agent 审核](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/6)

Windows x64 原生 20/20，安装 28/28。五项新原生用例核对授权数据、终态只读、失败、取消、插件退役、跨历史隔离及复核阶段进程中断。正式包通过宿主 Qt 模块加载器接入模拟模型服务进行专项验收，只调用两次模型端口，第一个请求仅包含需求，第二个请求包含已提交的验收项和本次方案。其余 27 项安装回归含已发布 LLM 0.42.0 的会话询问、计划审核、独立问答和真实本机 vLLM 工作区工具。公开包 SHA-256 为 `9B5F8921DFC5C8507D4ABB5BF4D36F968C166FB19A2C28589BC22767F010A043`，证据在同级 `.verification/ai05-workflow-template-agent-stage/`。会话手动运行入口及状态视图进入 B-03.2。 [发布](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.13.0)

### LLM 会话工作流验收

LLM 0.43.0 搭配 Agent 0.13.0，在会话输入区提供「工作流…」。用户分别提交需求和待审方案，展开运行、阶段和成员，查看或导出已完成的报告。LLM 保存获准字段、冻结模型路线和阶段回执，Agent 用 Wuwe 继续原 Run。取消会结算复核阶段并关闭未完成的模型尝试。停用 Agent 后仍可回看报告和直接问答。

Windows x64 原生 40/40，安装 30/30。合成回环验证两阶段的请求内容、强制退出、原 Run 恢复、取消、终态冷启动和单包问答。实测本机 WSL vLLM `qwen35-4b` 收到两次实际请求，第一次只含需求，第二次只含已提交的验收项和本次方案。复核中断后只继续未完成阶段，已完成报告重开产生零次请求。LLM 仍可与 Agent 0.12.0 执行 B-02 的会话询问。公开包 SHA-256 为 `30B3EF76432A6DE2BE5C2717527EE44870391435507003F1EA9AC6DE6F1C71ED`，证据和会话截图在同级 `.verification/ai05-workflow-template-llm-stage/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.43.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/36)

### Harness 模板调度验收

「需求与方案对照审阅」复用 Harness 0.12.0 已发布的一次性和周期工作流端口。Harness 保存不透明预约 ID、历史范围、会话及调度规则，交付精确的 UTC 到期时刻。模板版本、获准文本、模型路线、有效期、次数和对应 Run 归原历史所有者。 [发布](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.12.0) · [调度分工](ai-scheduled-workflows.md#会话文字模板的调度边界)

Windows x64 原生 5/5，正式安装包四个独立进程阶段通过。原生日历用例覆盖夏令时缺失时刻、重复时刻和半小时时差。安装态使用 `Pacific/Honolulu` 核对每日、每周和 Cron 的时刻，实际等待一次性到期和连续两个 Cron 时刻。重开后待确认时刻保持相同，精准确认及重复确认成功，错误历史范围、预约 ID 或 UTC 时刻失败。测试所有者在确认前持久化原 Run，重开后复用同一记录，只记录一次派发。取消、过期或耗尽次数的发生均无模拟派发，旧资料工作流的隔离范围可继续使用。

验收核对安装包 SHA-256 为 `1A020467FE9EF853C7B82EA01A06FCC3F52F8F8B13BFAD4551AB80AE7CCB3590`，宿主加载的版本和归档摘要一致。正式包的 Harness 存储只持有计时字段和固定占位符。证据在同级 `.verification/ai05-template-scheduling-harness-probe/`。 [LLM 会话预约验收](#llm-会话模板预约验收)

### LLM 会话模板预约验收

LLM 0.44.0 搭配 Agent 0.13.0 和 Harness 0.12.0。在原会话的「需求与方案对照审阅」表单可设置一次、每日、每周或 Cron 预约。确认页展示两份原文、模型和回环地址、会话归属、时区、有效期和次数。撤销从原会话的「工作流预约」入口执行。结果沿用原 Run 的阶段及报告卡片。首次保存模板预约把该任务历史库升级为版本 11，之后由 0.44.0 或更新版读取。

Windows x64 原生 40/40，组合安装 32/32。正式包的合成回环与本机 WSL vLLM `qwen35-4b` 分别验收了一次性预约。宿主无需打开 AI 页面。模型只在 Harness 确认相同 UTC 时刻后收到提取与复核两次请求。提前撤销的预约无 Run 和模型请求，冷重开显示同一报告。原生历史回归覆盖未派发重领、可能已派发时的显式续跑、周期次数上限、超期、范围撤销和历史副本隔离。手动工作流、旧 Agent 和单包问答通过回归。

公开包 SHA-256 为 `6351A1544E4548C9A27EB6B6D89ADAF63DCF6E017E98E040B73B7264E3A0B345`。匿名下载核对安装包和发布描述。日志与确认页、报告截图在同级 `.verification/ai05-template-schedule-llm-stage/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.44.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/37)

### Agent 单子任务控制验收

Agent 0.14.0 沿用 Wuwe 分派「委派文字审阅」。子任务开始前保存原父 Run 所属的私有回执，排空后结算。重复调用原父 Run 时，以持久回执核对在途或已完成状态，进程中断留下的未结算记录在核对原身份时恢复为中断。用户显式重试使用新的 Run。LLM 0.44.0 保持原报告和子会话入口，继续使用 Contracts 1.28。

Windows x64 原生 20/20，安装回归 30/30，原生委派用例连续 10 次通过。原生跨进程测试实测原 Run 去重和取消后的子任务排空。组合专项用 Harness 0.12.0 和 LLM 0.44.0 核对完成、界面取消、网关错误和强制中断。本机 WSL vLLM 收到获准的直接问答和独立审阅请求，审阅只含固定角色说明和本轮文字。冷启动回看原报告仍属于相同的父 Run。强制中断后两次冷启动只保留一次中断事件，模型无新增请求。

公开包 SHA-256 为 `9DDFA651E44EEC8700D04D76B1EDF2F2ED9CF3AB22EF8383C2D6EF8FC2467675`。安装包和发布描述已通过匿名下载复核。通用回归在同级 `.verification/ai05-delegated-task-agent-stage/`，专项模型及界面证据在 `.verification/ai05-delegated-task-installed/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.14.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/7)

### Agent 结构化摘要角色验收

Agent 0.15.0 将手动选择的内置「结构化摘要」接入 Wuwe 摘要子任务。Agent 验证 Wuwe 已匹配原父 Run、子任务及摘要角色后，沿用原技能权限调用 LLM。子 ID 绑定原父 Run 和冻结技能标识，摘要报告随原会话保存。用户继续从原技能菜单选择。自动选择和外部技能沿用现有流程。

Windows x64 原生 21/21，安装回归 30/30。四项涉及摘要、审阅、外部技能和自动选择的原生用例各连续通过 10 次。组合专项使用 LLM 0.44.0 和 Harness 0.12.0。本机 WSL vLLM 核对摘要请求只包含本轮文字和已选技能指令。原报告冷启动可读，停止和强制中断后重开无额外请求。从正式 Agent 0.14.0 升级的原审阅报告和回执经过逐字节核对。

公开包 SHA-256 为 `838846CA0BB397C94EC1CF96C1405FADD47311A23B86913A8125CECE8F4BE0A3`。安装包和发布描述已通过匿名下载复核。原生及通用回归在同级 `.verification/ai05-summary-role-agent-stage/`，专项模型与界面证据在 `.verification/ai05-summary-role-installed/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.15.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/8)

### 双角色团队契约验收

Contracts 1.29.0 在 LLM 仓发布可选的 `TeamTextPort` 和 `TeamTextModelPort`。父身份绑定原历史库、会话、实际工作区、Task、Run、获准本轮文字、摘要技能版本和冻结模型路线。审阅与摘要各有稳定子 ID。模型网关核对实时授权并接收对应的子身份，将精确子身份与有效文字返回给 Agent。终态结果按角色记录，消费方以原批准的父身份核验完整结果。

独立 C++17 安装消费测试通过 5/5，覆盖归属、角色与子 ID、输入限制、结果身份替换以及替身网关的逐角色拒绝重复和取消隔离。1.28.0 旧接口探针通过，32 个既有公开头文件的 Git 源码逐字节一致。Agent 0.15.0 和 LLM 0.44.0 用新 SDK 重建后分别通过 21/21 及 40/40 项原生测试。

匿名下载公开头文件的 SHA-256 为 `CD3A2E85630E2FA2225864AC7F892CE5D568A4A0ADC82C7D7C7E981F263B501E`，与已验收的安装头文件一致。证据在同级 `.verification/ai05-team-text-contract/`。 [契约源码](https://github.com/03PIE-Eve/Loom-AI-LLM/tree/e5b986e27f3ca21fc0edca7ece90071ce3827a36/contracts) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/38)

### Agent 双角色并行编排验收

Agent 0.16.0 在 LLM 提供 `TeamTextModelPort` 时公布独立的 `TeamTextPort`。同一父 Run 通过 Wuwe 并行运行审阅和摘要。两个角色各有独立模型调用、取消源和终态。私有回执在分派前登记两个子任务，按角色保存状态。冷启动只将未完成角色封存为中断，保留已完成角色的状态，同一父 Run 零重复派发。

Windows x64 原生测试通过 28/28。替身网关装载正式候选 DLL，6 项专项确认同一父 Run 的两条请求同时在途、逆序回复后的结果归属、单角色失败隔离、父取消、网关及 Agent 退役以及硬中断恢复。原生测试逐角色持有系统线程句柄，确认两个工作线程都退出后父 Run 才完成。LLM 0.44.0 组合通过 30/30 项安装兼容回归。

公开包 SHA-256 为 `66FDF8FE468B17681DE2993E75394927D6A2E1B4961EB1D31DDF440B334E0268`。安装包和发布描述已通过匿名下载复核。原生和兼容证据在同级 `.verification/ai05-team-parallel-agent-stage/`，安装包专项证据在 `.verification/ai05-team-role-agent-installed/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.16.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/9)

### LLM 双角色会话验收

LLM 0.45.0 搭配 Agent 0.16.0，在 Agent 模式的预设提供「审阅并生成摘要」。模型网关分别准入固定的审阅和摘要角色。两条请求各发送角色指令和获准本轮文字，两个角色的回复与用量归入原父 Run。已核验的结果可从原会话回看，也可在交付物中预览和导出。

Windows x64 原生通过 42/42，安装兼容 30 项均通过，其中诊断用例在同一候选包上单独复跑。合成安装验收确认两条请求同时在途，摘要先返回时报告仍按审阅、摘要顺序呈现。真实本机 WSL vLLM 的 `qwen35-4b` 收到两条本轮文字请求。两个角色的结果和合计用量可原样回看，冷启动回看零请求。另测一路失败保留另一路报告、停止两条在途请求、工作区失效后封存、重复准入拒绝及仅装 LLM 的直接问答。

公开包 SHA-256 为 `C7C04A2400561DCCD29F12C24C2857384714855437F3E270EDB5DB896FF246EF`。安装包和发布描述已通过匿名下载复核。原生及兼容证据在同级 `.verification/ai05-team-parallel-llm-stage/`，安装专项及本机 vLLM 证据在 `.verification/ai05-team-text-installed/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.45.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/39)

### Agent 共享任务板验收

Agent 0.17.0 复用 Wuwe 会话中的任务状态，同一父 Run 的审阅和摘要共享任务板。Agent 私有回执在模型调用前锁定角色认领，核对成员、能力和服务代次。重开后保留已结算角色的状态和结果摘要，将未结算角色标为中断。结果正文与用量仍由 LLM 保存在原会话。

Windows x64 原生 29/29，安装兼容 30/30。并发认领、并行、网关换代和硬中断用例各连续通过 8 次。6 项实际安装包专项核对并行、取消、网关和 Agent 退役、冷启动及进程硬中断。网关重挂载后，新 Run 使用新代次，旧 Run 的回执保持不变且模型零调用。并发只能成功认领同一角色一次，旧代次的认领和结算被拒绝。既有 v1 和 v2 回执的终态和格式经过兼容复核。

使用正式 LLM 0.45.0，分别通过替身和本机 WSL vLLM 的组合验收。两路模型调用同时在途，Agent 回执中的终态摘要与原会话两份结果对应，冷启动回看没有模型请求。公开包 SHA-256 为 `2E64EADB95A75DED6D4A1640071D448B830CC86A0A3B05FD567E2E1E86A2F2E7`。安装包和发布描述已通过匿名下载复核。原生、兼容与专项证据分别在同级 `.verification/ai05-team-board-agent-stage/` 和 `.verification/ai05-team-board-installed/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.17.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/10)

### 团队取消和退役验收

LLM 0.46.0 在原父 Run 持久化首次停止原因，再等待在途模型和 Agent 任务排空。Agent 接纳前已点击停止时，原 Run 可以正确记录取消。主动停止后，未结算角色记为取消。提供方退役后，未结算角色记为中断。已提交的角色结果和用量保留。

Windows x64 原生 43/43，安装兼容 30/30。实际安装组合使用 Agent 0.17.0，分别验收摘要已保存时点击停止、停用再启用 Agent、停用再启用 LLM。替身在撤销后向三个连接写入完整迟到响应，原 Run 的报告与用量保持一致。原摘要也通过了本机 WSL vLLM 验收，冷重开没有模型请求。独立 Agent Qt 安装包用例确认模型任务在取消或退役后返回有效回复时，仍会等待排空并拒绝迟到结果。

公开包 SHA-256 为 `7482BD204A4D486321DC5CC0D8DC3B6C245572F97CBA1C451731BB495F2420DC`。安装包和发布描述已通过匿名下载复核。原生与兼容证据在同级 `.verification/ai05-team-retirement-llm-stage/`，安装专项在 `.verification/ai05-team-retirement-installed/` 和 `.verification/ai05-team-retirement-agent-proof/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.46.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/40)

### 团队状态只读契约验收

Contracts 1.30.0 发布独立的 `TeamTextBoardPort`。查询校验原父 Run 的完整身份及稳定子 ID，按审阅、摘要顺序返回成员和进度。实时快照支持等待与认领，回执快照提供已结算或中断的状态。查询不发起模型调用。LLM 继续从原会话历史提供保存的报告和用量。

C++17 独立消费工程对 Contracts 1.30、1.29 和 1.28 分别通过 8、5 和 1 项测试。覆盖原会话、工作区、父子标识、非法状态、重复查询、取消和旧执行接口。原 33 个公开头文件的 Git 源码逐字节一致。分别用新契约复建 Agent 0.17.0 和 LLM 0.46.0，原生测试通过 29/29 和 43/43。

公开头文件的匿名下载 SHA-256 为 `290BD457AEE2C72F50277455E1E06EEE010BB46A0C5F5C871C4CA419DE824F75`，与安装验收件一致。证据在同级 `.verification/ai05-team-board-contract/`。 [契约源码](https://github.com/03PIE-Eve/Loom-AI-LLM/tree/1c8ebdb880faaa74d355b260d34e4a4a238bcde5/contracts) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/41)

### Agent 团队状态提供方验收

Agent 0.18.0 使用 Contracts 1.30 的可选只读服务。原父 Run 正在执行时，查询从同一次 Wuwe 会话快照读取审阅与摘要的成员和进度。冷启动从原回执恢复终态，封存异常退出时未完成的角色。报告正文与用量沿用 LLM 原会话历史。

Windows x64 原生 32/32，安装兼容 30/30。8 项实际 Agent Qt 安装用例通过。实测两角色同时运行时，摘要先完成，审阅仍保留运行中状态。回执查询覆盖 v2、v3、外部身份、取消和存储错误，核对原回执及零额外派发。正式 LLM 0.46.0 组合继续通过执行、取消、插件退役、用量和冷启动回看。

公开包 SHA-256 为 `3471CC3B92E36F96921A26FCF9612C308BE50F21EB16D85701569606531B2826`。安装包和发布描述已通过匿名下载复核。原生与兼容证据在同级 `.verification/ai05-team-board-provider-stage/`，安装专项证据在 `.verification/ai05-team-board-provider-installed/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.18.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/11)

### LLM 团队结果回看验收

LLM 0.47.0 从会话页头的「子会话」目录或原轮次分别打开文字审阅和结构化摘要。角色详情来自原历史库的封存记录，可显示已保存正文、失败或取消状态。返回会定位原轮次，切换会话会关闭原角色页。运行中的实时快照按 B-09.4c.2 单独接入。

Windows x64 原生 43/43。安装兼容 30/30，其中 13 项使用本机 WSL vLLM。升级专项从正式 LLM 0.46.0 和 Agent 0.17.0 创建原记录，在同一安装升级 LLM，分别在旧 Agent 与卸载 Agent 后冷重开，核对两个角色的原结果及精确返回位置。部分取消保留已完成的摘要，回看零模型请求，单包直接问答通过。卸载阶段使用 Workspace Extensions 1.0.2 移除 Agent 的工作区引用并复核服务已退出。

公开包 SHA-256 为 `6C2F772B1C37A08F263860F7CD5ADB313CF3F6AA38E52EFB605D23AA3A011637`。安装包和发布描述已通过匿名下载复核。测试与界面截图在同级 `.verification/ai05-team-session-view-llm-stage/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.47.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/42)

### LLM 实时团队进度验收

LLM 0.48.0 搭配 Agent 0.18.0 时，通过 Contracts 1.30 的可选团队状态服务，在原会话展示 Wuwe 成员和角色进度。运行中的角色页返回原提问。结算后，当前子会话页呈现已保存的报告和终态，返回定位原回答或终态行。停用或换代会取消旧查询，已保存的终态和正文由 LLM 历史提供。

Windows x64 原生 44/44，安装兼容 30/30，其中 13 项使用本机 WSL vLLM。两项团队安装专项通过。实际安装组合核对审阅和摘要同时运行、摘要先结算、停止、Agent 停用导致未完成角色中断、已完成结果保留和冷回执的原 Run 定位。查看过程零额外模型请求。旧 Agent 及单包结果回看通过升级回归。

公开包 SHA-256 为 `B222761C6CAF7D82C5D7EA10D54940DF5ECFAC30FD67792C0CFC459712B40D52`。安装包和发布描述已从公开地址匿名下载复核。测试和截图在同级 `.verification/ai05-team-live-view-llm-stage/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.48.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/43)

### 当前目标操作契约验收

Contracts 1.31.0 发布可选目标轮和模型端口，为读取当前目标与提议暂停绑定原历史库、会话、实际工作区、尝试、Run、目标修订及轮次。暂停工具回执表示提议已受理。后续由 LLM 在结算原轮时保存报告、用量和暂停状态。旧目标接口及既有 34 个公开头文件的 Git 字节一致。

独立 C++17 安装消费工程对 Contracts 1.31、1.30 和 1.29 分别通过 14、8 和 5 项。新接口验收覆盖原始调用 ID、作用域、回执字段、三步上限和替身的取消与重放。以 1.31 重编现行 LLM 和 Agent，原生回归分别通过 44/44 和 32/32。本批为契约源码发布，Agent 编排和 LLM 结算继续分批验收。

公开头文件 SHA-256 为 `3404CB4072E57E99569E78068B2966523A74BA00D6E79EEFAEA5CB08333E762B`。匿名下载与独立安装件一致。证据在同级 `.verification/ai05-goal-control-contract/`。 [契约源码](https://github.com/03PIE-Eve/Loom-AI-LLM/tree/eeabfb9d9562321512f4210ea76645e8487305fd/contracts) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/44)

### Agent 当前目标操作编排验收

Agent 0.19.0 使用 Contracts 1.31 的可选目标操作端口，由 Wuwe 分派读取和暂停提议。编排保留原始模型调用 ID，核对步骤、范围与回执，提议受理后只接受最终报告。旧目标轮仍有独立的模型入口。实际暂停按 B-07.3 由 LLM 的历史结算提供。

Windows x64 原生 36/36。3 项实际 Agent 安装包专项通过，使用替身网关覆盖直接报告、读取后提议暂停、重复调用、停止以及网关和 Agent 退役排空。与正式 LLM 0.48.0 的安装兼容共验收 33 项。旧目标轮在隔离验收中将过时的可见性断言替换为指定服务检查，随后用本机 WSL vLLM 复验连续执行、冷重开及手动恢复。 [发布](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.19.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/12)

公开包 SHA-256 为 `5BA34538FD8E26C6AF0B5304C22C534A1887482F37879E26976EEB2DF9AC7546`。包和发布描述已从公开地址匿名下载复核。测试证据在同级 `.verification/ai05-goal-control-agent-stage/` 和 `.verification/ai05-agent-goal-control-installed/`。

### LLM 当前目标操作结算验收

LLM 0.49.0 搭配 Agent 0.19.0，在原会话确认中显示读取当前目标和提议暂停的权限。开始和恢复时固定实际工作区与模型路线。网关核对本轮工具调用及回执。正式报告、模型用量、暂停状态及原暂停调用标识在同一事务保存。已打开的旧工作区确认在会话迁移后无法准入新轮次。

Windows x64 原生 44/44。实际插件包分别通过合成端点和本机 WSL vLLM `qwen35-4b` 验收，核对原始调用 ID、受理暂停后等待正式报告、冷重开零模型请求和手动恢复建立新的 Run。安装兼容 33 项均通过。旧团队升级在并行首跑的旧包阶段超时，使用同一夹具对正式 LLM 0.48.0 和候选包独立复测均通过。旧版 Agent 目标轮与 LLM 单包直接问答通过。

公开包 SHA-256 为 `195F701E43E9D15CDF6E6129E77F4A357CFA0DEF26F0C2AB5D6E88D440FA8A53`，发布描述 SHA-256 为 `7B515338C1531E7DFCBF0D10AAA1E670B8D72F55689E94C0B74FF65E3B0AB070`。证据在同级 `.verification/ai05-goal-control-llm-stage/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.49.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/45)

### 目标轮内检索契约验收

Contracts 1.32.0 发布可选目标检索端口。原目标轮绑定工作区、目录作用域摘要和 Harness 工具代次。检索回执绑定原始模型调用与 Wuwe 动作。首批每轮至多一次字面正文检索，仍可按原目标步骤交付报告并提议暂停。

独立 C++17 安装消费测试在 1.32.0 通过 19 项，在 1.31.0 通过 14 项。原 35 个公开头文件源码逐字节一致。Agent 0.19.0 使用新契约重编，36 项原生回归通过。实际装载 Harness 0.12.0 和 Files 0.6.0，获准的 UTF-8 检索只返回所选目录的命中并提交原回执。过期代次、伪造调用 ID、重复、拒绝和取消均未分派新检索。该包验证使用本地替身会话所有者，目标会话入口随 Agent 和 LLM 分批交付。

公开头文件 SHA-256 为 `FD45384E3499F9B7F754CFB0F0E3CED54E9EDCB12F2D0EDC4AB8FE4DA68276BD`，匿名下载与独立安装件一致。证据在同级 `.verification/ai05-goal-workspace-search-contract/`。 [契约源码](https://github.com/03PIE-Eve/Loom-AI-LLM/tree/fb48dbc13d8a7080862d5eb86deb6725af12891a/contracts) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/46)

### Agent 目标轮内检索编排验收

Agent 0.20.0 复用目标轮的 Wuwe 循环和所有者线程接入，按 Contracts 1.32.0 传递原始模型调用、Wuwe 动作和所选目录的检索回执。两项实际安装包专项分别验证读目标后检索、检索后提议暂停，以及取消或网关退役后排空迟到的回执。旧目标端口可独立运行。

Windows x64 原生 40/40。搭配公开 LLM 0.49.0 的安装兼容 35/35，包括本机 WSL vLLM 的 B-07 暂停和冷重开恢复。B-06 会话审批及原轮结果将在 LLM 接入批次验收。

公开包 SHA-256 为 `A9D9A6EAC551AC8C9D3C1AC4A1D7E19A60F2425013112EBA0C1EBAD1D17C2E2E`，发布描述 SHA-256 为 `EC2196B192CAC9A32EDB40FF57605CCB445A0C388E7B2546E9C47E84E607313C`。证据在同级 `.verification/ai05-goal-workspace-search-agent-stage/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.20.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/13)

### LLM 目标轮内检索验收

LLM 0.50.0 搭配 Agent 0.20.0、Harness 0.12.0 和 Files 0.6.0。原目标轮固定已选目录、工具代次及本机模型。批准写入历史后才由 Harness 分派。LLM 核验同一次检索返回的回执和有限节录，再将报告、模型用量及命中索引结算到原目标轮。

原生 44 项通过。安装兼容 35 项通过，其中旧团队进度在并行首跑时超时，正式版与候选版隔离复测通过。两项实际包专项分别使用合成端点和本机 WSL vLLM `qwen35-4b`，核对原始工具调用、授权目录的命中、用量与冷重开。合成专项还覆盖显式恢复的新 Run 和新审批，以及拒绝、停用 Files 和批准同时迁移工作区时零分派。

公开包 SHA-256 为 `E0AAA96C9CEDBDAF2CC237D4ACD4BE06E28063C849C226E22A831FF1014D21AB`，发布描述 SHA-256 为 `952AE933BFDC0E3783BE4A3E6ED0FA3BC10E65E914D6AACF0D7A2844796691EE`。证据在同级 `.verification/ai05-goal-workspace-search-llm-stage/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.50.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/47)

### 检索审阅技能契约验收

Contracts 1.33.0 增加可选检索技能激活端口，核对原 Run、用户所选的精确技能 token、Wuwe 指令摘要及 Harness 当前字面检索代次。检索逐次审批和分派继续使用已发布的 Harness 和 Files。

独立 C++17 消费测试在 1.33.0 通过 22 项，在 1.32.0 通过 19 项。原 36 个公开头文件的 Git 字节一致。现行 Agent 0.20.0 重编后 40 项原生回归通过。真实 Wuwe 1.0.0 探针核对工具缺席和版本不匹配、只向模型目录投影字面检索、工具换代时技能内容指纹保持一致。B-05.2 随后验收实际 Agent 预设及冻结代次。

公开头文件 SHA-256 为 `F7C49F358A7311ECAD7EA5B8A09A48EA83B2A8326CC4C1B916CCF9356174781A`，匿名下载与独立安装件一致。证据在同级 `.verification/ai05-workspace-search-skill-contract/`。 [契约源码](https://github.com/03PIE-Eve/Loom-AI-LLM/tree/7030fdd48a497d1469609bb4c4f454e4cfcd542a/contracts) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/48)

### Agent 检索审阅技能验收

Agent 0.21.0 通过 Wuwe 激活 `loom.workspace-search-review`。预设仅在检索工具和新模型端口均可用时提供。原运行固定技能版本和 Harness 代次，批准后仅执行一次字面检索，拒绝、取消或工具换代会终止本轮。

43 项原生、37 项既有安装兼容和 3 项实际 Agent 安装包专项通过。验证覆盖依赖缺席、工具换代、新运行重新授权、拒绝后停止，以及与 LLM 0.50.0 的兼容。目标暂停回归在本机 vLLM 单独核对新旧 Agent，检查原暂停已受理、原报告已保存以及没有自动发起下一轮。用户可操作的检索技能入口由 B-05.3 提供。

公开包 SHA-256 为 `80AB908935CAD199E60C07841BDCE4E9B0513EF0F4605193FAE22141A5A02896`，发布描述 SHA-256 为 `0F1D27453DAAC2BB1D712FC84EDE2AEC290EB1194C447E3E6EF1666B5AE3D4A9`。证据在同级 `.verification/ai05-workspace-search-skill-agent-stage/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.21.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/14)

### LLM 会话检索审阅验收

LLM 0.51.0 搭配 Agent 0.21.0、Harness 0.12.0 和 Files 0.6.0，在现有 AI 页签选定精确技能版本、目录及接收模型。Wuwe 激活绑定当次 Harness 字面检索工具，用户批准实际查询后才执行。模型最终报告、用量与紧凑命中索引随原运行保存，可重开报告并查看匹配行。

44 项原生、37 项既有安装回归及 2 项安装专项通过。在本机 WSL vLLM `qwen35-4b` 核对实际计量、原模型调用、批准后的 Harness 回执、北目录命中和报告，重开没有发起模型请求。合成用例验证取消目录确认、拒绝查询、21 个命中时只保存前 20 项紧凑索引，以及同地址更换模型时重新确认历史发送。原生和安装回归覆盖旧 Agent 与 LLM 单包问答。

公开包 SHA-256 为 `8051994236834443CA317AE8F114833281789B92F151EDD99957A4907AC69458`，发布描述 SHA-256 为 `4FDF54E59B18F4F633A2BFFF2DD49922A5C8855588EB5BECDD7DAB716531CB7F`。证据在同级 `.verification/ai05-workspace-search-skill-llm-stage/`。 [发布](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v0.51.0) · [审核](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/49)

### AI-06 编排框架选型（2026-12-08）

编排从 Agent 发起首个模型调用开始，覆盖模型与工具的交替、结束条件、工作流依赖和子任务分派。迁移前，`Loom-AI-Agent/src/service.cpp` 的 `generate`、`acceptModel`、`executeNext`、`acceptTool` 和 `poll` 共同推进回合。所选框架必须能驱动整个回合，同时允许 Loom 注入模型和工具执行入口。新增工作流验收以框架执行入口为准，Loom 侧提供任务定义、服务适配、恢复所需的授权及持久化。

| 候选 | 对 Loom 有决定作用的证据 | 决定 |
| --- | --- | --- |
| **Wuwe v1.0.0**（Apache-2.0，C++20） | `llm_agent_runner` 接受自定义 `llm_client` 和动态工具提供者，负责模型调用、解析工具请求、回填结果及继续回合。同一项目的 `plan_runner` 支持依赖调度和带存储的恢复，有 Windows x64 发行物。 | 选用。固定标签对应的源码提交 `109c00f00e144bcff9ad38ab64b19502bec7fcd4`，仅 Agent 私有目标采用 C++20。[运行器源码](https://github.com/lkimuk/Wuwe/blob/v1.0.0/include/wuwe/agent/llm/llm_agent_runner.h#L188-L224) · [计划执行](https://github.com/lkimuk/Wuwe/blob/v1.0.0/docs/planning.md) · [发行版](https://github.com/lkimuk/Wuwe/releases/tag/v1.0.0) · [许可证](https://github.com/lkimuk/Wuwe/blob/v1.0.0/LICENSE) |
| AMD GAIA C++ SDK | C++17 和 Windows 符合现有栈，但 Agent 的模型调用是私有方法，并持有具体的 `LemonadeClient`。仅配置 vLLM 地址会引入绕开 Loom 资料授权的模型请求路径。 | 接入现有网关需要改动更深，优先选用有公开注入点的框架。[GAIA Agent 源码](https://github.com/amd/gaia/blob/v0.27.2/cpp/include/gaia/agent.h) |
| LangChain Agent / LangGraph（Python） | `create_agent` 已提供模型与工具循环，LangGraph 提供中断和恢复。若采用 Python 方案，桌面交付还要部署解释器、跨进程传输模型增量和审批、管理工作进程的启停。 | 当前原生插件优先使用进程内编排，以上运行时成本不进入本期。[Agent 运行方式](https://docs.langchain.com/oss/python/langchain/agents) · [持久执行](https://docs.langchain.com/oss/python/langgraph/durable-execution) |
| OpenAI Agents SDK | Python 的 `Runner` 能推进模型、工具及 Agent 交接，模型提供方可以替换。TypeScript 也提供编排和交接接口。 | 能满足回合编排需求。在 Loom 桌面的 Python 或 TypeScript 方案需要随包管理额外运行时，并将审批、取消和模型网关连接到该运行时。当前原生 Agent DLL 已验证能够直接消费上述服务。[Python Runner](https://openai.github.io/openai-agents-python/running_agents/) · [模型适配](https://openai.github.io/openai-agents-python/models/) · [TypeScript SDK](https://openai.github.io/openai-agents-js/) |
| Google Agent Development Kit（ADK） | 内置顺序、并行和循环工作流。官方列有 Python、TypeScript、Go、Java、Kotlin 入口。 | 如果将来要把 Agent 部署为独立服务，可以重新评估。当前桌面安装方式更适合能以相同工具链编入现有插件的 Wuwe。[工作流与语言入口](https://adk.dev/agents/workflow-agents/) |

**本机选型验证。** 使用 Loom 对应的 x64 MSVC 19.44、动态 CRT 和上述提交的源码，在隔离目录编译并运行了两个 C++20 用例。第一个向 `llm_agent_runner` 注入合成模型和工具，观测到两次模型调用、一次工具执行，第二次模型调用收到了工具结果。第二个先声明“摘要”、再声明“读取”，指定摘要依赖读取，`plan_runner` 实际按“读取 → 摘要”完成两步。两个用例均未访问模型服务。上游 Windows SDK 整包下载遇到限流，完整成品链接、宿主装载和 WSL vLLM 联调列入以下阶段。

#### 四个插件如何接入

```mermaid
flowchart LR
    UI["LLM 插件 · 会话页"] -->|直接问答| G["LLM 插件 · 模型网关"]
    UI -->|Agent 模式| A["Agent 插件 · Wuwe 编排"]
    A -->|回合推理、摘要、子任务审阅| G
    G --> M["WSL vLLM · qwen35-4b"]
    A -->|申请工具动作| H["Harness 插件 · 审批与收据"]
    H -->|批准后读取| T["资料工具插件"]
    UI -.->|用户主动浏览| F["可选 Files 插件"]
```

| 归属 | 框架接手的行为与 Loom 保留的职责 |
| --- | --- |
| **Agent** | 对外保留 `AgentPort` 和预设。对内由 `llm_agent_runner` 推进回合，向它提供模型适配器和本轮获准展示的工具描述。动态工具提供者把请求交给 Harness。Loom 的 RunId、动作 ID、模型的工具调用 ID 和工具代次分别关联。Wuwe Planning 调度读取和摘要，Agent 按原任务保存检查点。Wuwe Multi-Agent 按所需能力把文字审阅交给子角色。 |
| **LLM** | 持有唯一会话页、公开历史、用户选定的上下文及端点许可。Agent 的模型适配器通过 `ModelPort::generate` 访问同一个网关，转发真实流式增量。仅安装 LLM，或缺少任一增强包时，直接问答仍走现有网关。真实验收使用本机 WSL vLLM。 |
| **Harness** | `HarnessPort::tools/execute/answer` 继续负责实际可用工具、一次动作审批、代次校验、执行前落盘及取消。Agent 转交界面决定，审批只出现一次。工作流恢复时，动作是否已经执行由 Harness 的持久记录判定。 |
| **资料工具及后续工具** | 独立安装和升级，由 Harness 按当前代次调用。首个切换用例只开放 `read_material`。工具无需引入 Wuwe。 |

Agent 在自己的后台任务调用 `llm_agent_runner::complete`，Wuwe 使用该 Run 持有的工具执行器和调度器。已有后台任务承担运行线程，无须再排入框架的默认线程池。模型、工具服务及公开回调在契约指定的 Qt 所属线程执行。等待审批时 Qt 事件循环仍可处理“拒绝”和“停止”。退役等待已受理的服务调用及执行线程退出。Wuwe 的工具超时可以先返回，后台任务稍后才结束。[异步运行与取消](https://github.com/lkimuk/Wuwe/blob/v1.0.0/docs/agent-runtime.md#executors-and-scheduling)

模型网关已校验每一条后续消息的调用 ID、工具结果顺序、快照原文、引用和端点。适配器只传本轮已核准的字段，返回纯文本工具结果时保留正文，引用单独关联。框架会给缺失的调用 ID 补值，也可按预算截断工具结果。因此进入框架前校验原始调用 ID，正文经投影截断或无法与快照核对时，在下一次模型发送前结束并报告原因。模型上下文仍由 LLM 组装。[回合源码](https://github.com/lkimuk/Wuwe/blob/v1.0.0/include/wuwe/agent/llm/llm_agent_runner.h#L634-L651) · [工具输出投影](https://github.com/lkimuk/Wuwe/blob/v1.0.0/src/agent/llm/tool_output_projection.cpp)

#### 迁移顺序与完成条件

| 顺序 | 主责与改动 | 通过条件 |
| --- | --- | --- |
| 1. 可分发的 Agent DLL | Agent 仓以现有 `msvc-release` 预设私有静态链接 Wuwe，匹配 SDK 的 x64 MSVC 和动态 CRT。记录源码、依赖版本与许可证。关闭此次编排不使用的 Tika/JRE 安装项，核查 CPR、curl、SQLite 等实际链接依赖。 | 在干净的 Loom 安装树装入按现有规则生成的单 DLL `.pluginpkg`。公开契约保持 C++17，其他三个插件用各自已有的 SDK、契约和依赖独立构建。[Wuwe 打包选项](https://github.com/lkimuk/Wuwe/blob/v1.0.0/docs/packaging.md) · [Loom 包校验](../src/extensions/package.cpp) |
| 2. 替换真实 Agent 主循环 | 先迁移“只分析消息”和“读取所选资料”。模型适配器实现流式、失败和取消，工具提供者把执行委托给 Harness。使用同一批重放夹具比较迁移前后的公开结果。 | 首次请求无资料正文，批准一次后恰好读取一次并可定位引用。拒绝、旧代工具、执行前落盘失败均为零读取且无后续模型调用。覆盖同轮多工具请求、原始 ID 缺失或重复、长文本和 Unicode，以及现有每 Run 最多 16 次模型调用、每次响应最多 16 个工具请求的边界。 |
| 3. 切换发布路径 | LLM 仓的安装组合测试更换为新的 Agent 成品。测试通过后，Agent 默认入口切换至 Wuwe，删除旧回合推进分支及其专用轮询，保留端口、预设和退役适配。 | 仅装 LLM、缺任一增强包、装齐四包三类组合均通过。用 WSL 的 `qwen35-4b` 验证流式、审批、引用和历史重开。在模型输出、等待审批、工具超时后分别取消或停用，公开终态只有一个，旧回调排空后方可卸载。记录新包摘要和联调结果。若阻塞切换，发布仍使用已验证的上一版包。 |
| 4. 可恢复的多步工作流 | Agent 用 `plan_runner` 和 `plan_store` 保存步骤依赖、游标和状态。Harness 已落盘记录动作，当前公开接口遇到重复动作会返回冲突。本阶段增加兼容的收据查询能力，支持跨重启核对执行结果。LLM 将执行进度显示在原页签。“制定计划”的原有勾选继续作为用户的会话记录，执行工具须另行获准。 | 用“批准读取合成资料 → 根据资料生成摘要”验证依赖顺序。在动作落盘前、动作执行后但步骤完成前分别中断并重启。已确认完成的动作复用可核对的结果，状态不明的动作等待核对或标记中断，自动重复执行次数为零。验证拒绝、撤销和步骤取消。 |

阶段 3 交付框架驱动的单 Agent 版本，阶段 4 单独验收工作流。后续新增 Agent 预设、委派或流程先复用 Wuwe 现有能力，再实现 Loom 特有的服务适配和界面。工作区、会话检索及其他 dsh 能力继续按原清单跟踪。[dsh 功能清单](ai-dsh-capabilities.md)

**子 Agent 委派。** 选型时用同一固定源码包和 MSVC 预设，向 `agent_registry` 注册两个合成角色，`team_runtime::run` 按所需能力选中了审阅者。重复完成的子任务、无匹配能力和已取消的请求均未再次分派。产品首个预设只注册一个文字审阅角色。Wuwe 产生的开始、完成事件关联同一子任务，LLM 用父 Run 核对授权并保存报告。契约 1.6 把子模型请求限制为固定角色与用户本轮输入。安装测试核对了实际请求中的完整消息，并在仅保留 LLM 的新进程中恢复了父子标识及同一份报告。并行团队与共享任务板按 AI-05 单独验收。[Wuwe 多 Agent 运行机制](https://github.com/lkimuk/Wuwe/blob/v1.0.0/docs/multi-agent.md)

**阶段 1–3 验收记录。** Agent 提交 `5a6a603` 以固定上游源码离线构建编排库，将它静态编入独立 DLL。安装包含第三方许可证，导入表只有 Loom、Qt、Windows 与动态 C++ 运行库。两个 Agent 测试入口验证了真实框架回合、动作 ID、正文投影、取消及依赖退役。该包的 SHA-256 为 `B779FDEB80B176BE0784A19FA5B4CB5982259BBDB2E177B809C7DA3A9D57F139`。

同一个 Agent 包配 LLM `ee8c095` 的安装测试通过 6/6，配独立重建的前一版本 LLM `0f905e0` 通过其原有 5/5。两套组合均实际连接 WSL `qwen35-4b`，覆盖直接问答、四包审批读取、计划及摘要。新版 LLM 包的 SHA-256 为 `50E2A6F6D34869D2D071ACB6A6AAE825EE16915AB7F7EC13FC1ED9306EDED5A8`，还验证了工作区和会话原文搜索在冷启动后可用。以上验收使用 Harness `58fe5c2` 和资料工具 `75f836a`。

**阶段 4 验收记录。** Agent 的 Wuwe 计划按依赖执行「读取 → 摘要」。契约 1.4 增加可选的收据查询和受授权工作流入口。Harness 从自己的持久记录核实动作，LLM 复核原任务、许可、端点、资料及摘要，Agent 才能恢复读取步骤。旧组合仍可用直接问答和原有预设。仅安装新版 Agent 不会启用需要新版 LLM 和 Harness 的工作流。

| 已验收的四个成品 | 业务实现提交 | 安装包 SHA-256 |
| --- | --- | --- |
| LLM | `eb6410d` | `3373E4DD872D39DAEFD4864C85C9BB175F390C5751015F111CE8B5B324D7E5F0` |
| Agent | `da43ffb` | `9B65AC56335EA9E61783B97F109E61075BE03754D3E178CAF38ED71C4FE9ADD3` |
| Harness | `c70619b` | `8CB14D0A405E18E634D6C40C2F24069F02B7869B9738D5C087DEA2CAB3CFE744` |
| 资料工具 | `75f836a` | `409415659512E3B7DAC02CFD460C968FF8C10805EB8E138378C222DFD1D40981` |

LLM 测试通过 24/24，Agent 测试通过 3/3。LLM 仓提交 `c0646b4` 提供可重复运行的安装验收。四包测试通过 8/8，含真实 vLLM 的摘要与历史重开。另一个用例在 Harness 写好读取收据、首次生成摘要时强制退出宿主，使用相同任务跨三个 Run 验证恢复。收据损坏时模型请求和工具分派均为零，恢复原收据后完成摘要，总计一次批准、一次工具读取。Agent 的子进程测试另覆盖动作落盘前和动作已发生但尚无可核对收据的中断。安装记录保存在同级 `.verification/ai06-accepted-1a0359ea/build/Testing/Temporary/LastTest.log`。

Agent 测试提交 `ab79258` 补验两条退役路径。模型输出第一段后停用 Agent，后续增量不会出现在页面。下游测试工具显式设置 250 毫秒 Wuwe 期限，框架已报告超时且丢弃迟到结果时，后台执行仍在清理。宿主一直等待模型服务和工具线程退出，未启动下一次模型调用。生产资料审批继续等待用户决定。SDK 将该 DLL 标为常驻；此处验收的是服务退役和任务排空，最终 DLL 映射由宿主管理。

#### 0.2.0 候选与升级验收

| 插件 | 版本 | 业务提交 | 实际安装包 SHA-256 |
| --- | --- | --- | --- |
| LLM | 0.2.0 | `83b1051` | `77F6688E37BF0FAC39B6C45FE2BC1C25702E6CC33D36C40DAE22123C62C15376` |
| Agent | 0.2.0 | `1a090d1` | `55C95811C45335A8490AF59F2D264A7813E1F917A752A4490109391C236A22AD` |
| Harness | 0.2.0 | `d24f8a7` | `D59D00A82BB46AC9EC30FEE3CE07CB1BBD23CCC2C1724863C41A21DE16FA68A3` |
| 资料工具 | 0.1.0 | `75f836a` | `409415659512E3B7DAC02CFD460C968FF8C10805EB8E138378C222DFD1D40981` |
| Files | 0.1.0 | `0f4866a` | `2F589279DA115CA1A2F49FEDA165D47F2E82ECD293BCD09E18109D2ABBD24071` |

LLM 预设测试通过 27/27，Agent 通过 4/4。LLM 仓验收提交 `49f6bda` 核对实际发给本机模型的委派请求，`995b775` 验证原地升级。由同一套测试源码和上表的固定包重新构建，安装测试共 **11/11** 通过。升级用例在旧版建立会话并完成实际审批读取，保留同一扩展目录与历史，依次安装新版 Harness、Agent、LLM。第三个进程打开原会话，核对旧回答与引用的资料结果，再审批完成一次新的读取。`.verification/ai05-delegated-installed-ea9b70ee/complete/Testing/Temporary/LastTest.log` 保存完整记录，`complete/artifacts/delegated-review.png` 为桌面实测截图。

### 首个编码工作项 AI-01

1. 创建同级仓 `Loom-AI-LLM`。以安装树的 `qt-ui-plugin` 模板建立 `msvc-release`，由 `PLUGIN_RUNTIME_WORKBENCH_SDK` 和 `PLUGIN_RUNTIME_QT5152_ROOT` 定位 SDK 与 Qt。
2. 按 owner Context 注册一个 AI 工作台页签和打开命令。把提供方选择、端点与资料发送授权、流式调用和取消放在 LLM 网关内。页面用同一调用路径接入重放和本机 vLLM，构建 `loom_ai_llm_package`。CTest 覆盖安装包和清单身份、DLL 摘要、停止与失败后再次发送。
3. 在只有 LLM 包的验收工作区通过扩展管理器安装实际 `.pluginpkg`。验证会话从打开、发送到重启恢复。禁用 LLM 时确认页签和命令撤销。可用 `--module` 缩短开发迭代。[业务插件生命周期](sdk-consumer.md#业务插件) · [工作区安装](extensions.md#安装与工作区)

## 验收用例

资料用例使用内容已知的 Markdown 文件。直接问答时，用户粘贴正文或选定文件并允许发送，LLM 将本轮输入快照保存在自己的任务库。增强用例的初始模型消息只含任务内已知的 `MaterialId` 和描述，原始快照由 LLM 持有。Agent 提议读取后，Harness 先向用户请求本次动作许可，取得经授权的快照再分派 `read_material`。Agent 将取得的内容提交给 LLM 网关时，网关再核验指定端点的发送许可。用户要求“找出工作区里所有相关文档”时，只有接入并授权相应发现工具，Agent 才能自行搜索。

| 用例 | 操作 | 必须观察到的结果 |
| --- | --- | --- |
| 缺依赖仍可问答 | 依次测试 LLM 单装、LLM 加 Agent、LLM 加 Harness | LLM 页面和模型设置可打开，历史可读，流式问答、追问与停止可用。增强入口按当前依赖状态显示。 |
| 用户给定材料，直接回答 | 仅安装 LLM，发送“根据这份设计稿列出未提供依据的结论”。分别粘贴正文、选定文件并确认允许发送。用重放适配器核对请求。 | 两种提交均带有对应的固定内容，回复关联本轮提交。Agent 与工具分派次数均为零。去掉材料发送许可后，端点没有收到该材料。 |
| Agent 按需读取 | 三个基础包加资料工具。首条模型请求仅提供引用与描述，要求按需分析材料，再要求查找未给出引用的其他资料。 | 重放适配器确认首条模型请求没有正文。Harness 核验授权与工具代次后分派读取，获准快照的内容才出现在后续模型请求中，答复可定位引用。若仅有 `read_material`，第二项需求提示补充资料或启用发现工具。 |
| 统一模型调用 | 用同一重放适配器分别从直接问答和 Agent 发起请求。在流输出期间更改模型配置，随后发起新调用。 | 两个入口均调用 LLM 网关校验端点与资料发送许可，并记录实际模型。已发出的请求使用准备时的配置，新调用采用新配置。取消后该次流不再追加到下一次答复。 |
| 三包装配与工具替换 | 以不同顺序启用三个包，停用或升级任一增强包，再恢复。独立启停资料工具。 | 增强路由随服务就绪出现。退役等待已接受的 Run 结算，直接问答继续。工具描述随真实能力变化。重新装配后开启新的受管执行。 |
| 在途工具发生替换 | 保留一次已生成、尚未分派的工具请求，停用资料包，安装同名工具的新版本，再提交旧请求。 | Harness 拒绝旧代请求，两代工具均未执行该次读取。刷新可用工具后，新请求只能分派到已就绪的新代。 |
| 任务受理与重复提交 | 同键同内容提交两次，再以同键提交其他内容 | 前两次得到同一 TaskId，第三次得到冲突。恢复读取时，按游标补读能得到完整且不重复的公开事件。 |
| 连续会话与历史重开 | 在一个会话发送分析任务，打开报告后继续追问，随后切换会话并重启工作台 | 每次追问有自己的 TaskId，重试保持原 TaskId 并生成新 RunId。同一会话同时只有一个未结束的 Run。追问按本轮授权使用先前已提交的公开内容。重开时按顺序显示原消息、工具过程及报告。 |
| 公开事件补读 | 完成就地审批后记录页面游标并关页。工具完成时重复投递同一条公开更新，丢弃一次界面通知。在报告交付后停用 Agent、Harness 并重开页面。 | LLM 从公开历史按游标补齐本轮事实，每个更新只出现一次。已提交的审批、工具结果与报告仍可见，页面无须打开 Harness 私有日志。 |
| 报告持久化 | 运行使用固定资料和重放回复的任务。关闭工作台后用原数据目录启动 | 已完成状态和报告同时可见，引用可定位到选定的资料快照。导出失败后仍能查看报告并重新导出。 |
| 锁与故障恢复 | 两个实例尝试打开同一个任务库；模拟运行中异常退出 | 只有一个写入者。新进程取得写锁后保留原 Run 及已提交的事实，将无法续跑的 Run 标记为中断。显式重试产生新 RunId。 |
| 授权与资料 | 重放一个未获授权的资料读取，再重放一次不在允许范围内的模型发送；执行前撤回一次工具调用授权 | 越权的工具或网络分派次数为零。选定快照的内容和摘要在原件编辑后仍一致。要求本地处理的任务不会路由到远端适配器。 |
| 流中断与检查点 | 模拟中途断流和检查点写入失败 | 失败尝试的草稿从界面结算，重试使用新尝试 ID。检查点失败后未分派后续外部调用。 |
| 取消与退役 | 分别在完成提交前后请求取消。关页重开，再分别在回调在途时停用增强包与 LLM。 | 一个 Run 只产生一个终态。关闭页面只解除订阅。停用增强包后保留页面和公开库，受影响的 Run 结算后可直接追问。停用 LLM 后撤销页面与命令，旧代回调无法写入新代任务，排空后释放任务库写锁。 |
| 真实模型联调 | 在隔离环境连接 WSL 已启动的本地 vLLM，允许向显示的回环端点发送一份合成测试资料 | 可观察流式进度，报告引用资料并可重开导出。记录准确的端点、模型、日期与候选包摘要，验收输出仅含公开状态及脱敏诊断。 |
| Agent 预设（AI-05） | 对包含某个工具的 Agent 预设，分别在工具就绪、工具缺失、读取许可撤回时发起请求。 | 工具就绪且获授权时可执行，缺失时报告不可用，权限撤回时拒绝读取。LLM 单包问答和 AI-03 的闭环可在没有预设配置的环境完成。 |

## 构建、测试与验收记录

平台使用已初始化的 x64 MSVC 终端。需要从平台源码生成安装 SDK 时，在平台仓执行下列命令。要运行实际装配测试，在第一条命令中添加 `-DPLUGIN_RUNTIME_TEST_PLUGIN_ASSETS=<完整运行树>`，再从 `ctest -N` 的结果确认 `sdk.installed_qt_consumer` 和 `platform.staged_bundles` 已注册。平台测试覆盖装配底座，AI 页面及任务流程由业务项目验收。 [开发环境](development.md) · [平台测试矩阵](testing.md)

```powershell
cmake --preset ela-msvc-release -DPLUGIN_RUNTIME_INSTALL_SDK=ON
cmake --build --preset ela-msvc-release
$sdkPrefix = Join-Path $PWD 'build/sdk-install'
cmake --install build/ela-msvc-release --prefix $sdkPrefix
ctest --preset ela-msvc-release -N -L 'sdk|integration'
ctest --preset ela-msvc-release -L 'sdk|integration' --no-tests=error
```

以下命令在业务仓根目录运行。预设从环境读取已安装 SDK 和匹配 Qt 的绝对路径，测试使用与 SDK 一致的 x64 MSVC 和动态 CRT。

```powershell
cmake --preset msvc-release
cmake --build --preset msvc-release
cmake --build --preset msvc-release --target loom_ai_llm_package
ctest --preset msvc-release --no-tests=error
```

上面以 LLM 仓为例。其他仓各自提供 `msvc-release` 和对应的包目标。三包及工具的验收记录包含各源码提交、SDK 与契约版本、MSVC 完整版本、实际宿主版本、包摘要及测试结果。交付物按独立包发布。跨包安装验收采用成品组合，能力清单记录每项是否通过、所需条件和相应验收证据。

### 本机候选包实测（2026-12-08）

| 测试入口 | 已观察到的结果 |
| --- | --- |
| LLM 仓的 `loom_ai.live_vllm` | Qt 会话控制器通过 `http://127.0.0.1:8000/v1/chat/completions` 访问 WSL 的 `qwen35-4b`。两轮均返回合成校验词，第三轮取消，关闭控制器后打开同一 SQLite 库读到两个完成和一个取消。 |
| LLM 仓的 `wire.vllm_live` | 真实传输接收 SSE 增量并回读合成测试材料，用临时输入检验本轮端点授权。 |
| LLM 仓 `tests/integration` 的 `ai.installed_four_packages` | 宿主装配探针使用发行树中的 Ela 和扩展管理器，以真实四包测试仅装 LLM、补齐依赖、审批读取、禁用增强包和新进程恢复历史。宿主探针和正式桌面主程序使用不同入口，分别登记。 |
| LLM 仓的安装版真机用例 | 仅装 LLM 完成真实问答。四包装配后从获批的合成文档取得校验码并显示引用，生成三步计划后重开仍保留勾选状态和原始 Markdown。单包摘要用例验证了预览、应用、新进程恢复和恢复完整历史。下列候选包通过全部 5 项安装测试，测试提交为 LLM 仓的 `0f905e0`。 |
| 正式桌面主入口 | 用独立发行数据身份构建 Release `workbench.exe`，在隔离工作区实测单包对话及四包 Agent 模式。LLM 包 `2F5E1E76…` 在正式主程序连接 WSL 的 `qwen35-4b`，回答算式并报告 26 个输入、3 个输出 Token。后续候选包使用同一 SDK 和独立的安装验证入口。 |
| 更新的 LLM 预设测试 | 22 项通过，覆盖真实 vLLM、模型目录、单轮资料范围、审批目标替换、计划与勾选进度、会话内定位，以及 SQLite v5→v6 摘要迁移、选择性替换历史、拒绝历史发送、切换模型及恢复原文。Agent、Harness、资料工具三个独立仓的契约测试分别通过。 |
| 独立交付的起始提交 | LLM 契约 `633bb97`、本地问答及会话页 `8f95095`；Agent 回合 `bc4ed20`、预设 `1b3463f`；Harness 动作审批 `9836cbf`；资料工具快照读取 `75f836a`。哈希均属于相应业务仓。 |

LLM 仓启用真机用例时，在 CMake 配置阶段传入 `-DLOOM_AI_LIVE_VLLM_TESTS=ON`，随后运行 `ctest --preset msvc-release -L live --output-on-failure`。服务地址与模型名可以由 `LOOM_AI_VLLM_ENDPOINT`、`LOOM_AI_VLLM_MODEL` 指定。真实用例只使用合成输入。安装组合测试的额外参数见 LLM 仓 `tests/integration/README.md`。

以下摘要标识通过本次分仓构建的 Windows x64 候选包。宿主安装前审核包内容，测试从实际文件读取摘要，以便区分同名的本地构建。

| 插件 | 源码提交 | .pluginpkg SHA-256 |
| --- | --- | --- |
| LLM | `c768982` | `6C8AC42AE317C4748E4D6D053E08671535F9994F3E8879E7942499AAD8155947` |
| Agent | `14ba1a2` | `3009BC406CCEA43318609DD818C080D9606FEF04B0866358FC980C7BFA94A8DE` |
| Harness | `58fe5c2` | `79ABE69FF1569D62E1082BDA054FE8665B1384DF3AFBC8E5AFD0DFE2463A8007` |
| 资料工具 | `75f836a` | `409415659512E3B7DAC02CFD460C968FF8C10805EB8E138378C222DFD1D40981` |

### 已验证的起点

- 本机 `ela-msvc-release` 环境检查通过。安装 SDK 为 PluginRuntime 0.3.0，CMake 实际识别的 x64 MSVC 为 19.44.35222.0，Qt 为 5.15.2。
- 从本机安装树复制官方业务页模板，在临时目录使用 Release 预设完成配置、编译和打包。生成的 `external_page.pluginpkg` 包含 `package.json`、`module.json`、`external_page.dll` 和 `README.md`。此记录是业务插件开发前的 SDK 基线。四个业务仓随后分别完成了候选包构建及安装测试。
