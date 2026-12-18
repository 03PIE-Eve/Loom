# P1 内存与实例生命周期核查

## 首批报告（[PR #102](https://github.com/03PIE-Eve/Loom/pull/102)）

Linux x86-64、GCC 14、Debug，基线为 [daf50dd](https://github.com/03PIE-Eve/Loom/commit/daf50dd0e70b0982ae04f15e9d3db1e2755db4feda830b9d88b9c4dcdfae15b2)。
每项是一次独立测试进程退出时的报告。各进程合计值不能用于估计单个宿主的常驻内存或每轮增长量。

| 检测条件 | 报告进程 / 测试 | 字节 | 对象 | 分配栈组 |
| --- | ---: | ---: | ---: | ---: |
| 原条件，修改前 | 50 / 472 | 547,580 | 4,247 | 3,730 |
| 原条件，修改后 | 45 / 477 | 495,389 | 3,894 | 3,419 |
| 排除栈与寄存器可达根，修改前 | 51 / 472 | 553,664 | 4,283 | 3,746 |
| 排除栈与寄存器可达根，修改后 | 46 / 477 | 501,473 | 3,930 | 3,435 |

两个口径均减少 52,191 字节、353 个对象。四个树形配置测试漏收七个外部服务，共 9,120 字节。
换版后丢失激活通知的路径修复了关闭判定并补齐会话收尾，减少 29,133 字节。
驱动初次挂载同步失败、随后实际排空的路径减少 13,938 字节。该场景已独立为
`p3.kernel_driver_rejected_mount`，与真正丢失激活完成回执的情况互为对照。

剩余 44 项的分配类别、每组字节及对象数量分布与原条件基线一致，另有 1 项部分修复。
退出时栈上的残值曾使 LSan 少报 `p3.coordinator_planning_gate` 的一次阻断以及
`p3.coordinator_guards` 中关闭抛错的路径。后者现由 `p3.coordinator_throw_close`
单独验证。加严检查将这两部分都纳入基准。

## 首批逐项处理

表中按原测试名排列，字节数采用原条件。带箭头的名称表示拆分后的故障用例，原名继续验证
正常关闭。资源未确认静止时，继续持有可能被回调使用的对象。具体边界见
[生命周期决策](adr/0005-memory-lifecycle.md)和[首批检查基准](https://github.com/03PIE-Eve/Loom/blob/d256c229908ed37056b2f68bec3192b7ebe2d7f4648668ff3d086921a716b977/tests/memory/retained.json)。

| 原测试及拆分后的故障用例 | 原字节 | 首批处理后字节 | 核对结果 |
| --- | ---: | ---: | --- |
| `p3.coordinator_delivery` | 11,995 | 11,995 | 动作完成、已排队工作和预检重入分别遭遇停调度，三个驱动都缺少关闭证明 |
| `p3.coordinator_planning_gate` | 3,511 | 3,511 | 规划回调关闭调度器，计划正常返回或抛出时均不能继续 |
| `p3.coordinator_unsafe` | 7,190 | 7,190 | 动作已不安全或驱动关闭失败，销毁外部句柄后仍须保有实际运行记录 |
| `p3.kernel_driver_cleanup_failure` | 13,753 | 13,753 | 删除时插件清理失败，驱动保留未释放实例 |
| `p3.kernel_driver_delivery` | 22,941 | 22,941 | 任务完成或已入队的动作丢失，关闭回执失败 |
| `p3.kernel_driver_finalizer_failure` | 14,478 | 14,478 | 激活失败后末尾清理也失败，主资源清空仍不足以释放实例 |
| `p3.kernel_driver_inject_cleanup_failure` | 14,733 | 14,733 | 变更注入依赖时旧实例清理失败，禁止重新挂载 |
| `p3.kernel_driver_internal_delivery` | 25,356 | 11,418 | 初次排队被拒后可排空的分支已修复。激活已开始但丢失完成回执的分支继续保留 |
| `p3.kernel_driver_tree_background_failure` | 27,013 | 27,013 | 父依赖到达后子激活失败，回滚也失败，冻结后续动作 |
| `p3.kernel_driver_tree_cleanup_failure` | 22,216 | 22,216 | 子清理失败，父不能重启 |
| `p3.kernel_driver_tree_deferred_changes` | 2,448 | 0 | 补齐外部 trigger 与 extra 的退役、无人使用确认和释放 |
| `p3.kernel_driver_tree_pending` | 2,368 | 0 | 收回外部 store 和第二个 trigger |
| `p3.kernel_driver_tree_realms` | 2,472 | 0 | 收回全局域和局部域的两个外部 store |
| `p3.kernel_driver_tree_shutdown` | 1,832 | 0 | 等待子激活退出后收回外部 trigger |
| `p3.session_guards` | 21,062 | 21,062 | 调度器早于会话停止，驱动与保存无法完成联合关闭 |
| `p3.session_shutdown_failure` | 28,509 | 28,509 | 最终保存成功，运行清理失败，保留会话 |
| `p3.store_delivery` | 10,714 | 10,714 | 保存泵送或写入结果丢失，禁止推进持久化修订 |
| `p3.store_guards` → `p3.store_commit_shutdown` | 4,610 | 4,610 | 写入过程中同步关闭调度器，转至 commit_shutdown 独立检查 |
| `p4.finalizer_delivery` | 5,754 | 5,754 | 末尾清理的投递丢失，停止保持等待 |
| `p4.finalizer_finalizer_failure` | 6,693 | 6,693 | 末尾清理失败，所有者仍存活 |
| `p4.finalizer_lifo_failure` | 7,451 | 7,451 | 内层末尾清理失败，外层所有者不能提前释放 |
| `p4.finalizer_resource_failure` | 8,821 | 8,821 | 主资源清理失败，末尾所有者不得销毁 |
| `p4.request_abandoned` | 1,442 | 1,442 | 带在途请求销毁通道，保留操作和调用记录 |
| `p4.request_discard` | 1,724 | 1,724 | 完成已入队但遭丢弃，不能确认原生请求排空 |
| `p4.request_protocol` | 3,552 | 3,552 | 同步返回与完成冲突或使用未知状态，两个请求均无法证明安全 |
| `p4.request_reject` | 1,724 | 1,724 | 完成时调度器已关闭，保留请求和模块账目 |
| `p4.request_throw` | 1,732 | 1,732 | 完成投递抛错，保留原生操作 |
| `p5.closure_delivery` | 7,588 | 7,588 | 服务异步完成被拒，调用计数保持，禁止替换 |
| `p5.commit_resource_delivery_failure` | 16,161 | 16,161 | 候选资源的建立回执丢失，禁止提交并保留候选 |
| `p5.configuration_commit_notification` | 29,133 | 0 | 区分激活通知与清理投递，补齐会话关闭，保存修订 2，保持原失败报告 |
| `p5.configuration_commit_session_hold_delivery` | 26,223 | 26,223 | 工作线程解除替换占用时回执丢失，Kernel 静止不能证明会话排空 |
| `p5.publication_abort_failure` | 9,809 | 9,809 | 撤销发布后清理失败，输出保持退役状态 |
| `p5.publication_abort_no_output_failure` | 16,276 | 16,276 | 两个无输出实例撤销清理失败，仍保留发布占用 |
| `p5.scope_cleanup_failure` | 20,133 | 20,133 | 替换闭包内的消费者清理失败，提供者与替换范围仍受保护 |
| `p5.stage_cleanup_failure` | 17,932 | 17,932 | 候选清理失败，替换范围不能释放 |
| `w2.adopted_failure` | 5,684 | 5,684 | 收养的子清理失败，父子资源组均保留 |
| `w2.blocked_cleanup_delivery` | 2,264 | 2,264 | 清理完成回执丢失，清理仍等待 |
| `w2.blocked_setup_delivery` | 1,680 | 1,680 | 建立完成回执丢失，资源组无法进入正常关闭 |
| `w2.cleanup_errors` | 3,876 | 3,876 | 两项清理抛错或返回失败，资源组保持 Closing |
| `w2.delivery_blocked` | 1,864 | 1,864 | 关闭作业被丢弃，不能发布静止结果 |
| `w2.retains_failed_closure` | 3,100 | 3,100 | 失败闭包仍持有资源，弱引用证明对象尚存 |
| `w3.cleanup_failures` | 9,773 | 9,773 | 清理抛错和异步失败均入报告，保留实例 |
| `w3.single_activation` → `w3.activation_retention` | 24,989 | 24,989 | 激活投递中断、清理失败与过早关闭调度器，五个实例转至 activation_retention |
| `w4.committed_epochs_failure` | 9,684 | 9,684 | 清理失败保留旧代服务租约，提供者拒绝释放 |
| `w4.contract_async_blocked` | 2,040 | 2,040 | 异步调用完成丢失，服务对象和调用数不得提前释放 |
| `w4.dependency_blocked_cleanup` | 16,231 | 16,231 | 消费者未清理，上游输出无法收回 |
| `w5.children_failure` | 14,672 | 14,672 | 子清理失败，父实例和父资源继续存活 |
| `w6.events_blocked` | 5,096 | 5,096 | 异步完成与启动各有一次丢失，两个事件分发均保持活动 |
| `w6.events_validation` → `w6.events_sync_shutdown` | 3,184 | 3,184 | 同步监听器关闭调度器，两个监听资源无法清理，转至 sync_shutdown |
| `w7.platform_failure` | 24,094 | 24,094 | 示例中消费者清理失败，上游服务和根实例保持等待 |

## 复验与限制

在仓库根目录使用 CMake 3.21 或更高版本、Ninja、GCC、libstdc++ 和 Python 3.8 或更高版本。
先跑普通 Debug 断言，再核对带检测器的全部用例。

```sh
cmake --preset core-gcc-debug
cmake --build --preset core-gcc-debug --parallel 3
ctest --preset core-gcc-debug
cmake --preset core-gcc-sanitize
cmake --build --preset core-gcc-sanitize --parallel 3
python3 -m unittest discover -s tests/memory
CTEST_PARALLEL_LEVEL=3 python3 tools/check_core_memory.py
```

`ctest --preset core-gcc-sanitize` 直接运行原始检测，预期因故障保留返回非零。
核对工具同样运行这个预设，日志和 XML 写在 `build/core-gcc-sanitize/Testing/Memory/`。
CI 保留 `core-memory-reports`。任何跳过、额外诊断、缺少报告、截断或已知保留量变化均需复查。
在同一构建目录运行下列命令可对照默认可达根。使用独立构建复现历史数据时，原条件仅对
C++ 启用检测，新增预设同时检测 C 和 C++。

```sh
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  ctest --test-dir build/core-gcc-sanitize --no-tests=error --output-on-failure
```

清单的 `owner` 和 `controls` 指 GCC 栈中核查的控制块类型及个数，`direct` 是直接泄漏
对象数，`objects` 与 `bytes` 覆盖全部直接及间接分配。控制块不一定是 LSan 标出的直接
泄漏点。核对工具检查分配汇总与类型，无法证明等量对象的每条引用关系都没有变化。
变更编译器、标准库或控制块布局时须重新检查原始栈、所有权及停止回执，不按总量放宽阈值。

`host.continuity_cycles` 在同一 Kernel 中启停可选服务 10,000 轮。每轮检查真实对象析构、
旧引用拒绝访问、队列排空、文档草稿与在途导出连续性。该测试覆盖可移植 Core。
故障时永久保留的资源仍有成本，以上结果不能证明反复故障时内存有界，也没有验证
Windows 原生镜像物理卸载或全天运行。

## 长期运行与故障隔离

在同一检测环境沿用排除栈与寄存器的口径，基线为首批合并后的 `d256c22`。
`w5.children_admission` 和 `w5.children_turnover` 覆盖配额、隔离、独立子实例释放及历史回执寿命。
`p3.kernel_driver_tree_capacity` 核对满额时自行注入的子树和配置子项按计划释放、挂载的顺序。

| 版本 | 退出无报告 | 故障报告 | 核查控制块 | 直接对象 | 全部对象 | 字节 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 首批合并后 | 431 | 46 | 66 | 24 | 3,930 | 501,473 |
| 实例准入与历史表移除后 | 434 | 46 | 66 | 31 | 3,825 | 491,201 |
| 声明图调度调整后 | 437 | 46 | 66 | 31 | 3,825 | 491,201 |
| [M1 组合接口](https://github.com/03PIE-Eve/Loom/actions/runs/50111282649) | 447 | 46 | 66 | 31 | 3,825 | 491,201 |
| [M2 观察与宿主回执](https://github.com/03PIE-Eve/Loom/actions/runs/50122964679) | 450 | 46 | 66 | 31 | 3,831 | 492,289 |
| [M2 原位配置](https://github.com/03PIE-Eve/Loom/actions/runs/50137481346) | 457 | 46 | 66 | 31 | 3,831 | 493,649 |

**M3-01 与 M3-02。** [源码工作流](https://github.com/03PIE-Eve/Loom/actions/runs/50191135393)的 505 项分别对照 CTest 发现清单和[原保留预算](../tests/memory/retained.json)。459 项无 ASan、UBSan 或 LSan 报告，包括固定模型反例和 5 组故障闸门。46 个故障进程仍以非零状态退出，共 3,831 个对象、493,649 字节。扩展后的 `w5.children_failure` 仍为 2 个实例控制块、106 个对象、14,072 字节。同一工作负载重挂被拒，没有增加保留。保留结果不计入正常清理。参见[模型与故障记录](runtime-reliability.md)。

**M2-04 至 M2-06。** 用上一轮 46 项原始报告的 3,480 组分配栈，按布局预先计算 26 项共增加 1,360 B。45 个实例控制块各增加 16 B，15 个定义各增加 24 B，17 个运行记录节点各增加 16 B，1 个持有 Context 的平台示例状态增加 8 B。逐项与新报告核对，所有者、对象数、直接对象数、控制块数和预估字节数都匹配。扣除布局后仅两项会话故障的 7 对栈签名因写入器移入 [SessionWriter](../tests/support/session_writer.hpp) 改名或改变首个可见调用帧，分配大小均一致。新增 7 项均无内存报告。

另在 `f6f6202` 上用 GCC 14.2 两次独立运行，每次对一个实例原位提交 100,000 次，仅长期保存首份回执。各 392 次采样均为 80,314 B，最后修订 100,001，epoch 为 1，激活一次，关闭静止。测量程序启用 ASan 分配器，链接同提交的 Debug 静态 Core。上表使用修复预览后的 `40b97a9` 完整插桩构建，两版 Core 与原位接口源码一致。

**M2-01 至 M2-03。** 首次对照旧清单时检查失败。对两批原始报告的分配类型和栈逐项核查，故障用例集合、控制块和直接对象数均未变化。22 个用例的布局差异来自 24 个服务注册表各增加 16 字节的观察指针、10 个绑定各增加 16 字节的代次和操作号、3 个会话各增加 32 字节的配置观察回调，合计 640 字节。

另有 6 个新增间接分配只出现在 `p3.kernel_driver_cleanup_failure`。该用例现在先执行换版回退，再在同一内核触发清理失败。多出的工厂登记、服务声明、激活函数分别占 152、88、48 字节。观察游标账目、丢弃标志和弱引用控制块分别占 112、24、24 字节。共 448 字节，未保留 256 条事件的缓冲区、总线或宿主接收端。只更新受影响用例的精确计数，检查器、故障列表和退出条件不变。

逐项对照[当前清单](../tests/memory/retained.json)和原始分配栈。删除两张历史表后，
55 个操作节点和 44 个代次节点消失。五个场景中原先指回实例内部树哨兵的引用消失，
七个原有实例控制块从间接变成直接报告。通过 LSan 的对象地址和入边日志核实，
同一组报告中实例控制块仍为 45 个。计入控制块布局变化、任务标识和
[配置校验身份](adr/0007-configuration-source.md)后，共少 105 个对象、10,272 字节。
46 个故障进程仍以非零状态退出，逐项核对保留量，禁止用超时释放代替静止回执。

另用同一实例连续更新，排空调度器后读取 ASan 活跃分配字节。原来第 256 轮为
264,136，第 8,192 轮为 5,851,080，每轮增加 704 字节。本轮从第一次到第 100,000 次
共 392 个采样点均为 84,328 字节。调用方在两次实验中均只长期保存首次回执。
在同一任务反复新建并使清理失败，原来 1,024 轮留下 1,024 个根。本轮首次保留一个，
随后 99,999 次均在挂载前拒绝。切换到独立任务后可完成 99,999 次正常启停。
同一父代下连续注入并停止 100,000 次，采样时始终只剩父实例。设计见
[ADR-0006](adr/0006-instance-admission.md)。这些采样不测进程常驻集或任意插件的私有分配。

## 同批挂载的调度量

Linux GCC Release 下以两个空工厂均分挂载量，使用同一个 Kernel 和 FakeScheduler。
从 1 到 4,096 个实例逐次翻倍，每个规模独立启动并关闭。以 `b18795c` 为基线，
按[声明图调度决策](adr/0008-declaration-scheduling.md)调整后的实测如下。

| 同批 4,096 个无依赖实例 | 原任务数 | 现任务数 |
| --- | ---: | ---: |
| 挂载结束、尚未调度 | 8,394,752 | 4,096 |
| 从首次调度到启动排空 | 8,407,039 | 12,288 |
| 关闭至静止 | 8,411,136 | 24,576 |

第一行是第二行开始时的队列长度，两者不能相加。13 组均已关闭并解除登记。
新增测试覆盖无关声明、移除重复提供者后出现的传递环、重检拒投后等待停止回执。
原 46 项故障保留的对象与字节数逐项不变。任务数不表示处理时间或任意服务图的复杂度。
