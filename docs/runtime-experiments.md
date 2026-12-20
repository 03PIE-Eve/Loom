# PluginRuntime 可选试验

[逐项断言](plugin-runtime-1.0.md#part-9) · [实施记录](runtime-progress.md) · [路线图](roadmap.md#pluginruntime-10)

从 Loom `6b506366`、Workbench 2.2.0、PluginRuntime 1.0.0 和工作台契约 9 出发。试验单列，不计入 27 项发布条件。只使用合成输入，不连接模型。保留正式包的激活、权限和更新策略。

## M2-07 工作区搜索就绪

[Files 0.10.0 的浏览器](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/blob/v0.10.0/src/ui/workspace_browser.cpp#L166-L197)在工作区、根目录和搜索服务都可用时才放开搜索。撤掉整个工作区服务会连带重启普通消费者。只记录一次请求的成败也无法判断工作区是否就绪。

用独立提供者模拟已选根、只选工作区、无工作区三种状态。普通面板依赖工作区，搜索增强再依赖可选的就绪输出。提供者只在可搜索条件翻转时更新信号子实例。绑定内以修订排除旧事件，跨绑定由原服务引用拦截。业务状态保留在提供者，沿用 Core 的租约和子代清理，不新增内核健康状态或监听器。

[独立示例](../examples/runtime/readiness_demo.cpp)用虚拟时钟让一次查询在 5 ms 到期。工作区普通租约始终为 1，面板在临时变化中保持同一代。1,000 条连续就绪通知各做一次绑定调用和修订检查，合计新增 0 个调度任务。降级即撤销，随后不可用不重复停机。同轮“不可用 → 就绪 → 降级”没有短暂启动。恢复后旧就绪引用失效。永久退役才使面板等待，重绑后拒绝旧工作区的迟到通知。含关闭共启停各 4 次，夹具静止。无需扩展 Core。这里的成本是调度次数，未测量墙钟延迟。

本例在单一可信工作区提供者下控制功能启停。正式查询还须复核工作区、根身份与权限。根目录之间的直接切换不由布尔就绪信号表示。

## M2-08 调用策略

[Session 的流式请求](https://github.com/03PIE-Eve/Loom-AI-Session/blob/v0.14.0/src/session_service.cpp#L336-L341)和[Compaction 的预估](https://github.com/03PIE-Eve/Loom-AI-Compaction/blob/v0.6.0/src/service.cpp#L106-L109)使用同一网关。[传输实现](https://github.com/03PIE-Eve/Loom-AI-LLM/blob/v1.6.0/src/model/vllm_winhttp.cpp)对分词单独限制总时长。可复现的问题是并行任务共享可变默认值时，后发调用可能改写先发调用的续接参数。尚无两个生产调用方明确要求通用继承接口。只在独立示例中传递不可变值，用合成服务复现不同预算，避免线程局部变量和进程级策略表。

[调用策略示例](../examples/runtime/call_policy_demo.cpp)使用以下合并规则，所有数值都是合成测试参数。

| 参数 | 同域子调用 | 新隔离域 |
| --- | --- | --- |
| `timeoutMs` | 缺省取父值，可缩短到正整数毫秒 | 保留上限 |
| `trace` | 缺省继承，可关闭，父级关闭时不可打开 | 强制关闭 |
| 身份、批准、能力、服务域和未知字段 | 整单拒绝 | 整单拒绝 |

两个兄弟通过 `whenServices` 和 `ServiceRef::invoke` 同时持有同一提供者的租约。长调用先发，5 ms 时仅短调用结束，50 ms 时长调用按父设置结束。输入映射在调度前清空，续接仍保留自己的值，来源从当代 `Context::source()` 读取。第三个子实例等到 5 ms 时本域服务发布，55 ms 结束，不共享追踪。7 个违规输入在创建子实例前即被拒绝。另一次在途调用随父代关闭，过期分支不能再次提交。示例的计时器适配器与调用方处于同一信任边界，只有它可接收子上下文。这里验证选项边界和真实域解析，不授予业务权限，也不替代平台审批测试。

## M2-09 动态子树

[Materials 0.5.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/blob/v0.5.0/src/service.cpp#L39-L50)在激活时动态创建发布者，[Harness](https://github.com/03PIE-Eve/Loom-AI-Harness/blob/v0.18.0/src/service.cpp)按绑定和代次核验调用。只替换根可能丢失子服务，沿用旧授权则可能把请求交给另一代。先用独立宿主夹具登记成员和输出，复用原有冻结、分组发布与恢复协议。缺少完整重建证明时在停机前拒绝，提示重启。正式 Materials 仍为 `restartOnly`，不启用在线换版。M1-08 的模型复验继续暂缓。

### 状态与可见性

- [Core 父子恢复](../tests/unit/state_admission.cpp)从 A 捕获根和子代的 `31/71`，提交 B 后更新为 `32/72`。C 在导入后尝试创建计划外的孙代，得到 `InvalidArgument`，整组无法提交。将候选副本改成 `900/901` 后丢弃，用新许可恢复 B，读回 `32/72`。检查两个新实例的父子关系、旧上下文和候选许可失效，以及状态预算归零。
- [Windows 隔离宿主](../tests/qt/mk_lifecycle.cpp)装入三个真实 Qt 测试包。根、动态发布者和外部消费者共三个成员。加入动态读者后，旧确认范围失效。缺少重建拥有者、确认成员过期均在停机前拒绝，原服务仍可调用。重新确认全部四个成员后才提交 B。
- 动态读者在组内按顺序看到 A、B、C、恢复的 B。B、C 和恢复组激活时，从组外查询根和子服务都应返回 `DependencyMissing`。读者明确拒绝 C，宿主必须返回 `Restored` 和四个新映射，旧 B 和失败 C 的引用都不能再用。配置修订保持 2，工作区文件逐字节不变，独立心跳实例不变。冷重开只按已保存的 B 核对根服务，动态成员由宿主负责重建。

### 故障验收

| 故障 | 独立 CTest 用例 | 预期回执 |
| --- | --- | --- |
| 在途调用 | `p5.scope_inflight` | 一次调用仍在执行时提供者保持活跃。结算后才允许完成停止 |
| 取消 | `p5.qt_operation_cancel` | 返回 `Cancelled`，原树继续运行 |
| 未声明来源 | `p5.qt_operation_sources_undeclared` | 拒绝提交未声明的模块工厂，恢复原树 |
| 父级越界 | `p5.qt_operation_subtree_parent` | 实际父子关系不符合计划，恢复原树 |
| 恢复输出不匹配 | `p5.qt_operation_subtree_recovery_outputs` | 在停机前拒绝，允许修正后重试 |
| 恢复失败 | `p5.qt_operation_owner_recovery_failure`、`p5.qt_operation_state_tree_recovery_consumer` | 失败报告保留资源，不发布未验证的候选 |
| 清理失败 | `p5.scope_cleanup_failure` | 清理未静止，拒绝释放替换范围 |

**采用边界。** 保留按计划登记成员的宿主方案。只有能证明父级、来源、状态和全部服务输出可复建的树才适用。试验时的 Materials 0.5.0 自行注入发布者，未实现这种登记，升级仍须重开。[0.6.0](materials-hot-update.md) 改由根实例直接提供服务，通过独立订阅重绑支持空闲换版，无需在线迁移子树或移交旧状态。若试验失败，保留旧的已确认包和工作区。恢复也失败时保留现场，按[恢复手册](runtime-recovery.md)重启核验，不能复用失败代的调用凭据。

## 复验入口

在仓库根目录运行以下命令。两个示例使用公开 SDK。Linux 可检查状态计划与停机边界，Windows 另验真实 Qt 包及搬迁后的 SDK 安装树。

```sh
cmake --preset core-gcc-debug
cmake --build --preset core-gcc-debug
ctest --preset core-gcc-debug -R '^sdk[.](readiness_demo|call_policy_demo)$|^p5[.](state_admission_.*|scope_inflight|scope_cleanup_failure)$' --no-tests=error
```

在已配置 Qt 5.15.2、MSVC x64 和动态 CRT 的终端运行。

```powershell
cmake --preset ela-msvc-release -DPLUGIN_RUNTIME_INSTALL_SDK=ON
cmake --build --preset ela-msvc-release
ctest --preset ela-msvc-release -R '^mk_a[.]dynamic$|^sdk[.]installed_core_consumer$|^p5[.]qt_operation_(cancel|sources_undeclared|subtree_parent|subtree_recovery_outputs|owner_recovery_failure|state_tree_recovery_consumer)$' --no-tests=error
```

[源码检查](../.github/workflows/ci.yml)核对新增用例名与独立示例来源。[Windows SDK 检查](../.github/workflows/sdk-artifact.yml)逐名核对必须存在的回执，拒绝缺项和跳过。已发布的 2.2.0 制品不随本次源码验证更新。
