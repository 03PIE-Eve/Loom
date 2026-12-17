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
