# PluginRuntime 1.0 实施记录

[路线图](roadmap.md#pluginruntime-10) · [完整计划与验收断言](plugin-runtime-1.0.md#part-3) · [组合设计 ADR-0011](adr/0011-sdk-composition.md) · [固定输入和证据格式](runtime-baseline.md)

本轮覆盖 M0 的 3 项和 M1 的 9 项。24 条技术断言已验证 19 条，8 项任务的两条断言均已验证。基线取 Loom `6b358006`。开发分支保留 Workbench 2.1.0、PluginRuntime SDK 0.5.0、工作台契约 8 和原生 ABI 版本。**新增接口只在候选源码及配套 SDK 中可用。** 旧的 2.1.0 ZIP 无法编译迁移后的插件。M2、M3 和候选试验尚未完成。

## 逐项验收

“通过”表示本项 A、B 两组断言已有可复核结果。其余状态列出尚缺的证据。打勾只表示对应的技术断言已验证，版本签核另行记录。

| 任务 | 结果 | 实施及验收依据 |
| --- | --- | --- |
| M0-01 版本与范围 | 通过 | [矩阵](runtime-baseline.md#接口与消费者)覆盖版本、目标、调用仓、恢复顺序和 16 个关联仓。DLL 元数据错误走 `p4.qt_preflight_sdk`。同一 DLL 的工作台契约冲突走 [host.live_update](../tests/host/live/live_update.cpp)，在激活前核对拒绝原因、运行实例、激活轨迹、会话修订和磁盘文本。 |
| M0-02 基线 | 待性能校准 | [脚本](../tools/runtime_baseline.py)核对实际发现清单、跳过项、原始 JUnit、编译器与制品摘要。负例覆盖漏跑、重复、跳过和包摘要不符。原始工作流的部分组只有日志与汇总，新工作流才逐组存档。需在稳定设备补齐同口径样本。 |
| M0-03 试点 | 待消费者评审 | [ADR](adr/0011-sdk-composition.md)记录子代、租约、拒投和停止边界。用 `w5.children_optional`、`w5.children_ordered`、`w5.children_update_realms` 对照既有语义。Session 维护者负责可选压缩，平台维护者负责能力订阅，Loader 负责人用受控追踪缓冲样例验证配置。后者保留普通更新的换代语义，原位提交由 M2 验收。 |
| M1-01 测试夹具 | 通过 | [独立工程](runtime-fixture.md)复用真实内核，连续两次得到 Pending → Failed → Active → Pending → Active → Disposed。保留租约、阻塞清理、步骤超限、一次拒投均有反例。安装测试搬迁前缀、禁用 Qt 查找并运行外部工程。 |
| M1-02 可选服务 | 通过 | [observeService](../sdk/include/plugin_runtime/composition.hpp) 在子实例内先登记撤销。用 `sdk.composition_observer` 核对两次附着、两次解绑、旧引用失效及父停止。`sdk.composition_incompatible` 核对类型、minor、能力不符和失败重试。 |
| M1-03 多依赖组合 | 通过 | `whenServices` 使用同一子代的附加契约。[两个到达顺序](../tests/unit/composition.cpp) 均只在输入齐备时启动，替换会等待旧清理，父与兄弟代次稳定。`contracts`、`declarations` 场景核对已解析键合并、异型冲突、域隔离、环、预算和暂存输出。 |
| M1-04 注册归属 | 通过 | [registerOwned](runtime-ownership.md) 先登记撤销，再接受业务。两调用方、旧令牌、安装失败、重入停止和在途排空见 `sdk.registration`。另以隔离进程验证撤销失败后入口关闭、标签可查、保留 1 个清理项、停机未静止。真实命令和能力订阅对照见下。 |
| M1-05 计时器 | 通过 | [ScopedTimer](runtime-timers.md) 的虚拟时间检查覆盖非内联、非正周期、无重叠、停止后十周期无调用。真实 Qt 覆盖排队后取消、时钟关闭和执行中停止。弱引用证明底层仍有唤醒时业务捕获已析构。 |
| M1-06 监听清理 | 通过 | 复用 [EventBus 与 QtConnection](runtime-ownership.md#已有适配器)。`w6.events_once_filter`、`snapshot`、`epoch`、`async_edges` 等检查重入、域、分发中注销、代次、抛错和排空。Qt 检查队列、在途数与载荷归零。 |
| M1-07 声明入口 | 通过 | [definePlugin](../sdk/include/plugin_runtime/composition.hpp) 产出 Runtime。`sdk.composition_declarations` 用同一个激活函数对照手写与类型化声明，检查依赖边、发布屏障、输出、停止和旧引用。GCC 严格编译分别单独包含 4 个新增头，普通 Core 的包含路径不能引入夹具。独立示例无需私有头。 |
| M1-08 消费者 | 待整套联装 | [Session](https://github.com/03PIE-Eve/Loom-AI-Session/pull/15) 22 处及 [UI](https://github.com/03PIE-Eve/Loom-AI-UI/pull/13) 17 处逐项核对。压缩反复切换、Agent 与 Harness 撤回后直接问答、草稿保留和视图重挂均已验证。完整桌面重挂、重试及强依赖撤下仍需用本轮候选完成 [A02–A05](ai-acceptance.md)。 |
| M1-09 开发指南 | 待独立复核 | [操作步骤](sdk-consumer.md#先运行不依赖-qt-的组合示例) 与 [CI 所用源码](../examples/runtime/composition_demo.cpp) 一致，演示导出服务缺席、出现、撤回、恢复及等待保存。仍需未参与开发的使用者在干净目录复现。M2-06 后补原位配置实测。 |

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

Linux x86-64，Xeon Platinum 8573C，容器可见 5 个逻辑 CPU、配额 4 核和 16 GiB。GCC 14.2.0、CMake 3.31.10、Ninja 1.13.2。按[采样方法](../tests/benchmarks/README.md)固定一个逻辑 CPU。每组分别预热 5 轮、交替 50 轮，共 3 组。每轮 16 个样本，正式样本共 4,800 行。三组均在关闭后核对服务、依赖图和实例清空。

| 形状 | 实例 | 租约 | 绑定 | 初始队列 | 启动步数 | 关闭步数 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 两个空工厂交替挂载 | 4,096 | 0 | 0 | 4,096 | 12,288 | 24,576 |
| 依赖链 | 32 | 31 | 32 | 32 | 158 | 223 |
| 单根扇出 | 257 | 256 | 257 | 257 | 1,283 | 1,798 |
| 64 组菱形 | 256 | 256 | 256 | 256 | 1,216 | 1,792 |

静态链接下，未用到新增能力的两个 Release 测量程序 SHA-256 均为 `7dbd6692ac89a8fd08ead1015dcb98057a5663444b788d3a1d54503ee7e266b8`。工作量相同。51 个计时指标中有 8 个至少两组触发 [P95 复测阈值](plugin-runtime-1.0.md#part-15)。例如同一程序的 4,096 实例挂载 P95 在不同组为 483–872 ms。机器波动已超过阈值，不判定耗时通过或回归。下一步在稳定负载的专用机器上复测，并单列新功能启用成本。

### 局部行为与跨仓迁移

- Linux Qt 5.15.2 的 55 项连接与资源测试和 `sdk.scoped_timer` 全部通过。两个回归专门验证同代另一个 effect 清理时跳过当前周期和唤醒拒投后回到所属线程回收。若清理投递再次被拒，显式关闭或实例停止负责接管。独立 Linux 动态库探针 50 轮均在卸载前释放捕获，卸载后迟到调用为零。此结果不授予 Windows 模块物理卸载资格。
- [Desktop Ela](https://github.com/03PIE-Eve/Loom-Desktop-Ela/tree/ff341d8e) 的真实命令后端在 Linux 无头 Qt 外壳通过 7 个原仓场景和 1 个同名跨代场景。旧 A 的关闭不能删除新 A 或影响 B。另跑 [Platform](https://github.com/03PIE-Eve/Loom-Platform/tree/a154c67f) 的 6 项可移植测试和契约描述符 1 项。真实能力目录和 QtScheduler 双订阅者探针 25 轮均验证重入停止、旧句柄与在途完成隔离。已有命令和能力接口保留原有清理协议。
- [Session 变更](https://github.com/03PIE-Eve/Loom-AI-Session/compare/46f40f9d...e67b08dc) 删除 `bindOptional`，保留网关强依赖。直接问答期间撤回并恢复压缩，检查会话身份、请求编号、取消令牌和单次回答。[UI 变更](https://github.com/03PIE-Eve/Loom-AI-UI/compare/e33de03b...7c9aa7e6) 删除重复观察 Runtime，保留视图弱引用、重挂和多服务文件浏览逻辑。模型目录退役再发布，父代、草稿和单租约保持稳定。核对全部 39 项的端口、键、业务回调与错误处理。
- Linux 临时工程复跑 Session 服务、自动压缩、UI 开始页和自动压缩 4 项。Session 仅用临时目录登记适配 Windows 卸载路径。没有在仓库中保留此适配。完整安装场景仍要求 Windows 工作台、精确匹配的插件组合及本机回环 vLLM。历史 P2 结果只用作对照。

## 复跑与交接

可移植路径按[每组生成一份报告](runtime-baseline.md#每组生成一份-baselinejson)执行。从独立安装树复跑 [M1 指南](sdk-consumer.md#先运行不依赖-qt-的组合示例)。Windows 在 Workbench SDK artifact 的手动入口指定以下两项 JSON，分别固定默认角色和两个独立消费者。两个输入都可省略。普通 PR 不会拉取业务仓。

```json
{"runtime-logs":"516b1f9e9a8b95e70cf488837186f71a4f797869","workspace-extensions":"57a6d800c52a89eb81a3fa49186c9a576f8af68a","desktop":"ff341d8e57a29a711d5043009d9ec8aec15caf6c"}
```

```json
{"contracts":"425920f8c3c9eb9b55adf7610f0941bcb71d2a97","session":"e67b08dca2ac7df9654493c18cdf8f6bd705d993","ui":"7c9aa7e6eb115fae5a74c86d6d4e1cdb5eb750e8"}
```

将第一个对象填入 `plugin-commits`，第二个填入 `ai-commits`。记录平台提交、两仓提交和 `inputs.json` 中的 SDK 摘要。核对 `sdk-checks`、`source-integration-evidence`、`ai-consumer-tests` 里的清单与 XML。最初的基线工作流只上传角色摘要及测试报告，后续工作流另存三份预装包，供离线复算。禁止混用不同构建的包、报告和旧发行摘要。
