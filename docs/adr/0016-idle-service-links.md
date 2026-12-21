# ADR 0016　空闲换版中的服务连接

状态　验证中。沿用[单端口订阅](0014-idle-update-subscriptions.md)与工作台契约 9。对应[三项插件的验收](../idle-service-updates.md)。

## 问题

Files 的六项输出和 Compaction 的两项输出原先藏在动态子实例中。宿主无法根据工厂声明预告它们，原生换版也不能从旧 DLL 取出捕获旧对象的子工厂，在新一代上重放。UI 文件面板同时订阅两个端口。Harness 的文件工具还持有 Session 的授权端口，并在连接有效期间向下游发布工具。Observability 向上订阅能力目录，向外发布独立的追踪服务。可选目录消失时，追踪缓冲区仍须可读。

把整棵消费树纳入重建会中断无关服务。仅查已提交租约又会漏掉还在等待授权端口的消费者。直接停止后导入新代码无法保证失败恢复。改为由工厂声明根端口，沿同一服务图复核实际影响，沿用两代隔离、取消与恢复。业务数据归属、工作台 ABI 和用户确认流程不变。

## 借鉴 DSH 的范围

调研版本为 [deepseek-harness 9e7a0955](https://github.com/deepseek-ai/deepseek-harness/tree/9e7a0955611d0ce6ad198b8b750cbb90ee1d120b)。以下是代码及其测试的对照，没有运行 DSH。

- [串行协调](https://github.com/deepseek-ai/deepseek-harness/blob/9e7a0955611d0ce6ad198b8b750cbb90ee1d120b/packages/boot/hmr/src/index.ts#L260-L285)将配置与重载排队，包管理另有写入边界。Loom 继续由宿主预约、冻结和复核已经确认的实例范围。文件变更不自动授权加载 DLL。
- [模块影响图](https://github.com/deepseek-ai/deepseek-harness/blob/9e7a0955611d0ce6ad198b8b750cbb90ee1d120b/packages/boot/hmr/src/index.ts#L799-L895)沿导入关系求受影响条目，无法纳入的更改单独等待重启。Loom 使用带类型的服务、实际租约和实例所有权。验收同时固定不应改变的父实例、旁路服务和任务。
- [源码重载](https://github.com/deepseek-ai/deepseek-harness/blob/9e7a0955611d0ce6ad198b8b750cbb90ee1d120b/packages/boot/hmr/src/index.ts#L651-L749)可恢复原模块。[包重组](https://github.com/deepseek-ai/deepseek-harness/blob/9e7a0955611d0ce6ad198b8b750cbb90ee1d120b/packages/boot/hmr/src/index.ts#L924-L995)在逐出后可能遇到导入或激活失败，后续重组会重试。Loom 在激活失败时恢复上一个已验证的 DLL，读回实例、服务、安装记录和配置后才报告结果。保留安装态与运行态的区分。

## 约束

1. 复用宿主单包操作和同一张图。服务连接须能由原父实例重新激活。动态子树、受控配置、有状态业务、未声明的额外借用与外部消费者保留原有保护。不得按插件名或键名设置特例。
2. 在途调用仍阻塞切换。先停下游，再停提供者。等待异步清理完成，原引用永久失效。恢复时从新实例重新取得服务。不能复制授权、任务、Qt 对象或回调。
3. 可选订阅不应让根服务依赖上游始终在线。只允许由新父代创建的可证明的连接。不能从旧插件复制闭包，也不能忽略未计划的输出或子树。
4. 旧包缺少空闲换版声明时首次需重开。跨代同进程切换只计入实际换过 DLL 且消费者再次完成调用的记录。
