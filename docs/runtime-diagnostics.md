# 生命周期观察与宿主日志

[开发计划](plugin-runtime-1.0.md#part-7) · [ADR 0012](adr/0012-runtime-observation.md) · [依赖与退役范围](runtime-dependencies.md) · [逐项记录](runtime-progress.md)

## M2-01　从一次快照接续事件

`Kernel::observeLifecycle` 只接收与内核调度器相同的 `EffectScope`。调用者持有订阅，关闭令牌或整个作用域即可撤销。所有读写都在 owner 线程进行。内核没有公开发事件的入口。

1. 创建独立的宿主作用域，注册回调并检查注册结果。在回到事件循环前调用 `kernel.lifecycleSnapshot()`，以返回的树和绑定表替换本地视图，保存 `cursor`。
2. 收到 `LifecycleBatch` 后忽略 `sequence <= cursor` 的条目。若 `lostThrough > cursor`，或出现不等于 `cursor + 1` 的新序号，先标出缺口，重新读取全量快照。新快照覆盖了整个旧批次，可以返回。
3. 其余事件按序处理，每处理一条更新游标。观察者自身若部分处理后抛错，下一批仍需检查序号。若调度器拒投且没有后继事件，在主动查询或关闭时对账。
4. 先结束业务并推进内核关闭，再关闭观察作用域并等待清理回执，最后关闭调度器。重新创建内核后重新订阅，游标不跨内核比较。

序号从本内核首次建立观察状态后开始。注册时已有的排队事件不会投给新订阅者。初始快照前发生的变化可能同时出现在首批事件中，因此仍须按游标去重。快照取自当前 `KernelView::Tree` 和服务表，不留存句柄。事件结构见 [lifecycle.hpp](../sdk/include/plugin_runtime/lifecycle.hpp)。

| 事件 | 含义 |
| --- | --- |
| Mounted、Waiting、Activating、Activated | 登记实例、预检缺服务、启动新代、激活成功。等待消除后的激活有自己的操作号 |
| ConfigApplied | [原位配置](runtime-configuration.md)提交后记录新的操作号和实例修订，epoch 保持不变。等价值、准备失败和过期候选不发布该事件，日志不含配置正文 |
| Failed、Retiring、RolledBack | 记录失败、开始退役、失败代清理静止。预检失败不建立新代，也不需要回滚 |
| CleanupFailed、Disposed | 清理未静止则保留并隔离。只有实际摘账后才报告 Disposed |
| BindingStaged、BindingHeld、BindingPublished | 输出进入暂存、组内可用、对外可用。换版提交后到解除占用前仍对外显示 Held |
| BindingRetiring、BindingReleased | 退役时关闭新访问，等消费者和调用退出后释放 |
| LeaseAcquired、LeaseReleased | 每个实际提交的租约各一次。重复消费同一租约不新增事件 |

每个被观察的内核最多积压 256 条变化。环满时覆盖最早条目并推进 `lostThrough`。最外层状态写入结束后才调度，回调重入产生的变化并入下一批。已有任务不能在换版释放前投递新绑定的发布事实。Observer 隔离回调异常，`observerFailures` 累计异常次数。无有效订阅时不排分发任务，最后一个订阅释放后只需保留游标等小型账目。

## M2-02　定位一次操作

工作台通过 [RuntimeDiagnostics](../src/host/lifecycle/diagnostics.cpp) 订阅内核。[写入器](../app/plugin_workbench/runtime_log_sink.hpp) 弱引用现有日志归档，将 `WORKBENCH_RUNTIME` 记录送到桌面输出，业务不持有日志租约。宿主可以用 `resync()` 读取实例、父实例、代次、修订、已提交的租约数、隔离和投递阻断。具体缺哪一项声明由有权限的调用方再查 [Instance 的依赖视图](runtime-dependencies.md)。

| 记录来源 | 如何关联 |
| --- | --- |
| 内核事件 | 按 `instance` 和 `epoch` 跟踪同一代，按 `operation` 区分等待、重试和更新，用 `binding` 对照提供与消费 |
| 配置会话 | 在目标结算后匹配实际修订与受影响实例。有宿主事务时以事务号为主，`related` 指向内核操作。独立编辑沿用可核对的实例操作。没有关联证据时保留修订和零值 |
| 安装与管理 | 按已确认的宿主操作号和审阅范围列出受影响实例。零值表示没有对应身份 |
| 换版与恢复 | 工作台引用换版报告的操作号，用 `related` 关联外层管理操作。失败与恢复分开记，优先使用换版报告中的原始错误码。内存提交后通知仍可能失败。报告要求保留资源时记录 `retained=1` |

下列节选来自 `p3.kernel_driver_cleanup_failure` 的一次独立进程运行。此 Core 脚本直接驱动换版，没有外层安装操作。脚本用 `related` 记录对应实例的操作号。实际工作台外层编号由 `host.live_update` 验证。数字只用于本次对照。

```text
runtime event=Waiting seq=2 instance=1 epoch=0 operation=1 binding=0 error=DependencyMissing
runtime event=Activated seq=7 instance=1 epoch=1 operation=2 binding=0 error=none
runtime event=Failed seq=13 instance=2 epoch=1 operation=4 binding=0 error=ActivationFailed
runtime receipt=Replacement operation=3 related=4 revision=0 instance=2 error=ActivationFailed
runtime receipt=Recovery operation=3 related=5 revision=0 instance=3 error=none
runtime event=CleanupFailed seq=31 instance=4 epoch=1 operation=6 binding=0 error=CleanupFailed
runtime state=Unloading instance=4 parent=0 epoch=1 operation=6 revision=1 leases=0 quarantined=1 blocked=0 error=CleanupFailed
```

日志停用前先解除写入器，避免和桌面争用输出序号。宿主单独最多暂存 256 条脱敏记录。重挂后先写恢复标记，再报告 `dropped`、输出剩余记录和当前快照。内核队列缺口使用 `gap` 和 `lostThrough`，两种计数不能相加。日志写入失败会断开接收端，写入栈内的递归输出被忽略。重挂只处理诊断值，不重新提交配置或激活插件。快照能恢复当前事实，不能补回已丢失的中间过程。

内核事件和快照仅包含数字标识、状态、计数及错误分类。日志使用固定词和数字，禁止拼接配置、服务名、提示词、令牌、用户正文、路径和错误详情。这个约束覆盖新诊断入口。已有业务日志仍由各自的生产者负责。

## 复验

```sh
cmake --preset core-gcc-debug
cmake --build --preset core-gcc-debug --parallel 3
ctest --preset core-gcc-debug --no-tests=error --output-on-failure \
  -R '^(core[.](lifecycle_observation|dependency_diagnostics)|host[.](lifecycle|diagnostics)|p3[.]kernel_driver_cleanup_failure)$'
```

用 `ctest --preset core-gcc-debug -V -R '^p3[.]kernel_driver_cleanup_failure$'` 查看完整故障链。该用例故意保留未静止资源，按[内存专项](p1-memory.md)逐项核对。Windows SDK 验证运行 `platform.host_workspace`，三个默认角色按锁定提交装配后还要运行 `platform.desktop_lifecycle` 和 `host.live_update`。这些路径不需要 LLM。
