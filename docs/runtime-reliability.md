# 生命周期模型与故障注入

[任务与验收标准](plugin-runtime-1.0.md#part-10) · [逐项状态](runtime-progress.md)

## 验证设计

需要把稳定终态错误和中断窗口错误分开定位。模型只依赖操作和输入，预测两个隔离域、一个父实例、一个强依赖子实例和一个托管输出。每个动作排空后，用真实内核的实例、发布、租约、错误、操作回执和清理计数核对预测。所有轮次复用 SDK 的 Fixture、FakeScheduler 和 FakeClock，不增加生产注入点。并发窗口另外用未完成的 Promise、拒投和手动调度覆盖，不依赖睡眠。

仅重放进程内对象无法检验持久化边界。中断组在独立进程退出后，用新进程读取同一临时目录，分别核对提交前后、恢复回执及再次打开的结果。只记录夹具中的摘要、计数和局部身份。常规清理与有意保留的故障在不同进程执行，沿用[内存门禁](p1-memory.md)。

## M3-01 运行与重放

在仓库根目录执行。每次使用新的证据目录，避免把中断的上轮结果计入本轮。

```bash
cmake --preset core-gcc-debug
cmake --build --preset core-gcc-debug --target plugin_runtime_lifecycle_model_tests plugin_runtime_fault_gates_tests
ctest --preset core-gcc-debug -R '^core[.](lifecycle_model|fault_gates)$' --no-tests=error
python3 -m unittest discover -s tests/reliability
model=build/core-gcc-debug/tests/plugin_runtime_lifecycle_model_tests
python3 tools/check_lifecycle_model.py "$model" --profile pr --output build/replay-pr
python3 tools/check_lifecycle_model.py "$model" --profile candidate --output build/replay-full
python3 tools/check_lifecycle_model.py "$model" --profile candidate --seed 1 --output build/replay-1
"$model" mipf
```

[生成器](../tools/check_lifecycle_model.py)按种子选择当前有前提的操作。PR 使用 1–20 各 200 步，夜间、手动源码全量和平台候选使用 1–100 各 1,000 步。[源码工作流](../.github/workflows/ci.yml)在 Linux 执行这两档之一，MSVC Debug 每次执行短档。每日检查使用默认分支，UTC 03:17 触发。正式 Windows 候选另在[本次构建目录](../tools/test-platform-release-candidate.ps1)调用 Python 3 和共享 Core 旁的模型程序。提交到默认分支后才会触发定时调度。

另可显式选择 [Linux 强化档](runtime-soak.md#linux-core-压力测试)，用 `--profile stress` 重放 200 个种子各 5,000 步。常规工作流仍使用上面两档。

| 操作 | 预测及核对方式 |
| --- | --- |
| `m`、`i`、`I` | 挂父、注入默认域子或隔离域子。子依赖同名输入。缺失时保持 Pending，另一域到达不改变目标。 |
| `p`、`P`、`w`、`W` | 发布或撤回输入。小写作用于默认域，大写作用于隔离域。输入值取发布步号。活动子只持有一份对应域租约。 |
| `u`、`f` | 接受一次换代更新，修订加一。`f` 在该目标下一次具备依赖时，让插件暂存输出后返回 ActivationFailed。后续更新可覆盖尚未启动的目标。 |
| `r`、`s` | Failed 允许显式重试，修订不变。其余已有子实例拒绝重试。停止父时子树必须静止。终局再次核对服务、清理、回执和队列。 |

[独立模型](../tests/unit/lifecycle_model.cpp)只根据操作预测结果。每步推进虚拟时间 1 ms，每次推进上限 256 个任务。核对父子关系、配置修订、代次、依赖域、启动和清理次数、在途数、发布值、租约、目标回执和错误类型。输出编码为输入步号、配置值和代次。旧引用在撤回或换代后必须拒绝调用。直接命令在排空前订阅返回的操作，并与实例当前回执比对。自动恢复在首次发现新操作时登记一次。每步要求累计交付数和模型新目标数相同。这个小图只预测排空后的结果，多依赖、发布组和未结算窗口由下表覆盖。

### 失败证据

- `inputs.json` 在执行前写入程序摘要、同目录 Core DLL 摘要（如有）、超时和完整动作。按操作串重放可避开不同 Python 版本选择序列的差别。
- `results.jsonl` 逐种子保存 PID、状态和两次输出摘要。以工作流运行号或本地证据目录、种子、执行次序和 PID 关联局部 ID。两次相同时只保留首份压缩轨迹。逐行字段按期望值和实际值排列，`state` 取 [InstanceState](../sdk/include/plugin_runtime/state.hpp) 的数值，`error` 与 `failure` 取 [ErrorCode](../sdk/include/plugin_runtime/error.hpp)，-1 表示无错误。身份和队列步号单独记录。
- 进程启动失败、异常退出、单次超过 30 秒、推进超限、缺步、缺最终清理回执和两次输出不同均为失败。保留原始失败，按同一签名分块删除动作，预算 120 秒，已启动的尝试另受进程超时限制。缩减结果再次复跑，复现失败也不撤销原始失败。超出预算时只报告已找到的短序列。
- 首轮种子 1 从 200 步缩减到 `mipf`。父停止时子已因激活失败完成回滚。模型曾把静止回执带有历史错误视为未清理。[既有契约](../tests/unit/w2.cpp)区分这两件事。固定回归要求最后一代仍为 Failed 时恰有一条 `effect.setup / ActivationFailed`，同时静止、无租约、无发布，启动数等于清理数。额外错误或缺少历史错误均失败。修正仅涉及测试预期。

## M3-02 故障矩阵

[闸门测试](../tests/unit/fault_gates.cpp)的 5 个序列各自运行 100 轮。外线程完成异步源后才允许 owner 继续。每轮使用独立内核，失败时输出序列编号、轮次、注入点和队列步号。其余各组通过下表中的实际入口验证。

| 行 | 触发窗口和用例 | 通过条件 |
| --- | --- | --- |
| 1 | `core.fault_gates` 序列 0，先到 x 和错误域 y，撤父后正确域 y 到达 | 子代次和启动数均为零，父子都退出，双域无残余租约。 |
| 2 | 序列 3、4，`w4.contract_async` 与 `w4.dependency_recovery` | 在途业务和清理分两种顺序完成。撤供后拒绝新业务，两道屏障都通过后才释放一次。重挂后旧回调不得修改新服务。 |
| 3 | `sdk.registration`、`w6.events_once_filter`、`p3.qt_connection_reentry` 和 `epochs` | 回调中注销、停止及重挂后，旧事件不能再次落到新注册。 |
| 4 | 序列 1、2，`w5.children_failure`、`w2.blocked_cleanup_delivery` 和 `p3.kernel_driver_cleanup_failure` | Staged 取消和 Held 撤回时拒投，候选始终不可见。清理无法确认时保留原因和资源。同一工厂及工作负载的已停止旧根也不能绕过隔离。 |
| 5 | `core.lifecycle_observation` | 其余观察者继续，溢出可见序号缺口，可按真实快照重新对账。 |
| 6 | `core.in_place`、`p3.configuration_in_place_dependency` 与 `recovery` | 准备期间停止、更新或替换后旧候选失效。下一次使用最新修订，历史回执保持原值。 |
| 7 | `p3.config_file_conflict`、`p3.configuration_in_place_save` 与 `p3.store_qt_interrupted_save` | 原文被外部改写时报告冲突。保留草稿，显式重定基后才可再次写入。 |
| 8 | `p5.commit_recovery`、`p5.scope_inflight`、`p5.unload_replacement_*`、`p5.state_operation_native_cancel_*` 和 `host.live_update` | 激活失败或取消时恢复旧版。无法证明恢复安全时保留两代资源。在途或清理未确认时拒绝卸载。 |
| 9 | `platform.install_journal`、`platform.desktop_selection_restart`、`platform.workspace_recovery` | 两次独立冷启动均可核对目录、工作区、选择和实际运行结果。未确认试启动只回退一次。 |
| 10 | 平台服务 `platform.authorization`、`platform.lifecycle`、调用者原实例换代和停止重挂 | 旧授权读取为零，两次迟批只交付一次拒绝。在途和完成后再次使用新授权均被拒绝，获准业务总计一次。可选 AI 桥撤回和桌面联装另归 M3-06。 |

### 进程中断

[公共启动器](../tests/qt/restart_process.hpp)限制在临时夹具目录内启动。指定窗口执行 `_Exit(51)`，父进程要求正常退出且返回指定码。子进程启动失败、崩溃、卡住或恢复进程返回非零均失败。冷重开在新 PID 内执行。比较原始文件摘要，并在禁止重写的窗口设置旧修改时间，识别相同字节的重复写入。

| 入口 | 注入窗口 | 恢复验证 |
| --- | --- | --- |
| [安装日志](../src/host/catalog/journal_test.cpp) | 准备、工作区已写、索引已发布、已回滚、外部冲突 | 只在索引已发布时选择 2.0.0，否则恢复 1.0.0。错误工作区、外改索引及工作区均不能覆盖。每次恢复用真实配置协调器和内核启动唯一条目，核对版本、配置、激活与清理各一次。工作台构建另走 Catalog 入口。 |
| [保存](../tests/qt/config_store.cpp) | 已入队未写、已提交未交付、外部冲突未交付 | 重新读取独立保存的宿主草稿和原基线。首次有效保存得到 Written 或已提交的 Unchanged。再次保存均为 Unchanged。 |
| [桌面选择](../tests/qt/desktop_selection_restart.cpp) | 已请求、试启动未确认、已确认 | 并发进程不能接管活动试用。安全启动不改偏好。试启动中断后回退默认桌面，其他两种状态保留外部选择。 |

这些用例验证进程退出后的逻辑事务。保存前的草稿由测试宿主显式持久化。未验证断电、文件系统介质损坏、写入一半的物理扇区或仅在内存中的草稿恢复。目录测试使用固定元数据和受控业务插件，原生映像装卸和桌面集成另行核对。

### 重复验证

用已完成全量构建的目录执行。第二条命令需要安装 Qt 的构建目录，Windows 先按[开发环境](development.md)设置 Qt DLL 路径。保留详细文本，JUnit 只汇总每个测试最后一轮。

```bash
ctest --preset core-gcc-debug --repeat until-fail:100 --no-tests=error -V \
  -R '^(core[.](lifecycle_model|in_place|lifecycle_observation)|w4[.](contract_async(_blocked)?|dependency_(recovery|blocked_cleanup))|w2[.]blocked_cleanup_delivery|w5[.]children_failure|w6[.]events_once_filter|sdk[.]registration|p3[.](kernel_driver_(tree_)?cleanup_failure|configuration_in_place_(dependency|save|recovery))|p5[.](commit_(recovery|resource_delivery_failure)|scope_(inflight|cleanup_failure|shutdown)))$'
ctest --preset ela-msvc-release --repeat until-fail:100 --no-tests=error -V \
  -R '^(p3[.](qt_connection_(epochs|reentry)|config_file_(conflict|parsed_removal)|store_qt_interrupted_save)|platform[.](install_journal|desktop_selection_restart))$'
```

[SDK 联装工作流](../.github/workflows/sdk-artifact.yml)在指定三仓提交时增加原生模块启动失败、恢复时取消和恢复失败各 100 轮，同时逐名核对日志。各项原始结果与具体提交见[本轮复验](runtime-progress.md#m3-复验)。
