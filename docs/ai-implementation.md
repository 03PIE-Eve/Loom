# P2 · Loom AI 插件重构与适配计划

**2026-12-17 · 待实施，下一步为 P2-0。** [Loom 2.1.0](https://github.com/03PIE-Eve/Loom/releases/tag/v2.1.0) 与 P1 五项服务已独立发布。八个 AI 插件完成工作台契约 8 整套产品验收的数量为 **0/8**。现有 [1.1.0 正式包](ai-1.1.0.md)使用契约 7，只供历史复现。

[项目总计划（P0–P3）](roadmap.md) · [八个插件的现有职责](ai-architecture.md) · [拟议的能力桥与执行协议](ai-platform-bridge.md) · [模型环境和十二组验收](ai-acceptance.md) · [配套安装](ai-plugin-installation.md)

## 接续入口

1. 先读 [Loom 开发规范](../AGENTS.md)和[贡献指南](../CONTRIBUTING.md)。以下为开发计划，未勾选项目均待验证。开始前复核各仓 `main`、在审 PR、正式版本和最近一次通过的验收记录。
2. 将 Loom、AI Contracts 和下表八仓放在同级目录。已有的 `03pie/contract8-candidate` 是本地候选，未推送到九个 AI 仓。新机器可直接从各仓最新 `main` 按 00–02 准备，不要求能检出本地分支。
3. 若已有候选差异，先对照当前主线再复用。Contracts、Agent、Harness、Session、Tool-Files、Tool-Materials 的文档已更新。除 Session 外，另五仓的 README 在试合并时有冲突。保留最新说明，逐项核对版本、命令与验证范围。
4. 先完成无需真实模型的 P2-0。P2-1 的目标是在全新工作区只装 LLM、Session、UI，验证流式问答、桌面重挂与历史只结算一次。模型在另一台电脑时，先看[模型测试环境](ai-acceptance.md#模型测试环境)。

## 两次独立交付

| 批次 | 交付内容 | 预计人日 | 通过条件 |
| --- | --- | --- | --- |
| P2-0 | 冻结构建基线，修正安装测试宿主 | 3–4 | 独立消费者通过，错误 SDK 和旧原生包被拒绝 |
| P2-1 | Materials 启停与最小三包 | 4–6 | 工具旧引用失效，真实短问答无需 P1 或压缩 |
| P2-2 | 八插件联装、降级、恢复与卸载 | 6–9 | A01–A06 通过，可发布独立 AI 套件 |
| P2-3 | 新增可选能力桥，先接只读业务 | 5–8 | 无附件也能调用普通文档能力，拒绝时零执行 |
| P2-4 | 受管任务、审批、回执与中断恢复 | 5–8 | 进度与真实结果一致，效果不明时不重放 |
| P2-5 | 跨仓复验与桥接插件发行 | 4–6 | A、B 两组均通过，撤桥后文档和直接问答仍可用 |

按一名熟悉代码、有 Windows 构建与推理环境的开发者估算，共 27–41 人日。首批 Windows 实测后校准。A 线可先发，B 线不改变工作台默认安装内容。审批等待、长稳补验和换版试点另计。

## A 线版本与工作项

使用 [Workbench SDK 2.1.0](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.1.0)、PluginRuntime 0.5.0、Workbench Contract 8。AI Contracts 只交付构建接口。下表目标版本取自本地候选，正式版列记录核对日的 GitHub Release。

| 仓库 | 正式版 | A 线目标 | 本批重点 |
| --- | --- | --- | --- |
| [AI Contracts](https://github.com/03PIE-Eve/Loom-AI-Contracts) | 2.10.0 | 3.0.0 | 保留业务端口布局，验证安装导出和多实例隔离 |
| [Materials](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials) | 0.2.0 | 0.3.0 | 动态子实例、授权快照和绑定代次 |
| [LLM](https://github.com/03PIE-Eve/Loom-AI-LLM) | 1.3.0 | 1.4.0 | 计量、流式取消、释放连接，重绑不重发 |
| [Session](https://github.com/03PIE-Eve/Loom-AI-Session) | 0.11.1 | 0.12.0 | 历史库单写、任务唯一结算与冷启动恢复 |
| [UI](https://github.com/03PIE-Eve/Loom-AI-UI) | 0.11.1 | 0.12.0 | 视图重挂只恢复显示与订阅 |
| [Compaction](https://github.com/03PIE-Eve/Loom-AI-Compaction) | 0.3.0 | 0.4.0 | 生成候选摘要，提交与原文归 Session |
| [Harness](https://github.com/03PIE-Eve/Loom-AI-Harness) | 0.15.0 | 0.16.0 | 动作授权、预算、日志、调度写锁和防重 |
| [Agent](https://github.com/03PIE-Eve/Loom-AI-Agent) | 0.23.0 | 0.24.0 | Wuwe 回合、团队与工作流的安全停点 |
| [Files](https://github.com/03PIE-Eve/Loom-AI-Tool-Files) | 0.7.0 | 0.8.0 | 释放句柄与线程，分开核对浏览、读取和发送 |

### P2-0 构建基线

- [ ] **00**　在 AI Contracts 开发记录中明确契约归属、备选方案和删除项。以新主线为准合入仍适用的候选改动。只维护首版接口，不增加旧版转发或双轨读写。
- [ ] **01**　先独立安装 AI Contracts，再逐仓构建。统一精确依赖、模块身份、清单、配套来源与范围。验证旧契约、缺失声明、错误版本的拒绝路径。不能重新封装旧 DLL 充当新包。
- [ ] **02**　修复 [LLM 和 Files 的安装测试](ai-acceptance.md#安装测试基线)。统一宿主版本，明确同提交私有模块库只供测试宿主使用，准备工作区来源与真实运行目录。

### P2-1 真实装载

- [ ] **03**　先用 Materials 的 `.pluginpkg` 验证安装、停用、重挂。等 `activateMaterials` 的子服务实际发布后才读取。错误摘要和取消均拒读，旧代引用失效。接入 Harness 后复测旧授权失效和重新授权只读一次。
- [ ] **04**　验证 A02。审阅配套时取消 Compaction，区分从未安装与安装后停用。覆盖在途取消、桌面离开后继续、历史写锁交接及进程重开。

### P2-2 八插件与首次发布

- [ ] **05**　加入 Compaction，验证摘要作废、取消保留原文、停用后短问答与超预算提示。
- [ ] **06**　加入 Harness 和 Agent，先测无文件和资料的纯分析，再测审批前、派发后、回执写入后的停止与恢复。核对计划与定时动作没有重复执行。
- [ ] **07**　Files 面板改用 `LOOM_AI_TEST_FILE_PANEL`。使用两套契约 8 测试包覆盖升级、撤销、重开与故障回退，逐项接替旧夹具断言后删除过期依赖。
- [ ] **08**　完整八包在无 P1 的工作区验证 A01–A06。先发 AI Contracts，UI、Session 和可选的 Compaction 先于 LLM，Harness 先于 Agent。Materials 和 Files 可单独发布。组合通过后更新推荐清单。

## B 线工作项

只新增一个可选原生包 `Loom-AI-Capability-Bridge`。原八插件仍通过 AI 契约协作。按[桥接方案](ai-platform-bridge.md)隔离通用业务与模型协议，首次接入无需扩张 Core 或更改 P1 公共接口。

### P2-3 只读能力

- [ ] **09**　先用测试提供者验证两个可选端口及撤销。建议使用 AI Contracts 3.1.0，同步所有第一方消费者、检查脚本和安装范围。重新验证无桥组合。
- [ ] **10**　将 P1 工具桥原型的可复用部分迁入独立桥仓。使用公开契约与真实安装身份，生成单独的 `.pluginpkg`。
- [ ] **11**　Harness 分离材料校验与平台路由，用既有动作日志登记运行、调用代次和回执。保留原资料、检索、清理及调度测试。
- [ ] **12**　Session 冻结本轮工具，Agent 增加按需出现的平台预设，UI 显示状态，LLM 复用模型网关。检验工具计量、派发和续写使用同一快照。
- [ ] **13**　以拟新增的只读夹具 `document.stats` 通过 B01。新仓承接原桥测试后，清理平台仓旧桥目标、构建选项与重复说明。

### P2-4 受管执行

- [ ] **14**　复用 [document.export](https://github.com/03PIE-Eve/Loom-Platform/blob/v0.1.0/tests/native/export.cpp)，让桌面、脚本与 AI 分别发起同一能力，比较审批、进度、取消与实际文件。
- [ ] **15**　对审批期间退役、同名能力重发、并发运行、外部提交后进程中断和回执写失败注入故障，核对 B03–B05。
- [ ] **16**　分别撤下观测、存储、任务、权限与桥，验证 B06。不得中断无关文档实例或丢失草稿。

### P2-5 组合发布

- [ ] **17**　从安装前缀重建同批消费者，重跑 A01–B06，覆盖本地和在线安装。按[配套规则](ai-plugin-installation.md)先发依赖，再发入口，最后发桥。每仓 PR 分列生产、测试、构建和文档增删，关联制品与验收记录。审核通过并合入主线后清理相应分支。

## 独立验证

- **L1 · 工作台长稳。** [2.1.0 连续运行 24 小时](mk-implementation.md#210-发布后补验)单独留证，可与 P2 开发并行。发现持续增长、重复执行或数据丢失时暂停相关发布。
- **H1 · Materials 换版。** 首批八包统一 `restartOnly`、`stateTransfer=false`。先证明同镜像重建，再由实际根所有者用 `IReplacementOwner` 证明候选与恢复子树均可重建。验证 A → B、C 激活失败恢复 B、忙时取消与超时。缺少恢复计划须在[预检](../src/replacement/preflight.cpp)时拒绝。LLM、Agent 保持配套声明，按重启后实际版本验收。

[拆分记录](ai-plugin-split.md)与[旧版实测](ai-1.1.0.md)用于回归选例。[后续扩展](ai05-extension-backlog.md)单独立项。
