# Loom 2.1.0 · P2 发行与验收记录

2026-12-17，Windows x64。验收范围为 [P2 工作项 00–17](ai-implementation.md) 和 [A01–B06](ai-acceptance.md)。工作台默认安装内容未改变。日常安装选 B 批，首次交付的 A 批保留作独立运行和升级对照。

## 验收环境

- Loom [149acaefde](https://github.com/03PIE-Eve/Loom/commit/149acaefde0d1f72b8dc42d945f885071b2fea22bf3c6fac64518c1d28c26cee) 的测试宿主及同提交私有装载库，Qt 5.15.2、MSVC 14.44.35207、动态 CRT、Ninja Release。使用真实工作台控件和隔离目录，Qt 使用 offscreen。三个默认角色为 [Ela](https://github.com/03PIE-Eve/Loom-Desktop-Ela/commit/ff341d8e57a29a711d5043009d9ec8aec15caf6c)、[Workspace Extensions](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/commit/57a6d800c52a89eb81a3fa49186c9a576f8af68a) 和 [Run Logs](https://github.com/03PIE-Eve/Loom-Runtime-Logs/commit/516b1f9e9a8b95e70cf488837186f71a4f797869)。
- A 批由同一 Loom 主线安装 SDK。B 批使用[公开 SDK 压缩包](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.1.0/Workbench-SDK-2.1.0-windows-x64.zip)，SHA-256 为 `eae4a4604e666391920e9bf6ae231f621b4308fa87b24f6ddfebdba2e8b1d433`。两边 70 份头文件逐一相同，本机重编译的 DLL 摘要有差异。B 批单仓测试和开始页联装使用公开 SDK 的运行库。工作台契约 8，PluginRuntime 0.5.0。
- 本机 WSL vLLM `0.29.1rc1.dev195+g18553c5c9`，Qwen3.5-4B-AWQ，模型名 `qwen35-4b`，8192 Token，纯文本，自动工具选择，`qwen3_coder` 解析器，关闭思考。只向回环地址发送合成内容。真实工具测试由本地转发器校对计量、调用编号和投影，固定回放另计。
- [Platform Contracts 1.1.0](https://github.com/03PIE-Eve/Loom-Platform-Contracts/releases/tag/v1.1.0) 独立测试 1/1。P1 运行制品使用 [Platform 0.1.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.1.0) 的五个包，逐项核对 [SHA256SUMS](https://github.com/03PIE-Eve/Loom-Platform/releases/download/v0.1.0/SHA256SUMS)。[平台 PR #4](https://github.com/03PIE-Eve/Loom-Platform/pull/4) 移除旧桥，保留通用的[文档测试业务](https://github.com/03PIE-Eve/Loom-Platform/tree/a154c67f475339f32eedc9227fafd196c71c4780/tests/native)。未重新发布五个服务包。
- 合并前按每仓 PR 中的提交测试。合并后核对 Git 文件树与受测提交一致，表中链接指向合并提交。插件包摘要取自各自的 `plugin-release.json` 并复算归档。每个 PR 列出生产、测试、构建与文档增删。

## B 批推荐制品

各插件从已安装的契约和 SDK 使用 `msvc-release` 预设分仓构建。契约消费者 2/2，九个插件独立测试 121/121。列中测试数为该仓通过数，未重复计入联装。

| 正式版本 | PR 与合并提交 | 测试数 | Windows x64 插件包 SHA-256 |
| --- | --- | ---: | --- |
| [AI Contracts 3.1.0](https://github.com/03PIE-Eve/Loom-AI-Contracts/releases/tag/v3.1.0) | [#12](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/12) · [425920f8c3](https://github.com/03PIE-Eve/Loom-AI-Contracts/commit/425920f8c3c9eb9b55adf7610f0941bcb71d2a97) | 2 | 源码发行，无插件包 |
| [UI 0.13.0](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.13.0) | [#12](https://github.com/03PIE-Eve/Loom-AI-UI/pull/12) · [e33de03b0e](https://github.com/03PIE-Eve/Loom-AI-UI/commit/e33de03b0e4e0b7e87e275afd595bf8f519eefa5) | 19 | `9dd193758c07c3056f80a190103f243842cda1b3d61f1abe43195c4ba069f7fc` |
| [Session 0.13.0](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.13.0) | [#14](https://github.com/03PIE-Eve/Loom-AI-Session/pull/14) · [46f40f9d38](https://github.com/03PIE-Eve/Loom-AI-Session/commit/46f40f9d38c4917cc32702bdba16a66f17675fb3) | 28 | `bc567e41f2085e720fe6909ac65a6bbe67d4e30441295e4f72a1f30b50f40ca2` |
| [Compaction 0.5.0](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.5.0) | [#3](https://github.com/03PIE-Eve/Loom-AI-Compaction/pull/3) · [8a57b3568e](https://github.com/03PIE-Eve/Loom-AI-Compaction/commit/8a57b3568ea883d64f7d7f5be787df9432ad33d0) | 2 | `3ecf9e13f9c499a5ed28cd417657ce189418a5c07bbe500eb262e3715c178815` |
| [Harness 0.17.0](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.17.0) | [#13](https://github.com/03PIE-Eve/Loom-AI-Harness/pull/13) · [65f103ed44](https://github.com/03PIE-Eve/Loom-AI-Harness/commit/65f103ed44e29f1f6dd2d9cdb028b8c96f8fff8a) | 8 | `3f986407c9337face3dbd0f312b38a37d55932e729e62e10f07ebcaf19328751` |
| [Materials 0.4.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.4.0) | [#5](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/pull/5) · [8bd4c1f67d](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/commit/8bd4c1f67d5a3f2bed55784acec4dc2be6c7c4ba) | 1 | `12d387103a0600432ed7765017750e8c9d6f291bedecf59e8857c2165b8c6e09` |
| [Files 0.9.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.9.0) | [#5](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/pull/5) · [12a4ce7b52](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/commit/12a4ce7b52c3c8ae54c5e7cc78f5bc65a381e2ca) | 7 | `b76039c0482b61e951a59a07d766414abd04b04f46160ac6c266b1938928bfc3` |
| [LLM 1.5.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v1.5.0) | [#63](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/63) · [56bd7b2f03](https://github.com/03PIE-Eve/Loom-AI-LLM/commit/56bd7b2f03abeb39e65058423ea76fe72b3a92e0) | 7 | `a0c9d594a2685bb31edc9ca75f0d521181abbfd621df52fd6a8b34e0933aa8f7` |
| [Agent 0.25.0](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.25.0) | [#20](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/20) · [bfd817f0ef](https://github.com/03PIE-Eve/Loom-AI-Agent/commit/bfd817f0ef9b8be5dbca1df16298c6684fce5c1c) | 44 | `a1b79c545bde2aa1bb557eedcbd3fe243eb1efef9770b8d7f948142f930a6ce1` |
| [Capability Bridge 0.1.0](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/releases/tag/v0.1.0) | [#1](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/pull/1) · [da0144c5ac](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/commit/da0144c5acdd36bacdcdfac5179b83804007c18f) | 5 | `0f8ad9a01bbd7aedc0febe5ddb3ff1871cde517ae6e9b93e74882f34e99ee00c` |

## A 批独立交付

契约消费者 1/1，八插件独立测试 113/113。开始页组合 27/27、六包 1/1、补丁升级 2/2、GitHub 在线安装 1/1。A 批不依赖通用平台服务。

| 正式版本 | PR 与合并提交 | 测试数 | Windows x64 插件包 SHA-256 |
| --- | --- | ---: | --- |
| [AI Contracts 3.0.0](https://github.com/03PIE-Eve/Loom-AI-Contracts/releases/tag/v3.0.0) | [#11](https://github.com/03PIE-Eve/Loom-AI-Contracts/pull/11) · [cf5ca0eecc](https://github.com/03PIE-Eve/Loom-AI-Contracts/commit/cf5ca0eecc6580219fc352cfca83a4a6868b1faa) | 1 | 源码发行，无插件包 |
| [UI 0.12.0](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.12.0) | [#11](https://github.com/03PIE-Eve/Loom-AI-UI/pull/11) · [27c5451c80](https://github.com/03PIE-Eve/Loom-AI-UI/commit/27c5451c80babf6f2375f3814173df1ba0fba7d4) | 19 | `9ea9c7954d330a0e846436b38cedcc404b5ed4ef2baf4682ac3f5995988032a2` |
| [Session 0.12.0](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.12.0) | [#13](https://github.com/03PIE-Eve/Loom-AI-Session/pull/13) · [fd3e717009](https://github.com/03PIE-Eve/Loom-AI-Session/commit/fd3e7170098ff37f652148ccb6479001452fb80d) | 27 | `f45dfa5f806318e5c451c8feead1db120a17fbe7348ea86d0daef43f36309210` |
| [Compaction 0.4.0](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.4.0) | [#2](https://github.com/03PIE-Eve/Loom-AI-Compaction/pull/2) · [05d4725826](https://github.com/03PIE-Eve/Loom-AI-Compaction/commit/05d472582621d01b2b6c65672dce83909ba4824d) | 2 | `24809540f988d77ed7748dceb052252bc332c0fc95c212764813698bbc9c4986` |
| [Harness 0.16.0](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.16.0) | [#12](https://github.com/03PIE-Eve/Loom-AI-Harness/pull/12) · [842ca4a3dc](https://github.com/03PIE-Eve/Loom-AI-Harness/commit/842ca4a3dc7518bb36a6e69173435283584a9432) | 6 | `56c73d513906f9a188f630c23250025973cf44597279a9549297b69e3c2e5633` |
| [Materials 0.3.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.3.0) | [#4](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/pull/4) · [6e0e89e8e7](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/commit/6e0e89e8e7bad69b5dd8710048114f3d8ee9920f) | 1 | `65438e4b649d8489fe96b6081e5f304892612b8d33a922b0e5af9f09349a1a78` |
| [Files 0.8.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.8.0) | [#4](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/pull/4) · [36498d0c27](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/commit/36498d0c273ceb12476a7a415f8c1bd74c7c38aa) | 7 | `ab2e80c119f7c4e0eb3adf7a2e1fa3193df0155b6008a0a86b614605295a11e6` |
| [LLM 1.4.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v1.4.0) | [#62](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/62) · [16c045da0a](https://github.com/03PIE-Eve/Loom-AI-LLM/commit/16c045da0a50750915300816bc006b0041feb527) | 7 | `5df97d4fa64d3aa920a0e7057b1f6dd7ef29f4523da540f21071b681b7ce33ab` |
| [Agent 0.24.0](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.24.0) | [#19](https://github.com/03PIE-Eve/Loom-AI-Agent/pull/19) · [7eb5e2567b](https://github.com/03PIE-Eve/Loom-AI-Agent/commit/7eb5e2567bc958ca07f2a9c33b57138645837351) | 44 | `d9d95a6989b6fe79068e227e577ce5530e74fbf0244052fd4a210d6644e4abd7` |

## A01–A06 在 B 批上的复验

[开始页测试入口及参数](https://github.com/03PIE-Eve/Loom-AI-LLM/tree/v1.5.0/tests/integration/start)。八包目录只含本批 AI 套件。按场景选择安装，不自动引入桥或 P1。开始页全套 27/27，另跑六包 1/1、补丁升级 2/2、两批真实升级 1/1、增强回归 6/6。以下 PID 对应本机运行，重开进程以箭头分隔。

| 编号 | 实际路径 | 核对结果 |
| --- | --- | --- |
| A01 | 零 AI，`platform.native_export` | 平台服务 7/7，双进程导出 1/1，再以五个正式包复验通过。菜单和脚本各自审批，撤下五个服务后仍可编辑同一份草稿。[Linux 与 Windows CI](https://github.com/03PIE-Eve/Loom-Platform/actions/runs/50054262464)通过 |
| A02 | `start.minimal_vllm`，19492 → 12184 | 从未安装压缩。两轮短问答各结算一次，长响应被停止，另一次流式答复跨桌面重挂保留运行编号。冷重开恢复历史。分别停用三项基础服务均撤回入口 |
| A03 | `start.installed_vllm`，28452 → 23372，先只装四包 | 手动摘要可恢复，审批撤销保留原文，超预算输入保留草稿。实测 7679/8192 Token 的自动压缩后恢复原轮次。另验压缩停用时的直接问答 |
| A04 | 六包 5420 → 15684，`start.periodic` 10888 → 23264 → 5760 → 9912 | 无 Files 和 Materials 可做纯分析。停用 Harness 后第四次直接提问成功。合成回放跨三个 UTC 分钟边界，按获准快照结算两次，到期后重启不再执行 |
| A05 | `start.materials` 2484，`start.file_reattach` 22768 → 8612 | Materials 两代实例拒绝旧授权，新授权只读一次。UI 完整挂卸 200 次。文件场景只有两次直接提问和批准的新版本发送至模型，预览未进入历史 |
| A06 | `start.invalid_packages` 29716，`start.package_upgrade` 23940 → 29764 → 14824，`start.files_upgrade` 31708 → 30740 → 17196 | 拒绝契约 7、缺声明、错误版本范围、错误仓库身份、缺必需包和审阅后篡改。验证保留设置、删除实例配置、重装默认值、损坏包回退，以及完全清理前的归属核验 |

- 基线工作台测试 1291/1291，包含 `platform.install_journal`、`platform.host_workspace`、`p4.qt_runtime_data_uninstall`。两种不匹配 SDK 配置均被拒绝。安装日志的故障恢复使用工作台测试，AI 插件的更新、清理和重开使用已安装的实际包。
- 三包进程 19492 的 Session、UI、LLM 模块代次依次为 3、4、5。停用再启用后退出前观察到的实例依次为 74、54、101。桌面重挂前后运行编号均为 `154a5758-2eaa-4a66-b6f1-887cbfe67739`。进程 2484 的 Materials 两次授权代次以 `02bb01e6`、`e8f7b928` 开头。
- 增强回归包括 `workspace_query_live`、`goal_search`、`search_skill`、`goal_control_synthetic`、`goal_control_live` 及启用增强开关的 `installed_vllm`。后者在 3108 → 28748 复验计划、资料授权、委派与团队、工作流、提醒、定时动作、标题和目标恢复。选区 4097 字节被拒，4096 字节经确认后只随本轮发送。
- 检索撤销最初因测试把管理器停用当作立即退役而超时。复验拆成两个真实操作。直接撤销工作区实例后旧批准失效。管理器等用户停止在途回合后再完成停用。两条路径均核对无未授权读取或结果。

## B01–B06 的平台动作和效果

[桥仓联装入口](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/tree/v0.1.0/tests/installed) 17/17。下表测试名省略 `platform.`。只有 `live` 和 `export-live` 接入真实 vLLM，其他用受控回环模型。真实业务、平台服务、审批窗口、工作区、文件与日志均使用实际路径。

“代次”指能力桥的模块代次。“实例/轮次”取自审批窗口展示的调用身份，无桥审批时记为横线。“计量/推理”分别为模型计量和生成请求次数。每个场景使用独立进程及目录，同号操作不能跨进程关联。

| 测试 | PID | 代次 · 实例/轮次 | 计量/推理 | 磁盘回执 · 操作号 | 实际结果 |
| --- | --- | --- | --- | --- | --- |
| `allow` | 31480 | 12 · 143/2 | 2/2 | completed · 259 | 批准统计，读 1 次，分享词数 5，完成 |
| `denied` | 31336 | 12 · 143/2 | 1/1 | denied · 0 | 拒绝执行，读 0 次，操作号 0 |
| `withhold` | 30188 | 12 · 143/2 | 1/1 | withheld · 259 | 已读 1 次，拒绝分享，未续写 |
| `invalid` | 4620 | 12 · — | 1/1 | — | 额外字段被拒绝，读 0 次，无动作记录 |
| `unlisted` | 30296 | 12 · — | 1/1 | — | 未展示工具被拒绝，读 0 次，无动作记录 |
| `cancelled` | 22968 | 12 · 143/2 | 1/1 | cancelled · 0 | 等待审批时停止，迟到批准未执行 |
| `reissued` | 1972 | 12 · 143/2 | 3/3 | completed · 266 | 旧代 0 次，新代重审后 1 次，两条独立历史 |
| `detached` | 11892 | 12 · 143/2 | 1/1 | cancelled · 0 | 等待审批时撤桥，读 0 次 |
| `export` | 23480 | 17 · 147/1 | 2/2 | completed · 284 | 菜单、脚本与 Agent 分别执行 1 次，共 3 次提交 |
| `export-cancel` | 16204 | 14 · 146/2 | 1/1 | cancelled · 264 | 50% 时取消，0 个目标文件 |
| `export-late` | 30992 | 14 · 146/2 | 1/1 | withheld · 264 | 提交后取消，保留 1 个目标文件，未续写 |
| `services` | 30976 | 17 · 148/1 | 0/1 | — | 停用与重挂六个服务或插件，保留草稿，撤桥后直接回答 |
| `crash-dispatched` | 29092 → 13708 | 14 · 146/2 | 1/1 | dispatching · 264 | 派发后进程退出，目标文件 0，历史 interrupted |
| `crash-committed` | 24524 → 28492 | 14 · 146/2 | 1/1 | dispatching · 264 | 提交后进程退出，目标文件 1，历史 interrupted |
| `crash-receipt` | 22272 → 2404 | 14 · 146/2 | 1/1 | dispatching · 264 | 回执写失败，目标文件 1，历史 failed |
| `live` | 13048 | 12 · 143/2 | 2/2 | completed · 259 | 真实统计，读 1 次，结果 5，输入/输出 387/20 Token |
| `export-live` | 6692 | 14 · 146/2 | 2/2 | completed · 264 | 真实导出，提交 1 次，输入/输出 410/32 Token |

- **B01**　只装三包、Agent、Harness、桥、Permission、Capability 和文档样例，无附件、无 Task。统计实测运行 `82a459a5-9286-4add-bf5d-e53da0c4c876`，只向模型分享 `{"words":5}`。非法参数和未列出的工具未触发审批。
- **B02**　进程 23480 中菜单、脚本与桥的实例分别为 147、148、152，操作号分别为 270、282、284。三者使用同一端点，各自批准。真实导出运行 `c7586eb0-09d7-4a62-962a-4962f256976a` 仅分享 `{"completed":true}`，本机路径留在审批窗口。
- **B03**　撤下旧统计发布者后，迟到批准无法派发。重发同名能力后再次发起，出现第二次审批，新修订 263 只读取一次。撤桥时原审批关闭。桥仓的 `bridge.withdrawal` 核验已签发未核销的批准被撤回。
- **B04**　[Harness 并发测试](https://github.com/03PIE-Eve/Loom-AI-Harness/blob/v0.17.0/tests/platform_test.cpp)让两轮交错结算，交换模型编号、参数、代次及动作编号，拒绝重复派发。[Session 测试](https://github.com/03PIE-Eve/Loom-AI-Session/blob/v0.13.0/tests/platform_scope.cpp)拒绝伪造结果、篡改消息、关闭后冒用和跨运行续写。此项使用可控的服务提供者，便于精确注入错配。
- **B05**　三种中断均在原目录冷启动，重开新增计量、推理和业务重放均为 0。磁盘保留 `dispatching`，冷查询按待核实处理。文件数量只计最终导出目标，不把临时写入或操作号作为成功凭据。
- **B06**　依次停用再启用 Observability、Storage、Task、Capability、Permission 和桥。核对观测退出、工作区偏好隔离和回滚、受管预设撤回、旧引用失效和草稿保留。撤桥后直接问答成功，重挂后由菜单完成原生导出。

## 升级与在线安装

- [两批配套升级](https://github.com/03PIE-Eve/Loom-AI-LLM/blob/v1.5.0/tests/integration/start/package_upgrade_cases.cpp)在进程 8184 从 A 批安装 LLM、UI、Session、Compaction、Agent 和 Harness，分别审阅两个入口的 B 批升级。新包摘要已入索引，六个模块均为 `pending`，驻留版本仍为 A 批。重复确认被拒。重开进程 20924 后六个插件全部运行 B 批版本，自定义历史目录未变。
- A 批 [GitHub 安装](https://github.com/03PIE-Eve/Loom-AI-LLM/blob/v1.5.0/tests/integration/start/online.cpp) 1/1，进程 22996 核对八个包。B 批 [GitHub 安装 741f71167c](https://github.com/03PIE-Eve/Loom-AI-LLM/blob/741f71167c56f24865b1fc25b282b332e55591f4/tests/integration/start/online.cpp) 1/1，进程 8860 核对九个包。工作台查询正式 Release、审阅配套、安装后回读索引，并打开对话。版本和归档 SHA-256 均与上表一致。新桥的业务激活由独立联装测试验证。
- 前几轮在 LLM 查询或 Materials 下载时收到 WinHTTP 12002。[LLM 测试 PR #64](https://github.com/03PIE-Eve/Loom-AI-LLM/pull/64) 对已结束的 GitHub 读取超时最多重试两次，保留原有校验。安装提交只执行一次。最终一轮用时 314.16 秒，未触发重试。在隔离目录另测 10 种读取结果和 4 种本地安装场景，全部通过。已发布的插件与清单保持不变。
- 发行顺序为契约、UI、Session、Compaction、Harness、两个独立工具、LLM、Agent，最后为桥。仅发布与受测提交文件树一致的版本。另行编译的补丁升级夹具未发布。

## 复验与边界

按[组合验收方法](ai-acceptance.md#复验入口)配置工作台测试。若本机 MSVC 的头文件跟踪前缀无法被 Ninja 自动识别，在配置时通过 `PLUGIN_RUNTIME_MSVC_SHOWINCLUDES_PREFIX` 传入本机编译器的实际前缀。本轮先验证头文件依赖，再使用空目录重建。测试输出可用 `ctest --output-junit <文件> --test-output-size-passed 65536 --no-tests=error` 留在本机，不提交模型对话或用户数据。

本次通过条件限于上述组合。文档统计和导出为联装夹具，桥默认不开放业务。P2 未改变安装器、核心和平台公共接口。实测使用文本模型，未复验视觉模型推理。跨镜像热换和 24 小时长稳仍是[独立验证](ai-implementation.md#独立验证)。
