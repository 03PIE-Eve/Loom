# PluginRuntime 1.0 实施记录

[路线图](roadmap.md#pluginruntime-10) · [完整计划与验收断言](plugin-runtime-1.0.md#part-3) · [组合设计 ADR-0011](adr/0011-sdk-composition.md) · [固定输入和证据格式](runtime-baseline.md)

本轮跟踪 M0 至 M3 的 27 项必做任务。24 项的两条断言均已验证，累计通过 **50/54（92.6%）**。M0、M1、M2、M3 分别为 6/6、17/18、12/12、15/18。三项 M2 可选试验已随 [#131 合入主线](#合并-131-后的回归)，6 条断言单列。[PluginRuntime SDK 1.0.0 已发布](runtime-release-review.md#正式-sdk-制品)。

开发基线为 Loom `6b358006`。M3 开发批次使用 Workbench 2.1.0、PluginRuntime SDK 0.5.0 和契约 8。SDK 交付批次切换为 Workbench 2.2.0、PluginRuntime SDK 1.0.0 和契约 9。两批 Native C ABI 均为 1.0。已发行的 2.1.0 ZIP 缺少新增接口。

**2026-12-23**　[M0-03 A 维护者复核](runtime-consumer-review.md#维护者复核结论)通过。剩余四条为 M1-09 A、M3-07 A 和 B、M3-09 A。

**2026-12-21。** [2.2.8 实机联装](ai9-2.2.8-results.md)新增 M1-08 B 和 M3-06 B。M0-03 A、M1-09 A 的技术复验和人员结论分列。M3-07 A、B 见[长稳专项](runtime-soak-plan.md)，M3-09 A 见[发布审查](runtime-release-review.md#发布后补测与复核)。下文历史批次的计数和当时范围不变。

[2.2.1 正式交付](workbench-2.2.1-release.md)使用公开的三个角色包，单独记录从 2.2.0 升级、修复和回退。下文同版本号的私有演练安装器仅保留作历史证据。必做断言仍为 47/54。

[2.2.2 正式交付](workbench-2.2.2-release.md)记录从 2.2.1 升级、损坏修复与回退。[开始页手验](workbench-2.2.2-release.md#安装后手验)不计入内核断言。正式长稳和真实 LLM 测试继续暂缓。

[2.2.4 正式交付](workbench-2.2.4-release.md)完成从 2.2.2 升级、损坏修复和回退。[主线回归](https://github.com/03PIE-Eve/Loom/actions/runs/50525528000)通过 Linux 与 Windows 各 511 项、安装树 1 项及 20 个种子的跨平台轨迹对照。[v83 手验](workbench-2.2.4-release.md#安装后手验)不改变 47/54 断言计数。长稳与真实 LLM 测试继续暂缓。

## 逐项验收

“通过”表示本项 A、B 两组断言已有可复核结果。其余状态列出尚缺的证据。打勾只表示对应的技术断言已验证，版本签核另行记录。

| 任务 | 结果 | 实施及验收依据 |
| --- | --- | --- |
| M0-01 版本与范围 | 通过 | [矩阵](runtime-baseline.md#接口与消费者)覆盖版本、目标、调用仓、恢复顺序和 16 个关联仓。DLL 元数据错误走 `p4.qt_preflight_sdk`。同一 DLL 的工作台契约冲突走 [host.live_update](../tests/host/live/live_update.cpp)，在激活前核对拒绝原因、运行实例、激活轨迹、会话修订和磁盘文本。 |
| M0-02 基线 | 通过 | [按组复核](runtime-baseline.md#契约-9-复验证据)源码、安装、SDK、四仓、资源与性能原表。保留首次联装失败和指南修正后全量复测。当前必测组均有实际用例，无必测跳过。 |
| M0-03 试点 | A、B 通过 | [ADR](adr/0011-sdk-composition.md)记录子代、租约、拒投和停止边界。`w5.children_optional`、`w5.children_ordered`、`w5.children_update_realms` 对照既有语义。[三个试点的技术复验](runtime-consumer-review.md#228-正式包与维护边界)覆盖 Session 可选绑定、Platform 能力订阅和 Loader 受控配置。[维护者接受三项边界](runtime-consumer-review.md#维护者复核结论)。 |
| M1-01 测试夹具 | 通过 | [独立工程](runtime-fixture.md)复用真实内核，连续两次得到 Pending → Failed → Active → Pending → Active → Disposed。保留租约、阻塞清理、步骤超限、一次拒投均有反例。安装测试搬迁前缀、禁用 Qt 查找并运行外部工程。 |
| M1-02 可选服务 | 通过 | [observeService](../sdk/include/plugin_runtime/composition.hpp) 在子实例内先登记撤销。用 `sdk.composition_observer` 核对两次附着、两次解绑、旧引用失效及父停止。`sdk.composition_incompatible` 核对类型、minor、能力不符和失败重试。 |
| M1-03 多依赖组合 | 通过 | `whenServices` 使用同一子代的附加契约。[两个到达顺序](../tests/unit/composition.cpp) 均只在输入齐备时启动，替换会等待旧清理，父与兄弟代次稳定。`contracts`、`declarations` 场景核对已解析键合并、异型冲突、域隔离、环、预算和暂存输出。 |
| M1-04 注册归属 | 通过 | [registerOwned](runtime-ownership.md) 先登记撤销，再接受业务。两调用方、旧令牌、安装失败、重入停止和在途排空见 `sdk.registration`。另以隔离进程验证撤销失败后入口关闭、标签可查、保留 1 个清理项、停机未静止。真实命令和能力订阅对照见下。 |
| M1-05 计时器 | 通过 | [ScopedTimer](runtime-timers.md) 的虚拟时间检查覆盖非内联、非正周期、无重叠、停止后十周期无调用。真实 Qt 覆盖排队后取消、时钟关闭和执行中停止。弱引用证明底层仍有唤醒时业务捕获已析构。 |
| M1-06 监听清理 | 通过 | 复用 [EventBus 与 QtConnection](runtime-ownership.md#已有适配器)。`w6.events_once_filter`、`snapshot`、`epoch`、`async_edges` 等检查重入、域、分发中注销、代次、抛错和排空。Qt 检查队列、在途数与载荷归零。 |
| M1-07 声明入口 | 通过 | [definePlugin](../sdk/include/plugin_runtime/composition.hpp) 产出 Runtime。`sdk.composition_declarations` 用同一个激活函数对照手写与类型化声明，检查依赖边、发布屏障、输出、停止和旧引用。GCC 严格编译分别单独包含 4 个新增头，普通 Core 的包含路径不能引入夹具。独立示例无需私有头。 |
| M1-08 消费者 | 通过 | [Session](https://github.com/03PIE-Eve/Loom-AI-Session/pull/15) 22 处及 [UI](https://github.com/03PIE-Eve/Loom-AI-UI/pull/13) 17 处逐项核对。[契约 9 迁移](ai-2.2-release.md)已使用同版正式 SDK 构建两仓。早期开发批次的压缩反复切换、Agent 与 Harness 撤回后直接问答、草稿保留和视图重挂均已验证。[2.2.8 复验](ai9-2.2.8-results.md#可选绑定)核对显式重试、晚到、桌面重挂和强依赖撤回。 |
| M1-09 开发指南 | B 通过，A 待独立复现 | [操作步骤](sdk-consumer.md#先运行不依赖-qt-的组合示例)与 [CI 示例](../examples/runtime/composition_demo.cpp)一致。[原位配置教程](runtime-consumer-review.md#原位配置教程复验)已通过搬迁安装树及接口改名负例。[正式 SDK 外部工程](runtime-consumer-review.md#外部复现材料)自动复验构建、装载、依赖撤回、恢复与退出。 |
| M2-01 生命周期 | 通过 | [协议](runtime-diagnostics.md)与 `core.lifecycle_observation` 覆盖顺序、退订、抛错、重入停止、无监听、拒投、异线程丢弃、环覆盖和快照对账。队列已有任务时，换版释放前仍显示 Held，释放后只报告一次发布。清理失败见下行。 |
| M2-02 宿主日志 | 通过 | [同一脚本](../tests/unit/kernel_driver.cpp)的 `p3.kernel_driver_cleanup_failure` 复现等待、恢复、换版失败、旧版恢复和隔离。记录与实时树对账。`host.diagnostics` 验证安装、失败回执、日志中断、丢失计数、重挂和脱敏。`platform.host_workspace`、`platform.desktop_lifecycle` 和 `host.live_update` 分别验证配置、离线日志与桌面重挂、失败换版与旧服务恢复。 |
| M2-03 依赖解释 | 通过 | [图与样本](runtime-dependencies.md)展示父直接消费与子观察。`core.dependency_diagnostics` 对照已声明、附加、隔离域、跨注册表和代次，区分缺失、类型、最低版本、能力和环。查询前后租约、图和激活次数相同。 |
| M2-04 配置协议 | 通过 | [ADR 0013](adr/0013-in-place-configuration.md)和[判定表](runtime-configuration.md)分别定义写入准入、配置可见性、并发抢先和重试。独立 Core 与配置会话覆盖拒绝、原位、换代、重建及等价值。 |
| M2-05 原位提交 | 通过 | [core.in_place](../tests/unit/in_place.cpp) 逐项核对活跃调用、新旧清理快照、历史回执、监听、子树、绑定、租约、重入、过期、依赖丢失、换版冻结、失败重试和停止。提交后才发 ConfigApplied。 |
| M2-06 配置试点 | 通过 | [配置会话五组测试](../tests/unit/configuration_in_place.cpp)验证 512 → 4 → 8、非法输入、未保存重开、外部写入、重定基、依赖和身份变化、混合字段、失败换版恢复。正式 Platform 仍固定 512。[独立教程](sdk-consumer.md#只调整追踪容量)只依赖公开头。 |
| M3-01 生命周期模型 | 通过 | [生成、重放与缩减](runtime-reliability.md#m3-01-运行与重放)使用两个独立进程逐步核对。首个反例 `mipf` 已固定。 |
| M3-02 故障注入 | 通过 | [十行矩阵](runtime-reliability.md#m3-02-故障矩阵)覆盖闸门、独立进程、权限和恢复。 |
| M3-03 性能 | 通过 | [13 档工作量与计时](runtime-performance.md#契约-9-主线比较)及依赖图与开关对照通过。同一运行器上三组默认工况均未触发双阈值。 |
| M3-04 内存 | 通过 | [逐例复核](p1-memory.md#m3-04-资源曲线与逐例复核)核对 46 条预算和 3,480 组栈。更新、注入和停止各 10,000 轮，末轮静止。 |
| M3-05 安装树 | 通过 | [独立构建](runtime-installation.md)覆盖搬迁后的 Core、Qt 及 C 模块。 |
| M3-06 四仓 | 通过 | [四仓核验](runtime-integration.md)对照角色与业务回执。[A01–A06、B01–B06](ai9-2.2.8-results.md)核对实际安装包、受控模型及本机真实推理，重开无重复提交。 |
| M3-07 同进程长稳 | [2.2.8 复验](runtime-soak-plan.md)，A、B 均待验 | [首次强化](#windows-同进程强化)和[修复后五小时复验](#修复后的五小时强化)均触发私有内存趋势门槛。[后续分配栈复核](#重挂分配栈与中断样本)及[主线短测](#合并-136-后的回归)另计。[2.2.8 隔离桌面强化](runtime-soak-plan.md#隔离桌面复跑)通过。[正式采集](runtime-soak-plan.md#正式长稳)首轮复核拒绝两处静止点偏差及句柄、线程增长。业务导出完整，正式计量为零。 |
| M3-08 升级与回退 | 通过 | [私有演练](runtime-recovery.md)后，使用[正式 2.2.0 候选及三个已发布角色](workbench-2.2-release.md)复验全新安装、从 2.1.0 升级、损坏修复与配套回退。[2.2.8 候选](workbench-2.2.8-release.md)的安装与升级回执另见 [WIN](windows-manual-checks.md)。 |
| M3-09 发布审查 | B 通过，A 待签核 | [支持矩阵与补测项](runtime-release-review.md)列出负责人和复测范围。未满足其余 26 项及双签条件。 |

## M2 可选试验

[PR #131](https://github.com/03PIE-Eve/Loom/pull/131) 已合入主线，工作台 2.2.0 和契约 9 保持不变。以下结果与上表的 27 项必做任务分开统计。没有新增公共 API、改变 Qt 上下文布局或修改正式插件包。

| 任务 | 验收范围 | 采用决定 |
| --- | --- | --- |
| M2-07 | [搜索就绪](runtime-experiments.md#m2-07-工作区搜索就绪)覆盖降级、不可用、恢复、抖动、超时和跨绑定旧通知 | 保留独立信号与子实例方案，无需修改 Core |
| M2-08 | [并行调用](runtime-experiments.md#m2-08-调用策略)覆盖两个兄弟的异步快照、隔离域、越权输入和父代关闭 | 只提供独立示例，等待生产调用方提出共同需求 |
| M2-09 | [动态子树](runtime-experiments.md#m2-09-动态子树)分别验证 Core 状态迁移与 Windows 宿主重建 | 子树迁移限于隔离夹具。Materials 0.5.0 仍须重启，[0.6.0 的空闲换版](materials-hot-update.md)通过根服务与订阅重绑另行验证 |

本地从干净目录用 GCC Debug 预设构建。首次定向回归 M2-07 通过 9/9，M2-08 通过 11/11，M2-09 状态准入通过 14/14。三组有重叠。完整回归 511/511，新增的 `sdk.readiness_demo`、`sdk.call_policy_demo` 和 `p5.state_admission_subtree_recovery` 各连续通过 100 次。两项示例和 14 项状态准入另在 ASan、UBSan、LSan 下各连续通过 3 次。

核对[正式 2.2.0 ZIP](runtime-release-review.md#正式-sdk-制品)的摘要和 75 个头文件后，用包内头文件、GCC 和本地 Core 再编译运行两个新示例。与 `sdk-v2.2.0` 比对，`src/core`、`sdk/include`、`sdk/testing` 和 `contracts` 没有差异。此项验证源接口，未重新装载全部 17 个正式插件。关闭示例目标时，GCC 源码测试清单从 496 项变为 497 项，仅增加子树恢复。

首轮跨平台提交 [`63f85daa`](https://github.com/03PIE-Eve/Loom/commit/63f85daa02dfe5042c0812a828e1a73ce43fb3f8e4b2092edbab217767140a7e) 的[源码检查](https://github.com/03PIE-Eve/Loom/actions/runs/50254675154)通过 GCC 和 MSVC 各 511/511，独立安装树 1/1。插桩复核中，465 项正常退出，46 项故障保留与清单一致。[Windows x64 SDK](https://github.com/03PIE-Eve/Loom/actions/runs/50254675210) 通过 72/72，包含 `mk_a.dynamic`、中止、越界、来源、在途、清理和恢复失败。后续加强候选身份、拒绝原因和父代关闭断言，并统一示例名单，见 [PR 的逐提交检查](https://github.com/03PIE-Eve/Loom/pull/131/checks)。

## M3-07 补充验证

以主线 `86c45500` 为基线，工作台 2.2.0、契约 9 不变。以下记录分开核对。正式长稳计量 **0 分钟、0 次导出**，M3-07 A、B 均待验。未执行 LLM 相关测试。

### Windows 同进程强化

[五小时作业 50288868956](https://github.com/03PIE-Eve/Loom/actions/runs/50288868956)使用 `29e83ac6` 和[锁定的三个角色](#正式角色历史输入)。按[预先确定的门槛](runtime-soak.md#五小时强化测试)判定为 **未通过**。作业失败发生在退出后的资源复核。正式长稳仍暂缓，保留本次原始证据。

| 核对项 | 实测及结论 |
| --- | --- |
| 连续运行 | Windows Server 2022 x64，2026-12-18 12:09:12 至 17:09:17 UTC。宿主 PID 3948、监测 PID 7020。301 份快照，宿主单调时钟、独立秒表、UTC 分别经过 18,005,059、18,005,051、18,005,308 毫秒。各拍计划偏差和相邻间隔偏差均小于 6 秒。 |
| 业务与退出 | 三角色各 10 次停启，30 次唯一导出，草稿、实例、模块、制品和退出回执一致。窗口 27、租约 5、绑定 19。同角色静止点的可达 QObject 数与预热末轮相同。退出码 0。 |
| 资源 | 预热后每小时私有字节中位数折合 **48.71 → 53.34 → 60.37 → 66.38 MiB**。首末中位数净增 18,526,208 字节（17.67 MiB），低于 32 MiB，但四窗严格递增。句柄和线程中位数分别恒为 406、7。 |
| 原件复核 | `source-integration-evidence/soak-stress/samples.jsonl` 的 SHA-256 为 `4d7f27ace3637215129e88cc79c876e62b800607563b6d64bd2881c5c041693a`。按强化模式复算时以 `privateBytes 持续增长` 退出 1。冒烟和正式模式均拒绝这组记录。 |

第 60 至 300 分钟两个端点相差 24,688 KiB。按每分钟与上一分钟的差分求和，桌面轮换的 8 分钟合计 +20,756 KiB（84.1%），日志 +864 KiB，管理器 +2,292 KiB，其余 216 分钟 +776 KiB。最大的 8 个单分钟增量都在桌面重挂时出现。排除全部轮换分钟后，四窗中位数仍依次升高。这一分组说明增长集中在哪些时间段，单凭进程私有字节无法断定内存泄漏。

### 桌面重挂对照

[独立短测 50346636211](https://github.com/03PIE-Eve/Loom/actions/runs/50346636211)使用正式 2.2.0 安装副本和[单独的诊断探针](https://github.com/03PIE-Eve/Loom/blob/dfbdf532450b1cd450b3ead7f5ad70c65a585036a4d9fed351274fa118c67053/tests/soak/workbench.cpp)。每组新建进程与工作区，编辑并导出 30 次，每轮处理 2 秒事件，末轮再静置 30 秒。比较起点至静置后的私有字节差，按 Qt 应用字体 ID 0 至 127 统计有效的 `ElaAwesome` 注册。每组实测一次。该对照与上方源码联装的制品和时间间隔不同，数据不合并。

| 其余操作 | PID | 私有内存净增 | 字体注册数 |
| --- | ---: | ---: | ---: |
| 不轮换 | 7316 | 2.05 MiB | 1 → 1 |
| 只重挂日志 | 2408 | 2.54 MiB | 1 → 1 |
| 只重挂管理器 | 4500 | 8.15 MiB | 1 → 1 |
| 只重挂桌面 | 7364 | 69.16 MiB | 1 → 31 |
| 重挂桌面并清空 Qt 图片缓存 | 4828 | 70.83 MiB | 1 → 31 |
| 不轮换，单独重复注册同一字体 | 7820 | 13.19 MiB | 1 → 31 |

桌面每次重挂后都新增一个字体 ID。对照[桌面构造](https://github.com/03PIE-Eve/Loom-Desktop-Ela/blob/7b7c2cd48cf80067be21a731204f059e3aa62f48/pages.cpp#L1120-L1128)和[初始化逻辑](https://github.com/03PIE-Eve/Loom-Desktop-Ela/blob/7b7c2cd48cf80067be21a731204f059e3aa62f48/third_party/ela/ElaWidgetTools/ElaApplication.cpp#L85-L103)，初始化每次调用 `addApplicationFont`。单独注册字体未复现桌面组的全部增量，清空图片缓存也未消除增长。

### 桌面资源修复与复验

[桌面修复 PR #14](https://github.com/03PIE-Eve/Loom-Desktop-Ela/pull/14) 保持工作台契约 9。首版 [Desktop-Ela ebc26fee](https://github.com/03PIE-Eve/Loom-Desktop-Ela/commit/ebc26feea6b8a2ee1fb8c31e634666d7f85afd25) 按 QApplication 复用初始化标记，状态栏接管绘制样式。[Windows 构建 50417306457](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50417306457) 通过 194 项检查，包括六轮开关窗口。控件级试验又在滚动条、输入框和菜单栏发现未释放的对象，后续版本单独验证。

- 每个对照组使用新进程和新工作区。沿用上轮的 30 次编辑和唯一导出、每轮 2 秒事件处理和末尾静置 30 秒。核对实载模块、目标与非目标实例、业务回执和正常退出。
- 五个常规组的符号字体均须保持 1 个注册。单独重复注册字体的正对照仍应为 1 → 31。另查桌面组与清空图片缓存组的增长是否收敛，核对样式和动画是否随窗口释放。
- 在 Windows 上记录默认进程堆的活动块与字节数，按大小分组复算。另用独立诊断进程在桌面离线时按构造栈配对 Qt 对象的创建和销毁。两项观测都不覆盖进程的全部分配，不能互相替代。诊断探针不进入发行包和五小时作业。
- 桌面回归和六组短测通过后，使用同一桌面修订和上轮的日志、管理器修订重新执行[五小时强化](runtime-soak.md#五小时强化测试)。时长、资源和退出条件保持不变，正式长稳与 LLM 项继续暂缓。

#### 分阶段定位

先在 Linux Qt 5.15.2 offscreen 下拆开控件验证。覆盖带与不带父级样式表、反向滚动、标签移除和忙碌期间销毁。进度与标签的 48 个独立进程中，原实现观察到的 176 个目标动画均在控件关闭后存活，修复实现的 176 个目标动画全部析构。这个实验只统计指定动画。

Windows 的[独立探针](https://github.com/03PIE-Eve/Loom/blob/610e707f516e16d05e17dd658cfe350907488f82f6e8233cec8d7ac379184c44/tests/soak/qt_counts.hpp)从首次装配完成后开始，配对 GUI 线程上构造栈含桌面 DLL 的 QObject。首轮离线检查不含初装对象。共停启 12 次，离线后处理 300 毫秒事件，最后关闭再等 1 秒。用 MSVC 链接映射定位构造路径，相同机器码合并可能影响具体函数名，结合源码和控件实验核对。

| 桌面修订和 Windows 回归 | 每轮新增存活 | 关闭后仍存活 | 定位与处理 |
| --- | ---: | ---: | --- |
| [ebc26fee · 194/194](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50417306457) | 250 | [3,000](https://github.com/03PIE-Eve/Loom/actions/runs/50419753570) | 字体稳定，74 个滚动条各留下动画、样式及基样式，输入框和菜单栏另有 12 个样式对象。 |
| [c582d03d · 195/195](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50418637372) | 16 | [192](https://github.com/03PIE-Eve/Loom/actions/runs/50419735497) | 滚动条持有可复用动画与样式。输入框和菜单栏先绑定实际样式再继承窗口样式表。剩余 7 个进度条动画、2 个进度环动画、5 个标签滚动动画和 2 个复选框样式对象。 |
| [24b7fb18 · 196/196](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50421037820) | 0 | [0](https://github.com/03PIE-Eve/Loom/actions/runs/50421047258) | 进度与标签控件的私有对象释放独占动画，扩展复选框持有自己的样式。跟踪到 47,160 次创建与 47,160 次销毁，全部离线点和最终关闭均无残留。 |
| [0a64e223 · 198/198](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50424809828) | 0 | [0](https://github.com/03PIE-Eve/Loom/actions/runs/50424818625) | 同色同尺寸的头像、占位图和状态符号复用原图。核对缩放、明暗色、透明度和淘汰重绘。 |
| [3f397687 · 198/198](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50426180692) | 0 | [0](https://github.com/03PIE-Eve/Loom/actions/runs/50426189877) | 窗口与实例灯主动断开自己的主题连接，滚动条析构不再触发样式表重算，复用实例灯原图。跟踪到的 46,198 次创建与销毁全部配对，其他接收者仍能收到主题通知。 |

[首版六组](https://github.com/03PIE-Eve/Loom/actions/runs/50417419616)中，桌面组静置后私有内存净增 58.64 MiB，默认堆活动块净增 563,567 个、40.11 MiB。[第二版六组](https://github.com/03PIE-Eve/Loom/actions/runs/50418647130)分别为 24.86 MiB、63,909 个、7.94 MiB。两个版本均未用来执行五小时复验。一次首版诊断在原生窗口用例超时，另两次独立跟踪探针因缺少函数声明编译失败。原超时和验收标准未调整，表中采用成功重跑的完整记录。

#### 24b7fb18 的六组独立对照

[第三版短测 50421044435](https://github.com/03PIE-Eve/Loom/actions/runs/50421044435)从正式 2.2.0 安装副本保留宿主、日志和管理器，用公开 SDK 2.2.0 构建候选桌面，按契约 9 重新装配。实载模块和归档摘要、180 个导出文件、实例变化、字体与六次退出均通过。每组各测一次，表中增量为静置末值减起点。

| 组别 | PID | 字体 | 私有内存 MiB | 默认堆活动 MiB | 活动块数 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 仅编辑导出 | 2360 | 1 → 1 | +2.00 | +1.31 | +8,597 |
| 日志 | 832 | 1 → 1 | +2.55 | +1.27 | +8,513 |
| 管理器 | 4016 | 1 → 1 | +4.96 | +4.05 | +20,019 |
| 桌面 | 3404 | 1 → 1 | +15.89 | +7.33 | +53,922 |
| 桌面并清图片缓存 | 4084 | 1 → 1 | +14.73 | +4.32 | +41,294 |
| 仅重复注册字体 | 5544 | 1 → 31 | +12.97 | +12.28 | +8,833 |

桌面和管理器的末十轮活动字节均逐轮上升。[另用三个进程延长到 120 轮](https://github.com/03PIE-Eve/Loom/actions/runs/50421203715)，每轮处理 1 秒事件，末尾静置 30 秒。360 个文件、业务与退出均通过。第 80 至 120 轮默认堆活动量，桌面每轮平均增加 168.7 KiB，管理器增加 64.2 KiB，仅编辑组增加 8.4 KiB。据此继续做堆栈差分。该诊断与六组短测分开，均不计入正式长稳。

#### 用户堆分配栈

另用 Windows x64 UMDH 比较[第三版](https://github.com/03PIE-Eve/Loom/actions/runs/50424641764)与[第五版](https://github.com/03PIE-Eve/Loom/actions/runs/50426253830)。每版两个独立进程，分别重挂桌面、管理器各 8 次。在第 1、4、8 次角色离线时采集。用有符号的差分记录已释放的分配。以下为第 4 到第 8 次之间按特征栈归类的净请求字节，含正负变化。符号可能受内联和相同代码合并影响。仅覆盖有可用栈的分配。

| 离线角色与栈特征 | 第三版 | 第五版 |
| --- | ---: | ---: |
| 桌面 · ElaIcon 生成图标 | +224,320 | −1,260 |
| 桌面 · QObjectPrivate::connectImpl | +202,752 | +4,608 |
| 桌面 · 滚动条析构时重算样式 | +150,516 | 0 |
| 管理器 · ElaIcon 生成图标 | +152,584 | 0 |
| 管理器 · QObjectPrivate::connectImpl | +21,120 | +384 |

两次初步跟踪因栈记录开销触发了 15 秒操作超时。完整的两次跟踪都只对单独的 UMDH 进程预留 120 秒，未用于计时验收。六组对照和五小时强化均不启用 UMDH，原超时与门槛保持不变。仍能看到日志记录、标题栏后备图标和编辑器样式分配。保留[有焦点编辑器的析构保护](https://github.com/03PIE-Eve/Loom-Desktop-Ela/blob/3f397687eeda4aaa390694ab5090be17bef23438/docs/editor-lifetime.md)，不据此宣称所有堆分配已归零。

#### 五小时复验前的六组对照

[第四版](https://github.com/03PIE-Eve/Loom/actions/runs/50424816091)桌面组的活动堆净增降至 4.69 MiB，私有内存净增 20.12 MiB。[第五版六组](https://github.com/03PIE-Eve/Loom/actions/runs/50426187484)使用桌面 `3f397687`，与第三版同口径。180 个导出逐字节复核通过。各组进程、实载模块、角色实例、窗口、可达对象、租约、绑定和退出均符合预期。常规组没有重复注册字体，正对照仍能检出 30 次新增。下表为静置后相对起点的变化。

| 组别 | PID | 字体 | 私有内存 MiB | 默认堆活动 MiB | 活动块数 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 仅编辑导出 | 1352 | 1 → 1 | +1.25 | +0.08 | +1,228 |
| 日志 | 1480 | 1 → 1 | +1.56 | +0.02 | +843 |
| 管理器 | 3692 | 1 → 1 | +2.36 | +1.54 | +6,991 |
| 桌面 | 5416 | 1 → 1 | +20.18 | +2.32 | +14,731 |
| 桌面并清图片缓存 | 7568 | 1 → 1 | +22.98 | +2.09 | +13,858 |
| 仅重复注册字体 | 6624 | 1 → 31 | +11.87 | +11.04 | +1,429 |

另有[第四版 120 轮](https://github.com/03PIE-Eve/Loom/actions/runs/50424848760)和[第五版 120 轮](https://github.com/03PIE-Eve/Loom/actions/runs/50426213777)两次追加对照。第 80 至 120 轮桌面组活动堆平均每轮增量按第三、四、五版为 168.7、103.8、31.3 KiB，管理器为 64.2、16.7、7.3 KiB。第五版桌面组私有内存第 110 至 120 轮回落 100 KiB。私有提交量受堆保留和缓存影响，与活动堆增量并不同步。短测通过，后段仍有活动分配，按原规则单独判定五小时趋势。

### 修复后的五小时强化

[复验作业 50428170023](https://github.com/03PIE-Eve/Loom/actions/runs/50428170023)锁定 Loom `28ee53a9` 与[桌面 3f397687](https://github.com/03PIE-Eve/Loom-Desktop-Ela/commit/3f397687eeda4aaa390694ab5090be17bef23438)，日志和管理器沿用[首次强化的修订](#正式角色历史输入)。按源码联装重新构建并锁定整轮制品。与短测共享桌面提交，构建产物单独核验。**五小时已跑满，业务与退出通过，资源趋势未通过。** 作业在宿主正常退出后按原门槛返回失败。此次强化不计入正式长稳。

| 检查 | 实测与判定 |
| --- | --- |
| 前置回归 | SDK 72 项、容量 1 项、换版恢复 3 × 100 次均通过。日志、管理器、桌面、平台分别通过 11、7、198、27 项。三轮冒烟与强化的制品摘要一致，进程独立。 |
| 连续性 | 2026-12-19 02:22:19.083 至 07:22:24.253 UTC。宿主 PID 2512，监测 PID 2404。起点加 300 份分钟快照，三种时钟均满 5 小时，预热后均满 4 小时。最大计划偏差 5.170 秒，最大相邻间隔误差 5.080 秒。 |
| 业务与退出 | 桌面、日志、管理器各停启 10 次，30 个唯一文件逐字节验证。预热后按角色核对窗口 27、租约 5、绑定 19，可达对象分别为 1,942、1,941、1,941。宿主关闭屏障完成，退出码 0。 |
| 资源 | 预热后四个小时的私有内存中位数为 **28.23 → 28.47 → 28.76 → 30.94 MiB**。首末中位数净增 2,840,576 字节（2.71 MiB），低于 32 MiB 上限，仍触发四窗严格递增规则。句柄与线程中位数分别恒为 406、7。 |
| 原件 | `source-integration-evidence/soak-stress/samples.jsonl` 的 SHA-256 为 `2de5dc6005c41e5f1c0dc26bd74bde194066b30f618e8499b030762a465ec169`。Windows 的复核报告与 Linux 常规模式、优化模式复核的 JSON 内容一致。首次强化时的复核脚本也以 `privateBytes 持续增长` 退出 1。冒烟与正式计量模式均拒绝这组记录。 |

与首次强化相比，首末中位数差从 17.67 降到 2.71 MiB，减少 84.7%。两次使用独立运行器，此差值不能单独归因于某一处修改。第 60 到 300 分钟私有内存端点相差 3,692 KiB。按相邻快照差分，桌面、日志、管理器各 8 个重挂分钟分别合计 +3,520、+560、+2,376 KiB，其余 216 分钟合计 −2,764 KiB。去掉轮换分钟再算，四窗中位数仍严格上升。

第 220 和 280 分钟重挂桌面时分别增加 3,424 和 2,368 KiB，第 250 分钟重挂桌面时回落 2,164 KiB。分组反映变化时间，不能从私有提交量推断每次都遗失了同等字节的对象。后续在独立诊断进程中复核活动分配、缓存与堆保留，结果如下。

### 重挂分配栈与中断样本

以下为合并前最后一轮修复的证据。Loom `9d57cacf` 在 Qt 资源守卫析构时撤回自身的退出订阅，仍在使用的资源继续响应应用退出。桌面 `ddc3fd71` 在样式有效时清焦，保留同步夺回焦点的保护，复用缺省原图并撤回窗口订阅。移除卡片时批量替换布局，保留其他卡片及顺序。未改第三方源码、日志容量或进程堆策略。

[原分配栈](https://github.com/03PIE-Eve/Loom/actions/runs/50426253830)和[修复后分配栈](https://github.com/03PIE-Eve/Loom/actions/runs/50466436814)均在第 1、4、8 次离线采集。第 4 至 8 次之间，桌面编辑器析构涉及的样式解析、缺省图标与信号连接分别从 +39,328、+31,184、+4,608 B 降到 0。样式项含 QTextDocument 路径上进入解析器的 7,376 B。管理器卡片几何表和退出连接分别从 +440、+384 B 降到 0。管理器剩余请求字节净增 142,272 B，其中日志和输出显示 142,080 B、离线消息 192 B。结论限这些调用点和观测区间。

[两版五组对照](https://github.com/03PIE-Eve/Loom/actions/runs/50467555109)的加速阶段完成 600 次导出，单独重挂桌面 20 次的活动堆增量由 2,047.1 降至 1,555.1 KiB。只在有效样本结束后请求回收，修复组私有内存回落 848 KiB。等间隔阶段十个进程共同覆盖到第 28 分钟。修复后仅重挂桌面组第 11 分钟相对第 10 分钟停用前，私有内存增加 2,184 KiB，默认堆活动块和空闲块分别增加 54.4 和 1,644.0 KiB。堆保留可以解释部分增长，单次重挂无法排除长期泄漏。

[原探针强化](https://github.com/03PIE-Eve/Loom/actions/runs/50466610129)于第 25 分钟中断，26 份样本中私有内存由 22.09 到 23.68 MiB，桌面与日志各重挂一次，两个导出已核对。没有完整预热、管理器轮换或正常退出回执。[分配栈作业](https://github.com/03PIE-Eve/Loom/actions/runs/50466614605)的桌面与管理器组均到第 42 分钟，尚未达到首次抓栈时间。三项作业均按要求取消。保留早一版五小时失败结论，无法据此推算新版五小时增长量。

### 发行版演练与工具回归

- [一键入口](runtime-soak.md#正式发行版的一键入口)通过 `-Tag` 选择已核实的发行标签，默认只预检。[Windows 发行版演练 50290453292](https://github.com/03PIE-Eve/Loom/actions/runs/50290453292)使用正式安装器和新装回执。在单独的演练分支运行与 `b1e591bf` 相同的工具，从发行标签 `v2.2.0` 构建探针。缺失 Core DLL、改动 `system` 两种情况均在启动前拒绝。完整安装预检通过，PID 3016 下三次停启、三次导出、4 份快照和正常退出均已复核。9 份本地运行库的摘要前后一致。
- [新版入口复验 50347000865](https://github.com/03PIE-Eve/Loom/actions/runs/50347000865)使用与 `daf6a90d` 相同的脚本。再次用正式安装器演练通过，另在 Windows 用 `python -O` 复核原始五小时样本。拒绝原因、三项资源曲线、轮换分钟增量和时长均与 Linux 独立复算一致。复核作业通过表示工具正确拒绝了该组样本。
- [工具分支联装 50290827191](https://github.com/03PIE-Eve/Loom/actions/runs/50290827191)使用 `b1e591bf`。SDK 72 项、容量 1 项、三种换版恢复各 100 次、日志 11 项、管理器 7 项、桌面 193 项、平台 27 项及三轮冒烟通过。私有安装包新装 6 步、托管升级 9 步均通过，回退后实载三个 DLL 与正式版一致。本轮未发行新包。
- 下载后核对归档摘要、角色锁、安装器和恢复回执。冒烟不能通过正式档复核。PowerShell 在 SHA-1 和 SHA-256 两种临时仓库中均通过预检及拒绝用例。Python 通过 38 项离线测试，其中 8 项长稳测试在优化模式下再次通过。正式档的完整时间序列只用合成记录检查判定逻辑。

### Linux Core 压力测试

使用 Debian 13 x86-64、GCC 14.2.0、静态 Core。复跑方法见[强化参数](runtime-soak.md#linux-core-压力测试)。默认 CTest 轮数和故障保留清单未改。

| 场景 | 结果 |
| --- | --- |
| 生命周期 | 200 个种子各 5,000 步，每个种子用两个独立进程重放。分支 `b1e591bf` 和独立基线各跑 Debug、ASan＋UBSan＋LSan 两种构建，四组各 200 万步，共 800 万步。每个种子的轨迹逐字节一致，末行均为 `finish steps=5000 retained=0`。 |
| 故障与恢复 | 5 个确定性闸门各 1,000 轮。另对 10 种恢复和故障场景各启动 100 次，均正常退出。 |
| 资源 | 更新、注入、启停各 100,000 轮。每组 1,000 条运行采样及 1 条关闭采样，共 3,003 条。三组运行中 ASan 当前分配量分别恒为 89,870、86,380、81,692 字节。关闭时九类资源均归零，启动与清理次数一致。 |
| 全量回归 | Debug 511/511。独立基线插桩回归 465 项无诊断，46 项按[已有保留清单](p1-memory.md#m3-04-资源曲线与逐例复核)逐项匹配，共 3,831 个对象、493,649 字节。303 条默认资源读数与主线一致。 |

独立基线使用临时测试副本放大轮数，再用分支的显式参数复跑。两组故障输出和三份资源曲线逐字节相同。故障保留量是跨进程合计。默认、完整回溯与主线 CI 得到的分配栈分组数分别为 3,355、3,471 和 3,480。逐例核对对象、字节、控制块、直接及间接保留量，未把栈分组视为相同。

## 合并 136 后的回归

2026-12-19 先合并[桌面 #14](https://github.com/03PIE-Eve/Loom-Desktop-Ela/pull/14) 至 [5dadd5db](https://github.com/03PIE-Eve/Loom-Desktop-Ela/commit/5dadd5db7ff44d194f9a9b89989dc2a8fc5fc6a7)，再合并 [Loom #136](https://github.com/03PIE-Eve/Loom/pull/136) 至 [a0123e32](https://github.com/03PIE-Eve/Loom/commit/a0123e3223fd35ca427d8bb7476a7209c10ee5bc61504f799ca4dc19743980c1)。两仓合并文件树分别与 `ddc3fd71`、`9d57cacf` 一致。相对 `sdk-v2.2.0`，契约、公共头、SDK 测试接口、Core 与 Module 源码无变化，Qt 实现只增加资源守卫的退出订阅清理。工作台 2.2.0、SDK 1.0.0、契约 9 保持不变。

| 检查 | 主线复核 |
| --- | --- |
| [源码回归](https://github.com/03PIE-Eve/Loom/actions/runs/50471742711) | GCC、MSVC 和本地 GCC Debug 各 511/511，无跳过，清单一致。MSVC 安装树 1/1。两端各 20 个种子，统一换行后轨迹一致。本地 100 个种子各重放两遍，每遍 1,000 步，与 #132 逐字节一致。 |
| 对象与资源 | Linux Qt 5.15.2 资源测试 15/15，覆盖守卫先行销毁和应用退出。Core 插桩 465 项正常退出，46 项故障保留符合逐项预算。303 行资源读数及保留清单与 SDK 交付批次一致。 |
| 离线工具 | 采集、基准、可靠性、内存、发布五组共 38/38，优化模式另验采集复核器 8/8。PowerShell 预检和拒绝用例通过，三个正式角色的 8 个内容不符的 DLL 副本全部被拒绝。 |
| [桌面独立构建](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50471761890) | 以正式 SDK 构建主线桌面，199/199，清单与合并前一致。复核包清单和 DLL 摘要。详见[桌面所有权记录](https://github.com/03PIE-Eve/Loom-Desktop-Ela/blob/d91f0ddaa1360771b99b1d0db247e919b1ab992e/docs/desktop-lifetime.md#合并后的主线验证)。 |
| [Windows 安装 SDK](https://github.com/03PIE-Eve/Loom/actions/runs/50471742770) | 72/72。核对 75 个头文件、27 个导出目标、3 个 DLL 和随包指南。主线 SDK 的 SHA-256 为 `ebcef7d48d1af2db7b5fa2dc5016c14ee67cbd4c688cfa97b9ff2593135c0911`。 |
| [四仓源码联装](https://github.com/03PIE-Eve/Loom/actions/runs/50471763798) | [固定三个角色](#复跑与交接)另建 SDK，72/72，容量 1/1，三个原生模块恢复场景各 100 次。日志 11/11、扩展管理器 7/7、桌面 199/199、平台 27/27。联装 SDK 的 SHA-256 为 `1536d52dbec6c4bdc67728478009011359e89481ed3aeb49be46dec294d719ae`。 |

同批联装的 PID 3532 完成桌面、日志、管理器各一轮停启，核对 4 份快照、3 次唯一导出与正常退出。对照检查拒绝把主线桌面 DLL 放入正式 2.2.0 包的组合，也拒绝把冒烟样本计作正式长稳。隔离账户用正式 2.2.0 和私有演练版 2.2.1 完成新装 6 步、托管升级 9 步。损坏检测、修复、卸载保留用户数据、阻止直接降级及配套回退均通过。回退后实际加载的三个 DLL 摘要与正式包逐一相符。

合并 #136 时未启动五小时强化、正式 25 小时长稳或 LLM 测试。该轮私有安装器未发布。合并前的[中断样本](#重挂分配栈与中断样本)没有计入验收。按受测提交及更新后的计划复核，M3-09 均为 `hold`，仍缺 6 条前置断言及 M3-09 A。

## 合并 132 后的回归

[PR #132](https://github.com/03PIE-Eve/Loom/pull/132) 于 2026-12-18 合入 `main`，合并提交 [3d2ff5bd](https://github.com/03PIE-Eve/Loom/commit/3d2ff5bd69d5db9d2ea2c64e50a75b0a150e680103d8f2e11f76bb3a01d0b650) 的文件树与通过检查的 `20463f58` 一致。相对第一父提交 `a6251155` 只改长稳预检、离线复核、测试和说明。与 `sdk-v2.2.0` 比较，契约、Core、模块实现、SDK 公开头与测试头均无变化。工作台保持 2.2.0、契约 **9**。

| 检查 | 复核结果 |
| --- | --- |
| 本地干净构建 | GCC Debug 511/511。100 个种子各跑两遍，每遍 1,000 步，解压后与 #131 的 100 条轨迹逐字节一致。 |
| [主线源码](https://github.com/03PIE-Eve/Loom/actions/runs/50279549468) | GCC 和 MSVC 各 511/511，无跳过，测试清单与本地一致。MSVC 独立安装树 1/1。两端各 20 个种子、每个 200 步、各跑两遍，统一换行后轨迹相同。 |
| 同作业内存复核 | 465 项正常退出，46 项故障保留符合逐例预算。3,480 组栈、3,831 个对象、493,649 字节。保留清单与 303 行资源读数均与 [SDK 交付批次](https://github.com/03PIE-Eve/Loom/actions/runs/50217116119)逐字节一致。 |
| [Windows 安装 SDK](https://github.com/03PIE-Eve/Loom/actions/runs/50279549525) | 72/72。复核 75 个头文件、27 个导出目标、3 个 DLL 与随包指南。主线重建的 ZIP 含 #131 的两个新示例，SHA-256 为 `cdc1f6e26c87d738f065e0cc7855bcbc07edfe37b26a9df6a92333b279dfc7f6`。 |
| [四仓联装](https://github.com/03PIE-Eve/Loom/actions/runs/50279550083) | 按[三角色提交](#正式角色历史输入)另建 SDK，72/72，三个原生模块恢复场景各 100 次，容量 1/1。日志 11/11、扩展管理器 7/7、桌面 193/193、平台 27/27。联装 SDK 的 SHA-256 为 `6c07207b87af20493ce319ccb56e6d48c0166ce1e9a8f6f2f9d34d1d29920c61`。 |
| 离线检查 | 长稳、基准、可靠性、内存、发布五组共 35/35。用 `python -O` 重跑长稳复核器 5/5。[三角色预检](runtime-soak.md#本轮短测)拒绝全部 8 个内容不符的副本。 |

联装作业还在隔离账户用正式 2.2.0 和私有 2.2.1 演练全新安装 6 步、托管升级 9 步。损坏检测、修复、保留用户数据、阻止直接降级和配套回退均通过。回退加载的三个 DLL 均与正式 2.2.0 包匹配。复算五份 JUnit、角色归档和联装回执后，分别按合并时和补充证据后的计划复核，均为 `hold`。仍缺 6 条前置断言及 M3-09 A。

[M0-03 A](runtime-consumer-review.md#契约-9-试点复验)核对三个试点的调用方行为。[M1-09 A](runtime-consumer-review.md#正式-sdk-外部工程复验)单独使用已发布的 SDK ZIP，记录首次构建、依赖变化、实际装载的 DLL 与退出码。两项技术复验已完成，人工环节本轮跳过。未执行 LLM 测试，未更改发行制品或标签。

## 合并 131 后的回归

[PR #131](https://github.com/03PIE-Eve/Loom/pull/131) 合入 `main` 的提交为 [e4106625](https://github.com/03PIE-Eve/Loom/commit/e41066254691442be3c143dfdf828f81cf9eb57224fc475737b8069df96cf922)。第一父提交为 `6b506366`，第二父提交为 `631ed8e2`，合并文件树与第二父提交一致。对比 `sdk-v2.2.0`，`contracts`、公开头、测试头、Core 和模块 ABI 实现无差异。保留工作台契约 **9**、PluginRuntime SDK 1.0.0、Native C ABI 1.0 及 Qt 上下文 2。以下各组存在重叠，分别计数。

| 来源 | 结果 |
| --- | --- |
| 本地干净构建 | GCC 14.2 Debug 511/511，无跳过。另对 100 个种子各执行两遍、每遍 1,000 步，解压后逐条复现 [SDK 交付时的 100 份轨迹](https://github.com/03PIE-Eve/Loom/actions/runs/50217116119)。 |
| [主线源码检查](https://github.com/03PIE-Eve/Loom/actions/runs/50258902885) | GCC、MSVC 各 511/511，MSVC 无 Qt 安装树 1/1。两端各 20 个种子、每个 200 步、重复两遍，统一换行后逐行相同。 |
| 同作业内存组 | 465 项正常退出，46 项按故障预算非零退出，复算 3,480 组栈、3,831 个对象和 493,649 字节。更新、注入、停止各 10,000 轮。303 行资源曲线和逐例保留记录均与 SDK 交付批次逐字节相同。 |
| [主线 Windows SDK](https://github.com/03PIE-Eve/Loom/actions/runs/50258902936) | Windows Server 2022 x64、Qt 5.15.2、MSVC 19.44.35222.0。72/72，含动态子树和外部消费。复核 SDK 75 个头、27 个目标、3 个 DLL。使用本次 SDK 头和主线 ABI 代码在 Linux 另跑 5 组 C11 协商，正常与扩展表均通过，主版本、短表和必选能力错误均在创建前拒绝。 |
| [性能作业](https://github.com/03PIE-Eve/Loom/actions/runs/50259045052) | [同程序校准与跨版本比较](runtime-performance.md#契约-9-主线比较)通过。默认 51 项无退化超限。启用 8 个监听者后 1,000 次同步发送的额外开销单列。 |

**第一次完整联装未通过。** [作业 50259081572](https://github.com/03PIE-Eve/Loom/actions/runs/50259081572)通过 SDK 72/72、模块恢复 3 × 100 和容量 1/1。日志、扩展管理器、桌面分别 11/11、7/7、193/193。平台 26/27，`sdk.installed_qt_consumer` 在编译外部工程前因 SDK 指南链接失效退出。后续四仓回执检查、长稳冒烟和升级演练均未启动。

[修正 #133](https://github.com/03PIE-Eve/Loom/pull/133)只改 SDK 指南两行。`extensions.md` 从平台服务指引引入，`runtime-experiments.md` 从 #131 引入，两份文件都没有分发。改为直接链接服务发行页与随包的两个示例源码。复用 [原 CMake 校验](../tests/sdk/installed_consumer.cmake.in)在首次作业 ZIP 中复现失败，替换指南后通过。独立检查正式 2.2.0 ZIP 也通过。原失败记录保留，复测从头重建。

**修正后主线。** [e48a16f7](https://github.com/03PIE-Eve/Loom/commit/e48a16f79b9b4229eb79cdf12ff991e1702d029e69083f6d5af25ffd6475eb83) 的[源码复跑](https://github.com/03PIE-Eve/Loom/actions/runs/50264977209)通过 GCC、MSVC 各 511/511 和独立安装 1/1。与首轮比对，40 份解压后的轨迹、资源曲线和故障保留记录均一致。两个提交之间只有指南差异，沿用前述同机性能原表。

[Windows 完整复测](https://github.com/03PIE-Eve/Loom/actions/runs/50264979004)固定三个角色的正式 2.2.0 源码提交，以同轮主线 SDK 重建。下表为这次联装的归档，不替代[正式发行的三个附件](workbench-2.2-release.md#发行输入)。

| 角色 | 源码提交 | 重建包 SHA-256 |
| --- | --- | --- |
| runtime-logs | `038ec1fdc665481a7ddc4b9bf9f8f5c2d0fea877` | `84adc783c06096fb8ada4be575172e6e30c05e45fa0eb875b1a914189c253194` |
| workspace-extensions | `3d6cba09f387a37286335547aec7f1245f1b02ff` | `58af1cf6f80cf72ef22c244661099d405545b2a072072792699f767b9d01be84` |
| desktop | `7b7c2cd48cf80067be21a731204f059e3aa62f48` | `480b374f876ac9bcb6c25f0d557417a297b232c4fb5e5ef4a774407f6e54c7fc` |

- 安装 SDK 72/72，三个原生模块恢复场景各 100 次，容量 1/1。日志 11/11、扩展管理器 7/7、桌面 193/193、平台 27/27。原失败项 `sdk.installed_qt_consumer` 通过。五份 JUnit、SDK 及角色包与四仓回执相符。核对 4 次编辑、16 字节唯一导出、冷重开、同一后台实例 100 轮重挂、同一映像 1,000 次启停和 64 槽边界。
- 三轮角色停启与导出只计冒烟。独立账户使用 2.2.0 正式基线和私有 2.2.1 演练安装器，核对全新安装 6 步与托管升级 9 步。损坏检测、修复、保留用户数据、禁止直接降级和配套回退均通过。回退后三个实际加载的 DLL 均与正式 2.2.0 匹配。未发布演练制品。
- [M0-02 A 证据索引](runtime-baseline.md#契约-9-复验证据)与 [M3-03 B 计时](runtime-performance.md#契约-9-主线比较)补齐。作业内的 `review.json` 读取当时未更新的计划，保留其原始判定。按更新后的清单复核仍为 `hold`，剩余 6 条前置断言和最终签核。

[消费者补验](runtime-consumer-review.md#合并后的消费者复验)覆盖平台权限与观察、Loader 和外部 SDK 工程。实际维护者评审及独立开发者复现仍待记录。未传入 AI 仓修订，未启动模型测试。发行包及其标签均未改变。

复查私有演练时，先用 `private-upgrade/inputs.json` 中的 `baselineSha256` 对照[正式 2.2.0 安装器](workbench-2.2-release.md)。后继安装器 SHA-256 为 `8c7736b92de26f952ce814284a1973d8109f05d0856f9843714dbc155c5fff7a`。全新安装、托管升级两份 `recovery.json` 的 SHA-256 分别为 `85e27cf2920f92d03880a8cc1997c045796491aff05f7045e6ddedc49bde6bcf`、`8795198a74a642393f271d880f87ccfe74807921a2c42010f6903b19ccbe2902`。

## 主线合并与回归

本节记录首次交付和契约切换。当前主线见[合并 131 后的回归](#合并-131-后的回归)。

2026-12-18，按依赖顺序将下列 PR 合入 `main`，保留原提交。每次合并的第一父提交均为上一步主线，第二父提交为该 PR 的分支顶端。逐次比对文件树，均与通过保护检查的分支相同。表中各次主线推送的两个工作流均通过。

| PR | 变更 | 合并提交 | 主线源码 | Windows SDK |
| --- | --- | --- | --- | --- |
| [#120](https://github.com/03PIE-Eve/Loom/pull/120) | M0、M1 | [`1bbc02b8`](https://github.com/03PIE-Eve/Loom/commit/1bbc02b887f3127a6c68d722df34d366ccd2a8d136281a02e712b33d51f98260) | [50212804376](https://github.com/03PIE-Eve/Loom/actions/runs/50212804376) | [50212804544](https://github.com/03PIE-Eve/Loom/actions/runs/50212804544) |
| [#121](https://github.com/03PIE-Eve/Loom/pull/121) | M2-01 至 M2-03 | [`63315e44`](https://github.com/03PIE-Eve/Loom/commit/63315e44ba2637cea4cce6ee03ceaf7e2f5cdcd37a357c57510426fc6466a489) | [50213834658](https://github.com/03PIE-Eve/Loom/actions/runs/50213834658) | [50213834857](https://github.com/03PIE-Eve/Loom/actions/runs/50213834857) |
| [#122](https://github.com/03PIE-Eve/Loom/pull/122) | M2-04 至 M2-06 | [`190fb01b`](https://github.com/03PIE-Eve/Loom/commit/190fb01b9ddeea1700ab507b95a0ef1c6da6cfcd0e3854999f549dd2b821ad12) | [50214623516](https://github.com/03PIE-Eve/Loom/actions/runs/50214623516) | [50214623554](https://github.com/03PIE-Eve/Loom/actions/runs/50214623554) |
| [#123](https://github.com/03PIE-Eve/Loom/pull/123) | M3-01、M3-02 | [`ff9ae5c7`](https://github.com/03PIE-Eve/Loom/commit/ff9ae5c78a431e5747da63ad55fde7703169fedba01fe05e9e83b3f806aec10e) | [50215422372](https://github.com/03PIE-Eve/Loom/actions/runs/50215422372) | [50215422400](https://github.com/03PIE-Eve/Loom/actions/runs/50215422400) |
| [#124](https://github.com/03PIE-Eve/Loom/pull/124) | M3-03 至 M3-09 | [`8e6047ae`](https://github.com/03PIE-Eve/Loom/commit/8e6047aeadc34a0f4debbba75f892a8149564a350f52f01fc9bec938faf6cc65) | [50216179547](https://github.com/03PIE-Eve/Loom/actions/runs/50216179547) | [50216179566](https://github.com/03PIE-Eve/Loom/actions/runs/50216179566) |
| [#125](https://github.com/03PIE-Eve/Loom/pull/125) | SDK 版本、契约与迁移说明 | [`5c829146`](https://github.com/03PIE-Eve/Loom/commit/5c82914621eee2c7de39cc1e61a573aabe4a4fe72979e98877ac7ebdfca55d8e) | [50217109376](https://github.com/03PIE-Eve/Loom/actions/runs/50217109376) | [50217109378](https://github.com/03PIE-Eve/Loom/actions/runs/50217109378) |

合并 M3 和切换 SDK 版本后，各在主线手动执行了一轮生命周期重放和无模型 Windows 联装。下列检查两轮均通过，各测试组有重叠。

| 批次 | 源码和重放 | Windows 和四仓 | 升级演练使用的私有版本 |
| --- | --- | --- | --- |
| M0–M3 集成，契约 8 | [50216182844](https://github.com/03PIE-Eve/Loom/actions/runs/50216182844) | [50216185841](https://github.com/03PIE-Eve/Loom/actions/runs/50216185841) | 2.1.1 |
| SDK 1.0.0 交付，契约 9 | [50217116119](https://github.com/03PIE-Eve/Loom/actions/runs/50217116119) | [50217112947](https://github.com/03PIE-Eve/Loom/actions/runs/50217112947) | 2.2.1 |

- GCC 和 MSVC Debug 各 508/508，MSVC Release 独立 Core 消费者 1/1。本地分别从这两个提交新建干净构建目录，GCC 各 508/508，离线校验 33 项和 PowerShell 发布报告测试通过。
- GCC 重放 100 个种子各 1,000 步，MSVC 重放 20 个种子各 200 步。每个种子执行两遍，共有的 4,000 步逐步一致。复核插桩结果，462 项正常，46 个故障进程的非零退出及保留量符合逐例清单，共 3,831 个对象、493,649 字节。两轮之间逐字节比对 120 份压缩轨迹、逐例保留清单和 303 行资源读数，全部一致。
- Windows 安装 SDK 63/63，三个模块恢复场景各 100 轮，容量 1/1。日志 11/11、扩展管理器 7/7、桌面 193/193、平台 27/27。核对三角色包、工作区导出和冷重开、同一后台实例 100 轮重挂、同一镜像 1,000 次启停和 64 槽边界。
- 以正式 2.1.0 为升级起点，复核全新安装 6 个阶段、托管升级 9 个阶段的恢复记录。新宿主的短测在两轮均只作冒烟验证，正式长稳计量仍为 0 分钟。本轮未传入 AI 源码，LLM 测试继续暂缓。

[正式 SDK 的下载、摘要及补测安排](runtime-release-review.md#正式-sdk-制品)与下方历史候选分开保存。

## SDK 1.0 联装输入

[开发计划](plugin-runtime-1.0.md)对应 Loom [#120](https://github.com/03PIE-Eve/Loom/pull/120) → [#121](https://github.com/03PIE-Eve/Loom/pull/121) → [#122](https://github.com/03PIE-Eve/Loom/pull/122) → [#123](https://github.com/03PIE-Eve/Loom/pull/123) → [#124](https://github.com/03PIE-Eve/Loom/pull/124)。版本切换见 [#125](https://github.com/03PIE-Eve/Loom/pull/125)。下文的历史作业沿用当时的锁定提交。

复现 [#136 的源码联装](#合并-136-后的回归)时请使用该轮 Loom 提交和下列角色版本，填写 `sdk-artifact.yml` 的 `plugin-commits` 输入。三角色源码按 WorkbenchHost 2.2.0、PluginRuntime 1.0.0 和契约 9 精确匹配。保持 `ai-commits` 为空。启用 `source-upgrade` 时仅在临时工作树构建私有后继安装器。

```json
{
  "runtime-logs": "72dc819049193441fe1abfbcf59a1d1548c5fca6",
  "workspace-extensions": "16917c12331eb363d4cef4ab77839ca385da41b3",
  "desktop": "3581fe4224c0f5b1667c773386f4febd88a68de9"
}
```

## M3 收尾复验

[源码作业](https://github.com/03PIE-Eve/Loom/actions/runs/50199464295)使用 `35d8c8c`。[加入回执负例后复跑](https://github.com/03PIE-Eve/Loom/actions/runs/50201065271)使用 `558effa`，两端 Debug、独立 Core 与资源结果一致。下列各组有重叠，不能按数量相加。

- GCC 与 MSVC Debug 各 508/508。MSVC Release 独立 Core 消费者 1/1。Linux 本地 GCC 14.2 同样通过 508/508。离线校验工具中，性能 6 项、重放 6 项、采样 3 项、发布清单和联装回执 6 项、内存 12 项通过。PowerShell 候选报告测试通过。
- [三次固定核心复校](runtime-performance.md#云端固定核心复校)各有一个跨组超限指标，均在批量关闭。工作量验证通过，跨版本计时未执行，保留三次失败记录。
- GCC ASan、UBSan、LSan 组共 508 项。462 项未报告错误或泄漏。46 个故障进程按预期非零退出，3,831 个对象、493,649 字节。独立重读 JUnit、按源码清单重新计算 46 行与 3,480 组分配栈，与作业产出的审查文件完全一致。未修改 retained.json。
- `memory.update`、`memory.inject`、`memory.stop` 各有 100 次排空读数和 1 次关闭读数。插桩下各场景的前 100 次分配字节数分别稳定在 89,870、86,380、81,692。3 组最终启动与清理次数相等，资源归零，303 行与本地插桩逐行一致。
- [Windows SDK 作业](https://github.com/03PIE-Eve/Loom/actions/runs/50199460968)基于 `35d8c8c`。63/63 项通过。原生模块恢复三个故障场景各通过 100 次，完整容量 1/1。SDK ZIP SHA-256 为 `7b6485b40d4f2231ccee30f6f21766cc1d1c4dee0e33004c3916692ae849eaa4`。编译器 19.44.35222.0，75 个头逐个与源码匹配。

- 同批 SDK 重建三个角色。Runtime Logs 11/11，Workspace Extensions 7/7，Desktop Ela 193/193，平台 27/27，包含独立 Qt 消费者。平台操作记录 `11111232`，四次编辑、16 字节唯一快照和冷重开 B 均吻合。三角色重挂 100 轮、同镜像循环 1,000 次和 64 槽边界通过。
- 实际工作台短测 PID 6800，起点和三次角色轮换共 4 份快照，退出成功。正式 24 小时计量仍为零。全新安装组 6 个终态、托管升级组 9 个终态均有实测记录。后继版本 2.1.1 只在隔离工作树生成。

### 最终 Windows 复跑

- [50204059755](https://github.com/03PIE-Eve/Loom/actions/runs/50204059755) 在 `faa2dbc` 完成联装、长稳短测和更严格的用户目录恢复演练。工作流总体失败。审查程序写完 review.json 后，重定向的 cp1252 输出无法显示中文原因。用同批输入和 cp1252 复现，改为显式 UTF-8 后输出成功，报告内容保持一致。未改动门槛或跳过失败步骤。
- [50207988418](https://github.com/03PIE-Eve/Loom/actions/runs/50207988418) 在 `686bb32` 通过完整无模型工作流。SDK 63/63，三个模块恢复场景各 100 次，容量 1/1。三角色 11/11、7/7、193/193，平台 27/27，无跳过。工作区冷重开的 PID 从 2832 变为 2564，100 轮角色重挂保持同一后台实例。另一个进程验证 1,000 次启停、满 64 槽和第 65 个镜像被拒。
- 已独立下载并校验 ZIP、角色、所有 JUnit、[短测导出和退出](runtime-soak.md#本轮短测)、[全新安装和升级的两份恢复记录](runtime-recovery.md#本轮实测)。发布清单与本地复算一致。[制品索引及暂缓决定](runtime-release-review.md#本轮制品索引与结论)记录本批摘要。私有版本不作发行，短测未计入正式长稳。

## M3 复验

[源码检查](https://github.com/03PIE-Eve/Loom/actions/runs/50191135393)与 [SDK、四仓联装](https://github.com/03PIE-Eve/Loom/actions/runs/50191139871)使用 `d3139f3`。本轮只增加测试、工具和文档，Core、SDK 公开头、ABI、工作台及插件生产实现均沿用 M2。各组有重叠，数量不相加。

- GCC 与 MSVC Debug 各 505/505，MSVC Release 独立安装树 1/1。Linux 本地 GCC 14.2 另跑 505/505，Qt 5.15.2 选测 74/74。模型运行器 6 项、内存报告校验器 10 项通过。
- 本地短档 20 × 200，长档 100 × 1,000，逐种子独立执行两次。另下载 CI 原始轨迹，Linux 的 100,000 步以及 Windows 的 4,000 步与本地对应序列逐行相同。长档中子实例等待 36,245 步、活跃 28,815 步、失败 13,363 步、未挂载或已退出 21,577 步。13,784 次不符合前提的重试均准确返回 InvalidArgument。
- 另用 Linux `core-gcc-sanitize` 构建，在 ASan、UBSan 和泄漏检查下重复完整长档两遍。100 份轨迹与常规 Debug 相同，无额外诊断。进程级负例另模拟非零退出、信号终止、超时、推进超限、缺少结尾和重放差异，6 种均保存原始输入、缩至单步并以非零状态退出。
- 种子 1 的四步反例修正后随 `core.lifecycle_model` 连续通过 100 次。详见[激活失败与清理回执](runtime-reliability.md#失败证据)。开发中的一次全量试跑在重新链接临时程序时中断，已补程序启动异常记录、程序摘要复查和负例。计入验收的批次均从空目录完整执行。
- 对照[内存清单](p1-memory.md#长期运行与故障隔离)，459 项未报告内存错误或泄漏，46 项已知故障用例按预期非零退出，合计 3,831 个保留对象、493,649 字节。未修改预期值。
- Core 内置闸门 5 组各 100 轮。另按[重复清单](runtime-reliability.md#重复验证)实跑 Core 21 项、Qt 7 项，每项 100 次。逐项计数取 CTest 详细日志。核对 1,100 个独立临时目录中的 3,000 条子进程记录，含 1,100 次受控中断和 1,900 次冷启动。安装日志每次重开都只激活和清理一次。保存重开后再次保存均为 Unchanged。
- [平台服务 `a154c67`](https://github.com/03PIE-Eve/Loom-Platform/commit/a154c67f475339f32eedc9227fafd196c71c4780)及 [契约 `2d80886`](https://github.com/03PIE-Eve/Loom-Platform-Contracts/commit/2d8088672a0e1dda287b695ecc8cc5ed0acadb93)使用本次 Debug Core。契约 1/1，服务 6/6。授权、发布者撤回、调用者换代及重挂各 100 轮。后两项固定权限服务和能力修订，旧授权零读取，新授权只读取一次。未覆盖实际 AI 桥和真实推理。
- Windows SDK 62/62，完整容量测试 `mk_a.qt_capacity` 1/1。独立进程组走正式 Catalog、配置保存与桌面选择入口，已逐组核对 11 个窗口的 30 条进程记录。原生模块的 `p5.unload_replacement_start_failure`、`cancel_restore`、`recovery_failure` 各有 100 条通过记录。另按 [SDK 指南](runtime-consumer-review.md#m1-09-独立收银台)核对安装包文档并复跑收银台。ZIP SHA-256 为 `8a831e62fffe2aa02b2efefa725d1b7acd000365e2f87bfc820b3d4b6c4977fb`。
- 同批 SDK 重建 Runtime Logs 11/11、Workspace Extensions 7/7、Desktop Ela 193/193，平台集成 24/24。四份 JUnit 均无跳过。逐一对照 `sources.json`、下文锁定的三个角色提交和实际包摘要。宿主验证含 `platform.desktop_lifecycle`、`platform.workspace_recovery`、`host.live_update` 和 `sdk.installed_qt_consumer`。Session 与 UI 作业未启用。


## 配置复验

[首轮四仓](https://github.com/03PIE-Eve/Loom/actions/runs/50132756773)在 `f6f6202` 的 Desktop 组通过 192/193，后续平台组未执行。[编辑重入](https://github.com/03PIE-Eve/Loom-Desktop-Ela/blob/ff341d8e57a29a711d5043009d9ec8aec15caf6c/tests/configuration.cpp#L462-L490)在预检时改写草稿，预期“应用”禁用。直接调 plan 绕过了驱动装饰器的 preflight，旧草稿仍可用。修复后会话经预检入口取动作，内核只规划一次。预览期间的目录变化由 `p5.definitions_schema_reentry` 和 `p5.definitions_draft` 复核。原位准备期间可读预览，接受新目标由协调器阻止。中间提交 `9a53942` 的两次检查已主动取消，源码复验采用含待停用预览回归的 `40b97a9`。

[第二轮四仓](https://github.com/03PIE-Eve/Loom/actions/runs/50137475750)确认 Desktop 193/193，平台 23/24。安装指南链接到未随 SDK 打包的 ADR，导致 `sdk.installed_qt_consumer` 在构建外部工程前中止。使用原 CMake 检查逻辑在解压目录复现，改为链接同页的追踪容量教程。最终安装包使用 `5b91272`。

- [源码工作流](https://github.com/03PIE-Eve/Loom/actions/runs/50137481346)对应 `40b97a9`。GCC 和 MSVC Debug 各 503/503。Windows Release 独立安装树检查 1/1，搬迁前缀并禁用 Qt 查找后运行夹具、编辑器和追踪示例。原始 XML 保存三者输出，JSON 保存 Core DLL 和三份示例源文件的摘要。
- Linux GCC 14.2 Debug 全量 503/503。新增 7 项各连续运行 20 次，共 140 次通过。Qt 5.15.2 连接、资源与计时器 56/56，单独构建的工作区与日志归档冒烟 2/2，内存报告校验器 10/10。各组有重叠，数量不相加。
- [内存对照](p1-memory.md#长期运行与故障隔离)的 457 项退出无报告。46 项保留场景的原始进程非零退出，3,831 个对象逐项符合预估。新增 7 项均无保留。单实例连续原位提交 10 万次，最终修订 100,001，同一代的首次回执仍有效。
- 另用 Linux Qt 5.15.2 的 `QtConfigurationWriter`、临时文件与独立重开进程验证两轮。保存 4 后原位改为 8，独立进程仍读到 4。外部改写为 2 后保存冲突，原文未变，运行仍为 8 且保留记录 9–12。过期重定基被拒，重新读取后显式重定基并保存，独立进程读到 8。试验使用真实同步文件事务，未覆盖异步文件监视。
- [Windows SDK](https://github.com/03PIE-Eve/Loom/actions/runs/50141947937) 使用 `5b91272`，与 `40b97a9` 的唯一区别为安装指南中的离线链接，SDK 45/45，完整容量 1/1。含仅缺 `contextAbi` 的旧布局拒绝、实际搬迁的安装工程和五项配置会话用例。SDK ZIP SHA-256 为 `1e673be60ed2478e7bc352d2db12d894eb67d2eeb5b5f754affee3c9154cecb1`。
- 同一 SDK 重建三个插件。Runtime Logs 11/11、Workspace Extensions 7/7、Desktop Ela 193/193，含编辑重入。平台集成 24/24，含独立 Qt 装载、桌面生命周期和热更新恢复。四份 XML 无跳过。三份源码提交及插件包 SHA-256 已与 sources.json 逐项核对。AI 作业未启用。

## M2 复验

- [源码复验](https://github.com/03PIE-Eve/Loom/actions/runs/50124898174)在 `0e4fcd6` 上通过。GCC 与 MSVC Debug 各 496/496，Windows MSVC Release 的独立安装树 1/1。移动前缀后编译的编辑器在同一代观察到 `off/on/off/on`，草稿保留。原始 XML 保留完整输出，JSON 另记 Core DLL 与示例源码的 SHA-256。
- [首次内存对照](https://github.com/03PIE-Eve/Loom/actions/runs/50122964679)与旧值不同。逐项审查[分配栈差异](p1-memory.md#长期运行与故障隔离)后复跑，450 项无内存报告，原有 46 个故障场景均符合精确计数。未增加故障豁免。

- `b9bf71c` 和 `0e4fcd6` 在 Linux GCC 14.2 Debug 上执行 496/496，未跳过。另跑 Qt 5.15.2 连接、资源和计时器组 56/56。内存报告校验器 10/10。不同组可能重复覆盖同一测试，数量不相加。
- 以固定的 Runtime Logs `516b1f9e` 与宿主代码直接编译 Linux Qt 验证工程。工作区、归档冒烟和 9 个日志用例共 11 项通过。停用期间只激活一次，恢复时报告丢失 36 条。写入 261 条后排空不再增长，关闭后核对 278 条落盘。
- 另外运行的 `logging.l5_retention` 在 Linux 失败。该版本[存活进程检查](https://github.com/03PIE-Eve/Loom-Runtime-Logs/blob/516b1f9e9a8b95e70cf488837186f71a4f797869/runtime_log_archive.cpp#L274-L294)在 Linux 无法识别另一个活跃 PID，断言要求返回 Active。保留这项失败，不把它计入上述 11 项。
- [首轮 Windows 四仓联调](https://github.com/03PIE-Eve/Loom/actions/runs/50122973187)在 `b9bf71c` 上运行。SDK 38/38、完整容量 1/1。Runtime Logs 11/11，包含 `logging.l5_retention`。Workspace Extensions 7/7、Desktop Ela 193/193、平台集成 24/24。没有启用 AI 组。
- [后续 Windows SDK](https://github.com/03PIE-Eve/Loom/actions/runs/50124961069) 在 `0e4fcd6` 上复验换版原始错误和调度重入。SDK 38/38、完整容量 1/1。三个角色按原提交复跑 11/11、7/7、193/193。平台集成 24/24，覆盖安装、桌面与日志重挂、换版失败与恢复。已对照 `sources.json` 核查三份插件包的 SHA-256。AI 作业未启用。MSVC 工具集 14.44.35207。ZIP SHA-256 为 `dfa3ab183a16e85f6018ed7fd01bfa651f4795950e8869030082950e0be5268e`。与[独立复验](runtime-consumer-review.md#m2-候选安装文件对照)分开计数。

### 无订阅与单订阅的工作量

以同一份测量源码对照 M0、M1、M2 无订阅与 M2 单订阅。用 M2-06 的 `f6f6202` 重建 Release 测量程序并复跑全部 192 个样本，下面的调度量、租约、绑定、调用与事件计数和 M2-03 一致。此处未对耗时作通过判定。每组各跑 3 轮 × 16 种规模。未订阅时，48 对 M0 与 M2 的调度、租约、绑定和调用计数相同。以下只列 `b9bf71c` 的单订阅结果。初始队列增加 2 项，包含订阅登记和一次合并投递。关闭后另用 3 步退订。墙钟时间仍受机器干扰。

| 形状 | 初始队列 / 启动步数 / 关闭步数 | 启动批次 / 关闭批次 | 交付条数 / 缺失条数 | 快照补齐次数 |
| --- | --- | --- | --- | ---: |
| 空实例 4096 | 4098 / 12292 / 24578 | 3 / 2 | 1280 / 19200 | 5 |
| 依赖链 32 | 34 / 224 / 256 | 65 / 33 | 381 / 0 | 0 |
| 单根扇出 257 | 259 / 1289 / 1801 | 5 / 3 | 1540 / 1541 | 5 |
| 64 组菱形 | 258 / 1224 / 1796 | 7 / 4 | 2432 / 576 | 5 |

所有缺口均已识别，补取快照后实例、租约和绑定与真实树一致。大批量同步挂载时 256 条缓冲不能保留完整历史。需要逐操作回溯时应同时保留宿主回执。

## 可复核的构建

| 版本与记录 | 环境和实测范围 |
| --- | --- |
| 基线 [源码检查](https://github.com/03PIE-Eve/Loom/actions/runs/50108537620) | GCC 与 MSVC Debug 各 483/483。内存专项中 437 项无报告，46 项故障保留与历史清单一致。 |
| 基线 [Windows 联调](https://github.com/03PIE-Eve/Loom/actions/runs/50108477904) | 固定 MSVC 19.44.35222.0、Qt 5.15.2。SDK 20/20，完整容量 1/1。Runtime Logs 11/11、Workspace Extensions 7/7、Desktop Ela 193/193、平台装配 24/24。四份 XML 均无跳过。 |
| 候选 [源码检查](https://github.com/03PIE-Eve/Loom/actions/runs/50111282649) | `a1286a1`，GCC 与 MSVC Debug 各 493/493。本地 Linux 同一提交重新发现 493 项，无跳过。内存专项 447 项无报告，46 个保留用例与原始基线逐名相同，未更改保留标准。 |
| 候选 [安装树](https://github.com/03PIE-Eve/Loom/actions/runs/50111923590) | Windows x64，SDK 工作流逐名检查 34 项，全部通过。无 Qt 的 MSVC Release 作业另在 [源码工作流](https://github.com/03PIE-Eve/Loom/actions/runs/50112636513) 中从搬迁后的安装树编译并执行夹具与示例，1/1 通过。 |
| 候选 [四仓与 AI 构建](https://github.com/03PIE-Eve/Loom/actions/runs/50110469153) | `de5f66a`，SDK 冒烟 34/34，完整容量 1/1。三个默认角色的提交、测试名和结果均与基线相同，分别通过 11、7、193 项。装配 24/24，含错误包、独立 Qt 消费者与 100 轮桌面启停。同一 SDK 安装树构建 AI Contracts、Session 和 UI，Session 28/28、UI 19/19，无跳过。其后 `a1286a1` 补充安装树样例和夹具检查，未改动 SDK 接口与运行库。 |

[联调所用 SDK](https://github.com/03PIE-Eve/Loom/actions/runs/50110469153) 的 ZIP SHA-256 为 `3f49475770cd250a0ae4ceb20ab0f3e8215ff6abed2f114dbc6e7386253648c1`，工具集 14.44.35207。两仓的 `inputs.json` 与 ZIP 摘要及 3 个源码提交一致。解包核验组合、注册、计时器和夹具 4 个头文件，Core DLL 导出 `ScopedTimer::after` 与 `ScopedTimer::interval`。要复现后续加入的保存等待与增强恢复步骤，使用 `a1286a1` 或更新提交重新生成 SDK。

内存专项保留原始非零回执，按 [内存核查规则](p1-memory.md) 审阅。普通 CTest 和内存专项不能相加。

Windows 新增采集曾在通过 493 项后因本地代码页无法输出中文而失败，见 [原始任务](https://github.com/03PIE-Eve/Loom/actions/runs/50111923654)。用 cp1252 重现后将重定向输出统一为 UTF-8。[修复后复跑](https://github.com/03PIE-Eve/Loom/actions/runs/50112636513)确认 Debug 两个预设各 493/493 和无 Qt 的安装树检查均通过。JSON 内的 JUnit 摘要与归档匹配。PR 工作流的 revision 记录合并候选提交。

### M0-02 调度与计时

本节保留早期校准未通过的原始记录。后续[契约 9 主线比较](runtime-performance.md#契约-9-主线比较)已完成。

Linux x86-64，Xeon Platinum 8573C，容器可见 5 个逻辑 CPU、配额 4 核和 16 GiB。GCC 14.2.0、CMake 3.31.10、Ninja 1.13.2。按[采样方法](../tests/benchmarks/README.md)固定一个逻辑 CPU。每组分别预热 5 轮、交替 50 轮，共 3 组。每轮 16 个样本，正式样本共 4,800 行。三组均在关闭后核对服务、依赖图和实例清空。

| 形状 | 实例 | 租约 | 绑定 | 初始队列 | 启动步数 | 关闭步数 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 两个空工厂交替挂载 | 4,096 | 0 | 0 | 4,096 | 12,288 | 24,576 |
| 依赖链 | 32 | 31 | 32 | 32 | 158 | 223 |
| 单根扇出 | 257 | 256 | 257 | 257 | 1,283 | 1,798 |
| 64 组菱形 | 256 | 256 | 256 | 256 | 1,216 | 1,792 |

静态链接下，未用到新增能力的两个 Release 测量程序 SHA-256 均为 `7dbd6692ac89a8fd08ead1015dcb98057a5663444b788d3a1d54503ee7e266b8`。工作量相同。51 个计时指标中有 8 个至少两组触发 [P95 复测阈值](plugin-runtime-1.0.md#part-15)。例如同一程序的 4,096 实例挂载 P95 在不同组为 483–872 ms。机器波动已超过阈值，不判定耗时通过或回归。下一步在稳定负载的专用机器上复测，并单列新功能启用成本。

**同程序复校。** 再固定 CPU 2 对同一摘要程序做 3 组复测，每组每侧预热 5 轮、正式 50 轮，共 4,800 条正式样本。三组被宿主机占用的 CPU 时间占比为 33.33%、37.68%、38.16%。51 个指标中，6 个至少两组正向超限，15 个反向超限，40 个基线组间极差超限。三类可重叠。即使程序相同也会触发阈值，因此不能据此推断 M2 耗时退化，也不能通过 M0-02 A。新增[校准工具](../tests/benchmarks/calibrate.py)，保留异常退出和原始数据。

**M3 并行复校。** 暂停本地构建，沿用上述两个相同摘要的 Release 程序和 CPU 2。3 组共 480 条预热与 4,800 条正式样本，工作量一致，153 项统计独立复算一致。4,096 实例挂载基线 P95 依次为 798.218、563.779、449.972 ms。CPU 被宿主机占用的时间比例为 31.27%、26.26%、23.07%，控制组限流次数均无新增。51 个指标中有 5 个至少两组正向超限、9 个反向超限、37 个基线组间极差超限。校准退出 1，保留 M0-02 A，未启动候选耗时比较。

### 局部行为与跨仓迁移

- Linux Qt 5.15.2 的 55 项连接与资源测试和 `sdk.scoped_timer` 全部通过。两个回归专门验证同代另一个 effect 清理时跳过当前周期和唤醒拒投后回到所属线程回收。若清理投递再次被拒，显式关闭或实例停止负责接管。独立 Linux 动态库探针 50 轮均在卸载前释放捕获，卸载后迟到调用为零。此结果不授予 Windows 模块物理卸载资格。
- [Desktop Ela](https://github.com/03PIE-Eve/Loom-Desktop-Ela/tree/ff341d8e) 的真实命令后端在 Linux 无头 Qt 外壳通过 7 个原仓场景和 1 个同名跨代场景。旧 A 的关闭不能删除新 A 或影响 B。另跑 [Platform](https://github.com/03PIE-Eve/Loom-Platform/tree/a154c67f) 的 6 项可移植测试和契约描述符 1 项。真实能力目录和 QtScheduler 双订阅者探针 25 轮均验证重入停止、旧句柄与在途完成隔离。已有命令和能力接口保留原有清理协议。
- [Session 变更](https://github.com/03PIE-Eve/Loom-AI-Session/compare/46f40f9d...e67b08dc) 删除 `bindOptional`，保留网关强依赖。直接问答期间撤回并恢复压缩，检查会话身份、请求编号、取消令牌和单次回答。[UI 变更](https://github.com/03PIE-Eve/Loom-AI-UI/compare/e33de03b...7c9aa7e6) 删除重复观察 Runtime，保留视图弱引用、重挂和多服务文件浏览逻辑。模型目录退役再发布，父代、草稿和单租约保持稳定。核对全部 39 项的端口、键、业务回调与错误处理。
- Linux 临时工程复跑 Session 服务、自动压缩、UI 开始页和自动压缩 4 项。Session 仅用临时目录登记适配 Windows 卸载路径。没有在仓库中保留此适配。完整安装场景仍要求 Windows 工作台、精确匹配的插件组合及本机回环 vLLM。历史 P2 结果只用作对照。

## 复跑与交接

复跑[本轮主线联装](#合并-136-后的回归)时，在 Workbench SDK artifact 的手动入口填写以下 `plugin-commits`，启用 `source-upgrade`，关闭 `runtime-stress`，留空 `ai-commits`。这些提交用于源码联装，已发布的工作台与角色包锁保持原样。

```json
{
  "runtime-logs": "038ec1fdc665481a7ddc4b9bf9f8f5c2d0fea877",
  "workspace-extensions": "3d6cba09f387a37286335547aec7f1245f1b02ff",
  "desktop": "5dadd5db7ff44d194f9a9b89989dc2a8fc5fc6a7"
}
```

### 正式角色历史输入

复跑契约 9 的 #132 时，在 Workbench SDK artifact 的手动入口把以下正式角色提交填入 `plugin-commits`，启用 `source-upgrade`，留空 `ai-commits`。

```json
{
  "runtime-logs": "038ec1fdc665481a7ddc4b9bf9f8f5c2d0fea877",
  "workspace-extensions": "3d6cba09f387a37286335547aec7f1245f1b02ff",
  "desktop": "7b7c2cd48cf80067be21a731204f059e3aa62f48"
}
```

### 契约 8 历史输入

可移植路径按[每组生成一份报告](runtime-baseline.md#每组生成一份-baselinejson)执行。从独立安装树复跑 [M1 指南](sdk-consumer.md#先运行不依赖-qt-的组合示例)。Windows 在 Workbench SDK artifact 的手动入口指定以下两项 JSON，分别固定默认角色和两个独立消费者。两个输入都可省略。普通 PR 不会拉取业务仓。

```json
{"runtime-logs":"516b1f9e9a8b95e70cf488837186f71a4f797869","workspace-extensions":"57a6d800c52a89eb81a3fa49186c9a576f8af68a","desktop":"ff341d8e57a29a711d5043009d9ec8aec15caf6c"}
```

```json
{"contracts":"425920f8c3c9eb9b55adf7610f0941bcb71d2a97","session":"e67b08dca2ac7df9654493c18cdf8f6bd705d993","ui":"7c9aa7e6eb115fae5a74c86d6d4e1cdb5eb750e8"}
```

契约 8 开发批次只将第一个对象填入 `plugin-commits`，保持 `ai-commits` 为空。第二个对象保留上轮输入，待具备环境后另跑。记录平台提交、两仓提交和 `inputs.json` 中的 SDK 摘要。核对 `sdk-checks`、`source-integration-evidence`、`ai-consumer-tests` 里的清单与 XML。最初的基线工作流只上传角色摘要及测试报告，后续工作流另存三份预装包，供离线复算。禁止混用不同构建的包、报告和旧发行摘要。
