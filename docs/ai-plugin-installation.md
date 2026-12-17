# AI 配套安装、更新与卸载

[八个 AI 插件](ai-architecture.md)按仓独立发布。1.1.0 的原生包对应工作台契约 7，不能装入契约 8。面向 2.1.0 的版本与实测见 [P2 矩阵](ai-implementation.md#a-线版本与工作项)和[制品核对记录](ai-p2-acceptance.md)。[组合验收](ai-acceptance.md)分别覆盖八插件独立运行和可选平台能力。桥和五项通用服务均不列为基础问答的必需配套。

## 在工作台 2.1.0 安装

在扩展视图选择 GitHub 安装，输入入口仓库地址并审阅配套。离线导入时，先把同一批次的 `.pluginpkg` 放入同一目录，再选入口包。AI Contracts 是开发依赖，无需导入。所有插件均在可信进程内运行。

| 要用的功能 | 入口与配套 | 当前可接受的版本 |
| --- | --- | --- |
| 短问答 | [LLM 1.5.0](https://github.com/03PIE-Eve/Loom-AI-LLM)，必需 UI 和 Session | UI、Session 各 `[0.13.0, 0.14.0)` |
| 摘要压缩 | 在 LLM 的审阅中默认勾选 Compaction，可取消或单独停用 | `[0.5.0, 0.6.0)` |
| 任务编排 | [Agent 0.25.0](https://github.com/03PIE-Eve/Loom-AI-Agent)，必需 Harness | Harness `[0.17.0, 0.18.0)` |
| 授权材料、目录和预览 | [Materials](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials) 与 [Files](https://github.com/03PIE-Eve/Loom-AI-Tool-Files) 各自安装 | 分别为 0.4.0、0.9.0 |
| 调用平台能力 | [Capability Bridge 0.1.0](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge) 独立安装 | 另装 [P1 服务 0.1.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.1.0) 和业务插件，按[开放清单](ai-platform-bridge.md#如何使用)配置 |

**首次使用。** 启用 LLM、UI 和 Session 后，在[「开始」页](ai07-start-page-ui.md)点击插件抽屉中间的箭头，通过模型按钮设置本机服务地址和模型，即可直接提问。缺少任一基础服务时，抽屉保留动画，隐藏会话箭头。会话历史默认保存在应用本地数据目录的 `loom-ai-session/<工作区摘要>/history`，无需预先选择文件夹。未安装增强插件或桥尚未获得可用能力时，基础对话仍可用。

**更新。** 从 A 批升级时分别审阅 LLM 和 Agent 的配套更新，Files 和 Materials 单独更新。本批均声明 `restartOnly` 和 `stateTransfer=false`。运行中更新会暂存新版本，重启工作台后生效。等待工具审批时，如要停用工具插件，可先停止当前回合，避免一直等到审批结束。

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
