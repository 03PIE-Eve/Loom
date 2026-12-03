# 宿主模块替换

`PluginRuntime::Replacement` 在支持 Native 模块的 Windows 构建中提供宿主替换事务。操作协调 Core 实例、ModuleManager 的代次、原生工厂和参与配置的 Session。业务模块可通过 C ABI 提供受限的状态导出和导入。[替换入口](../../sdk/include/plugin_runtime/replacement_operation.hpp) · [状态 ABI](../../sdk/include/plugin_runtime_abi/state.h)

## 准备与执行

- 宿主装载并保留当前和候选工厂，按 `ReplacementRequest` 声明运行时换代、Kernel、ModuleManager 和调度器。配置替换还需提供实际 Session、Driver、目录、已校验目标和期望修订。手动装配使用实际存在的会话。
- `begin` 先预检并排队执行。`settled` 返回纯值结果。重叠路径和模块占用在冻结前拒绝，独立操作可共享未换代的只读工厂。候选和恢复计划分别验证有效服务、realm、版本、能力和依赖环。冻结、构建和最终提交时复核实际来源。
- 动态拥有单元由宿主的 `IReplacementOwner` 管理。预检描述成员的父级、配置、域、依赖及输出。后续 `rebuild` 使用平台给出的计划和限于本次操作的构建许可。返回的句柄须对应真实成员，未声明的节点和越界的服务输出阻止提交。
- 对有状态成员，操作冻结后按真实成员导出并保留原值，候选转换保存为独立值，恢复复用不可变原值。单份上限 1 MiB，原值与待导入值合计不超过 16 MiB。导入对应真实实例和 epoch。显式删除候选动态子树由拥有者预检声明，恢复仍覆盖原成员。

## 提交、取消与恢复

候选与恢复分别使用发布组。验证全部成员后统一发布，并合并本次受影响的配置部分。持久保存仍通过 Session 显式执行。许可、源代次和真正外部绑定相关的读持有随操作管理。应用代码持有报告即可诊断结果，报告中的值不拥有工厂或资源。

结果区分真实提交、恢复和保留资源。取消请求不能撤回已完成的提交。若参与会话在旧闭包停止后关闭，先恢复旧树，再让会话停止与保存。若 Kernel 已关闭，则等待清理结果再结算取消或失败。来源失效可打断待完成的候选，恢复也依赖该来源时报告恢复失败并保留相应资源。

用以下标签验证原生模块预约及配置目标替换。

```powershell
ctest --test-dir build/ela-msvc-release -L "replacement_operation|replacement_target" --output-on-failure
```

[平台生命周期](../../docs/architecture.md#实例归属与关闭) · [测试矩阵](../../docs/testing.md)
