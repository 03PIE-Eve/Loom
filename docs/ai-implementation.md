# P2 · Loom AI 插件实施记录

**2026-12-17 · 已完成 P2-0 至 P2-5，工作项 00–17 共 18/18。** [Loom 2.1.0](https://github.com/03PIE-Eve/Loom/releases/tag/v2.1.0) 的三个默认角色不变。八个 AI 插件已按工作台契约 8 分仓发布，另有一个可选能力桥。AI Contracts 只用于开发。

[项目总计划](roadmap.md) · [插件职责](ai-architecture.md) · [能力桥与回执](ai-platform-bridge.md) · [组合验收方法](ai-acceptance.md) · [发行和实测证据](ai-p2-acceptance.md)

## 接续入口

1. Loom 2.2.0 见[契约 9 版本与验收范围](ai-2.2-release.md)。复现 2.1.0 时按[配套安装](ai-plugin-installation.md#在工作台-210-安装)选择下表的 B 批版本。短问答只需 LLM、UI 和 Session。安装 Agent 会同时列出 Harness。需要调用普通业务能力时，再装桥、对应 P1 服务和业务插件。
2. 复现时先读 [AGENTS.md](../AGENTS.md) 和[贡献指南](../CONTRIBUTING.md)，再按[验收记录](ai-p2-acceptance.md)固定提交、SDK、包摘要和模型环境。A 批用于独立交付与跨批升级对照。旧的 [1.1.0](ai-1.1.0.md) 归档仅供历史复现。
3. 后续变更仍按仓提交、测试、审查和发布。工作台长稳与 Materials 热换版单列在[独立验证](#独立验证)，后续研究见 [P3](roadmap.md#p3-swarm-科研基础设施)。

## 两次独立交付

| 批次 | 已验证的交付 | 验收范围 |
| --- | --- | --- |
| P2-0 | SDK 2.1.0、PluginRuntime 0.5.0、契约 8 和安装测试宿主 | 安装式消费者和错误版本拒绝 |
| P2-1 | Materials 动态绑定与最小三包 | 工具换代、真实短问答、停止与重挂 |
| P2-2 | A 批 AI Contracts 3.0.0 和八个独立插件 | A01–A06，普通应用和 AI 套件可各自运行 |
| P2-3 | B 批 AI Contracts 3.1.0 和独立桥 | B01，文档统计与结果分享分次批准 |
| P2-4 | 同一文档导出端点、操作回执与故障恢复 | B02–B06，提交后停止不覆盖结果 |
| P2-5 | 重新安装契约，重建全部消费者，按依赖顺序发版 | A01–B06、本地升级与 GitHub 正式制品安装 |

## A 线版本与工作项

两批都使用 [Workbench SDK 2.1.0](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.1.0)。B 批重建后仍能脱离 P1 独立运行。安装新环境时按同一列选包。每个版本链接均指向对应仓的正式发布页。

| 仓库 | A 批独立版 | B 批推荐版 | 边界 |
| --- | --- | --- | --- |
| [AI Contracts](https://github.com/03PIE-Eve/Loom-AI-Contracts) | [3.0.0](https://github.com/03PIE-Eve/Loom-AI-Contracts/releases/tag/v3.0.0) | [3.1.0](https://github.com/03PIE-Eve/Loom-AI-Contracts/releases/tag/v3.1.0) | 开发依赖，单独安装，无运行时实例 |
| [Materials](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials) | [0.3.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.3.0) | [0.4.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.4.0) | 不可变快照与一次授权 |
| [LLM](https://github.com/03PIE-Eve/Loom-AI-LLM) | [1.4.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v1.4.0) | [1.5.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v1.5.0) | 本机模型、计量、流式推理及取消 |
| [Session](https://github.com/03PIE-Eve/Loom-AI-Session) | [0.12.0](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.12.0) | [0.13.0](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.13.0) | 历史、上下文、工具冻结与唯一结算 |
| [UI](https://github.com/03PIE-Eve/Loom-AI-UI) | [0.12.0](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.12.0) | [0.13.0](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.13.0) | 开始页会话、进度和结果视图 |
| [Compaction](https://github.com/03PIE-Eve/Loom-AI-Compaction) | [0.4.0](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.4.0) | [0.5.0](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.5.0) | 可取消选择，仅生成候选摘要 |
| [Harness](https://github.com/03PIE-Eve/Loom-AI-Harness) | [0.16.0](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.16.0) | [0.17.0](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.17.0) | 动作授权、去重、派发、回执与恢复 |
| [Agent](https://github.com/03PIE-Eve/Loom-AI-Agent) | [0.24.0](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.24.0) | [0.25.0](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.25.0) | Wuwe 编排、真实调用编号与停点 |
| [Files](https://github.com/03PIE-Eve/Loom-AI-Tool-Files) | [0.8.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.8.0) | [0.9.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.9.0) | 目录、预览、查找与只读授权 |
| [Capability Bridge](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge) | — | [0.1.0](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/releases/tag/v0.1.0) | 可选，通过公开接口连接 P1 与 AI |

### P2-0 构建基线

- [x] **00**　[契约 8 决策](https://github.com/03PIE-Eve/Loom-AI-Contracts/blob/v3.0.0/docs/workbench8.md)记录了接口归属和删除项。在最新主线复核候选差异，移除旧依赖，不保留旧 ABI 转发。
- [x] **01**　先安装 AI Contracts，再从空构建目录逐仓构建。核对 SDK、模块、清单、仓库身份和范围。旧契约、缺失声明和错误版本均被拒绝。
- [x] **02**　[安装宿主](ai-acceptance.md#安装测试基线)按同批 SDK 声明取得运行版本和契约。测试宿主使用同提交装载库与 `HostWorkspace::originLookup()`。Files 面板归 Files 仓，开始页集成测试统一在 LLM 仓运行。

### P2-1 真实装载

- [x] **03**　Materials 从安装包挂载，等待动态子服务实际发布后再用。摘要错误、取消和旧代请求均被拒绝。Harness 授权重建后只读一次。
- [x] **04**　只装 LLM、UI、Session，审阅时取消 Compaction。真实短问答、在途停止、桌面离开后继续、历史写锁和冷重开通过。另验已安装再停用压缩的情况。

### P2-2 八插件与首次发布

- [x] **05**　验证摘要预览作废、取消保留原文、停用压缩后的短问答和超预算提示。
- [x] **06**　无文件或资料工具的六包组合完成纯分析。扩展组合覆盖审批、派发、回执、停止、计划与定时动作，重开不重播。
- [x] **07**　`LOOM_AI_TEST_FILE_PANEL` 接替旧入口。用独立编译的契约 8 包核对升级、撤下、恢复、损坏副本和跨进程重开。
- [x] **08**　无桥组合通过 A01–A06，独立发布 3.0.0 契约与八个插件。在线审阅和本地归档的身份、版本、摘要均匹配。

## B 线工作项

只新增 [Loom-AI-Capability-Bridge](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge)。原八插件仅消费 AI 契约。普通文档和平台服务不链接模型协议。工作台 Core、公开 P1 接口和默认安装内容均保持不变。

### P2-3 只读能力

- [x] **09**　[AI Contracts 3.1.0](https://github.com/03PIE-Eve/Loom-AI-Contracts/blob/v3.1.0/docs/platform-tools.md)新增两个可选端口。测试替身证明撤销后旧绑定失效。八仓同步精确依赖和配套范围，并重跑无桥组合。
- [x] **10**　能力桥从两套已安装的公开接口构建，按真实工作区根身份调用 P1，独立生成原生包。
- [x] **11**　Harness 单独登记平台动作，在原日志目录持久化运行、调用、代次和回执。材料、检索、清理与调度保持原有授权和回归。
- [x] **12**　Session 冻结工具并验证续写。Agent 按可用性提供平台预设，UI 显示进度，LLM 复用模型网关。计量、推理与工具派发使用同一组描述。
- [x] **13**　只读 `document.stats` 无附件完成 B01。新仓承接桥验证后，[平台 PR #4](https://github.com/03PIE-Eve/Loom-Platform/pull/4)移除了旧目标、编译选项和私有适配。

### P2-4 受管执行

- [x] **14**　菜单、脚本和 Agent 分别经审批调用同一 [document.export](https://github.com/03PIE-Eve/Loom-Platform/blob/a154c67f475339f32eedc9227fafd196c71c4780/tests/native/export.cpp)。核对进度、取消时机和实际文件。
- [x] **15**　覆盖审批期间退役、换代后重新审阅、并发运行错配、外部提交前后中断和回执写失败。未知效果不会自动重试。
- [x] **16**　逐项撤下和重挂观测、存储、任务、权限和桥。普通文档实例、未保存草稿和直接问答保持可用。

### P2-5 组合发布

- [x] **17**　从正式 SDK 及独立契约安装树重建同批消费者，复验 A01–B06、本地与在线安装。依赖先于入口、桥最后发行。[逐仓清单](ai-p2-acceptance.md)关联 PR、提交、制品和验收证据，各 PR 分列生产、测试、构建和文档增删。

## 独立验证

- **L1 · 工作台长稳。** [2.1.0 连续运行 24 小时](mk-implementation.md#210-发布后补验)仍待单独留证。短时重挂和多进程测试不能替代连续运行。
- **H1 · Materials 换版。** 契约 8 这批原生包均声明 `restartOnly`、`stateTransfer=false`。Materials 已验证相同镜像下的停用、重挂与授权失效。按当时的子树方案，跨镜像在线替换需要实际根所有者通过 `IReplacementOwner` 验证候选和恢复子树，覆盖 A → B、C 激活失败恢复 B、忙时停止和超时。缺少恢复计划时要在[预检](../src/replacement/preflight.cpp)拒绝。

契约 9 的 [Materials 0.6.0](materials-hot-update.md#正式版验收) 改由根实例直接发布服务。Loom 2.2.5 的同进程换版、旧引用失效、激活失败恢复与重开已通过 Windows 验收。原动态子树的迁移方案仍属[独立试验](runtime-experiments.md#m2-09-动态子树)。

[拆分记录](ai-plugin-split.md)与[旧版实测](ai-1.1.0.md)保留用于回归选例。[后续扩展](ai05-extension-backlog.md)单独立项。
