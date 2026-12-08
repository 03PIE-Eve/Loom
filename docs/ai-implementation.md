# Loom AI 分仓实施专项

**四个业务仓均已产出可安装包。LLM 单包已用 WSL 本机 vLLM 完成多轮问答。四包组合已用同一个真实模型走通资料审批、读取、引用和计划生成。**

首期交付四个独立建仓和发布的 Windows x64 插件，包括 LLM、Agent、Harness 三个基础包和首个资料工具包。LLM 单装即可使用 dsh 风格的会话界面直接问答。Agent 和 Harness 就绪后，同一界面可发起增强任务，显示工具执行、审批、进度和产物。核实可用的 dsh 功能按实际的模型、运行时、系统权限和外部依赖逐项验收。[架构设计](ai-architecture.md#会话界面) · [功能清单](ai-dsh-capabilities.md)

## 项目与交付边界

| 仓库 | 包类型 | 首个版本的插件身份 |
| --- | --- | --- |
| `Loom-AI-LLM` | `business`，使用 `QtUiPluginSdk`，提供 AI 工作台页签 | `loom.ai.llm` |
| `Loom-AI-Agent` | `service`，使用 `QtPluginSdk` | `loom.ai.agent` |
| `Loom-AI-Harness` | `service`，使用 `QtPluginSdk` | `loom.ai.harness` |
| `Loom-AI-Tool-Materials` | 独立发布的首个工具服务包，使用 `QtPluginSdk` | `loom.ai.tool.materials` |

各仓库建议位于 Loom 的同级目录。模块 ID 为对应插件 ID 加 `org.` 前缀，初始包版本为 `0.1.0`。跨仓通过安装后的 `LoomAiContracts` 组件与 PluginRuntime SDK 对接，组件独立安装供编译使用，不占用宿主插件名额。各仓拥有自己的构建、发布与夹具，以回归用例确认替换兼容性。[SDK 消费指南](sdk-consumer.md)

### 在桌面使用本机 WSL 模型

1. 启动 WSL 中已有的 vLLM 服务。在 Windows 上用 `Invoke-RestMethod http://127.0.0.1:8000/v1/models` 查看服务列出的模型标识；本机验收返回 `qwen35-4b`。
2. 打开 Loom 的扩展管理器，安装并启用 `Loom-AI-LLM/build/msvc-release/loom_ai_llm.pluginpkg`。打开 **AI** 页签，首次使用时选择存放会话历史的目录。
3. 在页签的模型设置中选择 **本机 vLLM**，填写 `http://127.0.0.1:8000/v1/chat/completions`，点击 **刷新列表** 选择模型并保存。在底部输入问题，后续可直接追问或停止生成。
4. 需要资料审批时，再从另外三个仓的 `build/msvc-release/` 安装 Agent、Harness、Tool-Materials 包。在同一页签切换到 Agent，选择 **读取所选资料**，添加文件，确认本轮发送范围。模型提出读取动作后，页签显示文件名、资料标识和摘要，批准后才取出正文。
5. 选择 **制定计划** 可以用自然语言生成待办清单。勾选状态保存在该会话；切回直接问答即可继续聊天。

本机采样的 Loom 运行目录带 Qt Core、Gui、Widgets 等现有组件。LLM 的公开历史采用静态编入的 SQLite，本机 vLLM 的 OpenAI Chat Completions 接口通过系统 WinHTTP 访问。Harness 独立管理执行检查点和私有记录。同一用例使用重放模型重复运行，真实联调使用 Windows 回环端点访问 WSL 已有模型，资料授权绑定本轮端点。服务启用认证时才需要凭据。候选包在干净的目标 Loom 运行树核对依赖和装载结果。[现有 WinHTTP 实现](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/blob/7c0048d0607b2d78e06d0aba5520a9ac4b4d6aa5/winhttp_exchange.cpp)

## 工作项及完成条件

| 编号 | 工作项 | 依赖 | 交付与完成条件 | 状态 |
| --- | --- | --- | --- | --- |
| AI-01 | LLM 单包问答 | 已验证的 SDK 模板 | 单包提供会话页、公开历史和流式模型网关。用重放及本机 vLLM 适配器验证多轮、停止、模型配置、用户给定材料和重启历史。 | 单包宿主重放、真实模型的会话控制器与传输测试已通过 |
| AI-02 | 契约与基础三包 | AI-01 安装基础 | 由 LLM 仓发布版本化的 `LoomAiContracts`。三个业务仓仅用安装后的契约、SDK 与各自夹具构建，随后用成品在干净安装树验证逆序启用、单边缺失、版本不匹配、退役与重装。 | 独立构建、实际安装、逆序与退役已通过；不兼容的 Agent v2 不能接入 v1 路由，单包问答继续可用 |
| AI-03 | Agent、Harness 与首个工具 | AI-02 的接口基线 | Agent 实现单 Agent 循环，模型请求复用 LLM 网关。Harness 处理授权、分派、取消及检查点。独立工具仓交付 `read_material`，验证按已知引用读取、拒绝、撤销、替换工具与交付结果。 | 四包重放和真实 vLLM 审批读取通过；检查点写入失败时读取正文的次数为零 |
| AI-04 | 会话内的增强交互 | AI-03 可分派任务 | LLM 页签用公开事件显示可折叠的工具过程、就地审批、引用预览与报告导出。关页重开、丢失通知及停用增强包后，均可从已提交的历史还原同一轮次。 | 安装测试已验证审批、交付、移除增强包后重开历史 |
| AI-05 | dsh 可用能力逐项交付 | 对应接口和操作边界就绪 | 按清单交付提供方适配、工作区、Agent 工作流与调度、Harness 执行与独立工具。需要多套 Agent 能力组合时引入预设，验证它仅选用已就绪、已授权的能力。 | 部分交付，逐项进度见能力清单 |

AI-01 可独立验收和交付。AI-02 的模型、Agent 和 Harness 接口定型后，业务仓并行实现各自的假实现和真实实现。AI-03 与 AI-04 组合过关便可交付增强版本。AI-05 按功能清单逐项关闭，基础闭环完成后仍保留未验收能力的交付状态。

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
| LLM 仓的安装版真机用例 | `ai.installed_llm_vllm` 在仅装 LLM 时完成真实回答。`ai.installed_four_packages_vllm_tool` 验证批准后才能取得合成文档中的校验码，回答带来源。`ai.installed_four_packages_vllm_plan` 通过正式页签生成三步计划，勾选一项后新进程重开仍为 1/3，原始 Markdown 相同。安装组合在下列候选包上共 4/4 通过，测试提交为 LLM 仓的 `6682f84`。 |
| 正式桌面主入口 | 用独立发行数据身份构建 Release `workbench.exe`，在隔离工作区实测单包对话及四包 Agent 模式。主入口截图对应较早的候选包，后续候选包按下列摘要进行安装测试。 |
| 更新的 LLM 预设测试 | 17 项通过，覆盖真实 vLLM、目录刷新、断流与取消、历史并发和重开、`/` 命令、`@` 节录范围、审批目标替换、计划结构、勾选进度、历史库 v4→v5、会话内定位等。Agent、Harness、资料工具三个独立仓的契约测试分别通过。 |
| 独立交付的起始提交 | LLM 契约 `633bb97`、本地问答及会话页 `8f95095`；Agent 回合 `bc4ed20`、预设 `1b3463f`；Harness 动作审批 `9836cbf`；资料工具快照读取 `75f836a`。哈希均属于相应业务仓。 |

LLM 仓启用真机用例时，在 CMake 配置阶段传入 `-DLOOM_AI_LIVE_VLLM_TESTS=ON`，随后运行 `ctest --preset msvc-release -L live --output-on-failure`。服务地址与模型名可以由 `LOOM_AI_VLLM_ENDPOINT`、`LOOM_AI_VLLM_MODEL` 指定。真实用例只使用合成输入。安装组合测试的额外参数见 LLM 仓 `tests/integration/README.md`。

以下摘要标识通过本次分仓构建的 Windows x64 候选包。宿主安装前审核包内容，测试从实际文件读取摘要，以便区分同名的本地构建。

| 插件 | 源码提交 | .pluginpkg SHA-256 |
| --- | --- | --- |
| LLM | `02674a2` | `2F5E1E76B9F781B84CB2919B7F68E59507441A8888FB7B50659E96B0AFFD936B` |
| Agent | `14ba1a2` | `3009BC406CCEA43318609DD818C080D9606FEF04B0866358FC980C7BFA94A8DE` |
| Harness | `58fe5c2` | `79ABE69FF1569D62E1082BDA054FE8665B1384DF3AFBC8E5AFD0DFE2463A8007` |
| 资料工具 | `75f836a` | `409415659512E3B7DAC02CFD460C968FF8C10805EB8E138378C222DFD1D40981` |

### 已验证的起点

- 本机 `ela-msvc-release` 环境检查通过。安装 SDK 为 PluginRuntime 0.3.0，CMake 实际识别的 x64 MSVC 为 19.44.35222.0，Qt 为 5.15.2。
- 从本机安装树复制官方业务页模板，在临时目录使用 Release 预设完成配置、编译和打包。生成的 `external_page.pluginpkg` 包含 `package.json`、`module.json`、`external_page.dll` 和 `README.md`。此记录是业务插件开发前的 SDK 基线。四个业务仓随后分别完成了候选包构建及安装测试。
