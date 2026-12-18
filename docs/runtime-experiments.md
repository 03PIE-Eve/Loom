# PluginRuntime 可选试验

[逐项断言](plugin-runtime-1.0.md#part-9) · [实施记录](runtime-progress.md) · [路线图](roadmap.md#pluginruntime-10)

从 Loom `6b506366`、Workbench 2.2.0、PluginRuntime 1.0.0 和工作台契约 9 出发。试验单列，不计入 27 项发布条件。只使用合成输入，不连接模型。保留正式包的激活、权限和更新策略。

## M2-07 工作区搜索就绪

[Files 0.10.0 的浏览器](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/blob/v0.10.0/src/ui/workspace_browser.cpp#L166-L197)在工作区、根目录和搜索服务都可用时才放开搜索。撤掉整个工作区服务会连带重启普通消费者。只记录一次请求的成败也无法判断工作区是否就绪。

用独立提供者模拟已选根、只选工作区、无工作区三种状态。普通面板依赖工作区，搜索增强再依赖可选的就绪输出。提供者只在可搜索条件翻转时更新信号子实例。绑定内以修订排除旧事件，跨绑定由原服务引用拦截。业务状态保留在提供者，沿用 Core 的租约和子代清理，不新增内核健康状态或监听器。

[独立示例](../examples/runtime/readiness_demo.cpp)用虚拟时钟让一次查询在 5 ms 到期。工作区普通租约始终为 1，面板在临时变化中保持同一代。1,000 条连续就绪通知各做一次绑定调用和修订检查，合计新增 0 个调度任务。降级即撤销，随后不可用不重复停机。同轮“不可用 → 就绪 → 降级”没有短暂启动。恢复后旧就绪引用失效。永久退役才使面板等待，重绑后拒绝旧工作区的迟到通知。含关闭共启停各 4 次，夹具静止。无需扩展 Core。这里的成本是调度次数，未测量墙钟延迟。

## M2-08 调用策略

[Session 的流式请求](https://github.com/03PIE-Eve/Loom-AI-Session/blob/v0.14.0/src/session_service.cpp#L336-L341)和[Compaction 的预估](https://github.com/03PIE-Eve/Loom-AI-Compaction/blob/v0.6.0/src/service.cpp#L106-L109)使用同一网关。[传输实现](https://github.com/03PIE-Eve/Loom-AI-LLM/blob/v1.6.0/src/model/vllm_winhttp.cpp)对分词单独限制总时长。可复现的问题是并行任务共享可变默认值时，后发调用可能改写先发调用的续接参数。尚无两个生产调用方明确要求通用继承接口。只在独立示例中传递不可变值，用合成服务复现不同预算，避免线程局部变量和进程级策略表。

## M2-09 动态子树

[Materials 0.5.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/blob/v0.5.0/src/service.cpp#L39-L50)在激活时动态创建发布者，[Harness](https://github.com/03PIE-Eve/Loom-AI-Harness/blob/v0.18.0/src/service.cpp)按绑定和代次核验调用。只替换根可能丢失子服务，沿用旧授权则可能把请求交给另一代。先用独立宿主夹具登记成员和输出，复用原有冻结、分组发布与恢复协议。缺少完整重建证明时在停机前拒绝，提示重启。正式 Materials 仍为 `restartOnly`，不启用在线换版。M1-08 的模型复验继续暂缓。
