# Tool Files、Compaction 与 Observability 空闲换版

**2026-12-26 · Loom 2.2.9。** [Tool Files 0.10.1 → 0.10.2](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.10.2)、[Compaction 0.6.1 → 0.6.2](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.6.2) 和 [Observability 0.2.1 → 0.2.2](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.2) 已通过空闲换版。追踪服务需导入本地包，其他四项平台服务仍用 0.2.0 原件。见[两代正式包换版记录](plugin-update-plan.md#229-两代正式包复验)。下文保留 2.2.8 首次迁移的输入和结果。

2026-12-21 · [Loom 2.2.8](workbench-2.2.8-release.md) · 工作台契约 9 · PluginRuntime SDK 1.0.0 · [路线图](roadmap.md) · [接入条件与 DSH 对照](adr/0016-idle-service-links.md)

## 安装与预期

先升级工作台，按需选择下表中的包并[核对摘要](#正式插件附件)。**如果工作台已加载表中的旧版，可将所需插件逐个装完，再从托盘退出并重开一次。** 重开前，已安装版本可能高于运行版本。未加载旧 DLL 时按安装预览操作。

表中的旧版指当前进程加载的插件。工作台 2.2.7 是安装器升级测试的起点。宿主[按两个包的声明判断](../contracts/workbench/package_compatibility.hpp)，没有对表中版本号写特例。`restartOnly` 需要重开，`recreate` 只能用原 DLL 重建实例。当时三个正式包首次声明 `replaceWhenIdle`，为后续空闲换版提供起点。

| 单独下载 | 已加载的旧版与策略 | 后续允许切换的条件 |
| --- | --- | --- |
| [Tool Files 0.10.1](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/download/v0.10.1/loom_ai_tool_files.pluginpkg) | 0.10.0 · `restartOnly` | 工作区文件调用结束，面板、工具和下游订阅均可重新取得服务 |
| [Compaction 0.6.1](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/download/v0.6.1/loom_ai_compaction.pluginpkg) | 0.6.0 · `restartOnly` | 网关已连接，压缩任务已完成或取消。等待网关时请先检查服务状态 |
| [Observability 0.2.1](https://github.com/03PIE-Eve/Loom-Platform/releases/download/v0.2.1/loom_platform_observability.pluginpkg) | 0.2.0 · `recreate` | 追踪服务空闲，观察连接能由新一代创建。允许没有能力目录 |

Tool Files 和 Compaction 可通过管理器检查更新。Observability 点 **＋** 导入本地包。服务集保留 Permission、Capability、Task 和 Storage 0.2.0 的四个原版文件，已安装的无需重装。文件夹用于整理和审阅，各插件分别判断空闲、等待、需重开或无法独立切换。在审阅后新增调用或影响范围发生变化时，以重新检查结果为准。

平台服务集的 GitHub 发行记录未锁定附件。安装前请将下载文件与下方记录的 SHA-256、发行页的 `SHA256SUMS` 交叉核对。不一致时暂停安装。

## 主线验收

[Materials 方法](materials-hot-update.md)复用到三个插件。每个档案包含迁移、同进程换版与失败恢复、重开读回三个阶段。每类档案独立跑三轮。共 21 个档案、63 个阶段，另有 7 项文件测试、2 项压缩测试、8 项平台服务测试及跨进程导出测试。平台服务集在 [主线验收](https://github.com/03PIE-Eve/Loom-Platform/actions/runs/50710153551)后又在正式打包作业复验，下面只计最后一轮构建。

| 发布包与变更 | 主线提交 | Windows 验收 | 上传 | 阶段 |
| --- | --- | --- | --- | ---: |
| [Tool Files #7](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/pull/7) | [1bcdd48ba259940327b33c98e645647ccf2c0472](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/commit/1bcdd48ba259940327b33c98e645647ccf2c0472) | [50710044419](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/actions/runs/50710044419) | [50711438309](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/actions/runs/50711438309) | 27/27 |
| [Compaction #5](https://github.com/03PIE-Eve/Loom-AI-Compaction/pull/5) | [86cd685e44b3b7016b1290555802b6d5351aa3da](https://github.com/03PIE-Eve/Loom-AI-Compaction/commit/86cd685e44b3b7016b1290555802b6d5351aa3da) | [50710117124](https://github.com/03PIE-Eve/Loom-AI-Compaction/actions/runs/50710117124) | [50711164918](https://github.com/03PIE-Eve/Loom-AI-Compaction/actions/runs/50711164918) | 18/18 |
| [Observability #6](https://github.com/03PIE-Eve/Loom-Platform/pull/6) | [3728b4633ae41d1e21f6a61602fc2e0c7f332866](https://github.com/03PIE-Eve/Loom-Platform/commit/3728b4633ae41d1e21f6a61602fc2e0c7f332866) | [50711852492](https://github.com/03PIE-Eve/Loom-Platform/actions/runs/50711852492) | 同次运行 | 18/18 |

下表选取各插件第三轮的联装记录。实例依次是首个支持版本、成功换版、故障后恢复的实例。最后两个使用同一份已验证 DLL，恢复会新建实例。PID 在本轮换版和回退时保持不变。影响范围含连接子实例，不能按插件数量解读。

| 场景 | PID | 实例编号 | 审阅实例 | 检查的服务连接 |
| --- | ---: | --- | ---: | ---: |
| UI、Session 和 Harness | 3112 | 5 → 71 → 73 | 12 | 12 |
| Session 与离线网关 | 4912 | 5 → 35 → 37 | 4 | 3 |
| Permission、Capability 和 Task | 1180 | 4 → 12 → 15 | 3 | 1 |

- **文件**。直接订阅、完整联装、仅有 Harness 三种档案。六个文件端口同代更新。完整联装中另外三条转发引用失效，四个工具入口可用。两次退役都确认旧面板已销毁。缺少 Session 授权时原等待连接继续等待。
- **压缩**。手动与计量压缩重新绑定，Session 与上游网关保留。首版、换版、恢复和重开都复核三次计量、取消与迟到答复丢弃。使用可控的进程内响应，未连接真实模型。
- **追踪**。活动任务与调用方保留，旧观察者退出后只建立一条监听。换版和故障恢复后事件数由 1 到 2 再到 3，重开后首条事件计为 1。移交最近 512 条操作阶段元数据，编号按无损方式传递，独立测试覆盖容量与无效输入。缺少能力目录时仍能读追踪服务。

### 十一插件同一工作区

[候选预演](https://github.com/03PIE-Eve/Loom/actions/runs/50710175931)覆盖三种顺序。[公开包复验](https://github.com/03PIE-Eve/Loom/actions/runs/50714002819)在临时 Windows runner 安装公开工作台并核对主程序摘要，使用同一发行提交编译的工作台探针、安装目录中的运行库和正式插件，覆盖全部六种顺序。每个档案包含三个目标、Session 0.14.0、Harness 0.18.0、UI 0.14.3、Materials 0.6.0 和四个 0.2.0 平台服务。F、C、P 分别代表文件、压缩和追踪。下表为公开包复验，每份档案内三项依次更新。

| 顺序 | 同一 PID | F 实例 | C 实例 | P 实例 |
| --- | ---: | --- | --- | --- |
| F → C → P | 7780 | 6 → 79 → 81 | 5 → 84 → 86 | 7 → 90 → 93 |
| P → C → F | 1652 | 6 → 92 → 94 | 5 → 85 → 87 | 7 → 78 → 81 |
| C → P → F | 2640 | 6 → 92 → 94 | 5 → 77 → 79 | 7 → 83 → 86 |
| F → P → C | 4336 | 6 → 79 → 81 | 5 → 92 → 94 | 7 → 85 → 88 |
| P → F → C | 4516 | 6 → 87 → 89 | 5 → 92 → 94 | 7 → 78 → 81 |
| C → F → P | 6880 | 6 → 84 → 86 | 5 → 77 → 79 | 7 → 90 → 93 |

六种顺序共完成 18 次换版和 18 次故障恢复。每个目标在首次检查、取消等待、换版成功和故障恢复后都核对其余十个根实例和代次，重开档案后再查一次。三个目标依次独立换版，其余插件的根实例和代次保持不变。正式包的载入字节与公开附件一致，后继兼容版本和故障版本均为隔离样本。两代正式版本之间的换版另见[2.2.9 记录](plugin-update-plan.md#229-两代正式包复验)。复验作业的 `mixed-evidence` 包含锁定的输入、探针源码、摘要和各阶段记录，不含后继包或用户资料。真实 LLM 和正式长稳继续暂缓。

## 正式插件附件

| 正式文件 | 字节 | SHA-256 |
| --- | ---: | --- |
| [Tool Files · loom_ai_tool_files.pluginpkg](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/download/v0.10.1/loom_ai_tool_files.pluginpkg) | 978,028 | `0c92d8011bf61575c39b4857adc23ea10c02cf988aac1a621cac67ce546917e0` |
| [Tool Files · plugin-release.json](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/download/v0.10.1/plugin-release.json) | 316 | `ea8e47fdef119f104a8c0ba9461f8cdf060d1469921886929b27c6b51a121c62` |
| [Compaction · loom_ai_compaction.pluginpkg](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/download/v0.6.1/loom_ai_compaction.pluginpkg) | 51,481 | `0e00043a91a988291c725dd205ffbda4fdfe1e92cbddc7c0f578a2abc8c4a8ca` |
| [Compaction · plugin-release.json](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/download/v0.6.1/plugin-release.json) | 315 | `0270009e0ead78f51192dba562b57f7115048ebd4293d33264dde68292593ab4` |
| [loom_platform_permission.pluginpkg](https://github.com/03PIE-Eve/Loom-Platform/releases/download/v0.2.1/loom_platform_permission.pluginpkg) | 44,566 | `146145d18fbd459ea6980da9f8ed665229ab471d730fa66d684a22936f87d184` |
| [loom_platform_capability.pluginpkg](https://github.com/03PIE-Eve/Loom-Platform/releases/download/v0.2.1/loom_platform_capability.pluginpkg) | 58,002 | `25b4bc9c3f1dffda139e15b4cbc3d5d9b1acb6181e83a18ae6ba84c9db74ea4d` |
| [loom_platform_task.pluginpkg](https://github.com/03PIE-Eve/Loom-Platform/releases/download/v0.2.1/loom_platform_task.pluginpkg) | 25,391 | `33a2e81b537bdfe39b3732659c6669e80359726d1a19b6a69db7d8398d9428fe` |
| [loom_platform_storage.pluginpkg](https://github.com/03PIE-Eve/Loom-Platform/releases/download/v0.2.1/loom_platform_storage.pluginpkg) | 617,776 | `71df0c7bc9c78339655a43e822259b09a34b8dd0ad21acd8927b9a2e838d89fa` |
| [loom_platform_observability.pluginpkg](https://github.com/03PIE-Eve/Loom-Platform/releases/download/v0.2.1/loom_platform_observability.pluginpkg) | 29,019 | `cae37df5a24159cc2d763c78a871ecafb5207f67f2e98f8471cd3cd019222446` |
| [SHA256SUMS](https://github.com/03PIE-Eve/Loom-Platform/releases/download/v0.2.1/SHA256SUMS) | 499 | `3e02d38899726e36f3879c9d127f06d4693a8016d378a4e7d627dfa1e37bfb05` |

## 复验方法

每项使用独立 Windows 测试档案。旧发行包升级到首个支持版本须读回旧运行代，重开使用新代。候选来自正式打包作业。另建两个不发布的递增版本，依次验证忙碌与取消、空闲换版、拒绝过期审阅、故障激活、回退及重开。分别核对进程、实际 DLL 摘要、代次、实例、调用结果、安装索引与工作区状态。历史包或测试包的声明判定不能代替验收。

## 共用验收入口

宿主提供 [Windows 脚本](../tests/installed_update/verify.ps1)和工作台探针。业务仓库在 `tests/hot_update/case.psd1` 中按 SHA-256 固定首次迁移前的旧包 `old`、已支持空闲换版的正式基线 `first` 及消费方。工作流在独立目录检出宿主和契约，将待发布包放入 `release`，有发行清单时一并放入。运行 `./loom/tests/installed_update/verify.ps1 -Project .`。

脚本直接将发行包作为 `next`，额外编译激活失败样本 `failed`。有状态的包在清单中声明 `StateTransfer`，另外提供预检可通过、实例导入时报错的 `restore` 样本。每轮用新档案依次验证迁移、运行中换版与回退、重开。直接订阅和实际消费方分别运行，历史包不参与消费方装配。证据写入 `build/evidence`。发布后将下载的正式包和对应清单放到干净检出中复跑，核对 `SHA256SUMS` 中的 `next.pluginpkg` 与候选、发行资产三者相同。故障样本只留在隔离目录。

Linux Core 在带授权与缺少授权两种条件下验证了双端口、转发和下游的实际影响范围。候选和恢复阶段不能提前运行外部观察者，遗漏声明、变更端口和重复创建均受阻。完整回归 513 项通过。Windows 实载结果另列。

## 首轮试验

- [Tool Files](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/actions/runs/50703259229) 直接模式与 UI 0.14.3、Session 0.14.0、Harness 0.18.0 联装共 6 个阶段通过。联装进程 2648 审阅 12 个实例。文件实例 5 → 71 → 73。两次退役分别验证 9 个旧引用不可用和旧面板已销毁。
- [Compaction](https://github.com/03PIE-Eve/Loom-AI-Compaction/actions/runs/50703263128) 直接模式与 Session 0.14.0 联装共 6 个阶段通过。联装进程 8148 的压缩实例 5 → 35 → 37。保留原网关和会话引用，每代都验证测量、取消和迟到应答被丢弃。
- [故障保留检查](https://github.com/03PIE-Eve/Loom/actions/runs/50703244438) 发现三个故障场景的保留对象数未变，但每例多出 96 字节。将两个常驻关联表改为复用原有的按需订阅记录，保持基线原值。后续以最终主线结果为准。

### 缺少授权的文件工具

单装 Harness 时，三条文件工具连接可等待 Session 的授权。此时没有活跃输出或下游订阅。新增用例先复现父插件被纳入重建，再确认原等待连接在提供者换版后保留，后来取得授权时只激活一次并使用新版。已发布输出且无法证明下游归属的情况保留保护。Windows 在独立订阅和完整联装之外增加仅带 Harness 的第三个档案。

### 驱动接管与异步激活

[Observability 首次实载](https://github.com/03PIE-Eve/Loom-Platform/actions/runs/50703910457)发现，配置驱动要求整棵树都已激活，但可选观察者只有在提交后才能获取外部服务。候选与恢复均被拒绝。先在本地复现驱动接管失败，再仅允许本次登记且仍冻结的观察连接随父实例接管。准备和提交都复查，独立接管该子实例仍被拒绝。

[文件工具复跑](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/actions/runs/50704873450)发现租约可见时，订阅回调仍可能在激活中。探针现等待所有相关消费者进入对应活跃代，保留原有父实例、租约、代次和调用断言。每种场景在三个独立档案中各跑迁移、原地换版与重开。
