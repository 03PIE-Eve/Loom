# AI 配套安装、更新与卸载

[八个 AI 插件](ai-architecture.md)和可选能力桥分仓发布，工作台安装器不含这些插件。工作台版本决定可装入的原生包。请按版本选择同一批次，勿混用契约 7、8、9 的包。AI Contracts 和 Platform Contracts 仅用于开发，无需导入。

## 在工作台 2.2.11 安装

[工作台 2.2.11](workbench-2.2.11-release.md) 保持契约 9。首次安装时在 **未安装** 中打开 [Loom AI LLM](https://github.com/03PIE-Eve/Loom-AI-LLM) 详情，待发布信息就绪后选择 **下载**。点击配套图标可逐项查看 UI、Session 等插件。核对选择后确认安装，启用后在「开始」页展开会话。[安装来源与配置](#选择安装来源) · [配套版本](#22-系列安装依赖)

已有契约 9 套件可以保留。在扩展管理器中将会话插件更新到 [Session 0.14.2](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.14.2)，解决长目录下首次写入失败或卸载后历史残留。[Loom AI UI 0.14.6](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.6) 单独分发，可展开查看动作和结果。若旧版已加载，先另存草稿，再从托盘退出并重开工作台。工作台用户无需下载 SDK。

单独卸载 Session 时，选择「卸载并保留插件数据」可在重装后继续使用已配置的实例和历史。若要清空会话，选择「卸载并删除插件数据」。操作前请另存需要的内容，关闭其他正在使用该历史目录的实例。[已验证的清理范围](ai-session-0.14.2-release.md#更新与卸载)

## 在工作台 2.2.10 安装

[工作台 2.2.10](workbench-2.2.10-release.md) 保留三个预装角色及契约 9。首次使用时在扩展管理器添加 [LLM](https://github.com/03PIE-Eve/Loom-AI-LLM)，审阅并安装 UI 和 Session。压缩可取消。启用后在「开始」页展开会话。[安装来源与配置](#选择安装来源) · [配套版本](#22-系列安装依赖)

已装用户可保留 LLM 1.6.0 和 Session 0.14.0，单独更新 [Loom AI UI 0.14.5](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.5)，也可导入 [`loom_ai_ui.pluginpkg`](https://github.com/03PIE-Eve/Loom-AI-UI/releases/download/v0.14.5/loom_ai_ui.pluginpkg)。插件包 SHA-256 为 `04c9118d8f2aa6f0c485b9ff2be7a76f66bc599d82be6bc7c3b33ef5ef03ec3d`。若旧 UI 已加载，请先结束当前回合并另存未发送内容，更新后从托盘退出并重开，确认 UI 运行版本为 0.14.5。桌面重挂可以保留同一会话的文字草稿，退出工作台会清空内存草稿。

[归档对账](runtime-release-review.md#2210-发行与联装对账)和[四包回归](plugin-update-plan.md#2210-四包回归)保留原批次。[UI 0.14.5 增量复验](workbench-2.2.10-release.md#ui-0145-增量复验)另列。真实模型记录见[2.2.8 本机验证](ai9-2.2.8-results.md)。

## 在工作台 2.2.9 安装

[工作台 2.2.9](workbench-2.2.9-release.md) 保持契约 9，三个预装角色与 2.2.8 相同。已安装且启用的契约 9 套件可以保留。首次安装从 LLM 查看配套，按[下方步骤](#在工作台-228-安装)核对插件版本和会话入口。[本批归档对账](runtime-release-review.md#229-发行与联装对账)与 [2.2.8 本机模型验证](ai9-2.2.8-results.md)分别留证。

## 在工作台 2.2.8 安装

工作台安装器包含 Ela 桌面 2.2.9。已有会话环境时，先检查插件版本。若 UI 版本较旧，可在扩展管理器中更新 [Loom AI UI 0.14.4](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.4) 或导入 [`loom_ai_ui.pluginpkg`](https://github.com/03PIE-Eve/Loom-AI-UI/releases/download/v0.14.4/loom_ai_ui.pluginpkg)。保留现有的 LLM 1.6.0 和 Session 0.14.0，结束当前回合并另存未发送的内容后重启，核对 UI 的运行版本。首次安装请从 LLM 入口审阅配套的 UI 和 Session，版本见[配套依赖](#22-系列安装依赖)。

[v83 概览与会话](start-page-v83-conversation.md)由桌面和 UI 配合提供。0.14.4 在同一会话服务存活时，收起再展开或重挂桌面均保留输入的文字。切换历史库、停用 UI、Session 或 LLM，以及退出工作台都会结束这份内存草稿的使用期。重挂后请重新选择附件并核对审批。安装包 SHA-256 为 `2324e5a581ba422e492ed267e38d92ca65578956116f8f2f3146984e827c3c1f`。[Windows 复验](windows-manual-checks.md) · [本机 vLLM 联装](ai9-2.2.8-results.md)

### Windows 重启后出现错误 126

如果详情页已有包名和 SHA-256，随后提示 `LoadLibraryExW failed, Windows error 126`，Windows 在加载某个模块或其依赖时失败。先从托盘退出，备份原有工作区及配置，再安装完整的 [Loom 2.2.10](workbench-2.2.10-release.md)。自 2.2.4 起，工作台会在打开工作区之前装载共享 UI 运行库。已经安装的 AI UI 和 Session 可保留，不必先卸载或清除会话数据。

重启后核对实际运行的版本。包已缺失时，从 LLM 的安装预览核对配套项并重新安装。若仅想清除残留卡片，见[移除失效引用](extensions.md#移除失效引用)。若仍出现 126，请保留「查看日志」中的模块名、加载阶段和错误码。其他依赖缺失也可能返回相同错误。

## 在工作台 2.2.2 安装

开始页空闲绳结随桌面提供。要让绳结跟随会话状态，在扩展管理器中单独更新 [Loom AI UI 0.14.1](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.1) 或导入 `loom_ai_ui.pluginpkg`。结束当前回合后重启工作台，核对实际运行的 UI 版本。已有 LLM 1.6.0、Session 0.14.0 可继续使用。[核对摘要与手验步骤](workbench-2.2.2-release.md)

## 在工作台 2.2.1 或 2.2.0 安装

先查[契约 9 的逐包记录与验收范围](ai-2.2-release.md)，只使用已正式发布且与工作台匹配的包。2.2.1 沿用 2.2.0 的契约 9 包，该版仅核对可选包的静态元数据及摘要。

## 2.2 系列安装依赖

版本范围含下限、不含上限。真实 LLM 测试暂缓。

| 要用的功能 | 入口与版本 | 配套要求 |
| --- | --- | --- |
| 短问答 | LLM 1.6.0 | 必需 UI 和 Session，各为 `[0.14.0, 0.15.0)` |
| 上下文压缩 | [Compaction 0.6.2](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.6.2) | LLM 可选配套 `[0.6.0, 0.7.0)`，默认勾选，可取消 |
| 任务编排 | Agent 0.26.0 | 必需 Harness `[0.18.0, 0.19.0)` |
| 材料与文件 | [Materials 0.6.1](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.6.1)、[Tool Files 0.10.2](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.10.2) | 分别选装。读取授权快照和浏览目录分开处理 |
| 调用业务 | Capability Bridge 0.2.0 | 在问答和编排基础上，另装 [Platform 0.2.2 服务集](extensions.md#安装与工作区) 中的 Permission 0.2.0、Capability 0.2.0 与业务插件。受管操作另需 Task。按[准入规则](ai-platform-bridge.md#如何使用)开放能力 |

## 在工作台 2.1.0 安装

使用[契约 8 的 B 批正式包](ai-implementation.md#a-线版本与工作项)，[归档摘要和组合实测](ai-p2-acceptance.md)与契约 9 分开记录。LLM 1.5.0 需要 UI、Session 各 `[0.13.0, 0.14.0)`，可选 Compaction `[0.5.0, 0.6.0)`。Agent 0.25.0 需要 Harness `[0.17.0, 0.18.0)`。按需另装 Materials 0.4.0、Files 0.9.0。桥 0.1.0 配合 Platform 0.1.0 和同契约的业务插件。

## 从 2.1.0 迁移与回退

1. 先核对要保留的每个插件是否有契约 9 版本。缺少必需包时保留原环境。结束当前回合和在途操作，核对业务结果后从托盘退出，按[升级指南](windows-installer.md#从-210-升级)备份工作区和用户目录。另行保存自选目录中的会话历史、Harness 动作日志以及原安装器和扩展包。
2. 工作台不会自动转换旧 DLL。安装契约 9 工作台后，先用空工作区按上表重新装配并重启。确认实际运行版本后再打开原工作区，检查实例启用状态、历史位置和业务授权。未确认结果的业务操作先核对回执，避免重复执行。
3. 需要回退时退出并隔离新版数据，按[修复与回退](windows-installer.md#修复与回退)恢复宿主、三角色、原工作区、用户目录和独立数据备份。恢复原契约 8 包后再重开，勿让旧版直接写入新版数据。迁移和回退都无需选择删除插件数据。

## 选择安装来源

所有原生插件在同一可信进程内运行。在扩展视图选择 GitHub 安装，输入入口仓库地址并审阅来源、版本和配套。离线安装时，先将同批 `.pluginpkg` 放在同一目录，用 PowerShell 运行 `Get-FileHash .\*.pluginpkg -Algorithm SHA256`，与对应版本的发布记录逐项核对后再选入口包。

**首次使用。** 启用 LLM、UI 和 Session 后，在[「开始」页](ai07-start-page-ui.md)点击插件抽屉中间的箭头，通过模型按钮设置本机服务地址和模型，即可直接提问。缺少任一基础服务时，抽屉保留动画，隐藏会话箭头。会话历史默认保存在应用本地数据目录的 `loom-ai-session/<工作区摘要>/history`，无需预先选择文件夹。未安装增强插件或桥尚未获得可用能力时，基础对话仍可用。

**同一契约内更新。** [Tool Files 0.10.1 → 0.10.2](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.10.2) 和 [Compaction 0.6.1 → 0.6.2](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.6.2) 可逐包审阅并在空闲时生效。先完成或取消当前调用。压缩策略需连接网关，文件工具换版后请重新打开面板并授权。若已加载 Tool Files 0.10.0 或 Compaction 0.6.0，首次升级后请退出并重开一次。UI、Session、LLM、Agent、Harness 和能力桥仍为 `restartOnly`。见[两代正式包换版记录](plugin-update-plan.md#229-两代正式包复验)。

**资料工具换版。** 自工作台 2.2.5 起支持资料工具热更新。可先升级到 [Loom 2.2.10](windows-installer.md#从-229-升级)，再安装 [Materials 0.6.1](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/download/v0.6.1/loom_ai_tool_materials.pluginpkg)。已经加载 0.5.0 时需退出并重开工作台，管理器 2.2.0 和 2.2.1 可能到提交后才提示。已加载 0.6.0 时，可在满足[单包换版条件](materials-hot-update.md)后空闲切换到 0.6.1。更新或失败恢复后，重新取得工具说明并授权。不要复用旧快照或审批。

## 配套选择

原生包格式 2 的 `companions` 是有界列表。每项声明模块、GitHub 仓库及固定身份、兼容版本下限（含）和上限（不含），并标注是否可选。工作区扩展解析已安装包、同目录包或 GitHub Release 组合，桌面负责展示和确认。宿主复核已确认的范围、内容摘要和目标，在同一事务内保存配置并发布安装索引。安装依赖与运行时服务绑定各自处理。LLM 默认配套安装 UI、Session 及可取消选择的 Compaction，Agent 配套 Harness。

可选配套未选时，已经安装的版本保持不变。必需配套缺失或身份、版本不符时停止提交。预览过期时重新确认。候选提交失败按事务记录恢复，发现外部编辑时保留现场。详见[七类操作的提交规则](adr/0009-workspace-lifecycle.md)。

配套包共同安装与运行中的模块换版是两件事。声明配套的 LLM 和 Agent 不走普通单包空闲换版。按宿主回执区分安装、实际运行和下次启动使用的版本。

## 包校验与发布边界

只在桌面检查配套声明会漏掉本地导入和服务调用。平台包读取器负责校验声明的结构、标识、来源和版本区间，打包助手在产物生成前检查同一组约束。单个包最多声明 32 个配套包，按模块标识忽略大小写去重。语言资源和桌面宿主不参与工作区的配套安装，工作台内置包不接受配套声明。模块自身标识取自实际模块清单，禁止通过大小写变化重复引用自身。读取声明不会联网或装载 DLL。

每个原生包独立生成发行清单，平台 CI 核对工作台契约、包格式和归档摘要。发行清单的 `schemaVersion` 仍为 1，原生安装包内的 `formatVersion` 为 2，语言包为 1。

SDK 提供 `plugin_runtime_add_extension_package(... RELEASE)`，将安装包和发行清单作为同一发布目标的输出。这样插件无需复制各自的工作台版本推断代码。每个发行目标使用独立的构建目录，避免同名清单互相覆盖。本地开发包保留现有默认行为。

## 手动卸载时的配置归属

普通卸载、移除本工作区配置和完全清理业务数据须分别确认。清理会话数据库或模型凭据前，先在工作台对相应插件选择[完全卸载](extensions.md#安装与工作区)。用户明确选择删除配置时，工作台沿用现有的文件清单和句柄检查，清理当前发行版下的 `loom-ai-model.json` 和 `loom-ai-session/<工作区 SHA-256>/history-location.ini`。旧版 `loom-ai` 中的两种配置也继续清理，避免覆盖升级后残留。

工作台不读取位置偏好中的目录，也不删除会话数据库、文档、系统凭据或历史数据的归属记录 `history-locations.json`。会话插件完整卸载时仍需用该记录识别自行管理的外部数据库。保留配置、取消卸载和静默卸载均不触发清理。
