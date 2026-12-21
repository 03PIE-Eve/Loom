# ADR 0016　空闲换版中的服务连接

状态　已采用，随 Loom 2.2.8 交付。沿用[单端口订阅](0014-idle-update-subscriptions.md)与工作台契约 9。对应[三项插件的验收](../idle-service-updates.md)。

## 问题

Files 的六项输出和 Compaction 的两项输出原先藏在动态子实例中。宿主无法根据工厂声明预告它们，原生换版也不能从旧 DLL 取出捕获旧对象的子工厂，在新一代上重放。UI 文件面板同时订阅两个端口。Harness 的文件工具还持有 Session 的授权端口，并在连接有效期间向下游发布工具。Observability 向上订阅能力目录，向外发布独立的追踪服务。可选目录消失时，追踪缓冲区仍须可读。

把整棵消费树纳入重建会中断无关服务。仅查已提交租约又会漏掉还在等待授权端口的消费者。直接停止后导入新代码无法保证失败恢复。改为由工厂声明根端口，沿同一服务图复核实际影响，沿用两代隔离、取消与恢复。业务数据归属、工作台 ABI 和用户确认流程不变。

## 借鉴 DSH 的范围

调研版本为 [deepseek-harness 9e7a0955](https://github.com/deepseek-ai/deepseek-harness/tree/9e7a0955611d0ce6ad198b8b750cbb90ee1d120b)。以下是代码及其测试的对照，没有运行 DSH。

- [串行协调](https://github.com/deepseek-ai/deepseek-harness/blob/9e7a0955611d0ce6ad198b8b750cbb90ee1d120b/packages/boot/hmr/src/index.ts#L260-L285)将配置与重载排队，包管理另有写入边界。Loom 继续由宿主预约、冻结和复核已经确认的实例范围。文件变更不自动授权加载 DLL。
- [模块影响图](https://github.com/deepseek-ai/deepseek-harness/blob/9e7a0955611d0ce6ad198b8b750cbb90ee1d120b/packages/boot/hmr/src/index.ts#L799-L895)沿导入关系求受影响条目，无法纳入的更改单独等待重启。Loom 使用带类型的服务、实际租约和实例所有权。验收同时固定不应改变的父实例、旁路服务和任务。
- [源码重载](https://github.com/deepseek-ai/deepseek-harness/blob/9e7a0955611d0ce6ad198b8b750cbb90ee1d120b/packages/boot/hmr/src/index.ts#L651-L749)可恢复原模块。[包重组](https://github.com/deepseek-ai/deepseek-harness/blob/9e7a0955611d0ce6ad198b8b750cbb90ee1d120b/packages/boot/hmr/src/index.ts#L924-L995)在逐出后可能遇到导入或激活失败，后续重组会重试。Loom 在激活失败时恢复上一个已验证的 DLL，读回实例、服务、安装记录和配置后才报告结果。保留安装态与运行态的区分。

### 重启提示按影响范围显示

DSH 的[重组结果](https://github.com/deepseek-ai/deepseek-harness/blob/9e7a0955611d0ce6ad198b8b750cbb90ee1d120b/packages/boot/hmr/src/index.ts#L1017-L1037)同时记录单个模块待重启的原因和整个配置需要重启的原因。例如，宿主模块或未纳管插件可以使相关模块延后，无法比较模块或包路径移动还可能影响整套配置。

在 Loom 中，文件夹只表达用户的整理方式。沿用[桌面分项审阅](https://github.com/03PIE-Eve/Loom-Desktop-Ela/blob/739ad877da1cdb21e116a275d45cb0b50581f813/extension_group.cpp#L298-L370)与[宿主复核](../../src/host/workspace/workspace_lifecycle.cpp)。判断依据是每个目标的驻留版本、声明、租约与实际影响范围。一个成员需重开时，其他独立且空闲的成员仍可单选。等待调用结束可取消。来源、状态协议或审阅范围冲突时停止该操作并说明原因，避免把冲突误报为重开即可解决。

### 对照用例

| DSH 公开用例 | Loom 对应检查 |
| --- | --- |
| [首个任务失败后继续处理排队变更](https://github.com/deepseek-ai/deepseek-harness/blob/9e7a0955611d0ce6ad198b8b750cbb90ee1d120b/packages/boot/hmr/tests/coordination.spec.ts#L37-L60) | 取消空闲等待后重做审阅，旧计划不能越过复核。故障后重新取得服务并发起调用。 |
| [不可接管的插件只延后自身](https://github.com/deepseek-ai/deepseek-harness/blob/9e7a0955611d0ce6ad198b8b750cbb90ee1d120b/packages/boot/hmr/tests/package-reload.spec.ts#L664-L679)和[只替换受共享依赖变化影响的导入方](https://github.com/deepseek-ai/deepseek-harness/blob/9e7a0955611d0ce6ad198b8b750cbb90ee1d120b/packages/boot/hmr/tests/package-reload.spec.ts#L718-L724) | [混装验收](../idle-service-updates.md#十一插件同一工作区)对换版目标逐个核对其余十个插件的根实例和代次。Tool Files 的面板与工具另查重新绑定。 |
| [导入或启动失败后装入修复版](https://github.com/deepseek-ai/deepseek-harness/blob/9e7a0955611d0ce6ad198b8b750cbb90ee1d120b/apps/web/tests/plugin-hmr-lifecycle.e2e.ts#L163-L195) | 激活故障时先在原进程恢复上一可用版本，重开再核对安装索引和服务。旧引用继续失效。 |

[DSH 自述限制](https://github.com/deepseek-ai/deepseek-harness/blob/9e7a0955611d0ce6ad198b8b750cbb90ee1d120b/packages/boot/hmr/README.zh.md#known-limitations-and-deferred-work)包含 Node 加载器内部接口、静态导入范围以及各线程独立缓存。Windows DLL 还持有跨模块回调、Qt 对象和正在执行的原生代码。Loom 以调用结束、清理完成、服务代次和实际映像为准。仅比较文件时间、清除缓存或成功写入新包都不能作为热更新成功的依据。

## 约束

1. 复用宿主单包操作和同一张图。服务连接须能由原父实例重新激活。动态子树、受控配置、有状态业务、未声明的额外借用与外部消费者保留原有保护。不得按插件名或键名设置特例。
2. 在途调用仍阻塞切换。先停下游，再停提供者。等待异步清理完成，原引用永久失效。恢复时从新实例重新取得服务。不能复制授权、任务、Qt 对象或回调。
3. 可选订阅不应让根服务依赖上游始终在线。只允许由新父代创建的可证明的连接。不能从旧插件复制闭包，也不能忽略未计划的输出或子树。
4. 旧包缺少空闲换版声明时首次需重开。跨代同进程切换只计入实际换过 DLL 且消费者再次完成调用的记录。
