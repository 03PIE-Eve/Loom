# Loom 总计划 · 通用微内核、可选 AI 与 Swarm Runtime

[全局进度](#全局进度) · [后续专项与执行顺序](#后续专项) · [从新环境继续](#从新环境继续)

**[P3 Swarm 研究原型](swarm-implementation.md)已完成 10/10 项技术验收。** [Loom-Swarm](https://github.com/03PIE-Eve/Loom-Swarm) 已发布 [0.4.0 研究预览](https://github.com/03PIE-Eve/Loom-Swarm/releases/tag/v0.4.0)，包含独立运行时、研究 SDK、两套分工策略与离线回放。[P3-08 适配器](swarm-implementation.md#loom-适配与对照实验)已在本机验收，暂未公开发布。原 5 个专项冻结在 **26/33**，剩余 7 项保留原判据，未计通过。

**2026-12-31 更新。** [Session 0.14.2 与 Workbench SDK 2.2.12](ai-session-0.14.2-release.md) 已分仓发布。已有 2.2.11 工作台只需更新 Session 即可修复长目录问题。已复验升级、两种卸载、九包在线安装与本机两轮问答。[独立复现材料](runtime-consumer-review.md#2212-外部复现材料)已更新，冻结时尚无独立回执。

**2026-12-27 更新。** [Loom 2.2.11](workbench-2.2.11-release.md) 已发布。安装器包含 Ela 桌面 2.2.11、工作区扩展管理器 2.2.3 和运行日志 2.2.0。[简体中文 1.0.6](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.6) 单独分发。新版统一扩展详情，修复多窗口登录状态被误清除以及删除配置后重装仍有额外插件的问题。[升级与回退](windows-installer.md#从-2210-升级)。

工作台使用 [PluginRuntime SDK 1.0.0](#pluginruntime-10) 和工作台契约 9。[服务集 0.2.2](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.2) 单独发布，只有追踪服务变更。[八个 AI 插件和能力桥](ai-2.2-release.md)已发布契约 9 版本。[2.2.8 本机模型与业务联装](ai9-2.2.8-results.md)通过。

[2.2.9 两轮五小时强化](runtime-soak-plan.md#229-第二轮强化)均未通过。[同源堆对照](runtime-soak-plan.md#229-分钟间隔堆对照)已复核，2.2.10 的工作台和探针共同[申请分段堆](adr/0017-workbench-heap.md)。[公开包预检与短演练](runtime-soak-plan.md#2210-实机记录)通过。[长稳、多屏与人员验收](#后续专项)一并冻结，[最终双签](runtime-signoff.md)仍为 `hold`。

**HOT-01 至 04 已完成。** Materials 0.6.1、Tool Files 0.10.2、Compaction 0.6.2 和 Observability 0.2.2 已分别发布。[工作台 2.2.9](plugin-update-plan.md#229-两代正式包复验) 和 [2.2.10](plugin-update-plan.md#2210-四包回归) 各完成 81 个单包进程和 24 种联装顺序的复验。

**v83 开始页已发布。** [概览与会话](start-page-v83-conversation.md)由 [Ela 桌面 #18](https://github.com/03PIE-Eve/Loom-Desktop-Ela/pull/18)、[#19](https://github.com/03PIE-Eve/Loom-Desktop-Ela/pull/19) 和 [AI UI #16](https://github.com/03PIE-Eve/Loom-AI-UI/pull/16) 配合实现。工作台安装器包含新版桌面，会话插件独立发布，建议安装 [Loom AI UI 0.14.6](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.6)。更新已加载的 UI 或 Session 后重启。[侧栏与会话列对齐](start-page-v83-conversation.md#会话列与侧栏)。[同一会话重挂时保留草稿](ai9-2.2.8-results.md#ui-0144-增量复验)。图形上下文不可用时回退到 CPU。

**Windows 扩展与动效。** 2.2.3 工作台安装器止于候选。2.2.4 修复[冷启动错误 126](development.md#工作区扩展的冷启动复验)和首次打开会话的主题错位，支持[单独清除失效引用](extensions.md#移除失效引用)。[生长与安装动画](start-page-v83-conversation.md#双绳标记与重绘间隔)分别跟随会话工作状态和工作台更新进度。CPU 与 GL 按实际时间绘制亮部。[AI UI #17](https://github.com/03PIE-Eve/Loom-AI-UI/pull/17) 缓解[首次打开会话与审批面板的停顿](start-page-v83-conversation.md#首次打开会话和审批)。已有 2.2.4 的用户只需更新 UI 插件并重启。

**动效验收。** [2.2.4 的初始结果](workbench-2.2.4-release.md)保留。2.2.8 [实机记录](windows-manual-checks.md#228-复验记录)覆盖冷开、实际下载进度、两种分辨率的重绘、单屏三档缩放和 56 次桌面重挂。还需补实体显示器间双向移动及恢复。

Loom 的目标是让普通软件在没有 AI 时也能独立安装、运行和恢复。P2 让 Agent 经用户批准调用既有业务能力。P3 将支持研究者在同一组业务和数据上替换群体算法，无需修改内核、宿主或桌面。

**2026-12-21 · [三项插件热更新](idle-service-updates.md) 已发布。** [Tool Files 0.10.1](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.10.1)、[Compaction 0.6.1](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.6.1) 和 [Observability 0.2.1](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.1) 支持由工作台逐项审阅的空闲换版。加上 Materials，14 个可选原生包中已有 4 个通过 Windows DLL 空闲换版验证。首次从已加载的旧版迁移仍须重开。后续已完成[两代正式包复验](plugin-update-plan.md#229-两代正式包复验)。其余 10 项的[当前策略](plugin-management.md#哪些插件可以热更新)分为仅重启和同镜像重建，已完成[逐包评估](plugin-update-plan.md#逐包复验记录)。详见[接入边界与 DSH 对照](adr/0016-idle-service-links.md)。

**2026-12-20 · [插件管理专项](plugin-management.md) 已交付。** [跟踪 #146](https://github.com/03PIE-Eve/Loom/issues/146) · [逐项验收](plugin-management-validation.md)。PM-01 至 PM-03 修复跨版本恢复的缺包误报，按实际驻留版本预告重启。PM-04 至 PM-06 支持单页应用、文件夹、15 项目录和逐项更新。PM-07 根据安装归属和服务依赖逐项启停、卸载，保留共享包及用户数据。PM-08 通过 Windows 旧档案回读、桌面菜单、安装升级、修复和回退验证。个人设备的[手动体验](workbench-2.2.7-release.md#安装后手验)单列。

**2026-12-20 · [Materials 0.6.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.6.0) 已发布。** [MAT-01 至 MAT-06](materials-hot-update.md)通过。Loom 2.2.5 支持资料工具在空闲时单包换版。若已加载 0.5.0，首次迁移仍需重开。Windows 主线以 0.6.0 正式包和隔离版本验证实际 DLL 换版、正式 Harness [订阅重绑](adr/0014-idle-update-subscriptions.md)、旧引用失效、审批撤回、失败回退和重开。GCC 与 MSVC 各通过 512 项，SDK 通过 72 项，安装候选通过 26 项。[发行记录和手验步骤](workbench-2.2.5-release.md)。

## 全局进度

| 阶段 | 交付物 | 当前状态 | 下一项验收 |
| --- | --- | --- | --- |
| [P0 通用微内核与宿主](#p0-通用微内核与宿主) | Windows 工作台、三个默认角色、插件 SDK | [2.2.11 已发布](workbench-2.2.11-release.md) | [独立复现与双签](runtime-signoff.md)、[实体跨屏](windows-manual-checks.md)和[正式长稳](runtime-soak-plan.md)冻结 |
| [P1 通用平台服务](#p1-通用平台服务) | 一份公开契约、五个可选原生插件 | Platform Contracts 1.2.0、服务集 0.2.2 已发布，Observability 可单独换版，[五项服务均通过契约 9 验收](platform-0.2-release.md) | [能力桥及业务回执](ai9-2.2.8-results.md#b-线)已复验。[追踪换版和状态恢复](plugin-update-plan.md#2210-四包回归)已通过 |
| [P2 可选 AI 生态](#p2-可选-ai-生态) | 八插件独立套件，再加可选能力桥 | [九个契约 9 插件包已发布](ai-2.2-release.md)，2.2.0 宿主离线装配 5/5 通过，[UI 0.14.6 和 Session 0.14.2](ai-session-0.14.2-release.md) 已联装，[Materials、Files 和 Compaction 完成空闲换版](plugin-update-plan.md#2210-四包回归) | [2.2.8 十二组复验](ai9-2.2.8-results.md)通过，含本机问答、压缩、统计、导出、撤回和恢复 |
| [PluginRuntime 1.0](#pluginruntime-10) | 稳定 SDK、组合接口、跨仓验收与恢复手册 | [Workbench SDK 2.2.12](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.12) 已发布，必做断言 50/54（92.6%） | [主线回归](runtime-progress.md#合并-136-后的回归)与[剩余四条](runtime-signoff.md#七条断言的归属) |
| [P3 Swarm 科研基础设施](#p3-swarm-科研基础设施) | 独立运行时、实验运行器、研究 SDK 和可选 Loom 适配器 | [10/10 项技术验收](swarm-implementation.md#复验证据)，其中适配器为本地验收 | [研究核心](https://github.com/03PIE-Eve/Loom-Swarm/releases/tag/v0.4.0)已公开，适配器独立发布另计 |

**交付顺序与运行依赖分开。** P0 可以单独交付。P1 服务和 P2 基础套件都能单独装在契约匹配的工作台上。P2 的能力桥同时依赖两边的契约。P3 先用模拟成员和工具独立验证，接入真实模型与业务时再按需装配 P2 和 P1。

**贯穿四个阶段的用例是文档导出。** P0 验证插件退出和换版时草稿与导出不中断。P1 让菜单和脚本调用同一导出能力。P2 加入经用户授权的 Agent。P3 可复用该场景，对照不同成员协作策略下的完成率、耗时和资源消耗。

## 后续专项

**Swarm 专项**　[独立记录](swarm-implementation.md)包含 P3-01 至 08、EXP-01 与 EXP-02。研究侧 9 项有公开复现材料。P3-08 在两套隔离宿主中通过。冻结项不随研究进展自动完成。

**原 5 个专项已冻结，已完成 26/33，剩 7 项**。2.2.8 的 [SOAK-02、03](runtime-soak-plan.md#隔离桌面复跑) 曾通过，总数为 24/33。2.2.9 的[首轮](runtime-soak-plan.md#229-强化结果)和[第二轮强化](runtime-soak-plan.md#229-第二轮强化)均出现四窗私有内存中位数连续上升，两项重新打开。[逐角色退出](runtime-soak-plan.md#229-逐角色退出)和[五组分钟对照](runtime-soak-plan.md#229-第二批分钟对照)已复核。[原间隔堆对照](runtime-soak-plan.md#229-分钟间隔堆对照)中，默认组复现增长，分段堆组通过诊断。该对照使用私下构建。[2.2.10](runtime-soak-plan.md#2210-实机记录) 已通过公开包预检和三轮停启，正式计量为零。

**冻结范围与恢复条件。** 保留记录和入口，待明确恢复相应专项后再执行。冻结不豁免原验收要求。

1. **REV-02 冻结。** 已备好 SDK、复现工程和[首轮记录模板](runtime-consumer-review.md#2212-外部复现材料)。恢复后由未参与实现的开发者保存首轮操作、修正过程和本人结论。
2. **SOAK-02 至 05 和 WIN-06 冻结。** 长稳保留原失败记录和门槛，恢复时先核对制品并从预检开始。WIN-06 暂无实体多屏条件，保留单屏回归，待支持多屏后单独补验。
3. **REV-03 冻结。** 最终签核 维持 `hold`。待独立复现和正式长稳等其余 26 项 Runtime 必做任务均通过后再双签。WIN 和 HOT 另列，不增加 Runtime 的签核条件。

| 专项 | 完成 | 已有结果 | 下一步 |
| --- | ---: | --- | --- |
| [AI9 · 模型与业务](ai-contract9-validation.md) | 5/5 | 2.2.8、九个正式 AI 包与本机 vLLM 的[十二组复验](ai9-2.2.8-results.md)通过，2.2.10 的[离线联装](workbench-2.2.10-release.md#离线业务联装)与 [UI 0.14.5 增量复验](workbench-2.2.10-release.md#ui-0145-增量复验)单列。当前 [Session 0.14.2 增量复验](ai-session-0.14.2-release.md#实际验证)通过 | 受验制品改变时重锁输入，复跑相关组合 |
| [SOAK · Windows 长稳](runtime-soak-plan.md) | 1/5 | 2.2.9 两轮强化各 301 份记录、30 份导出和退出相符。私有内存首末窗分别净增 3.61 和 4.73 MiB，均触发趋势判据 | [2.2.10 预检和演练](runtime-soak-plan.md#2210-实机记录)通过。SOAK-02 至 05 冻结。恢复时用 2.2.10 同源制品按[相同堆策略](adr/0017-workbench-heap.md)重跑预检、演练和五小时强化，通过后另启 1 小时预热和 24 小时计量 |
| [REV · 消费者与签核](runtime-signoff.md) | 1/3 | REV-01 [三项维护职责复核](runtime-consumer-review.md#维护者复核结论)通过，[SDK 2.2.12 交接包](runtime-consumer-review.md#2212-外部复现材料)在两个本机目录通过复验，[私有四仓报告](runtime-release-review.md#workbench-sdk-2210)已复算 | REV-02 和 REV-03 冻结，恢复后仍须独立复现及最终双签 |
| [WIN · Windows 体验](windows-manual-checks.md) | 5/6 | WIN-01 至 05 通过，[2.2.9 单屏复验](windows-manual-checks.md#229-单屏复验)和[2.2.10 采集工具复验](windows-manual-checks.md#2210-采集工具复验)另行记录 | WIN-06 冻结。恢复时补 100%、150%、200% 实体跨屏、输入定位和资源释放 |
| [HOT · 插件换版](plugin-update-plan.md) | 14/14 | 4 个可在空闲时换版，4 个仅能用原 DLL 重建，6 个重启后生效。[两代正式包复验](plugin-update-plan.md#2210-四包回归)已通过 | 后续插件更新时按单包策略复核依赖、版本与恢复 |

[原七条断言](runtime-signoff.md#七条断言的归属)中 AI9 两条和 REV-01 已通过，SOAK 两条、REV 两条待验。WIN 和 HOT 单列。遇到数据丢失、重复提交、越权或未解释的资源增长时按[原签核规则](plugin-runtime-1.0.md#part-17)处理。各专项的步骤用于安排执行，Runtime 完成数只按原断言计算。

每个工作项在所属专项下关联责任仓、PR 或复验报告。记录批次、提交、制品摘要、环境、操作、预期与实际结果、失败或跳过原因、复核人及下一步。原始日志、个人路径、密钥与业务正文留在测试环境，仓库只保留脱敏结论和证据索引。修复后保留原失败记录，列明重跑范围。

## 架构边界

| 所有者 | 长期职责 |
| --- | --- |
| C++17 Core | 实例与代次、依赖、服务、事件、作用域、调度与取消。保持可移植，业务类型和数据库实现留在上层 |
| Runtime Host | 持有 Kernel、调度器、模块登记、工作区会话与协调驱动。管理生命周期、安装索引、换版、恢复和最小诊断 |
| 默认工作台插件 | Desktop Ela 持有视图，Workspace Extensions 负责发现与安装审阅，Runtime Logs 负责日志归档和查询。关闭桌面与退出宿主分别处理 |
| 业务与平台插件 | 业务插件拥有数据、任务和业务端点。可选增强插件绑定所需服务，退出时保留基础业务实例 |
| AI 与 Swarm | 会话、模型、动作与实验各有唯一状态来源。研究插件决定成员策略、可见范围内的决策和协作方式 |

第三方复用 Loom Host 和公开 SDK。跨仓只依赖公开契约，宿主实现不链接进业务 DLL。使用首版设计，契约变更同步迁移第一方消费者。旧原生包按目标契约重新构建，普通停用、升级和卸载保留业务数据。

[平台架构](architecture.md) · [宿主独立交付决策](adr/0004-independent-host.md) · [SDK 指南](sdk-consumer.md) · [数据清理边界](adr/0002-native-data-removal.md)

## P0 通用微内核与宿主

目标是移除全部上层角色后，宿主仍能维持工作区、诊断故障、恢复角色或正常退出。以 [Loom 2.2.11](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.11) 的实际交付为准。

| 批次 | 已交付范围与验收边界 |
| --- | --- |
| P0-0 架构与契约 | 工作台契约 9、PluginRuntime SDK 1.0.0 和 [Workbench SDK 2.2.12](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.12)。独立工程使用安装后的 SDK 构建 |
| P0-1 运行时所有权 | 宿主持有配置会话、运行定义和驻留记录。管理器退出不带走工作区 |
| P0-2 生命周期与目录 | [安装、启用、停用、重建、更新、卸载和恢复](adr/0009-workspace-lifecycle.md)共用预览、提交和回执。快照分列安装、配置、运行、更新与资源状态。冷启动先恢复未完成的目录事务 |
| P0-3 受控换版 | 可信单模块在满足声明、依赖与安全点时可空闲换版。失败恢复旧服务。动态子树须能重建，配套安装不承诺整组在线切换 |
| P0-4 上层角色解耦 | 桌面、日志、管理器可停用和重挂。关窗后后台任务继续，最小恢复入口由宿主保留 |
| P0-5 独立交付 | [2.2.11 正式候选](workbench-2.2.11-release.md)已验证全新安装、从 2.2.10 升级、损坏修复和回退至 2.2.10。长稳记录仍待补齐 |

桌面验收分为 [2.2.2 渲染基线](start-page-v83-rendering.md)和[完整会话页复验](start-page-v83-conversation.md)。100% 缩放下，工作态 920 × 640 和 1920 × 1080 的硬件目标分别为每秒至少 60 和 30 次背景重绘。只有自动选择硬件 GL 的测量可用于该项验收。此项不改变 PluginRuntime 1.0 断言计数。

[三个业务包联调](independent-host.md#七类操作与独立业务包验收)以未保存文档和在途导出为基准。停用提供者只影响增强功能。提供者 A 换到 B，C 激活失败后恢复 B。核对文档实例、代次、草稿、导出结果和重开状态。

[SDK 源码联装](runtime-progress.md#主线合并与回归)已覆盖 1,000 次同镜像启停、100 轮角色重挂与 64 个驻留槽。长稳补验要在同一 Windows 进程中使用同批制品连续运行，记录内存、线程、句柄、窗口、模块驻留与业务回执。短测累计时长不能替代这份记录。[2.1.0 的长稳补验](mk-implementation.md#210-发布后补验) · [内存核查基线](p1-memory.md)

## P1 通用平台服务

[Platform 0.2.2](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.2) 包含五个独立的 `.pluginpkg`。在 Loom 2.2.10 上可按需安装 Observability 0.2.2。Permission、Capability、Storage 和 Task 保持 0.2.0 原包。开发契约仍为 [Platform Contracts 1.2.0](https://github.com/03PIE-Eve/Loom-Platform-Contracts/releases/tag/v1.2.0)。[安装与配套版本](extensions.md#安装与工作区)

| 批次 | 交付结果 |
| --- | --- |
| P1-0 依赖与所有权 | Capability 管发现与调用，Permission 管审阅与一次性授权。Task 为受管动作提供进度和协作取消。Storage 负责命名空间与事务，Observability 保存有界的阶段记录 |
| P1-1 契约独立 | 公共服务键、描述和字段规则归契约仓。服务实现只消费安装后的公开契约，存储实现与模型协议不进入 Core |
| P1-2 原生插件化 | 五个服务独立装配，主体来自[工作区来源查询](adr/0010-workspace-origin.md)。直接调用要求 Permission 和 Capability，受管发布另需 Task。存储与观测按需引入 |

[契约 9 逐项验收](platform-0.2-release.md)覆盖五项服务和无 AI 文档导出。菜单和脚本以各自身份调用 `document.export`，核对拒绝、撤回、重放、取消和真实提交。撤下五项服务后仍能编辑同一代草稿。[服务设计记录](https://github.com/03PIE-Eve/Loom-Platform/blob/v0.2.0/DESIGN.md)

[契约 8 验收](https://github.com/03PIE-Eve/Loom-Platform/actions/runs/49983782095)对应 Loom 2.1.0、[Platform Contracts 1.1.0](https://github.com/03PIE-Eve/Loom-Platform-Contracts/releases/tag/v1.1.0) 和 [Platform 0.1.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.1.0)。下列 P2 记录中的 Agent 在此组合上复用同一业务端点。

## P2 可选 AI 生态

[契约 9 迁移](ai-2.2-release.md)使用 Workbench SDK 2.2.0 和 AI Contracts 3.2.0。短问答只需 LLM、UI 和 Session。业务调用另需 Agent、Harness、能力桥、对应的 [Platform 0.2.2](platform-0.2-release.md) 服务及实际业务提供方。2.2.8 的[契约 9 专项](ai-contract9-validation.md)已复验在线安装与本机模型。

[会话视图](ai07-start-page-ui.md)继续通过 `ui.startPage/v1` 挂载。[v83 会话](start-page-v83-conversation.md)用本地服务替身验证模型选择、取消、审批、资料和交付物。真实审批和结果续写见[平台能力复验](ai9-2.2.8-results.md#b-线)。

下表记录 Loom 2.1.0 的 [P2 工作项 00–17](ai-implementation.md)。该批使用工作台契约 8，模型验收结果仅适用于当时的组合。

| 批次 | 已交付与实际验收 |
| --- | --- |
| P2-0 | 用 2.1.0 SDK 独立安装 AI Contracts 3.0.0，统一宿主版本和工作区来源。错误 SDK 和旧包被拒绝 |
| P2-1 | 先验 Materials 启停与代次，再只装 LLM、Session、UI。真实问答、取消、桌面重挂和重开不重复发送或写入 |
| P2-2 | 加入 Compaction、Agent、Harness、Files 和 Materials。无 P1 完成 A01–A06，独立发布八插件套件 |
| P2-3 | 新增可选的 [Loom-AI-Capability-Bridge](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/releases/tag/v0.1.0)，以只读文档统计验证无附件工具发现、审批、执行和结果续写 |
| P2-4 | 复用 P1 文档导出，验证三种调用方、取消与提交竞争、授权失效、故障对账和可选服务退出 |
| P2-5 | 从正式 SDK 重建同批插件，完成 A01–B06、整组升级与在线安装。撤桥保留文档与直接问答 |

契约 9 的八个 AI 插件和能力桥中，[Materials 0.6.1、Tool Files 0.10.2 和 Compaction 0.6.2](plugin-update-plan.md#2210-四包回归) 声明 `replaceWhenIdle`，其余六项仍为 `restartOnly`。按[单包条件](plugin-management.md)逐项判断。[动态子树重建与恢复](runtime-experiments.md#m2-09-动态子树)仍限于隔离试验。真实推理遵循现有回环端点约束，模拟模型和真实模型分开留证。

[契约 9 逐包记录](ai-2.2-release.md) · [契约 8 实测、PR 与摘要](ai-p2-acceptance.md) · [能力桥与回执](ai-platform-bridge.md) · [模型环境和十二组验收](ai-acceptance.md) · [配套安装](ai-plugin-installation.md)

## PluginRuntime 1.0

[完整计划与逐项验收](plugin-runtime-1.0.md) · [实施记录与下一项验证](runtime-progress.md) · [组合与所有权决策](adr/0011-sdk-composition.md)

已锁定 [6b358006 和 16 个关联仓的基线](runtime-baseline.md)，完成两版四仓联调。[独立工程](runtime-fixture.md) 和 [SDK 指南](sdk-consumer.md#先运行不依赖-qt-的组合示例) 演示服务撤回、恢复和异步保存。Session 与 UI 共迁移 39 处绑定。2.2.8 同一份正式 SDK 下分别通过 28 项和 20 项源码测试。[A02–A05](ai9-2.2.8-results.md#a-线)另用正式安装包实测。

[M2-01 至 M2-03 的六条断言](plugin-runtime-1.0.md#part-7)已验证。[事件与宿主日志](runtime-diagnostics.md)覆盖缺服务、恢复、换版回退、清理失败和重挂，原始记录见[逐项证据](runtime-progress.md#m2-复验)。[依赖对照](runtime-dependencies.md)解释缺失、类型、版本、能力和环，以及动态消费的退役范围。M0、M1 已补[试点技术评审及独立工程复验](runtime-consumer-review.md)。M1-09 B 的配置示例通过安装树及接口改名检查。[同机性能比较](runtime-performance.md#契约-9-主线比较)已通过，保留前几轮校准失败记录。

[M2-04 至 M2-06](plugin-runtime-1.0.md#part-8)已通过六条技术断言。[原位配置](runtime-configuration.md)只对目录和本代插件共同声明的兼容变更开放。普通更新继续换代。独立追踪示例验证 512 → 4 → 8、保存冲突和换版恢复。正式 Platform 仍固定 512。候选 Qt 插件须以配套 SDK 重编，旧布局在加载前拒绝。详见[配置复验](runtime-progress.md#配置复验)。

[M2-07 至 M2-09](runtime-experiments.md)已随 [#131](https://github.com/03PIE-Eve/Loom/pull/131) 合并至 `main`，工作台保持契约 9。工作区搜索按就绪状态独立启停，调用参数按子树复制并受父级预算限制。宿主使用登记过的成员恢复动态子树，缺少重建依据时提示重启。两项 SDK 示例和一项隔离试验均未改变工作台默认策略。[主线回归](runtime-progress.md#合并-131-后的回归)

[M3-01 与 M3-02](runtime-reliability.md)增加两档种子重放、5 组确定性闸门和 11 个跨进程中断窗口。[可靠性复验](runtime-progress.md#m3-复验)核对了 100 个种子各 1,000 步、11 个进程窗口各 100 轮、Windows 原生模块恢复和四仓联装。[#132](runtime-progress.md#合并-132-后的回归) 已合入主线，长稳工具会核对三个角色的归档和安装 DLL。

27 项必做任务中，24 项的两条断言均通过。M0-03 A、M1-08 B 和 M3-06 B 已完成。还需 M1-09 A 的独立复现、M3-07 两条长稳断言及 M3-09 A 的最终签核。[Linux Core 压力测试](runtime-progress.md#linux-core-压力测试)单列。

[桌面 #14 和 Loom #136](runtime-progress.md#合并-136-后的回归)已依次合入主线，保持契约 9。桌面修复重复初始化、字体注册和重挂时的资源保留，Qt 守卫撤回自身退出订阅。主线已通过桌面 199 项、GCC 与 MSVC 各 511 项、三角色联装及隔离安装、升级和回退演练。

[前一版五小时复验](runtime-progress.md#修复后的五小时强化)的私有内存首末小时中位数差为 2.71 MiB，四窗仍严格递增，未过资源门槛。[最后一轮修复](runtime-progress.md#重挂分配栈与中断样本)的目标分配栈在短测中已无净增长，强化复跑在第 25 分钟中断。[2.2.8 复跑](runtime-soak-plan.md#隔离桌面复跑)按原门槛通过，强化时长单列。

[一键入口](runtime-soak.md#正式发行版的一键入口)按 `-Tag` 指定发行版。2.2.8 已通过预检和三轮演练，独立副本中的错误 DLL 被拒绝。[正式长稳](runtime-soak-plan.md#正式长稳)于 2026-12-23 完成首轮。1,501 份样本连续，150 份导出相符，资源未通过。[2.2.9 同源候选](runtime-soak-plan.md#229-第二轮强化)在两次强化中复现私有内存增长。[2.2.10](runtime-soak-plan.md#2210-实机记录) 已锁定公开制品，M3-07 A、B 冻结。M3-09 为 `hold`，待前置条件满足后双签。

| 阶段 | 交付和验收 |
| --- | --- |
| M0 · 3 项 | 锁定支持范围，完成[分组基线与性能采样](runtime-baseline.md#契约-9-复验证据)。[三个试点](runtime-consumer-review.md#契约-9-试点复验)已通过技术复验和[维护者复核](runtime-consumer-review.md#维护者复核结论) |
| M1 · 9 项 | 测试夹具、服务组合、计时与监听、声明入口、两仓迁移及外部示例。[正式 SDK 外部工程](runtime-consumer-review.md#正式-sdk-外部工程复验)已在 Windows 自动复验，待独立开发者复现 |
| M2 · 6 项 | 6 项必做任务的 12 条技术断言已验证。[3 项可选试验](plugin-runtime-1.0.md#part-9)的 6 条断言均在限定范围内通过，不计入必做进度 |
| M3 · 9 项 | [调度量](runtime-performance.md)与[资源保留](p1-memory.md#m3-04-资源曲线与逐例复核)已验证。[独立安装](runtime-installation.md)、[无模型四仓联装](runtime-integration.md)和[正式候选升级与回退](workbench-2.2.10-release.md)已通过。[同机计时](runtime-performance.md#契约-9-主线比较)通过。[模型与业务组合](ai9-2.2.8-results.md)已对账。尚待[预热 1 小时后连续计量 24 小时](runtime-soak.md)和最终签核。按[发布审查](runtime-release-review.md)追踪补测和签核 |

M0 至 M3 已依次合入 `main`。[SDK 交付提交](https://github.com/03PIE-Eve/Loom/commit/5c82914621eee2c7de39cc1e61a573aabe4a4fe72979e98877ac7ebdfca55d8e) 使用工作台契约 9，Native C ABI 仍为 1.0。[三角色源码联装](runtime-progress.md#sdk-10-联装输入)、[2.2.0 正式发行](workbench-2.2-release.md)、[2.2.1 修复版](workbench-2.2.1-release.md)、[2.2.2 开始页更新](workbench-2.2.2-release.md)、[2.2.4 概览与会话](workbench-2.2.4-release.md)、[2.2.5 资料工具热更新](workbench-2.2.5-release.md)、[2.2.6 下载超时修复](workbench-2.2.6-release.md)、[2.2.7 插件管理](workbench-2.2.7-release.md)、[2.2.8 热更新](workbench-2.2.8-release.md)、[2.2.9 长稳工具](workbench-2.2.9-release.md)、[2.2.10 工作台分段堆](workbench-2.2.10-release.md)和[2.2.11 安装重置与扩展交互](workbench-2.2.11-release.md)分别留证。[2.2.12 开发包](ai-session-0.14.2-release.md)单独发布。工作台 2.2.0 的长稳验证与 2.1.0 补验分别记录。

## P3 Swarm 科研基础设施

**独立开发。** 以 [Loom-Swarm](https://github.com/03PIE-Eve/Loom-Swarm) 的 PostgreSQL 首版为新基线，[首批复现](swarm-implementation.md#首批复现)、观测、调度、授权、恢复、对照实验和回放已完成。[工作台适配](swarm-implementation.md#loom-适配与对照实验)单独验收。目标是让集中式工作流、分布式成员和动态拓扑共用同一套实验基础设施。Swarm 核心独立于 Qt、Loom Host 和模型。以下为首版验收范围。早期研究设计中的 01–08 是 Swarm 内部分步，与平台 P0 分开编号。

| 研究侧工作 | 验收条件 |
| --- | --- |
| 01–03 运行、成员与消息 | 按现有计划新建首版。先用两个模拟成员完成 A → B → A。一次事务消费输入、提交私有状态和发出消息。成员重建后旧代结果失效，重启重试不重复生效 |
| 04 观测与工件 | 提供局部可见的状态快照、事件游标和工件引用。成员可看到不同投影，撤权后禁止读取受限正文，丢失通知后能补读 |
| 05 异步执行 | 支持时钟、队列、定时器、超时、取消和排空。一个成员暂停或退役时其他成员继续，迟到结果不能覆盖新代状态 |
| 06 动作与预算 | 先接模拟提供者，记录资源预留、授权、动作与回执。未批准时零执行，预算不足时不提交，效果或费用不明时保留待核实记录 |
| 07 恢复与故障 | 在状态提交、动作领取、外部调用和回执写入前后分别中断。区分可重试与待对账动作，禁止盲目重放外部写入 |
| 08 Loom 适配 | 通过可选适配器连接工作台、模型和业务服务。实验运行与会话分别持有自身状态，停用研究插件后普通功能继续可用 |
| 实验运行器与研究 SDK | 固定输入、版本、随机种子与预算，替换两套协作策略。记录决策输入、拓扑变更、观测范围、响应与回执，回放只消费已保存的结果 |

**自感知**由平台提供可核对的观测和局部状态。**自适应**由研究插件决定分工、拓扑或策略变更，运行时记录决策依据和实际变化。**自执行**通过授权、预算、任务和回执协调真实动作。模型、学习方法和评价指标由实验选择，切换算法无需改动 Core、历史库或桌面。

## 动态生成插件与后续边界

首版宿主只加载可信原生插件。可先研究由模型生成声明式任务配置，在已发布能力范围内组合步骤，经用户审阅后运行。保存模板不保存本次授权。引入新算法或可执行代码时，走人工审核的插件发布流程，或另行建设隔离执行器。进程隔离、任意生成代码执行和整组在线换版不纳入当前发布承诺。

## 从新环境继续

1. 阅读[开发规范](../AGENTS.md)和[贡献指南](../CONTRIBUTING.md)，核对目标仓最新主线、已合并 PR、正式制品与仍待验收项。以实际发布和验收记录更新本页的阶段状态。
2. 先查 [Swarm 专项](swarm-implementation.md)与[独立仓库](https://github.com/03PIE-Eve/Loom-Swarm)，区分已发布的研究核心与仅本地验收的 Loom-Swarm-Adapter。其余 [7 项冻结](#后续专项)，恢复长稳时按[原步骤](runtime-soak-plan.md#2210-实机记录)重新锁定输入，避免其他实验干扰正式计量。
3. 具体任务与证据在各专项维护。跨仓变更先说明职责、备选方案和要删除的旧路径，再按仓提交，分开核对生产代码、测试、构建和文档体量。审核通过并确认合入主线后清理对应分支。
