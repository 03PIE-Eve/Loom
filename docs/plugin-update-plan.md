# HOT · 可选插件逐仓换版专项

[专项顺序](roadmap.md#后续专项) · [生效规则](plugin-management.md#哪些插件可以热更新) · [接入条件](sdk-consumer.md#空闲换版的接入条件) · [连接与所有权](adr/0016-idle-service-links.md)

**2.2.10 复验完成 14/14。** 14 个可选原生包中，4 个通过[四包回归](#2210-四包回归)，4 个只能用原 DLL 重建实例，6 个换掉已加载的 DLL 后要重开工作台。桌面、扩展管理器、日志三个预装角色和语言资源沿用[重启判定表](plugin-management.md#重启判定表)，不计入分母。

## 已支持的四包

当前已验证的版本和生效条件如下。每次后续发行仍按[每包复验与退出](#每包复验与退出)逐仓判断。

从已加载的 Materials 0.5.0、Tool Files 0.10.0、Compaction 0.6.0 或 Observability 0.2.0 首次升级时，按管理器提示退出并重开。下列起点已支持空闲换版。

- [x] **HOT-01　Materials 0.6.0 → 0.6.1。** 直接读取和 Harness 联装均通过。未完成读取先结束，旧票据、迟到审批与重放均被拒绝，取新说明和授权后可再次读取。
- [x] **HOT-02　Tool Files 0.10.1 → 0.10.2。** 直接、完整联装和等待授权三组均通过。六个端口一起切换，旧面板销毁，旧工具引用失效。Session 拒绝过期摘要，重新授权后本轮内容只交付一次。
- [x] **HOT-03　Compaction 0.6.1 → 0.6.2。** 直接与 Session 联装均通过。网关等待、计量、取消和迟到应答符合预期。换版和恢复后旧预览失效，重新生成摘要，冷开后原始问答与摘要一致。
- [x] **HOT-04　Observability 0.2.1 → 0.2.2。** 从本地包导入，独立和联装均通过。联装时生成 513 条阶段记录，换版及两类恢复后逐项保留最近 512 条的顺序和内容，冷开后历史清空。

### 2.2.10 四包回归

2026-12-26，在 Windows x64 使用[公开安装器](workbench-2.2.10-release.md#正式附件)解出的运行库与三个预装角色。沿用[上一批四包及故障样本](#229-两代正式包复验)。单包与联装探针从[本次发行提交](https://github.com/03PIE-Eve/Loom/commit/d3bc0758848efe561b7b940d1b16e1e3208f1c1df780207a9d7db99067fe4b4e)和各仓测试代码构建，逐个核对嵌入的[分段堆清单](adr/0017-workbench-heap.md)。Qt 离屏运行，使用独立档案和进程内模型替身。

- **单包。** 九种配置各三轮，每轮依次迁移、运行中换版、冷开回读，81 个进程全部通过。复核 27 次激活失败恢复和 6 次导入失败恢复。Materials 单包另覆盖批准读取、换版撤销与迟到决定。
- **联装。** 四个目标与 Session、Harness、UI、Storage、Task、Permission、Capability 同时启用。24 种顺序各用独立档案，72 个进程全部通过。96 次换版、96 次激活失败恢复、24 次导入失败恢复。换版时保持另十个根实例与代次，冷开后复核全部 11 个。另核对会话原文与摘要、文件同意范围、过期工具代次及追踪记录。
- **先导复跑。** 初次组合材料场景时，单包测试替身与正式 Session 重复提供材料来源，探针等待替身激活超时。联装改用 Session，保留真实 Harness 和直接消费者，验证无效运行不得读取资料、旧代请求被拒绝。两种相反顺序通过后再跑全排列。先导结果单列。离线复核另外拒绝 7 种重算日志摘要后的错误记录。

| 证据 | SHA-256 |
| --- | --- |
| 本机单包记录 `Loom-2.2.10-HOT-01-04.zip` | `0a53d4aac0f6e6b78e07e63ec46243758c72ac3b13a5f94adc464949fc3b7742` |
| 联装探针源码 `probe.cpp` | `46e95c82adfd6a9d7c02795b8d320062ae2ed0132bd2026de1e930ecb16d2184` |
| 联装记录 `summary.json` | `5a4a0b7f7d23803a768fff88da34a9bd0669b0a40a6a0b592d3494729b5cbe16` |
| 本机联装记录 `Loom-2.2.10-HOT-joint.zip` | `fc84e28027f7a3aced50627636c5bd38f430e68cd16cb6e30ef79a1d6fa8c3bf` |

### 2.2.9 两代正式包复验

2026-12-26，在 Windows x64、Qt 5.15.2、MSVC 19.44、工作台契约 9 下复验。各插件由 03pie 提交，03PIE-Eve 账号对指定提交做自动化技术复核，合并后由 03pie 从主线构建并发布。[工作台 #171](https://github.com/03PIE-Eve/Loom/pull/171) 让探针直接加载待发文件。发布后从未登录的公开下载入口取回 12 个新版附件和四个上一版插件包，逐个核对来源、字节数、包和 DLL 的 SHA-256。下表只统计发布后单包复验。

| 插件 | 正式版本 | 变更与制包作业 | 新包字节 | 新包 SHA-256 | 通过进程 |
| --- | --- | --- | ---: | --- | ---: |
| Materials | [0.6.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.6.0) → [0.6.1](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.6.1) | [#10](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/pull/10) · [主线 151725f0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/actions/runs/51901041983) | 24,478 | `ada53da1ae4cccab07b7639fed977f77c0a724572048cf85b55a5cc63a322e07` | 18/18 |
| Tool Files | [0.10.1](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.10.1) → [0.10.2](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.10.2) | [#9](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/pull/9) · [主线 d18c5935](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/actions/runs/51901060021) | 978,280 | `8dd84a3c2642746a4c073d53e05ed5a6c0919e1b8f1571e27fe399e61b0c673f` | 27/27 |
| Compaction | [0.6.1](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.6.1) → [0.6.2](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.6.2) | [#7](https://github.com/03PIE-Eve/Loom-AI-Compaction/pull/7) · [主线 10e3e2ca](https://github.com/03PIE-Eve/Loom-AI-Compaction/actions/runs/51901077742) | 51,695 | `34cee2f5900b40a567c050b8e205379e25efabd929bdb14064f4dc4604c3771f` | 18/18 |
| Observability | [0.2.1](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.1) → [0.2.2](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.2) | [#9](https://github.com/03PIE-Eve/Loom-Platform/pull/9) · [主线 e4bd432a](https://github.com/03PIE-Eve/Loom-Platform/actions/runs/51901547515) | 29,016 | `7d7a6d1955bcb0040e1bac4e253c27c22a4f8f3b3c95186bc93c936ffdfbc124` | 18/18 |

| 插件 | 上一正式包 SHA-256 | 新包实际加载 DLL 的 SHA-256 |
| --- | --- | --- |
| Materials | `b41b9ac03fadd9cb77ff1de7a1c1e4c53d54641358144a738ce4093d4ac65053` | `e3440e305a8ca1d988a03c5781418cc091c119150335a4b6d00a1c18cd56f000` |
| Tool Files | `0c92d8011bf61575c39b4857adc23ea10c02cf988aac1a621cac67ce546917e0` | `e8fdcddd007aaeb85a2ec9ef522457d89ff7baaa9a1d1b723390b82f488d08ab` |
| Compaction | `0e00043a91a988291c725dd205ffbda4fdfe1e92cbddc7c0f578a2abc8c4a8ca` | `3a3a38c0115baa73e89a4b3c96bda1e2469ce8da8b144bec2b86a22896e9287f` |
| Observability | `cae37df5a24159cc2d763c78a871ecafb5207f67f2e98f8471cd3cd019222446` | `1f8b688cde551e6d4a1081eb94c888b0701256795e8d577e82354ebeb1672f2e` |

三项 AI 发行均为不可变版本。Platform 仍可修改。先核对 [0.2.2 的 SHA256SUMS](https://github.com/03PIE-Eve/Loom-Platform/releases/download/v0.2.2/SHA256SUMS)，其摘要为 `5070b2411bb771e5959c29ec8e2f76d6c5fadad4ab2aabb64a212673cbfc3fd9`。另四个文件来自 0.2.0，和 0.2.1 的副本逐字节一致。

| 原件 | SHA-256 |
| --- | --- |
| `loom_platform_permission.pluginpkg` | `146145d18fbd459ea6980da9f8ed665229ab471d730fa66d684a22936f87d184` |
| `loom_platform_capability.pluginpkg` | `25b4bc9c3f1dffda139e15b4cbc3d5d9b1acb6181e83a18ae6ba84c9db74ea4d` |
| `loom_platform_task.pluginpkg` | `33a2e81b537bdfe39b3732659c6669e80359726d1a19b6a69db7d8398d9428fe` |
| `loom_platform_storage.pluginpkg` | `71df0c7bc9c78339655a43e822259b09a34b8dd0ad21acd8927b9a2e838d89fa` |

**单包复验。** 使用 [SDK 2.2.9](workbench-2.2.9-release.md#正式附件) 内的 Core、Qt、UI 运行库，配合正式发布的三个预装角色。四个插件均使用 SDK 2.2.0 构建。每份独立档案先运行不支持空闲换版的早期包，安装上一正式版后确认按提示重开。再在同一进程内从上一正式版换到本次发布版，最后冷开回读。共九种配置，各三轮，共 27 份档案、81 个进程。各轮均核对等待、取消、重新审阅和旧引用失效。27 次激活失败和 6 次状态导入失败后均恢复新发布的可用 DLL，并使用新实例。故障包仅用于隔离演练。

**同一工作区。** 基于[上次的联合探针](https://github.com/03PIE-Eve/Loom/actions/runs/50714002819)和本次四仓测试，使用 [2.2.9 发行源码](https://github.com/03PIE-Eve/Loom/commit/17b8f71cbc2bcefa56b8896d6c3ffeb5dfbc8a56d72ab03d7b49f9571d6d28f8) 构建本机联合测试。四个目标和 Session 0.14.0、Harness 0.18.0、UI 0.14.4、其余四项平台服务共 11 个插件。每种顺序使用独立档案。24 种顺序、72 个进程全部通过，96 次换版、96 次激活失败恢复、24 次导入失败恢复。每次换版确认另外十个插件的根实例和代次不变，冷开后重查全部插件。模型请求由确定性的进程内网关应答。

**发布前联装。** 在独立测试目录把测试工程的工作台输入锁定到 2.2.9，使用 14 个可选插件和三个预装角色。AI 启动、资料、文件绑定和恢复等通过 11/11，能力桥审批、取消、导出和中断恢复等通过 15/15。未修改上游版本约束，未调用真实模型。四个候选包与随后下载的正式包逐字节相同。这 26 项另计。

**首轮与复跑。** 初次联合预检发现本机构建和正式 SDK 的运行库摘要不同，改用核对过的 SDK 原件。首次联跑中，Materials 故障夹具返回 `materials fixture activation rejected`，旧探针只匹配通用错误文本。只为该夹具精确匹配原始消息，仍检查错误码、实例和回退结果。发布前使用候选附件、发布后重新下载正式附件，分别跑完全部顺序。更早的隔离预检单列在下一节。

**复核入口。** 各仓主线作业保留输入清单、三轮日志和构建信息。按[共用验收入口](idle-service-updates.md#共用验收入口)取对应提交与上表发行附件，禁止用本地重编件替换正式包。下表列出本机复核索引和清单的 SHA-256。原始日志和档案保留在测试环境。此项独立于 REV-02、长稳和跨屏验收。

| 本机复核索引 | SHA-256 |
| --- | --- |
| 单包 81 进程 `hot-published.json` | `1f6b7d8768f29e16f54764ef8aa43bcfbc3f8fe09b040bffb0604adea8150b30` |
| 同工作区 72 进程 `hot-mixed-published.json` | `f090711a68339d06200e90b99f981c5263dc47769a4f6c65c201204ae0afc7be` |
| 联合输入清单 `SHA256SUMS` | `00e5c53a8ce6933ef6aea3307c6f5a20703fae71d3a7a8619f4fc1e3552e8580` |
| 发行与主线记录 `hot-releases.json` | `d47f842bbed47cf39bb1fae2c751d5cfb75fccd76c2d5df7a10b9b609d52e1eb` |
| 发布前 AI 联装 `ai-candidate.xml` | `89e6d1fb90899d67fa7477844041fa71f637e5f95c4f613bb8b3c171fb714fe4` |
| 发布前能力桥联装 `installed.xml` | `8ce4a4cb25055f6164f5508ee1dd26a351f7911a4b5ccee0313a8f7a18ed45a5` |

### 2.2.9 隔离换版复验

2026-12-26 发布前的隔离预检。下表列出当时的正式版和本地试件，按摘要与后续同号正式包区分。用工作台主线 `9511dcd` 本机构建的 2.2.9、契约 9 和正式桌面 2.2.9、管理器 2.2.2、日志 2.2.0 组装隔离目录。重新下载并核对正式包与同伴包，Observability 的摘要与上次相同。用服务 SDK 2.2.0、MSVC 19.44、Qt 5.15.2 构建正常后继包与激活故障包。两种后继包只用于本机测试。

| 对象 | 旧版 → 预检时正式版 | 正常后继 / 故障样本 | 每种配置三轮 | 通过进程 |
| --- | --- | --- | --- | ---: |
| Materials | 0.5.0 → 0.6.0 | 0.6.1 / 0.6.2 | 直接、Harness | 18/18 |
| Tool Files | 0.10.0 → 0.10.1 | 0.10.2 / 0.10.3 | 直接、联装 UI 0.14.3、等待授权 | 27/27 |
| Compaction | 0.6.0 → 0.6.1 | 0.6.2 / 0.6.3 | 直接、Session | 18/18 |
| Observability | 0.2.0 → 0.2.1 | 0.2.2 / 0.2.3 | 直接、带权限和能力目录及任务 | 18/18 |
| Tool Files 增量 | 0.10.0 → 0.10.1 | 0.10.2 / 0.10.3 | 联装时改用 UI 0.14.4 | 9/9 |

每份档案依次经过迁移、运行中换版、重开三个进程。30 份档案均核对旧版迁移提示、取消等待后原服务可用、同进程换版、故障回退及重开后的实际 DLL 摘要。复核 30 次激活失败后，恢复实例均已更新，加载的仍是上一可用版本。角色锁 `release-lock.json` 的 SHA-256 是 `98896a30d272bfc375a72af9195f4e6b3ab385fe7948973ab57d1b0c8d766f87`，90 步回执 `results.jsonl` 的 SHA-256 是 `4d465b1a52619fcd1b6f82aca540916e8d8c1a220bdc6f8cc5bc0334da918c64`。

这 90 个进程仅用于发布前的隔离预检，未重复计入[正式包结果](#229-两代正式包复验)。

## 其余十包逐个决策

四项平台服务采用同一 DLL 重建，六项 AI 包在运行中更换镜像后须重启。以下十个勾选表示完成接入评估和现行策略验证。跨版本空闲换版的支持数仍为 4。

### Platform 0.2.0 四项服务 · 当前为 `recreate`

- [x] **HOT-05　Storage。** 验证持有事务时等待，提交或回滚后关闭连接。用两个命名空间读回数据，失败恢复无部分写入、无串读。
- [x] **HOT-06　Task。** 核对排队、执行、取消及完成回执。任务未结束时阻止切换，释放回调后验证迟到进度无效、终态唯一。
- [x] **HOT-07　Permission。** 分别验证待审、已批准与已撤回。旧决定、一次性授权和过期请求一律不能跨代生效，按当前主体重新申请。
- [x] **HOT-08　Capability。** 先盘点发布者、消费者和在途调用。重建目录后逐项核对身份、作用域与新引用。重发同名能力后拒绝旧调用，文档原生导出仍可用。

### AI 六包 · 当前为 `restartOnly`

- [x] **HOT-09　UI。** 清点视图、弹窗、焦点、定时器和 Qt 队列。重建前释放控件，恢复草稿后只出现一个入口，旧点击和旧信号不得触发提交。
- [x] **HOT-10　Capability Bridge。** 先结束业务调用并核对分享回执。撤回期间旧审批、旧计划和迟到结果无效，恢复后重新发现能力，直接问答可独立使用。
- [x] **HOT-11　Harness。** 核对工具借用、授权、检查点与未决回执。动作效果未明时保留待核实记录，恢复后不自动重派外部写入。
- [x] **HOT-12　Session。** 核对唯一写入者、存储事务、草稿、分支和摘要引用。结束写入后重新打开同一资料，核对最后一轮只落盘一次、旧订阅不再回调。
- [x] **HOT-13　LLM。** 验证模型枚举、流式响应及其取消和重开。审阅 UI、Session、Compaction 配套范围，拒绝过期预览，确认迟到分片不影响新会话。
- [x] **HOT-14　Agent。** 验证运行、定时动作和 Harness 配套在重开后的恢复，禁止双重调度和重复派发。核对 Harness 缺失、版本越界及审批变化。

LLM 和 Agent 声明了[安装配套](ai-plugin-installation.md#配套选择)，当前规则排除单包空闲换版。两项先验收阻止和重启路径。不得删除配套、弱化宿主校验或把整组安装当成整组在线替换。若需新机制，先单列通用契约的备选方案、影响范围及失败恢复方式。

## 每包复验与退出

| 阶段 | 操作及判据 |
| --- | --- |
| 记录基线 | 维护仓锁定正式包与消费者的来源、版本、摘要。记录运行 PID、DLL、实例、代次、依赖和磁盘状态。旧版仅支持重启或同代重建时先验首次迁移，重开后确认运行版 |
| 单包审阅 | 两代都声明 `replaceWhenIdle`，均无配套声明。验证身份和来源一致、版本递增、镜像变化、契约与状态兼容、安装摘要匹配。影响范围或调用状态变化时重新检查。使用过期审阅、不同来源、降级等反例 |
| 空闲与取消 | 触发在途调用，先验证等待和取消后原服务可用。再结束调用，按依赖先停下游，等待释放。提交后同进程加载新 DLL，重新取得引用并调用。未选且不受影响的根实例和代次保持不变 |
| 故障与回退 | 在隔离目录用递增测试包注入激活失败，有状态时另测导入失败。恢复上一可用版本及其数据，使用新代引用重新调用，失败前的旧引用保持失效。重开核对安装索引、实际加载与工作区状态 |
| 逐仓结论 | 按[共用验收入口](idle-service-updates.md#共用验收入口)复用[宿主探针](../tests/installed_update/verify.ps1)。记录隔离版本与正式版本各自结果，附可复现报告、PR 和适用版本。更新对应仓及[策略表](plugin-management.md#哪些插件可以热更新) |

业务仓负责各自的状态、依赖和演练。宿主仓只处理可复用的通用限制或缺陷。逐包审阅，变更后复跑直接消费者和下游。出现旧授权复用、未完成调用丢失、回退失败或无关实例被重建时，暂停该包发布并保留现场。

## 逐包复验记录

2026-12-21 至 22 日，Windows x64，Loom 2.2.8 和工作台契约 9，MSVC 19.44，Qt 5.15.2。正式输入见 [AI9 清单](ai9-2.2.8-results.md)，后继测试包与故障包只在隔离目录使用。同一版本号的独立编译件按各自的 SHA-256 区分。以下为 03pie 批次的自动化技术复核。

### 隔离后继版本与故障回退

用[共用入口](idle-service-updates.md#共用验收入口)在各仓重复三轮。每种配置均用一个新档案，分迁移、原地更新、重开三个进程。首次迁移运行版保持旧版，下一进程确认当前基线。之后在同一进程验证换版和故障回退。合计 81 个进程通过，含 27 次故障包演练。下表最后一列是各自 `SHA256SUMS` 的 SHA-256，保留原始输入与日志供复算。

| 包与 Windows 主线 | 迁移基线 | 三轮配置及通过数 | 输入清单 |
| --- | --- | --- | --- |
| [Materials](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/actions/runs/50748031435) | 0.5.0 → 0.6.0 | 直接、Harness，18/18 | `5ae0db4d70a9877c7e8ef3423c74504128bc92f41dc2fc4b613859d238e08dc1` |
| [Files](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/actions/runs/50748098213) | 0.10.0 → 0.10.1 | 直接、全配、等待授权，27/27 | `21f0154e148b2cfbf556b7e9458063e67b0702c0c1e91132bc2836c8902721d3` |
| [Compaction](https://github.com/03PIE-Eve/Loom-AI-Compaction/actions/runs/50748140171) | 0.6.0 → 0.6.1 | 直接、Session，18/18 | `b9985662458de5880d1aad8bcfaea86cf2c68d9010379ca83283375423c7b7cf` |
| [Observability](https://github.com/03PIE-Eve/Loom-Platform/actions/runs/50748185261) | 0.2.0 → 0.2.1 | 直接、带目录，18/18 | `d9d410e8a2ab742c09439a0bff704c49e3f9813e4dc018535e5e6515cf381d6e` |

迁移前的已发布旧包尚不支持空闲换版。当时只验证隔离后继包，后续已在[2.2.9 上补验正式包](#229-两代正式包复验)。四仓已隔离 MSVC 测试变体的导入库和导出文件，避免并发构建相互覆盖。

### 同一镜像重建

[Platform #8](https://github.com/03PIE-Eve/Loom-Platform/pull/8) 的[主线结果](https://github.com/03PIE-Eve/Loom-Platform/actions/runs/50756497755)对应测试实现。四个服务用 [A01](ai9-2.2.8-results.md) 的正式包复核退役、重挂与冷启动，重开后从持久数据重新授权并导出。服务测试额外覆盖正在调用时的边界。

| 工作项 | 本轮实测及保留原因 | 可以重新评估的条件 |
| --- | --- | --- |
| HOT-05 | 在 SQLite 首条写语句执行时请求停用。正常提交和第二个键冲突回滚都等到调用归还才关闭连接。重建后两命名空间各读原值，冲突不留部分写入。连接关闭不保证下一版数据库格式可回退 | 新旧库结构有可验证的升级及回退路径，换版期间保持单写者 |
| HOT-06 | 512 个槽满时拒绝新任务，取消请求不提前释放。旧进度、重复终态均不能覆盖复用后的槽。任务账和回调由活实例持有 | 能证明队列、运行任务和取消回执都已结清，或能无重复地转交任务账 |
| HOT-07 | 待审时撤回，旧回调无效。已批、已撤、已消费及错误主体请求均被拒，重挂后重新申请可执行。审批记录依赖当前主体与代次 | 在途询问可可靠撤销，跨代重放及回退后复活均被拒 |
| HOT-08 | 目录等待在途动作结束，旧结果、引用和进度失效。重新发布同名能力后产生新修订，原生业务实例和代次不变。发布者与调用方需一起重绑 | 能在替换和回退后重建完整路由、订阅及修订，且旧授权不跨越新路由 |

启用 SQLite 通过 9/9，关闭 SQLite 通过 8/8。授权、任务、容量、目录退役、可选装配和存储各连续通过 30 次。`hot-services-tests.xml`、`hot-minimal.xml`、`hot-services-repeat.xml` 的 SHA-256 分别为 `d8991b23a95bd9cb94bf2d2ff35fa3de9ffc247d9bb576af5b52dd505864b5cb`、`fdc89020f18f074b722938385b0be217979513299c301fe6cf2300ffaddbd5fe`、`d3fdad4fc1dc3322c96dd8b527dbf51e045cd93654701b42386de96e705871d8`。

### 已加载后重启

[Bridge #4](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/pull/4) 的[联装入口](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/tree/6fb9994f/tests/installed)接收 `-RestartPackages`。先核对正式输入，再按包独立升级。六种配置在原进程中均看到旧版仍在用、新版已选、需要重启，重复确认旧审阅受阻。冷开后只有目标包切到新版，待重启状态消失。下一列箭头右侧均为本地隔离包。业务路径单独用 [AI9](ai9-2.2.8-results.md) 及各仓回归验证。

**正式包增量。** [UI 0.14.4 → 0.14.5](workbench-2.2.10-release.md#ui-0145-增量复验) 在两个独立工作区各跑一次。安装后选中 0.14.5，原进程仍运行 0.14.4，重开后运行 0.14.5，待重启标记清除。其余五个消费者的版本和包摘要保持不变。HOT-09 仍需重启，分类和专项总数不变。

**Session 正式包增量。** [0.14.1 → 0.14.2](ai-session-0.14.2-release.md#实际验证) 在 2.2.11 运行库上跨四个进程复验。更新后旧实例仍写原库，新包待重启。冷开后原会话可读，中文长目录可以写入和重开。保留数据与删除数据两种卸载分别验证。HOT-12 保持已加载后重启，原隔离包测试另列如下。

| 工作项与版本 | 实测和重启理由 | 可以重新评估的条件 |
| --- | --- | --- |
| HOT-09 UI 0.14.3 → 0.14.4 | [实机复验](windows-manual-checks.md)发现同会话重挂桌面丢失未发文字。[UI #18](https://github.com/03PIE-Eve/Loom-AI-UI/pull/18)修复。视图释放时旧控件、定时器和排队点击失效。文字随会话绑定存活，审批与附件不交接 | 在已装 UI DLL 卸载前，能证明所有 Qt 回调、弹窗和跨模块对象已释放，能安全转交或明确放弃未发内容 |
| HOT-10 Bridge 0.2.0 → 0.2.1 | B03、B05、B06 验证撤桥后拒绝旧确认，重新发现和直接问答可用。桥仍持有动作身份及业务回执 | 停用和回退均能等待动作结算，并阻止已失效计划重放 |
| HOT-11 Harness 0.18.0 → 0.18.1 | B04、B05 验证错配回执被拒，三个中断点重开后均未重派。未确认的外部效果保留待核实状态 | 能交还工具借用，证明授权、检查点和未决回执可按代次恢复 |
| HOT-12 Session 0.14.0 → 0.14.1 | A02、A03、A05 复核问答、分支、摘要原文、重开及订阅重绑。当前实例拥有历史写入与运行中状态 | 事务已结束，历史库单写者、原文及分支引用在失败恢复后仍一致 |
| HOT-13 LLM 1.6.0 → 1.6.1 | A02–A06 及模型枚举回归核对流式、取消、配套安装和过期审阅。未完成请求与 UI、Session、压缩的配套约束必须同时处理 | 迟到分片不可跨代，宿主有整组审阅、原子生效和回退能力 |
| HOT-14 Agent 0.26.0 → 0.26.1 | A04 及 B03–B05 核对定时恢复、缺失增强、审批变化与派发去重。调度所有权和 Harness 版本配套不能拆开 | 同一任务只有一个调度者，整组依赖可验证并在失败时一起恢复 |

完整联装 24/24（含六项重启），`installed.xml` 的 SHA-256 为 `2ef6128f0d6f2bfc7ddccc9617ab75b7ce04ed629e91397d02889273603b0c54`。六项重启另跑 6/6，`restart-all.xml` 摘要 `f5a740a25d43cf7eba492ae49e35e42d93afd8a4667c21ab4c47a4563754d417`。隔离后继包清单摘要 `d0ba22e4f89b906fcaba9342c2c44620192927a7a7e828d300a9b979e974bda1`。
