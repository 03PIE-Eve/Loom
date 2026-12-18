# PluginRuntime 生命周期基线

已有的[同批挂载记录](../../docs/p1-memory.md#同批挂载的调度量)只覆盖空工厂调度量。
M0-02 需要在相同输入上同时采集工作量和耗时。这里增加只读测量程序，复用公开
Kernel、ServiceRef 与 FakeScheduler，不修改内核或向默认测试引入机器相关的时限。

## 复测

在 Linux 同一台机器上，使用相同的编译器、构建参数和测量程序。每个版本使用独立的构建目录。

```sh
cmake --preset core-gcc-release
cmake --build --preset core-gcc-release --target plugin_runtime_baseline
build/core-gcc-release/tests/plugin_runtime_baseline > runtime-baseline.csv
```

可选参数为正整数轮数，默认 1。每轮输出 16 行样本，各行独立创建并关闭内核。
先检查程序退出码为零，再检查每轮的行数，失败产生的部分 CSV 不能作为完整基线。
将输出与代码提交、工具链、CPU 型号、配额、同时负载和运行时间一同归档。

- plain 用两个空工厂交替挂载，实例数从 1 到 4,096 逐次翻倍。
- chain 为 32 个实例组成的一条链，fanout 为一个根与 256 个直接消费者。
  diamond 包含 64 个独立四节点菱形，各有一个根、两条分支及一个双依赖汇合点。
  图中每个节点发布一个服务，按上游到下游挂载。
- initial_queue 是排空前的队列长度，start_steps 是从首次泵送到启动排空实际执行的任务数，
  包括原队列任务，不能与队列长度相加。close_steps 从内核关闭到排空单独统计。
- mount_ns 包括挂载与保存实例句柄，排除定义登记。start_ns 只计启动排空。
  calls_ns 是第二个实例对第一项已绑定服务执行 calls 次同步调用的总耗时，空工厂无此测量。
  close_ns 包括关闭请求和排空。时钟采用 steady_clock，所有耗时均为整批纳秒数。
- 启动后核对激活状态、提交租约数 leases 与服务数 bindings，关闭后核对清理回执、实例、声明和服务退出。
  这些诊断均在计时段外执行。

单轮运行仅用于检查可复现性。正式比较应在空闲环境先预热两版各 5 轮，再交替跑各 50 轮。
按图形和规模分别统计各计时列的中位数与 P95，保留原始样本。调度步数不代表墙钟耗时。

## M0-02 同程序校准

正式对比前先量化机器噪声。使用本机静态链接的同一个 Release 程序，两侧可以传同一路径。
当前 M0 / M1 对照若要分别链接两版 Core，在两棵工作树构建 `plugin_runtime_core`，
再用相同测量对象链接旧库。以下例子假定 M0 工作树在 `../loom-baseline`，
两侧都按上文的 Release 预设构建，已确认探针使用的头和二进制接口一致。

```sh
out=build/core-gcc-release
g++ -O3 -DNDEBUG "$out/tests/CMakeFiles/plugin_runtime_baseline.dir/benchmarks/runtime_baseline.cpp.o" \
    "../loom-baseline/$out/src/core/libplugin_runtime_core.a" -o "$out/tests/baseline-old"
# 按机器的可用核选择逻辑 CPU，避开并行编译和其他高负载任务。
taskset -c 2 python3 tests/benchmarks/calibrate.py \
    "$out/tests/baseline-old" "$out/tests/plugin_runtime_baseline" "$out/calibration"
```

工具要求 Linux、单一 CPU 亲和性、全新输出目录和相同的两个程序摘要。共采集三组，每组
运行 5 轮预热和 50 轮正式采样。每轮先基线再候选，分别启动新进程。共 4,800 条正式记录，
另保留 480 条预热记录。归档 `data.csv`、`comparison.csv` 和 `machine.json`。
采样前后对照 `/proc/stat` 中该核的 steal 字段及 cgroup 的节流计数。绑定单核无法阻止宿主机抢占。

按[计划的复测条件](../../docs/plugin-runtime-1.0.md#part-15)，每组每侧的 P95 取 50 条升序值中的第 48 条。
候选相对基线同时增加超过 15% 且超过 100,000 ns 时记一次正向超限。
同一指标有两组正向超限时不能据此环境做性能验收。由于两侧执行相同程序，校准还要检查反向超限两组
及三组基线 P95 极差相对最小值越过同一双阈值。任一异常均非零退出，保留原始报告。
这两项仅用来识别不稳定的测量环境，不作为产品退化判断。该程序不覆盖新增能力启用后的开销。

## M3-03 工作量与跨版本比较

两版 Core 分别按上文构建。基线在引入探针之前时，按 M0-02 的方法链接旧库。候选另构建
`plugin_runtime_features` 测量订阅、同步事件和局部更新。将 `base` 指向独立的基线探针。
每次都用新目录，以下命令在仓库根目录执行。

```sh
cmake --preset core-gcc-release
cmake --build --preset core-gcc-release --target plugin_runtime_baseline plugin_runtime_features plugin_runtime_dependency_evaluation_tests
ctest --preset core-gcc-release -L '^dependency_evaluation$' --no-tests=error --output-on-failure
python3 -B tests/benchmarks/test_calibrate.py

out=build/core-gcc-release
base="$out/tests/baseline-old"
candidate="$out/tests/plugin_runtime_baseline"
features="$out/tests/plugin_runtime_features"
taskset -c 2 python3 tests/benchmarks/calibrate.py "$base" "$candidate" "$out/workload" --workload --features "$features"
taskset -c 2 python3 tests/benchmarks/calibrate.py "$base" "$candidate" "$out/timing" --compare --features "$features"
```

- `--workload` 启动两版探针交替三轮。逐行检查 13 种双工厂规模、三类依赖图和调用计数。
  原始记录在 `baseline/data.csv`，不输出分位数和耗时判定。
- `--compare` 先在 `calibration/` 用同一基线完成上述三组校准。任一噪声判据超限即非零退出，
  不启动候选。通过后在 `baseline/` 同机逐轮交替比较两版本，各组各侧预热 5 轮、正式 50 轮。
  基线组间波动超限时需重测。基线稳定时，候选同一指标至少两组正向超限需排查并复测。
- `--features` 可用于上述两种模式，在 `features/` 单列同一候选探针关闭与启用订阅的成本。
  `off` 和 `on` 分别对应分位表的基线和候选列。两者工作量不同，增量不计入跨版本退化判断。
  工作量或计时列缺失、子进程失败、程序被替换时都要修复后重测，不接受残缺报告。

[测量边界、工作量和校准记录](../../docs/runtime-performance.md)列出各段计时包括的操作。
